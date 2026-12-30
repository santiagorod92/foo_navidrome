#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "I18n.h"
#include "SubsonicModels.h"
#include "SubsonicErrors.h"
#include "TrackUri.h"
#include "LibraryFilter.h"
#include "Json.h"
#include "SubsonicParsers.h"

namespace navidrome {

constexpr std::size_t kPlaylistChunkSize = 50;
inline constexpr const char* kTrackContentType = "audio/x-navidrome";

inline std::string streamTranscodeParams(const std::string& format, int maxBitRate) {
    std::string out;
    if (!format.empty())  out += "&format=" + format;
    if (maxBitRate > 0)   out += "&maxBitRate=" + std::to_string(maxBitRate);
    return out;
}

inline bool streamMayBeTranscoded(const std::string& format, int maxBitRate) {
    return !(format == "raw" && maxBitRate <= 0);
}

inline std::string streamTimeOffsetParam(double offsetSeconds) {
    if (offsetSeconds < 1.0) return std::string();
    return "&timeOffset=" + std::to_string(static_cast<long long>(offsetSeconds));
}

constexpr std::size_t kPlayQueueMaxIds = 100;

struct PlayQueueWindow {
    std::size_t begin = 0;
    std::size_t end   = 0;
};

inline PlayQueueWindow playQueueWindow(std::size_t count, std::size_t current,
                                       std::size_t maxIds = kPlayQueueMaxIds) {
    PlayQueueWindow w;
    if (count == 0 || maxIds == 0) return w;
    if (current >= count) current = 0;
    if (count <= maxIds) { w.end = count; return w; }
    w.begin = current;
    w.end   = (std::min)(count, current + maxIds);
    if (w.end - w.begin < maxIds) w.begin = w.end - maxIds;
    return w;
}

struct StreamFormatOption { const char* label; const char* value; };

inline const std::vector<StreamFormatOption>& streamFormatOptions() {
    static const std::vector<StreamFormatOption> k = {
        { N_("Server default"),            ""     },
        { N_("Original (no transcoding)"), "raw"  },
        { "MP3",                       "mp3"  },
        { "Opus",                      "opus" },
        { "AAC",                       "aac"  },
        { N_("FLAC (lossless)"),           "flac" },
        { N_("WAV (uncompressed)"),        "wav"  },
    };
    return k;
}

inline const std::vector<int>& maxBitrateOptions() {
    static const std::vector<int> k = { 0, 64, 96, 128, 192, 256, 320 };
    return k;
}

constexpr int kScanPollIntervalMs = 1500;

inline std::string scanProgressText(long long count) {
    return trf("Scanning… {0} processed", { std::to_string(count) });
}

inline std::string scanCompleteText(long long count) {
    return trf("Scan complete — {0} items", { std::to_string(count) });
}

inline std::string scanFailedText(const std::string& error) {
    return trf("Scan failed: {0}", { error.empty() ? std::string(tr("unknown error")) : error });
}

constexpr const char* kPrefsAuthorLine = N_("Author: Santiago Rodriguez");
inline std::string prefsVersionLine(const std::string& version) {
    return trf("Version: {0}", { version });
}

constexpr const char* kSourceCodeUrl   = "https://github.com/santiagorod92/foo_navidrome";

inline std::string effectiveStreamSuffix(const std::string& format,
                                         const std::string& trackSuffix) {
    if (format.empty() || format == "raw") return trackSuffix;
    return format;
}

inline bool streamNeedsLocalFile(const std::string& suffix) {
    std::string s = suffix;
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s == "wma" || s == "asf";
}

inline double scrobbleSubmitThreshold(double trackLength) {
    if (trackLength <= 0.0) return 240.0;
    double half = trackLength * 0.5;
    return half < 240.0 ? half : 240.0;
}

inline std::vector<std::string> parseHeaderLines(const std::string& blob) {
    std::vector<std::string> out;
    std::string line;
    auto flush = [&]() {
        const char* ws = " \t\r\n";
        size_t b = line.find_first_not_of(ws);
        size_t e = line.find_last_not_of(ws);
        if (b != std::string::npos) {
            std::string trimmed = line.substr(b, e - b + 1);
            if (!trimmed.empty() && trimmed[0] != '#')
                out.push_back(trimmed);
        }
        line.clear();
    };
    for (char ch : blob) {
        if (ch == '\n') flush();
        else            line.push_back(ch);
    }
    flush();
    return out;
}

inline std::string joinHeaderLines(const std::string& blob, const char* separator = "\r\n") {
    std::string joined;
    for (const auto& line : parseHeaderLines(blob)) {
        if (!joined.empty()) joined += separator;
        joined += line;
    }
    return joined;
}

inline bool splitHeaderLine(const std::string& line, std::string& name, std::string& value) {
    const size_t colon = line.find(':');
    if (colon == std::string::npos) return false;
    name = line.substr(0, colon);
    const size_t ne = name.find_last_not_of(" \t");
    name = ne == std::string::npos ? std::string() : name.substr(0, ne + 1);
    const size_t vs = line.find_first_not_of(" \t", colon + 1);
    value = vs == std::string::npos ? std::string() : line.substr(vs);
    return !name.empty();
}

constexpr const char* kDefaultSalt = "fb2k_navidrome";

inline std::string effectiveSalt(const std::string& salt) {
    return salt.empty() ? std::string(kDefaultSalt) : salt;
}

constexpr const char* kAuthRejectedMessage = N_(
    "Navidrome: the server rejected the configured credentials — check Preferences › Tools › Navidrome");

constexpr double kPlaybackReportIntervalSec = 30.0;

struct ScrobbleTracker {
    struct NewTrackActions {
        std::string refreshRatingId;
        std::string scrobbleNowId;
    };

    struct PlaybackReport {
        bool         send       = false;
        std::string  songId;
        std::int64_t positionMs = 0;
        const char*  state      = "playing";
    };

    NewTrackActions onNewTrack(const std::string& rawUri, double lengthSec,
                               bool scrobbleEnabled) {
        songId_.clear();
        length_        = 0.0;
        submitted_     = false;
        lastTimeSec_   = 0.0;
        lastReportSec_ = 0.0;

        NewTrackActions a;
        std::string id = trackIdFromURI(rawUri);
        if (id.empty()) return a;
        a.refreshRatingId = id;
        if (!scrobbleEnabled) return a;
        songId_ = id;
        length_ = lengthSec;
        a.scrobbleNowId = id;
        return a;
    }

    std::string onPlaybackTime(double timeSec) {
        if (songId_.empty() || submitted_) return {};
        if (timeSec < scrobbleSubmitThreshold(length_)) return {};
        submitted_ = true;
        return songId_;
    }

    void onStop() {
        songId_.clear();
        submitted_     = false;
        lastTimeSec_   = 0.0;
        lastReportSec_ = 0.0;
    }

    PlaybackReport reportOnTime(double timeSec) {
        lastTimeSec_ = timeSec;
        PlaybackReport r;
        if (songId_.empty()) return r;
        if (timeSec - lastReportSec_ < kPlaybackReportIntervalSec) return r;
        lastReportSec_ = timeSec;
        r = { true, songId_, toMs(timeSec), "playing" };
        return r;
    }

    PlaybackReport reportOnPause(bool paused) {
        PlaybackReport r;
        if (songId_.empty()) return r;
        if (!paused) lastReportSec_ = lastTimeSec_;
        r = { true, songId_, toMs(lastTimeSec_), paused ? "paused" : "playing" };
        return r;
    }

    PlaybackReport reportOnStop() {
        PlaybackReport r;
        if (songId_.empty()) return r;
        r = { true, songId_, toMs(lastTimeSec_), "stopped" };
        return r;
    }

private:
    static std::int64_t toMs(double sec) {
        return sec <= 0.0 ? 0 : static_cast<std::int64_t>(sec * 1000.0);
    }

    std::string songId_;
    double      length_        = 0.0;
    bool        submitted_     = false;
    double      lastTimeSec_   = 0.0;
    double      lastReportSec_ = 0.0;
};

class BrokenTrackRegistry {
public:
    void markBroken(const std::string& songId) {
        if (songId.empty()) return;
        std::lock_guard<std::mutex> lock(mutex_);
        broken_.insert(songId);
    }
    bool isBroken(const std::string& songId) const {
        if (songId.empty()) return false;
        std::lock_guard<std::mutex> lock(mutex_);
        return broken_.count(songId) != 0;
    }

private:
    mutable std::mutex mutex_;
    std::unordered_set<std::string> broken_;
};

inline BrokenTrackRegistry& brokenTrackRegistry() {
    static BrokenTrackRegistry instance;
    return instance;
}

struct SessionEnv {
    std::string platform;
    bool        configured = false;
    std::string serverUrl;
    std::string transcodeFormat;
    int         maxBitrate = 0;
    bool        scrobble = false;
    bool        startupRefresh = false;
    bool        customHeaders = false;
};

inline std::string describeSessionEnv(const SessionEnv& e) {
    return "platform=" + e.platform
        + "  configured=" + (e.configured ? "yes" : "no")
        + "  server=" + e.serverUrl
        + "  transcode=" + (e.transcodeFormat.empty() ? "server-default" : e.transcodeFormat)
        + "  maxBitrate=" + std::to_string(e.maxBitrate)
        + "  scrobble=" + (e.scrobble ? "on" : "off")
        + "  startupRefresh=" + (e.startupRefresh ? "on" : "off")
        + "  customHeaders=" + (e.customHeaders ? "yes" : "no");
}

inline std::string ratingRefreshSummary(std::size_t ok, std::size_t failed, std::size_t ungrouped) {
    std::string msg = trf("Navidrome: refreshed ratings from {0} album(s)", { std::to_string(ok) });
    if (failed > 0)    msg += trf(", {0} album(s) failed", { std::to_string(failed) });
    if (ungrouped > 0) msg += trf(", {0} entry/entries skipped (no album id, added by an older version)",
                                  { std::to_string(ungrouped) });
    return msg;
}

inline std::string ratingRefreshNoAlbumIdsMessage(std::size_t entries) {
    return trf("Navidrome: {0} playlist entry/entries carry no album id (added by an older version)"
               " — open their album in the browser to refresh them", { std::to_string(entries) });
}
}
