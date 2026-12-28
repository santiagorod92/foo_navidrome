#include "stdafx.h"
#include "NavidromeSdkGlue.h"
#include "NavidromePlaylistSync.h"
#include "NavidromeBrowserEnqueue.h"
#include "NavidromeAudioMuse.h"
#include "NavidromeLibraryPlatform.h"
#include "NavidromeDebugLog.h"
#include "NavidromeGuids.h"
#include "NavidromeDiagnostics.h"
#include "NavidromeTrackInput.h"
#include "SubsonicTypes.h"
#include "NavidromeSettings.h"
#include "LocalPaths.h"
#include "NavidromeOfflineCache.h"
#include "NavidromeSmartFade.h"
#include <SDK/cfg_var.h>
#include <SDK/http_client.h>
#include <SDK/metadb.h>
#include <SDK/playlist.h>
#include <SDK/playable_location.h>
#include <SDK/playback_control.h>
#include <SDK/advconfig.h>
#include <SDK/contextmenu.h>
#include <SDK/album_art_helpers.h>
#include <SDK/threaded_process.h>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <SDK/menu.h>
#include <SDK/popup_message.h>
#include <SDK/initquit.h>
#include <SDK/coreversion.h>
#include <helpers/advconfig_impl.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <cstring>
#include <cstdlib>
#include <mutex>
#include <thread>

namespace {
class stream_as_local_file : public file {
public:
    explicit stream_as_local_file(file::ptr f) : m_file(std::move(f)) {}
    t_size read(void* p, t_size n, abort_callback& a) override { return m_file->read(p, n, a); }
    void write(const void*, t_size, abort_callback&) override { throw exception_io_denied(); }
    t_filesize get_size(abort_callback& a) override { return m_file->get_size(a); }
    t_filesize get_position(abort_callback& a) override { return m_file->get_position(a); }
    void resize(t_filesize, abort_callback&) override { throw exception_io_denied(); }
    void seek(t_filesize pos, abort_callback& a) override { m_file->seek(pos, a); }
    bool can_seek() override { return m_file->can_seek(); }
    bool get_content_type(pfc::string_base&) override { return false; }
    bool is_in_memory() override { return m_file->is_in_memory(); }
    void on_idle(abort_callback& a) override { m_file->on_idle(a); }
    t_filetimestamp get_timestamp(abort_callback& a) override { return m_file->get_timestamp(a); }
    void reopen(abort_callback& a) override { m_file->reopen(a); }
    bool is_remote() override { return false; }

private:
    const file::ptr m_file;
};
}

void navidrome::applyTrackInfo(const TrackURI& t, file_info& info) {
    for (const auto& f : trackMetaFields(t)) info.meta_add(f.first.c_str(), f.second.c_str());
    const double length = playableLength(t);
    if (length > 0) info.set_length(length);
    if (!t.suffix.empty()) info.info_set("codec", t.suffix.c_str());
    for (const auto& f : trackTechInfoFields(t.tags)) info.info_set(f.first.c_str(), f.second.c_str());
    if (t.rating > 0) info.meta_set(kRatingTag, pfc::format_int(t.rating));
    if (t.starred) info.meta_set(kStarredTag, "1");

    const ReplayGain& rg = t.tags.replayGain;
    if (!rg.empty()) {
        replaygain_info r;
        if (rg.hasTrackGain) r.m_track_gain = static_cast<float>(rg.trackGain);
        if (rg.hasAlbumGain) r.m_album_gain = static_cast<float>(rg.albumGain);
        if (rg.hasTrackPeak) r.m_track_peak = static_cast<float>(rg.trackPeak);
        if (rg.hasAlbumPeak) r.m_album_peak = static_cast<float>(rg.albumPeak);
        info.set_replaygain(r);
    }
}

bool navidrome::applyPlayStats(file_info& info, const PlayStats& plays) {
    const PlayStatsMeta want = playStatsMeta(plays);
    bool changed = false;
    auto put = [&](const char* field, const std::string& value) {
        const char* have = info.meta_get_count_by_name(field) > 0 ? info.meta_get(field, 0) : nullptr;
        if (value.empty()) {
            if (!have) return;
            info.meta_remove_field(field);
        } else {
            if (have && value == have) return;
            info.meta_set(field, value.c_str());
        }
        changed = true;
    };
    put(kPlayCountTag, want.playCount);
    put(kLastPlayedTag, want.lastPlayed);
    return changed;
}

namespace {

std::mutex g_serverPathMutex;
std::unordered_map<std::string, std::string> g_serverPaths;
std::string g_serverPathsForUrl;
std::once_flag g_localGetSongWarned;

std::string serverPathForTrack(const std::string& id) {
    const std::string serverUrl = navidrome::cfg_server_url.get().c_str();
    {
        std::lock_guard<std::mutex> lock(g_serverPathMutex);
        if (g_serverPathsForUrl != serverUrl) {
            g_serverPaths.clear();
            g_serverPathsForUrl = serverUrl;
        }
        const auto it = g_serverPaths.find(id);
        if (it != g_serverPaths.end()) return it->second;
    }
    navidrome::Song song;
    std::string error;
    if (!navidrome::libraryClient().getSong(id, song, error)) {
        std::call_once(g_localGetSongWarned, [&error] {
            NAVIDROME_WARN("Input", "getSong failed for local playback, streaming instead (" + error + ")");
        });
        return {};
    }
    if (!navidrome::isAbsoluteServerPath(song.path)) return song.path;
    std::lock_guard<std::mutex> lock(g_serverPathMutex);
    g_serverPaths[id] = song.path;
    return song.path;
}

bool usesWindowsPaths() {
#ifdef _WIN32
    return true;
#else
    return false;
#endif
}

std::string localFileName(const std::string& path) {
    const std::size_t separator = path.find_last_of("/\\");
    return separator == std::string::npos ? path : path.substr(separator + 1);
}

std::once_flag g_localNoMappings;
std::once_flag g_localNoPath;
std::once_flag g_localRelativeUnmapped;
std::mutex g_unmappedRootsMutex;
std::unordered_set<std::string> g_unmappedRoots;

bool firstUnmappedRoot(const std::string& root) {
    std::lock_guard<std::mutex> lock(g_unmappedRootsMutex);
    return g_unmappedRoots.insert(root).second;
}

}

void navidrome::TrackDecoder::open(const TrackURI& track, unsigned flags, abort_callback& abort) {
    m_track = track;
    m_flags = flags;
    m_seekByReopen = false;
    m_skipSeconds = 0.0;
    m_position = 0.0;
    m_rampIn = true;
    m_rampOut = true;
    m_mixOut = false;
    if (m_track.smartFade && smartFadeMixActive()) {
        if (const auto in = smartfade::transitions().incoming(m_track.id)) {
            NAVIDROME_LOG("Input", "id=" + m_track.id + " Smart Fade mix in from " + in->fromId
                          + " at " + std::to_string(in->toStart) + "s");
            m_track.clipStart = in->toStart;
            m_rampIn = false;
        }
    }
    if (!openCached(abort)) {
        if (!openLocal(abort)) {
            openAt(0.0, abort);
            if (!m_decoder->can_seek()) {
                m_seekByReopen = libraryCore().canSeekByTimeOffset();
                NAVIDROME_LOG("Input", std::string("stream not seekable; seek by timeOffset ")
                              + (m_seekByReopen ? "enabled (transcodeOffset)" : "unavailable"));
            }
        }
    }
    if (m_track.clipStart > 0.0) {
        NAVIDROME_LOG("Input", "id=" + m_track.id + " clip " + std::to_string(m_track.clipStart) + "s.."
                      + (m_track.clipEnd > 0.0 ? std::to_string(m_track.clipEnd) + "s" : std::string("end")));
        if (m_decoder->can_seek() || m_seekByReopen) seekAbsolute(m_track.clipStart, abort);
        else { m_skipSeconds = m_track.clipStart; m_position = m_track.clipStart; }
    }
}

bool navidrome::TrackDecoder::openCached(abort_callback& abort) {
    const std::string cached = offlineCachedPath(m_track);
    if (cached.empty()) return false;
    const std::string path = "file://" + cached;
    try {
        service_ptr_t<input_decoder> decoder;
        input_entry::g_open_for_decoding(decoder, nullptr, path.c_str(), abort, true);
        if (decoder.is_empty()) throw exception_io_data();
        decoder->initialize(0, m_flags, abort);
        m_decoder = decoder;
        captureStreamInfo(abort);
    } catch (const exception_aborted&) {
        throw;
    } catch (const std::exception& e) {
        NAVIDROME_WARN("Input", "id=" + m_track.id + " offline copy unreadable (" + e.what() + "), streaming instead");
        return false;
    }
    NAVIDROME_LOG("Input", "id=" + m_track.id + " playing offline copy " + cached);
    return true;
}

bool navidrome::TrackDecoder::openLocal(abort_callback& abort) {
    if (!cfg_local_playback.get()) return false;
    const auto mappings = parsePathMappings(cfg_local_paths.get().c_str());
    if (mappings.empty()) {
        std::call_once(g_localNoMappings, [] {
            NAVIDROME_NOTE("Input", "local playback is on but has no path mappings; streaming");
        });
        return false;
    }
    const std::string serverPath = serverPathForTrack(m_track.id);
    if (serverPath.empty()) {
        std::call_once(g_localNoPath, [] {
            NAVIDROME_WARN("Input", "local playback: the server sent no path for this track. Streaming");
        });
        return false;
    }
    if (hasParentSegment(serverPath)) {
        NAVIDROME_WARN("Input", "id=" + m_track.id + " server path has a '..' segment, streaming instead");
        return false;
    }
    const std::string localPath = mapMediaPath(serverPath, mappings, usesWindowsPaths());
    if (localPath.empty()) {
        if (!isAbsoluteServerPath(serverPath)) {
            std::call_once(g_localRelativeUnmapped, [&serverPath] {
                NAVIDROME_WARN("Input", "local playback: the server sent a relative path (\"" + serverPath
                               + "\") and no mapping covers it; add a line starting with '=' for the folder "
                                 "it is relative to, or on Navidrome turn on Report Real Path for this player. "
                                 "Streaming");
            });
        } else if (firstUnmappedRoot(serverPathRoot(serverPath)))
            NAVIDROME_WARN("Input", "local playback: no mapping for server paths under "
                           + serverPathRoot(serverPath) + " (e.g. " + serverPath + "); streaming them");
        return false;
    }
    try {
        service_ptr_t<input_decoder> decoder;
        input_entry::g_open_for_decoding(decoder, nullptr, localPath.c_str(), abort, true);
        if (decoder.is_empty()) throw exception_io_data();
        decoder->initialize(0, m_flags, abort);
        m_decoder = decoder;
        captureStreamInfo(abort);
    } catch (const exception_aborted&) {
        throw;
    } catch (const std::exception& e) {
        NAVIDROME_WARN("Input", "id=" + m_track.id + " local file unreadable (" + e.what()
                       + "), streaming instead: " + localFileName(localPath));
        return false;
    }
    if (!m_decoder->can_seek()) NAVIDROME_WARN("Input", "id=" + m_track.id + " local file is not seekable");
    NAVIDROME_LOG("Input", "id=" + m_track.id + " playing local file " + localFileName(localPath));
    return true;
}

void navidrome::TrackDecoder::openAt(double offsetSeconds, abort_callback& abort) {
    NAVIDROME_LOG("Input", "decode_initialize  id=" + m_track.id + " suffix=" + m_track.suffix
                  + (offsetSeconds > 0 ? " timeOffset=" + std::to_string(offsetSeconds) : std::string()));
    const std::string url = libraryCore().streamURL(m_track.id, m_track.coverArtId, offsetSeconds);
    if (url.empty()) {
        NAVIDROME_ERR("Input", "stream URL empty: not configured or id unknown");
        throw exception_io_data();
    }
    NAVIDROME_LOG("Input", "stream URL = " + dbg::scrubAuth(url));

    const std::string effSuffix = effectiveStreamSuffix(cfg_stream_format.get().c_str(), m_track.suffix);
    const bool asLocalFile = streamNeedsLocalFile(effSuffix);
    file::ptr httpFile;
    const auto headers = parseHeaderLines(cfg_custom_headers.get().c_str());
    if (!headers.empty() || asLocalFile) {
        NAVIDROME_LOG("Input", "opening stream ourselves with "
                      + std::to_string(headers.size()) + " custom header(s)"
                      + (asLocalFile ? ", handed over as a local file" : ""));
        http_request::ptr req = http_client::get()->create_request("GET");
        for (const auto& h : headers) req->add_header(h.c_str());
        httpFile = req->run(url.c_str(), abort);
        if (asLocalFile) httpFile = fb2k::service_new<stream_as_local_file>(httpFile);
    }

    std::string hint = url;
    if (httpFile.is_valid() && !effSuffix.empty()) hint = "track." + effSuffix;

    NAVIDROME_LOG("Input", "g_open_for_decoding  hint=" + dbg::scrubAuth(hint)
                  + (httpFile.is_valid() ? "  (own http file)" : "  (foobar opens url)"));
    service_ptr_t<input_decoder> decoder;
    try {
        input_entry::g_open_for_decoding(decoder, httpFile, hint.c_str(), abort, true);
        if (decoder.is_empty()) {
            NAVIDROME_ERR("Input", "g_open_for_decoding produced no decoder: unsupported/corrupt stream");
            throw exception_io_data();
        }
        decoder->initialize(0, m_flags, abort);
    } catch (const exception_io_not_found&) {
        brokenTrackRegistry().markBroken(m_track.id);
        NAVIDROME_WARN("Input", "id=" + m_track.id + " not found on server, marking broken for this session");
        throw;
    }
    m_decoder = decoder;
    captureStreamInfo(abort);
    NAVIDROME_LOG("Input", "decoder ready");
}

void navidrome::TrackDecoder::captureStreamInfo(abort_callback& abort) {
    m_streamInfo.clear();
    file_info_impl info;
    try {
        m_decoder->get_info(0, info, abort);
    } catch (const exception_aborted&) {
        throw;
    } catch (const std::exception& e) {
        NAVIDROME_WARN("Input", "id=" + m_track.id + " stream info unreadable (" + e.what() + ")");
        return;
    }
    for (const char* key : {"codec", "codec_profile", "encoding", "bitrate", "samplerate", "bitspersample", "channels"})
        if (const char* v = info.info_get(key)) m_streamInfo.emplace_back(key, v);
    m_streamInfoPending = !m_streamInfo.empty();
    NAVIDROME_LOG("Input", "id=" + m_track.id + " stream codec="
                  + (info.info_get("codec") ? info.info_get("codec") : "?") + " (catalog suffix=" + m_track.suffix + ")");
}

bool navidrome::TrackDecoder::run(audio_chunk& chunk, abort_callback& abort) {
    if (m_decoder.is_empty()) return false;
    while (m_decoder->run(chunk, abort)) {
        if (m_skipSeconds <= 0.0) return clipChunk(chunk);
        const double dur = chunk.get_duration();
        if (dur <= m_skipSeconds) { m_skipSeconds -= dur; continue; }
        const auto skip = static_cast<t_size>(m_skipSeconds * chunk.get_srate());
        m_skipSeconds = 0.0;
        chunk.skip_first_samples(skip);
        return clipChunk(chunk);
    }
    return false;
}

void navidrome::TrackDecoder::applyOutgoingMix() {
    if (m_mixOut || !m_track.smartFade || !smartFadeMixActive()) return;
    const auto out = smartfade::transitions().outgoing(m_track.id);
    if (!out) return;
    NAVIDROME_LOG("Input", "id=" + m_track.id + " Smart Fade mix out to " + out->toId
                  + ", ends at " + std::to_string(out->mixEnd()) + "s");
    m_track.clipEnd = out->mixEnd();
    m_rampOut = false;
    m_mixOut = true;
}

bool navidrome::TrackDecoder::clipChunk(audio_chunk& chunk) {
    applyOutgoingMix();
    if (!isClipped(m_track)) return true;
    const double start = m_position;
    const unsigned rate = chunk.get_srate();
    if (rate == 0) return true;
    if (m_track.clipEnd > 0.0) {
        if (start >= m_track.clipEnd) return false;
        const double room = (m_track.clipEnd - start) * rate;
        if (room < static_cast<double>(chunk.get_sample_count()))
            chunk.set_sample_count(static_cast<t_size>(room));
    }
    const t_size frames = chunk.get_sample_count();
    const unsigned channels = chunk.get_channels();
    m_position = start + static_cast<double>(frames) / rate;
    if (clipGain(m_track, start, m_rampIn, m_rampOut) >= 1.0 && clipGain(m_track, m_position, m_rampIn, m_rampOut) >= 1.0)
        return frames > 0;
    audio_sample* data = chunk.get_data();
    for (t_size f = 0; f < frames; ++f) {
        const auto gain = static_cast<audio_sample>(
            clipGain(m_track, start + static_cast<double>(f) / rate, m_rampIn, m_rampOut));
        for (unsigned c = 0; c < channels; ++c) data[f * channels + c] *= gain;
    }
    return frames > 0;
}

void navidrome::TrackDecoder::seek(double seconds, abort_callback& abort) {
    seekAbsolute(seconds + m_track.clipStart, abort);
}

void navidrome::TrackDecoder::seekAbsolute(double seconds, abort_callback& abort) {
    if (m_decoder.is_empty()) return;
    m_position = seconds;
    m_skipSeconds = 0.0;
    if (!m_seekByReopen) {
        NAVIDROME_LOG("Input", "seek to " + std::to_string(seconds) + "s (decoder)");
        m_decoder->seek(seconds, abort);
        return;
    }
    if (seconds < 0) seconds = 0;
    const double whole = static_cast<double>(static_cast<long long>(seconds));
    NAVIDROME_LOG("Input", "seek by reopening at timeOffset=" + std::to_string(static_cast<long long>(whole)));
    openAt(whole, abort);
    m_skipSeconds = seconds - whole;
}

bool navidrome::TrackDecoder::canSeek() {
    return m_decoder.is_valid() && (m_seekByReopen || m_decoder->can_seek());
}

bool navidrome::TrackDecoder::getDynamicInfo(file_info& out, double& delta) {
    bool changed = m_decoder.is_valid() && m_decoder->get_dynamic_info(out, delta);
    if (m_streamInfoPending) {
        m_streamInfoPending = false;
        for (const auto& kv : m_streamInfo) {
            const char* cur = out.info_get(kv.first.c_str());
            if (cur != nullptr && kv.second == cur) continue;
            out.info_set(kv.first.c_str(), kv.second.c_str());
            changed = true;
        }
    }
    return changed;
}

bool navidrome::TrackDecoder::getDynamicInfoTrack(file_info& out, double& delta) {
    if (!m_decoder.is_valid() || !m_decoder->get_dynamic_info_track(out, delta)) return false;
    const double length = playableLength(m_track);
    if ((isClipped(m_track) || out.get_length() <= 0) && length > 0) out.set_length(length);
    return true;
}

void navidrome::TrackDecoder::onIdle(abort_callback& abort) {
    if (m_decoder.is_valid()) m_decoder->on_idle(abort);
}

void navidrome::seekWhenReady(double positionSeconds) {
    auto done = std::make_shared<std::atomic<bool>>(false);
    std::thread([positionSeconds, done]() {
        for (int i = 0; i < 30 && !done->load(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            fb2k::inMainThread([positionSeconds, done]() {
                if (done->load()) return;
                auto pc = playback_control::get();
                if (!pc->is_playing() || !pc->playback_can_seek()) return;
                done->store(true);
                NAVIDROME_LOG("UI", "resume: seeking to " + std::to_string(positionSeconds) + "s");
                pc->playback_seek(positionSeconds);
            });
        }
    }).detach();
}

namespace {

constexpr int         kLyricsWaitMs     = 1000;
constexpr long long   kLyricsRetryMs    = 60000;
constexpr std::size_t kLyricsMetaLimit  = 256 * 1024;

std::atomic<long long> g_lyricsRetryAt{0};

long long steadyNowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool lyricsServerBackingOff() { return steadyNowMs() < g_lyricsRetryAt.load(); }

struct LyricsJob {
    std::mutex              mutex;
    std::condition_variable cv;
    bool                    done = false;
    navidrome::Lyrics       lyrics;
};

std::shared_ptr<LyricsJob> startLyricsJob(const navidrome::TrackURI& track) {
    auto job = std::make_shared<LyricsJob>();
    std::thread([track, job] {
        navidrome::Lyrics lyrics;
        navidrome::dbg::runGuarded("Lyrics", "lyrics fetch", [&] {
            std::string error;
            lyrics = navidrome::lyricsForTrackURI(navidrome::libraryClient(), navidrome::buildTrackURI(track), error);
            if (!error.empty()) {
                g_lyricsRetryAt = steadyNowMs() + kLyricsRetryMs;
                NAVIDROME_WARN("Lyrics", "id=" + track.id + " fetch failed (" + error + "), not waiting for lyrics for "
                               + std::to_string(kLyricsRetryMs / 1000) + " s");
            }
        });
        std::lock_guard<std::mutex> lock(job->mutex);
        job->lyrics = std::move(lyrics);
        job->done   = true;
        job->cv.notify_all();
    }).detach();
    return job;
}

bool lyricsForMeta(const navidrome::TrackURI& track, abort_callback& abort, navidrome::Lyrics& out) {
    if (navidrome::lyricsCache().get(track.id, out)) return true;
    if (lyricsServerBackingOff()) {
        NAVIDROME_LOG("Lyrics", "id=" + track.id + " skipped, the last lyrics request failed");
        return false;
    }
    const auto job = startLyricsJob(track);
    std::unique_lock<std::mutex> lock(job->mutex);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(kLyricsWaitMs);
    while (!job->done && !abort.is_aborting() && std::chrono::steady_clock::now() < deadline)
        job->cv.wait_for(lock, std::chrono::milliseconds(50));
    if (!job->done) {
        NAVIDROME_LOG("Lyrics", "id=" + track.id + " not ready within " + std::to_string(kLyricsWaitMs) + " ms");
        return false;
    }
    out = job->lyrics;
    return true;
}

class navidrome_lyrics_prefetch : public play_callback_static {
public:
    unsigned get_flags() override { return flag_on_playback_new_track; }

    void on_playback_new_track(metadb_handle_ptr playing) override {
        if (!navidrome::cfg_lyrics_metadata.get() || !navidrome::libraryCore().isConfigured()) return;
        metadb_handle_ptr next;
        std::string why;
        if (!navidrome::nextTrack(playing, next, why)) {
            NAVIDROME_LOG("Lyrics", "no lyrics prefetch, " + why);
            return;
        }
        const navidrome::TrackURI t = navidrome::parseTrackURI(next->get_path());
        navidrome::Lyrics cached;
        if (t.id.empty() || navidrome::lyricsCache().get(t.id, cached) || lyricsServerBackingOff()) return;
        NAVIDROME_LOG("Lyrics", "prefetching lyrics for the next track, id=" + t.id);
        startLyricsJob(t);
    }

    void on_playback_starting(play_control::t_track_command, bool) override {}
    void on_playback_stop(play_control::t_stop_reason) override {}
    void on_playback_seek(double) override {}
    void on_playback_pause(bool) override {}
    void on_playback_edited(metadb_handle_ptr) override {}
    void on_playback_dynamic_info(const file_info&) override {}
    void on_playback_dynamic_info_track(const file_info&) override {}
    void on_playback_time(double) override {}
    void on_volume_change(float) override {}
};

play_callback_static_factory_t<navidrome_lyrics_prefetch> g_lyricsPrefetch;

}

void navidrome::applyLyricsMeta(const TrackURI& track, file_info& info, bool enabled, abort_callback& abort) {
    if (!enabled) {
        info.meta_remove_field("SYNCEDLYRICS");
        info.meta_remove_field("LYRICS");
        return;
    }
    Lyrics lyrics;
    if (track.id.empty() || !lyricsForMeta(track, abort, lyrics)) return;
    const std::string text = formatLyricsLRC(lyrics, lyricsTranslationLayoutFromInt(cfg_lyrics_translation_layout.get()),
                                             static_cast<long long>(track.duration * 1000.0));
    if (isBlankLyricText(text)) {
        NAVIDROME_LOG("Lyrics", "id=" + track.id + " has no lyrics for the metadata");
        return;
    }
    if (text.size() > kLyricsMetaLimit) {
        NAVIDROME_WARN("Lyrics", "id=" + track.id + " lyrics too long for the metadata ("
                       + std::to_string(text.size()) + " bytes)");
        return;
    }
    const char* field = lyrics.synced ? "SYNCEDLYRICS" : "LYRICS";
    info.meta_set(field, text.c_str());
    info.meta_remove_field(lyrics.synced ? "LYRICS" : "SYNCEDLYRICS");
    NAVIDROME_LOG("Lyrics", "id=" + track.id + " " + field + " set, " + std::to_string(text.size()) + " bytes");
}
