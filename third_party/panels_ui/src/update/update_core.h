#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace pui::update {

struct Component { const char* file; const char* name; const char* repo; };
const std::vector<Component>& known_components();

struct Version { int major = 0, minor = 0, patch = 0; bool release = false; bool valid = false; };
Version parse_version(std::string_view text);
int compare_versions(const Version& a, const Version& b);
bool is_newer(std::string_view candidate, std::string_view installed);

struct Release { std::string version, notes, url, sha256; std::uint64_t size = 0; };
bool parse_release(std::string_view json, std::string_view file, Release& out, std::string& error);
std::string notes_excerpt(std::string_view notes, std::size_t max_lines, std::size_t max_chars);

std::string sha256_hex(std::string_view data);

const char* platform_dir();
struct Entry { std::string path, data; bool executable = false; };
bool extract_package(const std::string& zip, std::string_view file, std::string_view dir,
                     std::vector<Entry>& out, std::string& error);
bool stage(const std::vector<Entry>& entries, const std::string& work_dir, const std::string& user_components,
           std::string_view file, std::string& error);

std::string find_user_components(const std::string& module_path, std::string_view file);
bool component_folder(const std::string& user_components, std::string_view file);

}
