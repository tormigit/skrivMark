#include <windows.h>

#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <windowsx.h>

#include <algorithm>

#include "app.h"
#include "ids.h"
#include "registration.h"
#include "strings.h"

namespace {

constexpr int kHeader = 40, kFindBar = 40, kDivider = 9, kTopSpace = 8, kRadius = 10;
constexpr const wchar_t* kPaneClass = APP_NAME_W L".Pane";

HWND button(HWND parent, int id, const wchar_t* text) {
    return CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, parent,
                           reinterpret_cast<HMENU>(INT_PTR(id)), nullptr, nullptr);
}

void fill(HDC dc, const RECT& r, uint32_t colour) {
    SetDCBrushColor(dc, platform::rgb(colour));
    FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

// GDI has no smooth corners, so the shape is drawn four times larger and scaled down.
void roundBox(HDC dc, const RECT& r, int radius, int border, uint32_t around, uint32_t inside, uint32_t edge) {
    const int w = r.right - r.left, h = r.bottom - r.top, s = 4;
    HDC big = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, w * s, h * s);
    HGDIOBJ oldBitmap = SelectObject(big, bitmap);
    fill(big, {0, 0, w * s, h * s}, around);
    HGDIOBJ oldPen = SelectObject(big, GetStockObject(NULL_PEN)), oldBrush = SelectObject(big, GetStockObject(DC_BRUSH));
    SetDCBrushColor(big, platform::rgb(edge));
    RoundRect(big, 0, 0, w * s + 1, h * s + 1, radius * 2 * s, radius * 2 * s);
    const int b = border * s, inner = std::max(0, radius - border) * 2 * s;
    SetDCBrushColor(big, platform::rgb(inside));
    RoundRect(big, b, b, w * s - b + 1, h * s - b + 1, inner, inner);
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, nullptr);
    StretchBlt(dc, r.left, r.top, w, h, big, 0, 0, w * s, h * s, SRCCOPY);
    SelectObject(big, oldPen);
    SelectObject(big, oldBrush);
    SelectObject(big, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(big);
}

// Any program can send WM_DROPFILES with a made-up handle, and reading that one fails.
UINT droppedFiles(HDROP drop) {
    __try {
        return DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

std::wstring shortened(const std::wstring& s, size_t most) {
    return s.size() <= most ? s : s.substr(0, most / 2 - 1) + L"\u2026" + s.substr(s.size() - most / 2);
}

// "&1 name   folder"; "&" in a name must be doubled to be shown.
std::wstring recentLabel(size_t number, const std::wstring& path) {
    const std::wstring name = shortened(fileNameOf(path), 50) + L"\t" + shortened(folderOf(path), 50);
    std::wstring out = (number == 10 ? L"1&0" : L"&" + std::to_wstring(number)) + L"  ";
    for (wchar_t c : name) out.append(c == L'&' ? 2 : 1, c);
    return out;
}

}  // namespace

bool App::create(HINSTANCE instance, const std::vector<std::wstring>& paths, int show) {
    settings_ = savedSettings_ = platform::loadSettings();
    dark_ = settings_.theme == "dark" || (settings_.theme == "system" && platform::systemIsDark());
    theme_ = dark_ ? &kDark : &kLight;

    WNDCLASSEXW c{sizeof c};
    c.hInstance = instance;
    c.lpfnWndProc = windowProc;
    c.lpszClassName = kWindowClass;
    c.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    c.hIconSm = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&c);
    c.lpfnWndProc = DefWindowProcW;
    c.lpszClassName = kPaneClass;
    RegisterClassExW(&c);

    CreateWindowExW(0, kWindowClass, APP_NAME_W, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 800, 600, nullptr, nullptr, instance, this);
    if (!window_) return false;
    dpi_ = GetDpiForWindow(window_);
    MONITORINFO monitor{sizeof monitor};
    GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST), &monitor);
    RECT r;
    GetWindowRect(window_, &r);
    const int w = std::min<int>(px(settings_.width), monitor.rcWork.right - monitor.rcWork.left);
    const int h = std::min<int>(px(settings_.height), monitor.rcWork.bottom - monitor.rcWork.top);
    SetWindowPos(window_, nullptr, std::max(monitor.rcWork.left, std::min(r.left, monitor.rcWork.right - w)),
                 std::max(monitor.rcWork.top, std::min(r.top, monitor.rcWork.bottom - h)), w, h, SWP_NOZORDER | SWP_NOACTIVATE);

    createEditor(instance);
    addDocument();
    pane_ = CreateWindowExW(0, kPaneClass, L"", WS_CHILD | WS_CLIPCHILDREN, 0, 0, 0, 0, window_, nullptr, instance, nullptr);
    SetWindowSubclass(pane_, paneProc, 0, reinterpret_cast<DWORD_PTR>(this));
    findEdit_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 0, 0, window_,
                                reinterpret_cast<HMENU>(INT_PTR(kCmdFindEdit)), instance, nullptr);
    SendMessageW(findEdit_, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(str::kFindCue));
    findPrevious_ = button(window_, kCmdFindPrevious, str::kFindPrevious);
    findNext_ = button(window_, kCmdFindNext, str::kFindNext);
    findClose_ = button(window_, kCmdFindClose, str::kFindClose);
    previewButton_ = button(window_, kCmdPreview, str::kPreviewButton);
    menuButton_ = button(window_, kCmdMenu, str::kMenuButton);
    for (HWND control : {findEdit_, findPrevious_, findNext_, findClose_, previewButton_, menuButton_})
        SetWindowSubclass(control, controlProc, 0, reinterpret_cast<DWORD_PTR>(this));
    ShowWindow(previewButton_, SW_SHOWNA);
    ShowWindow(menuButton_, SW_SHOWNA);
    makeFonts();
    applyTheme();
    DragAcceptFiles(window_, TRUE);

    SetPropW(window_, kInstanceProperty, reinterpret_cast<HANDLE>(instanceKey()));
    updateTitle();
    restoreSession();
    for (const std::wstring& p : paths) openFile(p);
    layout();
    ShowWindow(window_, settings_.maximized && show == SW_SHOWNORMAL ? SW_SHOWMAXIMIZED : show);
    SetFocus(editor_);
    UpdateWindow(window_);
    PostMessageW(window_, kMsgStarted, 0, 0);
    return true;
}

int App::run() {
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        if ((m.message == WM_KEYDOWN || m.message == WM_SYSKEYDOWN) && (m.hwnd == window_ || IsChild(window_, m.hwnd)) && handleKey(UINT(m.wParam))) continue;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return int(m.wParam);
}

void App::makeFonts() {
    for (HFONT f : {font_, boldFont_, iconFont_, smallIconFont_}) if (f) DeleteObject(f);
    const auto make = [&](const wchar_t* face, int points10, int weight) {
        return CreateFontW(-MulDiv(points10, int(dpi_), 720), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
    };
    font_ = make(L"Segoe UI", 90, FW_NORMAL);
    boldFont_ = make(L"Segoe UI Semibold", 95, FW_NORMAL);
    iconFont_ = make(L"Segoe MDL2 Assets", 90, FW_NORMAL);
    smallIconFont_ = make(L"Segoe MDL2 Assets", 65, FW_NORMAL);
    SendMessageW(findEdit_, WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
}

RECT App::dividerRect() const {
    RECT r;
    GetClientRect(window_, &r);
    r.top = px(kHeader) + (finding_ ? px(kFindBar) : 0);
    r.left = int((r.right - px(kDivider)) * split_);
    r.right = r.left + px(kDivider);
    return r;
}

void App::layout() {
    RECT c;
    GetClientRect(window_, &c);
    if (c.right <= 0 || c.bottom <= 0) return;  // minimised
    const int top = px(kHeader) + (finding_ ? px(kFindBar) : 0);
    const int height = std::max(0, int(c.bottom) - top);
    const RECT d = dividerRect();
    const bool split = settings_.preview;
    HDWP p = BeginDeferWindowPos(10);
    const auto place = [&](HWND h, int x, int y, int w, int hh, bool visible = true) {
        p = DeferWindowPos(p, h, nullptr, x, y, w, hh, SWP_NOZORDER | SWP_NOACTIVATE | (visible ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    };
    const int bh = px(28), by = (px(kHeader) - bh) / 2;
    place(menuButton_, c.right - px(8) - px(36), by, px(36), bh);
    place(previewButton_, c.right - px(8) - px(36) - px(6) - px(76), by, px(76), bh);
    const int fy = px(kHeader) + by;
    TEXTMETRICW tm{};
    HDC dc = GetDC(window_);
    HGDIOBJ old = SelectObject(dc, font_);
    GetTextMetricsW(dc, &tm);
    SelectObject(dc, old);
    ReleaseDC(window_, dc);
    const int fieldWidth = std::min(px(300), std::max(px(60), int(c.right) - px(150)));
    place(findEdit_, px(14) + px(10), fy + (bh - tm.tmHeight) / 2, fieldWidth - px(20), tm.tmHeight, finding_);
    int x = px(14) + fieldWidth + px(6);
    for (HWND h : {findPrevious_, findNext_, findClose_}) {
        place(h, x, fy, px(32), bh, finding_);
        x += px(34);
    }
    place(editor_, 0, top + px(kTopSpace), split ? int(d.left) : int(c.right), std::max(0, height - px(kTopSpace)));
    place(pane_, d.right, top, std::max(0, int(c.right - d.right)), height, split);
    EndDeferWindowPos(p);
    if (preview_) preview_->resize();
    InvalidateRect(window_, nullptr, FALSE);
    markTasks();
}

void App::paint() {
    PAINTSTRUCT ps;
    HDC target = BeginPaint(window_, &ps);
    RECT c;
    GetClientRect(window_, &c);
    const Theme& t = *theme_;
    const int bars = px(kHeader) + (finding_ ? px(kFindBar) : 0);
    HDC dc = CreateCompatibleDC(target);
    HBITMAP bitmap = CreateCompatibleBitmap(target, std::max(1L, c.right), bars);
    HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
    fill(dc, {0, 0, c.right, bars}, t.card);
    fill(dc, {0, bars - 1, c.right, bars}, t.line);
    SetBkMode(dc, TRANSPARENT);

    HGDIOBJ oldFont = SelectObject(dc, font_);
    const auto width = [&](const std::wstring& s) {
        SIZE size;
        GetTextExtentPoint32W(dc, s.c_str(), int(s.size()), &size);
        return int(size.cx);
    };
    RECT r{px(18), 0, c.right - px(140), px(kHeader)};
    const auto write = [&](HFONT font, uint32_t colour, const std::wstring& s) {
        if (r.left >= r.right || s.empty()) return;
        SelectObject(dc, font);
        SetTextColor(dc, platform::rgb(colour));
        DrawTextW(dc, s.c_str(), int(s.size()), &r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
        r.left += width(s) + px(14);
    };
    std::vector<std::pair<uint32_t, std::wstring>> notes;
    if (!doc_->tasks.empty()) {
        wchar_t progress[64];
        swprintf_s(progress, str::kProgress, int(std::count_if(doc_->tasks.begin(), doc_->tasks.end(), [](const md::Task& k) { return k.done; })), int(doc_->tasks.size()));
        notes.push_back({t.muted, progress});
    }
    if (doc_->encoding != Encoding::Utf8) notes.push_back({t.muted, encodingName(doc_->encoding)});
    if (doc_->readOnly) notes.push_back({t.overdue, str::kReadOnly});
    if (doc_->deleted) notes.push_back({t.overdue, str::kDeleted});
    else if (!doc_->path.empty() && !doc_->stamp.exists) notes.push_back({t.muted, str::kNewFile});
    // One file: its name. More: tabs, with the notes on their right.
    if (docs_.size() == 1) {
        tabs_.clear();
        write(boldFont_, t.text, displayName());
    } else {
        int total = 0;
        for (const auto& note : notes) total += width(note.second) + px(14);
        RECT area{px(8), 0, std::max(r.right - total, std::min<LONG>(r.right, px(160))), px(kHeader)};
        drawTabs(dc, area);
        emptyBar_ = {tabs_[firstTab_].box.left, 0, area.right, px(kHeader)};
        for (const Tab& tab : tabs_) emptyBar_.left = std::max(emptyBar_.left, tab.box.right);
        r.left = area.right + px(14);
    }
    for (const auto& note : notes) write(font_, note.first, note.second);
    if (docs_.size() == 1) emptyBar_ = {r.left, 0, r.right, px(kHeader)};

    if (finding_) {
        const int fieldWidth = std::min(px(300), std::max(px(60), int(c.right) - px(150)));
        const int y = px(kHeader) + (px(kFindBar) - px(28)) / 2;
        const bool focus = GetFocus() == findEdit_;
        roundBox(dc, {px(14), y, px(14) + fieldWidth, y + px(28)}, px(kRadius), std::max(1, px(1)), t.card, t.card,
                 noMatches_ ? t.overdue : focus ? t.accent : t.line);
        r = {px(14) + fieldWidth + px(6) + px(34) * 3 + px(8), px(kHeader), c.right - px(8), bars};
        if (noMatches_) write(font_, t.overdue, str::kNoMatches);
    }
    BitBlt(target, 0, 0, c.right, bars, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldFont);
    SelectObject(dc, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(dc);

    fill(target, {0, bars, c.right, bars + px(kTopSpace)}, t.bg);
    if (settings_.preview) {
        const RECT d = dividerRect();
        fill(target, d, t.bg);
        const int middle = (d.left + d.right) / 2;
        fill(target, {middle, d.top, middle + std::max(1, px(1)), d.bottom}, t.line);
    }
    EndPaint(window_, &ps);
}

void App::drawTabs(HDC dc, RECT area) {
    const Theme& t = *theme_;
    const int count = int(docs_.size()), gap = px(4), room = area.right - area.left;
    std::vector<int> widths;
    int total = 0;
    SelectObject(dc, font_);
    for (const auto& d : docs_) {
        const std::wstring name = tabName(*d);
        SIZE size;
        GetTextExtentPoint32W(dc, name.c_str(), int(name.size()), &size);
        widths.push_back(std::min(int(size.cx) + px(42), px(220)));
        total += widths.back() + gap;
    }
    const size_t active = size_t(std::find_if(docs_.begin(), docs_.end(), [&](const auto& d) { return d.get() == doc_; }) - docs_.begin());
    size_t shown = docs_.size();
    if (total > room) {
        // Make them equal, and when that is too narrow show only the ones around the active tab.
        const int narrow = std::max(1, room / px(90));
        shown = size_t(std::min(count, narrow));
        std::fill(widths.begin(), widths.end(), std::min(room / int(shown), room) - gap);
    }
    firstTab_ = std::min(firstTab_, docs_.size() - shown);
    if (active < firstTab_) firstTab_ = active;
    if (active >= firstTab_ + shown) firstTab_ = active - shown + 1;
    tabs_.assign(docs_.size(), {});
    int x = area.left;
    const int top = (area.bottom - px(28)) / 2;
    for (size_t i = firstTab_; i < firstTab_ + shown; ++i) {
        const Document& d = *docs_[i];
        const bool on = i == active, hot = int(i) == hoveredTab_;
        Tab& tab = tabs_[i];
        tab.box = {x, top, x + widths[i], top + px(28)};
        tab.close = {tab.box.right - px(26), top + px(4), tab.box.right - px(6), top + px(24)};
        x = tab.box.right + gap;
        const uint32_t inside = on ? t.bg : hot ? t.raised : t.card;
        roundBox(dc, tab.box, px(kRadius), std::max(1, px(1)), t.card, inside, on ? t.line : inside);
        RECT r{tab.box.left + px(12), tab.box.top, tab.close.left - px(2), tab.box.bottom};
        SelectObject(dc, font_);
        SetTextColor(dc, platform::rgb(on ? t.text : t.muted));
        const std::wstring name = tabName(d);
        DrawTextW(dc, name.c_str(), int(name.size()), &r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
        r = tab.close;
        if (d.dirty() && !hot) {
            const int dot = px(8), dx = (r.left + r.right - dot) / 2, dy = (r.top + r.bottom - dot) / 2;
            roundBox(dc, {dx, dy, dx + dot, dy + dot}, dot / 2, 0, inside, t.accent, t.accent);
        } else if (on || hot) {
            if (hot && hoveredClose_) roundBox(dc, r, px(6), 0, inside, t.accentLine, t.accentLine);
            SelectObject(dc, smallIconFont_);
            SetTextColor(dc, platform::rgb(hot && hoveredClose_ ? t.text : t.muted));
            DrawTextW(dc, L"\uE711", 1, &r, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
        }
    }
}

int App::tabAt(POINT p, bool* onClose) const {
    for (size_t i = 0; i < tabs_.size(); ++i) {
        if (!PtInRect(&tabs_[i].box, p)) continue;
        if (onClose) *onClose = PtInRect(&tabs_[i].close, p);
        return int(i);
    }
    return -1;
}

void App::hoverTab(int tab) {
    POINT p;
    GetCursorPos(&p);
    ScreenToClient(window_, &p);
    const bool close = tab >= 0 && size_t(tab) < tabs_.size() && PtInRect(&tabs_[size_t(tab)].close, p);
    if (tab == hoveredTab_ && close == hoveredClose_) return;
    hoveredTab_ = tab;
    hoveredClose_ = close;
    updateHeader();
}

void App::drawButton(const DRAWITEMSTRUCT& d) {
    const Theme& t = *theme_;
    const bool on = d.hwndItem == previewButton_ && settings_.preview;
    const bool hot = d.hwndItem == hovered_ || (d.itemState & ODS_SELECTED);
    const bool focus = GetFocus() == d.hwndItem;
    const uint32_t inside = on ? t.accent : hot ? t.raised : t.card;
    const uint32_t edge = focus ? (on ? t.text : t.accent) : on ? t.accent : d.hwndItem == previewButton_ ? t.line : inside;
    roundBox(d.hDC, d.rcItem, px(kRadius), std::max(1, px(focus ? 2 : 1)), t.card, inside, edge);
    const wchar_t* label = d.hwndItem == previewButton_  ? str::kPreviewButton
                           : d.hwndItem == menuButton_   ? L"\uE700"
                           : d.hwndItem == findPrevious_ ? L"\uE70E"
                           : d.hwndItem == findNext_     ? L"\uE70D"
                                                         : L"\uE711";
    HGDIOBJ old = SelectObject(d.hDC, d.hwndItem == previewButton_ ? font_ : iconFont_);
    SetBkMode(d.hDC, TRANSPARENT);
    SetTextColor(d.hDC, platform::rgb(on ? t.onAccent : t.text));
    RECT r = d.rcItem;
    DrawTextW(d.hDC, label, -1, &r, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
    SelectObject(d.hDC, old);
}

void App::applyTheme() {
    dark_ = settings_.theme == "dark" || (settings_.theme == "system" && platform::systemIsDark());
    theme_ = dark_ ? &kDark : &kLight;
    if (background_) DeleteObject(background_);
    if (card_) DeleteObject(card_);
    background_ = CreateSolidBrush(platform::rgb(theme_->bg));
    card_ = CreateSolidBrush(platform::rgb(theme_->card));
    platform::setAppDark(dark_);
    platform::themeWindow(window_, dark_, *theme_);
    themeEditor();
    if (preview_) preview_->setTheme(dark_);
    RedrawWindow(window_, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

void App::updateTitle() {
    const std::wstring title = (doc_->dirty() ? L"\u25CF " : L"") + displayName() + L" \u2013 " APP_NAME_W;
    SetWindowTextW(window_, title.c_str());
    updateHeader();
}

void App::updateHeader() {
    RECT r;
    GetClientRect(window_, &r);
    r.bottom = px(kHeader) + (finding_ ? px(kFindBar) : 0);
    InvalidateRect(window_, &r, FALSE);
}

void App::ensurePreview() {
    if (!settings_.preview) return;
    if (!preview_) {
        Preview::Host host;
        host.toggle = [this](size_t mark, uint64_t revision) {
            // Positions belong to the text the page was made from.
            if (revision != doc_->revision) return;
            for (const md::Task& t : tasks())
                if (t.mark == mark) return toggle({mark});
        };
        host.key = [this](UINT key) { return handleKey(key); };
        host.leave = [this] { SetFocus(editor_); };
        host.failed = [this](const wchar_t* message) {
            paneMessage_ = message;
            InvalidateRect(pane_, nullptr, TRUE);
        };
        preview_ = std::make_unique<Preview>(pane_, std::move(host));
        preview_->setTheme(dark_);
        preview_->setZoom(std::max(0.4, 1.0 + settings_.zoom / 11.0));
    }
    preview_->show(text(), doc_->revision, doc_->text, doc_->path.empty() ? std::wstring() : folderOf(doc_->path));
    preview_->create();
    preview_->setVisible(true);
}

void App::togglePreview() {
    if (settings_.preview && preview_ && (GetFocus() == pane_ || IsChild(pane_, GetFocus()))) SetFocus(editor_);
    settings_.preview = !settings_.preview;
    layout();
    InvalidateRect(previewButton_, nullptr, FALSE);
    if (settings_.preview) ensurePreview();
    else if (preview_) preview_->setVisible(false);
}

void App::openFind() {
    finding_ = true;
    layout();
    const sptr_t from = sci(SCI_GETSELECTIONSTART), to = sci(SCI_GETSELECTIONEND);
    if (to > from && to - from < 200) {
        const std::string selected(text().substr(size_t(from), size_t(to - from)));
        if (selected.find_first_of("\r\n") == selected.npos) SetWindowTextW(findEdit_, toWide(selected).c_str());
    }
    SetFocus(findEdit_);
    SendMessageW(findEdit_, EM_SETSEL, 0, -1);
}

void App::closeFind() {
    finding_ = noMatches_ = false;
    SetFocus(editor_);
    layout();
}

void App::find(bool forward, bool fromStart) {
    wchar_t wide[1024];
    const int n = GetWindowTextW(findEdit_, wide, 1024);
    const std::string needle = toUtf8({wide, size_t(n)});
    noMatches_ = false;
    if (!needle.empty()) {
        const sptr_t length = sci(SCI_GETLENGTH);
        const sptr_t start = forward && !fromStart ? sci(SCI_GETSELECTIONEND) : sci(SCI_GETSELECTIONSTART);
        sci(SCI_SETSEARCHFLAGS, SCFIND_NONE);
        const auto search = [&](sptr_t a, sptr_t b) {
            sci(SCI_SETTARGETRANGE, uptr_t(a), b);
            return sci(SCI_SEARCHINTARGET, needle.size(), reinterpret_cast<sptr_t>(needle.data()));
        };
        sptr_t found = search(start, forward ? length : 0);
        if (found < 0) found = search(forward ? 0 : length, forward ? length : 0);
        if (found >= 0) {
            sci(SCI_SETSEL, uptr_t(sci(SCI_GETTARGETSTART)), sci(SCI_GETTARGETEND));
            sci(SCI_SCROLLCARET);
        }
        noMatches_ = found < 0;
    }
    updateHeader();
}

// Editor, find bar, header buttons, preview, and round again.
void App::moveFocus(bool back) {
    std::vector<HWND> order{editor_};
    if (finding_) order.insert(order.end(), {findEdit_, findPrevious_, findNext_, findClose_});
    order.insert(order.end(), {previewButton_, menuButton_});
    if (settings_.preview) order.push_back(pane_);
    HWND now = GetFocus();
    if (now == pane_ || IsChild(pane_, now)) now = pane_;
    auto it = std::find(order.begin(), order.end(), now);
    size_t i = it == order.end() ? 0 : size_t(it - order.begin());
    i = (i + (back ? order.size() - 1 : 1)) % order.size();
    if (order[i] == pane_ && preview_) preview_->focus();
    else SetFocus(order[i]);
}

bool App::handleKey(UINT key) {
    const bool ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0, alt = GetKeyState(VK_MENU) < 0;
    const HWND focus = GetFocus();
    // Commands are posted: a key can come from inside a preview event, where dialogs are not allowed.
    const auto post = [&](int id) { PostMessageW(window_, WM_COMMAND, WPARAM(id), 0); return true; };
    if (ctrl && alt) {
        if (!settings_.preview || (key != VK_LEFT && key != VK_RIGHT)) return false;  // AltGr types characters
        split_ = std::clamp(split_ + (key == VK_LEFT ? -0.05 : 0.05), 0.15, 0.85);
        layout();
        return true;
    }
    if (alt) return false;
    if (ctrl) {
        switch (key) {
        case 'N': return !shift && post(kCmdNew);
        case 'O': return !shift && post(kCmdOpen);
        case 'S': return post(shift ? kCmdSaveAs : kCmdSave);
        case 'W': return !shift && post(kCmdCloseTab);
        case VK_F4: return post(kCmdCloseTab);
        case VK_TAB: return post(shift ? kCmdPreviousTab : kCmdNextTab);
        case VK_PRIOR: return !shift && post(kCmdPreviousTab);
        case VK_NEXT: return !shift && post(kCmdNextTab);
        case 'F': return !shift && post(kCmdFind);
        case 'V': return shift && post(kCmdPreview);
        case VK_RETURN:
            if (focus != editor_) return false;
            toggleSelection();
            return true;
        }
        return false;
    }
    switch (key) {
    case VK_F3: return post(shift ? kCmdFindPrevious : kCmdFindNext);
    case VK_F6: moveFocus(shift); return true;
    case VK_F10: return !shift && post(kCmdMenu);
    case VK_TAB:
        if (focus == editor_ || focus == pane_ || IsChild(pane_, focus)) return false;
        moveFocus(shift);
        return true;
    case VK_RETURN:
        if (focus == findEdit_) return post(shift ? kCmdFindPrevious : kCmdFindNext);
        if (focus == editor_ || GetParent(focus) != window_) return false;
        return post(GetDlgCtrlID(focus));
    case VK_ESCAPE:
        if (finding_) return post(kCmdFindClose);
        if (focus == editor_) return false;
        SetFocus(editor_);
        return true;
    }
    return false;
}

void App::showMenu() {
    const bool registered = !registration::registeredExe(HKEY_CURRENT_USER).empty();
    HMENU theme = CreatePopupMenu(), recent = CreatePopupMenu(), menu = CreatePopupMenu();
    const auto add = [](HMENU m, int id, const wchar_t* text, bool on = false, bool enabled = true) {
        AppendMenuW(m, MF_STRING | (on ? MF_CHECKED : 0u) | (enabled ? 0u : MF_GRAYED), UINT_PTR(id), text);
    };
    const auto separator = [&] { AppendMenuW(menu, MF_SEPARATOR, 0, nullptr); };
    add(theme, kCmdThemeSystem, str::kThemeSystem);
    add(theme, kCmdThemeLight, str::kThemeLight);
    add(theme, kCmdThemeDark, str::kThemeDark);
    CheckMenuRadioItem(theme, kCmdThemeSystem, kCmdThemeDark,
                       UINT(settings_.theme == "dark" ? kCmdThemeDark : settings_.theme == "light" ? kCmdThemeLight : kCmdThemeSystem), MF_BYCOMMAND);
    add(menu, kCmdNew, str::kNew);
    add(menu, kCmdOpen, str::kOpen);
    recentShown_.clear();
    for (const std::string& p : splitPaths(settings_.recent)) {
        if (recentShown_.size() == kCmdRecentClear - kCmdRecent) break;
        recentShown_.push_back(toWide(p));
        add(recent, kCmdRecent + int(recentShown_.size()) - 1, recentLabel(recentShown_.size(), recentShown_.back()).c_str());
    }
    AppendMenuW(recent, MF_SEPARATOR, 0, nullptr);
    add(recent, kCmdRecentClear, str::kRecentClear);
    AppendMenuW(menu, MF_POPUP | (recentShown_.empty() ? MF_GRAYED : 0u), reinterpret_cast<UINT_PTR>(recent), str::kRecent);
    add(menu, kCmdSave, str::kSave);
    add(menu, kCmdSaveAs, str::kSaveAs);
    add(menu, kCmdExport, str::kExport);
    add(menu, kCmdCloseTab, str::kCloseTab);
    separator();
    add(menu, kCmdFind, str::kFind);
    separator();
    add(menu, kCmdPreview, str::kPreview, settings_.preview);
    add(menu, kCmdWrap, str::kWrap, settings_.wrap);
    add(menu, kCmdLineNumbers, str::kLineNumbers, settings_.lineNumbers);
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(theme), str::kTheme);
    separator();
    add(menu, kCmdRegister, str::kRegister);
    add(menu, kCmdUnregister, str::kUnregister, false, registered);
    separator();
    if (*str::kCoffeeUrl) add(menu, kCmdSupport, str::kSupport);
    add(menu, kCmdAbout, str::kAbout);
    RECT r;
    GetWindowRect(menuButton_, &r);
    TPMPARAMS avoid{sizeof avoid, r};
    TrackPopupMenuEx(menu, TPM_RIGHTALIGN | TPM_TOPALIGN | TPM_VERTICAL, r.right, r.bottom + px(4), window_, &avoid);
    DestroyMenu(menu);
}

void App::command(int id) {
    if (id >= kCmdRecent && id < kCmdRecentClear) {
        const size_t i = size_t(id - kCmdRecent);
        if (i < recentShown_.size()) openRecent(std::wstring(recentShown_[i]));
        return;
    }
    switch (id) {
    case kCmdNew: newTab(); break;
    case kCmdCloseTab: closeTab(doc_); break;
    case kCmdNextTab: stepTab(1); break;
    case kCmdPreviousTab: stepTab(-1); break;
    case kCmdOpen: {
        const auto paths = platform::openDialog(window_, startFolder(), {{str::kFilterMarkdown, L"*.md;*.markdown"}, {str::kFilterText, L"*.txt"}, {str::kFilterAll, L"*.*"}});
        for (const std::wstring& p : paths) openFile(p);
        break;
    }
    case kCmdRecentClear: settings_.recent.clear(); break;
    case kCmdSave: save(); break;
    case kCmdSaveAs: saveAs(); break;
    case kCmdExport: exportDialog(); break;
    case kCmdFind: openFind(); break;
    case kCmdFindPrevious:
    case kCmdFindNext:
        if (!finding_ && !GetWindowTextLengthW(findEdit_)) openFind();
        else find(id == kCmdFindNext);
        break;
    case kCmdFindClose: closeFind(); break;
    case kCmdPreview: togglePreview(); break;
    case kCmdWrap:
        settings_.wrap = !settings_.wrap;
        applyEditorSettings();
        break;
    case kCmdLineNumbers:
        settings_.lineNumbers = !settings_.lineNumbers;
        applyEditorSettings();
        break;
    case kCmdThemeSystem:
    case kCmdThemeLight:
    case kCmdThemeDark:
        settings_.theme = id == kCmdThemeDark ? "dark" : id == kCmdThemeLight ? "light" : "system";
        applyTheme();
        break;
    case kCmdMenu: showMenu(); break;
    case kCmdRegister:
        if (registration::install(HKEY_CURRENT_USER, platform::exePath())) {
            SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
            platform::tell(window_, str::kRegistered);
            platform::openDefaultAppsSettings();
        } else {
            platform::tell(window_, str::kRegisterFailed);
        }
        break;
    case kCmdAbout: platform::tellWithLinks(window_, str::kAboutTitle, str::kAboutDetail, {{str::kSupport, str::kCoffeeUrl}}); break;
    case kCmdSupport: platform::openLink(str::kCoffeeUrl); break;
    case kCmdUnregister:
        if (registration::uninstall(HKEY_CURRENT_USER)) {
            SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
            platform::tell(window_, str::kUnregistered);
        }
        break;
    }
}

void App::offerRegistrationUpdate() {
    const std::wstring old = registration::registeredExe(HKEY_CURRENT_USER), now = platform::exePath();
    if (old.empty() || !_wcsicmp(old.c_str(), now.c_str()) || GetFileAttributesW(old.c_str()) != INVALID_FILE_ATTRIBUTES) return;
    if (platform::ask(window_, str::kMovedQuestion, now, {str::kUpdateButton}) == 0 && registration::install(HKEY_CURRENT_USER, now))
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}

void App::rememberSize() {
    WINDOWPLACEMENT p{sizeof p};
    if (!GetWindowPlacement(window_, &p)) return;
    settings_.width = MulDiv(p.rcNormalPosition.right - p.rcNormalPosition.left, 96, int(dpi_));
    settings_.height = MulDiv(p.rcNormalPosition.bottom - p.rcNormalPosition.top, 96, int(dpi_));
    settings_.maximized = IsZoomed(window_) || (IsIconic(window_) && (p.flags & WPF_RESTORETOMAXIMIZED));
}

LRESULT CALLBACK App::windowProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCCREATE) {
        App* app = static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        app->window_ = h;
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    }
    App* app = reinterpret_cast<App*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    return app && app->menuButton_ ? app->message(m, w, l) : DefWindowProcW(h, m, w, l);
}

LRESULT App::message(UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_NOTIFY:
        if (reinterpret_cast<NMHDR*>(l)->hwndFrom == editor_) notified(*reinterpret_cast<SCNotification*>(l));
        return 0;
    case WM_COMMAND:
        if (reinterpret_cast<HWND>(l) == editor_) return 0;
        if (LOWORD(w) == kCmdFindEdit) {
            if (HIWORD(w) == EN_CHANGE && finding_) find(true, true);
            return 0;
        }
        if (l && HIWORD(w) != BN_CLICKED && HIWORD(w) != BN_DOUBLECLICKED) return 0;
        if (blocked()) return 0;  // for example a second "close tab" while the first one asks
        command(LOWORD(w));
        return 0;
    case WM_DRAWITEM: drawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(l)); return TRUE;
    case WM_CTLCOLOREDIT: {
        HDC dc = reinterpret_cast<HDC>(w);
        SetTextColor(dc, platform::rgb(theme_->text));
        SetBkColor(dc, platform::rgb(theme_->card));
        return reinterpret_cast<LRESULT>(card_);
    }
    case WM_CTLCOLORBTN: return reinterpret_cast<LRESULT>(card_);
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: paint(); return 0;
    case WM_SIZE: layout(); return 0;
    case WM_MOVE: if (preview_) preview_->moved(); return 0;
    case WM_GETMINMAXINFO: reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize = {px(360), px(240)}; return 0;
    case WM_DPICHANGED: {
        dpi_ = HIWORD(w);
        makeFonts();
        const RECT& r = *reinterpret_cast<RECT*>(l);
        SetWindowPos(window_, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
        applyEditorSettings();
        layout();
        return 0;
    }
    case WM_SETTINGCHANGE:
        if (l && !wcscmp(reinterpret_cast<const wchar_t*>(l), L"ImmersiveColorSet") && settings_.theme == "system" && platform::systemIsDark() != dark_) applyTheme();
        break;
    case WM_SETCURSOR:
        if (reinterpret_cast<HWND>(w) == window_ && LOWORD(l) == HTCLIENT && settings_.preview) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(window_, &p);
            const RECT d = dividerRect();
            if (PtInRect(&d, p)) {
                SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
                return TRUE;
            }
        }
        break;
    case WM_COPYDATA: {
        const auto& data = *reinterpret_cast<COPYDATASTRUCT*>(l);
        if (data.dwData != kCopyOpenFiles) return FALSE;
        const std::wstring_view list(static_cast<const wchar_t*>(data.lpData), data.cbData / sizeof(wchar_t));
        for (size_t at = 0, end; (end = list.find(L'\0', at)) != list.npos; at = end + 1) pending_.emplace_back(list.substr(at, end - at));
        SetTimer(window_, kTimerPending, 1, nullptr);  // answer first, so the sender can finish
        return TRUE;
    }
    case WM_MBUTTONUP: {
        const int tab = tabAt({GET_X_LPARAM(l), GET_Y_LPARAM(l)});
        if (tab >= 0) closeTab(docs_[size_t(tab)].get());
        return 0;
    }
    case WM_MOUSELEAVE: hoverTab(-1); return 0;
    case WM_MOUSEACTIVATE: {  // also comes from the controls
        POINT p;
        GetCursorPos(&p);
        activating_ = WindowFromPoint(p) == window_;
        break;
    }
    case WM_LBUTTONDOWN: {
        const POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        // A click that only brings the window to the front makes no new file.
        pressedBar_ = PtInRect(&emptyBar_, p) && !activating_;
        activating_ = false;
        bool onClose = false;
        const int tab = tabAt(p, &onClose);
        pressedClose_ = onClose ? tab : -1;
        if (tab >= 0 && !onClose) {
            activate(docs_[size_t(tab)].get());
            SetFocus(editor_);
        }
        const RECT d = dividerRect();
        if (settings_.preview && PtInRect(&d, p)) {
            dragging_ = true;
            SetCapture(window_);
        }
        return 0;
    }
    case WM_MOUSEMOVE:
        if (dragging_) {
            RECT c;
            GetClientRect(window_, &c);
            split_ = std::clamp(double(GET_X_LPARAM(l)) / std::max(1L, c.right), 0.15, 0.85);
            layout();
            UpdateWindow(window_);
        } else {
            const int tab = tabAt({GET_X_LPARAM(l), GET_Y_LPARAM(l)});
            if (tab >= 0) {
                TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, window_, 0};
                TrackMouseEvent(&track);
            }
            hoverTab(tab);
        }
        return 0;
    case WM_LBUTTONUP: {
        if (dragging_) ReleaseCapture();
        bool onClose = false;
        const POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        const int tab = tabAt(p, &onClose), pressed = pressedClose_;
        const bool bar = pressedBar_ && PtInRect(&emptyBar_, p);
        pressedClose_ = -1;
        pressedBar_ = false;
        // An empty new file that is already shown is enough, for example after a double-click.
        if (bar && (!doc_->path.empty() || sci(SCI_GETLENGTH))) SendMessageW(window_, WM_COMMAND, kCmdNew, 0);
        if (onClose && tab == pressed) closeTab(docs_[size_t(tab)].get());
        return 0;
    }
    case WM_CAPTURECHANGED: dragging_ = false; return 0;
    case WM_SETFOCUS: SetFocus(lastFocus_ && IsWindowVisible(lastFocus_) ? lastFocus_ : editor_); return 0;
    case WM_ACTIVATE:
        if (LOWORD(w) != WA_INACTIVE) SetTimer(window_, kTimerDisk, 50, nullptr);
        break;
    case WM_SYSCOMMAND:
        if ((w & 0xFFF0) == SC_KEYMENU && l == 0) return PostMessageW(window_, WM_COMMAND, kCmdMenu, 0), 0;
        break;
    case WM_DROPFILES: {
        HDROP drop = reinterpret_cast<HDROP>(w);
        const UINT count = droppedFiles(drop);
        if (!count) return 0;
        std::vector<std::wstring> files;
        for (UINT i = 0; i < count; ++i) {
            std::wstring path(DragQueryFileW(drop, i, nullptr, 0) + 1, L'\0');
            path.resize(DragQueryFileW(drop, i, path.data(), UINT(path.size())));
            files.push_back(path);
        }
        DragFinish(drop);
        pending_.insert(pending_.end(), files.begin(), files.end());
        openPending();
        return 0;
    }
    case WM_TIMER:
        if (w == kTimerEdit) afterEdit();
        if (w == kTimerDisk) {
            KillTimer(window_, kTimerDisk);
            checkDisk();
        }
        if (w == kTimerPending) {
            KillTimer(window_, kTimerPending);
            openPending();
        }
        if (w == kTimerRegistration) {
            if (blocked()) return 0;  // tries again after the next 1.5 seconds
            KillTimer(window_, kTimerRegistration);
            offerRegistrationUpdate();
        }
        return 0;
    case kMsgStarted:
        warnIfDamaged();
        ensurePreview();
        SetTimer(window_, kTimerRegistration, 1500, nullptr);
        return 0;
    case kMsgFileChanged:
        watch();
        SetTimer(window_, kTimerDisk, 150, nullptr);
        return 0;
    case WM_QUERYENDSESSION: return !blocked() && confirmCloseAll();
    case WM_ENDSESSION:  // Windows ends the process after this, without WM_DESTROY
        if (w) {
            rememberSize();
            rememberSession();
            platform::saveSettings(savedSettings_, settings_);
        }
        return 0;
    case WM_CLOSE:
        if (blocked() || !confirmCloseAll()) return 0;
        DestroyWindow(window_);
        return 0;
    case WM_DESTROY:
        rememberSize();
        rememberSession();
        platform::saveSettings(savedSettings_, settings_);
        doc_->path.clear();
        watch();
        RemovePropW(window_, kInstanceProperty);
        preview_.reset();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window_, m, w, l);
}

LRESULT CALLBACK App::controlProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
    App& app = *reinterpret_cast<App*>(data);
    switch (m) {
    case WM_MOUSEMOVE:
        if (app.hovered_ != h) {
            app.hovered_ = h;
            TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0};
            TrackMouseEvent(&t);
            InvalidateRect(h, nullptr, FALSE);
        }
        break;
    case WM_MOUSELEAVE:
        if (app.hovered_ == h) app.hovered_ = nullptr;
        InvalidateRect(h, nullptr, FALSE);
        break;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        if (m == WM_SETFOCUS) app.lastFocus_ = h;
        InvalidateRect(h, nullptr, FALSE);
        app.updateHeader();
        break;
    case WM_CHAR:
        if (h == app.findEdit_ && (w == L'\r' || w == L'\n' || w == L'\t' || w == 27)) return 0;  // no beep
        break;
    }
    return DefSubclassProc(h, m, w, l);
}

LRESULT CALLBACK App::paneProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
    App& app = *reinterpret_cast<App*>(data);
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT r;
        GetClientRect(h, &r);
        FillRect(dc, &r, app.background_);
        if (!app.paneMessage_.empty()) {
            InflateRect(&r, -app.px(24), -app.px(24));
            HGDIOBJ old = SelectObject(dc, app.font_);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, platform::rgb(app.theme_->muted));
            DrawTextW(dc, app.paneMessage_.c_str(), -1, &r, DT_WORDBREAK | DT_NOPREFIX);
            SelectObject(dc, old);
        }
        EndPaint(h, &ps);
        return 0;
    }
    return DefSubclassProc(h, m, w, l);
}
