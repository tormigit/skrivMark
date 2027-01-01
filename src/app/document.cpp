#include <algorithm>

#include "app.h"
#include "ids.h"
#include "strings.h"

namespace {

BOOL CALLBACK matchInstance(HWND window, LPARAM data) {
    auto& search = *reinterpret_cast<std::pair<uint64_t, HWND>*>(data);
    wchar_t name[64];
    if (GetClassNameW(window, name, 64) && !wcscmp(name, kWindowClass) &&
        reinterpret_cast<uint64_t>(GetPropW(window, kInstanceProperty)) == search.first) {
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

constexpr uint64_t kMaxExportImages = 256u << 20;

VOID CALLBACK folderChanged(PVOID window, BOOLEAN) { PostMessageW(static_cast<HWND>(window), kMsgFileChanged, 0, 0); }

}  // namespace

uint64_t instanceKey() { return fileKey(platform::settingsFile()); }

bool handToRunningWindow(const std::vector<std::wstring>& paths) {
    std::pair<uint64_t, HWND> search{instanceKey(), nullptr};
    EnumWindows(matchInstance, reinterpret_cast<LPARAM>(&search));
    if (!search.second) return false;
    std::wstring list;  // each path ends with a null character
    for (const std::wstring& p : paths) list += p + L'\0';
    COPYDATASTRUCT data{kCopyOpenFiles, DWORD(list.size() * sizeof(wchar_t)), list.data()};
    DWORD_PTR accepted = 0;
    if (!SendMessageTimeoutW(search.second, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&data), SMTO_ABORTIFHUNG, 5000, &accepted) || !accepted) return false;
    if (IsIconic(search.second)) ShowWindowAsync(search.second, SW_RESTORE);
    SetForegroundWindow(search.second);
    return true;
}

std::string exportPage(std::string_view markdown, const std::wstring& source) {
    // A tiny file can name the same large image thousands of times, so there is a limit.
    uint64_t room = kMaxExportImages;
    md::RenderOptions o;
    o.image = [&](const std::string& src) {
        const std::wstring path = localImage(folderOf(source), src);
        std::string bytes;
        if (path.empty() || fileStamp(path).size > room || readFile(path, bytes)) return std::string();
        room -= std::min<uint64_t>(room, bytes.size());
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

std::wstring App::displayName() const { return doc_->path.empty() ? str::kUntitled : fileNameOf(doc_->path); }
// The file name, with its folder when two tabs would look the same.
std::wstring App::tabName(const Document& doc) const {
    if (doc.path.empty()) return str::kUntitled;
    const std::wstring name = fileNameOf(doc.path);
    for (const auto& other : docs_)
        if (other.get() != &doc && !_wcsicmp(fileNameOf(other->path).c_str(), name.c_str())) return name + L" \u2013 " + fileNameOf(folderOf(doc.path));
    return name;
}

Document* App::documentFor(const std::wstring& path) const {
    const uint64_t key = fileKey(path);
    for (const auto& d : docs_)
        if (!d->path.empty() && d->key == key) return d.get();
    return nullptr;
}

void App::activate(Document* doc) {
    if (doc == doc_) return;
    if (doc_) saveView();
    doc_ = doc;
    loading_ = true;
    sci(SCI_SETDOCPOINTER, 0, doc->text);
    loading_ = false;
    sci(SCI_SETSCROLLWIDTH, 1);
    restoreView();
    applyEditorSettings();
    noMatches_ = false;
    watch();
    updateTitle();
    afterEdit();
    SetTimer(window_, kTimerDisk, 50, nullptr);  // it may have changed while another tab was shown
    warnIfDamaged();
}

void App::stepTab(int step) {
    const auto it = std::find_if(docs_.begin(), docs_.end(), [&](const auto& d) { return d.get() == doc_; });
    const size_t n = docs_.size();
    activate(docs_[(size_t(it - docs_.begin()) + n + size_t(step + int(n))) % n].get());
}

void App::newTab() {
    addDocument();
    sci(SCI_SETSCROLLWIDTH, 1);
    applyEditorSettings();
    noMatches_ = false;
    watch();
    updateTitle();
    afterEdit();
    SetFocus(editor_);
}

void App::removeDocument(Document* doc) {
    const auto it = std::find_if(docs_.begin(), docs_.end(), [&](const auto& d) { return d.get() == doc; });
    const size_t i = size_t(it - docs_.begin());
    if (doc == doc_ && docs_.size() > 1) activate(docs_[i ? i - 1 : 1].get());
    const sptr_t text = doc->text;
    docs_.erase(docs_.begin() + sptr_t(i));
    sci(SCI_RELEASEDOCUMENT, 0, text);
    hoveredTab_ = pressedClose_ = -1;
    updateHeader();
}

bool App::closeTab(Document* doc) {
    if (doc->dirty()) {
        activate(doc);
        if (!confirmClose()) return false;
    }
    if (docs_.size() == 1) DestroyWindow(window_);
    else removeDocument(doc);
    return true;
}

// Opens the files that other programs asked for, unless a dialog is open.
void App::openPending() {
    if (pending_.empty()) return;
    if (blocked() || GetCapture()) {
        SetTimer(window_, kTimerPending, 200, nullptr);
        return;
    }
    std::vector<std::wstring> paths;
    paths.swap(pending_);
    for (const std::wstring& p : paths) {
        if (!p.empty()) openFile(p);
        else if (!doc_->path.empty() || sci(SCI_GETLENGTH)) newTab();
    }
}

void App::warnIfDamaged() {
    if (!doc_->readOnly || doc_->warned || !IsWindowVisible(window_)) return;
    doc_->warned = true;
    platform::tell(window_, platform::format(str::kDamaged, displayName()), str::kDamagedDetail);
}

std::wstring App::startFolder() const { return doc_->path.empty() ? toWide(settings_.lastFolder) : folderOf(doc_->path); }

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
    doc_->encoding = d.encoding;
    doc_->readOnly = !d.lossless;
    sci(SCI_SETREADONLY, doc_->readOnly);
    doc_->modified = doc_->deleted = false;
    loading_ = false;
    doc_->revision = ++lastRevision_;
}

void App::adopt(const std::wstring& path) {
    doc_->path = path;
    doc_->key = fileKey(path);
    settings_.lastFolder = toUtf8(folderOf(path));
    watch();
}

// A file from the last session that cannot be read any more is left out without a message.
bool App::load(const std::wstring& path, bool restoring) {
    const FileStamp stamp = fileStamp(path);
    std::string bytes;
    if (const DWORD error = readFile(path, bytes)) {
        if (restoring) return false;
        if (error != ERROR_FILE_NOT_FOUND) {
            platform::tell(window_, platform::format(str::kOpenFailed, fileNameOf(path)), platform::errorText(error));
            return false;
        }
        setText({});  // a new file with this name, written on the first save
    } else {
        setText(decodeText(bytes));
    }
    doc_->stamp = stamp;
    doc_->diskHash = hashBytes(bytes);
    adopt(path);
    if (stamp.exists && !restoring) rememberRecent(path);
    updateTitle();
    afterEdit();
    warnIfDamaged();
    return true;
}

void App::openFile(const std::wstring& given, bool restoring) {
    const std::wstring path = fullPath(given);
    if (Document* open = documentFor(path)) {
        activate(open);
        if (open->stamp.exists && !restoring) rememberRecent(open->path);
    } else if (doc_->path.empty() && !doc_->modified && sci(SCI_GETLENGTH) == 0) {
        load(path, restoring);
    } else {
        Document* before = doc_;
        newTab();
        if (load(path, restoring)) return;
        Document* failed = doc_;
        activate(before);
        removeDocument(failed);
    }
}

void App::openRecent(const std::wstring& path) {
    std::string bytes;
    const DWORD error = documentFor(path) ? 0 : readFile(path, bytes);
    if (!error) return openFile(path);
    // Only when the folder is there and the file is not: a drive may be back later.
    if (error == ERROR_FILE_NOT_FOUND) rememberRecent(path, true);
    platform::tell(window_, platform::format(str::kOpenFailed, fileNameOf(path)), platform::errorText(error));
}

// Moves the file to the top of the list, or takes it out.
void App::rememberRecent(const std::wstring& path, bool remove) {
    std::vector<std::string> list = splitPaths(settings_.recent);
    std::erase_if(list, [&](const std::string& p) { return !_wcsicmp(toWide(p).c_str(), path.c_str()); });
    if (!remove) list.insert(list.begin(), toUtf8(path));
    if (list.size() > kCmdRecentClear - kCmdRecent) list.resize(kCmdRecentClear - kCmdRecent);
    settings_.recent = joinPaths(list);
}

void App::rememberSession() {
    std::vector<std::string> open;
    for (const auto& d : docs_)
        if (!d->path.empty()) open.push_back(toUtf8(d->path));
    settings_.session = joinPaths(open);
    settings_.active = toUtf8(doc_->path);
}

void App::restoreSession() {
    const std::string folder = settings_.lastFolder;
    for (const std::string& p : splitPaths(settings_.session)) openFile(toWide(p), true);
    if (Document* shown = settings_.active.empty() ? nullptr : documentFor(toWide(settings_.active))) activate(shown);
    settings_.lastFolder = folder;
}

bool App::writeTo(const std::wstring& path) {
    Encoding encoding = doc_->readOnly ? Encoding::Utf8 : doc_->encoding;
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
    doc_->encoding = encoding;
    doc_->stamp = fileStamp(path);
    doc_->key = fileKey(path);  // a new file has its final path only now
    doc_->diskHash = hashBytes(*bytes);
    doc_->deleted = doc_->readOnly = false;
    sci(SCI_SETREADONLY, 0);
    sci(SCI_SETSAVEPOINT);
    doc_->modified = false;
    rememberRecent(path);
    updateTitle();
    return true;
}

bool App::save() {
    if (doc_->path.empty() || doc_->readOnly) return saveAs();
    if (fileStamp(doc_->path) != doc_->stamp) {  // also when somebody else has made a file with this new name
        std::string bytes;
        if (!readFile(doc_->path, bytes) && hashBytes(bytes) != doc_->diskHash) {
            busy_ = true;
            const int choice = platform::ask(window_, platform::format(str::kChangedQuestion, displayName()), str::kOverwriteDetail, {str::kOverwriteButton});
            busy_ = false;
            if (choice != 0) return false;
        }
    }
    busy_ = true;
    const bool ok = writeTo(doc_->path);
    busy_ = false;
    return ok;
}

bool App::saveAs() {
    busy_ = true;
    const std::wstring chosen = platform::saveDialog(window_, startFolder(), doc_->path.empty() ? std::wstring(str::kUntitled) + L".md" : displayName(), L"md", kMarkdownFilters);
    busy_ = false;
    if (chosen.empty()) return false;
    const std::wstring path = fullPath(chosen);
    const Document* other = documentFor(path);
    if (other && other != doc_) {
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
    if (!doc_->dirty()) return true;
    if (doc_->path.empty() && sci(SCI_GETLENGTH) == 0) return true;
    busy_ = true;
    const int choice = platform::ask(window_, platform::format(str::kSaveQuestion, displayName()), {}, {str::kSaveButton, str::kDontSaveButton});
    busy_ = false;
    return choice == 1 || (choice == 0 && save());
}

bool App::confirmCloseAll() {
    // Nothing is thrown away before the last answer: a cancel leaves every tab as it was.
    for (size_t i = 0; i < docs_.size(); ++i) {
        if (!docs_[i]->dirty()) continue;
        activate(docs_[i].get());
        if (!confirmClose()) return false;
    }
    return true;
}

void App::watch() {
    if (changeWait_) UnregisterWaitEx(changeWait_, INVALID_HANDLE_VALUE);
    if (change_ != INVALID_HANDLE_VALUE) FindCloseChangeNotification(change_);
    changeWait_ = nullptr;
    change_ = INVALID_HANDLE_VALUE;
    if (doc_->path.empty()) return;
    change_ = FindFirstChangeNotificationW(folderOf(doc_->path).c_str(), FALSE,
                                           FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_FILE_NAME);
    if (change_ != INVALID_HANDLE_VALUE)
        RegisterWaitForSingleObject(&changeWait_, change_, folderChanged, window_, INFINITE, WT_EXECUTEONLYONCE);
}

void App::checkDisk() {
    if (doc_->path.empty() || blocked()) return;
    const FileStamp now = fileStamp(doc_->path);
    if (now == doc_->stamp) return;
    if (!now.exists) {
        if (!doc_->deleted) {
            doc_->deleted = true;
            updateTitle();
        }
        return;
    }
    std::string bytes;
    if (readFile(doc_->path, bytes)) {  // still being written
        SetTimer(window_, kTimerDisk, 500, nullptr);
        return;
    }
    if (doc_->stamp.exists && hashBytes(bytes) == doc_->diskHash) {
        doc_->stamp = now;
        if (doc_->deleted) {
            doc_->deleted = false;
            updateTitle();
        }
        return;
    }
    if (doc_->modified) {
        if (doc_->asked == now) return;                // cancelled; saving asks again
        if (GetForegroundWindow() != window_) return;  // asked when the window is used again
        doc_->asked = now;
        busy_ = true;
        const int choice = platform::ask(window_, platform::format(str::kChangedQuestion, displayName()), str::kChangedDetail, {str::kReloadButton, str::kKeepButton});
        busy_ = false;
        if (choice != 0) {
            // The next save replaces this version without asking again only if that was the choice.
            if (choice == 1) doc_->stamp = now, doc_->diskHash = hashBytes(bytes), doc_->deleted = false;
            updateTitle();
            return;
        }
    }
    saveView();
    setText(decodeText(bytes));
    doc_->anchor = doc_->caret;
    restoreView();
    doc_->stamp = now;
    doc_->diskHash = hashBytes(bytes);
    updateTitle();
    afterEdit();
}

void App::exportDialog() {
    std::wstring name = displayName();
    name = name.substr(0, name.find_last_of(L'.')) + L".html";
    const std::wstring path = platform::saveDialog(window_, startFolder(), name, L"html", {{str::kFilterHtml, L"*.html;*.htm"}});
    if (path.empty()) return;
    const std::wstring source = doc_->path.empty() ? folderOf(path) + L"\\" + str::kUntitled + L".md" : doc_->path;
    DWORD error = ERROR_ACCESS_DENIED;
    if (doc_->path.empty() || _wcsicmp(finalPath(path).c_str(), finalPath(doc_->path).c_str())) error = writeFileAtomic(path, exportPage(text(), source));
    if (error) platform::tell(window_, platform::format(str::kExportFailed, fileNameOf(path)), platform::errorText(error));
}
