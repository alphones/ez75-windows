#include "ezdict.h"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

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
    assert(mainDict.maxCodeLen() == 10);
    assert(mainDict.entryCount() > 100000);
    assert(mainDict.codeCount() > 50000);
    assert(mainDict.reverseCount() >= 13000);

    assert(zhuyinDict.open(zhuyinPath));
    assert(zhuyinDict.isOpen());
    assert(zhuyinDict.entryCount() == 37565);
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

    // bw -> >= 8 entries, led by 腦, containing 幅, 帽, 省, 冒
    std::vector<CandidateRankItem> bw;
    mainDict.matchExact("bw", bw);
    assert(bw.size() >= 8);
    assert(bw[0].word == "腦");
    auto hasWord = [](const std::vector<CandidateRankItem> &items,
                      const std::string &target) {
        for (const auto &it : items) {
            if (it.word == target) {
                return true;
            }
        }
        return false;
    };
    assert(hasWord(bw, "幅"));
    assert(hasWord(bw, "帽"));
    assert(hasWord(bw, "省"));
    assert(hasWord(bw, "冒"));

    // Restored 1-key '\' -> '的' and '\\' -> '＼' shortcuts
    assert(mainDict.hasExactEntry("\\", "的"));
    assert(mainDict.hasExactEntry("\\\\", "＼"));
    std::vector<CandidateRankItem> fullBs;
    mainDict.matchExactFullCode("\\", fullBs);
    assert(hasWord(fullBs, "的"));

    // Restored modern punctuation in unified dict
    assert(mainDict.hasExactEntry("...", "…"));
    assert(mainDict.hasExactEntry("---", "—"));
    assert(mainDict.hasExactEntry("()", "（）"));
    assert(mainDict.hasExactEntry("[]", "「」"));

    // Dual-mode FULL_CODE_BIT separation:
    // Classic 3/4-key abbreviations exist via matchExact, excluded from matchExactFullCode
    assert(mainDict.hasExactEntry("om,j", "人工智慧"));
    assert(mainDict.hasExactEntry("y1y", "新北市"));
    assert(mainDict.hasExactEntry(",bj", "小朋友"));
    assert(mainDict.hasExactEntry(",bj", "牛肉麵"));
    std::vector<CandidateRankItem> fullOm;
    mainDict.matchExactFullCode("om,j", fullOm);
    assert(!hasWord(fullOm, "人工智慧"));
    std::vector<CandidateRankItem> fullBbj;
    mainDict.matchExactFullCode(",bj", fullBbj);
    assert(!hasWord(fullBbj, "小朋友"));
    // Full-code multi-char words ARE visible to matchExactFullCode
    std::vector<CandidateRankItem> fullToday;
    mainDict.matchExactFullCode("o.mk", fullToday);
    assert(hasWord(fullToday, "今天"));

    // Zhuyin reverse lookup dict
    std::vector<CandidateRankItem> zy;
    zhuyinDict.matchExact("\\-3", zy);
    assert(zy.size() >= 5);
    assert(zy[0].word == "爾");
    assert(zy[1].word == "耳");

    // Curated Taiwan Big5-missing chars present in unified dict
    assert(mainDict.hasExactEntry("gr", "吉"));
    assert(mainDict.hasExactEntry("gr", "喆"));
    assert(mainDict.hasExactEntry("uj", "峯"));
    assert(mainDict.hasExactEntry("sr", "啓"));
    assert(mainDict.hasExactEntry("]j", "羣"));
    assert(mainDict.hasExactEntry("3i", "綫"));
    assert(mainDict.hasExactEntry("j9", "邨"));
    assert(mainDict.hasExactEntry("tw", "着"));
    assert(mainDict.hasExactEntry("xx", "双"));
    assert(mainDict.hasExactEntry("o]", "舘"));
    assert(mainDict.hasExactEntry("td", "菓"));
    assert(mainDict.hasExactEntry(",0", "鷄"));
    assert(mainDict.hasExactEntry("e0", "滙"));
    assert(mainDict.hasExactEntry("t", "卄"));
    assert(mainDict.hasExactEntry("eg", "坔"));
    assert(mainDict.hasExactEntry("ob", "伃"));
    assert(zhuyinDict.hasExactEntry("\\5k6", "喆"));
    assert(zhuyinDict.hasExactEntry("\\5k", "喆"));
}

void testReverseLookup(const EzDictionary &mainDict) {
    assert(mainDict.lookupCharCode("電") == "6'");
    assert(mainDict.lookupCharCode("腦") == "bw");
    assert(mainDict.lookupCharCode("喆") == "gr");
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

#ifdef _WIN32
void testRenameWhileMapped(const std::string &zhuyinPath) {
    namespace fs = std::filesystem;
    const fs::path src =
        fs::temp_directory_path() / "ez75_rename_while_mapped.ezdict";
    const fs::path dst =
        fs::temp_directory_path() / "ez75_rename_while_mapped.ezdict.old";
    fs::remove(src);
    fs::remove(dst);
    fs::copy_file(fs::u8path(zhuyinPath), src,
                  fs::copy_options::overwrite_existing);

    EzDictionary dict;
    assert(dict.open(src.u8string()));
    assert(dict.isOpen());

    // FILE_SHARE_DELETE allows renaming while memory-mapped on Windows
    assert(MoveFileExW(src.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING));

    // Existing mapped view must remain readable after rename
    std::vector<CandidateRankItem> zy;
    dict.matchExact("\\-3", zy);
    assert(!zy.empty() && zy[0].word == "爾");

    dict.close();
    assert(fs::remove(dst));
}
#endif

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
#ifdef _WIN32
    testRenameWhileMapped(argv[2]);
#endif

    std::cout << "All ez75 dictionary unit tests passed.\n";
    return 0;
}
