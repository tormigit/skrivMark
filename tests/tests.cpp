// Tests for the core library and for registration. No framework: CHECK counts, main reports.
#include <windows.h>

#include <shellapi.h>

#include <cstdio>
#include <string>

#include "markdown.h"
#include "registration.h"
#include "settings.h"
#include "textfile.h"

static int checks = 0, failures = 0;
#define CHECK(x) (++checks, (x) ? void() : (++failures, void(printf("FAILED %s:%d  %s\n", __FILE__, __LINE__, #x))))

static std::wstring root;  // temporary folder with æøå and spaces in its name

static std::string read(const std::wstring& path) {
    std::string bytes;
    CHECK(readFile(path, bytes) == 0);
    return bytes;
}
static size_t filesIn(const std::wstring& folder) {
    WIN32_FIND_DATAW d;
    size_t n = 0;
    HANDLE h = FindFirstFileW((folder + L"\\*").c_str(), &d);
    do n += !(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY); while (FindNextFileW(h, &d));
    FindClose(h);
    return n;
}
static std::string utf16(std::wstring_view w, bool big) {
    std::string out = big ? "\xFE\xFF" : "\xFF\xFE";
    for (wchar_t c : w) {
        const char lo = char(c & 0xFF), hi = char(c >> 8);
        out += big ? hi : lo;
        out += big ? lo : hi;
    }
    return out;
}
static bool contains(const std::string& s, const char* part) { return s.find(part) != s.npos; }

static void roundTrip() {
    const std::string cases[] = {
        "", "# Tittel æøå 🎉\n- [ ] én\n", "\xEF\xBB\xBF# BOM\r\n- [ ] a\r\n", "\xEF\xBB\xBF",
        "lf\nlf\n", "crlf\r\ncrlf\r\n", "mixed\r\nlf\ncr\rend", "no final newline", "trailing  \n\ttabs\t \n\n\n",
        std::string("nul\0inside", 10), utf16(L"UTF-16 æøå \U0001F389\r\n- [ ] x", false), utf16(L"big æøå\n", true),
        "legacy \xE6\xF8\xE5 \x80\r\n", "all \x81\x8D\x8F\x90\x9D bytes"};
    int i = 0;
    for (const std::string& bytes : cases) {
        const std::wstring path = root + L"\\rundtur ÆØÅ " + std::to_wstring(i++) + L".md";
        CHECK(writeFileAtomic(path, bytes) == 0);
        const Decoded d = decodeText(read(path));
        CHECK(d.lossless);
        const auto encoded = encodeText(d.text, d.encoding);
        CHECK(encoded && *encoded == bytes);
        CHECK(writeFileAtomic(path, *encoded) == 0);
        CHECK(read(path) == bytes);
    }
    CHECK(decodeText("\xEF\xBB\xBFx").encoding == Encoding::Utf8Bom);
    CHECK(decodeText("legacy \xE6").encoding == Encoding::CodePage);
    CHECK(decodeText(utf16(L"a", true)).text == "a");
    // Damaged UTF-16: odd length and a lone surrogate.
    CHECK(!decodeText(utf16(L"ab", false) + "c").lossless);
    CHECK(!decodeText(std::string("\xFF\xFE\x00\xD8", 4) + std::string("a\0", 2)).lossless);
    if (GetACP() == 1252 || GetACP() == CP_UTF8) {
        CHECK(decodeText("\xE6\xF8\xE5").text == "æøå");
        CHECK(!encodeText("tick ✓", Encoding::CodePage));
        CHECK(!encodeText("\xCE\xB1", Encoding::CodePage));  // alpha must not become "a"
    }
    CHECK(dominantEol("a\r\nb\r\nc\n") == Eol::CrLf);
    CHECK(dominantEol("a\nb") == Eol::Lf);
    CHECK(dominantEol("a\rb\r") == Eol::Cr);
    CHECK(dominantEol("") == Eol::Lf);
}

static void saving() {
    const std::wstring folder = root + L"\\lagring";
    CreateDirectoryW(folder.c_str(), nullptr);
    const std::wstring path = folder + L"\\låst fil.md";
    CHECK(writeFileAtomic(path, "original") == 0);
    CHECK(filesIn(folder) == 1);
    // Another program holds the file open without sharing deletion.
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(writeFileAtomic(path, "new") != 0);
    CloseHandle(h);
    CHECK(read(path) == "original");
    CHECK(filesIn(folder) == 1);
    SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_READONLY);
    CHECK(writeFileAtomic(path, "new") != 0);
    CHECK(read(path) == "original");
    CHECK(filesIn(folder) == 1);
    SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
    CHECK(writeFileAtomic(folder + L"\\missing\\a.md", "x") != 0);
    CHECK(writeFileAtomic(path, "new") == 0);
    CHECK(read(path) == "new");
    CHECK(filesIn(folder) == 1);
}

// This program has no manifest for long paths, so it sees what most PCs see: a limit of 260 characters.
static void longPaths() {
    const std::wstring folder = root + L"\\lang " + std::wstring(235 - root.size() - 6, L'k');
    CHECK(CreateDirectoryW(folder.c_str(), nullptr));
    const std::wstring file = fullPath(folder + L"\\" + std::wstring(200, L'f') + L".png"), longest = fullPath(folder + L"\\" + std::wstring(255, L'g'));
    CHECK(file.starts_with(L"\\\\?\\") && fullPath(file) == file && fullPath(L"C:\\a.md") == L"C:\\a.md");
    CHECK(fullPath(L"\\\\server\\share\\" + std::wstring(300, L'a')).starts_with(L"\\\\?\\UNC\\server\\share\\a"));
    for (const std::wstring& path : {file, longest}) {
        CHECK(writeFileAtomic(path, "first") == 0);
        CHECK(writeFileAtomic(path, "second") == 0);
        CHECK(read(path) == "second");
        CHECK(finalPath(path) == path);
    }
    CHECK(!localImage(folder, std::string(200, 'f') + ".png").empty());
    CHECK(localImage(folder + L"\\missing", "../" + std::string(200, 'f') + ".png").empty());
    for (const std::wstring& path : {file, longest}) CHECK(DeleteFileW(path.c_str()));
    CHECK(filesIn(folder) == 0);
}

// Toggles every box and checks that exactly that character changes.
static void toggles(const std::string& text, size_t expected) {
    const auto tasks = md::findTasks(text);
    if (tasks.size() != expected) printf("  %zu boxes, expected %zu in:\n%s\n", tasks.size(), expected, text.c_str());
    CHECK(tasks.size() == expected);
    for (size_t i = 0; i < tasks.size(); ++i) {
        const md::Task t = tasks[i];
        CHECK(text[t.mark - 1] == '[' && text[t.mark + 1] == ']');
        CHECK(t.done == (text[t.mark] != ' '));
        CHECK(t.textEnd >= t.mark && t.textEnd <= text.size());
        std::string changed = text;
        changed[t.mark] = t.done ? ' ' : 'x';
        const auto after = md::findTasks(changed);
        CHECK(after.size() == tasks.size() && after[i].mark == t.mark && after[i].done != t.done);
    }
}

static void checkboxes() {
    const std::string intro = "# Ærlig talt, gjør dette 🎉 på øya\n\n";
    toggles(intro + "- [ ] a\n- [x] b\n* [X] c\n+ [ ] d\n", 4);
    toggles(intro + "1. [ ] a\n2. [x] b\n\n1) [ ] c\n", 3);
    toggles(intro + "- [ ] a 🎉\n  - [x] æ\n    - [ ] c\n  1. [ ] d\n- e\n  - [ ] f\n", 5);
    toggles(intro + "> - [ ] a\n> - [x] b\n>\n> > - [ ] c\n", 3);
    toggles(intro + "| Oppgave | OK |\n|---|:-:|\n| ærend 🎉 | [ ] |\n| b | [x] done |\n| [ ] c<br>[X] d | |\n", 4);
    toggles("- [ ] a\r\n- [x] b\r\n\r\n| a |\r\n|---|\r\n| [ ] |\r\n", 3);
    toggles("---\ntitle: x\nlist:\n- [ ] no\n---\n- [ ] yes\n", 1);
    toggles("- [ ] **bold** `code` [link](https://example.com)\n", 1);
    // None of these are checkboxes.
    toggles("`- [ ] a` and `[x]`\n", 0);
    toggles("```\n- [ ] a\n```\n\n~~~md\n- [x] b\n~~~\n\n    - [ ] c\n", 0);
    toggles("- [x](https://example.com)\n- [x][ref]\n\n[ref]: https://example.com\n", 0);
    toggles("| a |\n|---|\n| [x](https://example.com) |\n| `[ ]` |\n| [x][ref] |\n| \\[ ] |\n| a[ ] |\n| ![x](a.png) |\n\n[ref]: https://example.com\n", 0);
    toggles("<!--\n- [ ] a\n-->\n\ntext [ ] in a paragraph\n\n- \\[ ] escaped\n- [y] b\n- []\n", 0);
    toggles("- item\n\n  ```\n  - [ ] fenced in list\n  ```\n", 0);

    const std::string nested = "- [x] parent\n  - [ ] child\n";
    CHECK(md::findTasks(nested)[0].textEnd == nested.find('\n'));
    CHECK(md::frontMatterLength("---\r\na: b\r\n---\r\nx") == 16);
    CHECK(md::frontMatterLength("---\n\ntext\n\n---\n") == 0);
    CHECK(md::frontMatterLength("---\na: b\n") == 0);
}

static void enter() {
    using A = md::EnterAction;
    const auto is = [](const char* line, A::Kind kind, const char* prefix) {
        const A a = md::enterAction(line);
        return a.kind == kind && a.prefix == prefix;
    };
    CHECK(is("- [ ] a", A::Continue, "- [ ] "));
    CHECK(is("  * [x] a", A::Continue, "  * [ ] "));
    CHECK(is("\t+   [X] æ", A::Continue, "\t+   [ ] "));
    CHECK(is("9. [ ] a", A::Continue, "10. [ ] "));
    CHECK(is("> > - [ ] a", A::Continue, "> > - [ ] "));
    CHECK(is("- [ ] ", A::End, ""));
    CHECK(is("  - [ ]", A::End, ""));
    CHECK(is("> - [ ] ", A::End, "> "));
    CHECK(is("- a", A::None, ""));
    CHECK(is("[ ] a", A::None, ""));
    CHECK(is("- [ ](x)", A::None, ""));
    CHECK(is("", A::None, ""));
    CHECK(is("-", A::None, ""));
    CHECK(is("1", A::None, ""));
}

static void rendering() {
    md::RenderOptions o;
    o.toggleUrl = "https://t/secret/";
    const std::string hostile = md::renderBody(
        "<script>alert(1)</script>\n\n<img src=x onerror=alert(1)>\n\n![r](https://example.com/a.png)\n\n"
        "[j](javascript:alert(1)) [e](javascript&#58;alert(1)) [d](data:text/html,x) [f](file:///c:/x) [r](other.md)\n\n"
        "[q](https://example.com/\"onclick=x) [t](https://t/forged/7) a<br>b<br/>c <!-- hidden --> d\n\n<!-- hidden\nblock -->\n\n"
        "<a href=\"javascript:x\">raw</a>\n\n<form action=x><button formaction=y>\n", o);
    CHECK(!contains(hostile, "<script"));
    CHECK(!contains(hostile, "<img"));
    CHECK(!contains(hostile, "<form"));
    CHECK(!contains(hostile, "<button"));
    CHECK(!contains(hostile, "href=\"javascript"));
    CHECK(!contains(hostile, "href=\"data"));
    CHECK(!contains(hostile, "href=\"file"));
    CHECK(!contains(hostile, "href=\"other"));
    CHECK(!contains(hostile, "\"onclick"));
    CHECK(!contains(hostile, "hidden"));
    CHECK(!contains(hostile, "secret"));
    CHECK(contains(hostile, "&lt;script&gt;alert(1)&lt;/script&gt;"));
    CHECK(contains(hostile, "a<br>b<br>c"));
    CHECK(contains(hostile, "[image: r]"));

    const std::string page = md::renderBody("---\nname: a\n---\n- [ ] a\n  - [x] b\n\n|h|\n|-|\n|[ ] c|\n\n```mermaid\ngraph TD; A-->B\n```\n", o);
    CHECK(contains(page, "<pre class=\"fm\">name: a</pre>"));
    CHECK(contains(page, "formaction=\"https://t/secret/19\""));
    CHECK(contains(page, "<td><button"));
    CHECK(contains(page, "<li class=\"t d\">"));
    CHECK(contains(page, "graph TD; A--&gt;B"));

    o.toggleUrl.clear();
    o.image = [](const std::string& src) { return src == "a b.png" ? std::string("data:ok") : std::string(); };
    const std::string fixed = md::renderBody("- [x] a ![alt \"q\"](a%20b.png) ![c](<a b.png>) &copy; &amp; &nosuch;", o);
    CHECK(!contains(fixed, "<button"));
    CHECK(contains(fixed, "role=\"checkbox\""));
    CHECK(contains(fixed, "src=\"data:ok\""));
    CHECK(contains(fixed, "© &amp; &amp;nosuch;"));
    CHECK(md::base64("a") == "YQ==" && md::base64("ab") == "YWI=" && md::base64("abc") == "YWJj");
    CHECK(md::percentDecode(md::percentEncode("bilder/øy 100%.png")) == "bilder/øy 100%.png");
}

static void images() {
    const std::wstring folder = root + L"\\dokument æ";
    CreateDirectoryW(folder.c_str(), nullptr);
    CreateDirectoryW((folder + L"\\bilder").c_str(), nullptr);
    writeFileAtomic(folder + L"\\bilder\\øy 1.png", "png");
    writeFileAtomic(folder + L"\\notes.txt", "txt");
    writeFileAtomic(root + L"\\outside.png", "png");
    CHECK(!localImage(folder, "bilder/øy 1.png").empty());
    CHECK(!localImage(folder, "./bilder/%C3%B8y%201.png").empty());
    CHECK(localImage(folder, "../outside.png").empty());
    CHECK(localImage(folder, "bilder/../../outside.png").empty());
    CHECK(localImage(folder, "%2e%2e/outside.png").empty());
    CHECK(localImage(folder, toUtf8(root) + "\\outside.png").empty());
    CHECK(localImage(folder, "//server/share/a.png").empty());
    CHECK(localImage(folder, "\\\\server\\share\\a.png").empty());
    CHECK(localImage(folder, "file:///c:/a.png").empty());
    CHECK(localImage(folder, "https://example.com/a.png").empty());
    CHECK(localImage(folder, "notes.txt").empty());
    CHECK(localImage(folder, "missing.png").empty());
    CHECK(localImage(L"", "a.png").empty());
}

static void settings() {
    Settings s;
    s.theme = "dark";
    s.wrap = false;
    s.zoom = -3;
    s.lastFolder = "C:\\Mine \"dokumenter\"\\æøå 🎉";
    s.width = 1234;
    s.preview = true;
    s.recent = joinPaths({"C:\\a & b.md", "D:\\æøå 🎉.md"});
    s.session = "C:\\a.md";
    s.active = "C:\\a.md";
    CHECK(parseSettings(writeSettings(s)) == s);
    const Settings d;
    for (const char* broken : {"", "{", "null", "[]", "{\"theme\"", "{\"wrap\": }", "\xFF\xFE\x01", "{\"theme\":\"dark\" \"x\"}", "{\"lastFolder\":\"\\u12"})
        CHECK(parseSettings(broken) == d);
    CHECK(parseSettings("{\"theme\":\"pink\",\"width\":-5,\"zoom\":\"x\",\"wrap\":1,\"future\":2}") == d);
    CHECK(parseSettings("{\"lastFolder\":\"\\u00e6\\ud83c\\udf89\"}").lastFolder == "æ🎉");
    CHECK(splitPaths(s.recent) == std::vector<std::string>({"C:\\a & b.md", "D:\\æøå 🎉.md"}));
    CHECK(splitPaths("").empty() && splitPaths("||").empty() && splitPaths("|a||b|") == std::vector<std::string>({"a", "b"}));
    Settings mine = d, disk = d;
    mine.zoom = 2;
    mine.session = "a";
    disk.recent = "b";
    disk.theme = "light";
    const Settings merged = mergeSettings(d, mine, disk);
    CHECK(merged.zoom == 2 && merged.theme == "light" && merged.session == "a" && merged.recent == "b");
}

// Uses a private hive file, so the registry of this machine is not touched.
static void registering() {
    HKEY hive = nullptr;
    CHECK(RegLoadAppKeyW((root + L"\\test.hive").c_str(), &hive, KEY_ALL_ACCESS, 0, 0) == 0);
    if (!hive) return;
    const auto exists = [&](const wchar_t* path) {
        HKEY k = nullptr;
        const bool found = !RegOpenKeyExW(hive, path, 0, KEY_READ, &k);
        if (k) RegCloseKey(k);
        return found;
    };
    // .md belongs to someone else already; .markdown does not exist.
    HKEY other = nullptr;
    RegCreateKeyExW(hive, L"Software\\Classes\\.md\\OpenWithProgids", 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &other, nullptr);
    RegSetValueExW(other, L"Other.App", 0, REG_SZ, reinterpret_cast<const BYTE*>(L""), 2);
    RegCloseKey(other);
    const std::wstring exe = L"C:\\Mine programmer æøå\\app.exe";
    CHECK(registration::registeredExe(hive).empty());
    CHECK(registration::install(hive, exe));
    CHECK(registration::install(hive, exe));  // twice is harmless
    CHECK(registration::registeredExe(hive) == exe);
    CHECK(exists(L"Software\\Classes\\.markdown\\OpenWithProgids"));
    CHECK(registration::uninstall(hive));
    CHECK(registration::registeredExe(hive).empty());
    CHECK(!exists(L"Software\\Classes\\.markdown"));
    CHECK(exists(L"Software\\Classes\\.md\\OpenWithProgids"));
    CHECK(!RegGetValueW(hive, L"Software\\Classes\\.md\\OpenWithProgids", L"Other.App", RRF_RT_ANY, nullptr, nullptr, nullptr));
    DWORD values = 9;
    HKEY k = nullptr;
    RegOpenKeyExW(hive, L"Software\\Classes\\.md\\OpenWithProgids", 0, KEY_READ, &k);
    RegQueryInfoKeyW(k, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &values, nullptr, nullptr, nullptr, nullptr);
    RegCloseKey(k);
    CHECK(values == 1);
    CHECK(registration::uninstall(hive));  // when not registered
    RegCloseKey(hive);
}

int main() {
    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    root = std::wstring(temp) + L"core tests æøå " + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(root.c_str(), nullptr);
    root = finalPath(root);  // the folder can have a short name in front, such as RUNNER~1
    roundTrip();
    saving();
    longPaths();
    checkboxes();
    enter();
    rendering();
    images();
    settings();
    registering();
    std::wstring from = root + L'\0';
    SHFILEOPSTRUCTW op{nullptr, FO_DELETE, from.c_str(), nullptr, FOF_NO_UI, FALSE, nullptr, nullptr};
    SHFileOperationW(&op);
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
