#include "app/key_names.h"

#include <Carbon/Carbon.h>

#include <map>

namespace beamng {

std::string keyName(unsigned short keyCode)
{
    static const std::map<unsigned short, std::string> names{
        {kVK_ANSI_A, "a"}, {kVK_ANSI_B, "b"}, {kVK_ANSI_C, "c"}, {kVK_ANSI_D, "d"}, {kVK_ANSI_E, "e"}, {kVK_ANSI_F, "f"},
        {kVK_ANSI_G, "g"}, {kVK_ANSI_H, "h"}, {kVK_ANSI_I, "i"}, {kVK_ANSI_J, "j"}, {kVK_ANSI_K, "k"}, {kVK_ANSI_L, "l"},
        {kVK_ANSI_M, "m"}, {kVK_ANSI_N, "n"}, {kVK_ANSI_O, "o"}, {kVK_ANSI_P, "p"}, {kVK_ANSI_Q, "q"}, {kVK_ANSI_R, "r"},
        {kVK_ANSI_S, "s"}, {kVK_ANSI_T, "t"}, {kVK_ANSI_U, "u"}, {kVK_ANSI_V, "v"}, {kVK_ANSI_W, "w"}, {kVK_ANSI_X, "x"},
        {kVK_ANSI_Y, "y"}, {kVK_ANSI_Z, "z"}, {kVK_ANSI_0, "0"}, {kVK_ANSI_1, "1"}, {kVK_ANSI_2, "2"}, {kVK_ANSI_3, "3"},
        {kVK_ANSI_4, "4"}, {kVK_ANSI_5, "5"}, {kVK_ANSI_6, "6"}, {kVK_ANSI_7, "7"}, {kVK_ANSI_8, "8"}, {kVK_ANSI_9, "9"},
        {kVK_ANSI_Keypad0, "numpad0"}, {kVK_ANSI_Keypad1, "numpad1"}, {kVK_ANSI_Keypad2, "numpad2"}, {kVK_ANSI_Keypad3, "numpad3"},
        {kVK_ANSI_Keypad4, "numpad4"}, {kVK_ANSI_Keypad5, "numpad5"}, {kVK_ANSI_Keypad6, "numpad6"}, {kVK_ANSI_Keypad7, "numpad7"},
        {kVK_ANSI_Keypad8, "numpad8"}, {kVK_ANSI_Keypad9, "numpad9"}, {kVK_ANSI_KeypadPlus, "numpadadd"},
        {kVK_ANSI_KeypadMinus, "numpadminus"}, {kVK_ANSI_KeypadMultiply, "numpadmult"}, {kVK_ANSI_KeypadDivide, "numpaddivide"},
        {kVK_ANSI_KeypadDecimal, "numpaddecimal"}, {kVK_ANSI_KeypadEnter, "numpadenter"}, {kVK_ANSI_Comma, "comma"},
        {kVK_ANSI_Period, "period"}, {kVK_ANSI_Slash, "slash"}, {kVK_ANSI_Minus, "minus"}, {kVK_ANSI_Equal, "equals"},
        {kVK_ANSI_LeftBracket, "lbracket"}, {kVK_ANSI_RightBracket, "rbracket"}, {kVK_ANSI_Backslash, "backslash"},
        {kVK_ANSI_Semicolon, "semicolon"}, {kVK_ANSI_Quote, "apostrophe"}, {kVK_ANSI_Grave, "tilde"}, {kVK_Return, "enter"},
        {kVK_Tab, "tab"}, {kVK_Space, "space"}, {kVK_Delete, "backspace"}, {kVK_ForwardDelete, "delete"}, {kVK_Escape, "escape"},
        {kVK_LeftArrow, "left"}, {kVK_RightArrow, "right"}, {kVK_UpArrow, "up"}, {kVK_DownArrow, "down"}, {kVK_Home, "home"},
        {kVK_End, "end"}, {kVK_PageUp, "pageup"}, {kVK_PageDown, "pagedown"}, {kVK_Help, "insert"}, {kVK_F1, "f1"}, {kVK_F2, "f2"},
        {kVK_F3, "f3"}, {kVK_F4, "f4"}, {kVK_F5, "f5"}, {kVK_F6, "f6"}, {kVK_F7, "f7"}, {kVK_F8, "f8"}, {kVK_F9, "f9"},
        {kVK_F10, "f10"}, {kVK_F11, "f11"}, {kVK_F12, "f12"}, {kVK_Shift, "lshift"}, {kVK_RightShift, "rshift"},
        {kVK_Control, "lcontrol"}, {kVK_RightControl, "rcontrol"}, {kVK_Option, "lalt"}, {kVK_RightOption, "ralt"}};
    const auto found = names.find(keyCode);
    return found == names.end() ? std::string{} : found->second;
}

std::string modifierNames(NSEventModifierFlags flags)
{
    std::string names;
    const auto add = [&](NSEventModifierFlags flag, const char* name) {
        if ((flags & flag) != 0)
            names += (names.empty() ? "" : "-") + std::string(name);
    };
    add(NSEventModifierFlagShift, "shift");
    add(NSEventModifierFlagControl, "ctrl");
    add(NSEventModifierFlagOption, "alt");
    return names;
}

}
