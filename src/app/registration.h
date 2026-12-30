#pragma once
#include <windows.h>

#include <string>

// Per-user registration as a Markdown app. `root` is HKEY_CURRENT_USER, except in tests.
// Windows decides the default app; nothing here touches UserChoice.
namespace registration {
bool install(HKEY root, const std::wstring& exe);
bool uninstall(HKEY root);                 // removes only what install added
std::wstring registeredExe(HKEY root);     // empty when not registered
}  // namespace registration
