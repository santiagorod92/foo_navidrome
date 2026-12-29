#pragma once
#include <string>

namespace pui::update {

struct Host {
    const char* file;
    GUID menu_parent;
    GUID check_command;
    GUID auto_command;
    const char* (*tr)(const char* english);
    void (*log)(bool warning, const std::string& message);
};

const Host& host();

void check_now(bool interactive);
bool auto_check_enabled();
void set_auto_check(bool on);

}
