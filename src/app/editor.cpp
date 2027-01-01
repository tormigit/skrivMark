#include <windows.h>

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>

#include "app.h"
#include "ids.h"
// Lexilla
#include "ILexer.h"
#include "LexerModule.h"
#include "SciLexer.h"

extern const Lexilla::LexerModule lmMarkdown;

namespace {
constexpr int kIndicatorBox = INDICATOR_CONTAINER;
constexpr int kIndicatorDone = INDICATOR_CONTAINER + 1;

int CALLBACK fontFound(const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM found) {
    *reinterpret_cast<bool*>(found) = true;
    return 0;
}

bool hasFont(const wchar_t* name) {
    LOGFONTW f{};
    f.lfCharSet = DEFAULT_CHARSET;
    wcscpy_s(f.lfFaceName, name);
    bool found = false;
    HDC dc = GetDC(nullptr);
    EnumFontFamiliesExW(dc, &f, fontFound, reinterpret_cast<LPARAM>(&found), 0);
    ReleaseDC(nullptr, dc);
    return found;
}
}  // namespace

void App::createEditor(HINSTANCE instance) {
    Scintilla_RegisterClasses(instance);
    editor_ = CreateWindowExW(0, L"Scintilla", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 0, 0, window_, nullptr, instance, nullptr);
    direct_ = reinterpret_cast<SciFnDirect>(SendMessageW(editor_, SCI_GETDIRECTFUNCTION, 0, 0));
    directPointer_ = SendMessageW(editor_, SCI_GETDIRECTPOINTER, 0, 0);
    SetWindowSubclass(editor_, editorProc, 0, reinterpret_cast<DWORD_PTR>(this));
    // Files dropped on the editor are opened, so Scintilla must not take the drop.
    RevokeDragDrop(editor_);
    DragAcceptFiles(editor_, TRUE);
    sci(SCI_SETDRAGDROPENABLED, 0);

    sci(SCI_SETTECHNOLOGY, SC_TECHNOLOGY_DIRECTWRITEDC);
    sci(SCI_SETMODEVENTMASK, SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT);
    sci(SCI_SETIDLESTYLING, SC_IDLESTYLING_TOVISIBLE);
    sci(SCI_SETLAYOUTCACHE, SC_CACHE_PAGE);
    sci(SCI_SETPASTECONVERTENDINGS, 1);
    sci(SCI_SETSCROLLWIDTH, 1);
    sci(SCI_SETSCROLLWIDTHTRACKING, 1);
    sci(SCI_SETENDATLASTLINE, 1);
    sci(SCI_SETWRAPINDENTMODE, SC_WRAPINDENT_SAME);
    sci(SCI_SETMULTIPLESELECTION, 0);
    sci(SCI_SETMOUSESELECTIONRECTANGULARSWITCH, 0);
    sci(SCI_SETMARGINWIDTHN, 1, 0);
    sci(SCI_USEPOPUP, SC_POPUP_NEVER);
    sci(SCI_SETCARETWIDTH, 2);
    // Only the documented shortcuts exist. The rest of Scintilla's would change text by surprise.
    for (int key = 'A'; key <= 'Z'; ++key) {
        if (!strchr("ACVXYZ", key)) sci(SCI_ASSIGNCMDKEY, uptr_t(key | SCMOD_CTRL << 16), SCI_NULL);
        sci(SCI_ASSIGNCMDKEY, uptr_t(key | (SCMOD_CTRL | SCMOD_SHIFT) << 16), SCI_NULL);
    }
    for (char key : {'[', ']', '/', '\\'})
        for (int mod : {SCMOD_CTRL, SCMOD_CTRL | SCMOD_SHIFT}) sci(SCI_ASSIGNCMDKEY, uptr_t(key | mod << 16), SCI_NULL);
    sci(SCI_ASSIGNCMDKEY, uptr_t(SCK_RETURN | SCMOD_SHIFT << 16), SCI_NEWLINE);
    for (int indicator : {kIndicatorBox, kIndicatorDone}) sci(SCI_INDICSETSTYLE, uptr_t(indicator), INDIC_TEXTFORE);
}

// Creates an empty document and shows it.
Document* App::addDocument() {
    docs_.push_back(std::make_unique<Document>());
    Document* doc = docs_.back().get();
    doc->text = sci(SCI_CREATEDOCUMENT, 0, SC_DOCUMENTOPTION_DEFAULT);
    doc->revision = ++lastRevision_;
    if (doc_) saveView();
    doc_ = doc;
    loading_ = true;
    sci(SCI_SETDOCPOINTER, 0, doc->text);
    // These belong to the document, not to the window.
    sci(SCI_SETCODEPAGE, SC_CP_UTF8);
    sci(SCI_SETILEXER, 0, reinterpret_cast<sptr_t>(lmMarkdown.Create()));
    sci(SCI_SETPROPERTY, reinterpret_cast<uptr_t>("lexer.markdown.header.eolfill"), reinterpret_cast<sptr_t>("1"));
    sci(SCI_SETTABWIDTH, 4);
    sci(SCI_SETINDENT, 2);
    sci(SCI_SETTABINDENTS, 1);
    loading_ = false;
    setText({});
    return doc;
}

void App::saveView() {
    doc_->anchor = sci(SCI_GETANCHOR);
    doc_->caret = sci(SCI_GETCURRENTPOS);
    doc_->topLine = sci(SCI_DOCLINEFROMVISIBLE, uptr_t(sci(SCI_GETFIRSTVISIBLELINE)));
    doc_->xOffset = sci(SCI_GETXOFFSET);
}

void App::restoreView() {
    sci(SCI_SETSELECTION, uptr_t(doc_->caret), doc_->anchor);
    sci(SCI_SETFIRSTVISIBLELINE, uptr_t(sci(SCI_VISIBLEFROMDOCLINE, uptr_t(doc_->topLine))));
    sci(SCI_SETXOFFSET, uptr_t(doc_->xOffset));
}

void App::themeEditor() {
    const Theme& t = *theme_;
    const auto c = [](uint32_t v) { return sptr_t(platform::rgb(v)); };
    static const char* font = hasFont(L"Cascadia Mono") ? "Cascadia Mono" : "Consolas";
    sci(SCI_STYLESETFONT, STYLE_DEFAULT, reinterpret_cast<sptr_t>(font));
    sci(SCI_STYLESETSIZE, STYLE_DEFAULT, 11);
    sci(SCI_STYLESETFORE, STYLE_DEFAULT, c(t.text));
    sci(SCI_STYLESETBACK, STYLE_DEFAULT, c(t.bg));
    sci(SCI_STYLECLEARALL);
    sci(SCI_STYLESETBACK, STYLE_LINENUMBER, c(t.bg));  // not included in "all"
    const auto fore = [&](std::initializer_list<int> styles, uint32_t colour) {
        for (int s : styles) sci(SCI_STYLESETFORE, uptr_t(s), c(colour));
    };
    fore({SCE_MARKDOWN_HEADER1, SCE_MARKDOWN_HEADER2, SCE_MARKDOWN_HEADER3, SCE_MARKDOWN_HEADER4, SCE_MARKDOWN_HEADER5, SCE_MARKDOWN_HEADER6}, t.accent);
    for (int s = SCE_MARKDOWN_HEADER1; s <= SCE_MARKDOWN_HEADER6; ++s) sci(SCI_STYLESETBOLD, uptr_t(s), 1);
    fore({SCE_MARKDOWN_ULIST_ITEM, SCE_MARKDOWN_OLIST_ITEM, SCE_MARKDOWN_BLOCKQUOTE, SCE_MARKDOWN_HRULE, SCE_MARKDOWN_STRIKEOUT,
          SCE_MARKDOWN_FRONT_MARK, SCE_MARKDOWN_FRONT, SCE_MARKDOWN_FRONT_KEY, STYLE_LINENUMBER}, t.muted);
    fore({SCE_MARKDOWN_LINK}, t.blue);
    fore({SCE_MARKDOWN_CODE, SCE_MARKDOWN_CODE2, SCE_MARKDOWN_CODEBK}, t.terracotta);
    sci(SCI_STYLESETBOLD, SCE_MARKDOWN_STRONG1, 1);
    sci(SCI_STYLESETBOLD, SCE_MARKDOWN_STRONG2, 1);
    sci(SCI_STYLESETITALIC, SCE_MARKDOWN_EM1, 1);
    sci(SCI_STYLESETITALIC, SCE_MARKDOWN_EM2, 1);
    sci(SCI_INDICSETFORE, kIndicatorBox, c(t.accent));
    sci(SCI_INDICSETFORE, kIndicatorDone, c(t.muted));
    const auto element = [&](int e, uint32_t colour) { sci(SCI_SETELEMENTCOLOUR, uptr_t(e), sptr_t(platform::rgb(colour)) | 0xFF000000); };
    for (int e : {SC_ELEMENT_SELECTION_TEXT, SC_ELEMENT_SELECTION_INACTIVE_TEXT}) element(e, t.text);
    for (int e : {SC_ELEMENT_SELECTION_BACK, SC_ELEMENT_SELECTION_INACTIVE_BACK}) element(e, t.accentLine);
    element(SC_ELEMENT_CARET, t.accent);
    platform::themeScrollbars(editor_, dark_);
    applyEditorSettings();
}

void App::applyEditorSettings() {
    sci(SCI_SETWRAPMODE, settings_.wrap ? SC_WRAP_WORD : SC_WRAP_NONE);
    sci(SCI_SETZOOM, uptr_t(settings_.zoom));
    int width = 0;
    if (settings_.lineNumbers) {
        const std::string digits(std::max<size_t>(std::to_string(sci(SCI_GETLINECOUNT)).size(), 3), '9');
        width = int(sci(SCI_TEXTWIDTH, STYLE_LINENUMBER, reinterpret_cast<sptr_t>(digits.c_str()))) + px(12);
    }
    if (sci(SCI_GETMARGINWIDTHN, 0) != width) sci(SCI_SETMARGINWIDTHN, 0, width);
    sci(SCI_SETMARGINLEFT, 0, px(18));
    sci(SCI_SETMARGINRIGHT, 0, px(14));
}

std::string_view App::text() const {
    const size_t n = size_t(sci(SCI_GETLENGTH));
    return {reinterpret_cast<const char*>(sci(SCI_GETCHARACTERPOINTER)), n};
}

const std::vector<md::Task>& App::tasks() {
    if (doc_->tasksRevision != doc_->revision) {
        doc_->tasks = md::findTasks(text());
        doc_->tasksRevision = doc_->revision;
    }
    return doc_->tasks;
}

void App::notified(const SCNotification& n) {
    switch (n.nmhdr.code) {
    case SCN_MODIFIED:
        doc_->revision = ++lastRevision_;
        if (loading_) break;
        // Large files wait longer, so that the work never falls between two key presses.
        SetTimer(window_, kTimerEdit, sci(SCI_GETLENGTH) > (1 << 20) ? 700 : 150, nullptr);
        if (n.linesAdded && settings_.lineNumbers) applyEditorSettings();
        break;
    case SCN_SAVEPOINTREACHED:
    case SCN_SAVEPOINTLEFT:
        doc_->modified = n.nmhdr.code == SCN_SAVEPOINTLEFT;
        if (!loading_) updateTitle();
        break;
    case SCN_UPDATEUI:
        if (n.updated & (SC_UPDATE_V_SCROLL | SC_UPDATE_H_SCROLL)) markTasks();
        break;
    case SCN_ZOOM:
        settings_.zoom = int(sci(SCI_GETZOOM));
        applyEditorSettings();
        if (preview_) preview_->setZoom(std::max(0.4, 1.0 + settings_.zoom / 11.0));
        break;
    }
}

void App::afterEdit() {
    KillTimer(window_, kTimerEdit);
    tasks();
    markTasks();
    updateHeader();
    if (preview_ && settings_.preview) preview_->show(text(), doc_->revision, doc_->text, doc_->path.empty() ? std::wstring() : folderOf(doc_->path));
}

// Colours the boxes and dims finished items, only for the lines on screen.
void App::markTasks() {
    if (doc_->tasksRevision != doc_->revision) return;  // positions are outdated; the edit timer will call again
    const sptr_t first = sci(SCI_DOCLINEFROMVISIBLE, uptr_t(sci(SCI_GETFIRSTVISIBLELINE)));
    const sptr_t last = sci(SCI_DOCLINEFROMVISIBLE, uptr_t(sci(SCI_GETFIRSTVISIBLELINE) + sci(SCI_LINESONSCREEN) + 1));
    const size_t from = size_t(sci(SCI_POSITIONFROMLINE, uptr_t(first))), to = size_t(sci(SCI_GETLINEENDPOSITION, uptr_t(last)));
    for (int indicator : {kIndicatorBox, kIndicatorDone}) {
        sci(SCI_SETINDICATORCURRENT, uptr_t(indicator));
        sci(SCI_INDICATORCLEARRANGE, from, sptr_t(to - from));
    }
    // Quoted text is muted; links, code and boxes inside it keep their colours.
    if (sci(SCI_GETENDSTYLED) < sptr_t(to)) sci(SCI_COLOURISE, uptr_t(sci(SCI_GETENDSTYLED)), sptr_t(to));
    sci(SCI_SETINDICATORCURRENT, kIndicatorDone);
    for (sptr_t line = first; line <= last; ++line) {
        sptr_t p = sci(SCI_GETLINEINDENTPOSITION, uptr_t(line));
        const sptr_t end = sci(SCI_GETLINEENDPOSITION, uptr_t(line));
        if (p >= end || sci(SCI_GETSTYLEINDEXAT, uptr_t(p)) != SCE_MARKDOWN_BLOCKQUOTE) continue;
        for (sptr_t start = p; p <= end; ++p) {
            const sptr_t style = p < end ? sci(SCI_GETSTYLEINDEXAT, uptr_t(p)) : -1;
            if (style == SCE_MARKDOWN_DEFAULT || style == SCE_MARKDOWN_LINE_BEGIN || style == SCE_MARKDOWN_BLOCKQUOTE) continue;
            if (p > start) sci(SCI_INDICATORFILLRANGE, uptr_t(start), p - start);
            start = p + 1;
        }
    }
    // An item can begin above the screen, so look at the ones just before it as well.
    auto it = std::lower_bound(doc_->tasks.begin(), doc_->tasks.end(), from, [](const md::Task& t, size_t p) { return t.mark < p; });
    for (int i = 0; i < 8 && it != doc_->tasks.begin(); ++i) --it;
    for (; it != doc_->tasks.end() && it->mark <= to; ++it) {
        sci(SCI_SETINDICATORCURRENT, kIndicatorDone);
        sci(SCI_INDICATORCLEARRANGE, it->mark - 1, 3);
        sci(SCI_SETINDICATORCURRENT, kIndicatorBox);
        sci(SCI_INDICATORFILLRANGE, it->mark - 1, 3);
        if (!it->done || it->textEnd <= it->mark + 2) continue;
        sci(SCI_SETINDICATORCURRENT, kIndicatorDone);
        sci(SCI_INDICATORFILLRANGE, it->mark + 2, sptr_t(it->textEnd - it->mark - 2));
    }
}

const md::Task* App::taskAt(int x, int y) {
    const sptr_t close = sci(SCI_POSITIONFROMPOINTCLOSE, uptr_t(x), y);
    if (close < 0) return nullptr;
    // Cheap test first: is there something like "[x]" around the mouse?
    for (sptr_t open = std::max<sptr_t>(0, close - 3); open <= close; ++open) {
        if (sci(SCI_GETCHARAT, uptr_t(open)) != '[' || sci(SCI_GETCHARAT, uptr_t(open + 2)) != ']') continue;
        const int left = int(sci(SCI_POINTXFROMPOSITION, 0, open)), right = int(sci(SCI_POINTXFROMPOSITION, 0, open + 3));
        if (x < left || x >= right) continue;
        const auto& all = tasks();
        const auto it = std::lower_bound(all.begin(), all.end(), size_t(open + 1), [](const md::Task& t, size_t p) { return t.mark < p; });
        if (it != all.end() && it->mark == size_t(open + 1)) return &*it;
    }
    return nullptr;
}

// Replaces exactly one character per box, as one undo step.
void App::toggle(const std::vector<size_t>& marks) {
    if (marks.empty() || doc_->readOnly) return;
    const sptr_t anchor = sci(SCI_GETANCHOR), caret = sci(SCI_GETCURRENTPOS);
    const sptr_t line = sci(SCI_GETFIRSTVISIBLELINE), x = sci(SCI_GETXOFFSET);
    sci(SCI_BEGINUNDOACTION);
    for (size_t mark : marks) {
        const bool done = sci(SCI_GETCHARAT, mark) != ' ';
        sci(SCI_SETTARGETRANGE, mark, sptr_t(mark + 1));
        sci(SCI_REPLACETARGET, 1, reinterpret_cast<sptr_t>(done ? " " : "x"));
    }
    sci(SCI_ENDUNDOACTION);
    sci(SCI_SETSELECTION, uptr_t(caret), anchor);
    sci(SCI_SETFIRSTVISIBLELINE, uptr_t(line));
    sci(SCI_SETXOFFSET, uptr_t(x));
    afterEdit();
}

void App::clickTask(size_t mark) {
    const uint64_t before = doc_->revision;
    toggle({mark});
    clickedRevision_ = doc_->revision != before ? doc_->revision : 0;
    clickedMark_ = mark;
}

// The first click of a double-click has changed the box. Takes that back and
// selects the character in it, so that typing replaces it.
void App::editTask(size_t mark) {
    const sptr_t line = sci(SCI_GETFIRSTVISIBLELINE), x = sci(SCI_GETXOFFSET);
    const bool undo = clickedRevision_ == doc_->revision && clickedMark_ == mark;  // nothing else has happened since
    clickedRevision_ = 0;
    if (undo) sci(SCI_UNDO);
    sci(SCI_SETSELECTION, uptr_t(mark + 1), sptr_t(mark));
    sci(SCI_SETFIRSTVISIBLELINE, uptr_t(line));
    sci(SCI_SETXOFFSET, uptr_t(x));
    sci(SCI_CHOOSECARETX);
    if (undo) afterEdit();
}

void App::toggleSelection() {
    const sptr_t from = sci(SCI_GETSELECTIONSTART), to = sci(SCI_GETSELECTIONEND);
    const sptr_t firstLine = sci(SCI_LINEFROMPOSITION, uptr_t(from));
    sptr_t lastLine = sci(SCI_LINEFROMPOSITION, uptr_t(to));
    // A selection that ends at the start of a line does not include that line.
    if (lastLine > firstLine && sci(SCI_POSITIONFROMLINE, uptr_t(lastLine)) == to) --lastLine;
    const size_t start = size_t(sci(SCI_POSITIONFROMLINE, uptr_t(firstLine))), end = size_t(sci(SCI_GETLINEENDPOSITION, uptr_t(lastLine)));
    std::vector<size_t> open, done;
    for (const md::Task& t : tasks())
        if (t.mark >= start && t.mark <= end) (t.done ? done : open).push_back(t.mark);
    toggle(open.empty() ? done : open);
}

bool App::enterKey() {
    if (!sci(SCI_GETSELECTIONEMPTY) || doc_->readOnly) return false;
    const sptr_t caret = sci(SCI_GETCURRENTPOS), line = sci(SCI_LINEFROMPOSITION, uptr_t(caret));
    const sptr_t start = sci(SCI_POSITIONFROMLINE, uptr_t(line));
    if (caret != sci(SCI_GETLINEENDPOSITION, uptr_t(line)) || caret - start > 100000) return false;
    const std::string content(text().substr(size_t(start), size_t(caret - start)));
    const md::EnterAction action = md::enterAction(content);
    if (action.kind == md::EnterAction::None) return false;
    // It must be a real item, not a line in a code fence. An empty item is
    // tested with a letter in it, because Markdown needs some text there.
    const auto within = [&](const std::vector<md::Task>& all) {
        return std::any_of(all.begin(), all.end(), [&](const md::Task& t) { return t.mark > size_t(start) && t.mark < size_t(caret); });
    };
    if (action.kind == md::EnterAction::Continue) {
        if (!within(tasks())) return false;
        const char* eol = sci(SCI_GETEOLMODE) == SC_EOL_CRLF ? "\r\n" : sci(SCI_GETEOLMODE) == SC_EOL_CR ? "\r" : "\n";
        sci(SCI_BEGINUNDOACTION);
        sci(SCI_REPLACESEL, 0, reinterpret_cast<sptr_t>((eol + action.prefix).c_str()));
        sci(SCI_ENDUNDOACTION);
    } else {
        std::string probe(text());
        probe.insert(size_t(caret), " a");
        const auto all = md::findTasks(probe);
        if (!within(all)) return false;
        sci(SCI_BEGINUNDOACTION);
        sci(SCI_DELETERANGE, uptr_t(start) + action.prefix.size(), caret - start - sptr_t(action.prefix.size()));
        sci(SCI_ENDUNDOACTION);
    }
    sci(SCI_SCROLLCARET);
    sci(SCI_CHOOSECARETX);
    return true;
}

bool App::tabKey(bool back) {
    if (sci(SCI_GETSELECTIONEMPTY)) return false;  // Scintilla inserts or removes indentation
    const uptr_t line = uptr_t(sci(SCI_LINEFROMPOSITION, uptr_t(sci(SCI_GETSELECTIONSTART))));
    if (sptr_t(line) != sci(SCI_LINEFROMPOSITION, uptr_t(sci(SCI_GETSELECTIONEND)))) {
        sci(back ? SCI_LINEDEDENT : SCI_LINEINDENT);
        return true;
    }
    // Scintilla skips a single line that is selected from its start.
    const sptr_t anchor = sci(SCI_GETANCHOR), caret = sci(SCI_GETCURRENTPOS), end = sci(SCI_GETLINEENDPOSITION, line);
    const sptr_t indent = sci(SCI_GETLINEINDENTATION, line), step = sci(SCI_GETINDENT);
    sci(SCI_SETLINEINDENTATION, line, std::max<sptr_t>(0, back ? indent - step : indent + step));
    const sptr_t moved = sci(SCI_GETLINEENDPOSITION, line) - end, start = sci(SCI_POSITIONFROMLINE, line);
    sci(SCI_SETSEL, uptr_t(std::max(start, anchor + moved)), std::max(start, caret + moved));
    return true;
}

LRESULT CALLBACK App::editorProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
    App& app = *reinterpret_cast<App*>(data);
    const auto overTask = [&] { return !(w & (MK_CONTROL | MK_SHIFT)) && app.taskAt(GET_X_LPARAM(l), GET_Y_LPARAM(l)); };
    switch (m) {
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        if (overTask()) {
            const size_t mark = app.taskAt(GET_X_LPARAM(l), GET_Y_LPARAM(l))->mark;
            if (GetFocus() != h) SetFocus(h);
            if (m == WM_LBUTTONDBLCLK) app.editTask(mark);
            else app.clickTask(mark);
            return 0;
        }
        break;
    case WM_MOUSEMOVE:
        if (!(w & MK_LBUTTON) && overTask()) {
            SetCursor(LoadCursorW(nullptr, IDC_HAND));
            return 0;
        }
        break;
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(h, &p);
            if (GetKeyState(VK_LBUTTON) >= 0 && app.taskAt(p.x, p.y)) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
        }
        break;
    case WM_KEYDOWN:
        if (GetKeyState(VK_CONTROL) >= 0 && GetKeyState(VK_MENU) >= 0) {
            const bool shift = GetKeyState(VK_SHIFT) < 0;
            if (w == VK_RETURN && !shift && app.enterKey()) return 0;
            if (w == VK_TAB && app.tabKey(shift)) return 0;
        }
        break;
    case WM_CHAR:
        // The key press above has already done the work.
        if (w == L'\r' || w == L'\t') return 0;
        break;
    case WM_DROPFILES:
        return SendMessageW(app.window_, m, w, l);
    case WM_SETFOCUS:
        app.lastFocus_ = h;
        break;
    }
    return DefSubclassProc(h, m, w, l);
}
