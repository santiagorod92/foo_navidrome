#pragma once

#include "OfflineCache.h"
#include "SubsonicModels.h"
#include "TrackUri.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace navidrome {

inline std::string libraryRoot(const std::string& path) {
    static const std::string scheme = "navidrome://";
    if (path.compare(0, scheme.size(), scheme) != 0) return std::string();
    if (path.compare(0, scheme.size() + 6, scheme + "track/") == 0) return std::string();
    const std::size_t slash = path.find('/', scheme.size());
    return (slash == std::string::npos ? path : path.substr(0, slash)) + "/";
}

inline bool isLibraryRoot(const std::string& path) {
    const std::string root = libraryRoot(path);
    if (root.empty()) return false;
    std::string trimmed = path;
    while (trimmed.size() > root.size() - 1 && trimmed.back() == '/') trimmed.pop_back();
    return trimmed + "/" == root;
}

inline std::string libraryTrackFileName(const Song& s, bool multiDisc = false) {
    std::string name;
    if (s.track > 0) {
        char number[24];
        if (s.tags.discNumber > 1 || (multiDisc && s.tags.discNumber > 0)) std::snprintf(number, sizeof(number), "%d-%02d. ", s.tags.discNumber, s.track);
        else std::snprintf(number, sizeof(number), "%02d. ", s.track);
        name = number;
    }
    name += s.title.empty() ? s.id : s.title;
    name = sanitizeFileName(name);
    if (!s.suffix.empty()) name += "." + sanitizeFileName(s.suffix);
    return name;
}

inline std::string libraryTrackFolder(const Song& s) {
    const std::string& artist = !s.tags.albumArtist.empty() ? s.tags.albumArtist
                              : !s.artist.empty() ? s.artist : std::string("Unknown Artist");
    const std::string album = s.album.empty() ? std::string("Unknown Album") : s.album;
    return sanitizeFileName(artist) + "/" + sanitizeFileName(album) + "/";
}

inline std::vector<std::pair<std::string, std::string>> libraryEntries(
        const std::string& root, const std::vector<std::pair<Song, std::string>>& songs) {
    std::vector<std::pair<std::string, std::string>> out;
    std::set<std::string> used;
    std::set<std::string> multiDiscFolders;
    for (const auto& [song, uri] : songs)
        if (!uri.empty() && song.tags.discNumber > 1) multiDiscFolders.insert(libraryTrackFolder(song));
    for (const auto& [song, uri] : songs) {
        if (uri.empty()) continue;
        const std::string relFolder = libraryTrackFolder(song);
        const std::string folder = root + relFolder;
        const std::string file = libraryTrackFileName(song, multiDiscFolders.count(relFolder) > 0);
        std::string path = folder + file;
        for (int n = 2; used.count(path); ++n) {
            const std::size_t dot = file.rfind('.');
            const std::string stem = dot == std::string::npos ? file : file.substr(0, dot);
            const std::string ext = dot == std::string::npos ? std::string() : file.substr(dot);
            path = folder + stem + " (" + std::to_string(n) + ")" + ext;
        }
        used.insert(path);
        out.emplace_back(std::move(path), uri);
    }
    return out;
}

class LibraryIndex {
public:
    enum class Kind { None, Folder, Track };

    void setFile(std::string pathUtf8) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_file = std::move(pathUtf8);
        m_loaded = false;
    }

    void replace(const std::vector<std::pair<std::string, std::string>>& entries) {
        std::lock_guard<std::mutex> lock(m_mutex);
        loadLocked();
        m_tracks.clear();
        for (const auto& [path, uri] : entries) m_tracks[path] = uri;
        saveLocked();
    }

    std::string trackURI(const std::string& path) {
        std::lock_guard<std::mutex> lock(m_mutex);
        loadLocked();
        const auto it = m_tracks.find(path);
        return it == m_tracks.end() ? std::string() : it->second;
    }

    Kind kind(const std::string& path) {
        std::lock_guard<std::mutex> lock(m_mutex);
        loadLocked();
        if (m_tracks.count(path)) return Kind::Track;
        std::string folder = path;
        if (folder.empty() || folder.back() != '/') folder += '/';
        const auto it = m_tracks.lower_bound(folder);
        return it != m_tracks.end() && it->first.compare(0, folder.size(), folder) == 0 ? Kind::Folder : Kind::None;
    }

    std::vector<std::pair<std::string, bool>> children(const std::string& path) {
        std::lock_guard<std::mutex> lock(m_mutex);
        loadLocked();
        std::string folder = path;
        if (folder.empty() || folder.back() != '/') folder += '/';
        std::vector<std::pair<std::string, bool>> out;
        std::string lastFolder;
        for (auto it = m_tracks.lower_bound(folder);
             it != m_tracks.end() && it->first.compare(0, folder.size(), folder) == 0; ++it) {
            const std::size_t slash = it->first.find('/', folder.size());
            if (slash == std::string::npos) {
                out.emplace_back(it->first, false);
                continue;
            }
            std::string sub = it->first.substr(0, slash);
            if (sub == lastFolder) continue;
            lastFolder = sub;
            out.emplace_back(std::move(sub), true);
        }
        return out;
    }

    std::size_t size() {
        std::lock_guard<std::mutex> lock(m_mutex);
        loadLocked();
        return m_tracks.size();
    }

private:
    void loadLocked() {
        if (m_loaded || m_file.empty()) return;
        m_loaded = true;
        m_tracks.clear();
        std::ifstream in(offline::fsPath(m_file), std::ios::binary);
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const std::size_t tab = line.find('\t');
            if (tab == std::string::npos || tab == 0 || tab + 1 >= line.size()) continue;
            m_tracks[line.substr(0, tab)] = line.substr(tab + 1);
        }
    }

    void saveLocked() const {
        if (m_file.empty()) return;
        std::error_code ec;
        const auto path = offline::fsPath(m_file);
        if (m_tracks.empty()) { std::filesystem::remove(path, ec); return; }
        const auto tmp = offline::fsPath(m_file + ".tmp");
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out) return;
            for (const auto& [p, uri] : m_tracks) out << p << '\t' << uri << '\n';
            if (!out) return;
        }
        std::filesystem::rename(tmp, path, ec);
    }

    std::string                        m_file;
    bool                               m_loaded = false;
    std::map<std::string, std::string> m_tracks;
    std::mutex                         m_mutex;
};

inline LibraryIndex& libraryIndex() {
    static LibraryIndex index;
    return index;
}

}
