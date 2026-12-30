#include "app.h"
#include "ids.h"
#include "strings.h"

namespace {

BOOL CALLBACK matchFile(HWND window, LPARAM data) {
    auto& search = *reinterpret_cast<std::pair<uint64_t, HWND>*>(data);
    wchar_t name[64];
    if (GetClassNameW(window, name, 64) && !wcscmp(name, kWindowClass) &&
        reinterpret_cast<uint64_t>(GetPropW(window, kFileProperty)) == search.first) {
        search.second = window;
        return FALSE;
    }
    return TRUE;
}

uint64_t fileKey(const std::wstring& path) {
    std::wstring p = finalPath(path);
    CharLowerW(p.data());
    return hashBytes({reinterpret_cast<const char*>(p.data()), p.size() * 2}) | 1;
}

constexpr platform::Filters kMarkdownFilters = {{str::kFilterMarkdown, L"*.md;*.markdown"}, {str::kFilterText, L"*.txt"}, {str::kFilterAll, L"*.*"}};

VOID CALLBACK folderChanged(PVOID window, BOOLEAN) { PostMessageW(static_cast<HWND>(window), kMsgFileChanged, 0, 0); }

}  // namespace

HWND findWindowFor(const std::wstring& path) {
    std::pair<uint64_t, HWND> search{fileKey(path), nullptr};
    EnumWindows(matchFile, reinterpret_cast<LPARAM>(&search));
    return search.second;
}

void focusWindow(HWND window) {
    if (IsIconic(window)) ShowWindowAsync(window, SW_RESTORE);
    SetForegroundWindow(window);
}

std::string exportPage(std::string_view markdown, const std::wstring& source) {
    md::RenderOptions o;
    o.image = [&](const std::string& src) {
        const std::wstring path = localImage(folderOf(source), src);
        std::string bytes;
        if (path.empty() || readFile(path, bytes)) return std::string();
        return "data:" + imageType(path) + ";base64," + md::base64(bytes);
    };
    std::wstring title = fileNameOf(source);
    title = title.substr(0, title.find_last_of(L'.'));
    return md::renderPage(toUtf8(title), md::renderBody(markdown, o), md::PageTheme::Auto,
                          "default-src 'none'; img-src data:; style-src 'unsafe-inline'; form-action 'none'; base-uri 'none'");
}

int exportHtml(const std::wstring& in, const std::wstring& out) {
    const std::wstring source = fullPath(in), target = fullPath(out);
    std::string bytes;
    if (readFile(source, bytes)) return kCannotRead;
    if (!_wcsicmp(finalPath(source).c_str(), finalPath(target).c_str())) return kCannotWrite;  // never over the source
    return writeFileAtomic(target, exportPage(decodeText(bytes).text, source)) ? kCannotWrite : kOk;
}

std::wstring App::displayName() const { return path_.empty() ? str::kUntitled : fileNameOf(path_); }
std::wstring App::startFolder() const { return path_.empty() ? toWide(settings_.lastFolder) : folderOf(path_); }

void App::setText(const Decoded& d) {
    loading_ = true;
    sci(SCI_SETREADONLY, 0);
    sci(SCI_SETUNDOCOLLECTION, 0);
    sci(SCI_CLEARALL);
    sci(SCI_ALLOCATE, d.text.size() + 4096);
    sci(SCI_APPENDTEXT, d.text.size(), reinterpret_cast<sptr_t>(d.text.data()));
    sci(SCI_SETUNDOCOLLECTION, 1);
    sci(SCI_EMPTYUNDOBUFFER);
    sci(SCI_SETSAVEPOINT);
    const Eol eol = dominantEol(d.text);
    sci(SCI_SETEOLMODE, eol == Eol::CrLf ? SC_EOL_CRLF : eol == Eol::Cr ? SC_EOL_CR : SC_EOL_LF);
    // Indent with tabs only where the file already does.
    sci(SCI_SETUSETABS, d.text.find("\n\t") != d.text.npos && d.text.find("\n  ") == d.text.npos);
    encoding_ = d.encoding;
    readOnly_ = !d.lossless;
    sci(SCI_SETREADONLY, readOnly_);
    modified_ = deleted_ = false;
    loading_ = false;
    ++revision_;
}

void App::adopt(const std::wstring& path) {
    path_ = path;
    SetPropW(window_, kFileProperty, reinterpret_cast<HANDLE>(fileKey(path)));
    settings_.lastFolder = toUtf8(folderOf(path));
    watch();
}

bool App::load(const std::wstring& path) {
    const FileStamp stamp = fileStamp(path);
    std::string bytes;
    if (const DWORD error = readFile(path, bytes)) {
        if (error != ERROR_FILE_NOT_FOUND) {
            platform::tell(window_, platform::format(str::kOpenFailed, fileNameOf(path)), platform::errorText(error));
            return false;
        }
        setText({});  // a new file with this name, written on the first save
    } else {
        setText(decodeText(bytes));
    }
    stamp_ = stamp;
    diskHash_ = hashBytes(bytes);
    adopt(path);
    updateTitle();
    afterEdit();
    return true;
}

void App::openFile(const std::wstring& given) {
    const std::wstring path = fullPath(given);
    if (HWND other = findWindowFor(path)) {
        focusWindow(other);
    } else if (path_.empty() && !modified_ && sci(SCI_GETLENGTH) == 0) {
        load(path);
    } else {
        platform::startSelf(path);
    }
}

bool App::writeTo(const std::wstring& path) {
    Encoding encoding = readOnly_ ? Encoding::Utf8 : encoding_;
    auto bytes = encodeText(text(), encoding);
    if (!bytes) {
        if (platform::ask(window_, platform::format(str::kEncodingQuestion, encodingName(encoding)), str::kEncodingDetail, {str::kUtf8Button}) != 0) return false;
        encoding = Encoding::Utf8;
        bytes = encodeText(text(), encoding);
    }
    if (const DWORD error = writeFileAtomic(path, *bytes)) {
        platform::tell(window_, platform::format(str::kSaveFailed, fileNameOf(path)), platform::errorText(error));
        return false;
    }
    encoding_ = encoding;
    stamp_ = fileStamp(path);
    diskHash_ = hashBytes(*bytes);
    deleted_ = readOnly_ = false;
    sci(SCI_SETREADONLY, 0);
    sci(SCI_SETSAVEPOINT);
    modified_ = false;
    updateTitle();
    return true;
}

bool App::save() {
    if (path_.empty() || readOnly_) return saveAs();
    if (stamp_.exists && fileStamp(path_) != stamp_) {
        std::string bytes;
        if (!readFile(path_, bytes) && hashBytes(bytes) != diskHash_) {
            busy_ = true;
            const int choice = platform::ask(window_, platform::format(str::kChangedQuestion, displayName()), str::kOverwriteDetail, {str::kOverwriteButton});
            busy_ = false;
            if (choice != 0) return false;
        }
    }
    busy_ = true;
    const bool ok = writeTo(path_);
    busy_ = false;
    return ok;
}

bool App::saveAs() {
    busy_ = true;
    const std::wstring path = platform::saveDialog(window_, startFolder(), path_.empty() ? std::wstring(str::kUntitled) + L".md" : displayName(), L"md", kMarkdownFilters);
    busy_ = false;
    if (path.empty()) return false;
    const HWND other = findWindowFor(path);
    if (other && other != window_) {
        platform::tell(window_, platform::format(str::kOpenElsewhere, fileNameOf(path)));
        return false;
    }
    busy_ = true;
    const bool ok = writeTo(path);
    busy_ = false;
    if (!ok) return false;
    adopt(path);
    updateTitle();
    afterEdit();
    return true;
}

bool App::confirmClose() {
    if (!dirty()) return true;
    if (path_.empty() && sci(SCI_GETLENGTH) == 0) return true;
    busy_ = true;
    const int choice = platform::ask(window_, platform::format(str::kSaveQuestion, displayName()), {}, {str::kSaveButton, str::kDontSaveButton});
    busy_ = false;
    return choice == 1 || (choice == 0 && save());
}

void App::watch() {
    if (changeWait_) UnregisterWaitEx(changeWait_, INVALID_HANDLE_VALUE);
    if (change_ != INVALID_HANDLE_VALUE) FindCloseChangeNotification(change_);
    changeWait_ = nullptr;
    change_ = INVALID_HANDLE_VALUE;
    if (path_.empty()) return;
    change_ = FindFirstChangeNotificationW(folderOf(path_).c_str(), FALSE,
                                           FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_FILE_NAME);
    if (change_ != INVALID_HANDLE_VALUE)
        RegisterWaitForSingleObject(&changeWait_, change_, folderChanged, window_, INFINITE, WT_EXECUTEONLYONCE);
}

void App::checkDisk() {
    if (path_.empty() || busy_) return;
    const FileStamp now = fileStamp(path_);
    if (now == stamp_) return;
    if (!now.exists) {
        if (!deleted_) {
            deleted_ = true;
            updateTitle();
        }
        return;
    }
    std::string bytes;
    if (readFile(path_, bytes)) {  // still being written
        SetTimer(window_, kTimerDisk, 500, nullptr);
        return;
    }
    if (stamp_.exists && hashBytes(bytes) == diskHash_) {
        stamp_ = now;
        if (deleted_) {
            deleted_ = false;
            updateTitle();
        }
        return;
    }
    if (modified_) {
        if (GetForegroundWindow() != window_) return;  // asked when the window is used again
        busy_ = true;
        const int choice = platform::ask(window_, platform::format(str::kChangedQuestion, displayName()), str::kChangedDetail, {str::kReloadButton, str::kKeepButton});
        busy_ = false;
        if (choice != 0) {
            // The next save replaces this version without asking again only if that was the choice.
            if (choice == 1) stamp_ = now, diskHash_ = hashBytes(bytes), deleted_ = false;
            updateTitle();
            return;
        }
    }
    const sptr_t line = sci(SCI_GETFIRSTVISIBLELINE), caret = sci(SCI_GETCURRENTPOS);
    setText(decodeText(bytes));
    sci(SCI_GOTOPOS, uptr_t(caret));
    sci(SCI_SETFIRSTVISIBLELINE, uptr_t(line));
    stamp_ = now;
    diskHash_ = hashBytes(bytes);
    updateTitle();
    afterEdit();
}

void App::exportDialog() {
    std::wstring name = displayName();
    name = name.substr(0, name.find_last_of(L'.')) + L".html";
    const std::wstring path = platform::saveDialog(window_, startFolder(), name, L"html", {{str::kFilterHtml, L"*.html;*.htm"}});
    if (path.empty()) return;
    const std::wstring source = path_.empty() ? folderOf(path) + L"\\" + str::kUntitled + L".md" : path_;
    DWORD error = ERROR_ACCESS_DENIED;
    if (path_.empty() || _wcsicmp(finalPath(path).c_str(), finalPath(path_).c_str())) error = writeFileAtomic(path, exportPage(text(), source));
    if (error) platform::tell(window_, platform::format(str::kExportFailed, fileNameOf(path)), platform::errorText(error));
}
