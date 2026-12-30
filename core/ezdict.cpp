#include "ezdict.h"

#include <algorithm>
#include <cstring>
#include <limits>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace ez75 {

namespace {

constexpr char kMagic[8] = {'E', 'Z', '7', '5', 'D', 'I', 'C', 'T'};
constexpr uint32_t kFormatVersionV1 = 1;
constexpr uint32_t kFormatVersionV2 = 2;
constexpr uint32_t kFullCodeBit = 0x80000000u;
constexpr uint32_t kOriginalIndexMask = 0x7FFFFFFFu;

bool checkRange(uint64_t fileSize, uint64_t offset, uint64_t count,
                uint64_t elemSize) {
    if (offset > fileSize) {
        return false;
    }
    if (elemSize != 0 && count > (std::numeric_limits<uint64_t>::max)() / elemSize) {
        return false;
    }
    uint64_t total = count * elemSize;
    return total <= fileSize - offset;
}

bool decodeSingleUtf8(std::string_view text, uint32_t &outCp) {
    if (text.empty()) {
        return false;
    }
    unsigned char b0 = static_cast<unsigned char>(text[0]);
    if (b0 < 0x80) {
        if (text.size() != 1) {
            return false;
        }
        outCp = b0;
        return true;
    }
    if ((b0 & 0xE0) == 0xC0 && text.size() == 2) {
        unsigned char b1 = static_cast<unsigned char>(text[1]);
        if ((b1 & 0xC0) != 0x80) {
            return false;
        }
        uint32_t cp = ((b0 & 0x1F) << 6) | (b1 & 0x3F);
        if (cp < 0x80) {
            return false;
        }
        outCp = cp;
        return true;
    }
    if ((b0 & 0xF0) == 0xE0 && text.size() == 3) {
        unsigned char b1 = static_cast<unsigned char>(text[1]);
        unsigned char b2 = static_cast<unsigned char>(text[2]);
        if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80) {
            return false;
        }
        uint32_t cp = ((b0 & 0x0F) << 12) | ((b1 & 0x3F) << 6) | (b2 & 0x3F);
        if (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF)) {
            return false;
        }
        outCp = cp;
        return true;
    }
    if ((b0 & 0xF8) == 0xF0 && text.size() == 4) {
        unsigned char b1 = static_cast<unsigned char>(text[1]);
        unsigned char b2 = static_cast<unsigned char>(text[2]);
        unsigned char b3 = static_cast<unsigned char>(text[3]);
        if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80 ||
            (b3 & 0xC0) != 0x80) {
            return false;
        }
        uint32_t cp = ((b0 & 0x07) << 18) | ((b1 & 0x3F) << 12) |
                      ((b2 & 0x3F) << 6) | (b3 & 0x3F);
        if (cp < 0x10000 || cp > 0x10FFFF) {
            return false;
        }
        outCp = cp;
        return true;
    }
    return false;
}

#ifdef _WIN32
std::wstring utf8ToWide(const std::string &utf8) {
    if (utf8.empty()) {
        return {};
    }
    int len = MultiByteToWideChar(CP_UTF8, 0, utf8.data(),
                                  static_cast<int>(utf8.size()), nullptr, 0);
    if (len <= 0) {
        return {};
    }
    std::wstring wide(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()),
                        wide.data(), len);
    return wide;
}
#endif

} // namespace

EzDictionary::~EzDictionary() { close(); }

EzDictionary::EzDictionary(EzDictionary &&other) noexcept
    : base_(other.base_),
      fileSize_(other.fileSize_),
      fileHandle_(other.fileHandle_),
      mappingHandle_(other.mappingHandle_),
      formatVersion_(other.formatVersion_),
      maxCodeLen_(other.maxCodeLen_),
      codeCount_(other.codeCount_),
      entryCount_(other.entryCount_),
      reverseCount_(other.reverseCount_),
      codeIndex_(other.codeIndex_),
      wordEntries_(other.wordEntries_),
      reverseIndex_(other.reverseIndex_),
      stringPool_(other.stringPool_),
      stringPoolSize_(other.stringPoolSize_),
      autoOverlay_(std::move(other.autoOverlay_)) {
    std::memcpy(keyCodeBitmap_, other.keyCodeBitmap_, sizeof(keyCodeBitmap_));
    other.base_ = nullptr;
    other.fileSize_ = 0;
    other.fileHandle_ = nullptr;
    other.mappingHandle_ = nullptr;
    other.codeCount_ = 0;
    other.entryCount_ = 0;
    other.reverseCount_ = 0;
    other.codeIndex_ = nullptr;
    other.wordEntries_ = nullptr;
    other.reverseIndex_ = nullptr;
    other.stringPool_ = nullptr;
    other.stringPoolSize_ = 0;
    std::memset(other.keyCodeBitmap_, 0, sizeof(other.keyCodeBitmap_));
}

EzDictionary &EzDictionary::operator=(EzDictionary &&other) noexcept {
    if (this != &other) {
        close();
        base_ = other.base_;
        fileSize_ = other.fileSize_;
        fileHandle_ = other.fileHandle_;
        mappingHandle_ = other.mappingHandle_;
        formatVersion_ = other.formatVersion_;
        maxCodeLen_ = other.maxCodeLen_;
        std::memcpy(keyCodeBitmap_, other.keyCodeBitmap_,
                    sizeof(keyCodeBitmap_));
        codeCount_ = other.codeCount_;
        entryCount_ = other.entryCount_;
        reverseCount_ = other.reverseCount_;
        codeIndex_ = other.codeIndex_;
        wordEntries_ = other.wordEntries_;
        reverseIndex_ = other.reverseIndex_;
        stringPool_ = other.stringPool_;
        stringPoolSize_ = other.stringPoolSize_;
        autoOverlay_ = std::move(other.autoOverlay_);

        other.base_ = nullptr;
        other.fileSize_ = 0;
        other.fileHandle_ = nullptr;
        other.mappingHandle_ = nullptr;
        other.codeCount_ = 0;
        other.entryCount_ = 0;
        other.reverseCount_ = 0;
        other.codeIndex_ = nullptr;
        other.wordEntries_ = nullptr;
        other.reverseIndex_ = nullptr;
        other.stringPool_ = nullptr;
        other.stringPoolSize_ = 0;
        std::memset(other.keyCodeBitmap_, 0, sizeof(other.keyCodeBitmap_));
    }
    return *this;
}

void EzDictionary::close() {
#ifdef _WIN32
    if (base_ != nullptr) {
        UnmapViewOfFile(base_);
        base_ = nullptr;
    }
    if (mappingHandle_ != nullptr) {
        CloseHandle(static_cast<HANDLE>(mappingHandle_));
        mappingHandle_ = nullptr;
    }
    if (fileHandle_ != nullptr) {
        CloseHandle(static_cast<HANDLE>(fileHandle_));
        fileHandle_ = nullptr;
    }
#else
    if (base_ != nullptr) {
        munmap(const_cast<uint8_t *>(base_), fileSize_);
        base_ = nullptr;
    }
    fileHandle_ = nullptr;
    mappingHandle_ = nullptr;
#endif
    fileSize_ = 0;
    formatVersion_ = 1;
    maxCodeLen_ = 6;
    std::memset(keyCodeBitmap_, 0, sizeof(keyCodeBitmap_));
    codeCount_ = 0;
    entryCount_ = 0;
    reverseCount_ = 0;
    codeIndex_ = nullptr;
    wordEntries_ = nullptr;
    reverseIndex_ = nullptr;
    stringPool_ = nullptr;
    stringPoolSize_ = 0;
    autoOverlay_.clear();
}

bool EzDictionary::open(const std::string &utf8Path) {
    close();

#ifdef _WIN32
    std::wstring widePath = utf8ToWide(utf8Path);
    if (widePath.empty()) {
        return false;
    }
    HANDLE hFile = CreateFileW(
        widePath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        return false;
    }

    LARGE_INTEGER li{};
    if (!GetFileSizeEx(hFile, &li) ||
        li.QuadPart < static_cast<LONGLONG>(sizeof(EzDictHeader))) {
        CloseHandle(hFile);
        return false;
    }

    HANDLE hMap = CreateFileMappingW(hFile, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (hMap == nullptr) {
        CloseHandle(hFile);
        return false;
    }

    void *view = MapViewOfFile(hMap, FILE_MAP_READ, 0, 0, 0);
    if (view == nullptr) {
        CloseHandle(hMap);
        CloseHandle(hFile);
        return false;
    }

    fileHandle_ = hFile;
    mappingHandle_ = hMap;
    base_ = static_cast<const uint8_t *>(view);
    fileSize_ = static_cast<size_t>(li.QuadPart);
#else
    int fd = ::open(utf8Path.c_str(), O_RDONLY);
    if (fd < 0) {
        return false;
    }
    struct stat st{};
    if (fstat(fd, &st) != 0 ||
        st.st_size < static_cast<off_t>(sizeof(EzDictHeader))) {
        ::close(fd);
        return false;
    }
    size_t sz = static_cast<size_t>(st.st_size);
    void *view = mmap(nullptr, sz, PROT_READ, MAP_PRIVATE, fd, 0);
    ::close(fd);
    if (view == MAP_FAILED) {
        return false;
    }
    base_ = static_cast<const uint8_t *>(view);
    fileSize_ = sz;
#endif

    EzDictHeader hdr{};
    std::memcpy(&hdr, base_, sizeof(hdr));

    if (std::memcmp(hdr.magic, kMagic, sizeof(kMagic)) != 0 ||
        (hdr.version != kFormatVersionV1 && hdr.version != kFormatVersionV2)) {
        close();
        return false;
    }

    const uint64_t fs = static_cast<uint64_t>(fileSize_);
    if (!checkRange(fs, hdr.codeIndexOffset, hdr.codeCount,
                    sizeof(EzCodeIndexEntry)) ||
        !checkRange(fs, hdr.wordEntryOffset, hdr.entryCount,
                    sizeof(EzWordEntry)) ||
        !checkRange(fs, hdr.reverseIndexOffset, hdr.reverseCount,
                    sizeof(EzReverseCharEntry)) ||
        !checkRange(fs, hdr.stringPoolOffset, hdr.stringPoolSize, 1)) {
        close();
        return false;
    }

    const char *pool =
        reinterpret_cast<const char *>(base_ + hdr.stringPoolOffset);
    if (hdr.stringPoolSize == 0 || pool[hdr.stringPoolSize - 1] != '\0') {
        close();
        return false;
    }

    formatVersion_ = hdr.version;
    maxCodeLen_ = hdr.maxCodeLen;
    std::memcpy(keyCodeBitmap_, hdr.keyCodeBitmap, sizeof(keyCodeBitmap_));
    codeCount_ = hdr.codeCount;
    entryCount_ = hdr.entryCount;
    reverseCount_ = hdr.reverseCount;
    codeIndex_ =
        reinterpret_cast<const EzCodeIndexEntry *>(base_ + hdr.codeIndexOffset);
    wordEntries_ =
        reinterpret_cast<const EzWordEntry *>(base_ + hdr.wordEntryOffset);
    reverseIndex_ = reinterpret_cast<const EzReverseCharEntry *>(
        base_ + hdr.reverseIndexOffset);
    stringPool_ = pool;
    stringPoolSize_ = hdr.stringPoolSize;

    // Validate all code and word offsets lie within the string pool
    for (uint32_t i = 0; i < codeCount_; ++i) {
        const auto &c = codeIndex_[i];
        if (!checkRange(stringPoolSize_, c.codeStrOffset, c.codeLen, 1) ||
            c.firstEntryIdx > entryCount_ ||
            c.entryCount > entryCount_ - c.firstEntryIdx) {
            close();
            return false;
        }
    }
    for (uint32_t i = 0; i < entryCount_; ++i) {
        if (wordEntries_[i].wordStrOffset >= stringPoolSize_) {
            close();
            return false;
        }
    }
    for (uint32_t i = 0; i < reverseCount_; ++i) {
        if (reverseIndex_[i].codeStrOffset >= stringPoolSize_) {
            close();
            return false;
        }
    }

    return true;
}

bool EzDictionary::isInputCode(uint32_t cp) const {
    if (!isOpen() || cp >= 128) {
        return false;
    }
    return (keyCodeBitmap_[cp >> 3] & (1u << (cp & 7))) != 0;
}

std::string_view EzDictionary::getString(uint32_t offset) const {
    if (stringPool_ == nullptr || offset >= stringPoolSize_) {
        return {};
    }
    return std::string_view(stringPool_ + offset);
}

std::string_view EzDictionary::getStringWithLen(uint32_t offset,
                                                uint32_t len) const {
    if (stringPool_ == nullptr || offset > stringPoolSize_ ||
        len > stringPoolSize_ - offset) {
        return {};
    }
    return std::string_view(stringPool_ + offset, len);
}

const EzCodeIndexEntry *
EzDictionary::findCodeEntry(std::string_view code) const {
    if (!isOpen() || codeCount_ == 0 || code.empty()) {
        return nullptr;
    }
    const EzCodeIndexEntry *begin = codeIndex_;
    const EzCodeIndexEntry *end = codeIndex_ + codeCount_;
    const EzCodeIndexEntry *it = std::lower_bound(
        begin, end, code, [this](const EzCodeIndexEntry &entry, std::string_view target) {
            return getStringWithLen(entry.codeStrOffset, entry.codeLen) < target;
        });
    if (it == end) {
        return nullptr;
    }
    if (getStringWithLen(it->codeStrOffset, it->codeLen) != code) {
        return nullptr;
    }
    return it;
}

void EzDictionary::matchExact(std::string_view code,
                              std::vector<CandidateRankItem> &out,
                              uint32_t indexOffset, int dictFlagPriority,
                              bool includeOverlay) const {
    if (const EzCodeIndexEntry *entry = findCodeEntry(code)) {
        out.reserve(out.size() + entry->entryCount);
        const std::string codeStr(code);
        const uint32_t first = entry->firstEntryIdx;
        const bool isV2 = (formatVersion_ >= kFormatVersionV2);
        for (uint32_t i = 0; i < entry->entryCount; ++i) {
            const EzWordEntry &w = wordEntries_[first + i];
            const uint32_t origIdx =
                isV2 ? (w.originalIndex & kOriginalIndexMask) : w.originalIndex;
            out.push_back({codeStr, std::string(getString(w.wordStrOffset)),
                           origIdx + indexOffset, dictFlagPriority});
        }
    }

    if (includeOverlay && !autoOverlay_.empty()) {
        auto oit = autoOverlay_.find(std::string(code));
        if (oit != autoOverlay_.end()) {
            const std::string &codeStr = oit->first;
            const auto &words = oit->second;
            for (size_t i = 0; i < words.size(); ++i) {
                out.push_back({codeStr, words[i],
                               entryCount_ + indexOffset +
                                   static_cast<uint32_t>(i),
                               1});
            }
        }
    }
}

void EzDictionary::matchExactFullCode(std::string_view code,
                                      std::vector<CandidateRankItem> &out,
                                      uint32_t indexOffset,
                                      int dictFlagPriority,
                                      bool includeOverlay) const {
    if (const EzCodeIndexEntry *entry = findCodeEntry(code)) {
        out.reserve(out.size() + entry->entryCount);
        const std::string codeStr(code);
        const uint32_t first = entry->firstEntryIdx;
        const bool isV2 = (formatVersion_ >= kFormatVersionV2);
        for (uint32_t i = 0; i < entry->entryCount; ++i) {
            const EzWordEntry &w = wordEntries_[first + i];
            if (isV2 && (w.originalIndex & kFullCodeBit) == 0) {
                continue;
            }
            const uint32_t origIdx =
                isV2 ? (w.originalIndex & kOriginalIndexMask) : w.originalIndex;
            out.push_back({codeStr, std::string(getString(w.wordStrOffset)),
                           origIdx + indexOffset, dictFlagPriority});
        }
    }

    if (includeOverlay && !autoOverlay_.empty() && code.size() <= 4) {
        auto oit = autoOverlay_.find(std::string(code));
        if (oit != autoOverlay_.end()) {
            const std::string &codeStr = oit->first;
            const auto &words = oit->second;
            for (size_t i = 0; i < words.size(); ++i) {
                if (utf8CharCount(words[i]) == 2) {
                    out.push_back({codeStr, words[i],
                                   entryCount_ + indexOffset +
                                       static_cast<uint32_t>(i),
                                   1});
                }
            }
        }
    }
}

std::string EzDictionary::lookupCharCode(std::string_view singleCharUtf8) const {
    if (!isOpen() || reverseCount_ == 0) {
        return {};
    }
    uint32_t cp = 0;
    if (!decodeSingleUtf8(singleCharUtf8, cp)) {
        return {};
    }
    const EzReverseCharEntry *begin = reverseIndex_;
    const EzReverseCharEntry *end = reverseIndex_ + reverseCount_;
    const EzReverseCharEntry *it = std::lower_bound(
        begin, end, cp,
        [](const EzReverseCharEntry &entry, uint32_t targetCp) {
            return entry.codepoint < targetCp;
        });
    if (it == end || it->codepoint != cp) {
        return {};
    }
    return std::string(getString(it->codeStrOffset));
}

void EzDictionary::clearAutoPhrases() { autoOverlay_.clear(); }

void EzDictionary::insertAutoPhrase(const std::string &code,
                                    const std::string &phrase) {
    if (code.empty() || phrase.empty()) {
        return;
    }
    auto &vec = autoOverlay_[code];
    if (std::find(vec.begin(), vec.end(), phrase) == vec.end()) {
        vec.push_back(phrase);
    }
}

bool EzDictionary::hasExactEntry(std::string_view code,
                                 std::string_view word) const {
    if (const EzCodeIndexEntry *entry = findCodeEntry(code)) {
        const uint32_t first = entry->firstEntryIdx;
        for (uint32_t i = 0; i < entry->entryCount; ++i) {
            if (getString(wordEntries_[first + i].wordStrOffset) == word) {
                return true;
            }
        }
    }
    if (!autoOverlay_.empty()) {
        auto oit = autoOverlay_.find(std::string(code));
        if (oit != autoOverlay_.end()) {
            for (const auto &w : oit->second) {
                if (w == word) {
                    return true;
                }
            }
        }
    }
    return false;
}

} // namespace ez75
