# M8 optimization notes

This document records the M8 baseline, the profiling evidence, and the
before-and-after numbers. There is no arbitrary performance target. A path
stays in the default build only when it is byte-identical to the M7 scalar
sampler and the benchmarks justify it.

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
the profiles justified.

Forced scalar is `--scalar`, `--path scalar`, `OBSIDIAN_FORCE_SCALAR=1`, or
`RASTERFORGE_FORCE_SCALAR=1`.

## Fixed-point experiment

`--path fixed16` and `--path fixed32` convert the origin and step to 16.16
or 32.32, accumulate in fixed point, and wrap with integer arithmetic.
Each pixel still compares that texel with the scalar wrap of the original
double sample. A mismatch keeps the scalar texel, so the framebuffer stays
identical. The extra compare makes the path slower than the optimized
scalar kernels on this machine, so Auto does not select it.

Power-of-two bitmasks were not used as a replacement for the sampler:
Doom-style flats are 64×64, but wall textures in the fixtures include
non-power-of-two sizes, and the M7 rule wraps any positive size.

## SIMD experiment

SSE2, AVX2, and NEON span kernels sample with the same scalar wrap, then
store 4 or 8 pixels with unaligned vector stores. Remainder pixels stay
scalar. Runtime dispatch uses CPUID / the ARM64 NEON baseline. Unsupported
requests fall back to scalar.

On this Xeon, AVX2 1920×1080 medians were within noise of scalar, and SSE2
was slower. Indexed lookups dominate the span. Auto therefore stays on
scalar. The SIMD kernels remain available for measurement:

```bash
./build/release/bin/obsidian-bench --path sse2 --scalar
./build/release/bin/obsidian-bench --path avx2
OBSIDIAN_RASTER_PATH=avx2 ./build/release/bin/obsidian-bench --scene planes
```

`--path neon` is accepted on ARM64 builds.

## Frame hashes

`obsidian-bench --hash --frames 2 --warmup 0 --scalar` matched the M7
hashes for every procedural scene and resolution. The same hashes were
reproduced with `--path fixed16`, `--path fixed32`, `--path sse2`,
`--path avx2`, and `--path auto`. Opaque overdraw stayed 0.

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

| Scene | 320×200 | 640×400 | 1280×800 | 1920×1080 |
| --- | --- | --- | --- | --- |
| room | 0.405 / 0.425 | 1.606 / 2.032 | 6.473 / 6.767 | 12.739 / 13.133 |
| portals | 0.458 / 0.539 | 1.766 / 2.032 | 7.147 / 8.131 | 13.898 / 15.712 |
| planes | 0.618 / 0.651 | 2.431 / 2.548 | 9.652 / 9.988 | 19.045 / 20.381 |
| sprites | 0.759 / 0.962 | 2.883 / 3.622 | 11.808 / 14.519 | 22.660 / 27.972 |
| masked | 0.928 / 1.241 | 3.516 / 4.748 | 14.114 / 18.700 | 28.092 / 38.425 |
| clip | 0.445 / 0.507 | 1.759 / 2.007 | 7.045 / 8.123 | 14.100 / 16.687 |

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
.\build\release\bin\obsidian-bench.exe --hash --frames 2 --warmup 0 --scalar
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
