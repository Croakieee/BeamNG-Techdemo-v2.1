#include "app/page_bridge.h"

#include <map>

namespace beamng {

namespace {

constexpr const char* kVersion = "2.1";

constexpr const char* kBridge = R"JS(
(function () {
    function post(kind, text) {
        @TRANSPORT@
    }
    window.beamng = {
        language: 'en-US',
        sendGameEngine: function (text) { post('script', text); },
        sendActiveObjectLua: function (text) { post('vehicle', text); },
        sendSystemLua: function (text) { post('system', text); },
        sendEngineLua: function (text) { post('engine', text); },
        runInPanel: function (code) {
            var frame = document.querySelector('iframe#content[src]');
            var panel = frame && frame.getAttribute('src') ? frame.contentWindow : window;
            panel.eval(code);
        },
        requestSteamInfo: function () {},
        requestVersionInfo: function () { setTimeout(function () { window.gotGameVersion('@VERSION@', '@BUILD@'); }, 0); },
        getCEFContextNo: function () { setTimeout(function () { window.gotCefContextNumber(0); }, 0); }
    };
    function editable(element) {
        return !!element && (element.isContentEditable || /^(textarea|select)$/i.test(element.tagName)
            || (/^input$/i.test(element.tagName) && /^(text|search|number|password|email|url)$/i.test(element.type)));
    }
    if (window !== window.top) {
        ['keydown', 'keyup'].forEach(function (kind) {
            document.addEventListener(kind, function (event) {
                var page = window.parent;
                if ((event.keyCode === 27 || event.keyCode === 112) && page.$)
                    page.$(page.document).trigger(page.$.Event(kind, { keyCode: event.keyCode }));
            });
        });
        document.addEventListener('DOMContentLoaded', function () {
            document.querySelectorAll('.breadcrumb').forEach(function (element) { element.style.display = 'none'; });
        });
    }
    document.addEventListener('focusin', function (event) { post('editing', editable(event.target) ? 1 : 0); });
    document.addEventListener('focusout', function () { post('editing', 0); });
    document.addEventListener('wheel', function (event) {
        for (var element = event.target; element && element !== document.body; element = element.parentElement) {
            if (element.scrollHeight > element.clientHeight && /auto|scroll/.test(getComputedStyle(element).overflowY))
                return;
        }
        post('zoom', event.deltaY);
    }, { passive: true });
    window.addEventListener('error', function (event) {
        post('error', event.message + ' ' + event.filename + ':' + event.lineno);
    });
})();
)JS";

constexpr const char* kOverlayWatch = R"JS(
(function () {
    function post(kind, text) {
        @TRANSPORT@
    }
    function shownArea(element) {
        var style = getComputedStyle(element);
        if (style.display === 'none' || style.visibility === 'hidden' || Number(style.opacity) === 0)
            return null;
        var box = element.getBoundingClientRect();
        var left = Math.max(Math.floor(box.left) - 4, 0), top = Math.max(Math.floor(box.top) - 4, 0);
        var right = Math.min(Math.ceil(box.right) + 4, innerWidth), bottom = Math.min(Math.ceil(box.bottom) + 4, innerHeight);
        return { left: left, top: top, right: right, bottom: bottom, empty: box.width < 1 || box.height < 1 || right <= left || bottom <= top };
    }
    function painted(element) {
        var style = getComputedStyle(element);
        return /^(canvas|img|svg|iframe|video)$/i.test(element.tagName) || style.backgroundImage !== 'none'
            || !/^(transparent|rgba\(\d+, \d+, \d+, 0\))$/.test(style.backgroundColor)
            || Array.prototype.some.call(element.childNodes, function (node) { return node.nodeType === 3 && /\S/.test(node.nodeValue); });
    }
    function collectAreas(element, areas) {
        if (/^(script|style|link)$/i.test(element.tagName))
            return;
        var area = shownArea(element);
        if (!area)
            return;
        if (!area.empty && painted(element)) {
            area.moving = /^canvas$/i.test(element.tagName) || !!element.querySelector('canvas');
            areas.push(area);
            if (getComputedStyle(element).overflow !== 'visible')
                return;
        }
        Array.prototype.forEach.call(element.children, function (child) { collectAreas(child, areas); });
    }
    function mergeAreas(areas) {
        for (var i = 0; i < areas.length; ++i) {
            for (var j = i + 1; j < areas.length; ++j) {
                var a = areas[i], b = areas[j];
                if (a.left > b.right + 24 || b.left > a.right + 24 || a.top > b.bottom + 24 || b.top > a.bottom + 24)
                    continue;
                areas[i] = { left: Math.min(a.left, b.left), top: Math.min(a.top, b.top), right: Math.max(a.right, b.right),
                             bottom: Math.max(a.bottom, b.bottom), moving: a.moving || b.moving };
                areas.splice(j, 1);
                i = -1;
                break;
            }
        }
        return areas;
    }
    function describeOverlay() {
        var areas = [];
        collectAreas(document.body, areas);
        mergeAreas(areas);
        var covered = areas.reduce(function (sum, area) { return sum + (area.right - area.left) * (area.bottom - area.top); }, 0);
        var opened = typeof dashboard !== 'undefined' && dashboard && dashboard.isShown && dashboard.isShown();
        post('regions', areas.map(function (area) {
            return [area.left, area.top, area.right - area.left, area.bottom - area.top, area.moving ? 1 : 0].join(' ');
        }).join(' '));
        post('busy', opened || covered > innerWidth * innerHeight * 0.4 ? 1 : 0);
    }
    if (window === window.top)
        window.addEventListener('load', function () { setInterval(describeOverlay, 200); });
})();
)JS";

std::string filled(std::string text, const std::string& name, const std::string& value)
{
    for (std::size_t at = text.find(name); at != std::string::npos; at = text.find(name, at + value.size()))
        text.replace(at, name.size(), value);
    return text;
}

}

std::string bridgeScript(const std::string& transport, const std::string& build)
{
    return filled(filled(filled(kBridge, "@TRANSPORT@", transport), "@VERSION@", kVersion), "@BUILD@", build);
}

std::string overlayWatchScript(const std::string& transport)
{
    return filled(kOverlayWatch, "@TRANSPORT@", transport);
}

std::string mimeType(const std::string& path)
{
    static const std::map<std::string, std::string> types{
        {"html", "text/html"}, {"js", "application/javascript"}, {"css", "text/css"}, {"json", "application/json"}, {"png", "image/png"},
        {"jpg", "image/jpeg"}, {"jpeg", "image/jpeg"}, {"gif", "image/gif"}, {"svg", "image/svg+xml"}, {"webm", "video/webm"},
        {"ogg", "audio/ogg"}, {"wav", "audio/wav"}, {"ttf", "font/ttf"}, {"otf", "font/otf"}, {"woff", "font/woff"}, {"woff2", "font/woff2"}};
    const auto found = types.find(path.substr(path.rfind('.') + 1));
    return found == types.end() ? "application/octet-stream" : found->second;
}

}
