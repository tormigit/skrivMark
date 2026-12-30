#pragma once
enum CommandId {
    kCmdNew = 100, kCmdOpen, kCmdSave, kCmdSaveAs, kCmdExport, kCmdFind, kCmdPreview, kCmdWrap, kCmdLineNumbers,
    kCmdThemeSystem, kCmdThemeLight, kCmdThemeDark, kCmdRegister, kCmdUnregister,
    kCmdMenu, kCmdFindPrevious, kCmdFindNext, kCmdFindClose, kCmdFindEdit,
};
enum TimerId { kTimerEdit = 1, kTimerDisk, kTimerRegistration };
enum AppMessage { kMsgStarted = 0x8001, kMsgFileChanged };
