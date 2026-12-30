#include "desktop/key_names.h"

#include <map>

namespace beamng {

namespace {

struct Key {
    std::string name;
    int pageCode = 0;
};

std::map<SDL_Scancode, Key> createKeys()
{
    std::map<SDL_Scancode, Key> keys{
        {SDL_SCANCODE_0, {"0", '0'}}, {SDL_SCANCODE_KP_0, {"numpad0", 0x60}},
        {SDL_SCANCODE_KP_PLUS, {"numpadadd", 0x6B}}, {SDL_SCANCODE_KP_MINUS, {"numpadminus", 0x6D}},
        {SDL_SCANCODE_KP_MULTIPLY, {"numpadmult", 0x6A}}, {SDL_SCANCODE_KP_DIVIDE, {"numpaddivide", 0x6F}},
        {SDL_SCANCODE_KP_PERIOD, {"numpaddecimal", 0x6E}}, {SDL_SCANCODE_KP_ENTER, {"numpadenter", 0x0D}},
        {SDL_SCANCODE_COMMA, {"comma", 0xBC}}, {SDL_SCANCODE_PERIOD, {"period", 0xBE}}, {SDL_SCANCODE_SLASH, {"slash", 0xBF}},
        {SDL_SCANCODE_MINUS, {"minus", 0xBD}}, {SDL_SCANCODE_EQUALS, {"equals", 0xBB}}, {SDL_SCANCODE_LEFTBRACKET, {"lbracket", 0xDB}},
        {SDL_SCANCODE_RIGHTBRACKET, {"rbracket", 0xDD}}, {SDL_SCANCODE_BACKSLASH, {"backslash", 0xDC}},
        {SDL_SCANCODE_SEMICOLON, {"semicolon", 0xBA}}, {SDL_SCANCODE_APOSTROPHE, {"apostrophe", 0xDE}}, {SDL_SCANCODE_GRAVE, {"tilde", 0xC0}},
        {SDL_SCANCODE_RETURN, {"enter", 0x0D}}, {SDL_SCANCODE_TAB, {"tab", 0x09}}, {SDL_SCANCODE_SPACE, {"space", 0x20}},
        {SDL_SCANCODE_BACKSPACE, {"backspace", 0x08}}, {SDL_SCANCODE_DELETE, {"delete", 0x2E}}, {SDL_SCANCODE_ESCAPE, {"escape", 0x1B}},
        {SDL_SCANCODE_LEFT, {"left", 0x25}}, {SDL_SCANCODE_UP, {"up", 0x26}}, {SDL_SCANCODE_RIGHT, {"right", 0x27}}, {SDL_SCANCODE_DOWN, {"down", 0x28}},
        {SDL_SCANCODE_HOME, {"home", 0x24}}, {SDL_SCANCODE_END, {"end", 0x23}}, {SDL_SCANCODE_PAGEUP, {"pageup", 0x21}},
        {SDL_SCANCODE_PAGEDOWN, {"pagedown", 0x22}}, {SDL_SCANCODE_INSERT, {"insert", 0x2D}}, {SDL_SCANCODE_LSHIFT, {"lshift", 0x10}},
        {SDL_SCANCODE_RSHIFT, {"rshift", 0x10}}, {SDL_SCANCODE_LCTRL, {"lcontrol", 0x11}}, {SDL_SCANCODE_RCTRL, {"rcontrol", 0x11}},
        {SDL_SCANCODE_LALT, {"lalt", 0x12}}, {SDL_SCANCODE_RALT, {"ralt", 0x12}}};
    const auto addRow = [&keys](SDL_Scancode first, int count, const std::string& prefix, int number, int pageCode) {
        for (int i = 0; i < count; ++i)
            keys[static_cast<SDL_Scancode>(first + i)] = {prefix + std::to_string(number + i), pageCode + i};
    };
    for (int i = 0; i < 26; ++i)
        keys[static_cast<SDL_Scancode>(SDL_SCANCODE_A + i)] = {std::string(1, static_cast<char>('a' + i)), 'A' + i};
    addRow(SDL_SCANCODE_1, 9, "", 1, '1');
    addRow(SDL_SCANCODE_KP_1, 9, "numpad", 1, 0x61);
    addRow(SDL_SCANCODE_F1, 12, "f", 1, 0x70);
    return keys;
}

const Key& keyFor(SDL_Scancode code)
{
    static const std::map<SDL_Scancode, Key> keys = createKeys();
    static const Key unknown;
    const auto found = keys.find(code);
    return found == keys.end() ? unknown : found->second;
}

}

std::string keyName(SDL_Scancode key)
{
    return keyFor(key).name;
}

int pageKeyCode(SDL_Scancode key)
{
    return keyFor(key).pageCode;
}

std::string modifierNames(SDL_Keymod modifiers)
{
    std::string names;
    const auto add = [&](SDL_Keymod modifier, const char* name) {
        if ((modifiers & modifier) != 0)
            names += (names.empty() ? "" : "-") + std::string(name);
    };
    add(SDL_KMOD_SHIFT, "shift");
    add(SDL_KMOD_CTRL, "ctrl");
    add(SDL_KMOD_ALT, "alt");
    return names;
}

}
