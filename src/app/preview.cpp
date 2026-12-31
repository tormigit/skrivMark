#include "preview.h"

#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>
#include <bcrypt.h>
#include <shlwapi.h>
#include <wrl.h>

#include "markdown.h"
#include "platform.h"
#include "strings.h"
#include "textfile.h"

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace {

// ".invalid" can never exist on the internet (RFC 2606).
const std::wstring kHost = L"https://preview.invalid/";
constexpr const char* kCsp =
    "default-src 'none'; img-src https://preview.invalid; style-src 'unsafe-inline'; form-action https://preview.invalid; base-uri 'none'";

std::wstring randomToken() {
    unsigned char bytes[16];
    if (BCryptGenRandom(nullptr, bytes, sizeof bytes, BCRYPT_USE_SYSTEM_PREFERRED_RNG)) std::abort();
    std::wstring out;
    for (unsigned char b : bytes) {
        out += L"0123456789abcdef"[b >> 4];
        out += L"0123456789abcdef"[b & 15];
    }
    return out;
}

std::wstring jsString(std::string_view utf8) {
    std::wstring out = L"\"";
    for (wchar_t c : toWide(utf8)) {
        if (c == L'"' || c == L'\\') out += L'\\', out += c;
        else if (c == L'\n') out += L"\\n";
        else if (c == L'\r') out += L"\\r";
        else if (c < 0x20 || c == 0x2028 || c == 0x2029) {
            wchar_t hex[8];
            swprintf_s(hex, L"\\u%04x", c);
            out += hex;
        } else out += c;
    }
    return out + L'"';
}

std::wstring take(LPWSTR s) {
    std::wstring out = s ? s : L"";
    CoTaskMemFree(s);
    return out;
}

}  // namespace

struct Preview::Impl : std::enable_shared_from_this<Preview::Impl> {
    HWND pane = nullptr;
    Host host;
    ComPtr<ICoreWebView2Environment> environment;
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> view;
    const std::wstring token = randomToken();
    std::string body;
    std::wstring folder;
    uint64_t revision = 0;
    int64_t document = 0, pageDocument = 0;  // shown last, and when the page was loaded
    bool creating = false, loaded = false, visible = true, dark = false, closed = false;
    double zoom = 1;

    std::wstring pageUrl() const { return kHost + L"page/" + token; }
    std::wstring imageUrl() const { return kHost + L"image/" + token + L"/" + std::to_wstring(document) + L"/"; }
    std::wstring toggleUrl() const { return kHost + L"toggle/" + token + L"/"; }

    HRESULT fail(const wchar_t* message) {
        creating = false;
        if (!closed) host.failed(message);
        return S_OK;
    }

    void create() {
        if (creating || controller) return;
        LPWSTR version = nullptr;
        const HRESULT found = GetAvailableCoreWebView2BrowserVersionString(nullptr, &version);
        if (FAILED(found) || take(version).empty()) {
            host.failed(str::kNoRuntime);
            return;
        }
        creating = true;
        auto options = Microsoft::WRL::Make<CoreWebView2EnvironmentOptions>();
        // Nothing needs the network, so no name may be looked up either.
        options->put_AdditionalBrowserArguments(
            L"--host-resolver-rules=\"MAP * ~NOTFOUND\" --disable-background-networking --disable-component-update "
            L"--disable-features=msSmartScreenProtection,msWebOOUI,msPdfOOUI");
        const auto self = shared_from_this();
        const HRESULT started = CreateCoreWebView2EnvironmentWithOptions(
            nullptr, platform::webViewFolder().c_str(), options.Get(),
            Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>([self](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT {
                if (self->closed) return S_OK;
                if (FAILED(hr) || !env) return self->fail(str::kPreviewFailed);
                self->environment = env;
                const HRESULT next = env->CreateCoreWebView2Controller(
                    self->pane, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                                    [self](HRESULT hr2, ICoreWebView2Controller* c) -> HRESULT {
                                        if (self->closed) {
                                            if (c) c->Close();
                                            return S_OK;
                                        }
                                        if (FAILED(hr2) || !c) return self->fail(str::kPreviewFailed);
                                        self->controller = c;
                                        return self->start();
                                    }).Get());
                return FAILED(next) ? self->fail(str::kPreviewFailed) : S_OK;
            }).Get());
        if (FAILED(started)) fail(str::kPreviewFailed);
    }

    HRESULT start() {
        creating = false;
        controller->put_IsVisible(FALSE);  // until the first page is painted
        controller->get_CoreWebView2(&view);
        applyBackground();
        controller->put_ZoomFactor(zoom);

        ComPtr<ICoreWebView2Settings> s;
        view->get_Settings(&s);
        // Without this the rest is not safe, so give up if it fails.
        if (!s || FAILED(s->put_IsScriptEnabled(FALSE))) {
            controller->Close();
            controller = nullptr;
            view = nullptr;
            return fail(str::kPreviewFailed);
        }
        s->put_IsWebMessageEnabled(FALSE);
        s->put_AreHostObjectsAllowed(FALSE);
        s->put_AreDevToolsEnabled(FALSE);
        s->put_AreDefaultContextMenusEnabled(FALSE);
        s->put_AreDefaultScriptDialogsEnabled(FALSE);
        s->put_IsStatusBarEnabled(FALSE);
        s->put_IsZoomControlEnabled(FALSE);
        s->put_IsBuiltInErrorPageEnabled(FALSE);
        ComPtr<ICoreWebView2Settings3> s3;
        if (SUCCEEDED(s.As(&s3))) s3->put_AreBrowserAcceleratorKeysEnabled(FALSE);
        ComPtr<ICoreWebView2Settings4> s4;
        if (SUCCEEDED(s.As(&s4))) {
            s4->put_IsGeneralAutofillEnabled(FALSE);
            s4->put_IsPasswordAutosaveEnabled(FALSE);
        }
        ComPtr<ICoreWebView2Settings5> s5;
        if (SUCCEEDED(s.As(&s5))) s5->put_IsPinchZoomEnabled(FALSE);
        ComPtr<ICoreWebView2Settings6> s6;
        if (SUCCEEDED(s.As(&s6))) s6->put_IsSwipeNavigationEnabled(FALSE);
        ComPtr<ICoreWebView2Settings8> s8;
        if (SUCCEEDED(s.As(&s8))) s8->put_IsReputationCheckingRequired(FALSE);
        ComPtr<ICoreWebView2Controller4> c4;
        if (SUCCEEDED(controller.As(&c4))) c4->put_AllowExternalDrop(FALSE);

        // The handlers are owned by the view, which is closed before this object goes away.
        view->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
        view->add_WebResourceRequested(Callback<ICoreWebView2WebResourceRequestedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* args) -> HRESULT { return respond(args); }).Get(), nullptr);
        view->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
                LPWSTR raw = nullptr;
                args->get_Uri(&raw);
                const std::wstring uri = take(raw);
                if (uri == pageUrl()) return S_OK;
                args->put_Cancel(TRUE);
                BOOL user = FALSE;
                args->get_IsUserInitiated(&user);
                if (user) activated(uri);
                return S_OK;
            }).Get(), nullptr);
        view->add_FrameNavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
            [](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT { return args->put_Cancel(TRUE); }).Get(), nullptr);
        view->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT {
                args->put_Handled(TRUE);
                LPWSTR raw = nullptr;
                args->get_Uri(&raw);
                const std::wstring uri = take(raw);
                BOOL user = FALSE;
                args->get_IsUserInitiated(&user);
                if (user) activated(uri);
                return S_OK;
            }).Get(), nullptr);
        view->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
                BOOL ok = FALSE;
                args->get_IsSuccess(&ok);
                if (!ok) return S_OK;  // a cancelled link or checkbox
                loaded = true;
                controller->put_IsVisible(visible);
                if (pending) update();
                return S_OK;
            }).Get(), nullptr);
        view->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs* args) -> HRESULT {
                COREWEBVIEW2_PROCESS_FAILED_KIND kind;
                if (FAILED(args->get_ProcessFailedKind(&kind)) ||
                    (kind != COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED && kind != COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED)) return S_OK;
                // Let go of everything, so that create() can start again. The copies keep this handler alive until it is done.
                const auto self = shared_from_this();
                const auto oldView = view;
                const auto oldController = controller;
                view = nullptr;
                controller = nullptr;
                environment = nullptr;
                loaded = pending = false;
                if (oldController) oldController->Close();
                return self->fail(str::kPreviewStopped);
            }).Get(), nullptr);
        controller->add_AcceleratorKeyPressed(Callback<ICoreWebView2AcceleratorKeyPressedEventHandler>(
            [this](ICoreWebView2Controller*, ICoreWebView2AcceleratorKeyPressedEventArgs* args) -> HRESULT {
                COREWEBVIEW2_KEY_EVENT_KIND kind;
                args->get_KeyEventKind(&kind);
                UINT key = 0;
                args->get_VirtualKey(&key);
                if (kind == COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN || kind == COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN)
                    args->put_Handled(host.key(key));
                return S_OK;
            }).Get(), nullptr);
        controller->add_MoveFocusRequested(Callback<ICoreWebView2MoveFocusRequestedEventHandler>(
            [this](ICoreWebView2Controller*, ICoreWebView2MoveFocusRequestedEventArgs* args) -> HRESULT {
                args->put_Handled(TRUE);
                host.leave();
                return S_OK;
            }).Get(), nullptr);
        resize();
        navigate();
        return S_OK;
    }

    void applyBackground() {
        ComPtr<ICoreWebView2Controller2> c2;
        if (!controller || FAILED(controller.As(&c2))) return;
        const uint32_t bg = (dark ? kDark : kLight).bg;
        c2->put_DefaultBackgroundColor({255, BYTE(bg >> 16), BYTE(bg >> 8), BYTE(bg)});
    }

    bool pending = false;
    void navigate() {
        if (!view) return;
        loaded = false;
        pending = false;
        pageDocument = document;
        view->Navigate(pageUrl().c_str());
    }

    // Swaps the content in place, so scroll position and focus survive.
    void update() {
        if (!loaded) {
            pending = true;
            return;
        }
        pending = false;
        const std::wstring script =
            L"(()=>{const d=document,r=d.scrollingElement,y=r.scrollTop,q=()=>[...d.querySelectorAll('button.cb,a')],i=q().indexOf(d.activeElement),"
            L"m=window.scrolls||={},k='" + std::to_wstring(document) + L"',o=window.shown||'" + std::to_wstring(pageDocument) + L"',same=o===k;m[o]=y;window.shown=k;"
            L"d.getElementById('doc').innerHTML=" + jsString(body) + L";r.scrollTop=same?y:m[k]||0;if(same&&i>=0)q()[i]?.focus({preventScroll:true})})()";
        view->ExecuteScript(script.c_str(), nullptr);
    }

    void activated(std::wstring uri) {
        if (uri.starts_with(toggleUrl())) {
            // toggle/<token>/<revision>/<position>, plus "?" from the form
            wchar_t* end = nullptr;
            const uint64_t rev = wcstoull(uri.c_str() + toggleUrl().size(), &end, 10);
            if (*end == L'/') host.toggle(size_t(wcstoull(end + 1, nullptr, 10)), rev);
        } else if (!uri.starts_with(kHost)) {
            platform::openLink(uri);
        }
    }

    HRESULT respond(ICoreWebView2WebResourceRequestedEventArgs* args) {
        ComPtr<ICoreWebView2WebResourceRequest> request;
        args->get_Request(&request);
        LPWSTR raw = nullptr;
        request->get_Uri(&raw);
        const std::wstring uri = take(raw);
        std::string content;
        std::wstring type;
        if (uri == pageUrl()) {
            content = md::renderPage("", body, dark ? md::PageTheme::Dark : md::PageTheme::Light, kCsp);
            type = L"text/html; charset=utf-8";
        } else if (uri.starts_with(imageUrl())) {
            const std::wstring path = localImage(folder, md::percentDecode(toUtf8(uri.substr(imageUrl().size()))));
            if (!path.empty() && readFile(path, content) == 0) type = toWide(imageType(path));
        }
        ComPtr<IStream> stream;
        if (!type.empty()) stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(content.data()), UINT(content.size())));
        ComPtr<ICoreWebView2WebResourceResponse> response;
        const std::wstring headers = type.empty() ? std::wstring() : L"Content-Type: " + type + L"\r\nCache-Control: no-store\r\nContent-Security-Policy: " + toWide(kCsp);
        environment->CreateWebResourceResponse(stream.Get(), type.empty() ? 403 : 200, type.empty() ? L"Blocked" : L"OK", headers.c_str(), &response);
        return args->put_Response(response.Get());
    }

    void resize() {
        if (!controller) return;
        RECT r;
        GetClientRect(pane, &r);
        controller->put_Bounds(r);
    }
};

Preview::Preview(HWND pane, Host host) : impl_(std::make_shared<Impl>()) {
    impl_->pane = pane;
    impl_->host = std::move(host);
}

Preview::~Preview() {
    impl_->closed = true;
    if (impl_->controller) impl_->controller->Close();
}

void Preview::show(std::string_view markdown, uint64_t revision, int64_t document, const std::wstring& folder) {
    md::RenderOptions o;
    o.toggleUrl = toUtf8(impl_->toggleUrl()) + std::to_string(revision) + "/";
    impl_->document = document;
    const std::string images = toUtf8(impl_->imageUrl());
    o.image = [&](const std::string& src) { return localImage(folder, src).empty() ? std::string() : images + md::percentEncode(src); };
    impl_->folder = folder;
    impl_->revision = revision;
    impl_->body = md::renderBody(markdown, o);
    if (impl_->view) impl_->update();
}

void Preview::setTheme(bool dark) {
    if (impl_->dark == dark) return;
    impl_->dark = dark;
    impl_->applyBackground();
    impl_->navigate();
}

void Preview::setZoom(double factor) {
    impl_->zoom = factor;
    if (impl_->controller) impl_->controller->put_ZoomFactor(factor);
}

void Preview::create() { impl_->create(); }
void Preview::resize() { impl_->resize(); }
void Preview::moved() { if (impl_->controller) impl_->controller->NotifyParentWindowPositionChanged(); }

void Preview::setVisible(bool visible) {
    impl_->visible = visible;
    if (impl_->controller && impl_->loaded) impl_->controller->put_IsVisible(visible);
}

void Preview::focus() {
    if (impl_->controller) impl_->controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_NEXT);
}
