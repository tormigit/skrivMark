#include <windows.h>

#include "platform.h"

#include <commctrl.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <uxtheme.h>
#include <wrl/client.h>

#include <vector>

#include "markdown.h"
#include "strings.h"
#include "textfile.h"

using Microsoft::WRL::ComPtr;

namespace platform {
namespace {

constexpr uint64_t kMaxSettings = 1 << 20;

std::wstring folderFor(const wchar_t* variable, const KNOWNFOLDERID& id) {
    wchar_t buffer[2048];
    const DWORD n = GetEnvironmentVariableW(variable, buffer, 2048);
    std::wstring base;
    if (n && n < 2048) {
        base = buffer;
    } else {
        PWSTR known = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &known))) base = known;
        CoTaskMemFree(known);
    }
    return base.empty() ? base : base + L"\\" APP_NAME_W;
}

std::vector<std::wstring> dialog(HWND owner, bool save, const std::wstring& folder, const std::wstring& name, const wchar_t* extension, Filters filters) {
    ComPtr<IFileDialog> d;
    if (FAILED(CoCreateInstance(save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return {};
    std::vector<COMDLG_FILTERSPEC> specs;
    for (const auto& f : filters) specs.push_back({f.first, f.second});
    d->SetFileTypes(UINT(specs.size()), specs.data());
    FILEOPENDIALOGOPTIONS options = 0;
    d->GetOptions(&options);
    d->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR | (save ? 0u : DWORD(FOS_ALLOWMULTISELECT)));
    if (extension) d->SetDefaultExtension(extension);
    if (!name.empty()) d->SetFileName(name.c_str());
    ComPtr<IShellItem> start;
    if (!folder.empty() && SUCCEEDED(SHCreateItemFromParsingName(folder.c_str(), nullptr, IID_PPV_ARGS(&start)))) d->SetFolder(start.Get());
    if (FAILED(d->Show(owner))) return {};
    std::vector<std::wstring> out;
    const auto add = [&](IShellItem* item) {
        PWSTR path = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) out.push_back(path);
        CoTaskMemFree(path);
    };
    ComPtr<IFileOpenDialog> open;
    ComPtr<IShellItemArray> items;
    ComPtr<IShellItem> item;
    if (!save && SUCCEEDED(d.As(&open)) && SUCCEEDED(open->GetResults(&items))) {
        DWORD count = 0;
        items->GetCount(&count);
        for (DWORD i = 0; i < count; ++i)
            if (SUCCEEDED(items->GetItemAt(i, &item))) add(item.Get());
    } else if (SUCCEEDED(d->GetResult(&item))) {
        add(item.Get());
    }
    return out;
}

}  // namespace

bool systemIsDark() {
    DWORD light = 1, size = sizeof light;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme",
                 RRF_RT_REG_DWORD, nullptr, &light, &size);
    return light == 0;
}

void setAppDark(bool dark) {
    // Dark menus have no documented switch. These two uxtheme functions are what
    // Explorer uses; when they are missing, the menus stay light.
    static const HMODULE theme = GetModuleHandleW(L"uxtheme.dll");
    static const auto setMode = reinterpret_cast<int(WINAPI*)(int)>(theme ? GetProcAddress(theme, MAKEINTRESOURCEA(135)) : nullptr);
    static const auto flush = reinterpret_cast<void(WINAPI*)()>(theme ? GetProcAddress(theme, MAKEINTRESOURCEA(136)) : nullptr);
    if (setMode) setMode(dark ? 2 : 3);  // force dark / force light
    if (flush) flush();
}

void themeWindow(HWND top, bool dark, const Theme& t) {
    const BOOL on = dark;
    DwmSetWindowAttribute(top, DWMWA_USE_IMMERSIVE_DARK_MODE, &on, sizeof on);
    const COLORREF caption = rgb(t.card), text = rgb(t.text);
    DwmSetWindowAttribute(top, DWMWA_CAPTION_COLOR, &caption, sizeof caption);  // Windows 11 only
    DwmSetWindowAttribute(top, DWMWA_TEXT_COLOR, &text, sizeof text);
}

void themeScrollbars(HWND window, bool dark) { SetWindowTheme(window, dark ? L"DarkMode_Explorer" : L"Explorer", nullptr); }

std::wstring exePath() {
    std::wstring out(32768, L'\0');
    out.resize(GetModuleFileNameW(nullptr, out.data(), DWORD(out.size())));
    return out;
}

std::wstring settingsFile() { return folderFor(L"APPDATA", FOLDERID_RoamingAppData) + L"\\settings.json"; }
std::wstring webViewFolder() { return folderFor(L"LOCALAPPDATA", FOLDERID_LocalAppData); }

Settings loadSettings() {
    std::string json;
    const std::wstring path = settingsFile();
    if (fileStamp(path).size > kMaxSettings) return {};  // not ours any more
    return readFile(path, json) ? Settings() : parseSettings(json);
}

void saveSettings(Settings& base, const Settings& mine) {
    if (mine == base) return;
    const std::wstring path = settingsFile();
    // When another program has the file locked, its content is unknown: keep it.
    std::string json;
    const DWORD error = readFile(path, json);
    if (error && error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND && error != ERROR_FILE_TOO_LARGE) return;
    CreateDirectoryW(folderOf(path).c_str(), nullptr);
    writeFileAtomic(path, writeSettings(mergeSettings(base, mine, loadSettings())));
    base = mine;
}

std::wstring format(const wchar_t* pattern, const std::wstring& value) {
    std::wstring out = pattern;
    const size_t at = out.find(L"%s");
    if (at != out.npos) out.replace(at, 2, value);
    return out;
}

int ask(HWND owner, const std::wstring& title, const std::wstring& detail, std::initializer_list<const wchar_t*> buttons) {
    std::vector<TASKDIALOG_BUTTON> list;
    for (const wchar_t* b : buttons) list.push_back({100 + int(list.size()), b});
    TASKDIALOGCONFIG c{sizeof c};
    c.hwndParent = owner;
    c.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW | TDF_SIZE_TO_CONTENT;
    c.dwCommonButtons = TDCBF_CANCEL_BUTTON;
    c.pszWindowTitle = APP_NAME_W;
    c.pszMainInstruction = title.c_str();
    c.pszContent = detail.c_str();
    c.cButtons = UINT(list.size());
    c.pButtons = list.data();
    int pressed = 0;
    if (FAILED(TaskDialogIndirect(&c, &pressed, nullptr, nullptr))) return -1;
    return pressed >= 100 ? pressed - 100 : -1;
}

void tell(HWND owner, const std::wstring& title, const std::wstring& detail) {
    TASKDIALOGCONFIG c{sizeof c};
    c.hwndParent = owner;
    c.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW | TDF_SIZE_TO_CONTENT;
    c.dwCommonButtons = TDCBF_OK_BUTTON;
    c.pszWindowTitle = APP_NAME_W;
    c.pszMainInstruction = title.c_str();
    c.pszContent = detail.c_str();
    TaskDialogIndirect(&c, nullptr, nullptr, nullptr);
}

void tellWithLinks(HWND owner, const std::wstring& title, const wchar_t* detail, Links links) {
    std::vector<TASKDIALOG_BUTTON> buttons;
    std::vector<const wchar_t*> urls;
    for (const auto& [text, url] : links) {
        if (!*url) continue;
        buttons.push_back({100 + int(urls.size()), text});
        urls.push_back(url);
    }
    TASKDIALOGCONFIG c{sizeof c};
    c.hwndParent = owner;
    c.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW | TDF_SIZE_TO_CONTENT | TDF_ENABLE_HYPERLINKS;
    c.dwCommonButtons = TDCBF_CLOSE_BUTTON;
    c.pszWindowTitle = APP_NAME_W;
    c.pszMainInstruction = title.c_str();
    c.pszContent = detail;
    c.cButtons = UINT(buttons.size());
    c.pButtons = buttons.data();
    c.nDefaultButton = IDCLOSE;
    c.lpCallbackData = reinterpret_cast<LONG_PTR>(urls.data());
    c.pfCallback = [](HWND, UINT message, WPARAM w, LPARAM l, LONG_PTR data) -> HRESULT {
        if (message == TDN_HYPERLINK_CLICKED) openLink(reinterpret_cast<const wchar_t*>(l));
        if (message != TDN_BUTTON_CLICKED || w < 100) return S_OK;
        openLink(reinterpret_cast<const wchar_t* const*>(data)[w - 100]);
        return S_FALSE;  // the box stays open
    };
    TaskDialogIndirect(&c, nullptr, nullptr, nullptr);
}

std::wstring errorText(DWORD error) {
    wchar_t buffer[512];
    DWORD n = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, error, 0, buffer, 512, nullptr);
    while (n && buffer[n - 1] <= L' ') --n;
    return std::wstring(buffer, n);
}

std::vector<std::wstring> openDialog(HWND owner, const std::wstring& folder, Filters filters) { return dialog(owner, false, folder, {}, nullptr, filters); }

std::wstring saveDialog(HWND owner, const std::wstring& folder, const std::wstring& name, const wchar_t* extension, Filters filters) {
    const auto paths = dialog(owner, true, folder, name, extension, filters);
    return paths.empty() ? std::wstring() : paths[0];
}

void openLink(const std::wstring& url) {
    if (md::isSafeLink(toUtf8(url))) ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void openDefaultAppsSettings() {
    // Windows 11 can show the page of one app. Windows 10 only has the general page.
    using RtlGetVersion = LONG(WINAPI*)(OSVERSIONINFOW*);
    OSVERSIONINFOW v{sizeof v};
    const auto get = reinterpret_cast<RtlGetVersion>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
    if (get) get(&v);
    std::wstring url = L"ms-settings:defaultapps";
    if (v.dwBuildNumber >= 22000) url += L"?registeredAppUser=" + toWide(md::percentEncode(APP_NAME));
    ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

}  // namespace platform
