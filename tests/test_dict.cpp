#include "ezdict.h"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using ez75::CandidateRankItem;
using ez75::EzDictionary;

namespace {

void testOpenAndCounts(const std::string &mainPath,
                       const std::string &zhuyinPath, EzDictionary &mainDict,
                       EzDictionary &zhuyinDict) {
    auto t0 = std::chrono::steady_clock::now();
    assert(mainDict.open(mainPath));
    auto t1 = std::chrono::steady_clock::now();
    auto us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0)
                  .count();
    std::cout << "main dict mapped in " << us << " us\n";

    assert(mainDict.isOpen());
    assert(mainDict.maxCodeLen() == 6);
    assert(mainDict.entryCount() == 265811);
    assert(mainDict.codeCount() > 10000);
    assert(mainDict.reverseCount() > 5000);

    assert(zhuyinDict.open(zhuyinPath));
    assert(zhuyinDict.isOpen());
    assert(zhuyinDict.entryCount() == 37377);
}

void testKeyCodeBitmap(const EzDictionary &mainDict) {
    assert(mainDict.isInputCode('a'));
    assert(mainDict.isInputCode('z'));
    assert(mainDict.isInputCode('0'));
    assert(mainDict.isInputCode('9'));
    assert(mainDict.isInputCode('\''));
    assert(mainDict.isInputCode('\\'));
    assert(mainDict.isInputCode('/'));
    assert(mainDict.isInputCode('~'));
    assert(mainDict.isInputCode('!'));

    // Excluded characters
    assert(!mainDict.isInputCode('A'));
    assert(!mainDict.isInputCode('Z'));
    assert(!mainDict.isInputCode('|'));
    assert(!mainDict.isInputCode(' '));
    assert(!mainDict.isInputCode(0x4E2D));
}

void testPreservedOrderAndInvariants(const EzDictionary &mainDict,
                                     const EzDictionary &zhuyinDict) {
    // 6' -> 電, 雹
    std::vector<CandidateRankItem> elec;
    mainDict.matchExact("6'", elec);
    assert(elec.size() >= 2);
    assert(elec[0].word == "電");
    assert(elec[1].word == "雹");
    assert(elec[0].dictIndex < elec[1].dictIndex);
    assert(elec[0].flagPriority == 2);

    // bw -> 腦, 幅, 帽, 省, 冒, 胭脂, 幗, 幡
    std::vector<CandidateRankItem> bw;
    mainDict.matchExact("bw", bw);
    const std::vector<std::string> expectedBw = {
        "腦", "幅", "帽", "省", "冒", "胭脂", "幗", "幡"};
    assert(bw.size() >= expectedBw.size());
    for (size_t i = 0; i < expectedBw.size(); ++i) {
        assert(bw[i].word == expectedBw[i]);
        if (i > 0) {
            assert(bw[i - 1].dictIndex < bw[i].dictIndex);
        }
    }

    // Stroke & 3-char symbol invariants
    assert(mainDict.hasExactEntry("/'a5", "旨"));
    assert(mainDict.hasExactEntry("->1", "↙"));
    assert(mainDict.hasExactEntry("m>1", "↙"));
    assert(mainDict.hasExactEntry("/m2", "㎡"));

    // Modern vocabulary already merged in ez75-main.txt.gz
    assert(mainDict.hasExactEntry("om,j", "人工智慧"));
    assert(mainDict.hasExactEntry("y1y", "新北市"));
    assert(mainDict.hasExactEntry("e0mq", "淨零碳排"));

    // Zhuyin reverse lookup dict
    std::vector<CandidateRankItem> zy;
    zhuyinDict.matchExact("\\-3", zy);
    assert(zy.size() >= 5);
    assert(zy[0].word == "爾");
    assert(zy[1].word == "耳");
}

void testReverseLookup(const EzDictionary &mainDict) {
    assert(mainDict.lookupCharCode("電") == "6'");
    assert(mainDict.lookupCharCode("腦") == "bw");
    std::string deCode = mainDict.lookupCharCode("的");
    assert(!deCode.empty());
    assert(deCode[0] != '\\');

    // Reject multi-char strings or empty
    assert(mainDict.lookupCharCode("").empty());
    assert(mainDict.lookupCharCode("電腦").empty());
    assert(mainDict.lookupCharCode("A").empty());
}

void testRuntimeOverlay(EzDictionary &mainDict) {
    const std::string testCode = "zzzzzz";
    std::vector<CandidateRankItem> existing;
    mainDict.matchExact(testCode, existing);
    assert(existing.empty());

    assert(!mainDict.hasExactEntry(testCode, "自造詞"));
    mainDict.insertAutoPhrase(testCode, "自造詞");
    mainDict.insertAutoPhrase(testCode, "自造詞"); // dedup
    assert(mainDict.hasExactEntry(testCode, "自造詞"));

    std::vector<CandidateRankItem> out;
    mainDict.matchExact(testCode, out);
    assert(out.size() == 1);
    assert(out[0].word == "自造詞");
    assert(out[0].flagPriority == 1);

    std::vector<CandidateRankItem> noOverlay;
    mainDict.matchExact(testCode, noOverlay, 0, 2, false);
    assert(noOverlay.empty());

    mainDict.clearAutoPhrases();
    assert(!mainDict.hasExactEntry(testCode, "自造詞"));
}

void testMalformedFilesRejected() {
    namespace fs = std::filesystem;
    fs::path badFile = fs::temp_directory_path() / "ez75_bad_dict.ezdict";
    {
        std::ofstream out(badFile, std::ios::binary | std::ios::trunc);
        assert(out.is_open());
        const std::string garbage(128, 'X');
        out.write(garbage.data(), static_cast<std::streamsize>(garbage.size()));
    }
    EzDictionary d;
    assert(!d.open(badFile.u8string()));
    assert(!d.isOpen());
    assert(!d.open((fs::temp_directory_path() / "ez75_nonexistent.ezdict")
                       .u8string()));
    fs::remove(badFile);
}

} // namespace

int main(int argc, char **argv) {
    assert(argc >= 3);
    EzDictionary mainDict;
    EzDictionary zhuyinDict;

    testOpenAndCounts(argv[1], argv[2], mainDict, zhuyinDict);
    testKeyCodeBitmap(mainDict);
    testPreservedOrderAndInvariants(mainDict, zhuyinDict);
    testReverseLookup(mainDict);
    testRuntimeOverlay(mainDict);
    testMalformedFilesRejected();

    std::cout << "All ez75 dictionary unit tests passed.\n";
    return 0;
}
