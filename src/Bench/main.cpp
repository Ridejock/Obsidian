// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Alloc.h"
#include "Perf.h"
#include "Scenes.h"

#include <Graphics/Catalog.h>
#include <Map/MapSet.h>
#include <RasterForge/Dispatch.h>
#include <RasterForge/Framebuffer.h>
#include <RasterForge/Hash.h>
#include <Render/Renderer.h>
#include <Render/Scene.h>
#include <Resources/ResourceManager.h>
#include <View/Camera.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

struct Options {
    std::vector<std::string> scenes;
    std::vector<std::pair<int, int>> resolutions;
    int frames = 24;
    int warmup = 4;
    bool hashOnly = false;
    bool json = false;
    bool csv = false;
    std::string jsonPath;
    std::string csvPath;
    std::filesystem::path wadPath;
    std::string mapName;
    RasterForge::RasterPath path = RasterForge::RasterPath::Auto;
    bool pathSet = false;
};

struct Sample {
    double cpuMs = 0.0;
    double bspMs = 0.0;
    double wallMs = 0.0;
    double planeMs = 0.0;
    double maskedMs = 0.0;
    double spriteMs = 0.0;
    std::uint64_t hash = 0;
    std::size_t allocations = 0;
    std::size_t overdraw = 0;
    BenchPerf::Counters counters;
};

struct Result {
    std::string scene;
    int width = 0;
    int height = 0;
    std::string path;
    double medianMs = 0.0;
    double p95Ms = 0.0;
    double medianBspMs = 0.0;
    double medianWallMs = 0.0;
    double medianPlaneMs = 0.0;
    double medianMaskedMs = 0.0;
    double medianSpriteMs = 0.0;
    double pixelsPerSec = 0.0;
    std::size_t allocations = 0;
    std::size_t overdraw = 0;
    std::uint64_t hash = 0;
    BenchPerf::Counters counters;
};

void printUsage(std::FILE* out)
{
    std::fprintf(out, "Obsidian headless renderer benchmark\n");
    std::fprintf(out, "Usage: obsidian-bench [options]\n");
    std::fprintf(out, "  --scene NAME          room, portals, planes, sprites, masked, clip\n");
    std::fprintf(out, "  --width N --height N  one resolution; otherwise the four standard sizes\n");
    std::fprintf(out, "  --frames N            measured frames per camera path (default 24)\n");
    std::fprintf(out, "  --warmup N            untimed frames before measurement (default 4)\n");
    std::fprintf(out, "  --hash                print frame hashes only\n");
    std::fprintf(out, "  --json [path]         machine-readable JSON, stdout if path omitted\n");
    std::fprintf(out, "  --csv [path]          machine-readable CSV, stdout if path omitted\n");
    std::fprintf(out, "  --path auto|scalar|fixed16|fixed32|sse2|avx2|neon\n");
    std::fprintf(out, "  --scalar              force the scalar kernels\n");
    std::fprintf(out, "  --wad file --map NAME optional local WAD run; never required\n");
}

[[nodiscard]] bool parseInt(const char* text, int& value)
{
    if (text == nullptr) {
        return false;
    }
    const std::string_view view_(text);
    int parsed_ = 0;
    const char* const begin_ = view_.data();
    const char* const end_ = begin_ + view_.size();
    const std::from_chars_result result_ = std::from_chars(begin_, end_, parsed_);
    if (result_.ec != std::errc() || result_.ptr != end_) {
        return false;
    }
    value = parsed_;
    return true;
}

[[nodiscard]] bool parsePath(std::string_view text, RasterForge::RasterPath& path)
{
    if (text == "auto") {
        path = RasterForge::RasterPath::Auto;
        return true;
    }
    if (text == "scalar") {
        path = RasterForge::RasterPath::Scalar;
        return true;
    }
    if (text == "fixed16") {
        path = RasterForge::RasterPath::Fixed16;
        return true;
    }
    if (text == "fixed32") {
        path = RasterForge::RasterPath::Fixed32;
        return true;
    }
    if (text == "sse2") {
        path = RasterForge::RasterPath::Sse2;
        return true;
    }
    if (text == "avx2") {
        path = RasterForge::RasterPath::Avx2;
        return true;
    }
    if (text == "neon") {
        path = RasterForge::RasterPath::Neon;
        return true;
    }
    return false;
}

[[nodiscard]] bool parseArgs(int argc, char** argv, Options& options, std::string& error)
{
    int width_ = 0;
    int height_ = 0;
    for (int i_ = 1; i_ < argc; ++i_) {
        const std::string arg_ = argv[i_];
        auto need_ = [&](const char* name) -> const char* {
            if (i_ + 1 >= argc) {
                error = std::format("missing value for {}", name);
                return nullptr;
            }
            return argv[++i_];
        };
        if (arg_ == "--help") {
            error = "help";
            return false;
        }
        if (arg_ == "--scene") {
            const char* value_ = need_("--scene");
            if (value_ == nullptr) {
                return false;
            }
            options.scenes.emplace_back(value_);
        } else if (arg_ == "--width") {
            const char* value_ = need_("--width");
            if (value_ == nullptr || !parseInt(value_, width_) || width_ <= 0) {
                error = "invalid --width";
                return false;
            }
        } else if (arg_ == "--height") {
            const char* value_ = need_("--height");
            if (value_ == nullptr || !parseInt(value_, height_) || height_ <= 0) {
                error = "invalid --height";
                return false;
            }
        } else if (arg_ == "--frames") {
            const char* value_ = need_("--frames");
            if (value_ == nullptr || !parseInt(value_, options.frames) || options.frames <= 0) {
                error = "invalid --frames";
                return false;
            }
        } else if (arg_ == "--warmup") {
            const char* value_ = need_("--warmup");
            if (value_ == nullptr || !parseInt(value_, options.warmup) || options.warmup < 0) {
                error = "invalid --warmup";
                return false;
            }
        } else if (arg_ == "--hash") {
            options.hashOnly = true;
        } else if (arg_ == "--json") {
            options.json = true;
            if (i_ + 1 < argc && argv[i_ + 1][0] != '-') {
                options.jsonPath = argv[++i_];
            }
        } else if (arg_ == "--csv") {
            options.csv = true;
            if (i_ + 1 < argc && argv[i_ + 1][0] != '-') {
                options.csvPath = argv[++i_];
            }
        } else if (arg_ == "--path") {
            const char* value_ = need_("--path");
            if (value_ == nullptr || !parsePath(value_, options.path)) {
                error = "invalid --path";
                return false;
            }
            options.pathSet = true;
        } else if (arg_ == "--scalar") {
            options.path = RasterForge::RasterPath::Scalar;
            options.pathSet = true;
        } else if (arg_ == "--wad") {
            const char* value_ = need_("--wad");
            if (value_ == nullptr) {
                return false;
            }
            options.wadPath = value_;
        } else if (arg_ == "--map") {
            const char* value_ = need_("--map");
            if (value_ == nullptr) {
                return false;
            }
            options.mapName = value_;
        } else {
            error = std::format("unknown argument: {}", arg_);
            return false;
        }
    }
    if ((width_ > 0) != (height_ > 0)) {
        error = "--width and --height must be given together";
        return false;
    }
    if (width_ > 0) {
        options.resolutions.emplace_back(width_, height_);
    } else {
        options.resolutions = {{320, 200}, {640, 400}, {1280, 800}, {1920, 1080}};
    }
    if (options.scenes.empty() && options.wadPath.empty()) {
        options.scenes = BenchScenes::sceneNames();
    }
    return true;
}

[[nodiscard]] double percentile(std::vector<double> values, double p)
{
    if (values.empty()) {
        return 0.0;
    }
    std::sort(values.begin(), values.end());
    const double rank_ = p * static_cast<double>(values.size() - 1);
    const std::size_t lo_ = static_cast<std::size_t>(rank_);
    const std::size_t hi_ = std::min(lo_ + 1, values.size() - 1);
    const double frac_ = rank_ - static_cast<double>(lo_);
    return values[lo_] * (1.0 - frac_) + values[hi_] * frac_;
}

[[nodiscard]] double medianOf(std::vector<double> values)
{
    return percentile(std::move(values), 0.5);
}

struct LoadedScene {
    Resources::ResourceManager resources;
    Graphics::Catalog catalog;
    Map::MapSet maps;
    Render::Scene scene;
    BenchScenes::SceneSpec spec;
};

[[nodiscard]] bool prepareLoaded(LoadedScene& loaded, std::string& error)
{
    loaded.catalog = Graphics::Catalog::load(loaded.resources);
    loaded.maps = Map::MapSet::load(loaded.resources);
    const Map::Level* level_ = loaded.maps.find(loaded.spec.mapName);
    if (level_ == nullptr && !loaded.maps.maps().empty()) {
        level_ = &loaded.maps.maps().front();
    }
    if (level_ == nullptr) {
        error = "no maps in archive";
        return false;
    }
    if (!loaded.scene.prepare(*level_, loaded.catalog, error, "SKY1")) {
        return false;
    }
    if (!loaded.spec.spriteDefs.empty()) {
        loaded.scene.setSpriteDefs(loaded.spec.spriteDefs);
        loaded.scene.setSprites(loaded.spec.sprites);
    }
    loaded.scene.setTick(0);
    return true;
}

[[nodiscard]] bool loadProcedural(const std::string& name, LoadedScene& loaded, std::string& error)
{
    if (!BenchScenes::loadScene(name, loaded.spec, error)) {
        return false;
    }
    Resources::WadError wadError_;
    if (!loaded.resources.loadMemory(loaded.spec.wad, wadError_)) {
        error = wadError_.reason;
        return false;
    }
    return prepareLoaded(loaded, error);
}

[[nodiscard]] bool loadWadScene(const Options& options, LoadedScene& loaded, std::string& error)
{
    Resources::WadError wadError_;
    if (!loaded.resources.loadFile(options.wadPath, wadError_)) {
        error = wadError_.reason;
        return false;
    }
    loaded.spec.name = "wad";
    loaded.spec.description = options.wadPath.string();
    loaded.spec.mapName = options.mapName.empty() ? std::string{} : options.mapName;
    loaded.spec.origin.x = 0.0;
    loaded.spec.origin.y = 0.0;
    loaded.spec.origin.z = 41.0;
    loaded.spec.origin.yaw = 0.0;
    loaded.spec.origin.horizontalFov = 90.0;
    loaded.spec.origin.nearPlane = 1.0;
    loaded.spec.yawStep = 5.0;
    if (!prepareLoaded(loaded, error)) {
        return false;
    }
    const Map::Level* level_ = loaded.spec.mapName.empty()
                                   ? (loaded.maps.maps().empty() ? nullptr : &loaded.maps.maps().front())
                                   : loaded.maps.find(loaded.spec.mapName);
    if (level_ != nullptr && !level_->vertices().empty()) {
        double minX_ = level_->vertices()[0].x;
        double minY_ = level_->vertices()[0].y;
        double maxX_ = minX_;
        double maxY_ = minY_;
        for (const Map::Vertex& vertex_ : level_->vertices()) {
            minX_ = std::min(minX_, static_cast<double>(vertex_.x));
            minY_ = std::min(minY_, static_cast<double>(vertex_.y));
            maxX_ = std::max(maxX_, static_cast<double>(vertex_.x));
            maxY_ = std::max(maxY_, static_cast<double>(vertex_.y));
        }
        loaded.spec.origin.x = (minX_ + maxX_) * 0.5;
        loaded.spec.origin.y = (minY_ + maxY_) * 0.5;
        if (!level_->sectors().empty()) {
            loaded.spec.origin.z = static_cast<double>(level_->sectors()[0].floorHeight) + 41.0;
        }
    }
    if (loaded.spec.mapName.empty() && !loaded.maps.maps().empty()) {
        loaded.spec.mapName = loaded.maps.maps().front().name();
        loaded.spec.name = loaded.spec.mapName;
    }
    return true;
}

[[nodiscard]] Sample renderFrame(Render::Renderer& renderer, RasterForge::Framebuffer& framebuffer,
                                 const Render::Scene& scene, const View::Camera& camera,
                                 BenchPerf::Session& perf)
{
    Sample sample_;
    Render::FrameStats stats_;
    BenchAlloc::beginAllocCount();
    perf.start();
    renderer.render(framebuffer, scene, camera, &stats_);
    sample_.counters = perf.stop();
    sample_.allocations = BenchAlloc::endAllocCount();
    sample_.cpuMs = stats_.cpuMs;
    sample_.bspMs = stats_.bspMs;
    sample_.wallMs = stats_.wallMs;
    sample_.planeMs = stats_.planeMs;
    sample_.maskedMs = stats_.maskedMs;
    sample_.spriteMs = stats_.spriteMs;
    sample_.overdraw = stats_.overdraw;
    sample_.hash = RasterForge::hashVisible(framebuffer);
    return sample_;
}

void writeJson(std::FILE* out, const std::vector<Result>& results)
{
    std::fprintf(out, "{\n  \"results\": [\n");
    for (std::size_t i_ = 0; i_ < results.size(); ++i_) {
        const Result& row_ = results[i_];
        std::fprintf(out,
                     "    {\"scene\":\"%s\",\"width\":%d,\"height\":%d,\"path\":\"%s\","
                     "\"median_ms\":%.6f,\"p95_ms\":%.6f,\"bsp_ms\":%.6f,\"wall_ms\":%.6f,"
                     "\"plane_ms\":%.6f,\"masked_ms\":%.6f,\"sprite_ms\":%.6f,"
                     "\"pixels_per_sec\":%.3f,\"allocations\":%zu,\"overdraw\":%zu,"
                     "\"hash\":\"%016llx\",\"cycles\":%llu,\"instructions\":%llu,"
                     "\"cache_misses\":%llu,\"branch_misses\":%llu}%s\n",
                     row_.scene.c_str(), row_.width, row_.height, row_.path.c_str(), row_.medianMs,
                     row_.p95Ms, row_.medianBspMs, row_.medianWallMs, row_.medianPlaneMs,
                     row_.medianMaskedMs, row_.medianSpriteMs, row_.pixelsPerSec, row_.allocations,
                     row_.overdraw, static_cast<unsigned long long>(row_.hash),
                     static_cast<unsigned long long>(row_.counters.cycles),
                     static_cast<unsigned long long>(row_.counters.instructions),
                     static_cast<unsigned long long>(row_.counters.cacheMisses),
                     static_cast<unsigned long long>(row_.counters.branchMisses),
                     i_ + 1 == results.size() ? "" : ",");
    }
    std::fprintf(out, "  ]\n}\n");
}

void writeCsv(std::FILE* out, const std::vector<Result>& results)
{
    std::fprintf(out, "scene,width,height,path,median_ms,p95_ms,bsp_ms,wall_ms,plane_ms,masked_ms,"
                      "sprite_ms,pixels_per_sec,allocations,overdraw,hash,cycles,instructions,"
                      "cache_misses,branch_misses\n");
    for (const Result& row_ : results) {
        std::fprintf(out,
                     "%s,%d,%d,%s,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.3f,%zu,%zu,%016llx,%llu,%llu,"
                     "%llu,%llu\n",
                     row_.scene.c_str(), row_.width, row_.height, row_.path.c_str(), row_.medianMs,
                     row_.p95Ms, row_.medianBspMs, row_.medianWallMs, row_.medianPlaneMs,
                     row_.medianMaskedMs, row_.medianSpriteMs, row_.pixelsPerSec, row_.allocations,
                     row_.overdraw, static_cast<unsigned long long>(row_.hash),
                     static_cast<unsigned long long>(row_.counters.cycles),
                     static_cast<unsigned long long>(row_.counters.instructions),
                     static_cast<unsigned long long>(row_.counters.cacheMisses),
                     static_cast<unsigned long long>(row_.counters.branchMisses));
    }
}

} // namespace

int main(int argc, char** argv)
{
    Options options_;
    std::string error_;
    if (!parseArgs(argc, argv, options_, error_)) {
        if (error_ == "help") {
            printUsage(stdout);
            return 0;
        }
        std::fprintf(stderr, "%s\n", error_.c_str());
        printUsage(stderr);
        return 1;
    }

    RasterForge::applyRasterPathFromEnvironment();
    if (options_.pathSet) {
        RasterForge::setRasterPath(options_.path);
    }
    const RasterForge::RasterPath active_ = RasterForge::activeRasterPath();
    const RasterForge::CpuFeatures cpu_ = RasterForge::detectCpuFeatures();

    std::vector<LoadedScene> loaded_;
    if (!options_.wadPath.empty()) {
        LoadedScene wad_;
        if (!loadWadScene(options_, wad_, error_)) {
            std::fprintf(stderr, "%s\n", error_.c_str());
            return 1;
        }
        loaded_.push_back(std::move(wad_));
    }
    for (const std::string& name_ : options_.scenes) {
        LoadedScene scene_;
        if (!loadProcedural(name_, scene_, error_)) {
            std::fprintf(stderr, "%s\n", error_.c_str());
            return 1;
        }
        loaded_.push_back(std::move(scene_));
    }

    BenchPerf::Session perf_;
    std::vector<Result> results_;
    if (!options_.hashOnly) {
        std::printf("obsidian-bench path=%s sse2=%d avx2=%d neon=%d perf=%d\n",
                    RasterForge::rasterPathName(active_), cpu_.sse2 ? 1 : 0, cpu_.avx2 ? 1 : 0,
                    cpu_.neon ? 1 : 0, perf_.available() ? 1 : 0);
        std::printf("%-8s %9s %8s %8s %8s %8s %8s %8s %12s %8s %6s %16s\n", "scene", "res",
                    "med_ms", "p95_ms", "bsp", "wall", "plane", "mask+spr", "px/s", "allocs",
                    "over", "hash");
    }

    for (LoadedScene& scene_ : loaded_) {
        for (const auto& resolution_ : options_.resolutions) {
            auto framebuffer_ =
                RasterForge::Framebuffer::tryCreate(resolution_.first, resolution_.second);
            if (!framebuffer_) {
                std::fprintf(stderr, "invalid framebuffer %dx%d\n", resolution_.first,
                             resolution_.second);
                return 1;
            }
            Render::Renderer renderer_;
            const int totalFrames_ = options_.warmup + options_.frames;
            std::vector<Sample> samples_;
            samples_.reserve(static_cast<std::size_t>(options_.frames));
            std::uint64_t lastHash_ = 0;
            for (int frame_ = 0; frame_ < totalFrames_; ++frame_) {
                const View::Camera camera_ =
                    BenchScenes::cameraAt(scene_.spec, frame_, totalFrames_);
                const Sample sample_ =
                    renderFrame(renderer_, *framebuffer_, scene_.scene, camera_, perf_);
                lastHash_ = sample_.hash;
                if (options_.hashOnly) {
                    std::printf("%s %dx%d frame %d path %s hash %016llx overdraw %zu\n",
                                scene_.spec.name.c_str(), resolution_.first, resolution_.second,
                                frame_, RasterForge::rasterPathName(active_),
                                static_cast<unsigned long long>(sample_.hash), sample_.overdraw);
                }
                if (frame_ >= options_.warmup) {
                    samples_.push_back(sample_);
                }
            }
            if (options_.hashOnly) {
                continue;
            }
            Result result_;
            result_.scene = scene_.spec.name;
            result_.width = resolution_.first;
            result_.height = resolution_.second;
            result_.path = RasterForge::rasterPathName(active_);
            std::vector<double> cpuMs_;
            std::vector<double> bsp_;
            std::vector<double> wall_;
            std::vector<double> plane_;
            std::vector<double> masked_;
            std::vector<double> sprite_;
            std::size_t allocs_ = 0;
            for (const Sample& sample_ : samples_) {
                cpuMs_.push_back(sample_.cpuMs);
                bsp_.push_back(sample_.bspMs);
                wall_.push_back(sample_.wallMs);
                plane_.push_back(sample_.planeMs);
                masked_.push_back(sample_.maskedMs);
                sprite_.push_back(sample_.spriteMs);
                allocs_ += sample_.allocations;
                result_.overdraw = sample_.overdraw;
                result_.counters.available = sample_.counters.available;
                result_.counters.cycles += sample_.counters.cycles;
                result_.counters.instructions += sample_.counters.instructions;
                result_.counters.cacheMisses += sample_.counters.cacheMisses;
                result_.counters.branchMisses += sample_.counters.branchMisses;
            }
            result_.medianMs = medianOf(cpuMs_);
            result_.p95Ms = percentile(cpuMs_, 0.95);
            result_.medianBspMs = medianOf(bsp_);
            result_.medianWallMs = medianOf(wall_);
            result_.medianPlaneMs = medianOf(plane_);
            result_.medianMaskedMs = medianOf(masked_);
            result_.medianSpriteMs = medianOf(sprite_);
            const double pixels_ =
                static_cast<double>(resolution_.first) * static_cast<double>(resolution_.second);
            result_.pixelsPerSec = result_.medianMs > 0.0 ? (pixels_ * 1000.0) / result_.medianMs : 0.0;
            result_.allocations = samples_.empty() ? 0 : allocs_ / samples_.size();
            result_.hash = lastHash_;
            results_.push_back(result_);
            const std::string res_ =
                std::format("{}x{}", resolution_.first, resolution_.second);
            std::printf("%-8s %9s %8.3f %8.3f %8.3f %8.3f %8.3f %8.3f %12.0f %8zu %6zu %016llx\n",
                        result_.scene.c_str(), res_.c_str(), result_.medianMs, result_.p95Ms,
                        result_.medianBspMs, result_.medianWallMs, result_.medianPlaneMs,
                        result_.medianMaskedMs + result_.medianSpriteMs, result_.pixelsPerSec,
                        result_.allocations, result_.overdraw,
                        static_cast<unsigned long long>(result_.hash));
        }
    }

    if (options_.json) {
        std::FILE* out_ = stdout;
        if (!options_.jsonPath.empty()) {
            out_ = std::fopen(options_.jsonPath.c_str(), "wb");
            if (out_ == nullptr) {
                std::fprintf(stderr, "failed to write %s\n", options_.jsonPath.c_str());
                return 1;
            }
        }
        writeJson(out_, results_);
        if (out_ != stdout) {
            std::fclose(out_);
        }
    }
    if (options_.csv) {
        std::FILE* out_ = stdout;
        if (!options_.csvPath.empty()) {
            out_ = std::fopen(options_.csvPath.c_str(), "wb");
            if (out_ == nullptr) {
                std::fprintf(stderr, "failed to write %s\n", options_.csvPath.c_str());
                return 1;
            }
        }
        writeCsv(out_, results_);
        if (out_ != stdout) {
            std::fclose(out_);
        }
    }
    return 0;
}
