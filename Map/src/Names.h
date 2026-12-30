// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace Map {

[[nodiscard]] inline char asciiLower(char ch)
{
    if (ch >= 'A' && ch <= 'Z') {
        return static_cast<char>(ch - 'A' + 'a');
    }
    return ch;
}

[[nodiscard]] inline char asciiUpper(char ch)
{
    if (ch >= 'a' && ch <= 'z') {
        return static_cast<char>(ch - 'a' + 'A');
    }
    return ch;
}

[[nodiscard]] inline bool namesEqualIgnoreCase(std::string_view lhs, std::string_view rhs)
{
    if (lhs.size() != rhs.size()) {
        return false;
    }
    for (std::size_t i_ = 0; i_ < lhs.size(); ++i_) {
        if (asciiLower(lhs[i_]) != asciiLower(rhs[i_])) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] inline std::string asciiUpperCopy(std::string_view name)
{
    std::string out_;
    out_.resize(name.size());
    for (std::size_t i_ = 0; i_ < name.size(); ++i_) {
        out_[i_] = asciiUpper(name[i_]);
    }
    return out_;
}

[[nodiscard]] inline std::string decodeName8(const std::byte* bytes)
{
    std::string name_;
    name_.reserve(8);
    for (std::size_t i_ = 0; i_ < 8; ++i_) {
        const char ch_ = static_cast<char>(bytes[i_]);
        if (ch_ == '\0') {
            break;
        }
        name_.push_back(ch_);
    }
    return name_;
}

[[nodiscard]] inline bool isDigits(std::string_view text)
{
    if (text.empty()) {
        return false;
    }
    for (char ch_ : text) {
        if (ch_ < '0' || ch_ > '9') {
            return false;
        }
    }
    return true;
}

} // namespace Map
