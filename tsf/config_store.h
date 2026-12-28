#ifndef EZTSF_CONFIG_STORE_H
#define EZTSF_CONFIG_STORE_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "ezengine_core.h"

#include <string>

namespace ez75::tsf {

enum class ToggleKeyMode { Both, Shift, CtrlSpace, None };

struct EzWindowsSettings {
    ez75::EzConfigData core;
    ToggleKeyMode toggleKey = ToggleKeyMode::Both;
};

bool loadSettings(const std::string &utf8Path, EzWindowsSettings &out,
                  FILETIME *outMtime = nullptr);

bool saveSettings(const std::string &utf8Path,
                  const EzWindowsSettings &settings,
                  FILETIME *outMtime = nullptr);

bool reloadSettingsIfChanged(const std::string &utf8Path, FILETIME &inOutMtime,
                             EzWindowsSettings &inOutSettings);

} // namespace ez75::tsf

#endif
