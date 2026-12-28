#include "ezlearning.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <limits>

namespace ez75 {

namespace {

bool decodeNextUtf8(std::string_view text, size_t &pos, uint32_t &cp) {
    if (pos >= text.size()) {
        return false;
    }
    unsigned char b0 = static_cast<unsigned char>(text[pos]);
    if (b0 < 0x80) {
        cp = b0;
        pos += 1;
        return true;
    }
    if ((b0 & 0xE0) == 0xC0 && pos + 1 < text.size()) {
        unsigned char b1 = static_cast<unsigned char>(text[pos + 1]);
        if ((b1 & 0xC0) != 0x80) {
            return false;
        }
        cp = ((b0 & 0x1F) << 6) | (b1 & 0x3F);
        if (cp < 0x80) {
            return false;
        }
        pos += 2;
        return true;
    }
    if ((b0 & 0xF0) == 0xE0 && pos + 2 < text.size()) {
        unsigned char b1 = static_cast<unsigned char>(text[pos + 1]);
        unsigned char b2 = static_cast<unsigned char>(text[pos + 2]);
        if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80) {
            return false;
        }
        cp = ((b0 & 0x0F) << 12) | ((b1 & 0x3F) << 6) | (b2 & 0x3F);
        if (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF)) {
            return false;
        }
        pos += 3;
        return true;
    }
    if ((b0 & 0xF8) == 0xF0 && pos + 3 < text.size()) {
        unsigned char b1 = static_cast<unsigned char>(text[pos + 1]);
        unsigned char b2 = static_cast<unsigned char>(text[pos + 2]);
        unsigned char b3 = static_cast<unsigned char>(text[pos + 3]);
        if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80 ||
            (b3 & 0xC0) != 0x80) {
            return false;
        }
        cp = ((b0 & 0x07) << 18) | ((b1 & 0x3F) << 12) | ((b2 & 0x3F) << 6) |
             (b3 & 0x3F);
        if (cp < 0x10000 || cp > 0x10FFFF) {
            return false;
        }
        pos += 4;
        return true;
    }
    return false;
}

bool isCJKCodepoint(uint32_t cp) {
    return (cp >= 0x4E00 && cp <= 0x9FFF) || (cp >= 0x3400 && cp <= 0x4DBF);
}

bool isValidAtomCode(const std::string &code) {
    return !code.empty() && code.size() <= 2 && code[0] != '\\' &&
           code[0] != '/';
}

std::filesystem::path utf8ToPath(const std::string &utf8Path) {
    return std::filesystem::u8path(utf8Path);
}

std::vector<std::string_view> splitTabs(std::string_view line) {
    std::vector<std::string_view> parts;
    size_t start = 0;
    while (true) {
        size_t pos = line.find('\t', start);
        if (pos == std::string_view::npos) {
            parts.push_back(line.substr(start));
            break;
        }
        parts.push_back(line.substr(start, pos - start));
        start = pos + 1;
    }
    return parts;
}

} // namespace

size_t utf8CharCount(std::string_view utf8Text) {
    size_t pos = 0;
    size_t count = 0;
    uint32_t cp = 0;
    while (pos < utf8Text.size()) {
        if (!decodeNextUtf8(utf8Text, pos, cp)) {
            return 0;
        }
        ++count;
    }
    return count;
}

bool isPureCJK(std::string_view utf8Text) {
    if (utf8Text.empty()) {
        return false;
    }
    size_t pos = 0;
    uint32_t cp = 0;
    while (pos < utf8Text.size()) {
        if (!decodeNextUtf8(utf8Text, pos, cp) || !isCJKCodepoint(cp)) {
            return false;
        }
    }
    return true;
}

std::string buildEzPhraseCode(const std::vector<CommittedAtom> &atoms,
                              size_t startIdx, size_t len) {
    if (len < 2 || len > 4 || startIdx + len > atoms.size()) {
        return {};
    }
    for (size_t i = 0; i < len; ++i) {
        const auto &a = atoms[startIdx + i];
        if (!isValidAtomCode(a.code) || !isPureCJK(a.word) ||
            utf8CharCount(a.word) != 1) {
            return {};
        }
    }
    if (len == 2) {
        std::string code = atoms[startIdx].code + atoms[startIdx + 1].code;
        return code.size() <= 6 ? code : std::string{};
    }
    std::string code;
    code.reserve(len);
    for (size_t i = 0; i < len; ++i) {
        code.push_back(atoms[startIdx + i].code[0]);
    }
    return code;
}

std::string EzLearningStore::makeKey(const std::string &first,
                                     const std::string &second) {
    std::string key;
    key.reserve(first.size() + 1 + second.size());
    key.append(first);
    key.push_back('\t');
    key.append(second);
    return key;
}

void EzLearningStore::upsertNested(NestedMap &map, size_t &totalCount,
                                   const std::string &outer,
                                   const std::string &inner,
                                   const LearningStats &stats) {
    auto &bucket = map[outer];
    auto [it, inserted] = bucket.emplace(inner, stats);
    if (inserted) {
        ++totalCount;
    } else {
        it->second = stats;
    }
}

void EzLearningStore::pruneNested(NestedMap &map, size_t &totalCount,
                                  size_t maxEntries) {
    if (totalCount <= maxEntries) {
        return;
    }
    size_t target = (maxEntries * 4) / 5;
    size_t removeCount = totalCount - target;

    struct EntryRef {
        std::string outer;
        std::string inner;
        uint32_t count;
        uint64_t lastUsedSeq;
    };
    std::vector<EntryRef> refs;
    refs.reserve(totalCount);
    for (const auto &[outer, bucket] : map) {
        for (const auto &[inner, s] : bucket) {
            refs.push_back({outer, inner, s.count, s.lastUsedSeq});
        }
    }
    std::nth_element(refs.begin(), refs.begin() + removeCount, refs.end(),
                     [](const EntryRef &a, const EntryRef &b) {
                         if (a.count != b.count) {
                             return a.count < b.count;
                         }
                         return a.lastUsedSeq < b.lastUsedSeq;
                     });
    for (size_t i = 0; i < removeCount; ++i) {
        auto oit = map.find(refs[i].outer);
        if (oit != map.end()) {
            if (oit->second.erase(refs[i].inner) > 0) {
                --totalCount;
            }
            if (oit->second.empty()) {
                map.erase(oit);
            }
        }
    }
}

void EzLearningStore::pruneTo(size_t maxUnigrams, size_t maxBigrams) {
    if (totalUnigrams_ > maxUnigrams) {
        pruneNested(stats_, totalUnigrams_, maxUnigrams);
        dirty_ = true;
    }
    if (totalBigrams_ > maxBigrams) {
        pruneNested(bigrams_, totalBigrams_, maxBigrams);
        dirty_ = true;
    }
}

bool EzLearningStore::load(const std::string &path) {
    namespace fs = std::filesystem;
    stats_.clear();
    bigrams_.clear();
    totalUnigrams_ = 0;
    totalBigrams_ = 0;
    autoPhraseObs_.clear();
    autoPhrases_.clear();
    autoPhraseSet_.clear();
    seqCounter_ = 0;
    pendingWrites_ = 0;
    dirty_ = false;

    std::error_code ec;
    fs::path targetPath = utf8ToPath(path);
    if (!fs::exists(targetPath, ec)) {
        return !ec;
    }

    std::ifstream in(targetPath);
    if (!in.is_open()) {
        return false;
    }

    auto parseAndInsert = [&](std::string_view first, std::string_view second,
                              std::string_view countStr,
                              std::string_view seqStr, NestedMap &target,
                              size_t &counter) {
        if (first.empty() || second.empty()) {
            return;
        }
        try {
            unsigned long countVal = std::stoul(std::string(countStr));
            unsigned long long seqVal = std::stoull(std::string(seqStr));
            if (countVal > std::numeric_limits<uint32_t>::max()) {
                countVal = std::numeric_limits<uint32_t>::max();
            }
            LearningStats s{static_cast<uint32_t>(countVal),
                            static_cast<uint64_t>(seqVal)};
            upsertNested(target, counter, std::string(first),
                         std::string(second), s);
            if (s.lastUsedSeq > seqCounter_) {
                seqCounter_ = s.lastUsedSeq;
            }
        } catch (const std::exception &) {
        }
    };

    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }
        auto parts = splitTabs(line);
        if (parts.size() == 5 && parts[0] == "U") {
            parseAndInsert(parts[1], parts[2], parts[3], parts[4], stats_,
                           totalUnigrams_);
        } else if (parts.size() == 5 && parts[0] == "B") {
            parseAndInsert(parts[1], parts[2], parts[3], parts[4], bigrams_,
                           totalBigrams_);
        } else if (parts.size() == 3 && parts[0] == "P") {
            std::string code(parts[1]);
            std::string phrase(parts[2]);
            if (!code.empty() && !phrase.empty()) {
                std::string key = makeKey(code, phrase);
                if (autoPhraseSet_.insert(std::move(key)).second) {
                    autoPhrases_.push_back({std::move(code), std::move(phrase)});
                }
            }
        } else if (parts.size() == 4) {
            // Backward compatibility with Phase 1 4-column TSV format
            parseAndInsert(parts[0], parts[1], parts[2], parts[3], stats_,
                           totalUnigrams_);
        }
    }

    return true;
}

bool EzLearningStore::writeTsvFile(const std::string &tempPath) {
    if (totalUnigrams_ > kMaxUnigrams) {
        pruneNested(stats_, totalUnigrams_, kMaxUnigrams);
    }
    if (totalBigrams_ > kMaxBigrams) {
        pruneNested(bigrams_, totalBigrams_, kMaxBigrams);
    }

    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path tmpPath = utf8ToPath(tempPath);
    if (tmpPath.has_parent_path()) {
        fs::create_directories(tmpPath.parent_path(), ec);
        if (ec) {
            return false;
        }
    }

    std::ofstream out(tmpPath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }
    for (const auto &[code, bucket] : stats_) {
        for (const auto &[word, s] : bucket) {
            out << "U\t" << code << '\t' << word << '\t' << s.count << '\t'
                << s.lastUsedSeq << '\n';
        }
    }
    for (const auto &[prev, bucket] : bigrams_) {
        for (const auto &[cur, s] : bucket) {
            out << "B\t" << prev << '\t' << cur << '\t' << s.count << '\t'
                << s.lastUsedSeq << '\n';
        }
    }
    for (const auto &ap : autoPhrases_) {
        out << "P\t" << ap.code << '\t' << ap.phrase << '\n';
    }
    out.flush();
    if (!out.good()) {
        out.close();
        fs::remove(tmpPath, ec);
        return false;
    }
    return true;
}

bool EzLearningStore::save(const std::string &path) {
    if (!dirty_) {
        return true;
    }

    namespace fs = std::filesystem;
    std::error_code ec;
    const std::string tmpStr = path + ".tmp";
    if (!writeTsvFile(tmpStr)) {
        return false;
    }

    fs::path tmpPath = utf8ToPath(tmpStr);
    fs::path targetPath = utf8ToPath(path);
    fs::rename(tmpPath, targetPath, ec);
    if (ec) {
        fs::remove(tmpPath, ec);
        return false;
    }

    markClean();
    return true;
}

void EzLearningStore::mergeFrom(const EzLearningStore &other) {
    auto mergeNested = [this](NestedMap &dst, size_t &dstTotal,
                              const NestedMap &src) {
        for (const auto &[outer, bucket] : src) {
            auto &dstBucket = dst[outer];
            for (const auto &[inner, s] : bucket) {
                auto [it, inserted] = dstBucket.emplace(inner, s);
                if (inserted) {
                    ++dstTotal;
                } else {
                    if (s.count > it->second.count) {
                        it->second.count = s.count;
                    }
                    if (s.lastUsedSeq > it->second.lastUsedSeq) {
                        it->second.lastUsedSeq = s.lastUsedSeq;
                    }
                }
                if (s.lastUsedSeq > seqCounter_) {
                    seqCounter_ = s.lastUsedSeq;
                }
            }
        }
    };

    mergeNested(stats_, totalUnigrams_, other.stats_);
    mergeNested(bigrams_, totalBigrams_, other.bigrams_);

    for (const auto &ap : other.autoPhrases_) {
        std::string key = makeKey(ap.code, ap.phrase);
        if (autoPhraseSet_.insert(std::move(key)).second) {
            autoPhrases_.push_back(ap);
        }
    }

    if (other.seqCounter_ > seqCounter_) {
        seqCounter_ = other.seqCounter_;
    }

    if (totalUnigrams_ > kMaxUnigrams) {
        pruneNested(stats_, totalUnigrams_, kMaxUnigrams);
    }
    if (totalBigrams_ > kMaxBigrams) {
        pruneNested(bigrams_, totalBigrams_, kMaxBigrams);
    }
    dirty_ = true;
}

void EzLearningStore::recordSelection(const std::string &code,
                                      const std::string &word) {
    if (code.empty() || word.empty()) {
        return;
    }
    ++seqCounter_;
    auto &bucket = stats_[code];
    auto [it, inserted] = bucket.emplace(word, LearningStats{1, seqCounter_});
    if (inserted) {
        ++totalUnigrams_;
    } else {
        if (it->second.count < std::numeric_limits<uint32_t>::max()) {
            ++it->second.count;
        }
        it->second.lastUsedSeq = seqCounter_;
    }
    dirty_ = true;
    ++pendingWrites_;
}

void EzLearningStore::recordContext(const std::string &prevWord,
                                    const std::string &curWord) {
    if (prevWord.empty() || curWord.empty()) {
        return;
    }
    ++seqCounter_;
    auto &bucket = bigrams_[prevWord];
    auto [it, inserted] = bucket.emplace(curWord, LearningStats{1, seqCounter_});
    if (inserted) {
        ++totalBigrams_;
    } else {
        if (it->second.count < std::numeric_limits<uint32_t>::max()) {
            ++it->second.count;
        }
        it->second.lastUsedSeq = seqCounter_;
    }
    dirty_ = true;
    ++pendingWrites_;
}

std::vector<AutoPhraseEntry> EzLearningStore::observeConsecutiveAtoms(
    const std::vector<CommittedAtom> &recentAtoms, int threshold,
    const std::function<bool(const std::string &code,
                             const std::string &phrase)> &alreadyExistsFn) {
    std::vector<AutoPhraseEntry> newlyLearned;
    if (threshold < 2) {
        threshold = 2;
    }

    for (size_t len = 2; len <= 4; ++len) {
        if (recentAtoms.size() < len) {
            continue;
        }
        size_t startIdx = recentAtoms.size() - len;
        std::string phraseCode = buildEzPhraseCode(recentAtoms, startIdx, len);
        if (phraseCode.empty()) {
            continue;
        }
        std::string phrase;
        for (size_t i = startIdx; i < recentAtoms.size(); ++i) {
            phrase += recentAtoms[i].word;
        }
        if (alreadyExistsFn && alreadyExistsFn(phraseCode, phrase)) {
            continue;
        }
        std::string key = makeKey(phraseCode, phrase);
        if (autoPhraseSet_.count(key) > 0) {
            continue;
        }
        if (autoPhraseObs_.size() > 2000) {
            for (auto it = autoPhraseObs_.begin(); it != autoPhraseObs_.end();) {
                if (it->second <= 1) {
                    it = autoPhraseObs_.erase(it);
                } else {
                    ++it;
                }
            }
        }
        int obsCount = ++autoPhraseObs_[key];
        if (obsCount >= threshold) {
            autoPhraseObs_.erase(key);
            autoPhraseSet_.insert(key);
            autoPhrases_.push_back({phraseCode, phrase});
            recordSelection(phraseCode, phrase);
            newlyLearned.push_back({std::move(phraseCode), std::move(phrase)});
        }
    }

    return newlyLearned;
}

bool EzLearningStore::shouldFlush(size_t batchThreshold) const {
    return dirty_ && pendingWrites_ >= batchThreshold;
}

std::optional<LearningStats>
EzLearningStore::lookup(const std::string &code,
                        const std::string &word) const {
    auto oit = stats_.find(code);
    if (oit == stats_.end()) {
        return std::nullopt;
    }
    auto iit = oit->second.find(word);
    if (iit == oit->second.end()) {
        return std::nullopt;
    }
    return iit->second;
}

std::optional<LearningStats>
EzLearningStore::lookupContext(const std::string &prevWord,
                               const std::string &curWord) const {
    auto oit = bigrams_.find(prevWord);
    if (oit == bigrams_.end()) {
        return std::nullopt;
    }
    auto iit = oit->second.find(curWord);
    if (iit == oit->second.end()) {
        return std::nullopt;
    }
    return iit->second;
}

void EzLearningStore::sortCandidates(const std::string &code,
                                     std::vector<CandidateRankItem> &items,
                                     LearningOrder order,
                                     const std::string &prevWord,
                                     bool useContext) const {
    // Deduplicate candidate words (e.g. legacy user.dict + main.dict both returning the same word)
    std::vector<CandidateRankItem> deduped;
    deduped.reserve(items.size());
    std::unordered_map<std::string, size_t> seenWordIndex;
    seenWordIndex.reserve(items.size());
    for (auto &it : items) {
        auto found = seenWordIndex.find(it.word);
        if (found == seenWordIndex.end()) {
            seenWordIndex.emplace(it.word, deduped.size());
            deduped.push_back(std::move(it));
        } else {
            auto &existing = deduped[found->second];
            if (it.flagPriority < existing.flagPriority) {
                existing.flagPriority = it.flagPriority;
            }
            if (it.dictIndex < existing.dictIndex) {
                existing.dictIndex = it.dictIndex;
            }
            if (!code.empty() && it.code == code && existing.code != code) {
                existing.code = std::move(it.code);
            }
        }
    }
    items = std::move(deduped);

    if (order == LearningOrder::Off) {
        std::stable_sort(items.begin(), items.end(),
                         [](const CandidateRankItem &a,
                            const CandidateRankItem &b) {
                             if (a.flagPriority != b.flagPriority) {
                                 return a.flagPriority < b.flagPriority;
                             }
                             return a.dictIndex < b.dictIndex;
                         });
        return;
    }

    // Single outer-table lookup per query: zero heap allocations in the inner loop
    const InnerMap *biBucket = nullptr;
    if (useContext && !prevWord.empty()) {
        auto bit = bigrams_.find(prevWord);
        if (bit != bigrams_.end()) {
            biBucket = &bit->second;
        }
    }
    const InnerMap *uniBucket = nullptr;
    if (!code.empty()) {
        auto uit = stats_.find(code);
        if (uit != stats_.end()) {
            uniBucket = &uit->second;
        }
    }

    struct Ranked {
        CandidateRankItem item;
        int tier;
        uint32_t count;
        uint64_t lastUsedSeq;
    };

    std::vector<Ranked> ranked;
    ranked.reserve(items.size());
    for (auto &it : items) {
        if (it.flagPriority == 0) {
            ranked.push_back({std::move(it), 0, 0, 0});
            continue;
        }
        if (biBucket) {
            auto ctx = biBucket->find(it.word);
            if (ctx != biBucket->end()) {
                ranked.push_back({std::move(it), 1, ctx->second.count,
                                  ctx->second.lastUsedSeq});
                continue;
            }
        }
        if (uniBucket) {
            auto found = uniBucket->find(it.word);
            if (found != uniBucket->end()) {
                ranked.push_back({std::move(it), 2, found->second.count,
                                  found->second.lastUsedSeq});
                continue;
            }
        } else if (!it.code.empty()) {
            auto found = lookup(it.code, it.word);
            if (found.has_value()) {
                ranked.push_back(
                    {std::move(it), 2, found->count, found->lastUsedSeq});
                continue;
            }
        }
        if (it.flagPriority == 1) {
            ranked.push_back({std::move(it), 3, 0, 0});
        } else {
            ranked.push_back({std::move(it), 4, 0, 0});
        }
    }

    std::stable_sort(ranked.begin(), ranked.end(),
                     [order](const Ranked &a, const Ranked &b) {
                         if (a.tier != b.tier) {
                             return a.tier < b.tier;
                         }
                         if (a.tier == 1 || a.tier == 2) {
                             if (order == LearningOrder::MRU) {
                                 if (a.lastUsedSeq != b.lastUsedSeq) {
                                     return a.lastUsedSeq > b.lastUsedSeq;
                                 }
                                 if (a.count != b.count) {
                                     return a.count > b.count;
                                 }
                             } else if (order == LearningOrder::Frequency) {
                                 if (a.count != b.count) {
                                     return a.count > b.count;
                                 }
                                 if (a.lastUsedSeq != b.lastUsedSeq) {
                                     return a.lastUsedSeq > b.lastUsedSeq;
                                 }
                             }
                         }
                         return a.item.dictIndex < b.item.dictIndex;
                     });

    for (size_t i = 0; i < ranked.size(); ++i) {
        items[i] = std::move(ranked[i].item);
    }
}

} // namespace ez75
