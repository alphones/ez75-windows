#include "ezengine_core.h"

#include "ezradical.h"

#include <algorithm>
#include <unordered_set>

namespace ez75 {

namespace {

constexpr const char *kEnglishHint =
    "英文模式（Enter/Space 送出，Esc 取消）";
constexpr const char *kNoMatchHint = "無符合字詞";
constexpr size_t kMaxRecentChars = 4;
constexpr size_t kFlushBatchSize = 20;
constexpr size_t kMaxSentenceChars = 24;

void popLastUtf8Char(std::string &s) {
    if (s.empty()) {
        return;
    }
    size_t i = s.size();
    do {
        --i;
    } while (i > 0 && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80);
    s.erase(i);
}

int digitToPageIndex(uint32_t cp, int numpadDigit) {
    if (numpadDigit >= 1 && numpadDigit <= 9) {
        return numpadDigit - 1;
    }
    if (numpadDigit == 0) {
        return 9;
    }
    if (cp >= '1' && cp <= '9') {
        return static_cast<int>(cp - '1');
    }
    if (cp == '0') {
        return 9;
    }
    return -1;
}

std::string renderCodePreview(const std::string &code) {
    if (code.size() > 1 && code[0] == '\\') {
        return codeToZhuyin(code);
    }
    return codeToRadicals(code);
}

} // namespace

uint32_t normalizeApostrophe(uint32_t cp) {
    if (cp == 0x02BC || cp == 0x2018 || cp == 0x2019) {
        return '\'';
    }
    return cp;
}

bool EzCoreEngine::init(const std::string &mainDictPath,
                        const std::string &zhuyinDictPath,
                        const std::string &learningTsvPath,
                        const std::string &lmPath) {
    resetState();
    clearContext();
    charCodeCache_.clear();
    zhuyinDict_.close();
    lm_.close();
    zhuyinDictPath_ = zhuyinDictPath;
    learningTsvPath_ = learningTsvPath;

    if (!mainDict_.open(mainDictPath)) {
        return false;
    }

    if (!lmPath.empty()) {
        lm_.open(lmPath); // soft-fail: engine works cleanly without LM
    }

    if (!learningTsvPath_.empty()) {
        learningStore_.load(learningTsvPath_);
        syncAutoPhrasesToDict();
    }

    return true;
}

void EzCoreEngine::syncAutoPhrasesToDict() {
    for (const auto &ap : learningStore_.autoPhrases()) {
        mainDict_.insertAutoPhrase(ap.code, ap.phrase);
    }
}

void EzCoreEngine::setCustomFlushCallback(
    std::function<bool(EzLearningStore &)> fn) {
    customFlushFn_ = std::move(fn);
}

void EzCoreEngine::setConfig(const EzConfigData &cfg) {
    const SentenceMode prevSentenceMode = config_.sentenceMode;
    config_ = cfg;
    config_.pageSize = std::clamp(config_.pageSize, 3, 10);
    config_.autoPhraseThreshold =
        std::clamp(config_.autoPhraseThreshold, 2, 5);
    if (prevSentenceMode != config_.sentenceMode && mode_ != EzMode::IDLE) {
        resetState();
    }
    const size_t listSize =
        (mode_ == EzMode::SENTENCE && selectingSegment_)
            ? segmentCandidates_.size()
            : candidates_.size();
    if (listSize == 0) {
        cursorIdx_ = 0;
    } else if (cursorIdx_ >= listSize) {
        cursorIdx_ = listSize - 1;
    }
}

bool EzCoreEngine::flushLearning() {
    if (customFlushFn_) {
        return customFlushFn_(learningStore_);
    }
    if (learningTsvPath_.empty()) {
        return true;
    }
    return learningStore_.save(learningTsvPath_);
}

void EzCoreEngine::clearContext() {
    lastCommittedWord_.clear();
    recentChars_.clear();
}

void EzCoreEngine::resetState() {
    mode_ = EzMode::IDLE;
    code_.clear();
    candidates_.clear();
    cursorIdx_ = 0;
    noMatchHint_ = false;

    stream_.clear();
    decodedSegments_.clear();
    lockedSpans_.clear();
    segmentCandidates_.clear();
    liveCandidates_.clear();
    liveSegIdx_ = 0;
    segCursor_ = 0;
    selectingSegment_ = false;
    selectingSegIdx_ = 0;
}

EzProcessResult EzCoreEngine::reset(bool clearCtx) {
    bool wasActive = (mode_ != EzMode::IDLE) || !code_.empty() ||
                     !candidates_.empty() || noMatchHint_ ||
                     !stream_.empty();
    resetState();
    if (clearCtx) {
        clearContext();
    }
    return {false, {}, wasActive, uiSnapshot()};
}

size_t EzCoreEngine::currentPageItemCount() const {
    const size_t total =
        (mode_ == EzMode::SENTENCE && selectingSegment_)
            ? segmentCandidates_.size()
            : candidates_.size();
    if (total == 0) {
        return 0;
    }
    const size_t pageSize = static_cast<size_t>(config_.pageSize);
    const size_t pageStart = (cursorIdx_ / pageSize) * pageSize;
    if (pageStart >= total) {
        return 0;
    }
    return (std::min)(pageSize, total - pageStart);
}

void EzCoreEngine::ensureZhuyinLoaded() const {
    if (!zhuyinDict_.isOpen() && !zhuyinDictPath_.empty()) {
        zhuyinDict_.open(zhuyinDictPath_);
    }
}

EzDecoderContext EzCoreEngine::makeDecoderContext() const {
    EzDecoderContext dctx;
    dctx.mainDict = &mainDict_;
    dctx.zhuyinDict = &zhuyinDict_;
    dctx.ensureZhuyin = [this]() { ensureZhuyinLoaded(); };
    dctx.lm = lm_.isOpen() ? &lm_ : nullptr;
    dctx.learningStore = &learningStore_;
    dctx.learningMode = config_.learningMode;
    dctx.contextRanking = config_.contextRanking;
    return dctx;
}

void EzCoreEngine::decodeSentence() {
    const EzDecoderContext dctx = makeDecoderContext();
    if (config_.sentenceMode == SentenceMode::ContinuousStream) {
        decodedSegments_ =
            decodeStream(stream_, lockedSpans_, lastCommittedWord_, dctx);
    } else {
        decodedSegments_.clear();
    }
    if (segCursor_ > decodedSegments_.size()) {
        segCursor_ = decodedSegments_.size();
    }
}

void EzCoreEngine::refreshLiveCandidates() {
    liveCandidates_.clear();
    liveSegIdx_ = 0;
    if (mode_ != EzMode::SENTENCE || selectingSegment_ ||
        decodedSegments_.empty()) {
        return;
    }

    const size_t targetIdx = activeTargetSegmentIndex();
    const DecodedSegment &seg = decodedSegments_[targetIdx];
    const std::string prevWord =
        (targetIdx > 0 && !decodedSegments_[targetIdx - 1].isRaw)
            ? decodedSegments_[targetIdx - 1].word
            : lastCommittedWord_;
    const EzDecoderContext dctx = makeDecoderContext();

    std::vector<SegmentCandidate> allCands = queryStreamSegmentCandidates(
        stream_, seg.startPos, seg.endPos, lockedSpans_, prevWord, dctx,
        /*includeAltLengths=*/false);
    if (allCands.empty()) {
        return;
    }

    const size_t maxStrip =
        (std::min)(static_cast<size_t>(5), static_cast<size_t>(config_.pageSize));
    liveSegIdx_ = targetIdx;

    if (allCands.size() <= maxStrip) {
        liveCandidates_ = std::move(allCands);
        return;
    }

    bool hasCurWord = false;
    size_t curWordIdx = 0;
    for (size_t i = 0; i < allCands.size(); ++i) {
        if (allCands[i].word == seg.word && allCands[i].endPos == seg.endPos) {
            hasCurWord = true;
            curWordIdx = i;
            break;
        }
    }

    liveCandidates_.reserve(maxStrip);
    if (hasCurWord && curWordIdx >= maxStrip) {
        for (size_t i = 0; i + 1 < maxStrip; ++i) {
            liveCandidates_.push_back(allCands[i]);
        }
        liveCandidates_.push_back(allCands[curWordIdx]);
    } else {
        for (size_t i = 0; i < maxStrip; ++i) {
            liveCandidates_.push_back(allCands[i]);
        }
    }
}

EzProcessResult EzCoreEngine::cycleActiveSegmentCandidate() {
    if (decodedSegments_.empty()) {
        return {false, {}, false, uiSnapshot()};
    }

    const size_t targetIdx = activeTargetSegmentIndex();
    const DecodedSegment seg = decodedSegments_[targetIdx];
    const std::string prevWord =
        (targetIdx > 0 && !decodedSegments_[targetIdx - 1].isRaw)
            ? decodedSegments_[targetIdx - 1].word
            : lastCommittedWord_;
    const EzDecoderContext dctx = makeDecoderContext();

    std::vector<SegmentCandidate> allCands = queryStreamSegmentCandidates(
        stream_, seg.startPos, seg.endPos, lockedSpans_, prevWord, dctx);
    if (allCands.empty()) {
        return {true, {}, false, uiSnapshot()};
    }

    size_t curIdx = 0;
    for (size_t i = 0; i < allCands.size(); ++i) {
        if (allCands[i].word == seg.word && allCands[i].endPos == seg.endPos) {
            curIdx = i;
            break;
        }
    }
    const size_t nextIdx = (curIdx + 1) % allCands.size();
    const SegmentCandidate chosen = allCands[nextIdx];

    lockedSpans_.erase(
        std::remove_if(lockedSpans_.begin(), lockedSpans_.end(),
                       [&](const LockedSpan &lk) {
                           return chosen.startPos < lk.endPos &&
                                  lk.startPos < chosen.endPos;
                       }),
        lockedSpans_.end());
    lockedSpans_.push_back(
        {chosen.startPos, chosen.endPos, chosen.code, chosen.word});

    decodeSentence();
    // Anchor segCursor_ at chosen.startPos so repeated Space taps keep cycling
    size_t anchored = decodedSegments_.size();
    for (size_t i = 0; i < decodedSegments_.size(); ++i) {
        if (decodedSegments_[i].startPos == chosen.startPos) {
            anchored = i;
            break;
        }
    }
    segCursor_ = anchored;
    refreshLiveCandidates();
    return {true, {}, true, uiSnapshot()};
}

EzProcessResult EzCoreEngine::lockLiveCandidateAt(size_t indexInStrip,
                                                    bool keepCursorOnSeg) {
    if (indexInStrip >= liveCandidates_.size()) {
        return {false, {}, false, uiSnapshot()};
    }
    const SegmentCandidate chosen = liveCandidates_[indexInStrip];

    lockedSpans_.erase(
        std::remove_if(lockedSpans_.begin(), lockedSpans_.end(),
                       [&](const LockedSpan &lk) {
                           return chosen.startPos < lk.endPos &&
                                  lk.startPos < chosen.endPos;
                       }),
        lockedSpans_.end());
    lockedSpans_.push_back(
        {chosen.startPos, chosen.endPos, chosen.code, chosen.word});

    decodeSentence();
    size_t nextCursor = decodedSegments_.size();
    const size_t anchorPos =
        keepCursorOnSeg ? chosen.startPos : chosen.endPos;
    for (size_t i = 0; i < decodedSegments_.size(); ++i) {
        if (decodedSegments_[i].startPos >= anchorPos) {
            nextCursor = i;
            break;
        }
    }
    segCursor_ = nextCursor;
    refreshLiveCandidates();
    return {true, {}, true, uiSnapshot()};
}

std::string EzCoreEngine::matchCtrlPunctuation(const EzKeyEvent &ev) const {
    if (config_.sentenceMode == SentenceMode::Off || !ev.ctrl || ev.alt ||
        ev.win || ev.special != EzKeyEvent::SpecialKey::None) {
        return {};
    }
    const uint32_t cp = normalizeApostrophe(ev.unicode);
    switch (cp) {
    case ',':
        return "，";
    case '.':
        return "。";
    case ';':
        return "；";
    case '\'':
        return "、";
    default:
        return {};
    }
}

std::string EzCoreEngine::matchSentenceEndPunctuation(uint32_t cp) const {
    if (config_.sentenceMode == SentenceMode::Off) {
        return {};
    }
    switch (cp) {
    case '!':
        return "！";
    case '?':
        return "？";
    default:
        return {};
    }
}

size_t EzCoreEngine::decodedCharCount() const {
    size_t total = 0;
    for (const auto &seg : decodedSegments_) {
        total += utf8CharCount(seg.word);
    }
    return total;
}

size_t EzCoreEngine::activeTargetSegmentIndex() const {
    if (decodedSegments_.empty()) {
        return 0;
    }
    if (selectingSegment_) {
        return (std::min)(selectingSegIdx_, decodedSegments_.size() - 1);
    }
    if (segCursor_ < decodedSegments_.size()) {
        return segCursor_;
    }
    return decodedSegments_.size() - 1;
}

void EzCoreEngine::openSegmentPopup(size_t targetSegIdx) {
    if (decodedSegments_.empty()) {
        return;
    }
    const size_t idx = (std::min)(targetSegIdx, decodedSegments_.size() - 1);
    const DecodedSegment &seg = decodedSegments_[idx];
    const std::string prevWord =
        (idx > 0 && !decodedSegments_[idx - 1].isRaw)
            ? decodedSegments_[idx - 1].word
            : lastCommittedWord_;
    const EzDecoderContext dctx = makeDecoderContext();

    segmentCandidates_ = queryStreamSegmentCandidates(
        stream_, seg.startPos, seg.endPos, lockedSpans_, prevWord, dctx);

    if (!segmentCandidates_.empty()) {
        selectingSegment_ = true;
        selectingSegIdx_ = idx;
        segCursor_ = idx;
        cursorIdx_ = 0;
        noMatchHint_ = false;
        liveCandidates_.clear();
    }
}

void EzCoreEngine::closeSegmentPopup() {
    selectingSegment_ = false;
    segmentCandidates_.clear();
    cursorIdx_ = 0;
    refreshLiveCandidates();
}

EzProcessResult EzCoreEngine::lockSegmentCandidateAtGlobalIndex(
    size_t globalIndex) {
    if (!selectingSegment_ || globalIndex >= segmentCandidates_.size()) {
        return {false, {}, false, uiSnapshot()};
    }
    const SegmentCandidate chosen = segmentCandidates_[globalIndex];

    // Remove any existing locks that overlap the chosen span
    lockedSpans_.erase(
        std::remove_if(lockedSpans_.begin(), lockedSpans_.end(),
                       [&](const LockedSpan &lk) {
                           return chosen.startPos < lk.endPos &&
                                  lk.startPos < chosen.endPos;
                       }),
        lockedSpans_.end());

    lockedSpans_.push_back(
        {chosen.startPos, chosen.endPos, chosen.code, chosen.word});
    closeSegmentPopup();
    decodeSentence();

    // Advance segCursor_ to the segment starting at chosen.endPos (or end)
    size_t nextCursor = decodedSegments_.size();
    for (size_t i = 0; i < decodedSegments_.size(); ++i) {
        if (decodedSegments_[i].startPos >= chosen.endPos) {
            nextCursor = i;
            break;
        }
    }
    segCursor_ = nextCursor;
    refreshLiveCandidates();

    return {true, {}, true, uiSnapshot()};
}

std::string EzCoreEngine::flushSentenceCommit() {
    std::string commit;
    for (const auto &seg : decodedSegments_) {
        commit += seg.word;
        if (!seg.isRaw) {
            onCandidateCommitted(seg.code, seg.word);
        } else {
            clearContext();
        }
    }

    resetState();
    return commit;
}

std::string EzCoreEngine::maybeOverflowAutoCommit() {
    std::string autoCommitted;
    while (decodedCharCount() > kMaxSentenceChars &&
           decodedSegments_.size() > 1) {
        const DecodedSegment seg0 = decodedSegments_[0];
        autoCommitted += seg0.word;
        if (!seg0.isRaw) {
            onCandidateCommitted(seg0.code, seg0.word);
        } else {
            clearContext();
        }

        const size_t shift = seg0.endPos;
        if (shift <= stream_.size()) {
            stream_.erase(0, shift);
        } else {
            stream_.clear();
        }

        std::vector<LockedSpan> nextLocks;
        nextLocks.reserve(lockedSpans_.size());
        for (const auto &lk : lockedSpans_) {
            if (lk.startPos >= shift) {
                nextLocks.push_back({lk.startPos - shift, lk.endPos - shift,
                                     lk.code, lk.word});
            }
        }
        lockedSpans_ = std::move(nextLocks);
        decodeSentence();
        segCursor_ = decodedSegments_.size();
    }
    return autoCommitted;
}

void EzCoreEngine::queryCandidates() {
    candidates_.clear();
    cursorIdx_ = 0;
    if (code_.empty()) {
        return;
    }

    lookupCodeWithFallbacks(code_, makeDecoderContext(), candidates_, 4);

    // Deduplicate & 5-tier ranking
    learningStore_.sortCandidates(code_, candidates_, config_.learningMode,
                                  lastCommittedWord_, config_.contextRanking);
}

EzProcessResult EzCoreEngine::handleKeyEvent(const EzKeyEvent &ev) {
    switch (mode_) {
    case EzMode::IDLE:
        return handleIdleKey(ev);
    case EzMode::ENGLISH:
        return handleEnglishKey(ev);
    case EzMode::CODING:
        return handleCodingKey(ev);
    case EzMode::SHOWING:
        return handleShowingKey(ev);
    case EzMode::SENTENCE:
        return handleSentenceKey(ev);
    }
    return {false, {}, false, uiSnapshot()};
}

bool EzCoreEngine::willHandleKeyEvent(const EzKeyEvent &ev) const {
    const uint32_t cp =
        (ev.special == EzKeyEvent::SpecialKey::None)
            ? normalizeApostrophe(ev.unicode)
            : 0;

    switch (mode_) {
    case EzMode::IDLE:
        if (!matchCtrlPunctuation(ev).empty()) {
            return true;
        }
        if (ev.ctrl || ev.alt || ev.win ||
            ev.special != EzKeyEvent::SpecialKey::None) {
            return false;
        }
        if (!matchSentenceEndPunctuation(cp).empty()) {
            return true;
        }
        return (config_.tempEnglishMode && isTempEnglishTrigger(cp)) ||
               mainDict_.isInputCode(cp);

    case EzMode::ENGLISH:
        if (ev.ctrl || ev.alt || ev.win) {
            return false;
        }
        switch (ev.special) {
        case EzKeyEvent::SpecialKey::Escape:
        case EzKeyEvent::SpecialKey::BackSpace:
        case EzKeyEvent::SpecialKey::Enter:
        case EzKeyEvent::SpecialKey::Space:
            return true;
        case EzKeyEvent::SpecialKey::None:
            return isTempEnglishChar(cp);
        default:
            return false;
        }

    case EzMode::CODING:
        if (ev.ctrl || ev.alt || ev.win) {
            return false;
        }
        switch (ev.special) {
        case EzKeyEvent::SpecialKey::Escape:
        case EzKeyEvent::SpecialKey::BackSpace:
        case EzKeyEvent::SpecialKey::Enter:
        case EzKeyEvent::SpecialKey::Space:
            return true;
        case EzKeyEvent::SpecialKey::None:
            return mainDict_.isInputCode(cp);
        default:
            return false;
        }

    case EzMode::SHOWING: {
        if (ev.alt && !ev.ctrl && !ev.win) {
            const int selIdx = digitToPageIndex(cp, ev.numpadDigit);
            return selIdx >= 0 &&
                   static_cast<size_t>(selIdx) < currentPageItemCount();
        }
        if (ev.ctrl || ev.alt || ev.win) {
            return false;
        }
        const int selIdx = digitToPageIndex(cp, ev.numpadDigit);
        if (selIdx >= 0 &&
            static_cast<size_t>(selIdx) < currentPageItemCount()) {
            return true;
        }
        switch (ev.special) {
        case EzKeyEvent::SpecialKey::Right:
        case EzKeyEvent::SpecialKey::Down:
        case EzKeyEvent::SpecialKey::Left:
        case EzKeyEvent::SpecialKey::Up:
        case EzKeyEvent::SpecialKey::Tab:
        case EzKeyEvent::SpecialKey::PageDown:
        case EzKeyEvent::SpecialKey::Space:
        case EzKeyEvent::SpecialKey::PageUp:
        case EzKeyEvent::SpecialKey::Enter:
        case EzKeyEvent::SpecialKey::BackSpace:
        case EzKeyEvent::SpecialKey::Escape:
            return true;
        case EzKeyEvent::SpecialKey::None:
            return mainDict_.isInputCode(cp);
        default:
            return false;
        }
    }

    case EzMode::SENTENCE: {
        if (!matchCtrlPunctuation(ev).empty()) {
            return true;
        }
        if (selectingSegment_) {
            if (ev.alt && !ev.ctrl && !ev.win) {
                const int selIdx = digitToPageIndex(cp, ev.numpadDigit);
                return selIdx >= 0 &&
                       static_cast<size_t>(selIdx) < currentPageItemCount();
            }
            if (ev.ctrl || ev.alt || ev.win) {
                return false;
            }
            const int selIdx = digitToPageIndex(cp, ev.numpadDigit);
            if (selIdx >= 0 &&
                static_cast<size_t>(selIdx) < currentPageItemCount()) {
                return true;
            }
            switch (ev.special) {
            case EzKeyEvent::SpecialKey::Right:
            case EzKeyEvent::SpecialKey::Down:
            case EzKeyEvent::SpecialKey::Left:
            case EzKeyEvent::SpecialKey::Up:
            case EzKeyEvent::SpecialKey::Tab:
            case EzKeyEvent::SpecialKey::PageDown:
            case EzKeyEvent::SpecialKey::Space:
            case EzKeyEvent::SpecialKey::PageUp:
            case EzKeyEvent::SpecialKey::Enter:
            case EzKeyEvent::SpecialKey::BackSpace:
            case EzKeyEvent::SpecialKey::Escape:
                return true;
            case EzKeyEvent::SpecialKey::None:
                return mainDict_.isInputCode(cp);
            default:
                return false;
            }
        }

        // Alt+1..9/0 quick lock on live horizontal strip
        if (ev.alt && !ev.ctrl && !ev.win) {
            const int selIdx = digitToPageIndex(cp, ev.numpadDigit);
            return selIdx >= 0 &&
                   static_cast<size_t>(selIdx) < liveCandidates_.size();
        }
        if (ev.ctrl || ev.alt || ev.win) {
            return false;
        }
        switch (ev.special) {
        case EzKeyEvent::SpecialKey::Escape:
        case EzKeyEvent::SpecialKey::BackSpace:
        case EzKeyEvent::SpecialKey::Enter:
        case EzKeyEvent::SpecialKey::Space:
        case EzKeyEvent::SpecialKey::Down:
        case EzKeyEvent::SpecialKey::Left:
        case EzKeyEvent::SpecialKey::Right:
        case EzKeyEvent::SpecialKey::Tab:
            return true;
        case EzKeyEvent::SpecialKey::None:
            if (!matchSentenceEndPunctuation(cp).empty()) {
                return true;
            }
            if (mainDict_.isInputCode(cp)) {
                return true;
            }
            return config_.tempEnglishMode && isTempEnglishTrigger(cp);
        default:
            return false;
        }
    }
    }
    return false;
}

void EzCoreEngine::onUnhandledKeyInIdle() { clearContext(); }

EzProcessResult EzCoreEngine::handleIdleKey(const EzKeyEvent &ev) {
    if (const std::string punct = matchCtrlPunctuation(ev); !punct.empty()) {
        clearContext();
        return {true, punct, false, uiSnapshot()};
    }

    if (ev.ctrl || ev.alt || ev.win) {
        return {false, {}, false, uiSnapshot()};
    }

    if (ev.special == EzKeyEvent::SpecialKey::None) {
        const uint32_t cp = normalizeApostrophe(ev.unicode);
        if (const std::string endPunct = matchSentenceEndPunctuation(cp);
            !endPunct.empty()) {
            clearContext();
            return {true, endPunct, false, uiSnapshot()};
        }
        if (config_.tempEnglishMode && isTempEnglishTrigger(cp)) {
            clearContext();
            noMatchHint_ = false;
            code_.assign(1, static_cast<char>(cp));
            mode_ = EzMode::ENGLISH;
            return {true, {}, true, uiSnapshot()};
        }
        if (mainDict_.isInputCode(cp)) {
            noMatchHint_ = false;
            candidates_.clear();
            cursorIdx_ = 0;
            if (config_.sentenceMode != SentenceMode::Off) {
                mode_ = EzMode::SENTENCE;
                stream_.assign(1, static_cast<char>(cp));
                decodedSegments_.clear();
                lockedSpans_.clear();
                segmentCandidates_.clear();
                selectingSegment_ = false;
                decodeSentence();
                segCursor_ = decodedSegments_.size();
                refreshLiveCandidates();
                return {true, {}, true, uiSnapshot()};
            }
            code_.assign(1, static_cast<char>(cp));
            mode_ = EzMode::CODING;
            if (config_.livePreview) {
                queryCandidates();
            }
            return {true, {}, true, uiSnapshot()};
        }
    }

    clearContext();
    return {false, {}, false, uiSnapshot()};
}

EzProcessResult EzCoreEngine::handleEnglishKey(const EzKeyEvent &ev) {
    if (ev.ctrl || ev.alt || ev.win) {
        std::string commit = std::move(code_);
        resetState();
        return {false, std::move(commit), true, uiSnapshot()};
    }

    switch (ev.special) {
    case EzKeyEvent::SpecialKey::Escape:
        resetState();
        return {true, {}, true, uiSnapshot()};
    case EzKeyEvent::SpecialKey::BackSpace:
        popLastUtf8Char(code_);
        if (code_.empty()) {
            resetState();
        }
        return {true, {}, true, uiSnapshot()};
    case EzKeyEvent::SpecialKey::Enter: {
        std::string commit = std::move(code_);
        resetState();
        return {true, std::move(commit), true, uiSnapshot()};
    }
    case EzKeyEvent::SpecialKey::Space: {
        std::string commit = std::move(code_);
        commit.push_back(' ');
        resetState();
        return {true, std::move(commit), true, uiSnapshot()};
    }
    case EzKeyEvent::SpecialKey::None: {
        const uint32_t cp = normalizeApostrophe(ev.unicode);
        if (isTempEnglishChar(cp)) {
            code_.push_back(static_cast<char>(cp));
            return {true, {}, true, uiSnapshot()};
        }
        break;
    }
    default:
        break;
    }

    std::string commit = std::move(code_);
    resetState();
    return {false, std::move(commit), true, uiSnapshot()};
}

EzProcessResult EzCoreEngine::handleCodingKey(const EzKeyEvent &ev) {
    if (ev.ctrl || ev.alt || ev.win) {
        return {false, {}, false, uiSnapshot()};
    }

    switch (ev.special) {
    case EzKeyEvent::SpecialKey::Escape:
        clearContext();
        resetState();
        return {true, {}, true, uiSnapshot()};
    case EzKeyEvent::SpecialKey::BackSpace:
        noMatchHint_ = false;
        popLastUtf8Char(code_);
        if (code_.empty()) {
            resetState();
        } else if (config_.livePreview) {
            queryCandidates();
        }
        return {true, {}, true, uiSnapshot()};
    case EzKeyEvent::SpecialKey::Enter: {
        std::string commit = std::move(code_);
        clearContext();
        resetState();
        return {true, std::move(commit), true, uiSnapshot()};
    }
    case EzKeyEvent::SpecialKey::Space:
        noMatchHint_ = false;
        queryCandidates();
        if (!candidates_.empty()) {
            mode_ = EzMode::SHOWING;
            cursorIdx_ = 0;
        } else if (config_.showNoMatchHint) {
            noMatchHint_ = true;
        }
        return {true, {}, true, uiSnapshot()};
    case EzKeyEvent::SpecialKey::None: {
        const uint32_t cp = normalizeApostrophe(ev.unicode);
        if (mainDict_.isInputCode(cp)) {
            noMatchHint_ = false;
            code_.push_back(static_cast<char>(cp));
            if (config_.livePreview) {
                queryCandidates();
            }
            return {true, {}, true, uiSnapshot()};
        }
        break;
    }
    default:
        break;
    }

    return {false, {}, false, uiSnapshot()};
}

EzProcessResult EzCoreEngine::handleShowingKey(const EzKeyEvent &ev) {
    const uint32_t cp =
        (ev.special == EzKeyEvent::SpecialKey::None)
            ? normalizeApostrophe(ev.unicode)
            : 0;

    // Alt + 1..9/0 (or Alt + Numpad) quick selection without Ctrl/Win
    if (ev.alt && !ev.ctrl && !ev.win) {
        const int selIdx = digitToPageIndex(cp, ev.numpadDigit);
        if (selIdx >= 0 &&
            static_cast<size_t>(selIdx) < currentPageItemCount()) {
            return selectCandidateAt(static_cast<size_t>(selIdx));
        }
        return {false, {}, false, uiSnapshot()};
    }

    if (ev.ctrl || ev.alt || ev.win) {
        return {false, {}, false, uiSnapshot()};
    }

    // Unmodified digit selection within current page
    const int selIdx = digitToPageIndex(cp, ev.numpadDigit);
    if (selIdx >= 0 && static_cast<size_t>(selIdx) < currentPageItemCount()) {
        return selectCandidateAt(static_cast<size_t>(selIdx));
    }

    const size_t total = candidates_.size();
    const size_t pageSize = static_cast<size_t>(config_.pageSize);
    const size_t totalPages =
        total == 0 ? 1 : (total + pageSize - 1) / pageSize;
    const size_t curPage = total == 0 ? 0 : (cursorIdx_ / pageSize);

    switch (ev.special) {
    case EzKeyEvent::SpecialKey::Right:
    case EzKeyEvent::SpecialKey::Down:
        if (total > 0) {
            cursorIdx_ = (cursorIdx_ + 1) % total;
        }
        return {true, {}, true, uiSnapshot()};
    case EzKeyEvent::SpecialKey::Left:
    case EzKeyEvent::SpecialKey::Up:
        if (total > 0) {
            cursorIdx_ = (cursorIdx_ == 0) ? (total - 1) : (cursorIdx_ - 1);
        }
        return {true, {}, true, uiSnapshot()};
    case EzKeyEvent::SpecialKey::Tab:
        if (total > 0) {
            if (ev.shift) {
                cursorIdx_ = (cursorIdx_ == 0) ? (total - 1) : (cursorIdx_ - 1);
            } else {
                cursorIdx_ = (cursorIdx_ + 1) % total;
            }
        }
        return {true, {}, true, uiSnapshot()};
    case EzKeyEvent::SpecialKey::PageDown:
    case EzKeyEvent::SpecialKey::Space:
        if (total > 0) {
            const size_t nextPage = (curPage + 1) % totalPages;
            cursorIdx_ = nextPage * pageSize;
        }
        return {true, {}, true, uiSnapshot()};
    case EzKeyEvent::SpecialKey::PageUp:
        if (total > 0) {
            const size_t prevPage =
                (curPage == 0) ? (totalPages - 1) : (curPage - 1);
            cursorIdx_ = prevPage * pageSize;
        }
        return {true, {}, true, uiSnapshot()};
    case EzKeyEvent::SpecialKey::Enter:
        if (total > 0) {
            return commitCandidateAtGlobalIndex(cursorIdx_);
        }
        resetState();
        return {true, {}, true, uiSnapshot()};
    case EzKeyEvent::SpecialKey::BackSpace:
        mode_ = EzMode::CODING;
        noMatchHint_ = false;
        if (!config_.livePreview) {
            candidates_.clear();
            cursorIdx_ = 0;
        }
        return {true, {}, true, uiSnapshot()};
    case EzKeyEvent::SpecialKey::Escape:
        clearContext();
        resetState();
        return {true, {}, true, uiSnapshot()};
    case EzKeyEvent::SpecialKey::None:
        if (mainDict_.isInputCode(cp)) {
            std::string commit;
            if (config_.commitOnNextCode && cursorIdx_ < candidates_.size()) {
                const CandidateRankItem chosen = candidates_[cursorIdx_];
                commit = chosen.word;
                onCandidateCommitted(code_, commit);
            } else {
                commit = code_;
                clearContext();
            }
            resetState();
            code_.assign(1, static_cast<char>(cp));
            mode_ = EzMode::CODING;
            if (config_.livePreview) {
                queryCandidates();
            }
            return {true, std::move(commit), true, uiSnapshot()};
        }
        break;
    default:
        break;
    }

    return {false, {}, false, uiSnapshot()};
}

EzProcessResult EzCoreEngine::handleSentenceKey(const EzKeyEvent &ev) {
    const uint32_t cp =
        (ev.special == EzKeyEvent::SpecialKey::None)
            ? normalizeApostrophe(ev.unicode)
            : 0;

    // 0. Unambiguous Ctrl+, / Ctrl+. / Ctrl+; / Ctrl+' auto-commits sentence + full-width punctuation
    if (const std::string punct = matchCtrlPunctuation(ev); !punct.empty()) {
        closeSegmentPopup();
        std::string commit = flushSentenceCommit() + punct;
        clearContext();
        return {true, std::move(commit), true, uiSnapshot()};
    }

    // 1. Candidate popup open for a segment
    if (selectingSegment_) {
        if (ev.alt && !ev.ctrl && !ev.win) {
            const int selIdx = digitToPageIndex(cp, ev.numpadDigit);
            if (selIdx >= 0 &&
                static_cast<size_t>(selIdx) < currentPageItemCount()) {
                return selectCandidateAt(static_cast<size_t>(selIdx));
            }
            return {false, {}, false, uiSnapshot()};
        }
        if (ev.ctrl || ev.alt || ev.win) {
            return {false, {}, false, uiSnapshot()};
        }

        const int selIdx = digitToPageIndex(cp, ev.numpadDigit);
        if (selIdx >= 0 &&
            static_cast<size_t>(selIdx) < currentPageItemCount()) {
            return selectCandidateAt(static_cast<size_t>(selIdx));
        }

        const size_t total = segmentCandidates_.size();
        const size_t pageSize = static_cast<size_t>(config_.pageSize);
        const size_t totalPages =
            total == 0 ? 1 : (total + pageSize - 1) / pageSize;
        const size_t curPage = total == 0 ? 0 : (cursorIdx_ / pageSize);

        switch (ev.special) {
        case EzKeyEvent::SpecialKey::Right:
        case EzKeyEvent::SpecialKey::Down:
            if (total > 0) {
                cursorIdx_ = (cursorIdx_ + 1) % total;
            }
            return {true, {}, true, uiSnapshot()};
        case EzKeyEvent::SpecialKey::Left:
        case EzKeyEvent::SpecialKey::Up:
            if (total > 0) {
                cursorIdx_ = (cursorIdx_ == 0) ? (total - 1) : (cursorIdx_ - 1);
            }
            return {true, {}, true, uiSnapshot()};
        case EzKeyEvent::SpecialKey::Tab:
            if (total > 0) {
                if (ev.shift) {
                    cursorIdx_ =
                        (cursorIdx_ == 0) ? (total - 1) : (cursorIdx_ - 1);
                } else {
                    cursorIdx_ = (cursorIdx_ + 1) % total;
                }
            }
            return {true, {}, true, uiSnapshot()};
        case EzKeyEvent::SpecialKey::PageDown:
        case EzKeyEvent::SpecialKey::Space:
            if (total > 0) {
                const size_t nextPage = (curPage + 1) % totalPages;
                cursorIdx_ = nextPage * pageSize;
            }
            return {true, {}, true, uiSnapshot()};
        case EzKeyEvent::SpecialKey::PageUp:
            if (total > 0) {
                const size_t prevPage =
                    (curPage == 0) ? (totalPages - 1) : (curPage - 1);
                cursorIdx_ = prevPage * pageSize;
            }
            return {true, {}, true, uiSnapshot()};
        case EzKeyEvent::SpecialKey::Enter:
            if (total > 0) {
                return lockSegmentCandidateAtGlobalIndex(cursorIdx_);
            }
            closeSegmentPopup();
            return {true, {}, true, uiSnapshot()};
        case EzKeyEvent::SpecialKey::BackSpace:
        case EzKeyEvent::SpecialKey::Escape:
            closeSegmentPopup();
            return {true, {}, true, uiSnapshot()};
        case EzKeyEvent::SpecialKey::None:
            if (mainDict_.isInputCode(cp)) {
                closeSegmentPopup();
                // Fall through to normal key appending below
                break;
            }
            return {false, {}, false, uiSnapshot()};
        default:
            return {false, {}, false, uiSnapshot()};
        }
    }

    // Alt+1..9/0 direct quick lock on live horizontal strip (never hijacks unmodified 0..9!)
    if (ev.alt && !ev.ctrl && !ev.win) {
        const int selIdx = digitToPageIndex(cp, ev.numpadDigit);
        if (selIdx >= 0 &&
            static_cast<size_t>(selIdx) < liveCandidates_.size()) {
            return lockLiveCandidateAt(static_cast<size_t>(selIdx), false);
        }
        return {false, {}, false, uiSnapshot()};
    }

    if (ev.ctrl || ev.alt || ev.win) {
        return {false, {}, false, uiSnapshot()};
    }

    // 2. Popup closed: sentence composition editing
    switch (ev.special) {
    case EzKeyEvent::SpecialKey::Escape:
        clearContext();
        resetState();
        return {true, {}, true, uiSnapshot()};

    case EzKeyEvent::SpecialKey::Enter: {
        std::string commit = flushSentenceCommit();
        return {true, std::move(commit), true, uiSnapshot()};
    }

    case EzKeyEvent::SpecialKey::Left:
        if (!decodedSegments_.empty()) {
            if (segCursor_ > 0) {
                --segCursor_;
            }
            refreshLiveCandidates();
        }
        return {true, {}, true, uiSnapshot()};

    case EzKeyEvent::SpecialKey::Right:
        if (!decodedSegments_.empty()) {
            if (segCursor_ < decodedSegments_.size()) {
                ++segCursor_;
            }
            refreshLiveCandidates();
        }
        return {true, {}, true, uiSnapshot()};

    case EzKeyEvent::SpecialKey::Tab:
        if (!decodedSegments_.empty()) {
            const size_t cur = activeTargetSegmentIndex();
            const size_t last = decodedSegments_.size() - 1;
            if (ev.shift) {
                segCursor_ = (cur == 0) ? last : (cur - 1);
            } else {
                segCursor_ = (cur >= last) ? 0 : (cur + 1);
            }
            refreshLiveCandidates();
        }
        return {true, {}, true, uiSnapshot()};

    case EzKeyEvent::SpecialKey::Down:
        if (!decodedSegments_.empty()) {
            openSegmentPopup(activeTargetSegmentIndex());
        }
        return {true, {}, true, uiSnapshot()};

    case EzKeyEvent::SpecialKey::Space:
        noMatchHint_ = false;
        // ContinuousStream: Space instantly flips active segment to next candidate
        if (!decodedSegments_.empty()) {
            return cycleActiveSegmentCandidate();
        }
        return {true, {}, true, uiSnapshot()};

    case EzKeyEvent::SpecialKey::BackSpace:
        noMatchHint_ = false;
        if (!stream_.empty()) {
            stream_.pop_back();
            const size_t newLen = stream_.size();
            lockedSpans_.erase(
                std::remove_if(lockedSpans_.begin(), lockedSpans_.end(),
                               [newLen](const LockedSpan &lk) {
                                   return lk.endPos > newLen;
                               }),
                lockedSpans_.end());
            if (stream_.empty()) {
                resetState();
            } else {
                decodeSentence();
                segCursor_ = decodedSegments_.size();
                refreshLiveCandidates();
            }
        } else {
            resetState();
        }
        return {true, {}, true, uiSnapshot()};

    case EzKeyEvent::SpecialKey::None:
        if (const std::string endPunct = matchSentenceEndPunctuation(cp);
            !endPunct.empty()) {
            std::string commit = flushSentenceCommit() + endPunct;
            clearContext();
            return {true, std::move(commit), true, uiSnapshot()};
        }
        if (mainDict_.isInputCode(cp)) {
            noMatchHint_ = false;
            stream_.push_back(static_cast<char>(cp));
            decodeSentence();
            segCursor_ = decodedSegments_.size();
            std::string overflow = maybeOverflowAutoCommit();
            refreshLiveCandidates();
            return {true, std::move(overflow), true, uiSnapshot()};
        }
        if (config_.tempEnglishMode && isTempEnglishTrigger(cp)) {
            std::string commit = flushSentenceCommit();
            clearContext();
            code_.assign(1, static_cast<char>(cp));
            mode_ = EzMode::ENGLISH;
            return {true, std::move(commit), true, uiSnapshot()};
        }
        break;

    default:
        break;
    }

    return {false, {}, false, uiSnapshot()};
}

EzProcessResult EzCoreEngine::selectCandidateAt(size_t indexInPage) {
    if (mode_ == EzMode::SENTENCE && !selectingSegment_) {
        if (indexInPage >= liveCandidates_.size()) {
            return {false, {}, false, uiSnapshot()};
        }
        return lockLiveCandidateAt(indexInPage, false);
    }
    if (mode_ == EzMode::SENTENCE && selectingSegment_) {
        if (segmentCandidates_.empty()) {
            return {false, {}, false, uiSnapshot()};
        }
        const size_t pageSize = static_cast<size_t>(config_.pageSize);
        const size_t pageStart = (cursorIdx_ / pageSize) * pageSize;
        const size_t globalIdx = pageStart + indexInPage;
        if (indexInPage >= pageSize || globalIdx >= segmentCandidates_.size()) {
            return {false, {}, false, uiSnapshot()};
        }
        return lockSegmentCandidateAtGlobalIndex(globalIdx);
    }

    if (mode_ != EzMode::SHOWING || candidates_.empty()) {
        return {false, {}, false, uiSnapshot()};
    }
    const size_t pageSize = static_cast<size_t>(config_.pageSize);
    const size_t pageStart = (cursorIdx_ / pageSize) * pageSize;
    const size_t globalIdx = pageStart + indexInPage;
    if (indexInPage >= pageSize || globalIdx >= candidates_.size()) {
        return {false, {}, false, uiSnapshot()};
    }
    return commitCandidateAtGlobalIndex(globalIdx);
}

EzProcessResult EzCoreEngine::commitCandidateAtGlobalIndex(size_t globalIndex) {
    if (globalIndex >= candidates_.size()) {
        return {false, {}, false, uiSnapshot()};
    }
    const std::string chosenWord = candidates_[globalIndex].word;
    const std::string committedCode = code_;
    onCandidateCommitted(committedCode, chosenWord);
    resetState();
    return {true, chosenWord, true, uiSnapshot()};
}

void EzCoreEngine::onCandidateCommitted(const std::string &committedCode,
                                        const std::string &word) {
    if (isPureCJK(word)) {
        if (utf8CharCount(word) == 1 && !committedCode.empty() &&
            committedCode.size() <= 2 && committedCode[0] != '\\' &&
            committedCode[0] != '/') {
            recentChars_.push_back({committedCode, word});
            if (recentChars_.size() > kMaxRecentChars) {
                recentChars_.erase(recentChars_.begin());
            }
        } else {
            recentChars_.clear();
        }

        if (config_.learningMode != LearningOrder::Off) {
            learningStore_.recordSelection(committedCode, word);
        }
        if (config_.contextRanking && !lastCommittedWord_.empty()) {
            learningStore_.recordContext(lastCommittedWord_, word);
        }
        if (config_.autoPhrase && recentChars_.size() >= 2) {
            auto promoted = learningStore_.observeConsecutiveAtoms(
                recentChars_, config_.autoPhraseThreshold,
                [this](const std::string &c, const std::string &p) {
                    return mainDict_.hasExactEntry(c, p);
                });
            for (const auto &ap : promoted) {
                mainDict_.insertAutoPhrase(ap.code, ap.phrase);
            }
        }
        lastCommittedWord_ = word;
    } else {
        if (config_.learningMode != LearningOrder::Off) {
            learningStore_.recordSelection(committedCode, word);
        }
        clearContext();
    }

    if ((customFlushFn_ || !learningTsvPath_.empty()) &&
        learningStore_.shouldFlush(kFlushBatchSize)) {
        flushLearning();
    }
}

std::string
EzCoreEngine::lookupCharCodeCached(const std::string &singleChar) const {
    auto it = charCodeCache_.find(singleChar);
    if (it != charCodeCache_.end()) {
        return it->second;
    }
    std::string code = mainDict_.lookupCharCode(singleChar);
    charCodeCache_.emplace(singleChar, code);
    return code;
}

std::string EzCoreEngine::buildAuxDown() const {
    if (mode_ == EzMode::ENGLISH) {
        return kEnglishHint;
    }
    if ((mode_ == EzMode::CODING || mode_ == EzMode::SENTENCE) &&
        noMatchHint_) {
        return kNoMatchHint;
    }
    if (mode_ == EzMode::SENTENCE && selectingSegment_ &&
        !segmentCandidates_.empty() && cursorIdx_ < segmentCandidates_.size()) {
        const auto &sc = segmentCandidates_[cursorIdx_];
        const bool isReverse = (sc.code.size() > 1 && sc.code[0] == '\\');
        const bool shouldShow =
            (config_.radicalHintMode == RadicalHintMode::Always) ||
            (config_.radicalHintMode == RadicalHintMode::ReverseLookup &&
             isReverse);
        if (shouldShow) {
            return formatRadicalHint(
                sc.word, [this](const std::string &singleChar) {
                    return lookupCharCodeCached(singleChar);
                });
        }
    }
    if (mode_ == EzMode::SHOWING && !candidates_.empty() &&
        cursorIdx_ < candidates_.size()) {
        const bool isReverse = (code_.size() > 1 && code_[0] == '\\');
        const bool shouldShow =
            (config_.radicalHintMode == RadicalHintMode::Always) ||
            (config_.radicalHintMode == RadicalHintMode::ReverseLookup &&
             isReverse);
        if (shouldShow) {
            return formatRadicalHint(
                candidates_[cursorIdx_].word,
                [this](const std::string &singleChar) {
                    return lookupCharCodeCached(singleChar);
                });
        }
    }
    return {};
}

EzUiSnapshot EzCoreEngine::uiSnapshot() const {
    EzUiSnapshot snap;
    snap.mode = mode_;

    if (mode_ == EzMode::ENGLISH) {
        snap.preeditUtf8 = code_;
    } else if (mode_ == EzMode::CODING || mode_ == EzMode::SHOWING) {
        snap.preeditUtf8 = renderCodePreview(code_);
    } else if (mode_ == EzMode::SENTENCE) {
        const bool hasTarget =
            !decodedSegments_.empty() &&
            (selectingSegment_ || segCursor_ < decodedSegments_.size());
        const size_t targetIdx =
            selectingSegment_ ? selectingSegIdx_ : segCursor_;

        for (size_t i = 0; i < decodedSegments_.size(); ++i) {
            const auto &seg = decodedSegments_[i];
            PreeditSegmentKind kind = PreeditSegmentKind::Converted;
            if (hasTarget && i == targetIdx) {
                kind = PreeditSegmentKind::Target;
                snap.preeditCaretUtf8Offset = snap.preeditUtf8.size();
            } else if (seg.isRaw) {
                kind = PreeditSegmentKind::RawCoding;
            } else if (seg.locked) {
                kind = PreeditSegmentKind::Locked;
            }
            snap.preeditUtf8 += seg.word;
            snap.preeditSegments.push_back({seg.word, kind});
        }

        if (snap.preeditCaretUtf8Offset == std::string::npos) {
            snap.preeditCaretUtf8Offset = snap.preeditUtf8.size();
        }
    }

    snap.auxDownUtf8 = buildAuxDown();

    if (mode_ == EzMode::SENTENCE && selectingSegment_ &&
        !segmentCandidates_.empty()) {
        snap.compactHorizontalStrip = false;
        const size_t pageSize = static_cast<size_t>(config_.pageSize);
        snap.totalPages =
            (segmentCandidates_.size() + pageSize - 1) / pageSize;
        snap.currentPage = cursorIdx_ / pageSize;
        snap.cursorInPage = cursorIdx_ % pageSize;
        const size_t pageStart = snap.currentPage * pageSize;
        const size_t pageEnd =
            (std::min)(segmentCandidates_.size(), pageStart + pageSize);
        snap.pageItems.reserve(pageEnd - pageStart);
        for (size_t i = pageStart; i < pageEnd; ++i) {
            snap.pageItems.push_back({segmentCandidates_[i].word, {}});
        }
    } else if (mode_ == EzMode::SENTENCE && !selectingSegment_ &&
               !liveCandidates_.empty()) {
        snap.compactHorizontalStrip = true;
        snap.totalPages = 1;
        snap.currentPage = 0;
        snap.cursorInPage = 0;
        const std::string curWord =
            (liveSegIdx_ < decodedSegments_.size())
                ? decodedSegments_[liveSegIdx_].word
                : std::string{};
        snap.pageItems.reserve(liveCandidates_.size());
        for (size_t i = 0; i < liveCandidates_.size(); ++i) {
            snap.pageItems.push_back({liveCandidates_[i].word, {}});
            if (!curWord.empty() && liveCandidates_[i].word == curWord) {
                snap.cursorInPage = i;
            }
        }
    } else if (!candidates_.empty() &&
               (mode_ == EzMode::SHOWING ||
                (mode_ == EzMode::CODING && config_.livePreview))) {
        const size_t pageSize = static_cast<size_t>(config_.pageSize);
        snap.totalPages = (candidates_.size() + pageSize - 1) / pageSize;
        snap.currentPage = cursorIdx_ / pageSize;
        snap.cursorInPage = cursorIdx_ % pageSize;
        const size_t pageStart = snap.currentPage * pageSize;
        const size_t pageEnd =
            (std::min)(candidates_.size(), pageStart + pageSize);
        snap.pageItems.reserve(pageEnd - pageStart);
        for (size_t i = pageStart; i < pageEnd; ++i) {
            snap.pageItems.push_back({candidates_[i].word, {}});
        }
    }

    snap.showCandidateWindow =
        !snap.pageItems.empty() || !snap.auxDownUtf8.empty();
    return snap;
}

} // namespace ez75
