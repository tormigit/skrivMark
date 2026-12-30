#include "markdown.h"

#include <cstdio>
#include <cstring>

#include "md4c.h"
extern "C" {
#include "entity.h"
}
#include "theme.h"

namespace md {
namespace {

constexpr unsigned kFlags = MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH | MD_FLAG_TASKLISTS;

bool isBlank(char c) { return c == ' ' || c == '\t'; }

void escapeTo(std::string& out, std::string_view s) {
    for (char c : s) {
        switch (c) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        case '\0': out += "\xEF\xBF\xBD"; break;
        default: out += c;
        }
    }
}

void appendUtf8(std::string& out, unsigned cp) {
    if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
    if (cp < 0x80) {
        out += char(cp);
    } else if (cp < 0x800) {
        out += char(0xC0 | cp >> 6);
        out += char(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += char(0xE0 | cp >> 12);
        out += char(0x80 | (cp >> 6 & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    } else {
        out += char(0xF0 | cp >> 18);
        out += char(0x80 | (cp >> 12 & 0x3F));
        out += char(0x80 | (cp >> 6 & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    }
}

void decodeEntity(std::string& out, std::string_view e) {
    if (e.size() > 3 && e[1] == '#') {
        const bool hex = e[2] == 'x' || e[2] == 'X';
        appendUtf8(out, unsigned(strtoul(std::string(e.substr(hex ? 3 : 2)).c_str(), nullptr, hex ? 16 : 10)));
    } else if (const ENTITY* found = entity_lookup(e.data(), e.size())) {
        appendUtf8(out, found->codepoints[0]);
        if (found->codepoints[1]) appendUtf8(out, found->codepoints[1]);
    } else {
        out += e;
    }
}

std::string attribute(const MD_ATTRIBUTE& a) {
    std::string out;
    for (int i = 0; a.text && a.substr_offsets[i] < a.size; ++i) {
        std::string_view part(a.text + a.substr_offsets[i], a.substr_offsets[i + 1] - a.substr_offsets[i]);
        if (a.substr_types[i] == MD_TEXT_ENTITY) decodeEntity(out, part);
        else out += part;
    }
    return out;
}

// <br>, <br/> or <br /> at the start of s: its length, else 0.
size_t brLength(std::string_view s) {
    if (s.size() < 4 || s[0] != '<' || (s[1] | 32) != 'b' || (s[2] | 32) != 'r') return 0;
    size_t i = 3;
    while (i < s.size() && isBlank(s[i])) ++i;
    if (i < s.size() && s[i] == '/') ++i;
    return i < s.size() && s[i] == '>' ? i + 1 : 0;
}

struct Parser {
    std::string_view src;
    size_t base = 0;  // offset of src in the document
    const RenderOptions* options = nullptr;  // null: only collect tasks

    std::vector<Task> tasks;
    std::string out;
    std::vector<int> items;  // open list items: index into tasks, or -1
    int cell = 0, code = 0, link = 0, image = 0;
    bool comment = false, htmlBlock = false;
    std::vector<bool> anchors;  // whether each open link produced an <a>
    std::string imageSrc, imageAlt;

    bool render() const { return options != nullptr; }
    void put(std::string_view s) { if (render()) out += s; }
    void text(std::string_view s) {
        if (!render()) return;
        if (image) imageAlt += s;
        else escapeTo(out, s);
    }

    void checkbox(size_t mark, bool done) {
        if (!render()) return;
        const char* state = done ? "true" : "false";
        if (options->toggleUrl.empty()) {
            out += "<span class=\"cb\" role=\"checkbox\" aria-disabled=\"true\" aria-checked=\"";
            out += state;
            out += "\"></span>";
        } else {
            out += "<button class=\"cb\" role=\"checkbox\" aria-label=\"Done\" aria-checked=\"";
            out += state;
            out += "\" formaction=\"" + options->toggleUrl + std::to_string(mark) + "\"></button>";
        }
    }

    int enterBlock(MD_BLOCKTYPE type, void* detail) {
        switch (type) {
        case MD_BLOCK_QUOTE: put("<blockquote>"); break;
        case MD_BLOCK_UL: put("<ul>"); break;
        case MD_BLOCK_OL: {
            const unsigned start = static_cast<MD_BLOCK_OL_DETAIL*>(detail)->start;
            put(start == 1 ? std::string("<ol>") : "<ol start=\"" + std::to_string(start) + "\">");
            break;
        }
        case MD_BLOCK_LI: {
            auto* li = static_cast<MD_BLOCK_LI_DETAIL*>(detail);
            if (li->is_task) {
                const size_t mark = base + li->task_mark_offset;
                const bool done = li->task_mark != ' ';
                items.push_back(int(tasks.size()));
                tasks.push_back({mark, mark + 2, done});
                put(done ? "<li class=\"t d\">" : "<li class=\"t\">");
                checkbox(mark, done);
            } else {
                items.push_back(-1);
                put("<li>");
            }
            break;
        }
        case MD_BLOCK_HR: put("<hr>"); break;
        case MD_BLOCK_H: put("<h" + std::to_string(static_cast<MD_BLOCK_H_DETAIL*>(detail)->level) + ">"); break;
        case MD_BLOCK_CODE: ++code; put("<pre><code>"); break;
        case MD_BLOCK_HTML: htmlBlock = true; comment = false; put("<div class=\"raw\">"); break;
        case MD_BLOCK_P: put("<p>"); break;
        case MD_BLOCK_TABLE: put("<div class=\"tw\"><table>"); break;
        case MD_BLOCK_THEAD: put("<thead>"); break;
        case MD_BLOCK_TBODY: put("<tbody>"); break;
        case MD_BLOCK_TR: put("<tr>"); break;
        case MD_BLOCK_TH:
        case MD_BLOCK_TD: {
            ++cell;
            const char* align = "";
            switch (static_cast<MD_BLOCK_TD_DETAIL*>(detail)->align) {
            case MD_ALIGN_CENTER: align = " class=\"c\""; break;
            case MD_ALIGN_RIGHT: align = " class=\"r\""; break;
            default: break;
            }
            put(std::string(type == MD_BLOCK_TH ? "<th" : "<td") + align + ">");
            break;
        }
        default: break;
        }
        return 0;
    }

    int leaveBlock(MD_BLOCKTYPE type, void* detail) {
        switch (type) {
        case MD_BLOCK_QUOTE: put("</blockquote>\n"); break;
        case MD_BLOCK_UL: put("</ul>\n"); break;
        case MD_BLOCK_OL: put("</ol>\n"); break;
        case MD_BLOCK_LI: items.pop_back(); put("</li>\n"); break;
        case MD_BLOCK_H: put("</h" + std::to_string(static_cast<MD_BLOCK_H_DETAIL*>(detail)->level) + ">\n"); break;
        case MD_BLOCK_CODE: --code; put("</code></pre>\n"); break;
        case MD_BLOCK_HTML: htmlBlock = comment = false; put("</div>\n"); break;
        case MD_BLOCK_P: put("</p>\n"); break;
        case MD_BLOCK_TABLE: put("</table></div>\n"); break;
        case MD_BLOCK_THEAD: put("</thead>"); break;
        case MD_BLOCK_TBODY: put("</tbody>"); break;
        case MD_BLOCK_TR: put("</tr>\n"); break;
        case MD_BLOCK_TH: --cell; put("</th>"); break;
        case MD_BLOCK_TD: --cell; put("</td>"); break;
        default: break;
        }
        return 0;
    }

    int enterSpan(MD_SPANTYPE type, void* detail) {
        if (type == MD_SPAN_A) ++link;
        if (type == MD_SPAN_CODE) ++code;
        if (type == MD_SPAN_IMG) {
            if (++image == 1 && render()) {
                imageSrc = attribute(static_cast<MD_SPAN_IMG_DETAIL*>(detail)->src);
                imageAlt.clear();
            }
            return 0;
        }
        if (image) return 0;
        switch (type) {
        case MD_SPAN_EM: put("<em>"); break;
        case MD_SPAN_STRONG: put("<strong>"); break;
        case MD_SPAN_DEL: put("<del>"); break;
        case MD_SPAN_CODE: put("<code>"); break;
        case MD_SPAN_A: {
            if (!render()) break;
            const std::string href = attribute(static_cast<MD_SPAN_A_DETAIL*>(detail)->href);
            anchors.push_back(isSafeLink(href));
            if (anchors.back()) {
                out += "<a rel=\"noreferrer\" href=\"";
                escapeTo(out, href);
                out += "\">";
            } else {
                out += "<span class=\"off\" title=\"";
                escapeTo(out, href);
                out += "\">";
            }
            break;
        }
        default: break;
        }
        return 0;
    }

    int leaveSpan(MD_SPANTYPE type, void*) {
        if (type == MD_SPAN_A) --link;
        if (type == MD_SPAN_CODE) --code;
        if (type == MD_SPAN_IMG) {
            if (--image == 0 && render()) {
                const std::string url = options->image ? options->image(imageSrc) : std::string();
                if (url.empty()) {
                    out += "<span class=\"noimg\" title=\"";
                    escapeTo(out, imageSrc);
                    out += "\">[image: ";
                    escapeTo(out, imageAlt.empty() ? imageSrc : imageAlt);
                    out += "]</span>";
                } else {
                    out += "<img alt=\"";
                    escapeTo(out, imageAlt);
                    out += "\" src=\"";
                    escapeTo(out, url);
                    out += "\">";
                }
            }
            return 0;
        }
        if (image) return 0;
        switch (type) {
        case MD_SPAN_EM: put("</em>"); break;
        case MD_SPAN_STRONG: put("</strong>"); break;
        case MD_SPAN_DEL: put("</del>"); break;
        case MD_SPAN_CODE: put("</code>"); break;
        case MD_SPAN_A:
            if (render()) {
                put(anchors.back() ? "</a>" : "</span>");
                anchors.pop_back();
            }
            break;
        default: break;
        }
        return 0;
    }

    // Raw HTML is shown as text, except comments (hidden) and <br>.
    void html(std::string_view s) {
        while (!s.empty()) {
            if (comment) {
                const size_t end = s.find("-->");
                if (end == s.npos) return;
                comment = false;
                s.remove_prefix(end + 3);
            } else if (s.starts_with("<!--")) {
                comment = true;
                // "<!-->" and "<!--->" are complete comments.
                s.remove_prefix(s.starts_with("<!-->") || s.starts_with("<!--->") ? 2 : 4);
            } else if (const size_t br = brLength(s)) {
                if (image) text(" ");
                else put("<br>");
                s.remove_prefix(br);
            } else {
                const size_t next = s.find('<', 1);
                text(s.substr(0, next));
                if (next == s.npos) return;
                s.remove_prefix(next);
            }
        }
    }

    // Text in a table cell: find boxes such as "[ ]" that stand on their own.
    void cellText(std::string_view s) {
        const size_t offset = size_t(s.data() - src.data());
        size_t shown = 0;
        for (size_t i = 0; i + 2 < s.size(); ++i) {
            if (s[i] != '[' || s[i + 2] != ']' || !strchr(" xX", s[i + 1]) || !s[i + 1]) continue;
            const size_t at = offset + i;
            const char before = at ? src[at - 1] : ' ';
            const char after = at + 3 < src.size() ? src[at + 3] : ' ';
            if (!before || !after || !strchr(" \t|>*_~\r\n", before) || !strchr(" \t|<*_~\r\n", after)) continue;
            const bool done = s[i + 1] != ' ';
            // The done text runs to the end of this run of text, or to the next box.
            if (!tasks.empty() && tasks.back().textEnd > base + at) tasks.back().textEnd = base + at;
            tasks.push_back({base + at + 1, base + offset + s.size(), done});
            text(s.substr(shown, i - shown));
            checkbox(base + at + 1, done);
            shown = i + 3;
            i += 2;
        }
        text(s.substr(shown));
    }

    int onText(MD_TEXTTYPE type, const char* p, unsigned size) {
        const std::string_view s(p, size);
        const bool inSource = p >= src.data() && p + size <= src.data() + src.size();
        if (inSource && !items.empty() && items.back() >= 0 && !cell) {
            Task& task = tasks[size_t(items.back())];
            const size_t end = base + size_t(p - src.data()) + size;
            if (end > task.textEnd) task.textEnd = end;
        }
        switch (type) {
        case MD_TEXT_NULLCHAR: put("\xEF\xBF\xBD"); break;
        case MD_TEXT_BR: put(image ? " " : "<br>\n"); break;
        case MD_TEXT_SOFTBR: put("\n"); break;
        case MD_TEXT_ENTITY: {
            if (!render()) break;
            std::string decoded;
            decodeEntity(decoded, s);
            text(decoded);
            break;
        }
        case MD_TEXT_HTML: if (render()) html(s); break;
        case MD_TEXT_NORMAL:
            if (cell && !code && !link && !image && inSource) cellText(s);
            else text(s);
            break;
        default: text(s); break;
        }
        return 0;
    }

    void run() {
        MD_PARSER parser{};
        parser.flags = kFlags;
        parser.enter_block = [](MD_BLOCKTYPE t, void* d, void* u) { return static_cast<Parser*>(u)->enterBlock(t, d); };
        parser.leave_block = [](MD_BLOCKTYPE t, void* d, void* u) { return static_cast<Parser*>(u)->leaveBlock(t, d); };
        parser.enter_span = [](MD_SPANTYPE t, void* d, void* u) { return static_cast<Parser*>(u)->enterSpan(t, d); };
        parser.leave_span = [](MD_SPANTYPE t, void* d, void* u) { return static_cast<Parser*>(u)->leaveSpan(t, d); };
        parser.text = [](MD_TEXTTYPE t, const MD_CHAR* p, MD_SIZE n, void* u) { return static_cast<Parser*>(u)->onText(t, p, n); };
        md_parse(src.data(), MD_SIZE(src.size()), &parser, this);
    }
};

std::string cssVariables(const Theme& t) {
    std::string out;
    const auto add = [&](const char* name, uint32_t rgb) {
        char buffer[40];
        snprintf(buffer, sizeof buffer, "--%s:#%06x;", name, rgb);
        out += buffer;
    };
    add("bg", t.bg);
    add("raised", t.raised);
    add("line", t.line);
    add("text", t.text);
    add("muted", t.muted);
    add("accent", t.accent);
    add("on-accent", t.onAccent);
    add("accent-line", t.accentLine);
    add("blue", t.blue);
    add("terracotta", t.terracotta);
    return out;
}

constexpr const char* kCss = R"css(
*{box-sizing:border-box}
html{background:var(--bg);scrollbar-color:var(--muted) var(--bg)}
body{margin:0;padding:20px 28px 60px;background:var(--bg);color:var(--text);font:15px/1.6 "Segoe UI","Segoe UI Emoji",sans-serif;overflow-wrap:break-word}
main{max-width:820px;margin:0 auto}
::selection{background:var(--accent-line);color:var(--text)}
h1,h2,h3,h4,h5,h6{color:var(--accent);line-height:1.3;margin:1.4em 0 .5em;font-weight:600}
h1{font-size:1.8em}h2{font-size:1.4em}h3{font-size:1.18em}h4,h5,h6{font-size:1em}
main>:first-child{margin-top:0}
p,ul,ol,blockquote,pre,.tw,.raw{margin:0 0 .9em}
ul,ol{padding-left:1.7em}li{margin:.15em 0}li>ul,li>ol{margin:.15em 0}
li.t{list-style:none;position:relative}
li.t>.cb:first-child{position:absolute;left:-1.55em;top:.27em}
li.t>.cb:first-child+p{margin-top:0}
ol>li.t{list-style:decimal;}ol>li.t>.cb:first-child{position:relative;left:0;top:0;margin-right:.5em}ol>li.t>.cb:first-child+p{display:inline}
li.d{color:var(--muted)}li.d>ul,li.d>ol{color:var(--text)}
.cb{appearance:none;display:inline-block;width:1.07em;height:1.07em;margin:0;padding:0;font:inherit;line-height:1;border:1.5px solid var(--accent);border-radius:4px;background:none;vertical-align:-.16em;position:relative}
button.cb{cursor:pointer}
button.cb:hover{background:var(--accent-line)}
.cb[aria-checked=true]{background:var(--accent)}
.cb[aria-checked=true]::after{content:"";position:absolute;left:32%;top:8%;width:30%;height:62%;border:solid var(--on-accent);border-width:0 2px 2px 0;transform:rotate(42deg)}
:focus-visible{outline:2px solid var(--accent);outline-offset:2px;border-radius:4px}
a{color:var(--blue)}.off,.noimg{color:var(--muted)}
code{font:.9em "Cascadia Mono",Consolas,monospace;color:var(--terracotta);background:var(--raised);border-radius:4px;padding:.1em .3em}
pre{background:var(--raised);border-radius:10px;padding:12px 14px;overflow:auto;line-height:1.45}
pre code{background:none;padding:0}
.fm{color:var(--muted);font:12.5px/1.45 "Cascadia Mono",Consolas,monospace;border:1px solid var(--line);background:none}
blockquote{border-left:3px solid var(--line);padding-left:14px;color:var(--muted)}
hr{border:0;border-top:1px solid var(--line);margin:1.6em 0}
.tw{overflow-x:auto}table{border-collapse:collapse}
th,td{border:1px solid var(--line);padding:5px 10px;text-align:left;vertical-align:top}
th{background:var(--raised);font-weight:600}.c{text-align:center}.r{text-align:right}
.raw{white-space:pre-wrap;color:var(--muted)}.raw:empty{display:none}
img{max-width:100%;border-radius:6px}
)css";

}  // namespace

bool isSafeLink(std::string_view url) {
    const auto starts = [&](std::string_view scheme) {
        return url.size() > scheme.size() && _strnicmp(url.data(), scheme.data(), scheme.size()) == 0;
    };
    if (!starts("http://") && !starts("https://") && !starts("mailto:")) return false;
    for (char c : url)
        if (static_cast<unsigned char>(c) < 0x20) return false;
    return true;
}

size_t frontMatterLength(std::string_view text) {
    size_t pos = 0;
    for (int line = 0; pos < text.size(); ++line) {
        const size_t newline = text.find_first_of("\r\n", pos);
        std::string_view content = text.substr(pos, newline == text.npos ? text.npos : newline - pos);
        while (!content.empty() && isBlank(content.back())) content.remove_suffix(1);
        size_t next = newline == text.npos ? text.size() : newline + 1;
        if (newline != text.npos && text[newline] == '\r' && next < text.size() && text[next] == '\n') ++next;
        if (line == 0 && content != "---") return 0;
        if (line > 0 && (content == "---" || content == "...")) return next;
        // A blank second line means a horizontal rule, not front matter.
        if (line == 1 && content.empty()) return 0;
        pos = next;
    }
    return 0;
}

std::vector<Task> findTasks(std::string_view text) {
    Parser p;
    p.base = frontMatterLength(text);
    p.src = text.substr(p.base);
    p.run();
    return std::move(p.tasks);
}

std::string renderBody(std::string_view text, const RenderOptions& options) {
    Parser p;
    p.base = frontMatterLength(text);
    p.src = text.substr(p.base);
    p.options = &options;
    p.out.reserve(text.size() * 2);
    if (p.base) {
        // Leave out the --- lines.
        std::string_view matter = text.substr(0, p.base);
        matter.remove_prefix(matter.find_first_of("\r\n"));
        while (!matter.empty() && strchr("\r\n", matter.front())) matter.remove_prefix(1);
        while (!matter.empty() && strchr("\r\n \t", matter.back())) matter.remove_suffix(1);
        const size_t last = matter.find_last_of("\r\n");
        matter = last == matter.npos ? std::string_view() : matter.substr(0, last);
        while (!matter.empty() && strchr("\r\n", matter.back())) matter.remove_suffix(1);
        if (!matter.empty()) {
            p.out += "<pre class=\"fm\">";
            escapeTo(p.out, matter);
            p.out += "</pre>\n";
        }
    }
    p.run();
    return std::move(p.out);
}

std::string renderPage(std::string_view title, std::string_view body, PageTheme theme, std::string_view csp) {
    std::string out = "<!DOCTYPE html>\n<html lang=\"\"><head><meta charset=\"utf-8\">\n";
    if (!csp.empty()) {
        out += "<meta http-equiv=\"Content-Security-Policy\" content=\"";
        escapeTo(out, csp);
        out += "\">\n";
    }
    out += "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n<title>";
    escapeTo(out, title);
    out += "</title>\n<style>\n";
    switch (theme) {
    case PageTheme::Light: out += ":root{color-scheme:light;" + cssVariables(kLight) + "}"; break;
    case PageTheme::Dark: out += ":root{color-scheme:dark;" + cssVariables(kDark) + "}"; break;
    case PageTheme::Auto:
        out += ":root{color-scheme:light dark;" + cssVariables(kLight) + "}\n@media(prefers-color-scheme:dark){:root{" +
               cssVariables(kDark) + "}}";
        break;
    }
    out += kCss;
    out += "</style></head>\n<body><form method=\"get\"><main id=\"doc\">\n";
    out += body;
    out += "</main></form></body></html>\n";
    return out;
}

EnterAction enterAction(std::string_view line) {
    size_t i = 0;
    const auto blanks = [&] { while (i < line.size() && isBlank(line[i])) ++i; };
    size_t quoteEnd = 0;
    for (blanks(); i < line.size() && line[i] == '>'; blanks()) {
        ++i;
        if (i < line.size() && line[i] == ' ') ++i;
        quoteEnd = i;
    }
    const size_t markerStart = i;
    std::string marker;
    if (i < line.size() && strchr("-*+", line[i])) {
        marker = line[i++];
    } else {
        while (i < line.size() && line[i] >= '0' && line[i] <= '9') ++i;
        if (i == markerStart || i - markerStart > 9 || i >= line.size() || (line[i] != '.' && line[i] != ')')) return {};
        marker = std::to_string(strtoul(std::string(line.substr(markerStart, i - markerStart)).c_str(), nullptr, 10) + 1);
        marker += line[i++];
    }
    const size_t gapStart = i;
    blanks();
    if (i == gapStart || i + 3 > line.size() || line[i] != '[' || line[i + 2] != ']' || !strchr(" xX", line[i + 1])) return {};
    const std::string gap(line.substr(gapStart, i - gapStart));
    i += 3;
    if (i < line.size() && !isBlank(line[i])) return {};
    blanks();
    if (i == line.size()) return {EnterAction::End, std::string(line.substr(0, quoteEnd))};
    return {EnterAction::Continue, std::string(line.substr(0, markerStart)) + marker + gap + "[ ] "};
}

std::string percentEncode(std::string_view s) {
    std::string out;
    for (unsigned char c : s) {
        if ((c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z') || c == '-' || c == '_' || c == '~') {
            out += char(c);
        } else {
            char hex[4];
            snprintf(hex, sizeof hex, "%%%02X", c);
            out += hex;
        }
    }
    return out;
}

std::string percentDecode(std::string_view s) {
    const auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; };
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && digit(s[i + 1]) >= 0 && digit(s[i + 2]) >= 0) {
            out += char(digit(s[i + 1]) * 16 + digit(s[i + 2]));
            i += 2;
        } else {
            out += s[i];
        }
    }
    return out;
}

std::string base64(std::string_view b) {
    constexpr const char* k = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(b.size() * 4 / 3 + 4);
    const auto at = [&](size_t i) { return i < b.size() ? unsigned(static_cast<unsigned char>(b[i])) : 0u; };
    for (size_t i = 0; i < b.size(); i += 3) {
        const unsigned v = at(i) << 16 | at(i + 1) << 8 | at(i + 2);
        out += k[v >> 18];
        out += k[v >> 12 & 63];
        out += i + 1 < b.size() ? k[v >> 6 & 63] : '=';
        out += i + 2 < b.size() ? k[v & 63] : '=';
    }
    return out;
}

}  // namespace md
