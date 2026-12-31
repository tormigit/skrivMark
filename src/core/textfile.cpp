#include "textfile.h"

#include <windows.h>

#include <algorithm>
#include <vector>

#include "markdown.h"

namespace {

constexpr size_t kMaxFile = 512u << 20;

std::string narrow(std::wstring_view w, UINT codePage, DWORD flags) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(codePage, flags, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(std::max(n, 0)), '\0');
    WideCharToMultiByte(codePage, flags, w.data(), int(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

// Empty optional when the bytes are not valid in the code page.
std::optional<std::wstring> widen(std::string_view s, UINT codePage, DWORD flags) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(codePage, flags, s.data(), int(s.size()), nullptr, 0);
    if (n <= 0) return std::nullopt;
    std::wstring out(size_t(n), L'\0');
    MultiByteToWideChar(codePage, flags, s.data(), int(s.size()), out.data(), n);
    return out;
}

UINT legacyCodePage() {
    const UINT cp = GetACP();
    return cp == CP_UTF8 ? 1252 : cp;
}

std::wstring swapped(std::wstring w) {
    for (wchar_t& c : w) c = wchar_t(_byteswap_ushort(c));
    return w;
}

struct Handle {
    HANDLE h;
    ~Handle() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
};

// Without the \\?\ in front that long paths have.
std::wstring withoutPrefix(const std::wstring& path) {
    if (path.starts_with(L"\\\\?\\UNC\\")) return L"\\\\" + path.substr(8);
    return path.starts_with(L"\\\\?\\") ? path.substr(4) : path;
}

}  // namespace

std::wstring toWide(std::string_view s) { return widen(s, CP_UTF8, 0).value_or(std::wstring()); }
std::string toUtf8(std::wstring_view w) { return narrow(w, CP_UTF8, 0); }

Decoded decodeText(std::string_view bytes) {
    Decoded d;
    if (bytes.starts_with("\xEF\xBB\xBF") && widen(bytes.substr(3), CP_UTF8, MB_ERR_INVALID_CHARS)) {
        d.encoding = Encoding::Utf8Bom;
        d.text = bytes.substr(3);
        return d;
    }
    if (bytes.starts_with("\xFF\xFE") || bytes.starts_with("\xFE\xFF")) {
        d.encoding = bytes[0] == '\xFF' ? Encoding::Utf16LE : Encoding::Utf16BE;
        std::wstring w(reinterpret_cast<const wchar_t*>(bytes.data() + 2), (bytes.size() - 2) / 2);
        if (d.encoding == Encoding::Utf16BE) w = swapped(std::move(w));
        d.text = toUtf8(w);
    } else if (widen(bytes, CP_UTF8, MB_ERR_INVALID_CHARS)) {
        d.text = bytes;
        return d;
    } else {
        d.encoding = Encoding::CodePage;
        d.text = toUtf8(widen(bytes, legacyCodePage(), 0).value_or(std::wstring()));
    }
    d.lossless = encodeText(d.text, d.encoding) == bytes;
    return d;
}

std::optional<std::string> encodeText(std::string_view text, Encoding encoding) {
    if (encoding == Encoding::Utf8) return std::string(text);
    if (encoding == Encoding::Utf8Bom) return "\xEF\xBB\xBF" + std::string(text);
    std::wstring w = toWide(text);
    if (encoding == Encoding::CodePage) {
        std::string out = narrow(w, legacyCodePage(), WC_NO_BEST_FIT_CHARS);
        if (widen(out, legacyCodePage(), 0) != w) return std::nullopt;
        return out;
    }
    if (encoding == Encoding::Utf16BE) w = swapped(std::move(w));
    std::string out = encoding == Encoding::Utf16BE ? "\xFE\xFF" : "\xFF\xFE";
    out.append(reinterpret_cast<const char*>(w.data()), w.size() * 2);
    return out;
}

std::wstring encodingName(Encoding encoding) {
    switch (encoding) {
    case Encoding::Utf8: return L"UTF-8";
    case Encoding::Utf8Bom: return L"UTF-8 with BOM";
    case Encoding::Utf16LE: return L"UTF-16 LE";
    case Encoding::Utf16BE: return L"UTF-16 BE";
    default: return L"Windows-" + std::to_wstring(legacyCodePage());
    }
}

Eol dominantEol(std::string_view text) {
    size_t crlf = 0, lf = 0, cr = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\n') {
            ++lf;
        } else if (text[i] == '\r') {
            if (i + 1 < text.size() && text[i + 1] == '\n') ++crlf, ++i;
            else ++cr;
        }
    }
    if (crlf > lf && crlf >= cr) return Eol::CrLf;
    return cr > lf ? Eol::Cr : Eol::Lf;
}

unsigned long readFile(const std::wstring& path, std::string& bytes) {
    Handle f{CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                         OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr)};
    if (f.h == INVALID_HANDLE_VALUE) return GetLastError();
    LARGE_INTEGER size;
    if (!GetFileSizeEx(f.h, &size)) return GetLastError();
    if (uint64_t(size.QuadPart) > kMaxFile) return ERROR_FILE_TOO_LARGE;
    bytes.resize(size_t(size.QuadPart));
    size_t done = 0;
    while (done < bytes.size()) {
        DWORD n = 0;
        if (!ReadFile(f.h, bytes.data() + done, DWORD(bytes.size() - done), &n, nullptr)) return GetLastError();
        if (n == 0) break;
        done += n;
    }
    bytes.resize(done);
    return 0;
}

unsigned long writeFileAtomic(const std::wstring& path, std::string_view bytes) {
    const std::wstring target = finalPath(path);  // write through links, do not replace them
    const DWORD attributes = GetFileAttributesW(target.c_str());
    const bool exists = attributes != INVALID_FILE_ATTRIBUTES;
    if (exists && (attributes & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_DIRECTORY))) return ERROR_ACCESS_DENIED;

    // A short name, because the name of the file itself may already be as long as is allowed.
    const size_t name = target.find_last_of(L"\\/") + 1;
    std::wstring start = target.substr(0, std::min(target.size(), name + 60));
    if (IS_HIGH_SURROGATE(start.back())) start.pop_back();
    std::wstring temp;
    HANDLE h = INVALID_HANDLE_VALUE;
    for (int i = 0; i < 100 && h == INVALID_HANDLE_VALUE; ++i) {
        temp = fullPath(start + L".~" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(i) + L".tmp");
        h = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE && GetLastError() != ERROR_FILE_EXISTS) return GetLastError();
    }
    if (h == INVALID_HANDLE_VALUE) return ERROR_FILE_EXISTS;

    DWORD error = 0;
    for (size_t done = 0; done < bytes.size() && !error;) {
        DWORD n = 0;
        if (!WriteFile(h, bytes.data() + done, DWORD(bytes.size() - done), &n, nullptr)) error = GetLastError();
        done += n;
    }
    if (!error && !FlushFileBuffers(h)) error = GetLastError();
    CloseHandle(h);
    if (!error) {
        // ReplaceFile keeps the permissions, attributes and streams of the original.
        const BOOL ok = exists ? ReplaceFileW(target.c_str(), temp.c_str(), nullptr, REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr)
                               : MoveFileExW(temp.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH);
        if (!ok) {
            error = GetLastError();
            // Some file systems cannot replace; a rename over the target is still atomic.
            // After error 1176/1177 the original may be gone, so the new file must be put in place.
            if (exists && error != ERROR_ACCESS_DENIED && error != ERROR_SHARING_VIOLATION &&
                MoveFileExW(temp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
                error = 0;
        }
    }
    // Never delete the only copy.
    if (error && (!exists || GetFileAttributesW(target.c_str()) != INVALID_FILE_ATTRIBUTES)) DeleteFileW(temp.c_str());
    return error;
}

FileStamp fileStamp(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (path.empty() || !GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d)) return {};
    return {uint64_t(d.ftLastWriteTime.dwHighDateTime) << 32 | d.ftLastWriteTime.dwLowDateTime,
            uint64_t(d.nFileSizeHigh) << 32 | d.nFileSizeLow, true};
}

uint64_t hashBytes(std::string_view bytes) {
    uint64_t h = 14695981039346656037ull;
    for (unsigned char c : bytes) h = (h ^ c) * 1099511628211ull;
    return h;
}

std::wstring fullPath(const std::wstring& path) {
    const DWORD n = GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
    if (!n) return path;
    std::wstring out(n, L'\0');
    out.resize(GetFullPathNameW(path.c_str(), n, out.data(), nullptr));
    // Most PCs refuse longer paths without this prefix.
    if (out.size() < MAX_PATH || out.starts_with(L"\\\\?\\") || out.starts_with(L"\\\\.\\")) return out;
    return out.starts_with(L"\\\\") ? L"\\\\?\\UNC\\" + out.substr(2) : L"\\\\?\\" + out;
}

std::wstring finalPath(const std::wstring& path) {
    Handle f{CreateFileW(fullPath(path).c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                         FILE_FLAG_BACKUP_SEMANTICS, nullptr)};
    if (f.h == INVALID_HANDLE_VALUE) return fullPath(path);
    const DWORD n = GetFinalPathNameByHandleW(f.h, nullptr, 0, FILE_NAME_NORMALIZED);
    std::wstring out(n, L'\0');
    if (n) out.resize(GetFinalPathNameByHandleW(f.h, out.data(), n, FILE_NAME_NORMALIZED));
    if (out.empty()) return fullPath(path);
    return out.size() < MAX_PATH ? withoutPrefix(out) : out;
}

std::wstring folderOf(const std::wstring& path) {
    const size_t slash = path.find_last_of(L"\\/");
    if (slash == path.npos) return L".";
    return path.substr(0, slash == 2 && path[1] == L':' ? 3 : slash);
}

std::wstring fileNameOf(const std::wstring& path) { return path.substr(path.find_last_of(L"\\/") + 1); }

std::string imageType(const std::wstring& path) {
    const size_t dot = path.find_last_of(L'.');
    if (dot == path.npos) return {};
    std::wstring ext = path.substr(dot + 1);
    CharLowerW(ext.data());
    if (ext == L"png") return "image/png";
    if (ext == L"jpg" || ext == L"jpeg") return "image/jpeg";
    if (ext == L"gif") return "image/gif";
    if (ext == L"webp") return "image/webp";
    if (ext == L"svg") return "image/svg+xml";
    if (ext == L"bmp") return "image/bmp";
    if (ext == L"ico") return "image/x-icon";
    if (ext == L"avif") return "image/avif";
    return {};
}

std::wstring localImage(const std::wstring& folder, std::string_view src) {
    if (folder.empty() || src.empty()) return {};
    std::wstring name = toWide(md::percentDecode(src.substr(0, src.find_first_of("?#"))));
    std::replace(name.begin(), name.end(), L'/', L'\\');
    // Refuse schemes, drives, streams, network paths and climbing before the disk is touched.
    if (name.empty() || name.find(L':') != name.npos || name.find(L'\0') != name.npos || name[0] == L'\\') return {};
    if ((L"\\" + name + L"\\").find(L"\\..\\") != std::wstring::npos) return {};
    if (imageType(name).empty()) return {};
    std::wstring root = withoutPrefix(finalPath(folder));
    if (root.back() != L'\\') root += L'\\';
    const std::wstring path = finalPath(root + name), plain = withoutPrefix(path);
    // Links inside the folder must not lead out of it.
    if (plain.size() <= root.size() || _wcsnicmp(plain.c_str(), root.c_str(), root.size()) != 0) return {};
    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY)) return {};
    return path;
}
