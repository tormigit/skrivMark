// Stands in for a Windows DLL that somebody put next to the program or the document.
// It only writes its own path to the file named in PLANT_LOG. Used by tests/ui/hostile.py.
#include <windows.h>

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    wchar_t log[1024], path[1024];
    if (!GetEnvironmentVariableW(L"PLANT_LOG", log, 1024)) return TRUE;
    HANDLE file = CreateFileW(log, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return TRUE;
    DWORD n = GetModuleFileNameW(self, path, 1023);
    path[n++] = L'\n';
    WriteFile(file, path, n * sizeof(wchar_t), &n, nullptr);
    CloseHandle(file);
    return TRUE;
}
