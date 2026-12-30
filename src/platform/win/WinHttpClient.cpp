#include "stdafx.h"
#include "WinHttpClient.h"
#include "WinUi.h"
#include "../../core/NavidromeDebugLog.h"
#include "../../core/NavidromeSettings.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

#pragma comment(lib, "winhttp.lib")

namespace navidrome::win {

namespace {

void applySecureProtocols(HINTERNET session) {
    DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
#ifdef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3
    protocols |= WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
#endif
    WinHttpSetOption(session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));
}

constexpr const wchar_t* kUserAgent = L"foo_navidrome/1.0";

HINTERNET openSession(const ProxyConfig& proxy) {
    switch (proxy.mode) {
        case ProxyMode::None:
            return WinHttpOpen(kUserAgent, WINHTTP_ACCESS_TYPE_NO_PROXY,
                               WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        case ProxyMode::Custom: {
            const std::wstring name = u8ToWide(proxy.hostPort());
            return WinHttpOpen(kUserAgent, WINHTTP_ACCESS_TYPE_NAMED_PROXY,
                               name.c_str(), WINHTTP_NO_PROXY_BYPASS, 0);
        }
        case ProxyMode::System:
            break;
    }
    if (HINTERNET h = WinHttpOpen(kUserAgent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                  WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0))
        return h;
    static std::once_flag once;
    const DWORD err = GetLastError();
    std::call_once(once, [err] {
        NAVIDROME_WARN("HTTP", "system proxy detection unavailable (err=" + std::to_string(err) +
                                   "), using WinHTTP's default proxy");
    });
    return WinHttpOpen(kUserAgent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                       WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
}

void enableSessionFeatures(HINTERNET session) {
    DWORD decompression = WINHTTP_DECOMPRESSION_FLAG_ALL;
    const bool gzip = WinHttpSetOption(session, WINHTTP_OPTION_DECOMPRESSION,
                                       &decompression, sizeof(decompression));
    DWORD protocols = WINHTTP_PROTOCOL_FLAG_HTTP2;
    const bool http2 = WinHttpSetOption(session, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL,
                                        &protocols, sizeof(protocols));
    NAVIDROME_LOG("HTTP", std::string("new WinHTTP session (compression ") + (gzip ? "on" : "unavailable") +
                              ", HTTP/2 " + (http2 ? "on" : "unavailable") + ")");
}

std::shared_ptr<void> sharedSession(const ProxyConfig& proxy, DWORD& error) {
    static std::mutex* mutex = new std::mutex;
    static std::string* cachedKey = new std::string;
    static std::shared_ptr<void>* cached = new std::shared_ptr<void>;
    const std::string key = proxySessionKey(proxy);
    std::lock_guard<std::mutex> lock(*mutex);
    if (*cached && *cachedKey == key) return *cached;
    HINTERNET h = openSession(proxy);
    if (!h) {
        error = GetLastError();
        return {};
    }
    applySecureProtocols(h);
    enableSessionFeatures(h);
    *cached = std::shared_ptr<void>(h, [](void* p) { WinHttpCloseHandle(static_cast<HINTERNET>(p)); });
    *cachedKey = key;
    return *cached;
}

std::atomic<DWORD> g_proxyAuthScheme{0};

DWORD pickProxyAuthScheme(DWORD supported) {
    for (DWORD scheme : {WINHTTP_AUTH_SCHEME_NEGOTIATE, WINHTTP_AUTH_SCHEME_NTLM,
                         WINHTTP_AUTH_SCHEME_DIGEST, WINHTTP_AUTH_SCHEME_BASIC})
        if (supported & scheme) return scheme;
    return 0;
}

}

ErrorKind classifyWinHttpError(DWORD err) {
    switch (err) {
        case 12002:
            return ErrorKind::Timeout;
        case 12157:
        case 12175:
            return ErrorKind::Tls;
        default:
            return ErrorKind::Network;
    }
}

WinHttpRequest openWinHttpRequest(const std::string& url, const wchar_t* verb,
                                  const WinHttpTimeouts& timeouts, const std::string& headerLines) {
    WinHttpRequest out;
    const std::wstring wurl = u8ToWide(url);
    URL_COMPONENTS uc = {};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256] = {}, path[4096] = {};
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath  = path; uc.dwUrlPathLength  = 4096;
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) {
        out.errorKind = ErrorKind::Parse;
        out.error = "Invalid URL";
        return out;
    }

    const ProxyConfig proxy = currentProxyConfig();
    DWORD sessionError = 0;
    out.session = sharedSession(proxy, sessionError);
    if (!out.session) {
        out.errorKind = ErrorKind::Network;
        out.error = "WinHttpOpen failed (err=" + std::to_string(sessionError) + ")";
        return out;
    }
    if (proxy.mode == ProxyMode::Custom && proxy.hasCredentials()) {
        out.proxyUser     = u8ToWide(proxy.username);
        out.proxyPassword = u8ToWide(proxy.password);
    }
    out.connection = WinHttpHandle(WinHttpConnect(static_cast<HINTERNET>(out.session.get()), host, uc.nPort, 0));
    if (!out.connection) {
        out.errorKind = classifyWinHttpError(GetLastError());
        out.error = "Connect failed";
        return out;
    }

    const DWORD flags = uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
    out.request = WinHttpHandle(WinHttpOpenRequest(out.connection, verb, path, nullptr,
                                                   WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags));
    if (!out.request) {
        out.errorKind = ErrorKind::Network;
        out.error = "WinHttpOpenRequest failed (err=" + std::to_string(GetLastError()) + ")";
        return out;
    }
    WinHttpSetTimeouts(out.request, 0, timeouts.connectMs, timeouts.sendMs, timeouts.receiveMs);

    const std::string joined = joinHeaderLines(headerLines);
    if (!joined.empty()) {
        const std::wstring wide = u8ToWide(joined);
        WinHttpAddRequestHeaders(out.request, wide.c_str(), (DWORD)-1,
                                 WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }
    return out;
}

bool sendWinHttpRequest(WinHttpRequest& http, const std::string* body, DWORD& lastError) {
    const DWORD size = body ? static_cast<DWORD>(body->size()) : 0;
    LPVOID data = body ? const_cast<char*>(body->data()) : nullptr;
    const bool haveCredentials = !http.proxyUser.empty();
    bool preemptive = false;
    if (haveCredentials) {
        const DWORD known = g_proxyAuthScheme.load();
        preemptive = known && WinHttpSetCredentials(http.request, WINHTTP_AUTH_TARGET_PROXY, known,
                                                    http.proxyUser.c_str(), http.proxyPassword.c_str(), nullptr);
    }
    bool negotiated = false;
    for (;;) {
        if (!WinHttpSendRequest(http.request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, data, size, size, 0) ||
            !WinHttpReceiveResponse(http.request, nullptr)) {
            lastError = GetLastError();
            return false;
        }
        lastError = 0;
        if (winHttpStatus(http.request) != 407) return true;
        if (!haveCredentials) {
            NAVIDROME_WARN("HTTP", "proxy requires authentication (407) and foobar2000's proxy address has no credentials");
            return true;
        }
        if (negotiated) {
            g_proxyAuthScheme.store(0);
            NAVIDROME_WARN("HTTP", "proxy rejected foobar2000's proxy credentials (407)");
            return true;
        }
        DWORD supported = 0, first = 0, target = 0;
        const DWORD scheme = WinHttpQueryAuthSchemes(http.request, &supported, &first, &target)
                                 ? pickProxyAuthScheme(supported) : 0;
        if (!scheme || !WinHttpSetCredentials(http.request, WINHTTP_AUTH_TARGET_PROXY, scheme,
                                              http.proxyUser.c_str(), http.proxyPassword.c_str(), nullptr)) {
            NAVIDROME_WARN("HTTP", "proxy asked for authentication (407) with no usable scheme (offered=" +
                                       std::to_string(supported) + ")");
            return true;
        }
        if (g_proxyAuthScheme.exchange(scheme) != scheme || preemptive)
            NAVIDROME_LOG("HTTP", "proxy asked for authentication (407), sending credentials (scheme=" +
                                      std::to_string(scheme) + ")");
        readWinHttpBody(http.request, [](const char*, DWORD) { return true; });
        negotiated = true;
    }
}

DWORD winHttpStatus(HINTERNET request) {
    DWORD status = 0, sz = sizeof(status);
    if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             nullptr, &status, &sz, nullptr))
        return 0;
    return status;
}

std::string winHttpContentType(HINTERNET request) {
    wchar_t buf[256] = {};
    DWORD len = sizeof(buf);
    if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_TYPE, nullptr, buf, &len, nullptr))
        return {};
    return wToU8(buf);
}

bool readWinHttpBody(HINTERNET request, const std::function<bool(const char*, DWORD)>& sink) {
    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(request, &avail)) return false;
        if (avail == 0) return true;
        std::vector<char> chunk(avail);
        DWORD read = 0;
        if (!WinHttpReadData(request, chunk.data(), avail, &read)) return false;
        if (!sink(chunk.data(), read)) return false;
    }
}

std::string readWinHttpBody(HINTERNET request) {
    std::string body;
    readWinHttpBody(request, [&](const char* p, DWORD n) { body.append(p, n); return true; });
    return body;
}

}
