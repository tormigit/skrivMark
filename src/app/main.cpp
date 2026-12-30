#include <windows.h>
#include <commctrl.h>
#include <ole2.h>
#include <shellapi.h>
#include <shlobj.h>

#include "app.h"
#include "registration.h"
#include "strings.h"

namespace {

// Writes to the console the program was started from, or to a pipe or file.
void print(const std::wstring& text) {
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!out || out == INVALID_HANDLE_VALUE) {
        if (!AttachConsole(ATTACH_PARENT_PROCESS)) return;
        out = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    }
    DWORD mode = 0, n = 0;
    if (GetConsoleMode(out, &mode)) {
        WriteConsoleW(out, text.c_str(), DWORD(text.size()), &n, nullptr);
    } else {
        const std::string bytes = toUtf8(text);
        WriteFile(out, bytes.data(), DWORD(bytes.size()), &n, nullptr);
    }
}

int usage() {
    print(str::kUsage);
    return kBadUsage;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    int count = 0;
    wchar_t** arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    std::vector<std::wstring> args(arguments + 1, arguments + count);
    LocalFree(arguments);

    std::wstring path;
    if (!args.empty() && args[0].starts_with(L"--")) {
        const std::wstring& option = args[0];
        if (option == L"--export-html") return args.size() == 3 ? exportHtml(args[1], args[2]) : usage();
        if (args.size() != 1) return usage();
        if (option == L"--version") {
            print(APP_NAME_W L" " APP_VERSION_W L"\n");
            return kOk;
        }
        if (option == L"--register" || option == L"--unregister") {
            const bool ok = option == L"--register" ? registration::install(HKEY_CURRENT_USER, platform::exePath()) : registration::uninstall(HKEY_CURRENT_USER);
            SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
            return ok ? kOk : kError;
        }
        return usage();
    }
    if (args.size() > 1) return usage();
    if (!args.empty()) {
        path = fullPath(args[0]);
        if (HWND open = findWindowFor(path)) {
            focusWindow(open);
            return kOk;
        }
    }

    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (FAILED(OleInitialize(nullptr))) return kError;
    const INITCOMMONCONTROLSEX controls{sizeof controls, ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    int code = kError;
    {
        App app;
        if (app.create(instance, path, show)) code = app.run();
    }
    OleUninitialize();
    return code;
}
