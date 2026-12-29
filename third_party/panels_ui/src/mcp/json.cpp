#include "json.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace pui::mcp {

namespace {

void append_utf8(std::string& out, unsigned cp) {
    if (cp < 0x80) out += (char)cp;
    else if (cp < 0x800) {
        out += (char)(0xC0 | (cp >> 6));
        out += (char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += (char)(0xE0 | (cp >> 12));
        out += (char)(0x80 | ((cp >> 6) & 0x3F));
        out += (char)(0x80 | (cp & 0x3F));
    } else {
        out += (char)(0xF0 | (cp >> 18));
        out += (char)(0x80 | ((cp >> 12) & 0x3F));
        out += (char)(0x80 | ((cp >> 6) & 0x3F));
        out += (char)(0x80 | (cp & 0x3F));
    }
}

std::size_t utf8_sequence(std::string_view s, std::size_t i) {
    const auto c = (unsigned char)s[i];
    std::size_t n = c >= 0xF0 && c <= 0xF4 ? 4 : c >= 0xE0 ? 3 : c >= 0xC2 && c < 0xE0 ? 2 : 0;
    if (!n || i + n > s.size()) return 0;
    unsigned cp = c & (n == 2 ? 0x1F : n == 3 ? 0x0F : 0x07);
    for (std::size_t k = 1; k < n; ++k) {
        const auto b = (unsigned char)s[i + k];
        if ((b & 0xC0) != 0x80) return 0;
        cp = (cp << 6) | (b & 0x3F);
    }
    if ((n == 3 && (cp < 0x800 || (cp >= 0xD800 && cp < 0xE000))) || (n == 4 && (cp < 0x10000 || cp > 0x10FFFF))) return 0;
    return n;
}

void quote_to(std::string& out, std::string_view s) {
    static const char* hex = "0123456789abcdef";
    out += '"';
    for (std::size_t i = 0; i < s.size();) {
        const auto c = (unsigned char)s[i];
        if (c >= 0x80) {
            if (const std::size_t n = utf8_sequence(s, i)) {
                out.append(s.substr(i, n));
                i += n;
            } else {
                out += "\xEF\xBF\xBD";
                ++i;
            }
            continue;
        }
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        default:
            if (c < 0x20) {
                out += "\\u00";
                out += hex[c >> 4];
                out += hex[c & 15];
            } else out += (char)c;
        }
        ++i;
    }
    out += '"';
}

struct Parser {
    std::string_view s;
    std::size_t i = 0;
    int depth = 0;

    void ws() {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) ++i;
    }
    bool literal(std::string_view word) {
        if (s.substr(i, word.size()) != word) return false;
        i += word.size();
        return true;
    }
    bool hex4(unsigned& out) {
        if (i + 4 > s.size()) return false;
        out = 0;
        for (int k = 0; k < 4; ++k) {
            const char c = s[i++];
            out <<= 4;
            if (c >= '0' && c <= '9') out |= (unsigned)(c - '0');
            else if (c >= 'a' && c <= 'f') out |= (unsigned)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') out |= (unsigned)(c - 'A' + 10);
            else return false;
        }
        return true;
    }
    bool string(std::string& out) {
        if (i >= s.size() || s[i] != '"') return false;
        ++i;
        while (i < s.size()) {
            const char c = s[i++];
            if (c == '"') return true;
            if ((unsigned char)c < 0x20) return false;
            if (c != '\\') {
                out += c;
                continue;
            }
            if (i >= s.size()) return false;
            switch (s[i++]) {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                unsigned cp;
                if (!hex4(cp)) return false;
                if (cp >= 0xD800 && cp < 0xDC00) {
                    unsigned lo;
                    if (!literal("\\u") || !hex4(lo) || lo < 0xDC00 || lo >= 0xE000) return false;
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                } else if (cp >= 0xDC00 && cp < 0xE000) return false;
                append_utf8(out, cp);
                break;
            }
            default: return false;
            }
        }
        return false;
    }
    bool number(Json& out) {
        const std::size_t start = i;
        if (i < s.size() && s[i] == '-') ++i;
        if (i >= s.size() || s[i] < '0' || s[i] > '9') return false;
        while (i < s.size() && ((s[i] >= '0' && s[i] <= '9') || s[i] == '.' || s[i] == 'e' || s[i] == 'E' || s[i] == '+' || s[i] == '-')) ++i;
        const std::string text(s.substr(start, i - start));
        char* end = nullptr;
        const double v = std::strtod(text.c_str(), &end);
        if (end != text.c_str() + text.size() || !std::isfinite(v)) return false;
        out = Json(v);
        return true;
    }
    bool value(Json& out) {
        if (++depth > 128) return false;
        ws();
        if (i >= s.size()) return false;
        bool ok = false;
        const char c = s[i];
        if (c == '{') {
            ++i;
            out = Json::object();
            ws();
            if (i < s.size() && s[i] == '}') {
                ++i;
                ok = true;
            } else
                while (true) {
                    std::string key;
                    Json v;
                    ws();
                    if (!string(key)) break;
                    ws();
                    if (i >= s.size() || s[i++] != ':') break;
                    if (!value(v)) break;
                    out.set(std::move(key), std::move(v));
                    ws();
                    if (i < s.size() && s[i] == ',') {
                        ++i;
                        continue;
                    }
                    ok = i < s.size() && s[i++] == '}';
                    break;
                }
        } else if (c == '[') {
            ++i;
            out = Json::array();
            ws();
            if (i < s.size() && s[i] == ']') {
                ++i;
                ok = true;
            } else
                while (true) {
                    Json v;
                    if (!value(v)) break;
                    out.push(std::move(v));
                    ws();
                    if (i < s.size() && s[i] == ',') {
                        ++i;
                        continue;
                    }
                    ok = i < s.size() && s[i++] == ']';
                    break;
                }
        } else if (c == '"') {
            std::string str;
            ok = string(str);
            if (ok) out = Json(std::move(str));
        } else if (literal("true")) {
            out = Json(true);
            ok = true;
        } else if (literal("false")) {
            out = Json(false);
            ok = true;
        } else if (literal("null")) {
            out = Json();
            ok = true;
        } else ok = number(out);
        --depth;
        return ok;
    }
};

}

std::string json_quote(std::string_view s) {
    std::string out;
    quote_to(out, s);
    return out;
}

const std::string& Json::as_string() const {
    static const std::string empty;
    return is_string() ? m_string : empty;
}

bool Json::has(std::string_view key) const {
    for (const auto& k : m_keys)
        if (k == key) return true;
    return false;
}

const Json& Json::operator[](std::string_view key) const {
    static const Json null;
    if (is_object())
        for (std::size_t n = 0; n < m_keys.size(); ++n)
            if (m_keys[n] == key) return m_items[n];
    return null;
}

Json& Json::set(std::string key, Json value) {
    if (!is_object()) *this = object();
    for (std::size_t n = 0; n < m_keys.size(); ++n)
        if (m_keys[n] == key) {
            m_items[n] = std::move(value);
            return *this;
        }
    m_keys.push_back(std::move(key));
    m_items.push_back(std::move(value));
    return *this;
}

Json& Json::push(Json value) {
    if (!is_array()) *this = array();
    m_items.push_back(std::move(value));
    return *this;
}

std::string Json::dump() const {
    std::string out;
    dump_to(out);
    return out;
}

void Json::dump_to(std::string& out) const {
    switch (m_type) {
    case Type::Null: out += "null"; break;
    case Type::Bool: out += m_bool ? "true" : "false"; break;
    case Type::Number: {
        char buf[32];
        if (std::floor(m_number) == m_number && std::fabs(m_number) < 9007199254740992.0) std::snprintf(buf, sizeof buf, "%lld", (long long)m_number);
        else std::snprintf(buf, sizeof buf, "%.17g", m_number);
        out += buf;
        break;
    }
    case Type::String: quote_to(out, m_string); break;
    case Type::Array:
        out += '[';
        for (std::size_t n = 0; n < m_items.size(); ++n) {
            if (n) out += ',';
            m_items[n].dump_to(out);
        }
        out += ']';
        break;
    case Type::Object:
        out += '{';
        for (std::size_t n = 0; n < m_items.size(); ++n) {
            if (n) out += ',';
            quote_to(out, m_keys[n]);
            out += ':';
            m_items[n].dump_to(out);
        }
        out += '}';
        break;
    }
}

bool Json::parse(std::string_view text, Json& out) {
    Parser p{ text };
    Json v;
    if (!p.value(v)) return false;
    p.ws();
    if (p.i != text.size()) return false;
    out = std::move(v);
    return true;
}

}
