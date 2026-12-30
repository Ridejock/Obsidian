// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Json.h"

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>

namespace Content {
namespace {

class Parser {
public:
    Parser(std::string_view text, JsonLimits limits) : m_text(text), m_limits(limits) {}

    JsonParse parse()
    {
        JsonParse result_;
        if (m_text.size() > m_limits.maxBytes) {
            result_.ok = false;
            result_.path = "$";
            result_.reason = "document exceeds maximum size";
            return result_;
        }
        skip();
        if (!parseValue(result_.value, "$")) {
            result_.ok = false;
            result_.path = m_path;
            result_.reason = m_reason;
            return result_;
        }
        skip();
        if (m_pos != m_text.size()) {
            result_.ok = false;
            result_.path = "$";
            result_.reason = "trailing garbage after JSON value";
            return result_;
        }
        result_.ok = true;
        return result_;
    }

private:

    [[nodiscard]] static bool jsonSpace(char ch)
    {
        return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
    }

    void skip()
    {
        while (m_pos < m_text.size() && jsonSpace(m_text[m_pos])) {
            ++m_pos;
        }
    }

    bool enterDepth(const std::string& path)
    {
        if (m_depth >= m_limits.maxDepth) {
            return fail(path, "maximum nesting depth exceeded");
        }
        ++m_depth;
        return true;
    }

    bool fail(std::string path, std::string reason)
    {
        m_path = std::move(path);
        m_reason = std::move(reason);
        return false;
    }

    bool parseValue(JsonValue& out, const std::string& path)
    {
        skip();
        if (m_pos >= m_text.size()) {
            return fail(path, "unexpected end of input");
        }
        const char ch_ = m_text[m_pos];
        if (ch_ == '{') {
            return parseObject(out, path);
        }
        if (ch_ == '[') {
            return parseArray(out, path);
        }
        if (ch_ == '"') {
            std::string text_;
            if (!parseString(text_, path)) {
                return false;
            }
            out.data = std::move(text_);
            return true;
        }
        if (ch_ == 't' || ch_ == 'f') {
            return parseBool(out, path);
        }
        if (ch_ == 'n') {
            return parseNull(out, path);
        }
        if (ch_ == '-' || std::isdigit(static_cast<unsigned char>(ch_)) != 0) {
            return parseNumber(out, path);
        }
        if (startsWith("NaN") || startsWith("Inf") || startsWith("Infinity") ||
            startsWith("-Inf") || startsWith("-Infinity")) {
            return fail(path, "NaN and infinity are not allowed");
        }
        return fail(path, "unexpected character");
    }

    bool parseObject(JsonValue& out, const std::string& path)
    {
        if (!enterDepth(path)) {
            return false;
        }
        ++m_pos;
        JsonObject object_;
        skip();
        if (m_pos < m_text.size() && m_text[m_pos] == '}') {
            ++m_pos;
            --m_depth;
            out.data = std::move(object_);
            return true;
        }
        while (true) {
            skip();
            std::string key_;
            if (!parseString(key_, path)) {
                return false;
            }
            skip();
            if (m_pos >= m_text.size() || m_text[m_pos] != ':') {
                return fail(path, "expected ':' after object key");
            }
            ++m_pos;
            JsonValue value_;
            const std::string child_ = path + "." + key_;
            if (!parseValue(value_, child_)) {
                return false;
            }
            if (object_.size() >= m_limits.maxObject) {
                return fail(path, "object exceeds maximum member count");
            }
            if (!object_.emplace(key_, std::move(value_)).second) {
                return fail(child_, "duplicate object key");
            }
            skip();
            if (m_pos >= m_text.size()) {
                return fail(path, "unterminated object");
            }
            if (m_text[m_pos] == ',') {
                ++m_pos;
                continue;
            }
            if (m_text[m_pos] == '}') {
                ++m_pos;
                --m_depth;
                out.data = std::move(object_);
                return true;
            }
            return fail(path, "expected ',' or '}' in object");
        }
    }

    bool parseArray(JsonValue& out, const std::string& path)
    {
        if (!enterDepth(path)) {
            return false;
        }
        ++m_pos;
        JsonArray array_;
        skip();
        if (m_pos < m_text.size() && m_text[m_pos] == ']') {
            ++m_pos;
            --m_depth;
            out.data = std::move(array_);
            return true;
        }
        int index_ = 0;
        while (true) {
            JsonValue value_;
            const std::string child_ = path + "[" + std::to_string(index_) + "]";
            if (!parseValue(value_, child_)) {
                return false;
            }
            if (array_.size() >= m_limits.maxArray) {
                return fail(path, "array exceeds maximum length");
            }
            array_.push_back(std::move(value_));
            ++index_;
            skip();
            if (m_pos >= m_text.size()) {
                return fail(path, "unterminated array");
            }
            if (m_text[m_pos] == ',') {
                ++m_pos;
                continue;
            }
            if (m_text[m_pos] == ']') {
                ++m_pos;
                --m_depth;
                out.data = std::move(array_);
                return true;
            }
            return fail(path, "expected ',' or ']' in array");
        }
    }

    bool parseString(std::string& out, const std::string& path)
    {
        skip();
        if (m_pos >= m_text.size() || m_text[m_pos] != '"') {
            return fail(path, "expected string");
        }
        ++m_pos;
        out.clear();
        while (m_pos < m_text.size()) {
            const char ch_ = m_text[m_pos++];
            if (ch_ == '"') {
                return true;
            }
            if (static_cast<unsigned char>(ch_) < 0x20) {
                return fail(path, "unescaped control character in string");
            }
            if (ch_ != '\\') {
                out.push_back(ch_);
                continue;
            }
            if (m_pos >= m_text.size()) {
                return fail(path, "unterminated escape");
            }
            const char esc_ = m_text[m_pos++];
            switch (esc_) {
            case '"':
            case '\\':
            case '/':
                out.push_back(esc_);
                break;
            case 'b':
                out.push_back('\b');
                break;
            case 'f':
                out.push_back('\f');
                break;
            case 'n':
                out.push_back('\n');
                break;
            case 'r':
                out.push_back('\r');
                break;
            case 't':
                out.push_back('\t');
                break;
            case 'u': {
                std::uint32_t unit_ = 0;
                if (!parseHex4(unit_, path)) {
                    return false;
                }
                if (unit_ >= 0xD800 && unit_ <= 0xDBFF) {
                    if (m_pos + 1 >= m_text.size() || m_text[m_pos] != '\\' ||
                        m_text[m_pos + 1] != 'u') {
                        return fail(path, "unpaired UTF-16 surrogate");
                    }
                    m_pos += 2;
                    std::uint32_t low_ = 0;
                    if (!parseHex4(low_, path)) {
                        return false;
                    }
                    if (low_ < 0xDC00 || low_ > 0xDFFF) {
                        return fail(path, "unpaired UTF-16 surrogate");
                    }
                    unit_ = 0x10000u + (((unit_ - 0xD800u) << 10) | (low_ - 0xDC00u));
                } else if (unit_ >= 0xDC00 && unit_ <= 0xDFFF) {
                    return fail(path, "unpaired UTF-16 surrogate");
                }
                appendUtf8(out, unit_);
                break;
            }
            default:
                return fail(path, "unsupported string escape");
            }
        }
        return fail(path, "unterminated string");
    }

    bool parseBool(JsonValue& out, const std::string& path)
    {
        if (startsWith("true")) {
            m_pos += 4;
            out.data = true;
            return true;
        }
        if (startsWith("false")) {
            m_pos += 5;
            out.data = false;
            return true;
        }
        return fail(path, "invalid boolean");
    }

    bool parseNull(JsonValue& out, const std::string& path)
    {
        if (!startsWith("null")) {
            return fail(path, "invalid null");
        }
        m_pos += 4;
        out.data = nullptr;
        return true;
    }

    bool parseNumber(JsonValue& out, const std::string& path)
    {
        const std::size_t start_ = m_pos;
        if (m_text[m_pos] == '-') {
            ++m_pos;
        }
        if (m_pos >= m_text.size() || std::isdigit(static_cast<unsigned char>(m_text[m_pos])) == 0) {
            return fail(path, "invalid number");
        }
        if (m_text[m_pos] == '0') {
            ++m_pos;
        } else {
            while (m_pos < m_text.size() &&
                   std::isdigit(static_cast<unsigned char>(m_text[m_pos])) != 0) {
                ++m_pos;
            }
        }
        if (m_pos < m_text.size() && m_text[m_pos] == '.') {
            ++m_pos;
            if (m_pos >= m_text.size() ||
                std::isdigit(static_cast<unsigned char>(m_text[m_pos])) == 0) {
                return fail(path, "invalid fraction");
            }
            while (m_pos < m_text.size() &&
                   std::isdigit(static_cast<unsigned char>(m_text[m_pos])) != 0) {
                ++m_pos;
            }
        }
        if (m_pos < m_text.size() && (m_text[m_pos] == 'e' || m_text[m_pos] == 'E')) {
            ++m_pos;
            if (m_pos < m_text.size() && (m_text[m_pos] == '+' || m_text[m_pos] == '-')) {
                ++m_pos;
            }
            if (m_pos >= m_text.size() ||
                std::isdigit(static_cast<unsigned char>(m_text[m_pos])) == 0) {
                return fail(path, "invalid exponent");
            }
            while (m_pos < m_text.size() &&
                   std::isdigit(static_cast<unsigned char>(m_text[m_pos])) != 0) {
                ++m_pos;
            }
        }
        const std::string token_(m_text.substr(start_, m_pos - start_));
        char* end_ = nullptr;
        const double value_ = std::strtod(token_.c_str(), &end_);
        if (end_ == token_.c_str() || !std::isfinite(value_)) {
            return fail(path, "number is not finite");
        }
        out.data = value_;
        return true;
    }

    [[nodiscard]] bool startsWith(std::string_view token) const
    {
        return m_text.substr(m_pos, token.size()) == token;
    }

    bool parseHex4(std::uint32_t& out, const std::string& path)
    {
        if (m_pos + 4 > m_text.size()) {
            return fail(path, "truncated \\u escape");
        }
        out = 0;
        for (int i_ = 0; i_ < 4; ++i_) {
            const char ch_ = m_text[m_pos++];
            out <<= 4;
            if (ch_ >= '0' && ch_ <= '9') {
                out |= static_cast<std::uint32_t>(ch_ - '0');
            } else if (ch_ >= 'a' && ch_ <= 'f') {
                out |= static_cast<std::uint32_t>(ch_ - 'a' + 10);
            } else if (ch_ >= 'A' && ch_ <= 'F') {
                out |= static_cast<std::uint32_t>(ch_ - 'A' + 10);
            } else {
                return fail(path, "invalid \\u escape");
            }
        }
        return true;
    }

    static void appendUtf8(std::string& out, std::uint32_t unit)
    {
        if (unit <= 0x7F) {
            out.push_back(static_cast<char>(unit));
        } else if (unit <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (unit >> 6)));
            out.push_back(static_cast<char>(0x80 | (unit & 0x3F)));
        } else if (unit <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (unit >> 12)));
            out.push_back(static_cast<char>(0x80 | ((unit >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (unit & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (unit >> 18)));
            out.push_back(static_cast<char>(0x80 | ((unit >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((unit >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (unit & 0x3F)));
        }
    }

    std::string_view m_text;
    JsonLimits m_limits;
    std::size_t m_pos = 0;
    int m_depth = 0;
    std::string m_path;
    std::string m_reason;
};

} // namespace

JsonParse parseJson(std::string_view text, JsonLimits limits)
{
    return Parser(text, limits).parse();
}

} // namespace Content
