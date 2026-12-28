#include "learning_sync.h"

#include "utf_util.h"

#include <aclapi.h>
#include <sddl.h>

#include <filesystem>

namespace ez75::tsf {

namespace {

constexpr wchar_t kLearningMutexName[] = L"Local\\Ez75LearningMutex";
constexpr DWORD kMutexTimeoutMs = 500;

class ScopedNamedMutex {
public:
    explicit ScopedNamedMutex(const wchar_t *name) {
        handle_ = CreateMutexW(nullptr, FALSE, name);
        if (handle_ != nullptr) {
            const DWORD rc = WaitForSingleObject(handle_, kMutexTimeoutMs);
            acquired_ = (rc == WAIT_OBJECT_0 || rc == WAIT_ABANDONED);
        }
    }

    ~ScopedNamedMutex() {
        if (handle_ != nullptr) {
            if (acquired_) {
                ReleaseMutex(handle_);
            }
            CloseHandle(handle_);
        }
    }

    ScopedNamedMutex(const ScopedNamedMutex &) = delete;
    ScopedNamedMutex &operator=(const ScopedNamedMutex &) = delete;

private:
    HANDLE handle_ = nullptr;
    bool acquired_ = false;
};

bool getFileMtime(const std::wstring &widePath, FILETIME &outMtime) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(widePath.c_str(), GetFileExInfoStandard, &data)) {
        outMtime = {};
        return false;
    }
    outMtime = data.ftLastWriteTime;
    return true;
}

} // namespace

bool syncLoadLearning(const std::string &utf8Path,
                      ez75::EzLearningStore &store, FILETIME &outMtime) {
    outMtime = {};
    if (utf8Path.empty()) {
        return false;
    }
    ScopedNamedMutex lock(kLearningMutexName);
    const std::wstring targetW = utf8ToWide(utf8Path);
    getFileMtime(targetW, outMtime);
    return store.load(utf8Path);
}

bool syncSaveLearning(const std::string &utf8Path,
                      ez75::EzLearningStore &store, FILETIME &inOutMtime) {
    if (utf8Path.empty() || !store.isDirty()) {
        return true;
    }

    ScopedNamedMutex lock(kLearningMutexName);
    const std::wstring targetW = utf8ToWide(utf8Path);

    FILETIME diskMtime{};
    const bool diskExists = getFileMtime(targetW, diskMtime);
    if (diskExists && CompareFileTime(&diskMtime, &inOutMtime) != 0) {
        EzLearningStore diskStore;
        if (diskStore.load(utf8Path)) {
            store.mergeFrom(diskStore);
        }
    }

    const std::string tmpUtf8 =
        utf8Path + ".tmp." + std::to_string(GetCurrentProcessId());
    if (!store.writeTsvFile(tmpUtf8)) {
        return false;
    }

    const std::wstring tmpW = utf8ToWide(tmpUtf8);
    if (!MoveFileExW(tmpW.c_str(), targetW.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmpW.c_str());
        return false;
    }

    getFileMtime(targetW, inOutMtime);
    store.markClean();
    return true;
}

bool grantAppContainerUserDataAcl(const std::wstring &dirPath) {
    if (dirPath.empty()) {
        return false;
    }

    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(dirPath), ec);
    if (ec) {
        return false;
    }

    PSID appPkgSid = nullptr;
    if (!ConvertStringSidToSidW(L"S-1-15-2-1", &appPkgSid) ||
        appPkgSid == nullptr) {
        return false;
    }

    PACL oldDacl = nullptr;
    PSECURITY_DESCRIPTOR sd = nullptr;
    DWORD status = GetNamedSecurityInfoW(
        dirPath.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr,
        nullptr, &oldDacl, nullptr, &sd);
    if (status != ERROR_SUCCESS) {
        LocalFree(appPkgSid);
        return false;
    }

    EXPLICIT_ACCESSW ea{};
    ea.grfAccessPermissions = FILE_GENERIC_READ | FILE_GENERIC_WRITE |
                              FILE_GENERIC_EXECUTE | DELETE;
    ea.grfAccessMode = GRANT_ACCESS;
    ea.grfInheritance = OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE;
    ea.Trustee.TrusteeForm = TRUSTEE_IS_SID;
    ea.Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    ea.Trustee.ptstrName = reinterpret_cast<LPWSTR>(appPkgSid);

    PACL newDacl = nullptr;
    status = SetEntriesInAclW(1, &ea, oldDacl, &newDacl);
    if (status == ERROR_SUCCESS && newDacl != nullptr) {
        std::wstring mutablePath = dirPath;
        status = SetNamedSecurityInfoW(
            mutablePath.data(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
            nullptr, nullptr, newDacl, nullptr);
        LocalFree(newDacl);
    }

    if (sd != nullptr) {
        LocalFree(sd);
    }
    LocalFree(appPkgSid);
    return status == ERROR_SUCCESS;
}

} // namespace ez75::tsf
