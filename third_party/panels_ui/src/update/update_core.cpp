#include "update_core.h"
#include "../mcp/json.h"
#include "../../third_party/miniz/miniz.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <system_error>

namespace pui::update {

namespace fs = std::filesystem;

namespace {

fs::path to_path(const std::string& utf8) {
    return fs::path(std::u8string(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size()));
}

std::string to_utf8(const fs::path& p) {
    const std::u8string s = p.u8string();
    return std::string(reinterpret_cast<const char*>(s.data()), s.size());
}

bool write_file(const fs::path& p, const std::string& data) {
#ifdef _WIN32
    FILE* f = _wfopen(p.c_str(), L"wb");
#else
    FILE* f = fopen(p.c_str(), "wb");
#endif
    if (!f) return false;
    const bool ok = data.empty() || fwrite(data.data(), 1, data.size(), f) == data.size();
    return fclose(f) == 0 && ok;
}

bool safe_relative(std::string_view p) {
    if (p.empty() || p.front() == '/' || p.find('\\') != std::string_view::npos || p.find(':') != std::string_view::npos)
        return false;
    std::size_t start = 0;
    while (start <= p.size()) {
        const std::size_t end = (std::min)(p.find('/', start), p.size());
        const std::string_view seg = p.substr(start, end - start);
        if (seg.empty() || seg == "." || seg == "..") return false;
        start = end + 1;
    }
    return true;
}

bool starts_with(std::string_view s, std::string_view prefix) { return s.substr(0, prefix.size()) == prefix; }

struct Sha256 {
    std::array<std::uint32_t, 8> h{ 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                    0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    static std::uint32_t rotr(std::uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
    void block(const unsigned char* p) {
        static const std::uint32_t k[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
            0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
            0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
            0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
            0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
            0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };
        std::uint32_t w[64];
        for (int i = 0; i < 16; ++i)
            w[i] = (std::uint32_t)p[i * 4] << 24 | (std::uint32_t)p[i * 4 + 1] << 16 | (std::uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
        for (int i = 16; i < 64; ++i) {
            const std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            const std::uint32_t t1 = hh + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
            const std::uint32_t t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
};

}

const std::vector<Component>& known_components() {
    static const std::vector<Component> c = {
        { "foo_ui_panels", "Panels UI", "santiagorod92/foo_ui_panels" },
        { "foo_js_panel", "JS Panel", "santiagorod92/foo_js_panel" },
        { "foo_navidrome", "Navidrome", "santiagorod92/foo_navidrome" },
    };
    return c;
}

Version parse_version(std::string_view text) {
    Version v;
    if (!text.empty() && (text.front() == 'v' || text.front() == 'V')) text.remove_prefix(1);
    int* parts[3] = { &v.major, &v.minor, &v.patch };
    std::size_t i = 0;
    for (int n = 0; n < 3; ++n) {
        if (i >= text.size() || text[i] < '0' || text[i] > '9') return Version{};
        long value = 0;
        while (i < text.size() && text[i] >= '0' && text[i] <= '9') {
            value = value * 10 + (text[i++] - '0');
            if (value > 1000000) return Version{};
        }
        *parts[n] = (int)value;
        if (n < 2) {
            if (i >= text.size() || text[i] != '.') return Version{};
            ++i;
        }
    }
    if (i < text.size() && text[i] != '-' && text[i] != '+') return Version{};
    v.release = i == text.size();
    v.valid = true;
    return v;
}

int compare_versions(const Version& a, const Version& b) {
    if (a.major != b.major) return a.major < b.major ? -1 : 1;
    if (a.minor != b.minor) return a.minor < b.minor ? -1 : 1;
    if (a.patch != b.patch) return a.patch < b.patch ? -1 : 1;
    if (a.release != b.release) return a.release ? 1 : -1;
    return 0;
}

bool is_newer(std::string_view candidate, std::string_view installed) {
    const Version c = parse_version(candidate), i = parse_version(installed);
    return c.valid && c.release && i.valid && compare_versions(c, i) > 0;
}

bool parse_release(std::string_view json, std::string_view file, Release& out, std::string& error) {
    mcp::Json j;
    if (!mcp::Json::parse(json, j) || !j.is_object()) { error = "the release list is not JSON"; return false; }
    if (j["draft"].as_bool() || j["prerelease"].as_bool()) { error = "the latest release is a pre-release"; return false; }
    const std::string& tag = j["tag_name"].as_string();
    const Version v = parse_version(tag);
    if (!v.valid || !v.release) { error = "the latest release has no version (" + tag + ")"; return false; }
    out = Release{};
    out.version = tag.substr(tag[0] == 'v' || tag[0] == 'V' ? 1 : 0);
    out.notes = j["body"].as_string();
    const std::string asset = std::string(file) + "_" + out.version + ".fb2k-component";
    for (const auto& a : j["assets"].items()) {
        if (a["name"].as_string() != asset) continue;
        out.url = a["browser_download_url"].as_string();
        const std::string& digest = a["digest"].as_string();
        if (starts_with(digest, "sha256:")) out.sha256 = digest.substr(7);
        out.size = (std::uint64_t)a["size"].as_number();
    }
    if (out.url.empty()) { error = "release " + out.version + " has no " + asset; return false; }
    if (!starts_with(out.url, "https://github.com/")) { error = "release " + out.version + " is not on github.com"; return false; }
    if (out.sha256.size() != 64) { error = "release " + out.version + " has no SHA-256 checksum"; return false; }
    for (char& c : out.sha256) {
        if (c >= 'A' && c <= 'F') c = (char)(c - 'A' + 'a');
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) { error = "release " + out.version + " has a bad checksum"; return false; }
    }
    return true;
}

std::string notes_excerpt(std::string_view notes, std::size_t max_lines, std::size_t max_chars) {
    std::string out;
    std::size_t lines = 0, start = 0;
    while (start < notes.size()) {
        std::size_t end = notes.find('\n', start);
        if (end == std::string_view::npos) end = notes.size();
        std::string line(notes.substr(start, end - start));
        start = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty() || starts_with(line, "## ")) continue;
        if (starts_with(line, "### ")) line = line.substr(4) + ":";
        else if (starts_with(line, "- ") || starts_with(line, "* ")) line = "\xE2\x80\xA2 " + line.substr(2);
        std::string clean;
        for (char c : line)
            if (c != '`' && c != '*') clean += c;
        if (clean.size() > max_chars) {
            std::size_t cut = max_chars;
            while (cut > 0 && (clean[cut] & 0xC0) == 0x80) --cut;
            const std::size_t space = clean.rfind(' ', cut);
            clean = clean.substr(0, space != std::string::npos && space > max_chars / 2 ? space : cut) + "\xE2\x80\xA6";
        }
        if (lines == max_lines) break;
        out += clean + "\n";
        ++lines;
    }
    return out;
}

std::string sha256_hex(std::string_view data) {
    Sha256 s;
    const auto* p = reinterpret_cast<const unsigned char*>(data.data());
    std::size_t n = data.size();
    while (n >= 64) { s.block(p); p += 64; n -= 64; }
    unsigned char tail[128] = {};
    std::memcpy(tail, p, n);
    tail[n] = 0x80;
    const std::size_t total = n + 9 <= 64 ? 64 : 128;
    const std::uint64_t bits = (std::uint64_t)data.size() * 8;
    for (int i = 0; i < 8; ++i) tail[total - 1 - i] = (unsigned char)(bits >> (8 * i));
    s.block(tail);
    if (total == 128) s.block(tail + 64);
    static const char hex[] = "0123456789abcdef";
    std::string out;
    for (std::uint32_t w : s.h)
        for (int i = 3; i >= 0; --i) {
            const unsigned b = (w >> (8 * i)) & 0xff;
            out += hex[b >> 4];
            out += hex[b & 15];
        }
    return out;
}

const char* platform_dir() {
#if defined(__APPLE__)
    return "mac/";
#elif defined(_M_ARM64EC)
    return "arm64ec/";
#elif defined(_M_X64) || defined(__x86_64__)
    return "x64/";
#elif defined(_M_IX86) || defined(__i386__)
    return "";
#else
    return nullptr;
#endif
}

bool extract_package(const std::string& zip, std::string_view file, std::string_view dir,
                     std::vector<Entry>& out, std::string& error) {
    constexpr std::uint64_t kMaxTotal = 256ull << 20;
    const bool mac = dir == "mac/";
    const std::string main = mac ? std::string(file) + ".component/Contents/MacOS/" + std::string(file)
                                 : std::string(file) + ".dll";
    const std::string bundle = std::string(file) + ".component/";
    mz_zip_archive z{};
    if (!mz_zip_reader_init_mem(&z, zip.data(), zip.size(), 0)) { error = "the package is not a zip file"; return false; }
    out.clear();
    std::uint64_t total = 0;
    bool ok = true, found = false;
    const mz_uint n = mz_zip_reader_get_num_files(&z);
    for (mz_uint i = 0; i < n && ok; ++i) {
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&z, i, &st)) { error = "the package is damaged"; ok = false; break; }
        if (st.m_is_directory) continue;
        const std::string_view name = st.m_filename;
        std::string rel;
        if (dir.empty()) {
            if (name.find('/') != std::string_view::npos) continue;
            rel = std::string(name);
        } else {
            if (!starts_with(name, dir)) continue;
            rel = std::string(name.substr(dir.size()));
            if (mac && !starts_with(rel, bundle)) continue;
        }
        if (!safe_relative(rel)) { error = "the package has an unsafe path: " + std::string(name); ok = false; break; }
        total += st.m_uncomp_size;
        if (total > kMaxTotal) { error = "the package is too large"; ok = false; break; }
        Entry e;
        e.path = rel;
        e.data.resize((std::size_t)st.m_uncomp_size);
        if (!mz_zip_reader_extract_to_mem(&z, i, e.data.data(), e.data.size(), 0)) {
            error = "the package is damaged (" + rel + ")";
            ok = false;
            break;
        }
        e.executable = mac && starts_with(rel, bundle + "Contents/MacOS/");
        if (rel == main) found = true;
        out.push_back(std::move(e));
    }
    mz_zip_reader_end(&z);
    if (ok && !found) { error = "the package has no " + std::string(dir) + main; ok = false; }
    if (!ok) out.clear();
    return ok;
}

bool stage(const std::vector<Entry>& entries, const std::string& work_dir, const std::string& user_components,
           std::string_view file, std::string& error) {
    std::error_code ec;
    const auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path root = to_path(work_dir) / ("stage-" + std::to_string(tick));
    const fs::path staged = root / to_path(std::string(file));
    auto cleanup = [&] {
        fs::remove_all(root, ec);
        fs::remove(to_path(work_dir), ec);
    };
    auto fail = [&](const std::string& why) {
        error = why;
        cleanup();
        return false;
    };
    for (const auto& e : entries) {
        if (!safe_relative(e.path)) return fail("unsafe path " + e.path);
        const fs::path p = staged / to_path(e.path);
        fs::create_directories(p.parent_path(), ec);
        if (ec || !write_file(p, e.data)) return fail("cannot write " + to_utf8(p));
        if (e.executable) {
            fs::permissions(p, fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec |
                                   fs::perms::others_read | fs::perms::others_exec, ec);
            if (ec) return fail("cannot mark " + to_utf8(p) + " executable");
        }
    }
    const fs::path installed = to_path(user_components) / to_path(std::string(file));
    for (auto it = fs::directory_iterator(installed, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        const std::string name = to_utf8(it->path().filename());
        const bool packaged = std::any_of(entries.begin(), entries.end(), [&](const Entry& e) {
            return e.path == name || starts_with(e.path, name + "/");
        });
        if (packaged) continue;
        std::error_code copy_ec;
        fs::copy(it->path(), staged / it->path().filename(), fs::copy_options::recursive | fs::copy_options::copy_symlinks, copy_ec);
        if (copy_ec) return fail("cannot keep " + to_utf8(it->path()) + ": " + copy_ec.message());
    }
    ec.clear();
    const fs::path pending = to_path(user_components) / "pending";
    const fs::path dest = pending / to_path(std::string(file));
    fs::create_directories(pending, ec);
    if (ec) return fail("cannot create " + to_utf8(pending) + ": " + ec.message());
    fs::remove_all(dest, ec);
    if (ec) return fail("cannot replace " + to_utf8(dest) + ": " + ec.message());
    fs::rename(staged, dest, ec);
    if (ec) return fail("cannot move the update to " + to_utf8(dest) + ": " + ec.message());
    cleanup();
    return true;
}

std::string find_user_components(const std::string& module_path, std::string_view file) {
    std::error_code ec;
    const std::string name(file);
    for (fs::path p = to_path(module_path); p.has_relative_path(); p = p.parent_path()) {
        if (to_utf8(p.filename()) == name && fs::is_directory(p, ec) && component_folder(to_utf8(p.parent_path()), file))
            return to_utf8(p.parent_path());
    }
    return {};
}

bool component_folder(const std::string& user_components, std::string_view file) {
    std::error_code ec;
    const std::string name(file);
    const fs::path dir = to_path(user_components) / to_path(name);
    return fs::is_regular_file(dir / to_path(name + ".dll"), ec) || fs::is_directory(dir / to_path(name + ".component"), ec);
}

}
