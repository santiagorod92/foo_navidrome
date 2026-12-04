#pragma once
#include "PlayStats.h"
#include "TrackUri.h"
#include <SDK/input.h>
#include <SDK/file_info.h>
#include <SDK/audio_chunk.h>
#include <SDK/abort_callback.h>
#include <string>
#include <utility>
#include <vector>

namespace navidrome {

void applyTrackInfo(const TrackURI& track, file_info& info);
bool applyPlayStats(file_info& info, const PlayStats& plays);
void applyLyricsMeta(const TrackURI& track, file_info& info, bool enabled, abort_callback& abort);

class TrackDecoder {
public:
    void open(const TrackURI& track, unsigned flags, abort_callback& abort);
    bool run(audio_chunk& chunk, abort_callback& abort);
    void seek(double seconds, abort_callback& abort);
    bool canSeek();
    bool getDynamicInfo(file_info& out, double& delta);
    bool getDynamicInfoTrack(file_info& out, double& delta);
    void onIdle(abort_callback& abort);

private:
    void openAt(double offsetSeconds, abort_callback& abort);
    void seekAbsolute(double seconds, abort_callback& abort);
    bool clipChunk(audio_chunk& chunk);
    void applyOutgoingMix();
    bool openCached(abort_callback& abort);
    bool openLocal(abort_callback& abort);
    void captureStreamInfo(abort_callback& abort);

    TrackURI                     m_track;
    unsigned                     m_flags = 0;
    bool                         m_seekByReopen = false;
    double                       m_skipSeconds = 0.0;
    double                       m_position = 0.0;
    bool                         m_rampIn = true;
    bool                         m_rampOut = true;
    bool                         m_mixOut = false;
    service_ptr_t<input_decoder> m_decoder;
    std::vector<std::pair<std::string, std::string>> m_streamInfo;
    bool                         m_streamInfoPending = false;
};
}
