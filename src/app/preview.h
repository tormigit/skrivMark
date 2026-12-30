#pragma once
#include <windows.h>

#include <functional>
#include <memory>
#include <string>

#include "theme.h"

// The preview pane. WebView2 is not touched before create() is called.
// Pages are untrusted: scripts are off, and every request is answered by the
// app itself or refused.
class Preview {
public:
    struct Host {
        std::function<void(size_t mark, uint64_t revision)> toggle;
        std::function<bool(UINT key)> key;        // true when the app used the key
        std::function<void()> leave;              // Tab went past the last element
        std::function<void(const wchar_t*)> failed;
    };
    Preview(HWND pane, Host host);
    ~Preview();

    // Text to show. The scroll position is remembered per `document`. `folder` is where local images are read from.
    void show(std::string_view markdown, uint64_t revision, int64_t document, const std::wstring& folder);
    void setTheme(bool dark);
    void setZoom(double factor);
    void create();
    void resize();
    void setVisible(bool visible);
    void focus();
    void moved();

private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};
