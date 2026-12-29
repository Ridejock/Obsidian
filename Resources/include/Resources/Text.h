// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <string>
#include <string_view>

namespace Resources {

// Escape a lump name for diagnostics and listings. Backslash, control bytes,
// and other non-printable bytes become \\ or \xNN. Printable ASCII is unchanged.
[[nodiscard]] std::string escapeLumpName(std::string_view name);

} // namespace Resources
