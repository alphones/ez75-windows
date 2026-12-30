#ifndef EZDICT_H
#define EZDICT_H

#include "ezlearning.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ez75 {

struct EzDictHeader {
    char magic[8];            // "EZ75DICT"
    uint32_t version;         // 1
    uint32_t maxCodeLen;      // 6
    uint8_t keyCodeBitmap[16];// ASCII 0..127 bitset
    uint32_t codeCount;       // unique codes
    uint32_t entryCount;      // total entries
    uint32_t reverseCount;    // reverse single-CJK char entries
    uint32_t reserved;        // 0
    uint64_t codeIndexOffset;
    uint64_t wordEntryOffset;
    uint64_t reverseIndexOffset;
    uint64_t stringPoolOffset;
    uint64_t stringPoolSize;
};

struct EzCodeIndexEntry {
    uint32_t codeStrOffset;
    uint32_t firstEntryIdx;
    uint16_t entryCount;
    uint16_t codeLen;
};

struct EzWordEntry {
    uint32_t wordStrOffset;
    uint32_t originalIndex;
};

struct EzReverseCharEntry {
    uint32_t codepoint;
    uint32_t codeStrOffset;
};

static_assert(sizeof(EzDictHeader) == 88, "EzDictHeader must be 88 bytes");
static_assert(sizeof(EzCodeIndexEntry) == 12,
              "EzCodeIndexEntry must be 12 bytes");
static_assert(sizeof(EzWordEntry) == 8, "EzWordEntry must be 8 bytes");
static_assert(sizeof(EzReverseCharEntry) == 8,
              "EzReverseCharEntry must be 8 bytes");

class EzDictionary {
public:
    EzDictionary() = default;
    ~EzDictionary();

    EzDictionary(const EzDictionary &) = delete;
    EzDictionary &operator=(const EzDictionary &) = delete;
    EzDictionary(EzDictionary &&other) noexcept;
    EzDictionary &operator=(EzDictionary &&other) noexcept;

    bool open(const std::string &utf8Path);
    void close();
    bool isOpen() const { return base_ != nullptr; }

    uint32_t maxCodeLen() const { return maxCodeLen_; }
    uint32_t codeCount() const { return codeCount_; }
    uint32_t entryCount() const { return entryCount_; }
    uint32_t reverseCount() const { return reverseCount_; }

    bool isInputCode(uint32_t cp) const;

    void matchExact(std::string_view code, std::vector<CandidateRankItem> &out,
                    uint32_t indexOffset = 0, int dictFlagPriority = 2,
                    bool includeOverlay = true) const;

    void matchExactFullCode(std::string_view code,
                            std::vector<CandidateRankItem> &out,
                            uint32_t indexOffset = 0, int dictFlagPriority = 2,
                            bool includeOverlay = true) const;

    std::string lookupCharCode(std::string_view singleCharUtf8) const;

    void clearAutoPhrases();
    void insertAutoPhrase(const std::string &code, const std::string &phrase);
    bool hasExactEntry(std::string_view code, std::string_view word) const;

private:
    const EzCodeIndexEntry *findCodeEntry(std::string_view code) const;
    std::string_view getString(uint32_t offset) const;
    std::string_view getStringWithLen(uint32_t offset, uint32_t len) const;

    const uint8_t *base_ = nullptr;
    size_t fileSize_ = 0;

    void *fileHandle_ = nullptr;
    void *mappingHandle_ = nullptr;

    uint32_t formatVersion_ = 1;
    uint32_t maxCodeLen_ = 6;
    uint8_t keyCodeBitmap_[16]{};
    uint32_t codeCount_ = 0;
    uint32_t entryCount_ = 0;
    uint32_t reverseCount_ = 0;

    const EzCodeIndexEntry *codeIndex_ = nullptr;
    const EzWordEntry *wordEntries_ = nullptr;
    const EzReverseCharEntry *reverseIndex_ = nullptr;
    const char *stringPool_ = nullptr;
    uint64_t stringPoolSize_ = 0;

    std::unordered_map<std::string, std::vector<std::string>> autoOverlay_;
};

} // namespace ez75

#endif
