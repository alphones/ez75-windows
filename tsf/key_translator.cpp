#include "key_translator.h"

#include <cstring>

namespace ez75::tsf {

namespace {

bool isShiftVk(UINT vk) {
    return vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT;
}

bool isKeyDownState(const BYTE keyboardState[256], UINT vk) {
    return (keyboardState[vk] & 0x80) != 0;
}

} // namespace

bool isPureModifierVk(UINT vk) {
    switch (vk) {
    case VK_SHIFT:
    case VK_LSHIFT:
    case VK_RSHIFT:
    case VK_CONTROL:
    case VK_LCONTROL:
    case VK_RCONTROL:
    case VK_MENU:
    case VK_LMENU:
    case VK_RMENU:
    case VK_LWIN:
    case VK_RWIN:
    case VK_CAPITAL:
        return true;
    default:
        return false;
    }
}

EzKeyEvent translateWinKeyToEzKeyEvent(WPARAM wParam, LPARAM lParam,
                                       const BYTE keyboardState[256], HKL hkl) {
    EzKeyEvent ev;
    const UINT vk = static_cast<UINT>(wParam);

    ev.shift = isKeyDownState(keyboardState, VK_SHIFT) ||
               isKeyDownState(keyboardState, VK_LSHIFT) ||
               isKeyDownState(keyboardState, VK_RSHIFT);
    ev.ctrl = isKeyDownState(keyboardState, VK_CONTROL) ||
              isKeyDownState(keyboardState, VK_LCONTROL) ||
              isKeyDownState(keyboardState, VK_RCONTROL);
    ev.alt = isKeyDownState(keyboardState, VK_MENU) ||
             isKeyDownState(keyboardState, VK_LMENU) ||
             isKeyDownState(keyboardState, VK_RMENU) ||
             ((lParam & (1L << 29)) != 0);
    ev.win = isKeyDownState(keyboardState, VK_LWIN) ||
             isKeyDownState(keyboardState, VK_RWIN);

    switch (vk) {
    case VK_SPACE:
        ev.special = EzKeyEvent::SpecialKey::Space;
        return ev;
    case VK_RETURN:
        ev.special = EzKeyEvent::SpecialKey::Enter;
        return ev;
    case VK_BACK:
        ev.special = EzKeyEvent::SpecialKey::BackSpace;
        return ev;
    case VK_ESCAPE:
        ev.special = EzKeyEvent::SpecialKey::Escape;
        return ev;
    case VK_TAB:
        ev.special = EzKeyEvent::SpecialKey::Tab;
        return ev;
    case VK_LEFT:
        ev.special = EzKeyEvent::SpecialKey::Left;
        return ev;
    case VK_RIGHT:
        ev.special = EzKeyEvent::SpecialKey::Right;
        return ev;
    case VK_UP:
        ev.special = EzKeyEvent::SpecialKey::Up;
        return ev;
    case VK_DOWN:
        ev.special = EzKeyEvent::SpecialKey::Down;
        return ev;
    case VK_PRIOR:
        ev.special = EzKeyEvent::SpecialKey::PageUp;
        return ev;
    case VK_NEXT:
        ev.special = EzKeyEvent::SpecialKey::PageDown;
        return ev;
    default:
        break;
    }

    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) {
        ev.numpadDigit = static_cast<int>(vk - VK_NUMPAD0);
        ev.unicode = 0;
        return ev;
    }

    if (isPureModifierVk(vk)) {
        return ev;
    }

    BYTE tempState[256];
    std::memcpy(tempState, keyboardState, sizeof(tempState));

    // When Alt is held without Ctrl/Win, clear Ctrl/Alt bits so ToUnicodeEx
    // resolves Alt+1..9/0 to ASCII digit characters for quick selection.
    // Also clear Ctrl for the 4 unambiguous sentence punctuation shortcuts
    // (Ctrl+, / Ctrl+. / Ctrl+; / Ctrl+') while preserving ev.ctrl = true.
    const bool isCtrlPunctVk =
        ev.ctrl && !ev.alt && !ev.win &&
        (vk == VK_OEM_COMMA || vk == VK_OEM_PERIOD || vk == VK_OEM_1 ||
         vk == VK_OEM_7);
    if ((ev.alt && !ev.ctrl && !ev.win) || isCtrlPunctVk) {
        tempState[VK_CONTROL] = 0;
        tempState[VK_LCONTROL] = 0;
        tempState[VK_RCONTROL] = 0;
        tempState[VK_MENU] = 0;
        tempState[VK_LMENU] = 0;
        tempState[VK_RMENU] = 0;
    }

    const UINT scanCode = static_cast<UINT>((lParam >> 16) & 0xFF);
    wchar_t wbuf[8]{};
    // Flag bit 2 (1 << 2): Do not change keyboard/dead-key state (Win10 1604+)
    const int chars = ToUnicodeEx(vk, scanCode, tempState, wbuf, 8, 1u << 2, hkl);
    if (chars > 0) {
        const wchar_t wc0 = wbuf[0];
        if (wc0 >= 0xD800 && wc0 <= 0xDBFF && chars >= 2 &&
            wbuf[1] >= 0xDC00 && wbuf[1] <= 0xDFFF) {
            ev.unicode = 0x10000u +
                         ((static_cast<uint32_t>(wc0 - 0xD800) << 10) |
                          static_cast<uint32_t>(wbuf[1] - 0xDC00));
        } else {
            ev.unicode = static_cast<uint32_t>(wc0);
        }
    }

    return ev;
}

void ShiftTapDetector::onKeyDown(UINT vk) {
    if (isShiftVk(vk)) {
        if (!shiftDown_) {
            shiftDown_ = true;
            otherKeyPressed_ = false;
        }
    } else if (shiftDown_) {
        otherKeyPressed_ = true;
    }
}

bool ShiftTapDetector::onKeyUp(UINT vk) {
    if (!isShiftVk(vk)) {
        return false;
    }
    const bool wasCleanTap = shiftDown_ && !otherKeyPressed_;
    shiftDown_ = false;
    otherKeyPressed_ = false;
    return wasCleanTap;
}

void ShiftTapDetector::reset() {
    shiftDown_ = false;
    otherKeyPressed_ = false;
}

void LeftShiftOnlyTracker::onKeyDown(WPARAM wParam, LPARAM lParam,
                                     bool ctrlDown, bool altDown) {
    const UINT vk = static_cast<UINT>(wParam);
    const UINT scanCode = static_cast<UINT>((lParam >> 16) & 0xFF);
    const bool isRepeat = (lParam & 0x40000000) != 0;

    if (vk == VK_SHIFT || vk == VK_LSHIFT) {
        if (scanCode == 0x36) {
            // Right Shift
            leftShiftOnly_ = false;
        } else if (!isRepeat) {
            leftShiftOnly_ = (!ctrlDown && !altDown);
        } else if (ctrlDown || altDown) {
            leftShiftOnly_ = false;
        }
    } else {
        leftShiftOnly_ = false;
    }
}

bool LeftShiftOnlyTracker::consumeIfLeftShiftOnly() {
    const bool was = leftShiftOnly_;
    leftShiftOnly_ = false;
    return was;
}

void LeftShiftOnlyTracker::reset() { leftShiftOnly_ = false; }

} // namespace ez75::tsf
