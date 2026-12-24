#include "TestHarness.h"
#include "../src/core/LocalPaths.h"

#include <string>

TEST_CASE(testLocalPathMappingParse) {
    const auto mappings = navidrome::parsePathMappings(
        "\n"
        "  /music=D:\\Music  \r\n"
        "# a comment line\n"
        "/music2/=E:\\Music2\\\r"
        "broken line without equals\n"
        "=/only-local\n"
        "/only-server=\n");
    check(mappings.size() == 3, "three valid mappings parsed from a multi-line text");
    check(mappings[0].from == "/music2" && mappings[0].to == "E:\\Music2",
          "the longest server prefix sorts first, a trailing separator is stripped");
    check(mappings[1].from == "/music" && mappings[1].to == "D:\\Music",
          "spaces, CRLF, comments and CR-only lines are handled");
    check(mappings[2].from.empty() && mappings[2].to == "/only-local",
          "a line with no server path is the mapping for relative paths and sorts last");
    check(navidrome::parsePathMappings("   \r\n\r\n").empty(), "blank lines have no mappings");

    const auto duplicate = navidrome::parsePathMappings("/music=D:\\One\n/music=E:\\Two\n");
    check(navidrome::mapMediaPath("/music/a.flac", duplicate, true) == "D:\\One\\a.flac",
          "the first mapping with the same prefix wins");

    const auto equals = navidrome::parsePathMappings("/a=D:\\A=2024");
    check(equals.size() == 1 && equals[0].to == "D:\\A=2024",
          "the first '=' splits the line, later ones stay in the target");
}

TEST_CASE(testLocalPathMappingLookup) {
    const auto mappings = navidrome::parsePathMappings(
        "/music=D:\\Music\n"
        "/music2=E:\\Music2\n");
    check(navidrome::mapMediaPath("/music/Artist/Album/03 - Song.flac", mappings, true) ==
              "D:\\Music\\Artist\\Album\\03 - Song.flac",
          "server path maps onto the local prefix, separators become backslashes");
    check(navidrome::mapMediaPath("/music2/Album/song.dsf", mappings, true) ==
              "E:\\Music2\\Album\\song.dsf",
          "the longer prefix wins over the shorter one");
    check(navidrome::mapMediaPath("/musicvideo/song.flac", mappings, true).empty(),
          "a shared prefix that is not a directory boundary does not match");
    check(navidrome::mapMediaPath("/music", mappings, true) == "D:\\Music",
          "the mount point itself maps to the local root");
    check(navidrome::mapMediaPath("/music/a.flac", {}, true).empty(), "no mappings map to nothing");
}

TEST_CASE(testLocalPathMappingForms) {
    const auto mappings = navidrome::parsePathMappings("/srv/media=D:");
    check(navidrome::mapMediaPath("/srv/media/Artist/a.flac", mappings, true) ==
              "D:\\Artist\\a.flac",
          "a drive-letter target gets a separator before the rest of the path");
    check(navidrome::mapMediaPath("/srv/media//Artist///a.flac", mappings, false) ==
              "D:/Artist///a.flac",
          "only the leading separators are collapsed");

    const auto unc = navidrome::parsePathMappings("/music=\\\\nas\\share\\Music");
    check(navidrome::mapMediaPath("/music/Artist/a.flac", unc, true) ==
              "\\\\nas\\share\\Music\\Artist\\a.flac",
          "a UNC target maps with backslashes on Windows");

    const auto mixed = navidrome::parsePathMappings("/Music=D:\\Music");
    check(navidrome::mapMediaPath("/music/Artist/a.flac", mixed, true) ==
              "D:\\Music\\Artist\\a.flac",
          "Windows prefix matching ignores ASCII case");
    check(navidrome::mapMediaPath("/music/Artist/a.flac", mixed, false).empty(),
          "POSIX prefix matching stays case-sensitive");
}

TEST_CASE(testLocalPathMappingEdges) {
    const auto root = navidrome::parsePathMappings("/=D:\\Music");
    check(navidrome::mapMediaPath("/Artist/Album/a.flac", root, true) ==
              "D:\\Music\\Artist\\Album\\a.flac",
          "a root mapping matches any absolute server path");
    check(navidrome::mapMediaPath("Artist/a.flac", root, true).empty(),
          "a root mapping still refuses relative paths");

    const auto utf8 = navidrome::parsePathMappings("/m\u00fasica=/Volumes/M\u00fasica");
    check(navidrome::mapMediaPath("/m\u00fasica/\u97f3\u4e50/\u58f0\u97f3.aac", utf8, false) ==
              "/Volumes/M\u00fasica/\u97f3\u4e50/\u58f0\u97f3.aac",
          "non-ASCII server and local paths pass through byte for byte");
}

TEST_CASE(testLocalPathRelativeMapping) {
    const auto mappings = navidrome::parsePathMappings("=D:\\Music\n/music=E:\\Real\n");
    check(navidrome::mapMediaPath("Artist/Album/01.flac", mappings, true) == "D:\\Music\\Artist\\Album\\01.flac",
          "a relative server path goes under the mapping with no server side");
    check(navidrome::mapMediaPath("/music/Artist/01.flac", mappings, true) == "E:\\Real\\Artist\\01.flac",
          "an absolute path still uses its own mapping");
    check(navidrome::mapMediaPath("/other/01.flac", mappings, true).empty(),
          "the relative mapping never catches an absolute path");
    check(navidrome::mapMediaPath("", mappings, true).empty(), "an empty path maps to nothing");
    check(navidrome::mapMediaPath("Artist/../../x.flac", mappings, true).empty(),
          "a '..' segment in a relative path is rejected");
    check(navidrome::mapMediaPath("Artist/01.flac", navidrome::parsePathMappings("=/Volumes/Music"), false)
              == "/Volumes/Music/Artist/01.flac",
          "a POSIX target keeps forward slashes");
    check(navidrome::mapMediaPath("Rock/01.flac", navidrome::parsePathMappings("=D:\\All\nRock=E:\\Rock"), true)
              == "E:\\Rock\\01.flac",
          "a relative server prefix wins over the catch-all line");
}

TEST_CASE(testLocalPathRealPathDetection) {
    check(navidrome::isAbsoluteServerPath("/music/Artist/a.flac"), "a POSIX server path is a real path");
    check(navidrome::isAbsoluteServerPath("C:\\Music\\a.flac") && navidrome::isAbsoluteServerPath("d:/Music/a.flac"),
          "a Windows drive path is a real path");
    check(navidrome::isAbsoluteServerPath("\\\\nas\\share\\a.flac"), "a UNC server path is a real path");
    check(!navidrome::isAbsoluteServerPath("Nickelback/The Long Road/02 - Do This Anymore.flac"),
          "Navidrome's fake relative path without Report Real Path is not a real path");
    check(!navidrome::isAbsoluteServerPath(""), "an empty path is not a real path");

    check(navidrome::serverPathRoot("/music/Artist/a.flac") == "/music", "the root of a POSIX path is its first folder");
    check(navidrome::serverPathRoot("/music2") == "/music2", "a path with one folder is its own root");
    check(navidrome::serverPathRoot("C:\\Music\\a.flac") == "C:\\Music", "the root of a drive path keeps the drive");
}

TEST_CASE(testLocalPathRejectsParentSegments) {
    const auto mappings = navidrome::parsePathMappings("/music=D:\\Music");
    check(navidrome::mapMediaPath("/music/../../Windows/win.ini", mappings, true).empty(),
          "a '..' segment never maps outside the local folder");
    check(navidrome::mapMediaPath("/music/A\\..\\..\\x.flac", mappings, true).empty(),
          "a '..' segment between backslashes is rejected too");
    check(navidrome::mapMediaPath("/music/A..B/..x.flac", mappings, true) == "D:\\Music\\A..B\\..x.flac",
          "dots inside a name are not a parent segment");
    check(navidrome::hasParentSegment("..") && !navidrome::hasParentSegment("/music/."),
          "only a whole '..' segment counts");
}
