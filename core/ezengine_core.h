#ifndef EZENGINE_CORE_H
#define EZENGINE_CORE_H

#include "ezdecoder.h"
#include "ezdict.h"
#include "ezlearning.h"
#include "ezlm.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace ez75 {

enum class EzMode { IDLE, CODING, SHOWING, ENGLISH, SENTENCE };

enum class RadicalHintMode { Off, ReverseLookup, Always };

enum class SentenceMode { Off, ContinuousStream };

enum class PreeditSegmentKind { RawCoding, Converted, Target, Locked };

struct EzPreeditSegment {
    std::string textUtf8;
    PreeditSegmentKind kind = PreeditSegmentKind::RawCoding;
};

struct EzConfigData {
    int pageSize = 10;                  // 3..10
    bool commitOnNextCode = true;
    LearningOrder learningMode = LearningOrder::MRU;
    bool livePreview = false;
    bool showNoMatchHint = true;
    bool contextRanking = true;
    bool autoPhrase = true;
    int autoPhraseThreshold = 2;        // 2..5
    bool tempEnglishMode = true;
    RadicalHintMode radicalHintMode = RadicalHintMode::Off;
    SentenceMode sentenceMode = SentenceMode::ContinuousStream;
};

struct EzKeyEvent {
    enum class SpecialKey {
        None,
        Space,
        Enter,
        BackSpace,
        Escape,
        Tab,
        Left,
        Right,
        Up,
        Down,
        PageUp,
        PageDown
    };
    uint32_t unicode = 0;
    SpecialKey special = SpecialKey::None;
    bool shift = false;
    bool ctrl = false;
    bool alt = false;
    bool win = false;
    int numpadDigit = -1; // 0..9 if numpad digit key pressed, else -1
};

struct EzCandidateItem {
    std::string word;
    std::string suffixCode;
};

struct EzUiSnapshot {
    EzMode mode = EzMode::IDLE;
    std::string preeditUtf8;
    std::vector<EzPreeditSegment> preeditSegments;
    size_t preeditCaretUtf8Offset = std::string::npos;
    bool showCandidateWindow = false;
    bool compactHorizontalStrip = false;
    std::vector<EzCandidateItem> pageItems;
    size_t currentPage = 0;
    size_t totalPages = 1;
    size_t cursorInPage = 0;
    std::string auxDownUtf8;
};

struct EzProcessResult {
    bool handled = false;
    std::string commitUtf8;
    bool uiDirty = false;
    EzUiSnapshot ui;
};

uint32_t normalizeApostrophe(uint32_t cp);

class EzCoreEngine {
public:
    bool init(const std::string &mainDictPath,
              const std::string &zhuyinDictPath,
              const std::string &learningTsvPath = "",
              const std::string &lmPath = "");

    void setConfig(const EzConfigData &cfg);
    const EzConfigData &config() const { return config_; }

    bool flushLearning();
    void setCustomFlushCallback(std::function<bool(EzLearningStore &)> fn);
    void syncAutoPhrasesToDict();
    bool isZhuyinLoaded() const { return zhuyinDict_.isOpen(); }
    bool isLmLoaded() const { return lm_.isOpen(); }

    EzLearningStore &learningStore() { return learningStore_; }
    const EzLearningStore &learningStore() const { return learningStore_; }

    EzProcessResult handleKeyEvent(const EzKeyEvent &ev);
    bool willHandleKeyEvent(const EzKeyEvent &ev) const;
    void onUnhandledKeyInIdle();
    EzMode mode() const { return mode_; }
    EzProcessResult selectCandidateAt(size_t indexInPage);
    EzProcessResult reset(bool clearCtx = true);
    EzUiSnapshot uiSnapshot() const;

private:
    EzProcessResult handleIdleKey(const EzKeyEvent &ev);
    EzProcessResult handleEnglishKey(const EzKeyEvent &ev);
    EzProcessResult handleCodingKey(const EzKeyEvent &ev);
    EzProcessResult handleShowingKey(const EzKeyEvent &ev);
    EzProcessResult handleSentenceKey(const EzKeyEvent &ev);

    EzDecoderContext makeDecoderContext() const;
    void decodeSentence();
    void refreshLiveCandidates();
    EzProcessResult cycleActiveSegmentCandidate();
    EzProcessResult lockLiveCandidateAt(size_t indexInStrip,
                                        bool keepCursorOnSeg);
    std::string matchCtrlPunctuation(const EzKeyEvent &ev) const;
    std::string matchSentenceEndPunctuation(uint32_t cp) const;
    void openSegmentPopup(size_t targetSegIdx);
    void closeSegmentPopup();
    EzProcessResult lockSegmentCandidateAtGlobalIndex(size_t globalIndex);
    std::string flushSentenceCommit();
    std::string maybeOverflowAutoCommit();
    size_t decodedCharCount() const;
    size_t activeTargetSegmentIndex() const;

    void queryCandidates();
    void ensureZhuyinLoaded() const;
    void clearContext();
    void resetState();
    size_t currentPageItemCount() const;
    EzProcessResult commitCandidateAtGlobalIndex(size_t globalIndex);
    void onCandidateCommitted(const std::string &committedCode,
                              const std::string &word);
    std::string lookupCharCodeCached(const std::string &singleChar) const;
    std::string buildAuxDown() const;

    EzConfigData config_;
    EzDictionary mainDict_;
    mutable EzDictionary zhuyinDict_;
    EzLanguageModel lm_;
    std::string zhuyinDictPath_;
    std::string learningTsvPath_;
    EzLearningStore learningStore_;

    EzMode mode_ = EzMode::IDLE;
    std::string code_;
    std::vector<CandidateRankItem> candidates_;
    size_t cursorIdx_ = 0;
    bool noMatchHint_ = false;

    // Sentence mode state
    std::string stream_;
    std::vector<DecodedSegment> decodedSegments_;
    std::vector<LockedSpan> lockedSpans_;
    std::vector<SegmentCandidate> segmentCandidates_;
    std::vector<SegmentCandidate> liveCandidates_;
    size_t liveSegIdx_ = 0;
    size_t segCursor_ = 0;
    bool selectingSegment_ = false;
    size_t selectingSegIdx_ = 0;

    std::string lastCommittedWord_;
    std::vector<CommittedAtom> recentChars_;
    mutable std::unordered_map<std::string, std::string> charCodeCache_;
    std::function<bool(EzLearningStore &)> customFlushFn_;
};

} // namespace ez75

#endif
