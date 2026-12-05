#include "TestHarness.h"
#include "../src/core/SubsonicCore.h"
#include "../src/core/NavidromeBrowserModel.h"
#include "../src/core/LyricsPanel.h"
#include "FakeBrowserClient.h"

#include <string>
#include <vector>

namespace {

navidrome::json::Value parseJson(const std::string& body) {
    std::string err;
    auto v = navidrome::json::parse(body, err);
    return v;
}

TEST_CASE(testLrcParsing) {
    using navidrome::parseLyricsText;
    long long ms = 0;
    check(navidrome::parseLrcTimeTag("[01:02.34]x", ms) == 10 && ms == 62340, "[mm:ss.xx] tag");
    check(navidrome::parseLrcTimeTag("[1:02]x", ms) == 6 && ms == 62000, "[m:ss] tag");
    check(navidrome::parseLrcTimeTag("[00:01.5]", ms) == 9 && ms == 1500, "one fractional digit = tenths");
    check(navidrome::parseLrcTimeTag("[00:01.123]", ms) == 11 && ms == 1123, "ms precision");
    check(navidrome::parseLrcTimeTag("[ar:Someone]", ms) == 0, "metadata tag isn't a time tag");
    check(navidrome::parseLrcTimeTag("plain", ms) == 0, "plain text isn't a time tag");

    auto plain = parseLyricsText("Line one\r\nLine two\n\nLine four\n\n");
    check(!plain.synced && plain.lines.size() == 4, "plain text: one line each, trailing blanks dropped");
    check(plain.lines.size() == 4 && plain.lines[1].text == "Line two" && plain.lines[2].text.empty() &&
          plain.lines[0].startMs == -1, "CR stripped, inner blank kept, no timing");

    auto lrc = parseLyricsText("[ar:Someone]\n[00:20.00]Second\n[00:10.00][00:30.00]Chorus\n");
    check(lrc.synced && lrc.lines.size() == 3, "LRC: metadata dropped, repeated tag emits twice");
    check(lrc.lines.size() == 3 && lrc.lines[0].startMs == 10000 && lrc.lines[0].text == "Chorus" &&
          lrc.lines[1].text == "Second" && lrc.lines[2].startMs == 30000, "LRC lines sorted by time");

    check(parseLyricsText("").empty(), "empty text = no lyrics");
}

TEST_CASE(testStructuredLyricsParsing) {
    auto root = parseJson(R"({"lyricsList":{"structuredLyrics":[
        {"lang":"eng","synced":false,"line":[{"value":"plain a"},{"value":"plain b"}]},
        {"lang":"eng","synced":true,"offset":500,
         "line":[{"start":2500,"value":"two"},{"start":1000,"value":"one"},{"value":"no start"}]},
        {"lang":"xxx","synced":true,"line":[]}
    ]}})");
    auto all = navidrome::parseLyricsList(root);
    check(all.size() == 2, "empty lyric set dropped");
    check(!all.empty() && all[0].synced, "synced set ordered first");
    check(!all.empty() && all[0].lines.size() == 2, "synced line without a start skipped");
    check(!all.empty() && all[0].lines[0].startMs == 500 && all[0].lines[0].text == "one" &&
          all[0].lines[1].startMs == 2000, "offset subtracted, lines sorted by start");
    check(all.size() == 2 && !all[1].synced && all[1].lines[1].text == "plain b" &&
          all[1].lines[1].startMs == -1, "plain set kept with no timing");

    auto one = navidrome::parseLyricsList(parseJson(
        R"({"lyricsList":{"structuredLyrics":{"synced":true,"line":{"start":0,"value":"solo"}}}})"));
    check(one.size() == 1 && one[0].lines.size() == 1 && one[0].lines[0].text == "solo",
          "collapsed single entry/line parsed");
    check(navidrome::parseLyricsList(parseJson(R"({"lyricsList":{}})")).empty(), "no lyrics");

    auto legacy = navidrome::parseLegacyLyrics(parseJson(
        R"({"lyrics":{"artist":"A","title":"T","value":"[00:01.00]hi\n[00:02.00]there"}})"));
    check(legacy.synced && legacy.lines.size() == 2, "legacy value carrying LRC is synced");
    check(navidrome::parseLegacyLyrics(parseJson(R"({"lyrics":{}})")).empty(), "legacy: no value");
}

TEST_CASE(testActiveLyricLine) {
    navidrome::Lyrics l;
    l.synced = true;
    l.lines = { {1000, "a"}, {2000, "b"}, {2000, "b2"}, {5000, "c"} };
    check(navidrome::activeLyricLine(l, 0) == -1, "before the first line: none");
    check(navidrome::activeLyricLine(l, 1000) == 0, "exactly at a start");
    check(navidrome::activeLyricLine(l, 2500) == 2, "same-start lines: the last one wins");
    check(navidrome::activeLyricLine(l, 99999) == 3, "past the end: last line");
    l.synced = false;
    check(navidrome::activeLyricLine(l, 2500) == -1, "unsynced: never active");
}

TEST_CASE(testLyricsCache) {
    navidrome::LyricsCache c(2);
    navidrome::Lyrics a; a.lines = { {-1, "a"} };
    navidrome::Lyrics out;
    check(!c.get("1", out), "miss on empty cache");
    c.put("1", a);
    c.put("2", navidrome::Lyrics{});
    check(c.get("1", out) && out.lines.size() == 1, "hit");
    check(c.get("2", out) && out.empty(), "'no lyrics' is cached too");
    c.put("3", a);
    check(!c.get("1", out) && c.get("3", out), "oldest evicted at capacity");
}

struct LyricsTransport : navidrome::IHttpTransport {
    std::vector<std::string> urls;
    std::vector<std::pair<std::string, std::string>> routes;
    int notFoundById = 0;

    navidrome::HttpResult getOnce(const std::string& url) override {
        urls.push_back(url);
        navidrome::HttpResult r;
        if (notFoundById > 0 && url.find("getLyricsBySongId.view") != std::string::npos) {
            --notFoundById;
            r.error = { navidrome::ErrorKind::NotFound, 404, 0, "HTTP 404" };
            return r;
        }
        for (const auto& kv : routes)
            if (url.find(kv.first) != std::string::npos) { r.body = kv.second; return r; }
        r.body = R"({"subsonic-response":{"status":"ok","version":"1.16.1"}})";
        return r;
    }
    void sleepMs(int) override {}
    int  jitterMs() override { return 0; }
};

struct LyricsSettings : navidrome::ISettingsProvider {
    navidrome::SubsonicSettings s;
    LyricsSettings() { s.serverUrl = "http://h"; s.username = "u"; s.password = "p"; s.salt = "s"; }
    navidrome::SubsonicSettings load() const override { return s; }
};

const char* kPingOpenSubsonic =
    R"({"subsonic-response":{"status":"ok","version":"1.16.1","type":"navidrome","openSubsonic":true}})";
const char* kExtensionsWithLyrics =
    R"({"subsonic-response":{"status":"ok","openSubsonicExtensions":[)"
    R"({"name":"songLyrics","versions":[1]},{"name":"transcodeOffset","versions":[1]}]}})";
const char* kExtensionsNoLyrics =
    R"({"subsonic-response":{"status":"ok","openSubsonicExtensions":[{"name":"formPost","versions":[1]}]}})";

void withLyricsExtension(LyricsTransport& tx) {
    tx.routes.insert(tx.routes.begin(), { {"ping.view", kPingOpenSubsonic},
                                          {"getOpenSubsonicExtensions.view", kExtensionsWithLyrics} });
}

size_t countUrls(const LyricsTransport& tx, const char* needle) {
    size_t n = 0;
    for (const auto& u : tx.urls) if (u.find(needle) != std::string::npos) ++n;
    return n;
}

TEST_CASE(testSubsonicCoreLyrics) {
    const std::string byId = R"({"subsonic-response":{"status":"ok","lyricsList":{"structuredLyrics":[
        {"synced":true,"line":[{"start":0,"value":"synced line"}]}]}}})";
    const std::string legacy = R"({"subsonic-response":{"status":"ok","lyrics":{"value":"plain line"}}})";

    {
        LyricsTransport tx; LyricsSettings cfg;
        tx.routes = { {"getLyricsBySongId.view", byId}, {"getLyrics.view", legacy} };
        withLyricsExtension(tx);
        navidrome::SubsonicCore core(tx, cfg);
        std::string err;
        auto l = core.getLyrics("song 1", "A", "T", err);
        check(err.empty() && l.synced && l.lines.size() == 1 && l.lines[0].text == "synced line",
              "by-id lyrics returned");
        check(countUrls(tx, "getLyricsBySongId.view") == 1 && countUrls(tx, "id=song%201") == 1 &&
              countUrls(tx, "getLyrics.view") == 0,
              "one by-id request, id percent-encoded");
        core.getLyrics("song 2", "A", "T", err);
        check(countUrls(tx, "ping.view") == 1 && countUrls(tx, "getOpenSubsonicExtensions.view") == 1,
              "capabilities probed once per server, then cached");
    }
    {
        LyricsTransport tx; LyricsSettings cfg;
        tx.routes = { {"getLyrics.view", legacy} };
        withLyricsExtension(tx);
        tx.notFoundById = 1;
        navidrome::SubsonicCore core(tx, cfg);
        std::string err;
        auto l = core.getLyrics("s1", "Art ist", "Ti&tle", err);
        check(err.empty() && !l.synced && l.lines.size() == 1 && l.lines[0].text == "plain line",
              "legacy fallback after 404");
        check(countUrls(tx, "artist=Art%20ist&title=Ti%26tle") == 1, "legacy query encoded");
        core.getLyrics("s2", "A", "T", err);
        check(countUrls(tx, "getLyricsBySongId.view") == 1, "404 remembered — no second by-id probe");
        cfg.s.serverUrl = "http://other";
        core.getLyrics("s3", "A", "T", err);
        check(countUrls(tx, "getLyricsBySongId.view") == 2, "a different server is probed again");
    }
    {
        LyricsTransport tx; LyricsSettings cfg;
        tx.routes = { {"getLyricsBySongId.view",
                       R"({"subsonic-response":{"status":"failed","error":{"code":70,"message":"gone"}}})"} };
        withLyricsExtension(tx);
        navidrome::SubsonicCore core(tx, cfg);
        std::string err;
        auto l = core.getLyrics("s1", "A", "T", err);
        check(l.empty() && err == "gone" && countUrls(tx, "getLyrics.view") == 0,
              "Subsonic error surfaced, no legacy request");
    }
    {
        LyricsTransport tx; LyricsSettings cfg;
        tx.notFoundById = 1;
        navidrome::SubsonicCore core(tx, cfg);
        std::string err;
        check(core.getLyrics("s1", "", "T", err).empty() && err.empty() &&
              countUrls(tx, "getLyrics.view") == 0,
              "no artist: no legacy request, no error");
    }
    {
        LyricsTransport tx; LyricsSettings cfg;
        tx.routes = { {"ping.view", kPingOpenSubsonic},
                      {"getOpenSubsonicExtensions.view", kExtensionsNoLyrics},
                      {"getLyrics.view", legacy} };
        navidrome::SubsonicCore core(tx, cfg);
        std::string err;
        auto l = core.getLyrics("s1", "A", "T", err);
        check(err.empty() && l.lines.size() == 1 && countUrls(tx, "getLyricsBySongId.view") == 0,
              "OpenSubsonic server without songLyrics: legacy only");
    }
    {
        LyricsTransport tx; LyricsSettings cfg;
        tx.routes = { {"getLyrics.view", legacy} };
        navidrome::SubsonicCore core(tx, cfg);
        std::string err;
        core.getLyrics("s1", "A", "T", err);
        check(countUrls(tx, "getLyricsBySongId.view") == 0 &&
              countUrls(tx, "getOpenSubsonicExtensions.view") == 0,
              "plain Subsonic: no extension request, no by-id request");
    }
}

TEST_CASE(testLyricsForTrackURI) {
    navidrome::lyricsCache().clear();
    FakeBrowserClient fc;
    fc.lyrics.lines = { {-1, "hello"} };
    std::string err;

    check(navidrome::lyricsForTrackURI(fc, "C:\\music\\a.flac", err).empty() && fc.calls.empty(),
          "non-navidrome path: no request");

    const std::string uri = "navidrome://track/t1?title=My%20Song&artist=Band";
    auto l = navidrome::lyricsForTrackURI(fc, uri, err);
    check(err.empty() && l.lines.size() == 1, "lyrics fetched");
    check(fc.calls.size() == 1 && fc.calls[0] == "getLyrics:t1:Band:My Song",
          "id + decoded artist/title passed to the client");
    navidrome::lyricsForTrackURI(fc, uri, err);
    check(fc.calls.size() == 1, "second lookup served from the cache");

    FakeBrowserClient failing;
    failing.error = "HTTP 500";
    const std::string uri2 = "navidrome://track/t2";
    l = navidrome::lyricsForTrackURI(failing, uri2, err);
    check(l.empty() && err == "HTTP 500", "failure surfaced");
    err.clear();
    navidrome::lyricsForTrackURI(failing, uri2, err);
    check(failing.calls.size() == 2, "failures aren't cached — retried");
    navidrome::lyricsCache().clear();
}

TEST_CASE(testLyricsPanelStatus) {
    using navidrome::LyricsPanelStatus;
    using navidrome::lyricsPanelStatusForTrack;
    check(lyricsPanelStatusForTrack("", true) == LyricsPanelStatus::NothingPlaying, "no track = nothing playing");
    check(lyricsPanelStatusForTrack("C:\\music\\a.flac", true) == LyricsPanelStatus::NotNavidrome,
          "a local file is not ours");
    check(lyricsPanelStatusForTrack("navidrome://track/abc?title=x", false) == LyricsPanelStatus::NotConfigured,
          "our track without a server configured");
    check(lyricsPanelStatusForTrack("navidrome://track/abc?title=x", true) == LyricsPanelStatus::Loading,
          "our track with a server starts loading");

    navidrome::Lyrics none, some;
    some.lines.push_back({ -1, "hello" });
    check(navidrome::lyricsPanelStatusForResult(some, "boom") == LyricsPanelStatus::Failed, "an error wins");
    check(navidrome::lyricsPanelStatusForResult(none, "") == LyricsPanelStatus::NoLyrics, "empty answer = no lyrics");
    check(navidrome::lyricsPanelStatusForResult(some, "") == LyricsPanelStatus::Showing, "lines = showing");
    check(std::string(navidrome::lyricsPanelMessage(LyricsPanelStatus::NoLyrics)) ==
          "No lyrics on the server for this track", "panel message text");
    check(std::string(navidrome::lyricsPanelMessage(LyricsPanelStatus::Showing)).empty(), "showing has no message");
}

TEST_CASE(testLyricsScrollToCenter) {
    check(navidrome::lyricsScrollToCenter(500, 20, 200, 2000) == 410, "the active line lands mid-view");
    check(navidrome::lyricsScrollToCenter(10, 20, 200, 2000) == 0, "never scrolls above the top");
    check(navidrome::lyricsScrollToCenter(1990, 20, 200, 2000) == 1800, "never scrolls past the bottom");
    check(navidrome::lyricsScrollToCenter(50, 20, 200, 150) == 0, "content shorter than the view stays at 0");
}

TEST_CASE(testLyricsWordTiming) {
    const auto sets = navidrome::parseLyricsList(parseJson(R"({"lyricsList":{"structuredLyrics":[{"kind":"main","synced":true,"offset":500,
        "line":[{"start":1000,"value":"Hello world"},{"start":3000,"value":"Plain line"}],
        "cueLine":[{"index":0,"start":1000,"value":"Hello world","cue":[
            {"start":1000,"byteStart":0,"byteEnd":5,"value":"Hello"},
            {"start":1300,"byteStart":5,"byteEnd":6,"value":" "},
            {"start":1400,"byteStart":6,"byteEnd":11,"value":"world"}]}]}]}})"));
    check(sets.size() == 1 && sets[0].synced, "one synced set");
    check(sets[0].lines[0].startMs == 500 && sets[0].lines[0].text == "Hello world", "the plain lines stay as they were");
    check(sets[0].wordTimed.size() == 2, "a word-timed copy is kept for every line");
    check(navidrome::formatLyricsLRC(sets[0]) == "[00:00.50]<00:00.50>Hello <00:00.90>world\n[00:02.50]Plain line",
          "word stamps go in at each cue's byte offset, whitespace cues get none, a line without cues keeps its text");

    const auto cjk = navidrome::parseLyricsList(parseJson(R"({"lyricsList":{"structuredLyrics":[{"synced":true,
        "line":[{"start":0,"value":"你好"}],
        "cueLine":[{"index":0,"start":0,"value":"你好","cue":[
            {"start":0,"byteStart":0,"byteEnd":3,"value":"你"},{"start":400,"byteStart":3,"byteEnd":6,"value":"好"}]}]}]}})"));
    check(navidrome::formatLyricsLRC(cjk[0]) == "[00:00.00]<00:00.00>你<00:00.40>好", "CJK cues get no added spaces");

    const auto syllables = navidrome::parseLyricsList(parseJson(R"({"lyricsList":{"structuredLyrics":[{"synced":true,
        "line":[{"start":0,"value":"World"}],
        "cueLine":[{"index":0,"start":0,"value":"World","cue":[
            {"start":0,"byteStart":0,"byteEnd":2,"value":"Wo"},{"start":500,"byteStart":2,"byteEnd":5,"value":"rld"}]}]}]}})"));
    check(navidrome::formatLyricsLRC(syllables[0]) == "[00:00.00]<00:00.00>Wo<00:00.50>rld", "syllables of one word stay joined");

    const auto broken = navidrome::parseLyricsList(parseJson(R"({"lyricsList":{"structuredLyrics":[{"synced":true,
        "line":[{"start":0,"value":"你好"}],
        "cueLine":[{"index":0,"start":0,"value":"你好","cue":[
            {"start":0,"value":"你"},{"start":100,"byteStart":1,"value":"x"},{"start":200,"byteStart":99,"value":"y"}]}]}]}})"));
    check(navidrome::formatLyricsLRC(broken[0]) == "[00:00.00]你好",
          "cues without byteStart, inside a UTF-8 character or past the end are ignored, never corrupting the text");

    const auto clamped = navidrome::parseLyricsList(parseJson(R"({"lyricsList":{"structuredLyrics":[{"synced":true,"offset":500,
        "line":[{"start":100,"value":"a"}],
        "cueLine":[{"index":0,"start":100,"value":"a","cue":[{"start":100,"byteStart":0,"byteEnd":1,"value":"a"}]}]}]}})"));
    check(navidrome::formatLyricsLRC(clamped[0]) == "[00:00.00]<00:00.00>a", "an early start never goes negative");
}

TEST_CASE(testLyricsTranslationInterleaved) {
    const auto sets = navidrome::parseLyricsList(parseJson(
        R"({"lyricsList":{"structuredLyrics":[
            {"kind":"main","synced":true,"line":[{"start":1000,"value":"one"},{"start":2000,"value":"two"},{"start":3000,"value":"three"}]},
            {"kind":"translation","synced":true,"lang":"zh-hans","line":[{"start":1000,"value":"一"},{"start":2000,"value":"二"},{"start":3000,"value":"三"}]}]}})"));
    check(sets.size() == 1, "the translation set folds into the main one");
    check(sets.size() == 1 && sets[0].lines.size() == 3 && sets[0].lines[0].text == "one",
          "the panel's lines are the main set only");
    check(navidrome::formatLyricsLRC(sets[0]) ==
          "[00:01.00]one\n[00:01.00]一\n[00:02.00]two\n[00:02.00]二\n[00:03.00]three\n[00:03.00]三",
          "each translation sits under its line with the same timestamp, the bilingual LRC layout");

    const auto offTiming = navidrome::parseLyricsList(parseJson(
        R"({"lyricsList":{"structuredLyrics":[
            {"kind":"main","synced":true,"line":[{"start":1000,"value":"one"},{"start":2000,"value":"two"}]},
            {"kind":"translation","synced":true,"line":[{"start":500,"value":"early"},{"start":1234,"value":"yi"},{"start":2005,"value":"er"}]}]}})"));
    check(navidrome::formatLyricsLRC(offTiming[0]) == "[00:01.00]one\n[00:01.00]yi\n[00:02.00]two\n[00:02.00]er",
          "a translation line goes under the line playing at its start, one before the first line is dropped");
}

TEST_CASE(testLyricsTranslationBeforeNextLine) {
    using navidrome::LyricsTranslationLayout;
    const auto sets = navidrome::parseLyricsList(parseJson(
        R"({"lyricsList":{"structuredLyrics":[
            {"kind":"main","synced":true,"line":[{"start":1000,"value":"one"},{"start":2000,"value":"two"},{"start":3000,"value":"three"}]},
            {"kind":"translation","synced":true,"line":[{"start":1000,"value":"yi"},{"start":3000,"value":"san"}]}]}})"));
    check(navidrome::formatLyricsLRC(sets[0], LyricsTranslationLayout::BeforeNextLine, 10000) ==
          "[00:01.00]one\n[00:02.00]yi\n[00:02.00]two\n[00:03.00]three\n[00:11.00]san",
          "a translation takes the next line's timestamp, the last one a second past the track's end");
    check(navidrome::formatLyricsLRC(sets[0], LyricsTranslationLayout::BeforeNextLine) ==
          "[00:01.00]one\n[00:02.00]yi\n[00:02.00]two\n[00:03.00]three\n[00:03.00]san",
          "without a track length the last translation keeps its line's timestamp");
    check(navidrome::formatLyricsLRC(sets[0], LyricsTranslationLayout::WithOriginal, 10000) ==
          "[00:01.00]one\n[00:01.00]yi\n[00:02.00]two\n[00:03.00]three\n[00:03.00]san",
          "the default layout ignores the track length");
    check(navidrome::lyricsTranslationLayoutFromInt(1) == LyricsTranslationLayout::BeforeNextLine
          && navidrome::lyricsTranslationLayoutFromInt(0) == LyricsTranslationLayout::WithOriginal
          && navidrome::lyricsTranslationLayoutFromInt(7) == LyricsTranslationLayout::WithOriginal,
          "an unknown stored value falls back to the default layout");
    check(navidrome::lyricsTranslationLayoutOptions().size() == 2
          && navidrome::lyricsTranslationLayoutOptions()[1].value == LyricsTranslationLayout::BeforeNextLine,
          "the options list both layouts in the order the prefs pages show them");
}

TEST_CASE(testLyricsTranslationWordTiming) {
    const auto sets = navidrome::parseLyricsList(parseJson(
        R"({"lyricsList":{"structuredLyrics":[
            {"kind":"main","synced":true,"line":[{"start":1234,"value":"ab"},{"start":5000,"value":"cd"}],
             "cueLine":[{"index":0,"start":1234,"value":"ab","cue":[{"start":1234,"byteStart":0,"value":"a"},{"start":1500,"byteStart":1,"value":"b"}]},
                        {"index":1,"start":5000,"value":"cd","cue":[{"start":5000,"byteStart":0,"value":"c"},{"start":5200,"byteStart":1,"value":"d"}]}]},
            {"kind":"translation","synced":true,"line":[{"start":1234,"value":"jia"},{"start":5000,"value":"yi"}]}]}})"));
    check(navidrome::formatLyricsLRC(sets[0]) ==
          "[00:01.23]<00:01.23>a<00:01.50>b\n[00:01.23]jia\n[00:05.00]<00:05.00>c<00:05.20>d\n[00:05.00]yi",
          "word stamps and translations go together");
}

TEST_CASE(testLyricsTranslationFallbacks) {
    const auto onlyTranslation = navidrome::parseLyricsList(parseJson(
        R"({"lyricsList":{"structuredLyrics":[{"kind":"translation","synced":true,"line":[{"start":0,"value":"x"}]}]}})"));
    check(onlyTranslation.size() == 1 && onlyTranslation[0].lines.size() == 1,
          "a translation-only answer is shown instead of nothing");
    check(onlyTranslation[0].translation.empty() && navidrome::formatLyricsLRC(onlyTranslation[0]) == "[00:00.00]x",
          "and it is not folded into itself");

    const auto pronunciation = navidrome::parseLyricsList(parseJson(
        R"({"lyricsList":{"structuredLyrics":[{"kind":"pronunciation","synced":true,"line":[{"start":0,"value":"ni hao"}]},
            {"kind":"main","synced":true,"line":[{"start":0,"value":"你好"}]}]}})"));
    check(pronunciation.size() == 1 && pronunciation[0].lines[0].text == "你好", "the main set wins over another kind");

    const auto karaoke = navidrome::parseLyricsList(parseJson(
        R"({"lyricsList":{"structuredLyrics":[{"kind":"karaoke","synced":true,"line":[{"start":0,"value":"k"}]}]}})"));
    check(karaoke.size() == 1 && karaoke[0].lines[0].text == "k", "a custom kind is used when it is all there is");

    const auto plainMain = navidrome::parseLyricsList(parseJson(
        R"({"lyricsList":{"structuredLyrics":[{"kind":"main","synced":false,"line":[{"value":"a"}]},
            {"kind":"translation","synced":true,"line":[{"start":0,"value":"b"}]}]}})"));
    check(plainMain.size() == 1 && plainMain[0].translation.empty() && navidrome::formatLyricsLRC(plainMain[0]) == "a",
          "an unsynced main set takes no timed translation");
}

TEST_CASE(testLyricsMetaText) {
    navidrome::Lyrics synced;
    synced.synced = true;
    synced.lines = { { 0, "Intro" }, { 5000, "" }, { 62340, "Hello" } };
    check(navidrome::formatLyricsLRC(synced) == "[00:00.00]Intro\n[00:05.00]\n[01:02.34]Hello",
          "LRC keeps empty timed lines, which end the previous line");

    navidrome::Lyrics plain;
    plain.lines = { { -1, "Line one" }, { -1, "" }, { -1, "Line two" } };
    check(navidrome::formatLyricsLRC(plain) == "Line one\n\nLine two", "unsynced text keeps its stanza breaks and no timestamps");

    check(navidrome::formatLyricsLRC(navidrome::Lyrics{}).empty(), "no lyrics, no text");
}

TEST_CASE(testServerInfoExtensionVersion) {
    navidrome::ServerInfo caps;
    caps.openSubsonic = true;
    caps.extensionsKnown = true;
    caps.extensions.push_back({ "songLyrics", { 1 } });
    check(!caps.hasExtensionVersion("songLyrics", 2), "v1 only: no word timings");
    check(caps.hasExtensionVersion("songLyrics", 1), "v1 advertised");
    caps.extensions.clear();
    caps.extensions.push_back({ "songLyrics", { 1, 2 } });
    check(caps.hasExtensionVersion("songLyrics", 2), "v2 advertised");
    check(!caps.hasExtensionVersion("missing", 1), "unknown extension: false");
}
}
