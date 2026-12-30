#include "TestHarness.h"
#include "../src/core/NavidromeBrowserModel.h"

#include <string>
#include <vector>

namespace {

navidrome::Song songFrom(const std::string& body) {
    std::string err;
    auto v = navidrome::json::parse(body, err);
    check(err.empty(), "test song JSON parses");
    return navidrome::parseSong(v);
}

bool hasField(const std::vector<std::pair<std::string, std::string>>& fields,
              const std::string& key, const std::string& value) {
    for (const auto& f : fields)
        if (f.first == key && f.second == value) return true;
    return false;
}

TEST_CASE(testTrackTagsParse) {
    const navidrome::Song s = songFrom(R"j({"id":"s1","title":"T","discNumber":2,"bpm":128,
        "musicBrainzId":"mb-rec","displayAlbumArtist":"Various Artists","displayComposer":"Bach",
        "genre":"Rock","genres":[{"name":"Rock"},{"name":"Prog"}],
        "replayGain":{"trackGain":-7.5,"albumGain":-6.25,"trackPeak":0.98,"albumPeak":1.0}})j");
    const navidrome::TrackTags& t = s.tags;
    check(t.discNumber == 2 && t.bpm == 128 && t.musicBrainzId == "mb-rec",
          "disc, bpm and MusicBrainz id come from the song");
    check(t.albumArtist == "Various Artists" && t.composer == "Bach",
          "displayAlbumArtist / displayComposer feed album artist / composer");
    check(t.genres.size() == 2 && t.genres[0] == "Rock" && t.genres[1] == "Prog",
          "OpenSubsonic genres[] wins over the single legacy genre");
    const navidrome::ReplayGain& rg = t.replayGain;
    check(rg.hasTrackGain && rg.trackGain == -7.5 && rg.hasAlbumGain && rg.albumGain == -6.25 &&
          rg.hasTrackPeak && rg.trackPeak == 0.98 && rg.hasAlbumPeak && rg.albumPeak == 1.0,
          "all four ReplayGain values are read");

    const navidrome::Song legacy = songFrom(R"j({"id":"s2","genre":"Jazz",
        "albumArtists":[{"id":"a","name":"A"},{"id":"b","name":"B"}]})j");
    check(legacy.tags.genres.size() == 1 && legacy.tags.genres[0] == "Jazz",
          "plain Subsonic genre is used when genres[] is absent");
    check(legacy.tags.albumArtist == "A, B",
          "albumArtists[] names are joined when displayAlbumArtist is absent");
    check(legacy.tags.replayGain.empty() && legacy.tags.discNumber == 0,
          "missing fields stay empty");

    const navidrome::Song zeros = songFrom(R"j({"id":"s3",
        "replayGain":{"trackGain":0,"albumGain":0,"trackPeak":0,"albumPeak":0}})j");
    check(zeros.tags.replayGain.empty(),
          "an all-zero ReplayGain block (untagged file on older servers) counts as none");

    const navidrome::Song gainOnly = songFrom(R"j({"id":"s4",
        "replayGain":{"trackGain":-3,"trackPeak":0}})j");
    check(gainOnly.tags.replayGain.hasTrackGain && !gainOnly.tags.replayGain.hasTrackPeak,
          "a zero peak is dropped but a real gain is kept");
}

TEST_CASE(testTrackTagsUriRoundTrip) {
    navidrome::TrackURI in;
    in.id = "abc";
    in.title = "Song";
    in.tags.albumArtist = "Simon & Garfunkel";
    in.tags.composer = "Paul Simon";
    in.tags.genres = { "Folk", "Rock; Pop" };
    in.tags.discNumber = 2;
    in.tags.bpm = 90;
    in.tags.musicBrainzId = "1234-abcd";
    in.tags.replayGain.trackGain = -8.12;  in.tags.replayGain.hasTrackGain = true;
    in.tags.replayGain.albumPeak = 0.995;  in.tags.replayGain.hasAlbumPeak = true;

    const std::string uri = navidrome::buildTrackURI(in);
    check(uri.find("albumArtist=Simon%20%26%20Garfunkel") != std::string::npos,
          "album artist is percent-encoded into the URI");
    check(uri.find("rgAlbumGain") == std::string::npos && uri.find("rgTrackPeak") == std::string::npos,
          "absent ReplayGain values are not written");

    const navidrome::TrackURI out = navidrome::parseTrackURI(uri);
    check(out.tags.albumArtist == in.tags.albumArtist && out.tags.composer == in.tags.composer &&
          out.tags.musicBrainzId == in.tags.musicBrainzId,
          "string tags round-trip");
    check(out.tags.genres == in.tags.genres, "repeated genre params round-trip in order");
    check(out.tags.discNumber == 2 && out.tags.bpm == 90, "disc and bpm round-trip");
    check(out.tags.replayGain.hasTrackGain && out.tags.replayGain.trackGain == -8.12 &&
          out.tags.replayGain.hasAlbumPeak && out.tags.replayGain.albumPeak == 0.995 &&
          !out.tags.replayGain.hasAlbumGain && !out.tags.replayGain.hasTrackPeak,
          "ReplayGain values and their presence round-trip");

    const navidrome::TrackURI old = navidrome::parseTrackURI("navidrome://track/x?title=T&artist=A");
    check(old.tags.genres.empty() && old.tags.replayGain.empty() && old.tags.albumArtist.empty(),
          "a URI written before tags existed parses with no tags");
}

TEST_CASE(testTrackMultiValueFields) {
    const navidrome::Song s = songFrom(R"j({"id":"m1","title":"T","artist":"A1 feat. A2",
        "displayAlbumArtist":"A6 & A7","displayComposer":"A3, A4",
        "artists":[{"id":"1","name":"A1"},{"id":"2","name":"A2"}],
        "albumArtists":[{"id":"6","name":"A6"},{"id":"7","name":"A7"}],
        "contributors":[{"role":"composer","artist":{"id":"3","name":"A3"}},
            {"role":"composer","artist":{"id":"4","name":"A4"}},
            {"role":"Producer","artist":{"id":"8","name":"P"}},
            {"role":"performer","subRole":"Bass","artist":{"id":"5","name":"A5"}},
            {"role":"performer","subRole":"Bass","artist":{"id":"5","name":"A5"}}],
        "moods":["slow","cool"],"groupings":["Live"],
        "works":[{"name":"Symphony No. 5"}],"movements":[{"name":"Andante","number":2,"count":4}]})j");
    check(s.artist == "A1 feat. A2" && s.tags.albumArtist == "A6 & A7",
          "display strings stay for the browser");

    navidrome::TrackURI in;
    in.id = "m1";
    in.title = s.title;
    in.artist = s.artist;
    in.tags = s.tags;
    const navidrome::TrackURI out = navidrome::parseTrackURI(navidrome::buildTrackURI(in));
    check(out.tags.multiValues == s.tags.multiValues, "multi-value tags round-trip through the URI");

    const auto f = navidrome::trackMetaFields(out);
    auto count = [&](const std::string& key) {
        int n = 0;
        for (const auto& e : f) n += e.first == key;
        return n;
    };
    check(hasField(f, "artist", "A1") && hasField(f, "artist", "A2") && count("artist") == 2,
          "artists[] replaces the combined artist string");
    check(hasField(f, "album artist", "A6") && hasField(f, "album artist", "A7") &&
          count("album artist") == 2, "albumArtists[] replaces the combined album artist");
    check(hasField(f, "composer", "A3") && hasField(f, "composer", "A4") && count("composer") == 2,
          "composer contributors replace displayComposer");
    check(hasField(f, "producer", "P") && hasField(f, "performer", "A5 (Bass)") &&
          count("performer") == 1, "other roles are their own fields, sub-role kept, duplicates dropped");
    check(hasField(f, "mood", "slow") && hasField(f, "mood", "cool") && hasField(f, "grouping", "Live") &&
          hasField(f, "work", "Symphony No. 5") && hasField(f, "movementname", "Andante") &&
          hasField(f, "movementnumber", "2") && hasField(f, "movementtotal", "4"),
          "moods, groupings, works and movements (name, number, total) are exported");

    const navidrome::TrackURI legacy =
        navidrome::parseTrackURI("navidrome://track/x?artist=A%2C%20B&albumArtist=C&composer=D");
    const auto lf = navidrome::trackMetaFields(legacy);
    check(hasField(lf, "artist", "A, B") && hasField(lf, "album artist", "C") && hasField(lf, "composer", "D"),
          "a URI without multi-value tags keeps the combined strings");
}

TEST_CASE(testTrackAudioProperties) {
    const navidrome::Song s = songFrom(R"j({"id":"s1","bitRate":1411,"samplingRate":96000,
        "bitDepth":24,"channelCount":2})j");
    check(s.tags.bitRate == 1411 && s.tags.sampleRate == 96000 && s.tags.bitDepth == 24 &&
          s.tags.channels == 2, "bitRate, samplingRate, bitDepth and channelCount come from the song");

    navidrome::TrackURI in;
    in.id = "a";
    in.tags = s.tags;
    const navidrome::TrackURI out = navidrome::parseTrackURI(navidrome::buildTrackURI(in));
    check(out.tags.bitRate == 1411 && out.tags.sampleRate == 96000 && out.tags.bitDepth == 24 &&
          out.tags.channels == 2, "audio properties round-trip through the URI");

    const auto f = navidrome::trackTechInfoFields(out.tags);
    check(hasField(f, "bitrate", "1411") && hasField(f, "samplerate", "96000") &&
          hasField(f, "bitspersample", "24") && hasField(f, "channels", "2"),
          "audio properties use foobar2000's technical info names");

    const navidrome::Song lossy = songFrom(R"j({"id":"s2","bitRate":320,"samplingRate":44100,
        "bitDepth":0})j");
    const auto lf = navidrome::trackTechInfoFields(lossy.tags);
    check(lf.size() == 2 && !hasField(lf, "bitspersample", "0"),
          "a missing or zero bit depth or channel count is not exported");
    check(navidrome::parseTrackURI("navidrome://track/x?title=T").tags.bitRate == 0,
          "a URI written before audio properties existed parses without them");
}

TEST_CASE(testTrackMetaFields) {
    navidrome::TrackURI t;
    t.id = "x";
    t.title = "Title";
    t.artist = "Artist";
    t.track = 3;
    t.year = 1999;
    t.tags.albumArtist = "AA";
    t.tags.genres = { "G1", "G2" };
    t.tags.discNumber = 1;
    t.tags.musicBrainzId = "mb";
    const auto f = navidrome::trackMetaFields(t);
    check(hasField(f, "title", "Title") && hasField(f, "artist", "Artist") &&
          hasField(f, "tracknumber", "3") && hasField(f, "date", "1999"),
          "base fields are exported");
    check(hasField(f, "album artist", "AA") && hasField(f, "discnumber", "1") &&
          hasField(f, navidrome::kMusicBrainzTrackIdTag, "mb"),
          "album artist, disc and MusicBrainz id use foobar2000's field names");
    check(hasField(f, "genre", "G1") && hasField(f, "genre", "G2"),
          "each genre is its own value of the multi-value genre field");
    check(!hasField(f, "bpm", "0") && !hasField(f, "composer", ""),
          "unset tags are not exported");

    navidrome::Song s;
    s.id = "n1";
    s.title = "From node";
    s.tags.composer = "C";
    s.tags.replayGain.trackGain = -1; s.tags.replayGain.hasTrackGain = true;
    const navidrome::TrackURI fromNode = navidrome::trackURIFromNode(*navidrome::makeSongNode(s));
    check(fromNode.id == "n1" && fromNode.title == "From node" && fromNode.tags.composer == "C" &&
          fromNode.tags.replayGain.hasTrackGain,
          "song node → URI keeps the tags");
}
}

TEST_CASE(testPlayStats) {
    navidrome::Song played = songFrom(
        "{\"id\":\"p1\",\"playCount\":7,\"played\":\"2026-10-01T12:34:56.789Z\"}");
    check(played.plays.known && played.plays.count == 7 &&
          played.plays.lastPlayed == "2026-10-01T12:34:56.789Z",
          "parseSong reads playCount and the OpenSubsonic played date");

    navidrome::Song never = songFrom("{\"id\":\"p2\"}");
    check(never.plays.known && never.plays.count == 0 && never.plays.lastPlayed.empty(),
          "parseSong: a song without playCount counts as never played");

    long long secs = 0;
    check(navidrome::parseIsoTimestamp("1970-01-01T00:00:00Z", secs) && secs == 0,
          "parseIsoTimestamp: epoch");
    check(navidrome::parseIsoTimestamp("2026-10-01T12:34:56.789Z", secs) && secs == 1790858096LL,
          "parseIsoTimestamp: fraction and Z");
    check(navidrome::parseIsoTimestamp("2026-10-01T14:34:56+02:00", secs) && secs == 1790858096LL,
          "parseIsoTimestamp: positive offset");
    check(navidrome::parseIsoTimestamp("2026-10-01T09:04:56.5-0330", secs) && secs == 1790858096LL,
          "parseIsoTimestamp: negative offset without colon");
    check(navidrome::parseIsoTimestamp("2024-02-29T00:00:00", secs) && secs == 1709164800LL,
          "parseIsoTimestamp: leap day, no zone = UTC");
    check(!navidrome::parseIsoTimestamp("", secs) &&
          !navidrome::parseIsoTimestamp("2026-13-01T00:00:00Z", secs) &&
          !navidrome::parseIsoTimestamp("2026-10-01", secs) &&
          !navidrome::parseIsoTimestamp("2026-10-01T00:00:00Q", secs),
          "parseIsoTimestamp rejects empty, invalid and date-only values");

    navidrome::PlayStats p;
    p.known = true;
    p.count = 3;
    p.lastPlayed = "2026-10-01T12:34:56Z";
    const navidrome::PlayStatsMeta m = navidrome::playStatsMeta(p);
    check(m.playCount == "3", "playStatsMeta: count as text");
    check(m.lastPlayed.size() == 19 && m.lastPlayed[4] == '-' && m.lastPlayed[10] == ' ' &&
          m.lastPlayed[13] == ':', "playStatsMeta: last played as YYYY-MM-DD HH:MM:SS local time");

    navidrome::PlayStats none;
    none.known = true;
    const navidrome::PlayStatsMeta empty = navidrome::playStatsMeta(none);
    check(empty.playCount.empty() && empty.lastPlayed.empty(),
          "playStatsMeta: a never-played song writes no fields");
}

TEST_CASE(testTrackClip) {
    navidrome::TrackURI t;
    t.id = "s"; t.duration = 130.0;
    check(!navidrome::isClipped(t) && navidrome::playableLength(t) == 130.0, "unclipped: full length");
    check(navidrome::buildTrackURI(t).find("clip") == std::string::npos, "unclipped URI has no clip keys");
    check(navidrome::clipGain(t, 0.0) == 1.0 && navidrome::clipGain(t, 129.9) == 1.0, "unclipped: no fades");

    t.clipStart = 4.0; t.clipEnd = 115.0;
    const navidrome::TrackURI back = navidrome::parseTrackURI(navidrome::buildTrackURI(t));
    check(back.clipStart == 4.0 && back.clipEnd == 115.0, "clip points round-trip");
    check(navidrome::playableLength(t) == 111.0, "clipped length");
    check(navidrome::clipGain(t, 4.0) == 0.0 && navidrome::clipGain(t, 6.0) == 0.5 &&
          navidrome::clipGain(t, 8.0) == 1.0, "fade in from the start point");
    check(navidrome::clipGain(t, 111.0) == 1.0 && navidrome::clipGain(t, 113.0) == 0.5 &&
          navidrome::clipGain(t, 115.0) == 0.0, "fade out to the end point");

    t.clipEnd = 0.0;
    check(navidrome::playableLength(t) == 126.0 && navidrome::clipGain(t, 129.0) == 1.0,
          "start only: plays to the end without a fade out");

    t.clipEnd = 115.0;
    check(navidrome::clipGain(t, 4.0, false, true) == 1.0 && navidrome::clipGain(t, 115.0, true, false) == 1.0,
          "a mixed edge has no ramp of its own");
    check(!back.smartFade && navidrome::buildTrackURI(t).find("smartFade") == std::string::npos, "plain clip has no Smart Fade flag");
    t.smartFade = true;
    check(navidrome::parseTrackURI(navidrome::buildTrackURI(t)).smartFade, "Smart Fade flag round-trips");
}

TEST_CASE(testEstimatedTrackBytes) {
    navidrome::TrackURI t;
    check(navidrome::estimatedTrackBytes(t) == 1, "a track without duration or bitrate gets a one-byte size");
    t.duration = 200;
    t.tags.bitRate = 320;
    check(navidrome::estimatedTrackBytes(t) == 8000000, "size is duration times bitrate in bytes");
}
