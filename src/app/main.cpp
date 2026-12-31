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
    // Also for DLLs that are loaded later. The .exe is often started from a download folder.
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    int count = 0;
    wchar_t** arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    std::vector<std::wstring> args(arguments + 1, arguments + count);
    LocalFree(arguments);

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
    std::vector<std::wstring> paths;
    for (const std::wstring& a : args) paths.push_back(fullPath(a));
    // Explorer starts one process per selected file, all at once. The first one
    // to own the mutex makes the window; the others wait for it and hand over.
    // When a window has just been closed, the mutex becomes free instead.
    const HANDLE first = CreateMutexW(nullptr, FALSE, (L"Local\\" APP_NAME_W L"." + std::to_wstring(instanceKey())).c_str());
    if (paths.empty()) paths.emplace_back();  // a new document
    for (int i = 0; i < 250 && WaitForSingleObject(first, 20) == WAIT_TIMEOUT; ++i)
        if (handToRunningWindow(paths)) return kOk;
    std::erase(paths, std::wstring());

    if (FAILED(OleInitialize(nullptr))) return kError;
    const INITCOMMONCONTROLSEX controls{sizeof controls, ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    int code = kError;
    {
        App app;
        if (app.create(instance, paths, show)) code = app.run();
        ReleaseMutex(first);
    }
    OleUninitialize();
    if (first) CloseHandle(first);
    return code;
}
