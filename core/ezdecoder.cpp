#include "ezdecoder.h"

#include "ezradical.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

namespace ez75 {

namespace {

constexpr size_t kBeamWidth = 8;
constexpr size_t kMaxStreamSpanCands = 10;
constexpr double kNegInf = -1e18;
constexpr double kLockedBonus = 100.0;

struct BeamState {
    double score = 0.0;
    std::string word;
    uint32_t lmWordId = EzLanguageModel::kInvalidWordId;
    size_t prevPos = 0;
    size_t prevIdx = 0;
    std::string code;
    bool locked = false;
    bool isRaw = false;
};

struct CandidateEdge {
    std::string code;
    std::string word;
    uint32_t dictRank = 0;
    int flagPriority = 2;
    bool isRaw = false;
    uint32_t lmWordId = EzLanguageModel::kInvalidWordId;
    size_t charLen = 0;
    double staticScore = 0.0;
    double uniTotalScore = 0.0;
};

bool overlapsAnyLock(size_t s, size_t e,
                     const std::vector<LockedSpan> &locks) {
    for (const auto &lk : locks) {
        if (s < lk.endPos && lk.startPos < e) {
            return true;
        }
    }
    return false;
}

bool violatesLock(size_t s, size_t e, const std::string &word,
                  const std::vector<LockedSpan> &locks) {
    for (const auto &lk : locks) {
        if (s < lk.endPos && lk.startPos < e) {
            if (!(s == lk.startPos && e == lk.endPos && word == lk.word)) {
                return true;
            }
        }
    }
    return false;
}

bool overlapsOtherLock(size_t s, size_t e, size_t ignoreStart, size_t ignoreEnd,
                       const std::vector<LockedSpan> &locks) {
    for (const auto &lk : locks) {
        if (lk.startPos == ignoreStart && lk.endPos == ignoreEnd) {
            continue;
        }
        if (s < lk.endPos && lk.startPos < e) {
            return true;
        }
    }
    return false;
}

void precomputeEdge(CandidateEdge &edge, const EzDecoderContext &ctx,
                    bool streamMode) {
    if (edge.isRaw) {
        edge.lmWordId = EzLanguageModel::kInvalidWordId;
        edge.charLen = utf8CharCount(edge.word);
        edge.staticScore = streamMode ? -15.0 : -20.0;
        edge.uniTotalScore = edge.staticScore;
        return;
    }

    edge.charLen = utf8CharCount(edge.word);
    const double logRank = std::log10(1.0 + static_cast<double>(edge.dictRank));

    double penalty = -0.20 - 0.08 * logRank;
    if (streamMode && edge.code.size() == 1 && edge.charLen == 1) {
        penalty -= 0.25;
    }

    double bonus = 0.0;
    if (ctx.learningStore != nullptr &&
        ctx.learningMode != LearningOrder::Off &&
        ctx.learningStore->size() > 0) {
        if (auto st = ctx.learningStore->lookup(edge.code, edge.word)) {
            bonus += 0.8 * std::log10(1.0 + static_cast<double>(st->count));
            if (ctx.learningMode == LearningOrder::MRU) {
                bonus += 0.3;
            }
        }
    }
    if (edge.flagPriority <= 1) {
        bonus += 1.0;
    }
    edge.staticScore = penalty + bonus;

    double base = 0.0;
    if (ctx.lm != nullptr && ctx.lm->isOpen()) {
        edge.lmWordId = ctx.lm->wordId(edge.word);
        if (edge.lmWordId != EzLanguageModel::kInvalidWordId) {
            base = ctx.lm->unigramLogProbById(edge.lmWordId);
        } else if (edge.charLen >= 2) {
            const size_t clampedLen =
                (std::min)(edge.charLen, static_cast<size_t>(4));
            base = -6.8 + 0.4 * static_cast<double>(clampedLen);
        } else {
            base = -8.5 - 0.3 * logRank;
        }
    } else {
        edge.lmWordId = EzLanguageModel::kInvalidWordId;
        base = -2.0 - 0.8 * logRank +
               1.5 * static_cast<double>(edge.charLen > 0 ? edge.charLen - 1
                                                          : 0);
    }

    edge.uniTotalScore = base + edge.staticScore;
}

double scoreEdgeFromBeam(const BeamState &prev, const CandidateEdge &edge,
                         const EzDecoderContext &ctx) {
    if (edge.isRaw) {
        return edge.staticScore;
    }

    double base = 0.0;
    if (ctx.lm != nullptr && ctx.lm->isOpen()) {
        if (edge.lmWordId != EzLanguageModel::kInvalidWordId) {
            base = ctx.lm->bigramLogProbByIds(prev.lmWordId, edge.lmWordId);
        } else if (edge.charLen >= 2) {
            const size_t clampedLen =
                (std::min)(edge.charLen, static_cast<size_t>(4));
            base = -6.8 + 0.4 * static_cast<double>(clampedLen);
        } else {
            base = -8.5 -
                   0.3 * std::log10(1.0 + static_cast<double>(edge.dictRank));
        }
    } else {
        base = -2.0 -
               0.8 * std::log10(1.0 + static_cast<double>(edge.dictRank)) +
               1.5 * static_cast<double>(edge.charLen > 0 ? edge.charLen - 1
                                                          : 0);
    }

    double ctxBonus = 0.0;
    if (ctx.contextRanking && ctx.learningStore != nullptr &&
        ctx.learningStore->bigramSize() > 0 && !prev.word.empty()) {
        if (auto bst =
                ctx.learningStore->lookupContext(prev.word, edge.word)) {
            ctxBonus =
                1.5 * std::log10(1.0 + static_cast<double>(bst->count));
        }
    }

    return base + edge.staticScore + ctxBonus;
}

std::vector<CandidateEdge> dedupAndPruneEdges(
    const std::string &code, const std::vector<CandidateRankItem> &items,
    const EzDecoderContext &ctx, bool streamMode, size_t maxCount,
    bool multiCharOnly = false) {
    std::unordered_map<std::string, size_t> seen;
    std::vector<CandidateEdge> edges;
    edges.reserve(items.size());
    uint32_t rank = 0;
    for (const auto &it : items) {
        if (multiCharOnly && utf8CharCount(it.word) < 2) {
            ++rank;
            continue;
        }
        auto sit = seen.find(it.word);
        if (sit == seen.end()) {
            seen.emplace(it.word, edges.size());
            edges.push_back({code, it.word, rank, it.flagPriority, false});
        } else if (it.flagPriority < edges[sit->second].flagPriority) {
            edges[sit->second].flagPriority = it.flagPriority;
        }
        ++rank;
    }

    for (auto &edge : edges) {
        precomputeEdge(edge, ctx, streamMode);
    }
    std::stable_sort(edges.begin(), edges.end(),
                     [](const CandidateEdge &a, const CandidateEdge &b) {
                         return a.uniTotalScore > b.uniTotalScore;
                     });
    if (edges.size() > maxCount) {
        edges.resize(maxCount);
    }
    return edges;
}

void pruneBeam(std::vector<BeamState> &states) {
    if (states.empty()) {
        return;
    }
    std::unordered_map<std::string, size_t> bestByWord;
    bestByWord.reserve(states.size());
    for (size_t i = 0; i < states.size(); ++i) {
        auto it = bestByWord.find(states[i].word);
        if (it == bestByWord.end() ||
            states[i].score > states[it->second].score) {
            bestByWord[states[i].word] = i;
        }
    }

    std::vector<BeamState> kept;
    kept.reserve(bestByWord.size());
    for (const auto &kv : bestByWord) {
        kept.push_back(std::move(states[kv.second]));
    }
    std::sort(kept.begin(), kept.end(),
              [](const BeamState &a, const BeamState &b) {
                  return a.score > b.score;
              });
    if (kept.size() > kBeamWidth) {
        kept.resize(kBeamWidth);
    }
    states = std::move(kept);
}

std::vector<DecodedSegment>
backtrackBeam(const std::vector<std::vector<BeamState>> &dp, size_t n) {
    if (dp[n].empty()) {
        return {};
    }
    size_t bestIdx = 0;
    double bestScore = kNegInf;
    for (size_t i = 0; i < dp[n].size(); ++i) {
        if (dp[n][i].score > bestScore) {
            bestScore = dp[n][i].score;
            bestIdx = i;
        }
    }

    std::vector<DecodedSegment> segs;
    size_t pos = n;
    size_t idx = bestIdx;
    while (pos > 0) {
        const BeamState &st = dp[pos][idx];
        segs.push_back(
            {st.prevPos, pos, st.code, st.word, st.locked, st.isRaw});
        pos = st.prevPos;
        idx = st.prevIdx;
    }
    std::reverse(segs.begin(), segs.end());
    return segs;
}

std::string renderRawCode(const std::string &code) {
    if (code.size() > 1 && code[0] == '\\') {
        return codeToZhuyin(code);
    }
    return codeToRadicals(code);
}

} // namespace

bool lookupCodeWithFallbacks(const std::string &code,
                             const EzDecoderContext &ctx,
                             std::vector<CandidateRankItem> &out,
                             size_t maxExactCodeLen) {
    out.clear();
    if (ctx.mainDict == nullptr || code.empty()) {
        return false;
    }

    // Stage 1: Unified dictionary exact match + runtime auto-phrase overlay
    // (capped at maxExactCodeLen so Classic mode ignores 5..10-key stream words)
    if (code.size() <= maxExactCodeLen) {
        ctx.mainDict->matchExact(code, out, 0, 2, true);
    }

    // Stage 2: Lazy-loaded zhuyin single-char reverse lookup for '\' prefix
    if (code.size() > 1 && code[0] == '\\') {
        if (ctx.ensureZhuyin) {
            ctx.ensureZhuyin();
        }
        if (ctx.zhuyinDict != nullptr && ctx.zhuyinDict->isOpen()) {
            const uint32_t baseOffset = ctx.mainDict->entryCount() + 100000u;
            ctx.zhuyinDict->matchExact(code, out, baseOffset, 2, false);
        }
    }

    // Stage 3: Dynamic phrase-slicing fallback when exact lookups return empty
    if (out.empty()) {
        size_t pos1Based = 0;
        std::vector<std::string> prefixes =
            phraseSlicePrefixes(code, pos1Based);
        if (pos1Based >= 1 && !prefixes.empty()) {
            std::unordered_set<std::string> seenChars;
            uint32_t sliceIdx = 0;
            for (const auto &prefix : prefixes) {
                std::vector<CandidateRankItem> phraseMatches;
                ctx.mainDict->matchExact(prefix, phraseMatches, 0, 2, true);
                for (const auto &pm : phraseMatches) {
                    if (utf8CharCount(pm.word) < 2) {
                        continue;
                    }
                    std::string ch = utf8CharAt(pm.word, pos1Based - 1);
                    if (ch.empty()) {
                        continue;
                    }
                    if (seenChars.insert(ch).second) {
                        out.push_back({code, std::move(ch), sliceIdx++, 2});
                    }
                }
            }
        }
    }

    return !out.empty();
}

std::vector<DecodedSegment>
decodeStream(const std::string &stream,
             const std::vector<LockedSpan> &lockedSpans,
             const std::string &prevContextWord, const EzDecoderContext &ctx) {
    const size_t n = stream.size();
    if (n == 0) {
        return {};
    }

    const uint32_t prevCtxId =
        (ctx.lm != nullptr && ctx.lm->isOpen() && !prevContextWord.empty())
            ? ctx.lm->wordId(prevContextWord)
            : EzLanguageModel::kInvalidWordId;

    std::vector<std::vector<BeamState>> dp(n + 1);
    dp[0].push_back({0.0, prevContextWord, prevCtxId, 0, 0, {}, false, false});

    std::vector<CandidateRankItem> tmpItems;
    for (size_t i = 0; i < n; ++i) {
        if (dp[i].empty()) {
            continue;
        }
        pruneBeam(dp[i]);
        const auto &beam = dp[i];

        // Inject forced locked edges starting at i
        for (const auto &lk : lockedSpans) {
            if (lk.startPos == i && lk.endPos > i && lk.endPos <= n) {
                const uint32_t lkId =
                    (ctx.lm != nullptr && ctx.lm->isOpen())
                        ? ctx.lm->wordId(lk.word)
                        : EzLanguageModel::kInvalidWordId;
                for (size_t b = 0; b < beam.size(); ++b) {
                    dp[lk.endPos].push_back({beam[b].score + kLockedBonus,
                                             lk.word, lkId, i, b, lk.code, true,
                                             false});
                }
            }
        }

        // Full-code span edges [i, i+L) using unified mainDict (up to 10 keys, FULL_CODE_BIT only)
        if (ctx.mainDict != nullptr && ctx.mainDict->isOpen()) {
            const size_t maxSpan =
                (std::min)(static_cast<size_t>(ctx.mainDict->maxCodeLen()),
                           static_cast<size_t>(10));
            const size_t maxL = (std::min)(maxSpan, n - i);
            for (size_t L = 1; L <= maxL; ++L) {
                const std::string sub = stream.substr(i, L);
                tmpItems.clear();
                ctx.mainDict->matchExactFullCode(sub, tmpItems, 0, 2, true);
                if (tmpItems.empty()) {
                    continue;
                }
                auto edges = dedupAndPruneEdges(
                    sub, tmpItems, ctx, true, kMaxStreamSpanCands, false);
                for (const auto &edge : edges) {
                    if (violatesLock(i, i + L, edge.word, lockedSpans)) {
                        continue;
                    }
                    for (size_t b = 0; b < beam.size(); ++b) {
                        const double s =
                            beam[b].score +
                            scoreEdgeFromBeam(beam[b], edge, ctx);
                        dp[i + L].push_back({s, edge.word, edge.lmWordId, i, b,
                                             edge.code, false, false});
                    }
                }
            }
        }

        // Always allow raw single-key fallback when not overlapping a lock
        if (!overlapsAnyLock(i, i + 1, lockedSpans)) {
            const std::string sub = stream.substr(i, 1);
            dp[i + 1].push_back({beam[0].score - 15.0, renderRawCode(sub),
                                 EzLanguageModel::kInvalidWordId, i, 0, sub,
                                 false, true});
        }
    }

    return backtrackBeam(dp, n);
}

std::vector<SegmentCandidate> queryStreamSegmentCandidates(
    const std::string &stream, size_t segStart, size_t segEnd,
    const std::vector<LockedSpan> &lockedSpans,
    const std::string &prevContextWord, const EzDecoderContext &ctx,
    bool includeAltLengths) {
    if (ctx.mainDict == nullptr || !ctx.mainDict->isOpen() ||
        segStart >= stream.size() || segEnd <= segStart ||
        segEnd > stream.size()) {
        return {};
    }

    std::vector<SegmentCandidate> primary;
    std::vector<SegmentCandidate> alt;
    std::unordered_set<std::string> seenKey;

    BeamState prevState;
    prevState.word = prevContextWord;
    if (ctx.lm != nullptr && ctx.lm->isOpen() && !prevContextWord.empty()) {
        prevState.lmWordId = ctx.lm->wordId(prevContextWord);
    }

    auto addItems = [&](size_t e, const std::string &code,
                        const std::vector<CandidateRankItem> &items,
                        std::vector<SegmentCandidate> &dst) {
        uint32_t rank = 0;
        for (const auto &it : items) {
            const std::string k = it.word + "\x1f" + std::to_string(e);
            if (!seenKey.insert(k).second) {
                ++rank;
                continue;
            }
            CandidateEdge edge{code, it.word, rank, it.flagPriority, false};
            precomputeEdge(edge, ctx, true);
            const double sc = scoreEdgeFromBeam(prevState, edge, ctx);
            dst.push_back({segStart, e, code, it.word, sc, false});
            ++rank;
        }
    };

    // Exact active span [segStart, segEnd) with FULL_CODE_BIT only
    const size_t activeLen = segEnd - segStart;
    const std::string activeCode = stream.substr(segStart, activeLen);
    std::vector<CandidateRankItem> items;
    ctx.mainDict->matchExactFullCode(activeCode, items, 0, 2, true);
    addItems(segEnd, activeCode, items, primary);

    // Alternative lengths maxSpan..1 starting at segStart
    if (includeAltLengths) {
        const size_t maxSpan =
            (std::min)(static_cast<size_t>(ctx.mainDict->maxCodeLen()),
                       static_cast<size_t>(10));
        const size_t maxL = (std::min)(maxSpan, stream.size() - segStart);
        for (size_t L = maxL; L >= 1; --L) {
            if (L == activeLen) {
                continue;
            }
            const size_t altEnd = segStart + L;
            if (overlapsOtherLock(segStart, altEnd, segStart, segEnd,
                                  lockedSpans)) {
                continue;
            }
            const std::string sub = stream.substr(segStart, L);
            items.clear();
            ctx.mainDict->matchExactFullCode(sub, items, 0, 2, true);
            addItems(altEnd, sub, items, alt);
        }
    }

    auto cmp = [](const SegmentCandidate &a, const SegmentCandidate &b) {
        return a.score > b.score;
    };
    std::stable_sort(primary.begin(), primary.end(), cmp);
    std::stable_sort(alt.begin(), alt.end(), cmp);

    primary.insert(primary.end(), alt.begin(), alt.end());
    if (primary.empty()) {
        primary.push_back(
            {segStart, segEnd, activeCode, renderRawCode(activeCode), -15.0,
             true});
    }
    return primary;
}

} // namespace ez75
