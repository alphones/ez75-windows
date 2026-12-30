#include "ezlm.h"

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

constexpr char kMagic[8] = {'E', 'Z', '7', '5', 'L', 'M', '0', '1'};
constexpr uint32_t kFormatVersion = 1;

bool checkRange(uint64_t fileSize, uint64_t offset, uint64_t count,
                uint64_t elemSize) {
    if (offset > fileSize) {
        return false;
    }
    if (elemSize != 0 &&
        count > (std::numeric_limits<uint64_t>::max)() / elemSize) {
        return false;
    }
    uint64_t total = count * elemSize;
    return total <= fileSize - offset;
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

EzLanguageModel::~EzLanguageModel() { close(); }

EzLanguageModel::EzLanguageModel(EzLanguageModel &&other) noexcept
    : base_(other.base_),
      fileSize_(other.fileSize_),
      fileHandle_(other.fileHandle_),
      mappingHandle_(other.mappingHandle_),
      defaultUnigramQ_(other.defaultUnigramQ_),
      defaultBackoffQ_(other.defaultBackoffQ_),
      unigramCount_(other.unigramCount_),
      bigramCount_(other.bigramCount_),
      unigrams_(other.unigrams_),
      bigrams_(other.bigrams_),
      stringPool_(other.stringPool_),
      stringPoolSize_(other.stringPoolSize_) {
    other.base_ = nullptr;
    other.fileSize_ = 0;
    other.fileHandle_ = nullptr;
    other.mappingHandle_ = nullptr;
    other.unigramCount_ = 0;
    other.bigramCount_ = 0;
    other.unigrams_ = nullptr;
    other.bigrams_ = nullptr;
    other.stringPool_ = nullptr;
    other.stringPoolSize_ = 0;
}

EzLanguageModel &EzLanguageModel::operator=(EzLanguageModel &&other) noexcept {
    if (this != &other) {
        close();
        base_ = other.base_;
        fileSize_ = other.fileSize_;
        fileHandle_ = other.fileHandle_;
        mappingHandle_ = other.mappingHandle_;
        defaultUnigramQ_ = other.defaultUnigramQ_;
        defaultBackoffQ_ = other.defaultBackoffQ_;
        unigramCount_ = other.unigramCount_;
        bigramCount_ = other.bigramCount_;
        unigrams_ = other.unigrams_;
        bigrams_ = other.bigrams_;
        stringPool_ = other.stringPool_;
        stringPoolSize_ = other.stringPoolSize_;

        other.base_ = nullptr;
        other.fileSize_ = 0;
        other.fileHandle_ = nullptr;
        other.mappingHandle_ = nullptr;
        other.unigramCount_ = 0;
        other.bigramCount_ = 0;
        other.unigrams_ = nullptr;
        other.bigrams_ = nullptr;
        other.stringPool_ = nullptr;
        other.stringPoolSize_ = 0;
    }
    return *this;
}

void EzLanguageModel::close() {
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
    defaultUnigramQ_ = -8500;
    defaultBackoffQ_ = -400;
    unigramCount_ = 0;
    bigramCount_ = 0;
    unigrams_ = nullptr;
    bigrams_ = nullptr;
    stringPool_ = nullptr;
    stringPoolSize_ = 0;
}

bool EzLanguageModel::open(const std::string &utf8Path) {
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
        li.QuadPart < static_cast<LONGLONG>(sizeof(EzLmHeader))) {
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
        st.st_size < static_cast<off_t>(sizeof(EzLmHeader))) {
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

    EzLmHeader hdr{};
    std::memcpy(&hdr, base_, sizeof(hdr));

    if (std::memcmp(hdr.magic, kMagic, sizeof(kMagic)) != 0 ||
        hdr.version != kFormatVersion) {
        close();
        return false;
    }

    const uint64_t fs = static_cast<uint64_t>(fileSize_);
    if (!checkRange(fs, hdr.unigramOffset, hdr.unigramCount,
                    sizeof(EzLmUnigram)) ||
        !checkRange(fs, hdr.bigramOffset, hdr.bigramCount,
                    sizeof(EzLmBigram)) ||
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

    defaultUnigramQ_ = hdr.defaultUnigramQ;
    defaultBackoffQ_ = hdr.defaultBackoffQ;
    unigramCount_ = hdr.unigramCount;
    bigramCount_ = hdr.bigramCount;
    unigrams_ = reinterpret_cast<const EzLmUnigram *>(base_ + hdr.unigramOffset);
    bigrams_ = reinterpret_cast<const EzLmBigram *>(base_ + hdr.bigramOffset);
    stringPool_ = pool;
    stringPoolSize_ = hdr.stringPoolSize;

    for (uint32_t i = 0; i < unigramCount_; ++i) {
        if (!checkRange(stringPoolSize_, unigrams_[i].wordStrOffset,
                        unigrams_[i].wordLen, 1)) {
            close();
            return false;
        }
    }
    for (uint32_t i = 0; i < bigramCount_; ++i) {
        if (bigrams_[i].prevWordId >= unigramCount_ ||
            bigrams_[i].curWordId >= unigramCount_) {
            close();
            return false;
        }
    }

    return true;
}

std::string_view EzLanguageModel::getStringWithLen(uint32_t offset,
                                                   uint32_t len) const {
    if (stringPool_ == nullptr || offset > stringPoolSize_ ||
        len > stringPoolSize_ - offset) {
        return {};
    }
    return std::string_view(stringPool_ + offset, len);
}

bool EzLanguageModel::findWordId(std::string_view word, uint32_t &outId) const {
    if (!isOpen() || unigramCount_ == 0 || word.empty()) {
        return false;
    }
    const EzLmUnigram *begin = unigrams_;
    const EzLmUnigram *end = unigrams_ + unigramCount_;
    const EzLmUnigram *it = std::lower_bound(
        begin, end, word,
        [this](const EzLmUnigram &entry, std::string_view target) {
            return getStringWithLen(entry.wordStrOffset, entry.wordLen) <
                   target;
        });
    if (it == end ||
        getStringWithLen(it->wordStrOffset, it->wordLen) != word) {
        return false;
    }
    outId = static_cast<uint32_t>(it - begin);
    return true;
}

bool EzLanguageModel::hasWord(std::string_view word) const {
    uint32_t id = 0;
    return findWordId(word, id);
}

uint32_t EzLanguageModel::wordId(std::string_view word) const {
    uint32_t id = 0;
    return findWordId(word, id) ? id : kInvalidWordId;
}

double EzLanguageModel::unigramLogProbById(uint32_t id) const {
    if (!isOpen() || id >= unigramCount_) {
        return defaultUnigramLogProb();
    }
    return static_cast<double>(unigrams_[id].logProbQ) / 1000.0;
}

double EzLanguageModel::bigramLogProbByIds(uint32_t prevId,
                                           uint32_t curId) const {
    if (!isOpen() || curId >= unigramCount_) {
        return defaultUnigramLogProb();
    }
    const double curUni =
        static_cast<double>(unigrams_[curId].logProbQ) / 1000.0;
    if (prevId >= unigramCount_) {
        return curUni;
    }

    if (bigramCount_ > 0) {
        const uint64_t key =
            (static_cast<uint64_t>(prevId) << 32) | curId;
        const EzLmBigram *begin = bigrams_;
        const EzLmBigram *end = bigrams_ + bigramCount_;
        const EzLmBigram *it = std::lower_bound(
            begin, end, key,
            [](const EzLmBigram &entry, uint64_t targetKey) {
                const uint64_t entryKey =
                    (static_cast<uint64_t>(entry.prevWordId) << 32) |
                    entry.curWordId;
                return entryKey < targetKey;
            });
        if (it != end && it->prevWordId == prevId && it->curWordId == curId) {
            return static_cast<double>(it->logProbQ) / 1000.0;
        }
    }

    const double backoff =
        static_cast<double>(unigrams_[prevId].backoffQ) / 1000.0;
    return curUni + backoff;
}

double EzLanguageModel::unigramLogProb(std::string_view word) const {
    return unigramLogProbById(wordId(word));
}

double EzLanguageModel::bigramLogProb(std::string_view prevWord,
                                      std::string_view curWord) const {
    if (!isOpen()) {
        return defaultUnigramLogProb();
    }
    const uint32_t curId = wordId(curWord);
    if (prevWord.empty() || curId == kInvalidWordId) {
        return unigramLogProbById(curId);
    }
    return bigramLogProbByIds(wordId(prevWord), curId);
}

} // namespace ez75
