#pragma once
#include <string>
#include <string_view>

struct Settings {
    std::string theme = "system";  // system, light, dark
    bool wrap = true;
    bool lineNumbers = false;
    int zoom = 0;
    std::string lastFolder;
    int width = 900, height = 720;  // at 100% scaling
    bool maximized = false;
    bool preview = false;
    bool operator==(const Settings&) const = default;
};

// Anything missing, broken or out of range becomes the default.
Settings parseSettings(std::string_view json);
std::string writeSettings(const Settings& settings);
// `mine`, but with values from `disk` where this window has not changed them since `base`.
Settings mergeSettings(const Settings& base, const Settings& mine, const Settings& disk);
