// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Graphics/Catalog.h>
#include <RasterForge/Framebuffer.h>
#include <Resources/ResourceManager.h>

#include <filesystem>
#include <string>
#include <vector>

namespace Obsidian {

enum class ViewerCategory {
    Palettes,
    Flats,
    Patches,
    Textures,
};

enum class ViewerKey {
    Left,
    Right,
    Up,
    Down,
    PaletteNext,
    PalettePrev,
    LightNext,
    LightPrev,
    ZoomIn,
    ZoomOut,
    ToggleChecker,
};

struct ViewerConfig {
    std::filesystem::path wadPath;
    std::vector<std::filesystem::path> extraWads;
    int framebufferWidth = 640;
    int framebufferHeight = 400;
    bool headless = false;
    int frames = 0;
    std::string outputPath;
    ViewerCategory category = ViewerCategory::Flats;
    int index = 0;
};

class ViewerSession {
public:
    [[nodiscard]] bool load(const ViewerConfig& config, std::string& error);

    void handle(ViewerKey key);
    void draw(RasterForge::Framebuffer& framebuffer) const;

    [[nodiscard]] ViewerCategory category() const { return m_category; }
    [[nodiscard]] int index() const { return m_index; }
    [[nodiscard]] int zoom() const { return m_zoom; }
    [[nodiscard]] const Graphics::Catalog& catalog() const { return m_catalog; }
    [[nodiscard]] std::string statusLine() const;
    [[nodiscard]] std::string diagnosticBanner() const;
    void writeDiagnostics() const;

private:
    [[nodiscard]] int categoryCount() const;
    void clampIndex();
    void syncPaletteFromBrowse();
    void syncBrowseFromPalette();

    Resources::ResourceManager m_resources;
    Graphics::Catalog m_catalog;
    ViewerCategory m_category = ViewerCategory::Flats;
    int m_index = 0;
    int m_zoom = 2;
    bool m_checker = true;
};

[[nodiscard]] bool parseViewerArgs(int argc, char** argv, ViewerConfig& config, std::string& error);

} // namespace Obsidian
