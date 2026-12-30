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
inline constexpr const wchar_t* kFileProperty = APP_NAME_W L".File";

// Exit codes are part of the documented command line.
enum ExitCode { kOk = 0, kError = 1, kBadUsage = 2, kCannotRead = 3, kCannotWrite = 4 };

int exportHtml(const std::wstring& in, const std::wstring& out);
std::string exportPage(std::string_view markdown, const std::wstring& source);
HWND findWindowFor(const std::wstring& path);  // a window that has this file open
void focusWindow(HWND window);

// One window with one file.
class App {
public:
    bool create(HINSTANCE instance, const std::wstring& path, int show);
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
    void toggleSelection();
    bool enterKey();
    bool tabKey(bool back);

    // document.cpp
    bool load(const std::wstring& path);
    void setText(const Decoded& decoded);
    void adopt(const std::wstring& path);  // this window now holds this file
    void openFile(const std::wstring& path);
    bool save();
    bool saveAs();
    bool writeTo(const std::wstring& path);
    bool confirmClose();
    void checkDisk();
    void watch();
    bool dirty() const { return modified_ || deleted_; }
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
    HFONT font_ = nullptr, boldFont_ = nullptr, iconFont_ = nullptr;
    HBRUSH background_ = nullptr, card_ = nullptr;
    const Theme* theme_ = &kLight;
    bool dark_ = false;

    Settings settings_, savedSettings_;
    std::unique_ptr<Preview> preview_;
    std::wstring paneMessage_;
    double split_ = 0.5;
    bool dragging_ = false, finding_ = false, noMatches_ = false;

    std::wstring path_;
    Encoding encoding_ = Encoding::Utf8;
    FileStamp stamp_;
    uint64_t diskHash_ = 0;
    bool modified_ = false, deleted_ = false, readOnly_ = false, busy_ = false, loading_ = false;
    HANDLE change_ = INVALID_HANDLE_VALUE, changeWait_ = nullptr;

    uint64_t revision_ = 1, tasksRevision_ = 0;
    std::vector<md::Task> tasks_;
};
