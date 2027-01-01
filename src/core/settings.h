#pragma once
#include <string>
#include <string_view>
#include <vector>

struct Settings {
    std::string theme = "system";  // system, light, dark
    bool wrap = true;
    bool lineNumbers = false;
    int zoom = 0;
    std::string lastFolder;
    int width = 900, height = 720;  // at 100% scaling
    bool maximized = false;
    bool preview = false;
    std::string recent;   // paths, newest first
    std::string session;  // paths of the files that were open when the app was closed
    std::string active;   // the one that was shown
    bool operator==(const Settings&) const = default;
};

// Anything missing, broken or out of range becomes the default.
Settings parseSettings(std::string_view json);
std::string writeSettings(const Settings& settings);
// Lists of paths are kept as one string. "|" cannot be part of a Windows file name.
std::vector<std::string> splitPaths(std::string_view list);
std::string joinPaths(const std::vector<std::string>& paths);
// `mine`, but with values from `disk` where this window has not changed them since `base`.
Settings mergeSettings(const Settings& base, const Settings& mine, const Settings& disk);
