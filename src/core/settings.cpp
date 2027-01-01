#include "settings.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <optional>

#include "textfile.h"

namespace {

// Reads one flat JSON object. Strings are kept with a leading quote to tell them from numbers.
struct Reader {
    std::string_view s;
    size_t i = 0;

    void skip() { while (i < s.size() && strchr(" \t\r\n", s[i]) && s[i]) ++i; }
    bool eat(char c) {
        skip();
        if (i < s.size() && s[i] == c) return ++i, true;
        return false;
    }
    std::optional<std::string> string() {
        if (!eat('"')) return std::nullopt;
        std::wstring escaped;
        std::string out;
        const auto flush = [&] { out += toUtf8(escaped); escaped.clear(); };
        while (i < s.size() && s[i] != '"') {
            if (s[i] != '\\') { flush(); out += s[i++]; continue; }
            if (++i >= s.size()) return std::nullopt;
            const char c = s[i++];
            if (c == 'u') {
                if (i + 4 > s.size()) return std::nullopt;
                escaped += wchar_t(strtoul(std::string(s.substr(i, 4)).c_str(), nullptr, 16));
                i += 4;
                continue;
            }
            flush();
            out += c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c;
        }
        flush();
        if (i >= s.size()) return std::nullopt;
        ++i;
        return out;
    }
    std::optional<std::map<std::string, std::string>> object() {
        std::map<std::string, std::string> out;
        if (!eat('{')) return std::nullopt;
        if (eat('}')) return out;
        do {
            auto key = string();
            if (!key || !eat(':')) return std::nullopt;
            skip();
            if (i < s.size() && s[i] == '"') {
                auto value = string();
                if (!value) return std::nullopt;
                out[*key] = '"' + *value;
            } else {
                const size_t start = i;
                while (i < s.size() && !strchr(",} \t\r\n", s[i])) ++i;
                out[*key] = std::string(s.substr(start, i - start));
            }
        } while (eat(','));
        if (!eat('}')) return std::nullopt;
        return out;
    }
};

std::string quoted(std::string_view s) {
    std::string out = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\', out += c;
        else if (static_cast<unsigned char>(c) < 0x20) out += ' ';
        else out += c;
    }
    return out + '"';
}

}  // namespace

Settings parseSettings(std::string_view json) {
    Settings out;
    Reader reader{json};
    const auto values = reader.object();
    if (!values) return out;
    const auto text = [&](const char* key, std::string& target) {
        const auto it = values->find(key);
        if (it != values->end() && it->second.starts_with('"')) target = it->second.substr(1);
    };
    const auto flag = [&](const char* key, bool& target) {
        const auto it = values->find(key);
        if (it != values->end() && (it->second == "true" || it->second == "false")) target = it->second == "true";
    };
    const auto number = [&](const char* key, int& target, int low, int high) {
        const auto it = values->find(key);
        if (it == values->end() || it->second.empty()) return;
        char* end = nullptr;
        const long v = strtol(it->second.c_str(), &end, 10);
        if (!*end && v >= low && v <= high) target = int(v);
    };
    text("theme", out.theme);
    if (out.theme != "light" && out.theme != "dark") out.theme = "system";
    flag("wrap", out.wrap);
    flag("lineNumbers", out.lineNumbers);
    number("zoom", out.zoom, -8, 40);
    text("lastFolder", out.lastFolder);
    number("width", out.width, 320, 10000);
    number("height", out.height, 200, 10000);
    flag("maximized", out.maximized);
    flag("preview", out.preview);
    text("recent", out.recent);
    text("session", out.session);
    text("active", out.active);
    return out;
}

std::string writeSettings(const Settings& s) {
    const auto flag = [](bool b) { return std::string(b ? "true" : "false"); };
    return "{\n  \"theme\": " + quoted(s.theme) + ",\n  \"wrap\": " + flag(s.wrap) + ",\n  \"lineNumbers\": " +
           flag(s.lineNumbers) + ",\n  \"zoom\": " + std::to_string(s.zoom) + ",\n  \"lastFolder\": " +
           quoted(s.lastFolder) + ",\n  \"width\": " + std::to_string(s.width) + ",\n  \"height\": " +
           std::to_string(s.height) + ",\n  \"maximized\": " + flag(s.maximized) + ",\n  \"preview\": " +
           flag(s.preview) + ",\n  \"recent\": " + quoted(s.recent) + ",\n  \"session\": " + quoted(s.session) +
           ",\n  \"active\": " + quoted(s.active) + "\n}\n";
}

std::vector<std::string> splitPaths(std::string_view list) {
    std::vector<std::string> out;
    while (!list.empty()) {
        const size_t end = std::min(list.find('|'), list.size());
        if (end) out.emplace_back(list.substr(0, end));
        list.remove_prefix(std::min(end + 1, list.size()));
    }
    return out;
}

std::string joinPaths(const std::vector<std::string>& paths) {
    std::string out;
    for (const std::string& p : paths) out += (out.empty() ? "" : "|") + p;
    return out;
}

Settings mergeSettings(const Settings& base, const Settings& mine, const Settings& disk) {
    Settings out = disk;
    const auto take = [&](auto member) { if (mine.*member != base.*member) out.*member = mine.*member; };
    take(&Settings::theme);
    take(&Settings::wrap);
    take(&Settings::lineNumbers);
    take(&Settings::zoom);
    take(&Settings::lastFolder);
    take(&Settings::width);
    take(&Settings::height);
    take(&Settings::maximized);
    take(&Settings::preview);
    take(&Settings::recent);
    take(&Settings::session);
    take(&Settings::active);
    return out;
}
