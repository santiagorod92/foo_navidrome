#if defined(_WIN32)
#if !defined(WIN32_LEAN_AND_MEAN)
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <wincrypt.h>
#else
#include <CommonCrypto/CommonDigest.h>
#endif

#include "MediaEnrichmentLogic.h"
#include "OfflineCache.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <system_error>

#if defined(_WIN32)
#pragma comment(lib, "advapi32.lib")
#endif

namespace navidrome {

namespace {

#if defined(_WIN32)
std::string md5Hex(const std::string& input) {
    HCRYPTPROV provider = 0;
    HCRYPTHASH hash = 0;
    if (!CryptAcquireContextW(&provider, nullptr, nullptr, PROV_RSA_FULL,
                              CRYPT_VERIFYCONTEXT)) return {};
    if (!CryptCreateHash(provider, CALG_MD5, 0, 0, &hash)) {
        CryptReleaseContext(provider, 0);
        return {};
    }
    const bool updated = CryptHashData(
        hash, reinterpret_cast<const BYTE*>(input.data()),
        static_cast<DWORD>(input.size()), 0) != FALSE;
    BYTE digest[16] = {};
    DWORD digestSize = sizeof(digest);
    const bool read = updated &&
        CryptGetHashParam(hash, HP_HASHVAL, digest, &digestSize, 0) != FALSE;
    CryptDestroyHash(hash);
    CryptReleaseContext(provider, 0);
    if (!read || digestSize != sizeof(digest)) return {};

    std::ostringstream output;
    output << std::hex << std::setfill('0');
    for (BYTE byte : digest) output << std::setw(2) << static_cast<unsigned>(byte);
    return output.str();
}
#else
std::string md5Hex(const std::string& input) {
    unsigned char digest[CC_MD5_DIGEST_LENGTH] = {};
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    CC_MD5(input.data(), static_cast<CC_LONG>(input.size()), digest);
#pragma clang diagnostic pop

    std::ostringstream output;
    output << std::hex << std::setfill('0');
    for (unsigned char byte : digest)
        output << std::setw(2) << static_cast<unsigned>(byte);
    return output.str();
}
#endif

bool startsWithCaseInsensitive(const std::string& value, const char* prefix) {
    const std::size_t length = std::strlen(prefix);
    if (value.size() < length) return false;
    for (std::size_t index = 0; index < length; ++index) {
        if (std::tolower(static_cast<unsigned char>(value[index])) !=
            std::tolower(static_cast<unsigned char>(prefix[index]))) return false;
    }
    return true;
}

bool startsWithBytes(const std::vector<std::uint8_t>& bytes,
                     const std::uint8_t* expected, std::size_t count) {
    return bytes.size() >= count && std::memcmp(bytes.data(), expected, count) == 0;
}

int subsonicErrorCode(const std::vector<std::uint8_t>& bytes) {
    const std::string text(bytes.begin(), bytes.end());
    if (text.find("subsonic-response") == std::string::npos &&
        text.find("subsonic_response") == std::string::npos) return -1;
    auto position = text.find("\"code\"");
    if (position == std::string::npos) position = text.find("'code'");
    if (position == std::string::npos) position = text.find("code=");
    if (position == std::string::npos) return -1;
    position = text.find_first_of("0123456789", position + 5);
    if (position == std::string::npos) return -1;
    int value = 0;
    while (position < text.size() && std::isdigit(static_cast<unsigned char>(text[position]))) {
        value = value * 10 + (text[position] - '0');
        ++position;
    }
    return value;
}
}

std::string uriEncode(const std::string& value) {
    static constexpr char hex[] = "0123456789ABCDEF";
    std::string result;
    result.reserve(value.size());
    for (unsigned char byte : value) {
        if (std::isalnum(byte) || byte == '-' || byte == '_' || byte == '.' || byte == '~') {
            result.push_back(static_cast<char>(byte));
        } else {
            result.push_back('%');
            result.push_back(hex[byte >> 4]);
            result.push_back(hex[byte & 0x0f]);
        }
    }
    return result;
}

std::string uriDecode(const std::string& value) {
    auto hexValue = [](char value) -> int {
        if (value >= '0' && value <= '9') return value - '0';
        if (value >= 'a' && value <= 'f') return value - 'a' + 10;
        if (value >= 'A' && value <= 'F') return value - 'A' + 10;
        return -1;
    };
    std::string result;
    result.reserve(value.size());
    for (std::size_t index = 0; index < value.size(); ++index) {
        if (value[index] == '%' && index + 2 < value.size()) {
            const int high = hexValue(value[index + 1]);
            const int low = hexValue(value[index + 2]);
            if (high >= 0 && low >= 0) {
                result.push_back(static_cast<char>((high << 4) | low));
                index += 2;
                continue;
            }
        }
        result.push_back(value[index]);
    }
    return result;
}

std::string normalizeMediaServerUrl(const std::string& value) {
    std::string result = value;
    while (!result.empty() && (result.front() == ' ' || result.front() == '\t'))
        result.erase(result.begin());
    while (!result.empty() && (result.back() == '/' || result.back() == ' ' ||
                               result.back() == '\t')) result.pop_back();
    const auto schemeEnd = result.find("://");
    if (schemeEnd == std::string::npos) return result;
    const auto authorityEnd = result.find('/', schemeEnd + 3);
    const auto lowerEnd = authorityEnd == std::string::npos ? result.size() : authorityEnd;
    std::transform(result.begin(), result.begin() + lowerEnd, result.begin(),
        [](unsigned char byte) { return static_cast<char>(std::tolower(byte)); });
    return result;
}

std::string buildCoverArtUrl(const std::string& serverUrl,
                             const std::string& username,
                             const std::string& password,
                             const std::string& salt,
                             const std::string& coverId,
                             int size) {
    auto result = normalizeMediaServerUrl(serverUrl) + "/rest/getCoverArt.view?u=" +
        uriEncode(username) + "&t=" + md5Hex(password + salt) + "&s=" + uriEncode(salt) +
        "&v=1.16.1&c=foo_navidrome&f=json&id=" + uriEncode(coverId);
    if (size > 0) result += "&size=" + std::to_string(size);
    return result;
}

FetchClass classifyHttpStatus(std::uint32_t status) {
    if (status == 200) return FetchClass::Ok;
    if (status == 401 || status == 403) return FetchClass::Auth;
    if (status == 404 || status == 410) return FetchClass::NotFound;
    if (status >= 500 && status < 600) return FetchClass::ServerError;
    return FetchClass::Transport;
}

FetchClass classifyBody(const std::string& contentType,
                        const std::vector<std::uint8_t>& bytes,
                        std::size_t maxBytes) {
    if (bytes.empty() || bytes.size() > maxBytes) return FetchClass::InvalidContent;
    const int errorCode = subsonicErrorCode(bytes);
    if (errorCode == 70) return FetchClass::NotFound;
    if (errorCode == 40 || errorCode == 41 || errorCode == 44) return FetchClass::Auth;
    if (errorCode > 0) return FetchClass::ServerError;

    static constexpr std::uint8_t jpeg[] = {0xff, 0xd8, 0xff};
    static constexpr std::uint8_t png[] = {0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a};
    static constexpr std::uint8_t gif[] = {'G', 'I', 'F', '8'};
    static constexpr std::uint8_t bmp[] = {'B', 'M'};
    const bool knownMagic = startsWithBytes(bytes, jpeg, sizeof(jpeg)) ||
        startsWithBytes(bytes, png, sizeof(png)) ||
        startsWithBytes(bytes, gif, sizeof(gif)) ||
        startsWithBytes(bytes, bmp, sizeof(bmp)) ||
        (bytes.size() >= 12 && std::memcmp(bytes.data(), "RIFF", 4) == 0 &&
         std::memcmp(bytes.data() + 8, "WEBP", 4) == 0);
    if (knownMagic || startsWithCaseInsensitive(contentType, "image/")) return FetchClass::Ok;
    return FetchClass::InvalidContent;
}

CoverCache& CoverCache::instance() {
    static CoverCache cache;
    return cache;
}

std::string CoverCache::makeKey(const std::string& serverUrl,
                                const std::string& username,
                                const std::string& coverId) const {
    const auto server = normalizeMediaServerUrl(serverUrl);
    return std::to_string(server.size()) + ":" + server +
        std::to_string(username.size()) + ":" + username +
        std::to_string(coverId.size()) + ":" + coverId;
}

std::vector<std::uint8_t> CoverCache::get(const std::string& serverUrl,
                                          const std::string& username,
                                          const std::string& coverId) {
    const auto key = makeKey(serverUrl, username, coverId);
    std::string diskName;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const auto found = m_cache.find(key);
        if (found != m_cache.end()) {
            found->second.accessSequence = ++m_accessSequence;
            return found->second.bytes;
        }
        if (m_diskRoot.empty()) return {};
        diskName = diskFileName(serverUrl, username, coverId);
    }
    auto bytes = readDisk(diskName);
    if (bytes.empty()) return {};
    std::lock_guard<std::mutex> lock(m_mutex);
    putMemory(key, bytes);
    return bytes;
}

void CoverCache::put(const std::string& serverUrl,
                     const std::string& username,
                     const std::string& coverId,
                     const std::vector<std::uint8_t>& bytes) {
    if (bytes.empty() || bytes.size() > kMaxBytes) return;
    bool evict = false;
    std::string diskName;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        putMemory(makeKey(serverUrl, username, coverId), bytes);
        if (!m_diskRoot.empty()) {
            diskName = diskFileName(serverUrl, username, coverId);
            evict = ++m_diskWrites % kDiskEvictEvery == 0;
        }
    }
    if (diskName.empty()) return;
    writeDisk(diskName, bytes);
    if (evict) evictDisk();
}

void CoverCache::putMemory(const std::string& key, const std::vector<std::uint8_t>& bytes) {
    auto& entry = m_cache[key];
    m_totalBytes -= entry.bytes.size();
    entry.bytes = bytes;
    entry.accessSequence = ++m_accessSequence;
    m_totalBytes += entry.bytes.size();
    while (m_cache.size() > kMaxEntries || m_totalBytes > kMaxBytes)
        evictLeastRecentlyUsed();
}

void CoverCache::setDiskDirectory(const std::string& rootUtf8, std::uint64_t limitBytes) {
    std::error_code ec;
    if (!rootUtf8.empty()) std::filesystem::create_directories(offline::fsPath(rootUtf8), ec);
    std::lock_guard<std::mutex> lock(m_mutex);
    m_diskRoot = ec ? std::string() : rootUtf8;
    m_diskLimit = limitBytes;
}

std::string CoverCache::diskFileName(const std::string& serverUrl,
                                     const std::string& username,
                                     const std::string& coverId) const {
    return md5Hex(makeKey(serverUrl, username, coverId)) + ".img";
}

std::vector<std::uint8_t> CoverCache::readDisk(const std::string& name) {
    std::string root;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        root = m_diskRoot;
    }
    if (root.empty()) return {};
    const auto path = offline::fsPath(root) / offline::fsPath(name);
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    if (bytes.size() > kMaxBytes) return {};
    std::error_code ec;
    std::filesystem::last_write_time(path, std::filesystem::file_time_type::clock::now(), ec);
    return bytes;
}

void CoverCache::writeDisk(const std::string& name, const std::vector<std::uint8_t>& bytes) {
    std::string root;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        root = m_diskRoot;
    }
    if (root.empty()) return;
    static std::atomic<std::uint64_t> counter{0};
    const auto dir = offline::fsPath(root);
    const auto finalPath = dir / offline::fsPath(name);
    const auto part = dir / offline::fsPath(name + "." + std::to_string(++counter) + ".part");
    {
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        if (!out) return;
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!out) {
            out.close();
            std::error_code ec;
            std::filesystem::remove(part, ec);
            return;
        }
    }
    std::error_code ec;
    std::filesystem::rename(part, finalPath, ec);
    if (ec) std::filesystem::remove(part, ec);
}

std::size_t CoverCache::evictDisk() {
    std::string root;
    std::uint64_t limit = 0;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        root = m_diskRoot;
        limit = m_diskLimit;
    }
    if (root.empty()) return 0;
    const auto dir = offline::fsPath(root);
    std::vector<offline::CacheFile> files;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code fec;
        if (!it->is_regular_file(fec)) continue;
        const auto u8 = it->path().filename().u8string();
        offline::CacheFile f;
        f.name.assign(u8.begin(), u8.end());
        f.size = static_cast<std::uint64_t>(it->file_size(fec));
        const auto t = std::filesystem::last_write_time(it->path(), fec);
        f.mtime = std::chrono::duration_cast<std::chrono::seconds>(t.time_since_epoch()).count();
        files.push_back(std::move(f));
    }
    std::size_t removed = 0;
    for (const auto& name : offline::evictionPlan(std::move(files), limit, 0)) {
        std::error_code rec;
        if (std::filesystem::remove(dir / offline::fsPath(name), rec)) ++removed;
    }
    return removed;
}

void CoverCache::evictLeastRecentlyUsed() {
    if (m_cache.empty()) return;
    const auto oldest = std::min_element(m_cache.begin(), m_cache.end(),
        [](const auto& left, const auto& right) {
            return left.second.accessSequence < right.second.accessSequence;
        });
    m_totalBytes -= oldest->second.bytes.size();
    m_cache.erase(oldest);
}

void CoverCache::clear() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_cache.clear();
    m_totalBytes = 0;
    m_accessSequence = 0;
}

std::string jsEscape(const std::string& value) {
    std::ostringstream result;
    for (unsigned char byte : value) {
        switch (byte) {
        case '\\': result << "\\\\"; break;
        case '"': result << "\\\""; break;
        case '\n': result << "\\n"; break;
        case '\r': result << "\\r"; break;
        case '\t': result << "\\t"; break;
        default:
            if (byte < 0x20) {
                result << "\\u" << std::hex << std::setw(4) << std::setfill('0')
                       << static_cast<unsigned>(byte) << std::dec;
            } else {
                result << static_cast<char>(byte);
            }
        }
    }
    return result.str();
}

std::string buildEsLyricConfigJs(
    const std::string& serverUrl,
    const std::string& username,
    const std::string& password,
    const std::string& salt,
    const std::vector<std::pair<std::string, std::string>>& headers,
    const std::string& componentVersion,
    bool debug) {
    std::ostringstream result;
    result << "// generated by foo_navidrome " << jsEscape(componentVersion)
           << " - do not edit; restart foobar2000 after settings changes\n"
           << "export const config = {\n"
           << "  serverUrl: \"" << jsEscape(normalizeMediaServerUrl(serverUrl)) << "\",\n"
           << "  username: \"" << jsEscape(username) << "\",\n"
           << "  token: \"" << md5Hex(password + salt) << "\",\n"
           << "  salt: \"" << jsEscape(salt) << "\",\n"
           << "  componentVersion: \"" << jsEscape(componentVersion) << "\",\n"
           << "  headers: {";
    for (std::size_t index = 0; index < headers.size(); ++index) {
        if (index != 0) result << ", ";
        result << "\"" << jsEscape(headers[index].first) << "\": \""
               << jsEscape(headers[index].second) << "\"";
    }
    result << "},\n  debug: " << (debug ? "true" : "false") << ",\n};\n";
    return result.str();
}
}
