#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace navidrome {

struct PathMapping {
    std::string from;
    std::string to;
};

inline bool isPathSeparator(char c) { return c == '/' || c == '\\'; }

inline char asciiLower(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

inline std::string trimPathSpaces(const std::string& s) {
    std::size_t begin = 0;
    std::size_t end = s.size();
    while (begin < end && (s[begin] == ' ' || s[begin] == '\t' || s[begin] == '\r' || s[begin] == '\n')) ++begin;
    while (end > begin && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) --end;
    return s.substr(begin, end - begin);
}

inline std::string stripTrailingPathSeparators(std::string s) {
    while (s.size() > 1 && isPathSeparator(s.back())) s.pop_back();
    return s;
}

inline bool isAbsoluteServerPath(const std::string& path) {
    if (!path.empty() && isPathSeparator(path[0])) return true;
    const char d = asciiLower(path.empty() ? '\0' : path[0]);
    return path.size() >= 2 && path[1] == ':' && d >= 'a' && d <= 'z';
}

inline bool hasParentSegment(const std::string& path) {
    std::size_t start = 0;
    while (start <= path.size()) {
        std::size_t end = start;
        while (end < path.size() && !isPathSeparator(path[end])) ++end;
        if (end - start == 2 && path[start] == '.' && path[start + 1] == '.') return true;
        start = end + 1;
    }
    return false;
}

inline std::string serverPathRoot(const std::string& path) {
    std::size_t i = (path.size() >= 2 && path[1] == ':') ? 2 : 0;
    while (i < path.size() && isPathSeparator(path[i])) ++i;
    while (i < path.size() && !isPathSeparator(path[i])) ++i;
    return path.substr(0, i);
}

inline bool pathPrefixMatches(const std::string& path, const std::string& prefix, bool windows) {
    if (path.size() < prefix.size()) return false;
    for (std::size_t i = 0; i < prefix.size(); ++i) {
        const char a = windows ? asciiLower(path[i]) : path[i];
        const char b = windows ? asciiLower(prefix[i]) : prefix[i];
        if (a != b) return false;
    }
    return true;
}

inline std::vector<PathMapping> parsePathMappings(const std::string& text) {
    std::vector<PathMapping> out;
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t end = start;
        while (end < text.size() && text[end] != '\n' && text[end] != '\r') ++end;
        const std::string line = trimPathSpaces(text.substr(start, end - start));
        if (!line.empty() && line[0] != '#') {
            const std::size_t equals = line.find('=');
            if (equals != std::string::npos) {
                PathMapping m;
                m.from = stripTrailingPathSeparators(trimPathSpaces(line.substr(0, equals)));
                m.to = stripTrailingPathSeparators(trimPathSpaces(line.substr(equals + 1)));
                if (!m.to.empty()) out.push_back(m);
            }
        }
        if (end >= text.size()) break;
        start = (text[end] == '\r' && end + 1 < text.size() && text[end + 1] == '\n') ? end + 2 : end + 1;
    }
    std::stable_sort(out.begin(), out.end(), [](const PathMapping& a, const PathMapping& b) {
        return a.from.size() > b.from.size();
    });
    return out;
}

inline std::string mapMediaPath(const std::string& serverPath,
                                const std::vector<PathMapping>& mappings,
                                bool windows) {
    for (const auto& m : mappings) {
        if (m.from.empty() && (serverPath.empty() || isAbsoluteServerPath(serverPath))) continue;
        if (!pathPrefixMatches(serverPath, m.from, windows)) continue;
        const bool rootMapping = m.from.size() == 1 && isPathSeparator(m.from[0]);
        if (!rootMapping && !m.from.empty() && serverPath.size() > m.from.size()
            && !isPathSeparator(serverPath[m.from.size()]))
            continue;
        std::string rest = serverPath.substr(m.from.size());
        while (!rest.empty() && isPathSeparator(rest.front())) rest.erase(rest.begin());
        if (hasParentSegment(rest)) return {};
        std::string local = m.to;
        if (windows) {
            for (char& c : local) if (c == '/') c = '\\';
            for (char& c : rest) if (c == '/') c = '\\';
        }
        if (!rest.empty()) {
            if (!local.empty() && !isPathSeparator(local.back()))
                local.push_back(windows ? '\\' : '/');
            local += rest;
        }
        return local;
    }
    return {};
}

}
