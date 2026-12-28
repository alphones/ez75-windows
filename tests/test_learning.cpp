#include "ezlearning.h"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <unordered_set>
#include <vector>

using ez75::AutoPhraseEntry;
using ez75::buildEzPhraseCode;
using ez75::CandidateRankItem;
using ez75::CommittedAtom;
using ez75::EzLearningStore;
using ez75::isPureCJK;
using ez75::LearningOrder;
using ez75::utf8CharCount;

namespace {

std::vector<CandidateRankItem> makeSampleItems() {
    return {
        {"ab", "甲", 10, 2},
        {"ab", "乙", 20, 2},
        {"ab", "丙", 30, 2},
        {"ab", "丁", 40, 1}, // legacy Auto without TSV stats
        {"ab", "戊", 50, 0}, // PhraseFlag::User
    };
}

void testMRUAndFrequency() {
    EzLearningStore store;
    store.recordSelection("ab", "乙"); // count=1, seq=1
    store.recordSelection("ab", "乙"); // count=2, seq=2
    store.recordSelection("ab", "乙"); // count=3, seq=3
    store.recordSelection("ab", "丙"); // count=1, seq=4

    auto mruItems = makeSampleItems();
    store.sortCandidates("ab", mruItems, LearningOrder::MRU);
    assert(mruItems[0].word == "戊");
    assert(mruItems[1].word == "丙");
    assert(mruItems[2].word == "乙");
    assert(mruItems[3].word == "丁");
    assert(mruItems[4].word == "甲");

    auto freqItems = makeSampleItems();
    store.sortCandidates("ab", freqItems, LearningOrder::Frequency);
    assert(freqItems[0].word == "戊");
    assert(freqItems[1].word == "乙");
    assert(freqItems[2].word == "丙");
    assert(freqItems[3].word == "丁");
    assert(freqItems[4].word == "甲");

    auto offItems = makeSampleItems();
    store.sortCandidates("ab", offItems, LearningOrder::Off);
    assert(offItems[0].word == "戊");
    assert(offItems[1].word == "丁");
    assert(offItems[2].word == "甲");
    assert(offItems[3].word == "乙");
    assert(offItems[4].word == "丙");
}

void testBigramContextRanking() {
    EzLearningStore store;
    // Global unigram favors 乙 heavily
    store.recordSelection("ab", "乙");
    store.recordSelection("ab", "乙");
    store.recordSelection("ab", "乙");

    // Context after "人工": 甲 appears twice, 丙 once (later)
    store.recordContext("人工", "甲");
    store.recordContext("人工", "甲");
    store.recordContext("人工", "丙");

    // With context disabled, unigram wins (乙 first among non-User)
    auto noCtx = makeSampleItems();
    store.sortCandidates("ab", noCtx, LearningOrder::MRU, "人工", false);
    assert(noCtx[0].word == "戊"); // User still Tier 0
    assert(noCtx[1].word == "乙");

    // With context enabled (MRU): User(戊) -> Bigram MRU(丙, 甲) -> Unigram(乙) -> Legacy Auto(丁)
    auto ctxMru = makeSampleItems();
    store.sortCandidates("ab", ctxMru, LearningOrder::MRU, "人工", true);
    assert(ctxMru[0].word == "戊");
    assert(ctxMru[1].word == "丙");
    assert(ctxMru[2].word == "甲");
    assert(ctxMru[3].word == "乙");
    assert(ctxMru[4].word == "丁");

    // With context enabled (Frequency): User(戊) -> Bigram Freq(甲, 丙) -> Unigram(乙) -> Legacy Auto(丁)
    auto ctxFreq = makeSampleItems();
    store.sortCandidates("ab", ctxFreq, LearningOrder::Frequency, "人工", true);
    assert(ctxFreq[0].word == "戊");
    assert(ctxFreq[1].word == "甲");
    assert(ctxFreq[2].word == "丙");
    assert(ctxFreq[3].word == "乙");
    assert(ctxFreq[4].word == "丁");
}

void testCJKHelpersAndEzPhraseCodes() {
    assert(isPureCJK("人工智慧"));
    assert(!isPureCJK("AI智慧"));
    assert(!isPureCJK("，"));
    assert(!isPureCJK(""));
    assert(utf8CharCount("輕鬆輸入") == 4);
    assert(utf8CharCount("a中b") == 3);

    // 2-char: full concatenation (up to 6 chars)
    std::vector<CommittedAtom> a2 = {{"o", "人"}, {"mm", "工"}};
    assert(buildEzPhraseCode(a2, 0, 2) == "omm");

    // 3-char: first key of each
    std::vector<CommittedAtom> a3 = {{"e8", "演"}, {"ht", "算"}, {"e/", "法"}};
    assert(buildEzPhraseCode(a3, 0, 3) == "ehe");

    // 4-char: first key of each
    std::vector<CommittedAtom> a4 = {
        {"om", "作"}, {"td", "業"}, {",3", "系"}, {"3-", "統"}};
    assert(buildEzPhraseCode(a4, 0, 4) == "ot,3");

    // Reject backslash/slash prefix or codes > 2 chars
    std::vector<CommittedAtom> bad1 = {{"\\", "的"}, {"o", "人"}};
    assert(buildEzPhraseCode(bad1, 0, 2).empty());
    std::vector<CommittedAtom> bad2 = {{"/r", "台"}, {"en", "灣"}};
    assert(buildEzPhraseCode(bad2, 0, 2).empty());
    std::vector<CommittedAtom> bad3 = {{"abc", "某"}, {"o", "人"}};
    assert(buildEzPhraseCode(bad3, 0, 2).empty());
}

void testAutoPhraseObservation() {
    EzLearningStore store;
    std::unordered_set<std::string> existing = {"aa\t甲甲"};
    auto existsFn = [&existing](const std::string &c, const std::string &p) {
        return existing.count(c + "\t" + p) > 0;
    };

    std::vector<CommittedAtom> seq = {{"ab", "新"}, {"cd", "詞"}};
    // 1st observation: below threshold=2
    auto r1 = store.observeConsecutiveAtoms(seq, 2, existsFn);
    assert(r1.empty());
    assert(store.autoPhrases().empty());

    // 2nd observation: promoted!
    auto r2 = store.observeConsecutiveAtoms(seq, 2, existsFn);
    assert(r2.size() == 1);
    assert(r2[0].code == "abcd");
    assert(r2[0].phrase == "新詞");
    assert(store.autoPhrases().size() == 1);
    assert(store.lookup("abcd", "新詞").has_value());

    // 3rd observation: no duplicate promotion
    auto r3 = store.observeConsecutiveAtoms(seq, 2, existsFn);
    assert(r3.empty());
    assert(store.autoPhrases().size() == 1);

    // Existing dict phrase is skipped even when observed repeatedly
    std::vector<CommittedAtom> dupSeq = {{"a", "甲"}, {"a", "甲"}};
    assert(store.observeConsecutiveAtoms(dupSeq, 2, existsFn).empty());
    assert(store.observeConsecutiveAtoms(dupSeq, 2, existsFn).empty());
    assert(store.autoPhrases().size() == 1);
}

void testFlushThresholdAndFullPersistence() {
    namespace fs = std::filesystem;
    fs::path tmpDir = fs::temp_directory_path() / "ez75_learning_test_p2";
    fs::remove_all(tmpDir);
    std::string path = (tmpDir / "nested" / "ez75-learning.tsv").u8string();

    EzLearningStore store;
    assert(store.load(path));
    assert(!store.isDirty());
    assert(!store.shouldFlush(3));

    store.recordSelection("ab", "甲");
    store.recordContext("前", "甲");
    assert(store.isDirty());
    assert(!store.shouldFlush(3));

    auto existsNone = [](const std::string &, const std::string &) {
        return false;
    };
    std::vector<CommittedAtom> seq = {{"ab", "自"}, {"cd", "造"}};
    store.observeConsecutiveAtoms(seq, 2, existsNone);
    auto promoted = store.observeConsecutiveAtoms(seq, 2, existsNone);
    assert(promoted.size() == 1);
    assert(store.shouldFlush(3));
    assert(store.save(path));
    assert(!store.isDirty());
    assert(!fs::exists(fs::u8path(path + ".tmp")));

    EzLearningStore reloaded;
    assert(reloaded.load(path));
    assert(reloaded.size() == 2); // ab\t甲 and abcd\t自造
    assert(reloaded.bigramSize() == 1);
    assert(reloaded.autoPhrases().size() == 1);
    assert(reloaded.autoPhrases()[0].code == "abcd");
    assert(reloaded.autoPhrases()[0].phrase == "自造");
    assert(reloaded.lookupContext("前", "甲").has_value());

    // Ensure seqCounter continued monotonically across both U and B
    reloaded.recordContext("前", "乙");
    auto b1 = reloaded.lookupContext("前", "甲");
    auto b2 = reloaded.lookupContext("前", "乙");
    assert(b2->lastUsedSeq > b1->lastUsedSeq);

    fs::remove_all(tmpDir);
}

void testLegacyPhase1FormatAndCorruptLines() {
    namespace fs = std::filesystem;
    fs::path tmpFile = fs::temp_directory_path() / "ez75_legacy_test.tsv";
    {
        std::ofstream out(tmpFile, std::ios::binary | std::ios::trunc);
        assert(out.is_open());
        out << "\n"
            << "bad_line_without_tabs\n"
            << "ab\t字\tnotanumber\t1\n"
            << "cd\t詞\t5\t9\n" // legacy 4-col format
            << "U\tef\t新\t2\t12\n"
            << "B\t好\t友\t3\t15\n"
            << "P\tghij\t測試\n";
        out.flush();
        assert(out.good());
    }

    EzLearningStore store;
    assert(store.load(tmpFile.u8string()));
    assert(store.size() == 2);
    assert(store.bigramSize() == 1);
    assert(store.autoPhrases().size() == 1);
    auto s = store.lookup("cd", "詞");
    assert(s.has_value() && s->count == 5 && s->lastUsedSeq == 9);
    auto b = store.lookupContext("好", "友");
    assert(b.has_value() && b->count == 3 && b->lastUsedSeq == 15);
    assert(store.autoPhrases()[0].phrase == "測試");

    fs::remove(tmpFile);
}

void testDuplicateCandidateDeduplication() {
    EzLearningStore store;
    // Matches screenshot scenario: U\tmy\t下, U\tmy\t示, U\tmy\t不
    store.recordSelection("my", "不"); // seq=1, count=1
    store.recordSelection("my", "示"); // seq=2, count=1
    store.recordSelection("my", "下"); // seq=3, count=1

    auto makeDupItems = []() {
        return std::vector<CandidateRankItem>{
            {"my", "下", 10, 1}, // legacy user.dict Auto
            {"my", "下", 0, 2},  // main.dict None
            {"my", "不", 1, 2},
            {"my", "玉", 2, 2},
            {"my", "示", 4, 2},
            {"my", "戊", 99, 2},
            {"my", "戊", 50, 0}, // User flag
            {"my", "甲", 30, 2},
            {"my", "甲", 15, 2}, // better dictIndex
        };
    };

    auto assertUnique = [](const std::vector<CandidateRankItem> &list) {
        std::unordered_set<std::string> seen;
        for (const auto &it : list) {
            assert(seen.insert(it.word).second);
        }
    };

    // MRU: User(戊) -> learned MRU(下, 示, 不) -> main(玉, 甲)
    auto mru = makeDupItems();
    store.sortCandidates("my", mru, LearningOrder::MRU);
    assertUnique(mru);
    assert(mru.size() == 6);
    assert(mru[0].word == "戊");
    assert(mru[1].word == "下");
    assert(mru[2].word == "示");
    assert(mru[3].word == "不");

    // Off: keeps best flagPriority (User 戊, Auto 下) and best dictIndex (甲=15 over 30)
    auto off = makeDupItems();
    store.sortCandidates("my", off, LearningOrder::Off);
    assertUnique(off);
    assert(off.size() == 6);
    assert(off[0].word == "戊" && off[0].flagPriority == 0);
    assert(off[1].word == "下" && off[1].flagPriority == 1 && off[1].dictIndex == 0);
    assert(off[2].word == "不");
    assert(off[3].word == "玉");
    assert(off[4].word == "示");
    assert(off[5].word == "甲" && off[5].dictIndex == 15);

    // Bigram context + Frequency still deduplicates
    store.recordContext("時", "下");
    auto ctx = makeDupItems();
    store.sortCandidates("my", ctx, LearningOrder::Frequency, "時", true);
    assertUnique(ctx);
    assert(ctx.size() == 6);
    assert(ctx[0].word == "戊");
    assert(ctx[1].word == "下");
}

void testPruningCap() {
    EzLearningStore store;
    // Insert 6 unigrams: "a" (count=5), "b" (count=1, oldest), "c".."f" (count=1, newer)
    store.recordSelection("k", "b"); // count=1, seq=1 (should be evicted)
    for (int i = 0; i < 5; ++i) {
        store.recordSelection("k", "a"); // count=5
    }
    store.recordSelection("k", "c");
    store.recordSelection("k", "d");
    store.recordSelection("k", "e");
    store.recordSelection("k", "f");
    assert(store.size() == 6);

    // Prune maxUnigrams=5 => keeps target 4 (5*4/5=4)
    store.pruneTo(5, 100);
    assert(store.size() == 4);
    assert(store.lookup("k", "a").has_value());  // highest frequency kept
    assert(!store.lookup("k", "b").has_value()); // oldest low-count evicted
    assert(store.lookup("k", "f").has_value());  // most recent kept
}

void testMergeFrom() {
    EzLearningStore a;
    a.recordSelection("ab", "甲"); // count=1, seq=1
    a.recordSelection("ab", "甲"); // count=2, seq=2
    a.recordContext("人", "工");

    EzLearningStore b;
    b.recordSelection("ab", "甲"); // count=1, seq=1 (older/lower than a)
    b.recordSelection("cd", "乙"); // count=1, seq=2 (unique to b)
    b.recordContext("人", "才");   // unique to b

    auto existsNone = [](const std::string &, const std::string &) {
        return false;
    };
    std::vector<CommittedAtom> seq = {{"ab", "自"}, {"cd", "詞"}};
    b.observeConsecutiveAtoms(seq, 2, existsNone);
    b.observeConsecutiveAtoms(seq, 2, existsNone);

    a.mergeFrom(b);
    assert(a.lookup("ab", "甲")->count == 2); // max, not sum
    assert(a.lookup("cd", "乙").has_value());
    assert(a.lookupContext("人", "工").has_value());
    assert(a.lookupContext("人", "才").has_value());
    assert(a.autoPhrases().size() == 1);
    assert(a.autoPhrases()[0].phrase == "自詞");

    // Re-merging same store must not duplicate auto-phrases
    a.mergeFrom(b);
    assert(a.autoPhrases().size() == 1);
}

} // namespace

int main() {
    testMRUAndFrequency();
    testBigramContextRanking();
    testCJKHelpersAndEzPhraseCodes();
    testAutoPhraseObservation();
    testFlushThresholdAndFullPersistence();
    testLegacyPhase1FormatAndCorruptLines();
    testDuplicateCandidateDeduplication();
    testPruningCap();
    testMergeFrom();
    std::cout << "All ez75 Phase 2 learning unit tests passed.\n";
    return 0;
}
