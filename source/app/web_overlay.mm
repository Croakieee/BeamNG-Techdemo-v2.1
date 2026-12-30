#include "app/web_overlay.h"

#include "app/page_bridge.h"
#include "platform/file_system.h"
#include "platform/log.h"

#include <utility>

namespace {

constexpr const char* kScheme = "beamng";
constexpr const char* kOrigin = "beamng://local";
constexpr const char* kExternalPrefix = "http-external://";
constexpr const char* kBuild = "macOS";
constexpr const char* kTransport = "window.webkit.messageHandlers.beamng.postMessage({ kind: kind, text: String(text) });";

NSString* toText(const std::string& text)
{
    return [NSString stringWithUTF8String:text.c_str()] ?: @"";
}

}

@interface WebOverlayDelegate : NSObject <WKNavigationDelegate, WKScriptMessageHandler, WKURLSchemeHandler, WKUIDelegate>
@property(nonatomic, assign) beamng::WebOverlay* owner;
@end

@implementation WebOverlayDelegate

- (void)webView:(WKWebView*)webView didFinishNavigation:(WKNavigation*)navigation
{
    self.owner->pageLoaded();
}

- (void)webView:(WKWebView*)webView
    decidePolicyForNavigationAction:(WKNavigationAction*)action
                    decisionHandler:(void (^)(WKNavigationActionPolicy))decide
{
    NSString* address = action.request.URL.absoluteString;
    if ([address hasPrefix:toText(std::string(kScheme) + ":")] || [address hasPrefix:@"about:"]) {
        decide(WKNavigationActionPolicyAllow);
        return;
    }
    decide(WKNavigationActionPolicyCancel);
    if ([address hasPrefix:toText(kExternalPrefix)])
        address = [@"http://" stringByAppendingString:[address substringFromIndex:std::string(kExternalPrefix).size()]];
    NSURL* url = [NSURL URLWithString:address];
    if (action.navigationType == WKNavigationTypeLinkActivated && ([url.scheme isEqualToString:@"http"] || [url.scheme isEqualToString:@"https"]))
        [NSWorkspace.sharedWorkspace openURL:url];
}

- (void)userContentController:(WKUserContentController*)controller didReceiveScriptMessage:(WKScriptMessage*)message
{
    if (![message.body isKindOfClass:NSDictionary.class])
        return;
    NSDictionary* body = message.body;
    self.owner->receive([body[@"kind"] description].UTF8String, [body[@"text"] description].UTF8String);
}

- (void)webView:(WKWebView*)webView startURLSchemeTask:(id<WKURLSchemeTask>)task
{
    const std::string path = [task.request.URL.path hasPrefix:@"/"] ? [task.request.URL.path substringFromIndex:1].UTF8String : "";
    const std::optional<std::string> content = path.find("..") == std::string::npos && beamng::files::fileExists(path)
                                             ? beamng::files::readFile(path) : std::nullopt;
    NSDictionary* headers = @{@"Content-Type" : toText(beamng::mimeType(path)), @"Cache-Control" : @"no-cache"};
    NSHTTPURLResponse* response = [[NSHTTPURLResponse alloc] initWithURL:task.request.URL statusCode:content ? 200 : 404 HTTPVersion:@"HTTP/1.1" headerFields:headers];
    [task didReceiveResponse:response];
    if (content)
        [task didReceiveData:[NSData dataWithBytes:content->data() length:content->size()]];
    [task didFinish];
}

- (void)webView:(WKWebView*)webView stopURLSchemeTask:(id<WKURLSchemeTask>)task
{
}

@end

namespace beamng {

WebOverlay::WebOverlay(NSRect frame, id<MTLDevice> device, MessageHandler handler) : handler_(std::move(handler))
{
    delegate_ = [WebOverlayDelegate new];
    delegate_.owner = this;
    WKWebViewConfiguration* configuration = [WKWebViewConfiguration new];
    [configuration setURLSchemeHandler:delegate_ forURLScheme:toText(kScheme)];
    configuration.mediaTypesRequiringUserActionForPlayback = WKAudiovisualMediaTypeNone;
    [configuration.userContentController addScriptMessageHandler:delegate_ name:@"beamng"];
    [configuration.userContentController addUserScript:[[WKUserScript alloc] initWithSource:toText(bridgeScript(kTransport, kBuild) + overlayWatchScript(kTransport))
                                                                               injectionTime:WKUserScriptInjectionTimeAtDocumentStart
                                                                            forMainFrameOnly:NO]];
    view_ = [[WKWebView alloc] initWithFrame:frame configuration:configuration];
    view_.navigationDelegate = delegate_;
    view_.UIDelegate = delegate_;
    view_.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    [view_ setValue:@NO forKey:@"drawsBackground"];
    mirror_ = std::make_unique<OverlayMirror>(view_, device);
}

void WebOverlay::load(const std::string& path)
{
    loaded_ = false;
    editingText_ = false;
    pending_.clear();
    mirror_->reset();
    [view_ loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:toText(kOrigin + path)]]];
}

void WebOverlay::run(const std::string& code)
{
    pending_.push_back(code);
}

void WebOverlay::flush(bool playing, double now)
{
    const bool sending = mirror_->wantsPage(now);
    mirror_->update(playing && loaded_ && !editingText_, now);
    if (!loaded_ || pending_.empty() || !sending)
        return;
    std::string batch;
    for (const std::string& code : std::exchange(pending_, {}))
        batch += "try{" + code + "\n}catch(e){console.error(e);}\n";
    [view_ evaluateJavaScript:toText(batch + "0") completionHandler:nil];
}

void WebOverlay::pageLoaded()
{
    loaded_ = true;
}

void WebOverlay::receive(const std::string& kind, const std::string& text)
{
    if (kind == "editing")
        editingText_ = text == "1";
    else if (kind == "regions")
        mirror_->setRegions(text);
    else if (kind == "busy")
        mirror_->setBusy(text == "1");
    else if (kind == "error")
        log::warning("page: " + text);
    else
        handler_(kind, text);
}

}
