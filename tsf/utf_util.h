#ifndef EZTSF_UTF_UTIL_H
#define EZTSF_UTF_UTIL_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>

#include <string>
#include <string_view>

namespace ez75::tsf {

inline std::wstring utf8ToWide(std::string_view utf8) {
    if (utf8.empty()) {
        return {};
    }
    const int len = MultiByteToWideChar(
        CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (len <= 0) {
        return {};
    }
    std::wstring wide(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()),
                        wide.data(), len);
    return wide;
}

inline std::string wideToUtf8(std::wstring_view wide) {
    if (wide.empty()) {
        return {};
    }
    const int len = WideCharToMultiByte(
        CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0,
        nullptr, nullptr);
    if (len <= 0) {
        return {};
    }
    std::string utf8(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()),
                        utf8.data(), len, nullptr, nullptr);
    return utf8;
}

inline bool fileExistsW(const std::wstring &path) {
    const DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES &&
           (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

inline std::wstring getModuleFilePath(HMODULE hMod) {
    std::wstring buf(MAX_PATH, L'\0');
    while (true) {
        const DWORD copied = GetModuleFileNameW(
            hMod, buf.data(), static_cast<DWORD>(buf.size()));
        if (copied == 0) {
            return {};
        }
        if (copied < buf.size()) {
            buf.resize(copied);
            return buf;
        }
        if (buf.size() >= 32768) {
            return {};
        }
        buf.resize(buf.size() * 2);
    }
}

inline std::wstring getParentDir(const std::wstring &path) {
    const size_t pos = path.find_last_of(L"\\/");
    if (pos == std::wstring::npos) {
        return {};
    }
    return path.substr(0, pos);
}

inline std::wstring getEnvVarW(const wchar_t *name) {
    const DWORD needed = GetEnvironmentVariableW(name, nullptr, 0);
    if (needed == 0) {
        return {};
    }
    std::wstring val(needed, L'\0');
    const DWORD written = GetEnvironmentVariableW(name, val.data(), needed);
    if (written == 0) {
        return {};
    }
    val.resize(written);
    return val;
}

inline std::string resolveDictDir(HMODULE hMod) {
    auto hasMainDict = [](const std::wstring &dir) -> bool {
        if (dir.empty()) {
            return false;
        }
        return fileExistsW(dir + L"\\ez75-main.ezdict");
    };

    const std::wstring dllDir = getParentDir(getModuleFilePath(hMod));
    if (!dllDir.empty()) {
        const std::wstring c1 = dllDir + L"\\data";
        if (hasMainDict(c1)) {
            return wideToUtf8(c1);
        }
        const std::wstring parent = getParentDir(dllDir);
        if (!parent.empty()) {
            const std::wstring c2 = parent + L"\\data";
            if (hasMainDict(c2)) {
                return wideToUtf8(c2);
            }
        }
    }

    const std::wstring pf64 = getEnvVarW(L"ProgramW6432");
    if (!pf64.empty()) {
        const std::wstring c3 = pf64 + L"\\Ez75\\data";
        if (hasMainDict(c3)) {
            return wideToUtf8(c3);
        }
    }

    const std::wstring pf = getEnvVarW(L"ProgramFiles");
    if (!pf.empty()) {
        const std::wstring c4 = pf + L"\\Ez75\\data";
        if (hasMainDict(c4)) {
            return wideToUtf8(c4);
        }
    }

    return {};
}

inline bool isAppContainerProcess() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        return false;
    }
    DWORD isAppContainer = 0;
    DWORD len = 0;
    const BOOL ok = GetTokenInformation(
        token, static_cast<TOKEN_INFORMATION_CLASS>(29 /* TokenIsAppContainer */),
        &isAppContainer, sizeof(isAppContainer), &len);
    CloseHandle(token);
    return ok && isAppContainer != 0;
}

inline std::string resolveUserDataDir() {
    // Prefer %USERPROFILE%\AppData\Local\Ez75 so AppContainer/UWP processes can
    // share the same directory as desktop processes once ACL is granted.
    const std::wstring profile = getEnvVarW(L"USERPROFILE");
    if (!profile.empty()) {
        const std::wstring sharedDir = profile + L"\\AppData\\Local\\Ez75";
        if (!isAppContainerProcess() ||
            GetFileAttributesW(sharedDir.c_str()) != INVALID_FILE_ATTRIBUTES) {
            return wideToUtf8(sharedDir);
        }
    }

    PWSTR localAppData = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr,
                                       &localAppData)) &&
        localAppData != nullptr) {
        std::wstring dir = localAppData;
        CoTaskMemFree(localAppData);
        dir += L"\\Ez75";
        return wideToUtf8(dir);
    }
    return {};
}

inline std::string resolveLearningPath() {
    const std::string dir = resolveUserDataDir();
    return dir.empty() ? std::string{} : (dir + "\\ez75-learning.tsv");
}

inline std::string resolveSettingsPath() {
    const std::string dir = resolveUserDataDir();
    return dir.empty() ? std::string{} : (dir + "\\settings.json");
}

inline std::wstring resolveSettingsExePath(HMODULE hMod) {
    const std::wstring dllDir = getParentDir(getModuleFilePath(hMod));
    if (!dllDir.empty()) {
        const std::wstring c1 = dllDir + L"\\ezsettings.exe";
        if (fileExistsW(c1)) {
            return c1;
        }
        const std::wstring parent = getParentDir(dllDir);
        if (!parent.empty()) {
            const std::wstring c2 = parent + L"\\ezsettings.exe";
            if (fileExistsW(c2)) {
                return c2;
            }
        }
    }

    const std::wstring pf64 = getEnvVarW(L"ProgramW6432");
    if (!pf64.empty()) {
        const std::wstring c3 = pf64 + L"\\Ez75\\ezsettings.exe";
        if (fileExistsW(c3)) {
            return c3;
        }
    }

    const std::wstring pf = getEnvVarW(L"ProgramFiles");
    if (!pf.empty()) {
        const std::wstring c4 = pf + L"\\Ez75\\ezsettings.exe";
        if (fileExistsW(c4)) {
            return c4;
        }
    }

    return {};
}

} // namespace ez75::tsf

#endif
