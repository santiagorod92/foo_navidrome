#include "stdafx.h"
#include "NavidromeLibraryPlatform.h"
#include "NavidromeDebugLog.h"
#include "NavidromeGuids.h"
#include "NavidromeSettings.h"
#include "MediaEnrichmentLogic.h"
#include "SubsonicTypes.h"
#include <SDK/album_art.h>
#include <SDK/album_art_helpers.h>
#include <SDK/initquit.h>
#include <thread>
#include <string>

std::vector<uint8_t> navidrome::libraryFetchCover(const std::string& id, int size, abort_callback& abort) {
    const std::string server = cfg_server_url.get().c_str();
    const std::string user = cfg_username.get().c_str();
    const std::string key = size > 0 ? id + "@" + std::to_string(size) : id;
    auto& cache = CoverCache::instance();
    auto cached = cache.get(server, user, key);
    if (!cached.empty()) return cached;
    auto bytes = libraryFetchCoverFromServer(id, size, abort);
    if (classifyBody({}, bytes) == FetchClass::Ok) cache.put(server, user, key, bytes);
    return bytes;
}

namespace {

class navidrome_cover_cache_initquit : public initquit {
public:
    void on_init() override {
        const std::string root = filesystem::g_get_native_path(core_api::pathInProfile("foo_navidrome-covers")).c_str();
        navidrome::CoverCache::instance().setDiskDirectory(root, navidrome::kCoverDiskLimitBytes);
        std::thread([] {
            navidrome::dbg::runGuarded("Art", "cover cache trim", [] {
                const std::size_t removed = navidrome::CoverCache::instance().evictDisk();
                NAVIDROME_LOG("Art", "cover disk cache ready, trimmed " + std::to_string(removed) + " file(s)");
            });
        }).detach();
    }
};

static initquit_factory_t<navidrome_cover_cache_initquit> g_cover_cache_initquit;

class navidrome_art_instance : public album_art_extractor_instance_v2 {
public:
    explicit navidrome_art_instance(std::string artId) : m_artId(std::move(artId)) {}

    album_art_data_ptr query(const GUID& what, abort_callback& abort) override {
        if (what != album_art_ids::cover_front) throw exception_album_art_not_found();
        const auto bytes = navidrome::libraryFetchCover(m_artId, 0, abort);
        if (bytes.empty()) throw exception_album_art_not_found();
        NAVIDROME_LOG("Art", "art id=" + m_artId + " -> " + std::to_string(bytes.size()) + " bytes");
        return album_art_data_impl::g_create(bytes.data(), bytes.size());
    }

    album_art_path_list::ptr query_paths(const GUID&, abort_callback&) override {
        throw exception_album_art_not_found();
    }

private:
    std::string m_artId;
};

class navidrome_art_extractor : public album_art_extractor_v2 {
public:
    GUID get_guid() override { return navidrome::guids::inputHandler; }

    bool is_our_path(const char* path, const char*) override {
        return navidrome::isNavidromeArtPath(path);
    }

    album_art_extractor_instance_ptr open(file_ptr, const char* path, abort_callback&) override {
        std::string artId = navidrome::resolveArtId(path ? path : "");
        if (artId.empty()) {
            NAVIDROME_WARN("Art", std::string("open: no art id resolvable from ") + (path ? path : "(null)"));
            throw exception_album_art_not_found();
        }
        NAVIDROME_LOG("Art", "open art id=" + artId);
        return fb2k::service_new<navidrome_art_instance>(std::move(artId));
    }
};

FB2K_SERVICE_FACTORY(navidrome_art_extractor);

}
