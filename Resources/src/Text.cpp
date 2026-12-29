// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Resources/Text.h>

#include <cstdio>

namespace Resources {

std::string escapeLumpName(std::string_view name)
{
    std::string out_;
    out_.reserve(name.size());
    for (const char raw_ : name) {
        const auto ch_ = static_cast<unsigned char>(raw_);
        if (ch_ == static_cast<unsigned char>('\\')) {
            out_ += "\\\\";
        } else if (ch_ >= 32 && ch_ <= 126) {
            out_.push_back(static_cast<char>(ch_));
        } else {
            char buf_[5];
            std::snprintf(buf_, sizeof(buf_), "\\x%02X", static_cast<unsigned>(ch_));
            out_ += buf_;
        }
    }
    return out_;
}

} // namespace Resources
