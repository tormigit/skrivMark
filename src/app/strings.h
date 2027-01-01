#pragma once
#include "version.h"

// Every text the user sees. "&" marks the keyboard letter in menus.
namespace str {
inline constexpr const wchar_t* kUntitled = L"Untitled";
inline constexpr const wchar_t* kFileType = L"Markdown document";
inline constexpr const wchar_t* kAppDescription = L"A small, fast Markdown editor";

inline constexpr const wchar_t* kNew = L"&New\tCtrl+N";
inline constexpr const wchar_t* kOpen = L"&Open\u2026\tCtrl+O";
inline constexpr const wchar_t* kRecent = L"Open &recent";
inline constexpr const wchar_t* kRecentClear = L"&Clear list";
inline constexpr const wchar_t* kSave = L"&Save\tCtrl+S";
inline constexpr const wchar_t* kSaveAs = L"Save &as\u2026\tCtrl+Shift+S";
inline constexpr const wchar_t* kExport = L"&Export to HTML\u2026";
inline constexpr const wchar_t* kCloseTab = L"&Close tab\tCtrl+W";
inline constexpr const wchar_t* kFind = L"&Find\tCtrl+F";
inline constexpr const wchar_t* kPreview = L"&Preview\tCtrl+Shift+V";
inline constexpr const wchar_t* kWrap = L"&Word wrap";
inline constexpr const wchar_t* kLineNumbers = L"&Line numbers";
inline constexpr const wchar_t* kTheme = L"&Theme";
inline constexpr const wchar_t* kThemeSystem = L"&System";
inline constexpr const wchar_t* kThemeLight = L"&Light";
inline constexpr const wchar_t* kThemeDark = L"&Dark";
inline constexpr const wchar_t* kRegister = L"Re&gister " APP_NAME_W;
inline constexpr const wchar_t* kUnregister = L"&Unregister " APP_NAME_W;

inline constexpr const wchar_t* kAbout = L"&About " APP_NAME_W;
inline constexpr const wchar_t* kSupport = L"&Buy me a coffee";
inline constexpr const wchar_t* kCoffeeUrl = COFFEE_URL_W;  // empty: not shown

inline constexpr const wchar_t* kPreviewButton = L"Preview";
inline constexpr const wchar_t* kMenuButton = L"Menu";
inline constexpr const wchar_t* kFindCue = L"Find";
inline constexpr const wchar_t* kFindPrevious = L"Previous match";
inline constexpr const wchar_t* kFindNext = L"Next match";
inline constexpr const wchar_t* kFindClose = L"Close find";
inline constexpr const wchar_t* kNoMatches = L"No matches";

inline constexpr const wchar_t* kNewFile = L"New file";
inline constexpr const wchar_t* kReadOnly = L"read-only";
inline constexpr const wchar_t* kDeleted = L"Deleted on disk";
inline constexpr const wchar_t* kProgress = L"%d of %d";

inline constexpr const wchar_t* kSaveQuestion = L"Save changes to \u201C%s\u201D?";
inline constexpr const wchar_t* kSaveButton = L"&Save";
inline constexpr const wchar_t* kDontSaveButton = L"Do&n\u2019t save";
inline constexpr const wchar_t* kChangedQuestion = L"\u201C%s\u201D was changed by another program.";
inline constexpr const wchar_t* kChangedDetail = L"You have unsaved changes here.";
inline constexpr const wchar_t* kReloadButton = L"&Reload and lose my changes";
inline constexpr const wchar_t* kKeepButton = L"&Keep my version";
inline constexpr const wchar_t* kOverwriteDetail = L"Saving replaces that version with yours.";
inline constexpr const wchar_t* kOverwriteButton = L"&Overwrite";
inline constexpr const wchar_t* kEncodingQuestion = L"Some characters cannot be saved as %s.";
inline constexpr const wchar_t* kEncodingDetail = L"Save the file as UTF-8 instead? Nothing is saved if you cancel.";
inline constexpr const wchar_t* kUtf8Button = L"Save as &UTF-8";
inline constexpr const wchar_t* kOpenFailed = L"Could not open \u201C%s\u201D.";
inline constexpr const wchar_t* kSaveFailed = L"Could not save \u201C%s\u201D. The file on disk is unchanged.";
inline constexpr const wchar_t* kExportFailed = L"Could not export to \u201C%s\u201D.";
inline constexpr const wchar_t* kDamaged = L"\u201C%s\u201D contains damaged text and is opened read-only.";
inline constexpr const wchar_t* kDamagedDetail = L"Saving it would change parts you did not edit. Use \u201CSave as\u201D to make a clean copy.";
inline constexpr const wchar_t* kOpenElsewhere = L"\u201C%s\u201D is open in another tab.";

inline constexpr const wchar_t* kFilterMarkdown = L"Markdown files";
inline constexpr const wchar_t* kFilterText = L"Text files";
inline constexpr const wchar_t* kFilterHtml = L"HTML files";
inline constexpr const wchar_t* kFilterAll = L"All files";

inline constexpr const wchar_t* kNoRuntime =
    L"The preview needs the Microsoft Edge WebView2 Runtime, which is not installed. Editing still works.";
inline constexpr const wchar_t* kPreviewStopped = L"The preview stopped. Turn it off and on to start it again.";
inline constexpr const wchar_t* kPreviewFailed = L"The preview could not start. Editing still works.";

inline constexpr const wchar_t* kRegistered = L"Choose " APP_NAME_W L" next to .md in the Settings window that opens now.";
inline constexpr const wchar_t* kRegisterFailed = L"Could not register " APP_NAME_W L".";
inline constexpr const wchar_t* kUnregistered = APP_NAME_W L" is no longer registered.";
inline constexpr const wchar_t* kAboutTitle = APP_NAME_W L" " APP_VERSION_W;
inline constexpr const wchar_t* kAboutDetail =
    L"A tiny, fast Markdown editor for Windows.\n\n"
    L"Made by Tormod Seljenes in Bergen, Norway, under the name seljeSoft. Built with AI-assisted development (Claude Code).\n\n"
    L"Email: <a href=\"mailto:seljesoft@seljenes.no\">seljesoft@seljenes.no</a>\n"
    L"Website: <a href=\"https://seljenes.no\">seljenes.no</a>\n"
    L"GitHub: <a href=\"https://github.com/tormigit\">github.com/tormigit</a>\n"
    L"Discord: <a href=\"https://discord.gg/r7vZEFV9UF\">seljeSoft server</a>\n\n"
    L"seljeSoft is a brand of Seljenes Konsult, org. no. 930 629 499.\n"
    L"Free software under the MIT licence.";
inline constexpr const wchar_t* kMovedQuestion = APP_NAME_W L" has moved. Update the registration to this location?";
inline constexpr const wchar_t* kUpdateButton = L"&Update";

inline constexpr const wchar_t* kUsage =
    L"Usage:\n"
    L"  " APP_EXE_W L" [file.md ...]\n"
    L"  " APP_EXE_W L" --export-html in.md out.html\n"
    L"  " APP_EXE_W L" --register | --unregister | --version\n";
}  // namespace str
