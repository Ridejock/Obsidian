// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "ViewerSession.h"

#include "Font.h"

#include <RasterForge/Indexed.h>
#include <Resources/Text.h>

#include <algorithm>
#include <charconv>
#include <format>
#include <iostream>
#include <string_view>
#include <system_error>

namespace Obsidian {
namespace {

RasterForge::ColorTable grayscaleTable()
{
    RasterForge::ColorTable table_{};
    for (int i_ = 0; i_ < 256; ++i_) {
        const auto v_ = static_cast<std::uint8_t>(i_);
        table_[static_cast<std::size_t>(i_)] = RasterForge::Color{v_, v_, v_, 255};
    }
    return table_;
}

RasterForge::ColorTable tableFromCatalog(const Graphics::Catalog& catalog)
{
    if (catalog.palettes() == nullptr) {
        return grayscaleTable();
    }
    RasterForge::ColorTable table_{};
    const Graphics::Palette& palette_ = catalog.palettes()->selected();
    for (int i_ = 0; i_ < 256; ++i_) {
        const Graphics::RGB8 rgb_ = palette_[static_cast<std::size_t>(i_)];
        table_[static_cast<std::size_t>(i_)] = RasterForge::Color{rgb_.r, rgb_.g, rgb_.b, 255};
    }
    return table_;
}

RasterForge::IndexRemap remapFromCatalog(const Graphics::Catalog& catalog)
{
    if (catalog.colormaps() == nullptr) {
        return RasterForge::identityRemap();
    }
    RasterForge::IndexRemap remap_{};
    const Graphics::ColormapTable& table_ = catalog.colormaps()->selected();
    for (int i_ = 0; i_ < 256; ++i_) {
        remap_[static_cast<std::size_t>(i_)] = table_[static_cast<std::size_t>(i_)];
    }
    return remap_;
}

void drawText(RasterForge::Framebuffer& framebuffer, int x, int y, std::string_view text,
              RasterForge::Color color)
{
    int cursor_ = x;
    for (char raw_ : text) {
        const auto ch_ = static_cast<unsigned char>(raw_);
        const int index_ = (ch_ >= kFontFirst && ch_ <= kFontLast) ? (ch_ - kFontFirst) : ('?' - kFontFirst);
        for (int row_ = 0; row_ < kFontHeight; ++row_) {
            const std::uint8_t bits_ = kFontGlyphs[index_][row_];
            for (int col_ = 0; col_ < kFontWidth; ++col_) {
                if ((bits_ & static_cast<std::uint8_t>(0x80u >> col_)) != 0) {
                    framebuffer.setPixel(cursor_ + col_, y + row_, color);
                }
            }
        }
        cursor_ += kFontWidth;
    }
}

void fillChecker(RasterForge::Framebuffer& framebuffer, int x, int y, int width, int height)
{
    for (int py_ = 0; py_ < height; ++py_) {
        for (int px_ = 0; px_ < width; ++px_) {
            const bool dark_ = ((px_ / 8) + (py_ / 8)) % 2 == 0;
            framebuffer.setPixel(x + px_, y + py_,
                                 dark_ ? RasterForge::Color{48, 48, 48, 255}
                                       : RasterForge::Color{80, 80, 80, 255});
        }
    }
}

bool parseInt(const char* text, int& value)
{
    if (text == nullptr) {
        return false;
    }
    const std::string_view view_(text);
    if (view_.empty()) {
        return false;
    }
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

const char* categoryName(ViewerCategory category)
{
    switch (category) {
    case ViewerCategory::Palettes:
        return "palette";
    case ViewerCategory::Flats:
        return "flat";
    case ViewerCategory::Patches:
        return "patch";
    case ViewerCategory::Textures:
        return "texture";
    }
    return "resource";
}

} // namespace

bool ViewerSession::load(const ViewerConfig& config, std::string& error)
{
    m_resources = Resources::ResourceManager{};
    Resources::WadError wadError_;
    if (!m_resources.loadFile(config.wadPath, wadError_)) {
        error = std::format("{}: {} at offset {}", config.wadPath.string(), wadError_.reason,
                            wadError_.offset);
        return false;
    }
    for (const auto& extra_ : config.extraWads) {
        if (!m_resources.loadFile(extra_, wadError_)) {
            error = std::format("{}: {} at offset {}", extra_.string(), wadError_.reason,
                                wadError_.offset);
            return false;
        }
    }
    m_catalog = Graphics::Catalog::load(m_resources);
    m_category = config.category;
    m_index = config.index;
    clampIndex();
    syncPaletteFromBrowse();
    return true;
}

int ViewerSession::categoryCount() const
{
    switch (m_category) {
    case ViewerCategory::Palettes:
        return m_catalog.palettes() != nullptr ? static_cast<int>(m_catalog.palettes()->count()) : 0;
    case ViewerCategory::Flats:
        return static_cast<int>(m_catalog.flats().size());
    case ViewerCategory::Patches:
        return static_cast<int>(m_catalog.patches().size());
    case ViewerCategory::Textures:
        return static_cast<int>(m_catalog.textures().size());
    }
    return 0;
}

void ViewerSession::clampIndex()
{
    const int count_ = categoryCount();
    if (count_ <= 0) {
        m_index = 0;
        return;
    }
    if (m_index < 0) {
        m_index = 0;
    }
    if (m_index >= count_) {
        m_index = count_ - 1;
    }
}

void ViewerSession::syncPaletteFromBrowse()
{
    if (m_category != ViewerCategory::Palettes || m_catalog.palettes() == nullptr) {
        return;
    }
    if (categoryCount() > 0) {
        (void)m_catalog.palettes()->select(static_cast<std::size_t>(m_index));
    }
}

void ViewerSession::syncBrowseFromPalette()
{
    if (m_category != ViewerCategory::Palettes || m_catalog.palettes() == nullptr) {
        return;
    }
    m_index = static_cast<int>(m_catalog.palettes()->selectedIndex());
    clampIndex();
}

void ViewerSession::handle(ViewerKey key)
{
    switch (key) {
    case ViewerKey::Left:
        if (categoryCount() > 0) {
            m_index = (m_index + categoryCount() - 1) % categoryCount();
        }
        syncPaletteFromBrowse();
        break;
    case ViewerKey::Right:
        if (categoryCount() > 0) {
            m_index = (m_index + 1) % categoryCount();
        }
        syncPaletteFromBrowse();
        break;
    case ViewerKey::Up:
        m_category = static_cast<ViewerCategory>((static_cast<int>(m_category) + 3) % 4);
        clampIndex();
        syncPaletteFromBrowse();
        break;
    case ViewerKey::Down:
        m_category = static_cast<ViewerCategory>((static_cast<int>(m_category) + 1) % 4);
        clampIndex();
        syncPaletteFromBrowse();
        break;
    case ViewerKey::PaletteNext:
        if (m_catalog.palettes() != nullptr) {
            m_catalog.palettes()->selectNext();
            syncBrowseFromPalette();
        }
        break;
    case ViewerKey::PalettePrev:
        if (m_catalog.palettes() != nullptr) {
            m_catalog.palettes()->selectPrevious();
            syncBrowseFromPalette();
        }
        break;
    case ViewerKey::LightNext:
        if (m_catalog.colormaps() != nullptr) {
            m_catalog.colormaps()->selectNext();
        }
        break;
    case ViewerKey::LightPrev:
        if (m_catalog.colormaps() != nullptr) {
            m_catalog.colormaps()->selectPrevious();
        }
        break;
    case ViewerKey::ZoomIn:
        m_zoom = std::min(m_zoom + 1, 8);
        break;
    case ViewerKey::ZoomOut:
        m_zoom = std::max(m_zoom - 1, 1);
        break;
    case ViewerKey::ToggleChecker:
        m_checker = !m_checker;
        break;
    }
}

std::string ViewerSession::statusLine() const
{
    const int count_ = categoryCount();
    std::string name_ = "(none)";
    int width_ = 0;
    int height_ = 0;
    if (m_category == ViewerCategory::Palettes && m_catalog.palettes() != nullptr && count_ > 0) {
        name_ = std::format("PLAYPAL {}", m_index);
        width_ = 256;
        height_ = 1;
    } else if (m_category == ViewerCategory::Flats && m_index < count_) {
        const Graphics::Flat& flat_ = m_catalog.flats()[static_cast<std::size_t>(m_index)];
        name_ = Resources::escapeLumpName(flat_.name());
        width_ = flat_.width();
        height_ = flat_.height();
    } else if (m_category == ViewerCategory::Patches && m_index < count_) {
        const Graphics::Patch& patch_ = m_catalog.patches()[static_cast<std::size_t>(m_index)];
        name_ = Resources::escapeLumpName(patch_.name());
        width_ = patch_.width();
        height_ = patch_.height();
    } else if (m_category == ViewerCategory::Textures && m_index < count_) {
        const Graphics::WallTexture& texture_ = m_catalog.textures()[static_cast<std::size_t>(m_index)];
        name_ = Resources::escapeLumpName(texture_.name());
        width_ = texture_.width();
        height_ = texture_.height();
    }

    const int palette_ =
        m_catalog.palettes() != nullptr ? static_cast<int>(m_catalog.palettes()->selectedIndex()) : -1;
    const int light_ =
        m_catalog.colormaps() != nullptr ? static_cast<int>(m_catalog.colormaps()->selectedIndex())
                                         : -1;
    return std::format("{} {}/{} {} {}x{} pal {} light {} zoom {}", categoryName(m_category),
                       count_ == 0 ? 0 : m_index + 1, count_, name_, width_, height_, palette_,
                       light_, m_zoom);
}

void ViewerSession::draw(RasterForge::Framebuffer& framebuffer) const
{
    framebuffer.clear(RasterForge::Color{16, 16, 20, 255});
    const RasterForge::Color text_{220, 220, 220, 255};
    drawText(framebuffer, 8, 8, statusLine(), text_);

    const RasterForge::ColorTable colors_ = tableFromCatalog(m_catalog);
    const RasterForge::IndexRemap remap_ = remapFromCatalog(m_catalog);
    const int originX_ = 16;
    const int originY_ = 28;

    if (m_category == ViewerCategory::Palettes && m_catalog.palettes() != nullptr) {
        const Graphics::Palette* palettePtr_ =
            m_catalog.palettes()->palette(static_cast<std::size_t>(m_index));
        const Graphics::Palette& palette_ =
            palettePtr_ != nullptr ? *palettePtr_ : m_catalog.palettes()->selected();
        for (int i_ = 0; i_ < 256; ++i_) {
            const Graphics::RGB8 rgb_ = palette_[static_cast<std::size_t>(i_)];
            const int x_ = originX_ + (i_ % 16) * 12;
            const int y_ = originY_ + (i_ / 16) * 12;
            for (int py_ = 0; py_ < 10; ++py_) {
                for (int px_ = 0; px_ < 10; ++px_) {
                    framebuffer.setPixel(x_ + px_, y_ + py_,
                                         RasterForge::Color{rgb_.r, rgb_.g, rgb_.b, 255});
                }
            }
        }
    } else if (m_category == ViewerCategory::Flats &&
               m_index < static_cast<int>(m_catalog.flats().size())) {
        const Graphics::Flat& flat_ = m_catalog.flats()[static_cast<std::size_t>(m_index)];
        RasterForge::IndexedImageView image_;
        image_.width = flat_.width();
        image_.height = flat_.height();
        image_.indices = flat_.pixels().data();
        RasterForge::blitIndexedScaled(framebuffer, originX_, originY_, image_, colors_, m_zoom, false,
                                       &remap_);
    } else if (m_category == ViewerCategory::Patches &&
               m_index < static_cast<int>(m_catalog.patches().size())) {
        const Graphics::Patch& patch_ = m_catalog.patches()[static_cast<std::size_t>(m_index)];
        std::vector<std::uint8_t> indices_;
        std::vector<std::uint8_t> coverage_;
        patch_.rasterize(indices_, coverage_);
        if (m_checker) {
            fillChecker(framebuffer, originX_, originY_, patch_.width() * m_zoom,
                        patch_.height() * m_zoom);
        }
        RasterForge::IndexedImageView image_;
        image_.width = patch_.width();
        image_.height = patch_.height();
        image_.indices = indices_.data();
        image_.coverage = coverage_.data();
        RasterForge::blitIndexedScaled(framebuffer, originX_, originY_, image_, colors_, m_zoom, true,
                                       &remap_);
    } else if (m_category == ViewerCategory::Textures &&
               m_index < static_cast<int>(m_catalog.textures().size())) {
        const Graphics::WallTexture& texture_ =
            m_catalog.textures()[static_cast<std::size_t>(m_index)];
        std::vector<std::uint8_t> indices_;
        std::vector<std::uint8_t> coverage_;
        texture_.rasterizeRowMajor(indices_, coverage_);
        if (m_checker) {
            fillChecker(framebuffer, originX_, originY_, texture_.width() * m_zoom,
                        texture_.height() * m_zoom);
        }
        RasterForge::IndexedImageView image_;
        image_.width = texture_.width();
        image_.height = texture_.height();
        image_.indices = indices_.data();
        image_.coverage = coverage_.data();
        RasterForge::blitIndexedScaled(framebuffer, originX_, originY_, image_, colors_, m_zoom, true,
                                       &remap_);
    }

    int line_ = framebuffer.height() - 8 - kFontHeight;
    const auto& diagnostics_ = m_catalog.diagnostics();
    const int maxLines_ = 4;
    const int start_ = diagnostics_.size() > static_cast<std::size_t>(maxLines_)
                           ? static_cast<int>(diagnostics_.size()) - maxLines_
                           : 0;
    if (diagnostics_.size() > static_cast<std::size_t>(maxLines_)) {
        drawText(framebuffer, 8, line_, diagnosticBanner(), RasterForge::Color{220, 160, 80, 255});
        line_ -= kFontHeight + 2;
    }
    for (int i_ = start_; i_ < static_cast<int>(diagnostics_.size()); ++i_) {
        const Graphics::Diagnostic& diagnostic_ = diagnostics_[static_cast<std::size_t>(i_)];
        drawText(framebuffer, 8, line_,
                 std::format("{}: {}", diagnostic_.resource, diagnostic_.reason),
                 RasterForge::Color{220, 160, 80, 255});
        line_ -= kFontHeight + 2;
    }
}

std::string ViewerSession::diagnosticBanner() const
{
    const std::size_t count_ = m_catalog.diagnostics().size();
    if (count_ <= 4) {
        return {};
    }
    return std::format("{} diagnostics, showing 4", count_);
}

void ViewerSession::writeDiagnostics() const
{
    for (const Graphics::Diagnostic& diagnostic_ : m_catalog.diagnostics()) {
        std::cerr << std::format("{}: {}\n", diagnostic_.resource, diagnostic_.reason);
    }
}

bool parseViewerArgs(int argc, char** argv, ViewerConfig& config, std::string& error)
{
    for (int i_ = 1; i_ < argc; ++i_) {
        const std::string arg_ = argv[i_];
        auto needValue = [&](const char* name) -> const char* {
            if (i_ + 1 >= argc) {
                error = std::format("missing value for {}", name);
                return nullptr;
            }
            return argv[++i_];
        };

        if (arg_ == "--headless") {
            config.headless = true;
        } else if (arg_ == "--wad") {
            const char* value_ = needValue("--wad");
            if (value_ == nullptr) {
                return false;
            }
            if (config.wadPath.empty()) {
                config.wadPath = value_;
            } else {
                config.extraWads.emplace_back(value_);
            }
        } else if (arg_ == "--output") {
            const char* value_ = needValue("--output");
            if (value_ == nullptr) {
                return false;
            }
            config.outputPath = value_;
        } else if (arg_ == "--frames") {
            const char* value_ = needValue("--frames");
            if (value_ == nullptr || !parseInt(value_, config.frames) || config.frames < 0) {
                error = "invalid --frames";
                return false;
            }
        } else if (arg_ == "--index") {
            const char* value_ = needValue("--index");
            if (value_ == nullptr || !parseInt(value_, config.index) || config.index < 0) {
                error = "invalid --index";
                return false;
            }
        } else if (arg_ == "--category") {
            const char* value_ = needValue("--category");
            if (value_ == nullptr) {
                return false;
            }
            const std::string_view category_(value_);
            if (category_ == "palette" || category_ == "palettes") {
                config.category = ViewerCategory::Palettes;
            } else if (category_ == "flat" || category_ == "flats") {
                config.category = ViewerCategory::Flats;
            } else if (category_ == "patch" || category_ == "patches") {
                config.category = ViewerCategory::Patches;
            } else if (category_ == "texture" || category_ == "textures") {
                config.category = ViewerCategory::Textures;
            } else {
                error = "invalid --category";
                return false;
            }
        } else if (arg_ == "--help") {
            error = "help";
            return false;
        } else if (!arg_.empty() && arg_[0] != '-') {
            if (config.wadPath.empty()) {
                config.wadPath = arg_;
            } else {
                config.extraWads.emplace_back(arg_);
            }
        } else {
            error = std::format("unknown argument: {}", arg_);
            return false;
        }
    }
    if (config.wadPath.empty()) {
        error = "missing WAD path";
        return false;
    }
    return true;
}

} // namespace Obsidian
