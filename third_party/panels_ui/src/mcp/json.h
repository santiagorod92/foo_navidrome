#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace pui::mcp {

class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Json() = default;
    Json(std::nullptr_t) {}
    Json(bool b) : m_type(Type::Bool), m_bool(b) {}
    Json(int n) : m_type(Type::Number), m_number(n) {}
    Json(long long n) : m_type(Type::Number), m_number((double)n) {}
    Json(double n) : m_type(Type::Number), m_number(n) {}
    Json(const char* s) : m_type(Type::String), m_string(s) {}
    Json(std::string s) : m_type(Type::String), m_string(std::move(s)) {}

    static Json array() { Json j; j.m_type = Type::Array; return j; }
    static Json object() { Json j; j.m_type = Type::Object; return j; }

    Type type() const { return m_type; }
    bool is_null() const { return m_type == Type::Null; }
    bool is_bool() const { return m_type == Type::Bool; }
    bool is_number() const { return m_type == Type::Number; }
    bool is_string() const { return m_type == Type::String; }
    bool is_array() const { return m_type == Type::Array; }
    bool is_object() const { return m_type == Type::Object; }

    bool as_bool(bool fallback = false) const { return is_bool() ? m_bool : fallback; }
    double as_number(double fallback = 0) const { return is_number() ? m_number : fallback; }
    const std::string& as_string() const;

    bool has(std::string_view key) const;
    const Json& operator[](std::string_view key) const;
    Json& set(std::string key, Json value);
    Json& push(Json value);
    const std::vector<Json>& items() const { return m_items; }
    const std::vector<std::string>& keys() const { return m_keys; }

    std::string dump() const;
    static bool parse(std::string_view text, Json& out);

private:
    void dump_to(std::string& out) const;

    Type m_type = Type::Null;
    bool m_bool = false;
    double m_number = 0;
    std::string m_string;
    std::vector<std::string> m_keys;
    std::vector<Json> m_items;
};

std::string json_quote(std::string_view s);

}
