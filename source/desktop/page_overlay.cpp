#include "desktop/page_overlay.h"

#include "app/page_bridge.h"
#include "desktop/file_response.h"
#include "desktop/key_names.h"
#include "platform/file_system.h"
#include "platform/log.h"

#include "include/cef_app.h"
#include "include/cef_browser.h"
#include "include/cef_client.h"
#include "include/cef_command_line.h"
#include "include/cef_parser.h"
#include "include/cef_scheme.h"

#include <SDL3/SDL_misc.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#endif

namespace beamng {

namespace {

constexpr const char* kScheme = "beamng";
constexpr const char* kHost = "local";
constexpr const char* kOrigin = "beamng://local";
constexpr const char* kExternalPrefix = "http-external://";
constexpr const char* kMessage = "beamng";
constexpr const char* kPostFunction = "beamngPost";
constexpr const char* kTransport = "window.beamngPost(kind, String(text));";
constexpr int kFrameRate = 60;
constexpr int kWheelStep = 100;
constexpr int kBytesPerPixel = 4;
constexpr Uint64 kClosingTime = 3000;

#ifdef _WIN32
constexpr const char* kBuild = "Windows";
#else
constexpr const char* kBuild = "Linux";
#endif

bool startsWith(const std::string& text, const std::string& prefix)
{
    return text.compare(0, prefix.size(), prefix) == 0;
}

void openOutside(std::string address)
{
    if (startsWith(address, kExternalPrefix))
        address = "http://" + address.substr(std::strlen(kExternalPrefix));
    if (startsWith(address, "http://") || startsWith(address, "https://"))
        SDL_OpenURL(address.c_str());
}

class PostFunction final : public CefV8Handler {
public:
    bool Execute(const CefString&, CefRefPtr<CefV8Value>, const CefV8ValueList& arguments, CefRefPtr<CefV8Value>&, CefString&) override
    {
        if (arguments.size() != 2)
            return false;
        const CefRefPtr<CefFrame> frame = CefV8Context::GetCurrentContext()->GetFrame();
        const CefRefPtr<CefProcessMessage> message = CefProcessMessage::Create(kMessage);
        message->GetArgumentList()->SetString(0, arguments[0]->GetStringValue());
        message->GetArgumentList()->SetString(1, arguments[1]->GetStringValue());
        if (frame)
            frame->SendProcessMessage(PID_BROWSER, message);
        return true;
    }

private:
    IMPLEMENT_REFCOUNTING(PostFunction);
};

class PageFiles final : public CefSchemeHandlerFactory {
public:
    CefRefPtr<CefResourceHandler> Create(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, const CefString&, CefRefPtr<CefRequest> request) override
    {
        CefURLParts parts;
        CefParseURL(request->GetURL(), parts);
        const cef_uri_unescape_rule_t rules = static_cast<cef_uri_unescape_rule_t>(UU_SPACES | UU_PATH_SEPARATORS | UU_URL_SPECIAL_CHARS_EXCEPT_PATH_SEPARATORS);
        std::string path = CefURIDecode(CefString(&parts.path), true, rules).ToString();
        path.erase(0, path.find_first_not_of('/'));
        const bool allowed = path.find("..") == std::string::npos && files::fileExists(path);
        return new FileResponse(allowed ? files::readFile(path) : std::nullopt, mimeType(path));
    }

private:
    IMPLEMENT_REFCOUNTING(PageFiles);
};

class PageApplication final : public CefApp, public CefBrowserProcessHandler, public CefRenderProcessHandler {
public:
    CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override { return this; }
    CefRefPtr<CefRenderProcessHandler> GetRenderProcessHandler() override { return this; }

    void OnRegisterCustomSchemes(CefRawPtr<CefSchemeRegistrar> registrar) override
    {
        registrar->AddCustomScheme(kScheme, CEF_SCHEME_OPTION_STANDARD | CEF_SCHEME_OPTION_SECURE | CEF_SCHEME_OPTION_CORS_ENABLED | CEF_SCHEME_OPTION_FETCH_ENABLED);
    }

    void OnBeforeCommandLineProcessing(const CefString& process, CefRefPtr<CefCommandLine> line) override
    {
        if (!process.empty())
            return;
        for (const char* name : {"disable-gpu", "disable-gpu-compositing", "disable-background-networking", "disable-component-update", "disable-extensions"})
            line->AppendSwitch(name);
        line->AppendSwitchWithValue("autoplay-policy", "no-user-gesture-required");
        line->AppendSwitchWithValue("password-store", "basic");
    }

    void OnContextInitialized() override { CefRegisterSchemeHandlerFactory(kScheme, kHost, new PageFiles); }

    void OnContextCreated(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, CefRefPtr<CefV8Context> context) override
    {
        context->GetGlobal()->SetValue(kPostFunction, CefV8Value::CreateFunction(kPostFunction, new PostFunction), V8_PROPERTY_ATTRIBUTE_READONLY);
        CefRefPtr<CefV8Value> result;
        CefRefPtr<CefV8Exception> problem;
        context->Eval(bridgeScript(kTransport, kBuild), "beamng://local/bridge.js", 1, result, problem);
    }

private:
    IMPLEMENT_REFCOUNTING(PageApplication);
};

CefMainArgs programArguments(int argc, char** argv)
{
#ifdef _WIN32
    static_cast<void>(argc);
    static_cast<void>(argv);
    return CefMainArgs(GetModuleHandleW(nullptr));
#else
    return CefMainArgs(argc, argv);
#endif
}

SDL_SystemCursor cursorFor(cef_cursor_type_t type)
{
    static const std::map<cef_cursor_type_t, SDL_SystemCursor> cursors{
        {CT_HAND, SDL_SYSTEM_CURSOR_POINTER}, {CT_IBEAM, SDL_SYSTEM_CURSOR_TEXT}, {CT_CROSS, SDL_SYSTEM_CURSOR_CROSSHAIR},
        {CT_WAIT, SDL_SYSTEM_CURSOR_WAIT}, {CT_PROGRESS, SDL_SYSTEM_CURSOR_PROGRESS}, {CT_NOTALLOWED, SDL_SYSTEM_CURSOR_NOT_ALLOWED},
        {CT_MOVE, SDL_SYSTEM_CURSOR_MOVE}, {CT_COLUMNRESIZE, SDL_SYSTEM_CURSOR_EW_RESIZE}, {CT_ROWRESIZE, SDL_SYSTEM_CURSOR_NS_RESIZE},
        {CT_EASTWESTRESIZE, SDL_SYSTEM_CURSOR_EW_RESIZE}, {CT_NORTHSOUTHRESIZE, SDL_SYSTEM_CURSOR_NS_RESIZE}};
    const auto found = cursors.find(type);
    return found == cursors.end() ? SDL_SYSTEM_CURSOR_DEFAULT : found->second;
}

uint32_t modifierFlags(SDL_Keymod modifiers, SDL_MouseButtonFlags buttons)
{
    uint32_t flags = 0;
    const auto add = [&flags](bool active, uint32_t flag) { flags |= active ? flag : 0u; };
    add((modifiers & SDL_KMOD_SHIFT) != 0, EVENTFLAG_SHIFT_DOWN);
    add((modifiers & SDL_KMOD_CTRL) != 0, EVENTFLAG_CONTROL_DOWN);
    add((modifiers & SDL_KMOD_ALT) != 0, EVENTFLAG_ALT_DOWN);
    add((modifiers & SDL_KMOD_CAPS) != 0, EVENTFLAG_CAPS_LOCK_ON);
    add((modifiers & SDL_KMOD_NUM) != 0, EVENTFLAG_NUM_LOCK_ON);
    add((buttons & SDL_BUTTON_LMASK) != 0, EVENTFLAG_LEFT_MOUSE_BUTTON);
    add((buttons & SDL_BUTTON_MMASK) != 0, EVENTFLAG_MIDDLE_MOUSE_BUTTON);
    add((buttons & SDL_BUTTON_RMASK) != 0, EVENTFLAG_RIGHT_MOUSE_BUTTON);
    return flags;
}

int nativeKeyCode(const SDL_KeyboardEvent& key)
{
#ifdef _WIN32
    return static_cast<int>(static_cast<unsigned int>(key.raw & 0x1ff) << 16 | 1u);
#else
    return key.raw;
#endif
}

std::u16string wideText(const char* text)
{
    return CefString(text).ToString16();
}

}

class PageOverlay::Client final : public CefClient, public CefRenderHandler, public CefLifeSpanHandler, public CefLoadHandler, public CefRequestHandler,
                                  public CefDisplayHandler, public CefContextMenuHandler {
public:
    Client(SDL_Window* window, MessageHandler handler) : window_(window), handler_(std::move(handler)) {}

    CefRefPtr<CefRenderHandler> GetRenderHandler() override { return this; }
    CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
    CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }
    CefRefPtr<CefRequestHandler> GetRequestHandler() override { return this; }
    CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
    CefRefPtr<CefContextMenuHandler> GetContextMenuHandler() override { return this; }

    void open()
    {
        CefWindowInfo window;
        window.SetAsWindowless(0);
        CefBrowserSettings settings;
        settings.windowless_frame_rate = kFrameRate;
        settings.background_color = CefColorSetARGB(0, 0, 0, 0);
        CefBrowserHost::CreateBrowser(window, this, "about:blank", settings, nullptr, nullptr);
    }

    void close()
    {
        const Uint64 end = SDL_GetTicks() + kClosingTime;
        if (browser_)
            browser_->GetHost()->CloseBrowser(true);
        while (browser_ && SDL_GetTicks() < end) {
            CefDoMessageLoopWork();
            SDL_Delay(5);
        }
        handler_ = nullptr;
        for (const auto& [type, cursor] : cursors_)
            SDL_DestroyCursor(cursor);
        cursors_.clear();
    }

    void load(const std::string& address)
    {
        loaded_ = false;
        address_ = address;
        if (browser_)
            browser_->GetMainFrame()->LoadURL(address_);
    }

    bool loaded() const { return loaded_; }
    void execute(const std::string& code) { browser_->GetMainFrame()->ExecuteJavaScript(code, kOrigin, 1); }
    CefRefPtr<CefBrowserHost> host() const { return browser_ ? browser_->GetHost() : nullptr; }

    OverlayImage image() { return {pixels_.data(), width_, height_, std::exchange(changed_, false)}; }

    float scale() const
    {
        const float scale = SDL_GetWindowDisplayScale(window_);
        return scale > 0.0f ? scale : 1.0f;
    }

    CefMouseEvent mouseEvent(float x, float y) const
    {
        const float ratio = SDL_GetWindowPixelDensity(window_) / scale();
        CefMouseEvent event;
        event.x = static_cast<int>(x * ratio);
        event.y = static_cast<int>(y * ratio);
        event.modifiers = modifierFlags(SDL_GetModState(), SDL_GetMouseState(nullptr, nullptr));
        return event;
    }

    void GetViewRect(CefRefPtr<CefBrowser>, CefRect& rect) override
    {
        int width = 0;
        int height = 0;
        SDL_GetWindowSizeInPixels(window_, &width, &height);
        const float ratio = scale();
        rect = CefRect(0, 0, std::max(static_cast<int>(std::ceil(static_cast<float>(width) / ratio)), 1),
                       std::max(static_cast<int>(std::ceil(static_cast<float>(height) / ratio)), 1));
    }

    bool GetScreenInfo(CefRefPtr<CefBrowser> browser, CefScreenInfo& info) override
    {
        CefRect area;
        GetViewRect(browser, area);
        info.device_scale_factor = scale();
        info.rect = area;
        info.available_rect = area;
        info.depth = 24;
        info.depth_per_component = 8;
        return true;
    }

    bool GetScreenPoint(CefRefPtr<CefBrowser>, int x, int y, int& screenX, int& screenY) override
    {
        screenX = static_cast<int>(static_cast<float>(x) * scale());
        screenY = static_cast<int>(static_cast<float>(y) * scale());
        return true;
    }

    void OnPopupShow(CefRefPtr<CefBrowser> browser, bool shown) override
    {
        popup_.clear();
        if (!shown)
            browser->GetHost()->Invalidate(PET_VIEW);
    }

    void OnPopupSize(CefRefPtr<CefBrowser>, const CefRect& area) override
    {
        popupX_ = static_cast<int>(static_cast<float>(area.x) * scale());
        popupY_ = static_cast<int>(static_cast<float>(area.y) * scale());
    }

    void OnPaint(CefRefPtr<CefBrowser>, PaintElementType type, const RectList& areas, const void* buffer, int width, int height) override
    {
        const auto* source = static_cast<const unsigned char*>(buffer);
        if (type == PET_POPUP) {
            popup_.assign(source, source + sizeOf(width, height));
            popupWidth_ = width;
            popupHeight_ = height;
        } else if (width != width_ || height != height_) {
            width_ = width;
            height_ = height;
            pixels_.assign(source, source + sizeOf(width, height));
        } else {
            for (const CefRect& area : areas)
                copy(source, width, area, area.x, area.y);
        }
        if (!popup_.empty())
            copy(popup_.data(), popupWidth_, CefRect(0, 0, popupWidth_, popupHeight_), popupX_, popupY_);
        changed_ = true;
    }

    bool OnBeforePopup(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, int, const CefString& address, const CefString&, cef_window_open_disposition_t, bool byUser,
                       const CefPopupFeatures&, CefWindowInfo&, CefRefPtr<CefClient>&, CefBrowserSettings&, CefRefPtr<CefDictionaryValue>&, bool*) override
    {
        if (byUser)
            openOutside(address);
        return true;
    }

    void OnAfterCreated(CefRefPtr<CefBrowser> browser) override
    {
        browser_ = browser;
        browser->GetHost()->SetFocus(true);
        if (!address_.empty())
            load(address_);
    }

    void OnBeforeClose(CefRefPtr<CefBrowser>) override { browser_ = nullptr; }

    void OnLoadEnd(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, int) override
    {
        if (!frame->IsMain() || !startsWith(frame->GetURL(), kOrigin))
            return;
        loaded_ = true;
        browser->GetHost()->SetFocus(false);
        browser->GetHost()->SetFocus((SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS) != 0);
    }

    bool OnBeforeBrowse(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, CefRefPtr<CefRequest> request, bool byUser, bool) override
    {
        const std::string address = request->GetURL();
        if (startsWith(address, kOrigin) || startsWith(address, "about:"))
            return false;
        if (byUser)
            openOutside(address);
        return true;
    }

    bool OnCursorChange(CefRefPtr<CefBrowser>, CefCursorHandle, cef_cursor_type_t type, const CefCursorInfo&) override
    {
        const SDL_SystemCursor kind = cursorFor(type);
        SDL_Cursor*& cursor = cursors_[kind];
        if (!cursor)
            cursor = SDL_CreateSystemCursor(kind);
        SDL_SetCursor(cursor);
        return true;
    }

    bool OnConsoleMessage(CefRefPtr<CefBrowser>, cef_log_severity_t level, const CefString& message, const CefString& source, int line) override
    {
        if (level >= LOGSEVERITY_ERROR)
            log::warning("page: " + message.ToString() + " " + source.ToString() + ":" + std::to_string(line));
        return true;
    }

    void OnBeforeContextMenu(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, CefRefPtr<CefContextMenuParams>, CefRefPtr<CefMenuModel> menu) override { menu->Clear(); }

    bool OnProcessMessageReceived(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, CefProcessId, CefRefPtr<CefProcessMessage> message) override
    {
        if (message->GetName() != kMessage || !handler_)
            return false;
        const CefRefPtr<CefListValue> arguments = message->GetArgumentList();
        handler_(arguments->GetString(0), arguments->GetString(1));
        return true;
    }

private:
    static std::size_t sizeOf(int width, int height) { return static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * kBytesPerPixel; }

    void copy(const unsigned char* source, int sourceWidth, const CefRect& area, int toX, int toY)
    {
        const int left = std::max(-toX, 0);
        const int count = std::min(area.width, width_ - toX) - left;
        for (int row = std::max(-toY, 0); row < std::min(area.height, height_ - toY) && count > 0; ++row) {
            const std::size_t from = sizeOf(sourceWidth, area.y + row) + sizeOf(area.x + left, 1);
            const std::size_t to = sizeOf(width_, toY + row) + sizeOf(toX + left, 1);
            std::memcpy(pixels_.data() + to, source + from, sizeOf(count, 1));
        }
    }

    SDL_Window* window_;
    MessageHandler handler_;
    CefRefPtr<CefBrowser> browser_;
    std::string address_;
    std::vector<unsigned char> pixels_;
    std::vector<unsigned char> popup_;
    std::map<SDL_SystemCursor, SDL_Cursor*> cursors_;
    int width_ = 0;
    int height_ = 0;
    int popupX_ = 0;
    int popupY_ = 0;
    int popupWidth_ = 0;
    int popupHeight_ = 0;
    bool loaded_ = false;
    bool changed_ = false;

    IMPLEMENT_REFCOUNTING(Client);
};

int PageOverlay::runHelper(int argc, char** argv)
{
    return CefExecuteProcess(programArguments(argc, argv), new PageApplication, nullptr);
}

bool PageOverlay::start(int argc, char** argv, const std::string& programDirectory, const std::string& cacheDirectory)
{
    CefSettings settings;
    settings.no_sandbox = true;
    settings.windowless_rendering_enabled = true;
    settings.command_line_args_disabled = true;
    settings.log_severity = LOGSEVERITY_ERROR;
    CefString(&settings.root_cache_path) = cacheDirectory;
    CefString(&settings.log_file) = cacheDirectory + "/log.txt";
    CefString(&settings.resources_dir_path) = programDirectory;
    CefString(&settings.locales_dir_path) = programDirectory + "/locales";
    return CefInitialize(programArguments(argc, argv), settings, new PageApplication, nullptr);
}

void PageOverlay::stop()
{
    CefShutdown();
}

PageOverlay::PageOverlay(SDL_Window* window, MessageHandler handler) : window_(window), handler_(std::move(handler))
{
    const CefRefPtr<Client> client = new Client(window, [this](const std::string& kind, const std::string& text) { receive(kind, text); });
    client_ = std::shared_ptr<Client>(client.get(), [client](Client*) {});
    client_->open();
}

PageOverlay::~PageOverlay()
{
    client_->close();
}

void PageOverlay::load(const std::string& path)
{
    editingText_ = false;
    pending_.clear();
    client_->load(kOrigin + path);
}

void PageOverlay::run(const std::string& code)
{
    pending_.push_back(code);
}

void PageOverlay::update()
{
    CefDoMessageLoopWork();
    if (!client_->loaded() || pending_.empty())
        return;
    std::string batch;
    for (const std::string& code : std::exchange(pending_, {}))
        batch += "try{" + code + "\n}catch(e){console.error(e);}\n";
    client_->execute(batch);
}

void PageOverlay::resized()
{
    if (const CefRefPtr<CefBrowserHost> host = client_->host()) {
        host->NotifyScreenInfoChanged();
        host->WasResized();
    }
}

void PageOverlay::receive(const std::string& kind, const std::string& text)
{
    if (kind == "editing") {
        editingText_ = text == "1";
        if (editingText_)
            SDL_StartTextInput(window_);
        else
            SDL_StopTextInput(window_);
    } else if (kind == "error") {
        log::warning("page: " + text);
    } else {
        handler_(kind, text);
    }
}

OverlayImage PageOverlay::image()
{
    return client_->image();
}

void PageOverlay::handle(const SDL_Event& event)
{
    const CefRefPtr<CefBrowserHost> host = client_->host();
    if (!host)
        return;
    if (event.type == SDL_EVENT_MOUSE_MOTION) {
        host->SendMouseMoveEvent(client_->mouseEvent(event.motion.x, event.motion.y), false);
    } else if (event.type == SDL_EVENT_WINDOW_MOUSE_LEAVE) {
        host->SendMouseMoveEvent(client_->mouseEvent(-1.0f, -1.0f), true);
    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP) {
        const cef_mouse_button_type_t button = event.button.button == SDL_BUTTON_LEFT ? MBT_LEFT : event.button.button == SDL_BUTTON_MIDDLE ? MBT_MIDDLE : MBT_RIGHT;
        host->SendMouseClickEvent(client_->mouseEvent(event.button.x, event.button.y), button, !event.button.down, std::max<int>(event.button.clicks, 1));
    } else if (event.type == SDL_EVENT_MOUSE_WHEEL) {
        host->SendMouseWheelEvent(client_->mouseEvent(event.wheel.mouse_x, event.wheel.mouse_y), static_cast<int>(event.wheel.x * kWheelStep),
                                  static_cast<int>(event.wheel.y * kWheelStep));
    } else if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) {
        CefKeyEvent key;
        key.type = event.key.down ? KEYEVENT_RAWKEYDOWN : KEYEVENT_KEYUP;
        key.windows_key_code = pageKeyCode(event.key.scancode);
        key.native_key_code = nativeKeyCode(event.key);
        key.modifiers = modifierFlags(event.key.mod, 0);
        host->SendKeyEvent(key);
        if (event.key.down && event.key.scancode == SDL_SCANCODE_RETURN) {
            key.type = KEYEVENT_CHAR;
            key.character = key.unmodified_character = '\r';
            host->SendKeyEvent(key);
        }
    } else if (event.type == SDL_EVENT_TEXT_INPUT) {
        for (const char16_t character : wideText(event.text.text)) {
            CefKeyEvent key;
            key.type = KEYEVENT_CHAR;
            key.windows_key_code = character;
            key.character = key.unmodified_character = character;
            host->SendKeyEvent(key);
        }
    } else if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED || event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        host->SetFocus(event.type == SDL_EVENT_WINDOW_FOCUS_GAINED);
    }
}

}
