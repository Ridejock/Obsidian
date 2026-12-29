// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Graphics/Types.h>

namespace Graphics {

const char* graphicsErrorCodeName(GraphicsErrorCode code)
{
    switch (code) {
    case GraphicsErrorCode::None:
        return "none";
    case GraphicsErrorCode::Truncated:
        return "truncated";
    case GraphicsErrorCode::Malformed:
        return "malformed";
    case GraphicsErrorCode::Overflow:
        return "overflow";
    case GraphicsErrorCode::LimitExceeded:
        return "limit exceeded";
    case GraphicsErrorCode::Unsupported:
        return "unsupported";
    }
    return "unknown";
}

} // namespace Graphics
