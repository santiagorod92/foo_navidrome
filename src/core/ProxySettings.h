#pragma once

#include <cctype>
#include <cstdint>
#include <string>

namespace navidrome {

enum class ProxyMode { None, System, Custom };

struct ProxyConfig {
    ProxyMode   mode = ProxyMode::System;
    std::string host;
    int         port = 0;
    std::string username;
    std::string password;
    bool        invalidAddress = false;

    bool hasCredentials() const { return !username.empty(); }
    std::string hostPort() const {
        const std::string h = host.find(':') != std::string::npos ? "[" + host + "]" : host;
        return h + ":" + std::to_string(port);
    }
};

inline constexpr const char* kFb2kProxyModeKey    = "cfg_var.2E0D3BBF-AA33-4455-8881-BF90D55A7128";
inline constexpr const char* kFb2kProxyAddressKey = "cfg_var.39B672B5-5B5C-46F7-9F66-40DE129513B4";
inline constexpr std::int64_t kFb2kProxyModeNone   = 0;
inline constexpr std::int64_t kFb2kProxyModeCustom = 1;
inline constexpr std::int64_t kFb2kProxyModeSystem = 2;

namespace proxy_detail {

inline std::string trim(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

inline int parsePort(const std::string& s) {
    if (s.empty() || s.size() > 5) return -1;
    int v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return -1;
        v = v * 10 + (c - '0');
    }
    return v >= 1 && v <= 65535 ? v : -1;
}

}

inline ProxyConfig parseProxyConfig(std::int64_t mode, const std::string& address) {
    ProxyConfig out;
    if (mode == kFb2kProxyModeNone) {
        out.mode = ProxyMode::None;
        return out;
    }
    if (mode != kFb2kProxyModeCustom) return out;

    out.mode = ProxyMode::Custom;
    std::string a = proxy_detail::trim(address);
    const size_t scheme = a.find("://");
    if (scheme != std::string::npos) a = a.substr(scheme + 3);
    const size_t slash = a.find('/');
    if (slash != std::string::npos) a = a.substr(0, slash);

    const size_t at = a.rfind('@');
    if (at != std::string::npos) {
        const std::string creds = a.substr(0, at);
        a = a.substr(at + 1);
        const size_t colon = creds.find(':');
        out.username = creds.substr(0, colon);
        if (colon != std::string::npos) out.password = creds.substr(colon + 1);
    }

    std::string portText;
    if (!a.empty() && a.front() == '[') {
        const size_t close = a.find(']');
        if (close == std::string::npos) a.clear();
        else {
            const std::string rest = a.substr(close + 1);
            if (!rest.empty() && rest.front() == ':') portText = rest.substr(1);
            else if (!rest.empty()) portText = "x";
            a = a.substr(1, close - 1);
        }
    } else {
        const size_t colon = a.find(':');
        if (colon != std::string::npos) {
            if (a.find(':', colon + 1) != std::string::npos) a.clear();
            else {
                portText = a.substr(colon + 1);
                a = a.substr(0, colon);
            }
        }
    }

    out.host = a;
    out.port = portText.empty() ? 80 : proxy_detail::parsePort(portText);
    if (out.host.empty() || out.port < 0) {
        out = ProxyConfig{};
        out.mode = ProxyMode::None;
        out.invalidAddress = true;
    }
    return out;
}

inline std::string describeProxy(const ProxyConfig& p) {
    if (p.invalidAddress) return "custom address invalid, connecting directly";
    switch (p.mode) {
        case ProxyMode::None:   return "none";
        case ProxyMode::System: return "system";
        case ProxyMode::Custom: return std::string("custom") + (p.hasCredentials() ? ", with credentials" : "");
    }
    return "system";
}

inline std::string proxySessionKey(const ProxyConfig& p) {
    std::string key = describeProxy(p);
    if (p.mode == ProxyMode::Custom) key += "|" + p.hostPort() + "|" + p.username + "|" + p.password;
    return key;
}

}
