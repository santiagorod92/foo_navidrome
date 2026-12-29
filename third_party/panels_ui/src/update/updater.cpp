#include "../fb2k.h"
#include "updater.h"
#include "update_core.h"
#include <atomic>
#include <ctime>
#include <functional>
#include <thread>
#include <vector>

namespace pui::update {

namespace {

constexpr const char* kAutoKey = "santiagorod92.updates.auto";
constexpr const char* kLastKey = "santiagorod92.updates.lastCheck";
constexpr const char* kSkipKey = "santiagorod92.updates.skip.";
constexpr std::int64_t kInterval = 24 * 3600;
constexpr double kStartDelay = 30;
constexpr std::size_t kMaxPackage = 128u << 20;

const char* tr(const char* english) { return host().tr ? host().tr(english) : english; }

void log_note(const std::string& m) { if (host().log) host().log(false, m); }
void log_warn(const std::string& m) { if (host().log) host().log(true, m); }

std::int64_t now() { return (std::int64_t)std::time(nullptr); }

fb2k::configStore::ptr store() { return fb2k::configStore::get(); }

struct Found {
    Component component;
    std::string installed;
    Release release;
};

class Worker {
public:
    bool run(std::function<std::function<void()>(abort_callback&)> job) {
        if (m_busy.exchange(true)) return false;
        if (m_thread.joinable()) m_thread.join();
        m_thread = std::thread([this, job = std::move(job)] {
            std::function<void()> then;
            try { then = job(m_abort); } catch (const std::exception& e) { log_warn(std::string("update: ") + e.what()); }
            m_busy = false;
            if (then && !m_quitting) fb2k::inMainThread([this, then] { if (!m_quitting) then(); });
        });
        return true;
    }
    void quit() {
        m_quitting = true;
        m_abort.abort();
        if (m_thread.joinable()) m_thread.join();
    }
    bool quitting() const { return m_quitting; }
private:
    std::thread m_thread;
    abort_callback_impl m_abort;
    std::atomic<bool> m_busy{ false }, m_quitting{ false };
};

Worker& worker() {
    static Worker w;
    return w;
}

std::string strip_extension(std::string name) {
    for (const char* ext : { ".dll", ".component" }) {
        const std::string e(ext);
        if (name.size() > e.size() && name.compare(name.size() - e.size(), e.size(), e) == 0) return name.substr(0, name.size() - e.size());
    }
    return name;
}

std::string installed_version(const char* file) {
    service_enum_t<componentversion> e;
    service_ptr_t<componentversion> c;
    while (e.next(c)) {
        pfc::string8 name, version;
        try {
            c->get_file_name(name);
            if (strip_extension(name.get_ptr()) != file) continue;
            c->get_component_version(version);
        } catch (...) { continue; }
        return version.get_ptr();
    }
    return {};
}

std::string user_components() { return find_user_components(core_api::get_my_full_path(), host().file); }

std::string work_dir() {
    return std::string(filesystem::g_get_native_path(core_api::get_profile_path()).get_ptr()) + "/" + host().file + "-update";
}

std::string http_get(const std::string& url, bool api, abort_callback& abort, std::size_t max_bytes) {
    auto req = http_client::get()->create_request("GET");
    req->add_header("User-Agent", (std::string(host().file) + " (foobar2000 component)").c_str());
    if (api) req->add_header("Accept", "application/vnd.github+json");
    file::ptr f = req->run(url.c_str(), abort);
    std::string body;
    char buf[65536];
    for (;;) {
        const t_size n = f->read(buf, sizeof buf, abort);
        if (!n) break;
        body.append(buf, n);
        if (body.size() > max_bytes) throw std::runtime_error("the download from " + url + " is too large");
    }
    return body;
}

void message(const char* title, const std::string& text) {
    popup_message_v3::query_t q;
    q.title = title;
    q.msg = text.c_str();
    q.buttons = popup_message_v3::buttonOK;
    q.defButton = popup_message_v3::buttonOK;
    q.icon = popup_message_v3::iconInformation;
    popup_message_v3::get()->show_query(q);
}

void offer_restart(const std::vector<Found>& done, const std::vector<std::string>& errors) {
    std::string text;
    if (!done.empty()) {
        text = tr("These updates are ready and will be installed when foobar2000 restarts:");
        text += "\n";
        for (const auto& f : done) text += std::string("\xE2\x80\xA2 ") + f.component.name + " " + f.release.version + "\n";
    }
    if (!errors.empty()) {
        if (!text.empty()) text += "\n";
        text += tr("These updates could not be installed:");
        text += "\n";
        for (const auto& e : errors) text += "\xE2\x80\xA2 " + e + "\n";
    }
    if (done.empty()) {
        message(tr("Component updates"), text);
        return;
    }
    text += std::string("\n") + tr("Restart foobar2000 now?");
    popup_message_v3::query_t q;
    q.title = tr("Component updates");
    q.msg = text.c_str();
    q.buttons = popup_message_v3::buttonYes | popup_message_v3::buttonNo;
    q.defButton = popup_message_v3::buttonYes;
    q.icon = popup_message_v3::iconQuestion;
    q.reply = fb2k::makeCompletionNotify([](unsigned code) {
        if (code & popup_message_v3::buttonYes) standard_commands::main_restart();
    });
    popup_message_v3::get()->show_query(q);
}

void install(std::vector<Found> found) {
    const std::string uc = user_components(), work = work_dir();
    const bool started = worker().run([found, uc, work](abort_callback& abort) -> std::function<void()> {
        std::vector<Found> done;
        std::vector<std::string> errors;
        const char* dir = platform_dir();
        for (const auto& f : found) {
            const std::string label = std::string(f.component.name) + " " + f.release.version;
            try {
                if (!dir) throw std::runtime_error("this platform has no package part");
                const std::string data = http_get(f.release.url, false, abort, kMaxPackage);
                if (f.release.size && data.size() != f.release.size) throw std::runtime_error("the download is incomplete");
                if (sha256_hex(data) != f.release.sha256) throw std::runtime_error("the download does not match its SHA-256 checksum");
                std::vector<Entry> entries;
                std::string error;
                if (!extract_package(data, f.component.file, dir, entries, error) ||
                    !stage(entries, work, uc, f.component.file, error))
                    throw std::runtime_error(error);
                log_note("update: " + label + " is ready in " + uc + " pending (" + std::to_string(entries.size()) + " files)");
                done.push_back(f);
            } catch (const exception_aborted&) {
                return {};
            } catch (const std::exception& e) {
                log_warn("update: " + label + " failed: " + e.what());
                errors.push_back(label + ": " + e.what());
            }
        }
        return [done, errors] { offer_restart(done, errors); };
    });
    if (!started) message(tr("Component updates"), tr("An update check is already running."));
}

void offer(const std::vector<Found>& found, bool interactive) {
    std::string text;
    for (const auto& f : found) {
        text += std::string(f.component.name) + " " + f.installed + " \xE2\x86\x92 " + f.release.version + "\n";
        if (found.size() == 1) text += notes_excerpt(f.release.notes, 4, 90) + "\n";
    }
    if (found.size() > 1) text += "\n";
    text += tr("Download and install now? foobar2000 restarts to finish.");
    popup_message_v3::query_t q;
    q.title = tr("Component updates available");
    q.msg = text.c_str();
    q.buttons = popup_message_v3::buttonYes | popup_message_v3::buttonNo;
    q.defButton = popup_message_v3::buttonYes;
    q.icon = popup_message_v3::iconQuestion;
    if (!interactive) {
        q.buttons |= popup_message_v3::flagDoNotAskAgain;
        q.msgDoNotAskAgain = tr("Don't remind me about these versions");
    }
    q.reply = fb2k::makeCompletionNotify([found](unsigned code) {
        if (code & popup_message_v3::buttonYes) {
            install(found);
        } else if (code & popup_message_v3::flagDoNotAskAgain) {
            for (const auto& f : found) store()->setConfigString((std::string(kSkipKey) + f.component.file).c_str(), f.release.version.c_str());
        }
    });
    popup_message_v3::get()->show_query(q);
}

struct Candidate {
    Component component;
    std::string installed, skip;
};

void run_check(bool interactive) {
    const std::string uc = user_components();
    if (uc.empty()) {
        log_note(std::string("update: ") + host().file + " is not in a user-components folder, so it cannot update itself");
        if (interactive) message(tr("Component updates"), tr("This component was not installed from foobar2000's Components page, so it cannot update itself."));
        return;
    }
    std::vector<Candidate> candidates;
    for (const auto& c : known_components()) {
        if (!component_folder(uc, c.file)) continue;
        const std::string v = installed_version(c.file);
        const Version parsed = parse_version(v);
        if (!parsed.valid || (!interactive && !parsed.release)) continue;
        candidates.push_back({ c, v, store()->getConfigString((std::string(kSkipKey) + c.file).c_str(), "")->c_str() });
    }
    const bool started = worker().run([candidates, interactive](abort_callback& abort) -> std::function<void()> {
        std::vector<Found> found;
        std::vector<std::string> errors;
        for (const auto& c : candidates) {
            try {
                const std::string body = http_get(std::string("https://api.github.com/repos/") + c.component.repo + "/releases/latest", true, abort, 4u << 20);
                Release r;
                std::string error;
                if (!parse_release(body, c.component.file, r, error)) throw std::runtime_error(error);
                if (!is_newer(r.version, c.installed)) continue;
                if (!interactive && r.version == c.skip) {
                    log_note(std::string("update: ") + c.component.name + " " + r.version + " skipped by the user");
                    continue;
                }
                log_note(std::string("update: ") + c.component.name + " " + c.installed + " -> " + r.version);
                found.push_back({ c.component, c.installed, r });
            } catch (const exception_aborted&) {
                return {};
            } catch (const std::exception& e) {
                log_warn(std::string("update: checking ") + c.component.name + " failed: " + e.what());
                errors.push_back(std::string(c.component.name) + ": " + e.what());
            }
        }
        return [found, errors, interactive] {
            store()->setConfigInt(kLastKey, now());
            if (!found.empty()) { offer(found, interactive); return; }
            if (!interactive) return;
            std::string text = errors.empty() ? tr("Your components are up to date.") : tr("The update check failed:");
            for (const auto& e : errors) text += "\n\xE2\x80\xA2 " + e;
            message(tr("Component updates"), text);
        };
    });
    if (!started && interactive) message(tr("Component updates"), tr("An update check is already running."));
}

void automatic_check() {
    if (worker().quitting() || !auto_check_enabled()) return;
    const std::string self = installed_version(host().file);
    if (!parse_version(self).release) {
        log_note(std::string("update: ") + host().file + " " + self + " is a development build; no automatic update check");
        return;
    }
    if (now() - store()->getConfigInt(kLastKey, 0) < kInterval) return;
    store()->setConfigInt(kLastKey, now());
    run_check(false);
}

class update_initquit : public initquit {
public:
    void on_init() override { fb2k::callLater(kStartDelay, [] { automatic_check(); }); }
    void on_quit() override { worker().quit(); }
};
FB2K_SERVICE_FACTORY(update_initquit);

class update_commands : public mainmenu_commands {
public:
    t_uint32 get_command_count() override { return 2; }
    GUID get_command(t_uint32 i) override { return i == 0 ? host().check_command : host().auto_command; }
    void get_name(t_uint32 i, pfc::string_base& out) override {
        out = i == 0 ? tr("Check for updates...") : tr("Check for updates automatically");
    }
    bool get_description(t_uint32 i, pfc::string_base& out) override {
        out = i == 0 ? tr("Looks for new releases of Panels UI, JS Panel and Navidrome and offers to install them.")
                     : tr("Looks for new releases once a day, shortly after foobar2000 starts.");
        return true;
    }
    bool get_display(t_uint32 i, pfc::string_base& text, t_uint32& flags) override {
        get_name(i, text);
        flags = i == 1 && auto_check_enabled() ? mainmenu_commands::flag_checked : 0;
        return true;
    }
    GUID get_parent() override { return host().menu_parent; }
    t_uint32 get_sort_priority() override { return mainmenu_commands::sort_priority_last; }
    void execute(t_uint32 i, service_ptr_t<service_base>) override {
        if (i == 0) check_now(true);
        else set_auto_check(!auto_check_enabled());
    }
};
FB2K_SERVICE_FACTORY(update_commands);

}

void check_now(bool interactive) { run_check(interactive); }

bool auto_check_enabled() { return store()->getConfigBool(kAutoKey, true); }

void set_auto_check(bool on) { store()->setConfigBool(kAutoKey, on); }

}
