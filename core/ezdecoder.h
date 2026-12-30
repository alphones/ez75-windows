#ifndef EZDECODER_H
#define EZDECODER_H

#include "ezdict.h"
#include "ezlearning.h"
#include "ezlm.h"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace ez75 {

struct DecodedSegment {
    size_t startPos = 0; // token index (SpacedSentence) or byte offset (ContinuousStream)
    size_t endPos = 0;
    std::string code;
    std::string word;
    bool locked = false;
    bool isRaw = false;
};

struct LockedSpan {
    size_t startPos = 0;
    size_t endPos = 0;
    std::string code;
    std::string word;
};

struct SegmentCandidate {
    size_t startPos = 0;
    size_t endPos = 0;
    std::string code;
    std::string word;
    double score = 0.0;
    bool isRaw = false;
};

struct EzDecoderContext {
    const EzDictionary *mainDict = nullptr;
    const EzDictionary *zhuyinDict = nullptr;
    std::function<void()> ensureZhuyin;
    const EzLanguageModel *lm = nullptr;
    const EzLearningStore *learningStore = nullptr;
    LearningOrder learningMode = LearningOrder::MRU;
    bool contextRanking = true;
};

std::vector<DecodedSegment>
decodeTokens(const std::vector<std::string> &tokens,
             const std::vector<LockedSpan> &lockedSpans,
             const std::string &prevContextWord, const EzDecoderContext &ctx);

std::vector<DecodedSegment>
decodeStream(const std::string &stream,
             const std::vector<LockedSpan> &lockedSpans,
             const std::string &prevContextWord, const EzDecoderContext &ctx);

std::vector<SegmentCandidate> queryTokenSegmentCandidates(
    const std::vector<std::string> &tokens, size_t segStart, size_t segEnd,
    const std::vector<LockedSpan> &lockedSpans,
    const std::string &prevContextWord, const EzDecoderContext &ctx);

std::vector<SegmentCandidate> queryStreamSegmentCandidates(
    const std::string &stream, size_t segStart, size_t segEnd,
    const std::vector<LockedSpan> &lockedSpans,
    const std::string &prevContextWord, const EzDecoderContext &ctx);

bool lookupCodeWithFallbacks(const std::string &code,
                             const EzDecoderContext &ctx,
                             std::vector<CandidateRankItem> &out);

} // namespace ez75

#endif
