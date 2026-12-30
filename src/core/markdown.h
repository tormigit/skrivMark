#pragma once
#include <functional>
#include <string>
#include <string_view>
#include <vector>

// Everything here works on UTF-8 text. Positions are byte offsets.
namespace md {

struct Task {
    size_t mark;     // the character between the brackets
    size_t textEnd;  // end of the item's own text, without nested items
    bool done;
};

// All checkboxes in document order: task-list items and table cells.
// Boxes in code, links, comments and front matter are not included.
std::vector<Task> findTasks(std::string_view text);

// Length of the YAML front matter at the start of the text, or 0.
size_t frontMatterLength(std::string_view text);

struct RenderOptions {
    // Turns an image address into something the page may load. Empty means "do not show".
    std::function<std::string(const std::string& src)> image;
    // Address a checkbox submits to; its position is appended. Empty means static checkboxes.
    std::string toggleUrl;
};
std::string renderBody(std::string_view text, const RenderOptions& options);

enum class PageTheme { Light, Dark, Auto };
std::string renderPage(std::string_view title, std::string_view body, PageTheme theme, std::string_view csp);

// What Enter should do at the end of `line` (without its line ending).
struct EnterAction {
    enum Kind { None, Continue, End } kind = None;
    std::string prefix;  // Continue: start of the new line. End: what is left of the current line.
};
EnterAction enterAction(std::string_view line);

std::string percentEncode(std::string_view s);
std::string percentDecode(std::string_view s);
std::string base64(std::string_view bytes);
bool isSafeLink(std::string_view url);  // http, https or mailto

}  // namespace md
