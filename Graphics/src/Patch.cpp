// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Graphics/Patch.h>

#include "CheckedSize.h"

#include <Resources/BinaryReader.h>

#include <format>
#include <limits>
#include <unordered_map>

namespace Graphics {
namespace {

void setError(GraphicsError& error, GraphicsErrorCode code, std::size_t offset, std::string reason)
{
    error.code = code;
    error.offset = offset;
    error.reason = std::move(reason);
}

[[nodiscard]] bool decodeColumn(std::span<const std::byte> data, std::uint32_t offset, int height,
                                PatchColumn& column, GraphicsError& error)
{
    if (offset >= data.size()) {
        setError(error, GraphicsErrorCode::Malformed, offset, "column offset is outside the patch");
        return false;
    }

    Resources::BinaryReader reader_(data);
    if (!reader_.seek(offset)) {
        setError(error, GraphicsErrorCode::Malformed, offset, "column offset is outside the patch");
        return false;
    }

    int previousTop_ = -1;
    while (true) {
        const std::size_t postOffset_ = reader_.position();
        std::uint8_t topDelta_ = 0;
        if (!reader_.readU8(topDelta_)) {
            setError(error, GraphicsErrorCode::Truncated, postOffset_, "truncated patch column");
            return false;
        }
        if (topDelta_ == 0xffu) {
            break;
        }

        std::uint8_t length_ = 0;
        std::uint8_t padBefore_ = 0;
        if (!reader_.readU8(length_) || !reader_.readU8(padBefore_)) {
            setError(error, GraphicsErrorCode::Truncated, postOffset_, "truncated patch post header");
            return false;
        }
        (void)padBefore_;

        if (static_cast<int>(topDelta_) >= height) {
            setError(error, GraphicsErrorCode::Malformed, postOffset_,
                     "post topdelta is outside the patch height");
            return false;
        }
        if (static_cast<int>(topDelta_) + static_cast<int>(length_) > height) {
            setError(error, GraphicsErrorCode::Malformed, postOffset_,
                     "post length extends past the patch height");
            return false;
        }
        if (previousTop_ >= 0 && static_cast<int>(topDelta_) <= previousTop_) {
            setError(error, GraphicsErrorCode::Unsupported, postOffset_,
                     "tall-patch wrap encoding is not supported");
            return false;
        }

        PatchPost post_;
        post_.topDelta = topDelta_;
        post_.pixels.resize(length_);
        for (std::uint8_t i_ = 0; i_ < length_; ++i_) {
            std::uint8_t pixel_ = 0;
            if (!reader_.readU8(pixel_)) {
                setError(error, GraphicsErrorCode::Truncated, reader_.position(),
                         "truncated patch post pixels");
                return false;
            }
            post_.pixels[i_] = pixel_;
        }
        std::uint8_t padAfter_ = 0;
        if (!reader_.readU8(padAfter_)) {
            setError(error, GraphicsErrorCode::Truncated, reader_.position(),
                     "truncated patch post padding");
            return false;
        }
        (void)padAfter_;
        previousTop_ = static_cast<int>(topDelta_);
        column.posts.push_back(std::move(post_));
    }
    return true;
}

} // namespace

std::optional<Patch> Patch::decode(std::span<const std::byte> data, GraphicsError& error,
                                   GraphicsLimits limits, std::string name)
{
    error = GraphicsError{};
    if (data.size() > limits.maxPatchBytes) {
        setError(error, GraphicsErrorCode::LimitExceeded, 0, "patch exceeds the configured size limit");
        return std::nullopt;
    }
    if (data.size() < 8) {
        setError(error, GraphicsErrorCode::Truncated, data.size(), "truncated patch header");
        return std::nullopt;
    }

    Resources::BinaryReader reader_(data);
    std::int16_t width_ = 0;
    std::int16_t height_ = 0;
    std::int16_t left_ = 0;
    std::int16_t top_ = 0;
    if (!reader_.readI16LE(width_) || !reader_.readI16LE(height_) || !reader_.readI16LE(left_) ||
        !reader_.readI16LE(top_)) {
        setError(error, GraphicsErrorCode::Truncated, 0, "truncated patch header");
        return std::nullopt;
    }
    if (width_ <= 0 || height_ <= 0) {
        setError(error, GraphicsErrorCode::Malformed, 0, "patch dimensions must be positive");
        return std::nullopt;
    }
    if (width_ > limits.maxPatchWidth || height_ > limits.maxPatchHeight) {
        setError(error, GraphicsErrorCode::LimitExceeded, 0,
                 "patch dimensions exceed the configured limit");
        return std::nullopt;
    }

    const auto widthSize_ = static_cast<std::size_t>(width_);
    if (mulWouldOverflow(widthSize_, 4u)) {
        setError(error, GraphicsErrorCode::Overflow, 8, "column offset table overflow");
        return std::nullopt;
    }
    const std::size_t tableBytes_ = widthSize_ * 4u;
    if (addWouldOverflow(8u, tableBytes_) || 8u + tableBytes_ > data.size()) {
        setError(error, GraphicsErrorCode::Truncated, 8, "truncated patch column offset table");
        return std::nullopt;
    }

    std::vector<std::uint32_t> offsets_(widthSize_);
    for (std::size_t i_ = 0; i_ < widthSize_; ++i_) {
        if (!reader_.readU32LE(offsets_[i_])) {
            setError(error, GraphicsErrorCode::Truncated, reader_.position(),
                     "truncated patch column offset");
            return std::nullopt;
        }
        if (offsets_[i_] < 8u + tableBytes_ || offsets_[i_] >= data.size()) {
            setError(error, GraphicsErrorCode::Malformed, 8u + i_ * 4u,
                     std::format("column {} offset {} is invalid", i_, offsets_[i_]));
            return std::nullopt;
        }
    }

    auto columnBytes = [](const PatchColumn& column) -> std::size_t {
        std::size_t bytes_ = sizeof(PatchColumn);
        for (const PatchPost& post_ : column.posts) {
            if (addWouldOverflow(bytes_, sizeof(PatchPost)) ||
                addWouldOverflow(bytes_ + sizeof(PatchPost), post_.pixels.size())) {
                return std::numeric_limits<std::size_t>::max();
            }
            bytes_ += sizeof(PatchPost) + post_.pixels.size();
        }
        return bytes_;
    };

    if (mulWouldOverflow(widthSize_, sizeof(PatchColumn)) ||
        widthSize_ * sizeof(PatchColumn) > limits.maxDecodedPatchBytes) {
        setError(error, GraphicsErrorCode::LimitExceeded, 0,
                 "decoded patch exceeds the configured byte limit");
        return std::nullopt;
    }

    Patch patch_;
    patch_.m_name = std::move(name);
    patch_.m_width = width_;
    patch_.m_height = height_;
    patch_.m_leftOffset = left_;
    patch_.m_topOffset = top_;
    patch_.m_columns.resize(widthSize_);

    std::size_t used_ = widthSize_ * sizeof(PatchColumn);
    std::unordered_map<std::uint32_t, PatchColumn> decoded_;
    for (std::size_t i_ = 0; i_ < widthSize_; ++i_) {
        const auto found_ = decoded_.find(offsets_[i_]);
        PatchColumn column_;
        if (found_ != decoded_.end()) {
            column_ = found_->second;
        } else if (!decodeColumn(data, offsets_[i_], height_, column_, error)) {
            return std::nullopt;
        } else {
            decoded_.emplace(offsets_[i_], column_);
        }
        const std::size_t bytes_ = columnBytes(column_);
        if (bytes_ == std::numeric_limits<std::size_t>::max() || addWouldOverflow(used_, bytes_) ||
            used_ + bytes_ > limits.maxDecodedPatchBytes) {
            setError(error, GraphicsErrorCode::LimitExceeded, offsets_[i_],
                     "decoded patch exceeds the configured byte limit");
            return std::nullopt;
        }
        used_ += bytes_;
        patch_.m_columns[i_] = std::move(column_);
    }
    return patch_;
}

const PatchColumn* Patch::column(int x) const
{
    if (x < 0 || x >= m_width) {
        return nullptr;
    }
    return &m_columns[static_cast<std::size_t>(x)];
}

std::optional<std::uint8_t> Patch::pixel(int x, int y) const
{
    const PatchColumn* column_ = column(x);
    if (column_ == nullptr || y < 0 || y >= m_height) {
        return std::nullopt;
    }
    for (const PatchPost& post_ : column_->posts) {
        const int top_ = post_.topDelta;
        const int end_ = top_ + static_cast<int>(post_.pixels.size());
        if (y >= top_ && y < end_) {
            return post_.pixels[static_cast<std::size_t>(y - top_)];
        }
    }
    return std::nullopt;
}

void Patch::rasterize(std::vector<std::uint8_t>& indices, std::vector<std::uint8_t>& coverage) const
{
    const std::size_t count_ =
        static_cast<std::size_t>(m_width) * static_cast<std::size_t>(m_height);
    indices.assign(count_, 0);
    coverage.assign(count_, 0);
    for (int x_ = 0; x_ < m_width; ++x_) {
        for (const PatchPost& post_ : m_columns[static_cast<std::size_t>(x_)].posts) {
            for (std::size_t i_ = 0; i_ < post_.pixels.size(); ++i_) {
                const int y_ = static_cast<int>(post_.topDelta) + static_cast<int>(i_);
                const std::size_t offset_ = static_cast<std::size_t>(y_) * static_cast<std::size_t>(m_width) +
                                            static_cast<std::size_t>(x_);
                indices[offset_] = post_.pixels[i_];
                coverage[offset_] = 1;
            }
        }
    }
}

} // namespace Graphics
