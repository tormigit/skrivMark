#pragma once
enum CommandId {
    kCmdNew = 100, kCmdOpen, kCmdSave, kCmdSaveAs, kCmdExport, kCmdFind, kCmdPreview, kCmdWrap, kCmdLineNumbers,
    kCmdThemeSystem, kCmdThemeLight, kCmdThemeDark, kCmdRegister, kCmdUnregister,
    kCmdMenu, kCmdFindPrevious, kCmdFindNext, kCmdFindClose, kCmdFindEdit,
    kCmdCloseTab, kCmdNextTab, kCmdPreviousTab, kCmdAbout, kCmdSupport,
    kCmdRecent = 200, kCmdRecentClear = kCmdRecent + 10,  // one for each recent file
};
enum TimerId { kTimerEdit = 1, kTimerDisk, kTimerRegistration, kTimerPending };
enum AppMessage { kMsgStarted = 0x8001, kMsgFileChanged };
inline constexpr unsigned long long kCopyOpenFiles = 0x736d3031;  // WM_COPYDATA: file paths
