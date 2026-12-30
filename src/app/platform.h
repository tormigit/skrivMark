#pragma once
#include <windows.h>

#include <initializer_list>
#include <string>
#include <utility>

#include "settings.h"
#include "theme.h"

// Small Windows helpers: dark mode, dialogs, settings files.
namespace platform {

inline COLORREF rgb(uint32_t c) { return RGB(c >> 16 & 255, c >> 8 & 255, c & 255); }

bool systemIsDark();
void setAppDark(bool dark);                              // menus
void themeWindow(HWND top, bool dark, const Theme& t);   // title bar
void themeScrollbars(HWND window, bool dark);

std::wstring exePath();
std::wstring settingsFile();
std::wstring webViewFolder();
Settings loadSettings();
void saveSettings(Settings& base, const Settings& mine);  // keeps changes made by other windows

std::wstring format(const wchar_t* pattern, const std::wstring& value);
// Shows a message with own buttons plus Cancel. Returns the index, or -1 for Cancel.
int ask(HWND owner, const std::wstring& title, const std::wstring& detail, std::initializer_list<const wchar_t*> buttons);
void tell(HWND owner, const std::wstring& title, const std::wstring& detail = {});
std::wstring errorText(DWORD error);

using Filters = std::initializer_list<std::pair<const wchar_t*, const wchar_t*>>;
std::wstring openDialog(HWND owner, const std::wstring& folder, Filters filters);
std::wstring saveDialog(HWND owner, const std::wstring& folder, const std::wstring& name, const wchar_t* extension, Filters filters);

void startSelf(const std::wstring& file);      // a new window; empty for a new document
void openLink(const std::wstring& url);        // http, https and mailto only
void openDefaultAppsSettings();

}  // namespace platform
