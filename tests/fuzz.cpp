// Feeds random text to the Markdown, checkbox, settings and encoding code (libFuzzer with AddressSanitizer).
// Build: cmake --build build --target fuzz. Run: fuzz.exe -max_total_time=60 <folder with example files>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "markdown.h"
#include "settings.h"
#include "textfile.h"

#define REQUIRE(x) ((x) ? void() : (fprintf(stderr, "REQUIRE failed: %s\n", #x), abort()))

static void files(const std::string& s) {
    parseSettings(s);
    parseSettings("{\"theme\":" + s + "}");
    dominantEol(s);
    const Decoded d = decodeText(s);
    if (d.lossless) REQUIRE(encodeText(d.text, d.encoding) == s);
}

static void markdown(const std::string& s, size_t pick) {
    const auto tasks = md::findTasks(s);
    size_t last = 0;
    for (const md::Task& t : tasks) {
        REQUIRE(t.mark > last && t.mark + 1 < s.size() && t.textEnd <= s.size());
        REQUIRE(s[t.mark - 1] == '[' && s[t.mark + 1] == ']');
        REQUIRE(s[t.mark] == ' ' || s[t.mark] == 'x' || s[t.mark] == 'X');
        REQUIRE(t.done == (s[t.mark] != ' '));
        last = t.mark;
    }
    md::RenderOptions options;
    options.toggleUrl = "T";
    options.image = [](const std::string& src) { return src.size() % 2 ? std::string() : std::string("I"); };
    const std::string html = md::renderBody(s, options);

    // The page holds known tags only, and one button per box.
    static const char* const known[] = {"blockquote", "ul", "ol", "li", "hr", "h1", "h2", "h3", "h4", "h5", "h6", "pre", "code", "div", "p", "table",
                                        "thead", "tbody", "tr", "th", "td", "em", "strong", "del", "a", "span", "img", "br", "button"};
    size_t buttons = 0;
    for (size_t p = 0; (p = html.find('<', p)) != html.npos;) {
        if (html[++p] == '/') ++p;
        size_t end = p;
        while (end < html.size() && isalnum(static_cast<unsigned char>(html[end]))) ++end;
        const std::string tag = html.substr(p, end - p);
        bool found = false;
        for (const char* k : known) found |= tag == k;
        REQUIRE(found);
        buttons += tag == "button" && html[p - 1] == '<';
        if (tag == "a" && html[p - 1] == '<') {
            const std::string start = "a rel=\"noreferrer\" href=\"";
            REQUIRE(html.compare(p, start.size(), start) == 0);
            const size_t from = p + start.size();
            REQUIRE(md::isSafeLink(html.substr(from, html.find('"', from) - from)));
        }
    }
    REQUIRE(buttons == tasks.size());

    // Ticking one box changes that box and no other. Except after a line such as "[x]: address",
    // which by the rules of Markdown turns every [x] into a link.
    if (!tasks.empty() && s.find("]:") == s.npos) {
        const size_t i = pick % tasks.size();
        std::string changed = s;
        changed[tasks[i].mark] = tasks[i].done ? ' ' : 'x';
        const auto after = md::findTasks(changed);
        REQUIRE(after.size() == tasks.size());
        for (size_t n = 0; n < after.size(); ++n) REQUIRE(after[n].mark == tasks[n].mark && after[n].done == (tasks[n].done != (n == i)));
    }
    md::enterAction(std::string(s.substr(0, s.find('\n'))));
    md::percentDecode(s);
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (!size) return 0;
    const std::string s(reinterpret_cast<const char*>(data) + 1, size - 1);
    if (data[0] % 4 == 3) files(s);
    else markdown(s, data[0]);
    return 0;
}
