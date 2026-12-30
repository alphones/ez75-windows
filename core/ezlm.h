#ifndef EZLM_H
#define EZLM_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace ez75 {

struct EzLmHeader {
    char magic[8];             // "EZ75LM01"
    uint32_t version;          // 1
    int32_t defaultUnigramQ;   // e.g. -8500
    int32_t defaultBackoffQ;   // e.g. -400
    uint32_t unigramCount;
    uint32_t bigramCount;
    uint32_t reserved;         // 0
    uint64_t unigramOffset;
    uint64_t bigramOffset;
    uint64_t stringPoolOffset;
    uint64_t stringPoolSize;
};

struct EzLmUnigram {
    uint32_t wordStrOffset;
    uint16_t wordLen;
    int16_t logProbQ;
    int16_t backoffQ;
    uint16_t reserved;
};

struct EzLmBigram {
    uint32_t prevWordId;
    uint32_t curWordId;
    int16_t logProbQ;
    uint16_t reserved;
};

static_assert(sizeof(EzLmHeader) == 64, "EzLmHeader must be 64 bytes");
static_assert(sizeof(EzLmUnigram) == 12, "EzLmUnigram must be 12 bytes");
static_assert(sizeof(EzLmBigram) == 12, "EzLmBigram must be 12 bytes");

class EzLanguageModel {
public:
    EzLanguageModel() = default;
    ~EzLanguageModel();

    EzLanguageModel(const EzLanguageModel &) = delete;
    EzLanguageModel &operator=(const EzLanguageModel &) = delete;
    EzLanguageModel(EzLanguageModel &&other) noexcept;
    EzLanguageModel &operator=(EzLanguageModel &&other) noexcept;

    bool open(const std::string &utf8Path);
    void close();
    bool isOpen() const { return base_ != nullptr; }

    uint32_t unigramCount() const { return unigramCount_; }
    uint32_t bigramCount() const { return bigramCount_; }
    double defaultUnigramLogProb() const {
        return static_cast<double>(defaultUnigramQ_) / 1000.0;
    }
    double defaultBackoffLogProb() const {
        return static_cast<double>(defaultBackoffQ_) / 1000.0;
    }

    static constexpr uint32_t kInvalidWordId = 0xFFFFFFFFu;

    bool hasWord(std::string_view word) const;
    uint32_t wordId(std::string_view word) const;
    double unigramLogProbById(uint32_t id) const;
    double bigramLogProbByIds(uint32_t prevId, uint32_t curId) const;
    double unigramLogProb(std::string_view word) const;
    double bigramLogProb(std::string_view prevWord,
                         std::string_view curWord) const;

private:
    bool findWordId(std::string_view word, uint32_t &outId) const;
    std::string_view getStringWithLen(uint32_t offset, uint32_t len) const;

    const uint8_t *base_ = nullptr;
    size_t fileSize_ = 0;

    void *fileHandle_ = nullptr;
    void *mappingHandle_ = nullptr;

    int32_t defaultUnigramQ_ = -8500;
    int32_t defaultBackoffQ_ = -400;
    uint32_t unigramCount_ = 0;
    uint32_t bigramCount_ = 0;

    const EzLmUnigram *unigrams_ = nullptr;
    const EzLmBigram *bigrams_ = nullptr;
    const char *stringPool_ = nullptr;
    uint64_t stringPoolSize_ = 0;
};

} // namespace ez75

#endif
