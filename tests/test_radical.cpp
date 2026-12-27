#include "ezradical.h"

#include <cassert>
#include <cstring>
#include <iostream>
#include <string>
#include <unordered_map>

using ez75::codeToRadicals;
using ez75::codeToZhuyin;
using ez75::formatRadicalHint;
using ez75::isTempEnglishChar;
using ez75::isTempEnglishTrigger;
using ez75::phraseSlicePrefixes;
using ez75::radicalForCode;
using ez75::utf8CharAt;

namespace {

void testRadicalMapping() {
    assert(std::strcmp(radicalForCode('a'), "日") == 0);
    assert(std::strcmp(radicalForCode('~'), "～") == 0);
    assert(std::strcmp(radicalForCode(']'), "】") == 0);
    assert(std::strcmp(radicalForCode('\''), "Ｌ") == 0);
    assert(radicalForCode('\x01') == nullptr);

    assert(codeToRadicals("6'") == "雨Ｌ");
    assert(codeToRadicals("2m") == "車一");
    assert(codeToRadicals("").empty());
}

void testTempEnglishHelpers() {
    assert(isTempEnglishTrigger('A'));
    assert(isTempEnglishTrigger('Z'));
    assert(!isTempEnglishTrigger('a'));
    assert(!isTempEnglishTrigger('0'));
    assert(!isTempEnglishTrigger(' '));

    assert(isTempEnglishChar('!'));
    assert(isTempEnglishChar('~'));
    assert(isTempEnglishChar('G'));
    assert(!isTempEnglishChar(' '));
    assert(!isTempEnglishChar('\n'));
    assert(!isTempEnglishChar(0x4E2D)); // '中'
}

void testFormatRadicalHint() {
    std::unordered_map<std::string, std::string> table = {
        {"電", "6'"},
        {"腦", "bw"},
        {"人", "o"},
        {"工", "mm"},
        {"智", ",a"},
        {"慧", "jp"},
        {"機", "di"},
        {"的", "\\"},
    };
    auto lookup = [&table](const std::string &ch) -> std::string {
        auto it = table.find(ch);
        return it == table.end() ? std::string{} : it->second;
    };

    assert(formatRadicalHint("電", lookup) == "雨Ｌ 6'");
    assert(formatRadicalHint("AI電", lookup) == "雨Ｌ 6'");
    assert(formatRadicalHint("電腦", lookup) == "電6' 腦bw");
    assert(formatRadicalHint("AI電腦", lookup) == "電6' 腦bw");
    // Truncates to maxChars=4
    assert(formatRadicalHint("人工智慧機", lookup, 4) == "人o 工mm 智,a 慧jp");
    // Ignores backslash-prefixed codes
    assert(formatRadicalHint("的", lookup).empty());
    // Empty when nothing found
    assert(formatRadicalHint("未知", lookup).empty());
}

void testCodeToZhuyin() {
    assert(codeToZhuyin("\\2u04") == "詞音：ㄉㄧㄢˋ");
    assert(codeToZhuyin("\\cl3") == "詞音：ㄏㄠˇ");
    assert(codeToZhuyin("\\11x") == "詞音：ㄅㄅㄌ");
    assert(codeToZhuyin("\\g4") == "詞音：ㄕˋ");
    assert(codeToZhuyin("\\2k7") == "詞音：ㄉㄜ˙");
    assert(codeToZhuyin("\\-4") == "詞音：ㄦˋ");
}

void testPhraseSliceHelpers() {
    assert(utf8CharAt("耳鼻喉科", 0) == "耳");
    assert(utf8CharAt("耳鼻喉科", 1) == "鼻");
    assert(utf8CharAt("比利時", 2) == "時");
    assert(utf8CharAt("比利時", 3).empty());

    size_t pos = 0;
    auto p1 = phraseSlicePrefixes("\\-1cd2", pos);
    assert(pos == 2 && p1.size() == 1 && p1[0] == "\\-1cd");

    auto p2 = phraseSlicePrefixes("\\--1\\3", pos);
    assert(pos == 3 && p2.size() == 2 && p2[0] == "\\--1\\" && p2[1] == "\\--1");

    auto p3 = phraseSlicePrefixes("',a`2", pos);
    assert(pos == 2 && p3.size() == 2 && p3[0] == "',a`" && p3[1] == "',a");

    auto p4 = phraseSlicePrefixes("ab1", pos);
    assert(pos == 0 && p4.empty());

    auto p5 = phraseSlicePrefixes("abcd0", pos);
    assert(pos == 0 && p5.empty());
}

} // namespace

int main() {
    testRadicalMapping();
    testTempEnglishHelpers();
    testFormatRadicalHint();
    testCodeToZhuyin();
    testPhraseSliceHelpers();
    std::cout << "All ez75 Phase 3 radical unit tests passed.\n";
    return 0;
}
