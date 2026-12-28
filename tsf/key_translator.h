#ifndef EZTSF_KEY_TRANSLATOR_H
#define EZTSF_KEY_TRANSLATOR_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "ezengine_core.h"

namespace ez75::tsf {

bool isPureModifierVk(UINT vk);

EzKeyEvent translateWinKeyToEzKeyEvent(WPARAM wParam, LPARAM lParam,
                                       const BYTE keyboardState[256], HKL hkl);

class ShiftTapDetector {
public:
    void onKeyDown(UINT vk);
    bool onKeyUp(UINT vk);
    void reset();

private:
    bool shiftDown_ = false;
    bool otherKeyPressed_ = false;
};

class LeftShiftOnlyTracker {
public:
    void onKeyDown(WPARAM wParam, LPARAM lParam, bool ctrlDown, bool altDown);
    bool consumeIfLeftShiftOnly();
    void reset();

private:
    bool leftShiftOnly_ = false;
};

} // namespace ez75::tsf

#endif
