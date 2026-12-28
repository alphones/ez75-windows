#ifndef EZENGINE_CORE_H
#define EZENGINE_CORE_H

#include "ezdict.h"
#include "ezlearning.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace ez75 {

enum class EzMode { IDLE, CODING, SHOWING, ENGLISH };

enum class RadicalHintMode { Off, ReverseLookup, Always };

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
    bool showCandidateWindow = false;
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
              const std::string &learningTsvPath = "");

    void setConfig(const EzConfigData &cfg);
    const EzConfigData &config() const { return config_; }

    bool flushLearning();
    void setCustomFlushCallback(std::function<bool(EzLearningStore &)> fn);
    void syncAutoPhrasesToDict();
    bool isZhuyinLoaded() const { return zhuyinDict_.isOpen(); }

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

    void queryCandidates();
    void ensureZhuyinLoaded();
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
    EzDictionary zhuyinDict_;
    std::string zhuyinDictPath_;
    std::string learningTsvPath_;
    EzLearningStore learningStore_;

    EzMode mode_ = EzMode::IDLE;
    std::string code_;
    std::vector<CandidateRankItem> candidates_;
    size_t cursorIdx_ = 0;
    bool noMatchHint_ = false;

    std::string lastCommittedWord_;
    std::vector<CommittedAtom> recentChars_;
    mutable std::unordered_map<std::string, std::string> charCodeCache_;
    std::function<bool(EzLearningStore &)> customFlushFn_;
};

} // namespace ez75

#endif
