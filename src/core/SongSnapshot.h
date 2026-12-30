#pragma once

#include "OfflineCache.h"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

namespace navidrome {

struct SongSnapshot {
    std::string              key;
    std::string              stamp;
    std::vector<std::string> pages;
};

inline constexpr const char* kSongSnapshotMagic = "NDSONGS1";

inline bool readSongSnapshot(const std::string& file, SongSnapshot& out) {
    std::ifstream in(offline::fsPath(file), std::ios::binary);
    if (!in) return false;
    const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::size_t at = 0;
    auto line = [&](std::string& v) {
        const std::size_t nl = bytes.find('\n', at);
        if (nl == std::string::npos) return false;
        v = bytes.substr(at, nl - at);
        at = nl + 1;
        return true;
    };
    std::string magic;
    SongSnapshot s;
    if (!line(magic) || magic != kSongSnapshotMagic || !line(s.key) || !line(s.stamp)) return false;
    while (at < bytes.size()) {
        std::string size;
        if (!line(size) || size.empty() || size.find_first_not_of("0123456789") != std::string::npos) return false;
        const unsigned long long len = std::strtoull(size.c_str(), nullptr, 10);
        if (len > bytes.size() - at) return false;
        const std::size_t n = static_cast<std::size_t>(len);
        s.pages.push_back(bytes.substr(at, n));
        at += n;
    }
    out = std::move(s);
    return true;
}

inline bool writeSongSnapshot(const std::string& file, const SongSnapshot& s) {
    if (file.empty() || s.key.find('\n') != std::string::npos || s.stamp.find('\n') != std::string::npos) return false;
    std::error_code ec;
    const auto path = offline::fsPath(file);
    std::filesystem::create_directories(path.parent_path(), ec);
    const auto tmp = offline::fsPath(file + ".tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << kSongSnapshotMagic << '\n' << s.key << '\n' << s.stamp << '\n';
        for (const auto& p : s.pages) out << p.size() << '\n' << p;
        if (!out) return false;
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) std::filesystem::remove(tmp, ec);
    return !ec;
}

}
