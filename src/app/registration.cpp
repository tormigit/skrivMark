#include "registration.h"

#include "strings.h"
#include "version.h"

namespace {

constexpr const wchar_t* kProgId = APP_NAME_W L".Markdown";
constexpr const wchar_t* kProgIdKey = L"Software\\Classes\\" APP_NAME_W L".Markdown";
constexpr const wchar_t* kAppKey = L"Software\\" APP_NAME_W;
constexpr const wchar_t* kCapabilities = L"Software\\" APP_NAME_W L"\\Capabilities";
constexpr const wchar_t* kRegisteredApps = L"Software\\RegisteredApplications";
constexpr const wchar_t* kExtensions[] = {L".md", L".markdown"};

struct Key {
    HKEY h = nullptr;
    ~Key() { if (h) RegCloseKey(h); }
};

std::wstring extensionKey(const wchar_t* extension) { return std::wstring(L"Software\\Classes\\") + extension; }

bool setString(HKEY root, const std::wstring& path, const wchar_t* name, const std::wstring& value, bool* created = nullptr) {
    Key key;
    DWORD disposition = 0;
    if (RegCreateKeyExW(root, path.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key.h, &disposition)) return false;
    if (created) *created = disposition == REG_CREATED_NEW_KEY;
    return !RegSetValueExW(key.h, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                           DWORD((value.size() + 1) * sizeof(wchar_t)));
}

bool keyExists(HKEY root, const std::wstring& path) {
    Key key;
    return !RegOpenKeyExW(root, path.c_str(), 0, KEY_QUERY_VALUE, &key.h);
}

void deleteValue(HKEY root, const std::wstring& path, const wchar_t* name) {
    Key key;
    if (!RegOpenKeyExW(root, path.c_str(), 0, KEY_SET_VALUE, &key.h)) RegDeleteValueW(key.h, name);
}

void deleteIfEmpty(HKEY root, const std::wstring& path) {
    DWORD keys = 1, values = 1;
    {
        Key key;
        if (RegOpenKeyExW(root, path.c_str(), 0, KEY_QUERY_VALUE, &key.h)) return;
        if (RegQueryInfoKeyW(key.h, nullptr, nullptr, nullptr, &keys, nullptr, nullptr, &values, nullptr, nullptr, nullptr, nullptr)) return;
    }
    if (!keys && !values) RegDeleteKeyW(root, path.c_str());
}

bool flag(HKEY root, const std::wstring& name) {
    return !RegGetValueW(root, kAppKey, name.c_str(), RRF_RT_REG_SZ, nullptr, nullptr, nullptr);
}

}  // namespace

namespace registration {

bool install(HKEY root, const std::wstring& exe) {
    const std::wstring progId = kProgIdKey;
    const std::wstring icon = L"\"" + exe + L"\",0";
    bool ok = setString(root, progId, nullptr, str::kFileType) && setString(root, progId + L"\\DefaultIcon", nullptr, icon) &&
              setString(root, progId + L"\\shell\\open\\command", nullptr, L"\"" + exe + L"\" \"%1\"") &&
              setString(root, kCapabilities, L"ApplicationName", APP_NAME_W) &&
              setString(root, kCapabilities, L"ApplicationDescription", str::kAppDescription) &&
              setString(root, kCapabilities, L"ApplicationIcon", icon);
    for (const wchar_t* extension : kExtensions) {
        const std::wstring key = extensionKey(extension);
        // Remember which keys are ours, so that uninstall leaves the others alone.
        if (ok && !keyExists(root, key)) ok = setString(root, kAppKey, (std::wstring(L"Created") + extension).c_str(), L"1");
        const std::wstring openWith = key + L"\\OpenWithProgids";
        if (ok && !keyExists(root, openWith))
            ok = setString(root, kAppKey, (std::wstring(L"CreatedOpenWith") + extension).c_str(), L"1");
        ok = ok && setString(root, openWith, kProgId, L"") &&
             setString(root, std::wstring(kCapabilities) + L"\\FileAssociations", extension, kProgId);
    }
    return ok && setString(root, kRegisteredApps, APP_NAME_W, kCapabilities);
}

bool uninstall(HKEY root) {
    deleteValue(root, kRegisteredApps, APP_NAME_W);
    for (const wchar_t* extension : kExtensions) {
        const std::wstring key = extensionKey(extension);
        deleteValue(root, key + L"\\OpenWithProgids", kProgId);
        if (flag(root, std::wstring(L"CreatedOpenWith") + extension)) deleteIfEmpty(root, key + L"\\OpenWithProgids");
        if (flag(root, std::wstring(L"Created") + extension)) deleteIfEmpty(root, key);
    }
    for (const wchar_t* tree : {kProgIdKey, kAppKey}) {
        const LSTATUS status = RegDeleteTreeW(root, tree);
        if (status && status != ERROR_FILE_NOT_FOUND) return false;
    }
    return true;
}

std::wstring registeredExe(HKEY root) {
    wchar_t command[2048];
    DWORD size = sizeof command;
    const std::wstring key = std::wstring(kProgIdKey) + L"\\shell\\open\\command";
    if (RegGetValueW(root, key.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, command, &size)) return {};
    const std::wstring value = command;
    const size_t end = value.find(L'"', 1);
    return value.starts_with(L'"') && end != value.npos ? value.substr(1, end - 1) : std::wstring();
}

}  // namespace registration
