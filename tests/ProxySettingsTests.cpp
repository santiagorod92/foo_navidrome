#include "TestHarness.h"
#include "../src/core/ProxySettings.h"

#include <string>

namespace {

using navidrome::ProxyMode;
using navidrome::parseProxyConfig;

TEST_CASE(testProxyModes) {
    check(parseProxyConfig(0, "h:3128").mode == ProxyMode::None, "mode 0 is No proxy, the address is ignored");
    check(parseProxyConfig(2, "h:3128").mode == ProxyMode::System, "mode 2 is the system proxy");
    check(parseProxyConfig(7, "").mode == ProxyMode::System, "an unknown mode falls back to the system proxy");
    check(navidrome::describeProxy(parseProxyConfig(0, "")) == "none", "No proxy is described as none");
    check(navidrome::describeProxy(parseProxyConfig(2, "")) == "system", "the system proxy is described as system");
}

TEST_CASE(testProxyCustomAddress) {
    const auto plain = parseProxyConfig(1, "  proxy.lan:8080 ");
    check(plain.mode == ProxyMode::Custom && plain.host == "proxy.lan" && plain.port == 8080 &&
              !plain.hasCredentials(),
          "hostname:port, trimmed");
    check(plain.hostPort() == "proxy.lan:8080", "hostPort joins host and port");
    check(navidrome::describeProxy(plain) == "custom", "a custom proxy without credentials");

    const auto auth = parseProxyConfig(1, "alice:p@ss:w@10.0.2.2:3128");
    check(auth.host == "10.0.2.2" && auth.port == 3128, "the last '@' separates the credentials");
    check(auth.username == "alice" && auth.password == "p@ss:w", "the first ':' splits user and password");
    check(navidrome::describeProxy(auth) == "custom, with credentials", "credentials are mentioned, not shown");

    const auto userOnly = parseProxyConfig(1, "bob@h:1");
    check(userOnly.username == "bob" && userOnly.password.empty(), "a user without a password");

    const auto noPort = parseProxyConfig(1, "http://proxy.lan/");
    check(noPort.host == "proxy.lan" && noPort.port == 80, "a scheme and a trailing slash are dropped, port 80");

    const auto v6 = parseProxyConfig(1, "[::1]:3128");
    check(v6.host == "::1" && v6.port == 3128 && v6.hostPort() == "[::1]:3128", "a bracketed IPv6 address");
}

TEST_CASE(testProxyInvalidAddress) {
    for (const char* bad : {"", "   ", ":8080", "h:0", "h:70000", "h:80x", "user@", "::1:3128", "[::1"}) {
        const auto p = parseProxyConfig(1, bad);
        check(p.mode == ProxyMode::None && p.invalidAddress && p.host.empty(),
              (std::string("an invalid custom address connects directly: '") + bad + "'").c_str());
    }
    check(navidrome::describeProxy(parseProxyConfig(1, "")) == "custom address invalid, connecting directly",
          "an invalid address is described");
}

TEST_CASE(testProxySessionKey) {
    using navidrome::proxySessionKey;
    check(proxySessionKey(parseProxyConfig(0, "")) == proxySessionKey(parseProxyConfig(0, "a:1")),
          "No proxy ignores the stored address");
    check(proxySessionKey(parseProxyConfig(2, "")) != proxySessionKey(parseProxyConfig(0, "")),
          "system and none get different sessions");
    check(proxySessionKey(parseProxyConfig(1, "h:1")) != proxySessionKey(parseProxyConfig(1, "h:2")),
          "a custom proxy's port is part of the key");
    check(proxySessionKey(parseProxyConfig(1, "u:a@h:1")) != proxySessionKey(parseProxyConfig(1, "u:b@h:1")),
          "a changed proxy password gets a new session");
}

}
