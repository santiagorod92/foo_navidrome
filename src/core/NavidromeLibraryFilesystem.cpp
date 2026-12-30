#include "stdafx.h"
#include "NavidromeLibraryPlatform.h"
#include "NavidromeBrowserModel.h"
#include "NavidromeDebugLog.h"
#include "NavidromeSettings.h"
#include "LibraryIndex.h"
#include "SubsonicTypes.h"
#include <SDK/filesystem.h>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr t_filetimestamp kTrackTimestamp = 133801632000000000;

t_filestats2 folderStats() {
    t_filestats2 st;
    st.set_folder();
    st.set_readonly();
    st.set_local_network();
    return st;
}

t_filestats2 trackStats(const std::string& plainUri) {
    t_filestats2 st;
    st.m_size = navidrome::estimatedTrackBytes(navidrome::parseTrackURI(plainUri));
    st.m_timestamp = kTrackTimestamp;
    st.set_file();
    st.set_readonly();
    st.set_local_network();
    return st;
}

navidrome::LibraryIndex& index() {
    static const bool ready = [] {
        navidrome::libraryIndex().setFile(
            filesystem::g_get_native_path(core_api::pathInProfile("foo_navidrome-library.tsv")).c_str());
        return true;
    }();
    (void)ready;
    return navidrome::libraryIndex();
}

std::string resolveTrackPath(const std::string& path) { return index().trackURI(path); }

[[maybe_unused]] const bool g_resolverInstalled = [] {
    navidrome::trackPathResolver() = &resolveTrackPath;
    return true;
}();

void rebuildRoot(const std::string& root, abort_callback& abort) {
    if (!navidrome::libraryCore().isConfigured()) {
        NAVIDROME_WARN("Library", "folder listing: no server configured");
        throw exception_io_not_found();
    }
    NAVIDROME_LOG("Library", "folder listing: " + root);
    std::string err;
    bool fromSnapshot = false;
    const auto songs = navidrome::libraryCore().getAllSongsCached(navidrome::songSnapshotFile(), false, fromSnapshot, err);
    abort.check();
    if (!err.empty()) {
        NAVIDROME_WARN("Library", "folder listing failed: " + err);
        pfc::throw_exception_with_message<exception_io_data>(err.c_str());
    }
    std::vector<std::pair<navidrome::Song, std::string>> withUris;
    withUris.reserve(songs.size());
    for (const auto& s : songs)
        withUris.emplace_back(s, navidrome::buildTrackURI(navidrome::trackURIFromNode(*navidrome::makeSongNode(s))));
    const auto style = navidrome::libraryPathStyleFromInt(navidrome::cfg_library_path_style.get());
    const auto entries = navidrome::libraryEntries(root, withUris, style);
    index().replace(entries);
    std::string named = " (album artist/album/track names)";
    if (style == navidrome::LibraryPathStyle::Server) {
        std::size_t fallbacks = 0;
        for (const auto& s : songs)
            if (navidrome::libraryServerPath(s.path).empty()) ++fallbacks;
        named = " (server paths, " + std::to_string(fallbacks) + " without one named from tags)";
        if (fallbacks > 0) NAVIDROME_WARN("Library", "folder listing: " + std::to_string(fallbacks)
                                          + " song(s) have no server path, named from their tags");
    }
    NAVIDROME_LOG("Library", "folder listing: " + std::to_string(entries.size()) + " tracks under " + root + named);
}

class navidrome_track_placeholder : public file_readonly_t<file_v2> {
public:
    explicit navidrome_track_placeholder(t_filestats2 stats) : m_stats(stats) {}
    t_size read(void*, t_size, abort_callback&) override { return 0; }
    t_filesize get_size(abort_callback&) override { return 0; }
    t_filesize get_position(abort_callback&) override { return 0; }
    void seek(t_filesize position, abort_callback&) override {
        if (position != 0) throw exception_io_seek_out_of_range();
    }
    bool can_seek() override { return true; }
    bool get_content_type(pfc::string_base& out) override { out = navidrome::kTrackContentType; return true; }
    void reopen(abort_callback&) override {}
    bool is_remote() override { return false; }
    t_filestats2 get_stats2(uint32_t, abort_callback&) override { return m_stats; }

private:
    t_filestats2 m_stats;
};

class navidrome_library_filesystem : public filesystem_v4 {
public:
    bool is_our_path(const char* path) override {
        return path && std::strncmp(path, "navidrome://", 12) == 0;
    }

    bool get_canonical_path(const char* path, pfc::string_base& out) override {
        if (!is_our_path(path)) return false;
        out = path;
        return true;
    }

    bool get_display_path(const char* path, pfc::string_base& out) override {
        return get_canonical_path(path, out);
    }

    bool supports_content_types() override { return true; }
    char pathSeparator() override { return '/'; }

    t_filestats2 getStatsOpportunist(const char* path) override {
        t_filestats2 st;
        if (!stats(path, st)) st.set_local_network();
        return st;
    }

    t_filestats2 get_stats2(const char* path, uint32_t, abort_callback&) override {
        t_filestats2 st;
        if (!stats(path, st)) throw exception_io_not_found();
        return st;
    }

    void list_directory_v3(const char* path, directory_callback_v3& callback, unsigned mode,
                           abort_callback& abort) override {
        const std::string p = path ? path : "";
        std::string folder = p;
        if (navidrome::isLibraryRoot(p)) {
            folder = navidrome::libraryRoot(p);
            rebuildRoot(folder, abort);
        } else if (index().kind(p) != navidrome::LibraryIndex::Kind::Folder) {
            NAVIDROME_LOG("Library", "list: not a library folder: " + p);
            if (mode & listMode::notFoundAsBlank) return;
            throw exception_io_not_found();
        }
        for (const auto& [child, isFolder] : index().children(folder)) {
            abort.check();
            if (isFolder && !(mode & listMode::folders)) continue;
            if (!isFolder && !(mode & listMode::files)) continue;
            const t_filestats2 st = isFolder ? folderStats() : trackStats(index().trackURI(child));
            if (!callback.on_entry(this, child.c_str(), st, abort)) break;
        }
    }

    void open(service_ptr_t<file>& out, const char* path, t_open_mode mode, abort_callback&) override {
        if (mode != open_mode_read) throw exception_io_denied();
        const std::string uri = navidrome::plainTrackURI(path ? path : "");
        if (uri.empty()) {
            NAVIDROME_LOG("Library", std::string("open: unknown path ") + (path ? path : ""));
            throw exception_io_not_found();
        }
        out = fb2k::service_new<navidrome_track_placeholder>(trackStats(uri));
    }

    void remove(const char*, abort_callback&) override { throw exception_io_denied(); }
    void move(const char*, const char*, abort_callback&) override { throw exception_io_denied(); }
    void move_overwrite(const char*, const char*, abort_callback&) override { throw exception_io_denied(); }
    void create_directory(const char*, abort_callback&) override { throw exception_io_denied(); }
    void make_directory(const char*, abort_callback&, bool*) override { throw exception_io_denied(); }

private:
    static bool stats(const char* path, t_filestats2& out) {
        const std::string p = path ? path : "";
        if (navidrome::isLibraryRoot(p)) { out = folderStats(); return true; }
        const std::string uri = navidrome::plainTrackURI(p);
        if (!uri.empty()) { out = trackStats(uri); return true; }
        if (index().kind(p) == navidrome::LibraryIndex::Kind::Folder) { out = folderStats(); return true; }
        NAVIDROME_LOG("Library", "stats: unknown path " + p);
        return false;
    }
};

FB2K_SERVICE_FACTORY(navidrome_library_filesystem);

}
