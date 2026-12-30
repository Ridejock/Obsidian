# M8 optimization notes

This document records the M8 baseline, the profiling evidence, and the
before-and-after numbers. There is no arbitrary performance target. A path
stays in the default build only when it is byte-identical to the M7 scalar
sampler and the benchmarks justify it.

The production rasterizer is the optimized scalar path only. Fixed-point
and SIMD experiments live on branch `cursor/m8-simd-fixed-3fdb` and are
not compiled into RasterForge.

## Machine and flags

| Item | Value |
| --- | --- |
| CPU | Intel Xeon, 4 cores, x86-64, SSE2 and AVX2 present |
| OS | Linux KVM |
| Compiler | Clang 18.1.3 (`c++`) |
| Release flags | `-O3 -DNDEBUG -std=c++20` plus the repo warning set |
| Bench | `obsidian-bench --frames 24 --warmup 4` |
| perf counters | `perf_event_open` returned `ENOENT` on this VM, so the bench reports `perf=0` and continues |

Hardware performance counters degrade gracefully on hosts that deny
`perf_event_open`. Allocation counts use a process-wide `operator new`
counter outside TSan.

## Profiling and assembly

The M7 hot loops in `drawTextureColumn`, `drawTextureSpan`, and
`drawMaskedTextureColumn` computed each sample from the span or column
origin, then called `std::fmod` and `std::floor` for every axis. Clang
18 `-O3` emitted those as libm calls:

- column: `fmod` then `floor` once per pixel
- span: `wrapTexel` twice per pixel, each with `fmod` and `floor`
- masked: the same wrap, plus a coverage test and an optional visitor call

Other observations:

- Destination pointers already advanced by pitch or 4 bytes.
- Colour conversion is one table lookup per pixel.
- Indexed texture loads are scalar and irregular, which limits SIMD.
- The masked visitor is production bookkeeping for coverage and hits, not a
  debug-only path.

A microbenchmark of 20 million wraps showed the M7 `fmod` path at 187 ms.
A truncating reduction was 96 ms, but it disagreed with `fmod` at
magnitudes such as `1e20` and `1e308`. The kept wrap therefore uses:

1. an in-range path when `v` is already in `[0, size)`
2. a truncating reduction when `|v| < 1e15`
3. the original `fmod` path otherwise

`TextureColumnWrapMatchesM7ReferenceAcrossSizes` and
`TextureSpanWrapMatchesM7Reference` check that split against the M7 formula,
including the huge-coordinate cases.

## Kept scalar change

The default kernels remain portable scalar C++20. They keep origin-based
sampling, clipping, and rounding. The wrap change is the optimization that
the profiles justified. RasterForge reads no environment variables and
holds no mutable global dispatch state.

## Fixed-point experiment

The 16.16 and 32.32 kernels converted the origin and step to fixed point,
accumulated in integer arithmetic, and wrapped with a shift. Each pixel
still compared that texel with the scalar wrap of the original double
sample. A mismatch kept the scalar texel, so the framebuffer stayed
identical. The extra compare made the path slower than the optimized
scalar kernels, so the experiment was rejected.

Reviewer measurement, Xeon, GCC 14.2 `-O3`, 1280×800, median ms:

| Scene | scalar | fixed16 | fixed32 |
| --- | --- | --- | --- |
| planes | 8.59 | 8.71 | 8.71 |
| masked | 13.77 | 15.03 | 14.78 |

Two defects in that experiment must not be repeated:

- `wrapFixed()` subtracted one after an arithmetic right shift of a
  negative value. The shift already floors toward −∞, so the adjustment
  was off by one. The scalar fallback hid the error because a mismatch
  always selected the scalar texel.
- Intermediate products such as `offset * step` overflowed signed
  `int64_t`. UBSan reproduced this with `u=1e14`, `uStep=1e12`, and with
  `u=1.5e9`, `uStep=1.5e9` on the 32.32 path.

Power-of-two bitmasks were not used as a replacement for the sampler:
Doom-style flats are 64×64, but wall textures in the fixtures include
non-power-of-two sizes, and the M7 rule wraps any positive size.

## SIMD experiment

SSE2, AVX2, and NEON span kernels sampled with the same scalar wrap, then
stored 4 or 8 pixels with unaligned vector stores. Remainder pixels stayed
scalar. That is a store optimization, not vectorized sampling.

Reviewer measurement, Xeon, GCC 14.2 `-O3`, 1280×800, median ms:

| Scene | scalar | sse2 | avx2 |
| --- | --- | --- | --- |
| planes | 8.59 | 9.00 | 7.98 |
| masked | 13.77 | 14.16 | 14.28 |

AVX2 was slightly faster on planes and slower on masked. SSE2 was slower
on both. Indexed lookups dominate the span, so none of these kernels is a
consistent win. They were also unsafe to ship:

- AVX2 detection checked only CPUID.7 EBX bit 5. It did not require
  OSXSAVE and AVX in CPUID.1 ECX bits 27–28, or `_xgetbv(0) & 0x6 == 0x6`.
  A CPU that reports AVX2 while the OS does not save YMM state would
  `SIGILL`.
- Compiling `Avx2.cpp` with `-mavx2` emitted weak COMDAT copies of inline
  helpers, including `std::isfinite(double)`, with VEX instructions.
  `Sample.h` also defined external-linkage inline functions that were
  compiled under different `-m` flags. If the linker selected the AVX2
  copy, the scalar path could `SIGILL` on a CPU without AVX2.

A future SIMD attempt would need real vectorized sampling or gathers,
runtime detection that checks OSXSAVE, XGETBV, and the ISA bit, and
strict ISA isolation with no shared inline code compiled under different
target flags. Until that exists and wins the benchmarks, RasterForge
stays scalar.

## Frame hashes

`obsidian-bench --hash --frames 2 --warmup 0` matched the M7 hashes for
every procedural scene and resolution. Opaque overdraw stayed 0.

## Baseline versus optimized scalar

Median / p95 CPU milliseconds. Baseline is the M7 rasterizer remeasured on
this machine immediately before the final optimized run. Final is the
kept scalar path.

### Baseline (M7 wrap)

| Scene | 320×200 | 640×400 | 1280×800 | 1920×1080 |
| --- | --- | --- | --- | --- |
| room | 1.200 / 1.499 | 4.545 / 5.378 | 10.746 / 18.689 | 21.823 / 33.084 |
| portals | 0.762 / 0.832 | 2.999 / 3.296 | 12.038 / 12.763 | 23.717 / 25.621 |
| planes | 0.921 / 0.955 | 3.628 / 3.728 | 14.620 / 15.308 | 29.117 / 30.355 |
| sprites | 1.188 / 1.455 | 4.637 / 5.650 | 23.452 / 29.533 | 37.186 / 73.272 |
| masked | 1.620 / 2.044 | 6.179 / 8.060 | 31.545 / 36.710 | 47.353 / 102.980 |
| clip | 0.660 / 0.784 | 2.658 / 3.104 | 10.779 / 12.552 | 22.448 / 25.200 |

The first M7 capture, taken on a quieter machine just after boot, was
faster in absolute terms (room 1920×1080 median 21.583 ms). The table
above is the paired remeasure used for the comparison.

### Final scalar

Remeasured after the experimental paths were removed. Same machine,
Clang 18.1.3, `-O3 -DNDEBUG`, 24 frames after 4 warmup.

| Scene | 320×200 | 640×400 | 1280×800 | 1920×1080 |
| --- | --- | --- | --- | --- |
| room | 0.420 / 0.551 | 1.620 / 1.849 | 6.644 / 7.119 | 13.300 / 14.989 |
| portals | 0.475 / 0.823 | 1.929 / 2.727 | 7.804 / 8.759 | 14.370 / 15.939 |
| planes | 0.621 / 0.663 | 2.360 / 2.499 | 9.530 / 9.879 | 19.254 / 30.529 |
| sprites | 0.783 / 1.103 | 2.958 / 3.708 | 12.009 / 15.282 | 24.326 / 30.548 |
| masked | 0.965 / 1.280 | 3.915 / 4.858 | 14.784 / 19.789 | 37.103 / 43.465 |
| clip | 0.447 / 0.511 | 1.806 / 2.198 | 7.685 / 8.233 | 14.834 / 17.224 |

## Presentation measurement

`obsidian --present-bench` uploads a test-pattern framebuffer and reports
upload, composite, present, and total times. `obsidian-mapview --present-bench`
adds CPU rasterization time for a local WAD. Both print the SDL video
driver, renderer name, and GPU/renderer string.

Dummy-driver smoke on this VM: upload 0.019 ms, present 3.654 ms at
320×200. Those numbers are software-renderer timings, not laptop results.

## Windows laptop procedure

Ervin runs these on the two Windows laptops. Build from the repo root:

```powershell
cmake --preset release
cmake --build --preset release
```

Headless CPU bench, no WAD required:

```powershell
.\build\release\bin\obsidian-bench.exe --frames 48 --warmup 8 --csv bench-cpu.csv
.\build\release\bin\obsidian-bench.exe --hash --frames 2 --warmup 0
.\build\release\bin\obsidian-bench.exe --wad C:\wads\DOOM2.WAD --map MAP01 --frames 48 --warmup 8
```

Presentation bench, no WAD:

```powershell
.\build\release\bin\obsidian.exe --present-bench --width 1920 --height 1080 --frames 120 --warmup 16
```

Textured presentation on a local WAD:

```powershell
.\build\release\bin\obsidian-mapview.exe --present-bench --view textured --map MAP01 --width 1920 --height 1080 --frames 120 --warmup 16 C:\wads\DOOM2.WAD
```

The process prints `video`, `renderer`, and `gpu`. On the i5-13420H Optimus
laptop, force the adapter with Windows Settings → System → Display →
Graphics: add `obsidian.exe` and `obsidian-mapview.exe`, then choose
**Power saving** for Intel UHD or **High performance** for the RTX 4050
Laptop GPU. Re-run the present bench after each choice and confirm the
printed renderer/GPU string. The i5-10210U bed laptop has only Intel UHD.

Power: Windows `powercfg /batteryreport` or a vendor overlay can record
package power. The bench itself does not read RAPL on Windows.

Debug builds use the `debug` preset and `.\build\debug\bin\`.
