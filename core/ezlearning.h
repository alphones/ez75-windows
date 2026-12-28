#ifndef EZLEARNING_H
#define EZLEARNING_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ez75 {

enum class LearningOrder { Off, MRU, Frequency };

struct LearningStats {
    uint32_t count = 0;
    uint64_t lastUsedSeq = 0;
};

struct CandidateRankItem {
    std::string code;
    std::string word;
    uint32_t dictIndex = 0;
    int flagPriority = 2; // 0 = User, 1 = Auto (legacy user.dict), 2 = main dict
};

struct CommittedAtom {
    std::string code;
    std::string word;
};

struct AutoPhraseEntry {
    std::string code;
    std::string phrase;
};

bool isPureCJK(std::string_view utf8Text);
size_t utf8CharCount(std::string_view utf8Text);
std::string buildEzPhraseCode(const std::vector<CommittedAtom> &atoms,
                              size_t startIdx, size_t len);

class EzLearningStore {
public:
    static constexpr size_t kMaxUnigrams = 10000;
    static constexpr size_t kMaxBigrams = 20000;

    bool load(const std::string &path);
    bool save(const std::string &path);
    bool writeTsvFile(const std::string &tempPath);
    void mergeFrom(const EzLearningStore &other);
    void markClean() {
        dirty_ = false;
        pendingWrites_ = 0;
    }

    void recordSelection(const std::string &code, const std::string &word);
    void recordContext(const std::string &prevWord, const std::string &curWord);
    std::vector<AutoPhraseEntry> observeConsecutiveAtoms(
        const std::vector<CommittedAtom> &recentAtoms, int threshold,
        const std::function<bool(const std::string &code,
                                 const std::string &phrase)> &alreadyExistsFn);
    void pruneTo(size_t maxUnigrams, size_t maxBigrams);

    bool shouldFlush(size_t batchThreshold = 20) const;
    bool isDirty() const { return dirty_; }
    size_t size() const { return totalUnigrams_; }
    size_t bigramSize() const { return totalBigrams_; }
    const std::vector<AutoPhraseEntry> &autoPhrases() const {
        return autoPhrases_;
    }

    std::optional<LearningStats> lookup(const std::string &code,
                                        const std::string &word) const;
    std::optional<LearningStats> lookupContext(const std::string &prevWord,
                                               const std::string &curWord) const;

    void sortCandidates(const std::string &code,
                        std::vector<CandidateRankItem> &items,
                        LearningOrder order,
                        const std::string &prevWord = "",
                        bool useContext = false) const;

private:
    using InnerMap = std::unordered_map<std::string, LearningStats>;
    using NestedMap = std::unordered_map<std::string, InnerMap>;

    static std::string makeKey(const std::string &first,
                               const std::string &second);
    static void upsertNested(NestedMap &map, size_t &totalCount,
                             const std::string &outer,
                             const std::string &inner,
                             const LearningStats &stats);
    static void pruneNested(NestedMap &map, size_t &totalCount,
                            size_t maxEntries);

    NestedMap stats_;
    NestedMap bigrams_;
    size_t totalUnigrams_ = 0;
    size_t totalBigrams_ = 0;
    std::unordered_map<std::string, int> autoPhraseObs_;
    std::vector<AutoPhraseEntry> autoPhrases_;
    std::unordered_set<std::string> autoPhraseSet_;
    uint64_t seqCounter_ = 0;
    size_t pendingWrites_ = 0;
    bool dirty_ = false;
};

} // namespace ez75

#endif
