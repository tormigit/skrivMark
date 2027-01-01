#pragma once
#include <windows.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Scintilla.h"
#include "markdown.h"
#include "platform.h"
#include "preview.h"
#include "settings.h"
#include "textfile.h"
#include "version.h"

inline constexpr const wchar_t* kWindowClass = APP_NAME_W L".Window";
inline constexpr const wchar_t* kInstanceProperty = APP_NAME_W L".Instance";

// Exit codes are part of the documented command line.
enum ExitCode { kOk = 0, kError = 1, kBadUsage = 2, kCannotRead = 3, kCannotWrite = 4 };

int exportHtml(const std::wstring& in, const std::wstring& out);
std::string exportPage(std::string_view markdown, const std::wstring& source);
// All files open as tabs in one window. Later starts hand their files to it.
uint64_t instanceKey();  // the same for all processes that share a settings file
bool handToRunningWindow(const std::vector<std::wstring>& paths);

// One open file. Its text and undo history live in a Scintilla document.
struct Document {
    sptr_t text = 0;
    std::wstring path;  // empty until saved
    uint64_t key = 0;   // identifies the file on disk
    Encoding encoding = Encoding::Utf8;
    FileStamp stamp;
    FileStamp asked;    // the version on disk the user was last asked about
    uint64_t diskHash = 0;
    bool modified = false, deleted = false, readOnly = false, warned = false;
    uint64_t revision = 1, tasksRevision = 0;  // revisions are unique across documents
    std::vector<md::Task> tasks;
    sptr_t anchor = 0, caret = 0, topLine = 0, xOffset = 0;  // while another tab is shown
    bool dirty() const { return modified || deleted; }
};

class App {
public:
    bool create(HINSTANCE instance, const std::vector<std::wstring>& paths, int show);
    int run();

private:
    // window.cpp
    static LRESULT CALLBACK windowProc(HWND, UINT, WPARAM, LPARAM);
    static LRESULT CALLBACK controlProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    static LRESULT CALLBACK paneProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    LRESULT message(UINT, WPARAM, LPARAM);
    int px(int dip) const { return MulDiv(dip, int(dpi_), 96); }
    void makeFonts();
    void layout();
    void paint();
    void drawButton(const DRAWITEMSTRUCT& d);
    void applyTheme();
    void command(int id);
    bool handleKey(UINT key);
    void showMenu();
    void updateTitle();
    void updateHeader();
    void openFind();
    void closeFind();
    void find(bool forward, bool fromStart = false);
    void togglePreview();
    void ensurePreview();
    void moveFocus(bool back);
    void rememberSize();
    void offerRegistrationUpdate();
    RECT dividerRect() const;
    void drawTabs(HDC dc, RECT area);
    int tabAt(POINT p, bool* onClose = nullptr) const;
    void hoverTab(int tab);

    // editor.cpp
    static LRESULT CALLBACK editorProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    sptr_t sci(unsigned message, uptr_t w = 0, sptr_t l = 0) const { return direct_(directPointer_, message, w, l); }
    void createEditor(HINSTANCE instance);
    void themeEditor();
    void applyEditorSettings();
    void notified(const SCNotification& n);
    std::string_view text() const;
    const std::vector<md::Task>& tasks();  // up to date with the text
    void afterEdit();                       // when typing has stopped
    void markTasks();
    const md::Task* taskAt(int x, int y);
    void toggle(const std::vector<size_t>& marks);
    void clickTask(size_t mark);
    void editTask(size_t mark);  // double-click: write in the box
    void toggleSelection();
    bool enterKey();
    bool tabKey(bool back);

    // document.cpp
    Document* addDocument();
    void activate(Document* doc);
    void stepTab(int step);
    void newTab();
    bool closeTab(Document* doc);  // false when the user cancelled
    void removeDocument(Document* doc);
    Document* documentFor(const std::wstring& path) const;
    std::wstring tabName(const Document& doc) const;
    bool blocked() const { return busy_ || !IsWindowEnabled(window_); }  // a dialog is open
    void openPending();
    void saveView();
    void restoreView();
    void warnIfDamaged();
    bool load(const std::wstring& path, bool restoring = false);
    void setText(const Decoded& decoded);
    void adopt(const std::wstring& path);  // the current tab now holds this file
    void openFile(const std::wstring& path, bool restoring = false);
    void openRecent(const std::wstring& path);
    void rememberRecent(const std::wstring& path, bool remove = false);
    void rememberSession();
    void restoreSession();
    bool save();
    bool saveAs();
    bool writeTo(const std::wstring& path);
    bool confirmClose();
    bool confirmCloseAll();
    void checkDisk();
    void watch();
    std::wstring displayName() const;
    std::wstring startFolder() const;
    void exportDialog();

    HWND window_ = nullptr, editor_ = nullptr, pane_ = nullptr;
    HWND previewButton_ = nullptr, menuButton_ = nullptr;
    HWND findEdit_ = nullptr, findPrevious_ = nullptr, findNext_ = nullptr, findClose_ = nullptr;
    HWND hovered_ = nullptr, lastFocus_ = nullptr;
    SciFnDirect direct_ = nullptr;
    sptr_t directPointer_ = 0;
    UINT dpi_ = 96;
    HFONT font_ = nullptr, boldFont_ = nullptr, iconFont_ = nullptr, smallIconFont_ = nullptr;
    HBRUSH background_ = nullptr, card_ = nullptr;
    const Theme* theme_ = &kLight;
    bool dark_ = false;

    Settings settings_, savedSettings_;
    std::unique_ptr<Preview> preview_;
    std::wstring paneMessage_;
    double split_ = 0.5;
    bool dragging_ = false, finding_ = false, noMatches_ = false;

    std::vector<std::unique_ptr<Document>> docs_;
    Document* doc_ = nullptr;  // the one shown
    uint64_t lastRevision_ = 1;
    std::vector<std::wstring> recentShown_;  // as in the menu; the list can change while it is open
    std::vector<std::wstring> pending_;  // files to open when no dialog is in the way
    struct Tab { RECT box, close; };
    std::vector<Tab> tabs_;  // as last painted; empty boxes are out of view
    RECT emptyBar_{};         // the header next to the tabs: a click there makes a new file
    bool pressedBar_ = false, activating_ = false;
    size_t firstTab_ = 0;
    int hoveredTab_ = -1, pressedClose_ = -1;
    bool hoveredClose_ = false;

    uint64_t clickedRevision_ = 0;  // the text right after a click ticked a box
    size_t clickedMark_ = 0;

    bool busy_ = false, loading_ = false;
    HANDLE change_ = INVALID_HANDLE_VALUE, changeWait_ = nullptr;

};
