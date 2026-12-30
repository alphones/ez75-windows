#include "ezengine_core.h"
#include "ezradical.h"

#include <cassert>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

using ez75::EzConfigData;
using ez75::EzCoreEngine;
using ez75::EzKeyEvent;
using ez75::EzMode;
using ez75::LearningOrder;
using ez75::normalizeApostrophe;
using ez75::RadicalHintMode;
using ez75::SentenceMode;
using ez75::utf8CharAt;
using ez75::utf8CharCount;

namespace {

bool initClassic(EzCoreEngine &eng, const std::string &mainPath,
                 const std::string &zhuyinPath,
                 const std::string &learningPath = "") {
    if (!eng.init(mainPath, zhuyinPath, learningPath)) {
        return false;
    }
    EzConfigData cfg = eng.config();
    cfg.sentenceMode = SentenceMode::Off;
    eng.setConfig(cfg);
    return true;
}

EzKeyEvent keyChar(uint32_t cp, bool shift = false, bool ctrl = false,
                   bool alt = false, bool win = false) {
    EzKeyEvent ev;
    ev.unicode = cp;
    ev.shift = shift;
    ev.ctrl = ctrl;
    ev.alt = alt;
    ev.win = win;
    return ev;
}

EzKeyEvent keySpecial(EzKeyEvent::SpecialKey sp, bool shift = false,
                      bool ctrl = false, bool alt = false, bool win = false) {
    EzKeyEvent ev;
    ev.special = sp;
    ev.shift = shift;
    ev.ctrl = ctrl;
    ev.alt = alt;
    ev.win = win;
    return ev;
}

EzKeyEvent keyNumpad(int digit, bool alt = false) {
    EzKeyEvent ev;
    ev.numpadDigit = digit;
    ev.alt = alt;
    return ev;
}

void typeCode(EzCoreEngine &eng, const std::string &code) {
    for (unsigned char ch : code) {
        auto r = eng.handleKeyEvent(keyChar(ch));
        assert(r.handled);
    }
}

void testBasicFlowAndApostrophe(const std::string &mainPath,
                                const std::string &zhuyinPath) {
    EzCoreEngine eng;
    assert(initClassic(eng, mainPath, zhuyinPath));
    assert(!eng.isZhuyinLoaded());
    assert(eng.config().radicalHintMode == RadicalHintMode::Off);
    assert(eng.config().pageSize == 10);

    // Apostrophe normalization helper
    assert(normalizeApostrophe(0x02BC) == '\'');
    assert(normalizeApostrophe(0x2018) == '\'');
    assert(normalizeApostrophe(0x2019) == '\'');
    assert(normalizeApostrophe('a') == 'a');

    // IDLE -> CODING with normalized U+2019 apostrophe: 6' -> 雨Ｌ -> 電
    auto r1 = eng.handleKeyEvent(keyChar('6'));
    assert(r1.handled && r1.ui.mode == EzMode::CODING);
    assert(r1.ui.preeditUtf8 == "雨");
    assert(!r1.ui.showCandidateWindow); // livePreview default false

    auto r2 = eng.handleKeyEvent(keyChar(0x2019));
    assert(r2.handled && r2.ui.mode == EzMode::CODING);
    assert(r2.ui.preeditUtf8 == "雨Ｌ");

    auto r3 = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    assert(r3.handled && r3.ui.mode == EzMode::SHOWING);
    assert(r3.ui.showCandidateWindow);
    assert(!r3.ui.pageItems.empty());
    assert(r3.ui.pageItems[0].word == "電");
    assert(r3.ui.auxDownUtf8.empty()); // RadicalHintMode::Off

    // Enter commits highlighted candidate
    auto r4 = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Enter));
    assert(r4.handled && r4.commitUtf8 == "電" && r4.ui.mode == EzMode::IDLE);
    assert(!r4.ui.showCandidateWindow);

    // Modifier pass-through
    auto pass1 = eng.handleKeyEvent(keyChar('c', false, true)); // Ctrl+C
    assert(!pass1.handled);
    auto pass2 = eng.handleKeyEvent(
        keySpecial(EzKeyEvent::SpecialKey::Tab, false, false, true)); // Alt+Tab
    assert(!pass2.handled);
    auto pass3 = eng.handleKeyEvent(keyChar('r', false, false, false, true));
    assert(!pass3.handled);
}

void testTempEnglishMode(const std::string &mainPath,
                         const std::string &zhuyinPath) {
    EzCoreEngine eng;
    assert(initClassic(eng, mainPath, zhuyinPath));

    auto r = eng.handleKeyEvent(keyChar('G'));
    assert(r.handled && r.ui.mode == EzMode::ENGLISH);
    assert(r.ui.preeditUtf8 == "G");
    assert(r.ui.auxDownUtf8 == "英文模式（Enter/Space 送出，Esc 取消）");

    typeCode(eng, "itHub");
    assert(eng.uiSnapshot().preeditUtf8 == "GitHub");

    // BackSpace pops one char
    r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::BackSpace));
    assert(r.handled && r.ui.preeditUtf8 == "GitHu");

    // Space commits with trailing space
    r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    assert(r.handled && r.commitUtf8 == "GitHu " && r.ui.mode == EzMode::IDLE);

    // Enter commits exact text without trailing space
    typeCode(eng, "VSCode");
    r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Enter));
    assert(r.handled && r.commitUtf8 == "VSCode" && r.ui.mode == EzMode::IDLE);

    // Esc cancels without committing
    typeCode(eng, "Cancel");
    r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Escape));
    assert(r.handled && r.commitUtf8.empty() && r.ui.mode == EzMode::IDLE);

    // Unhandled key (arrow) commits text AND passes through (handled=false)
    typeCode(eng, "API");
    r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Right));
    assert(!r.handled && r.commitUtf8 == "API" && r.ui.mode == EzMode::IDLE);

    // TempEnglishMode disabled: uppercase passes through
    EzConfigData cfg = eng.config();
    cfg.tempEnglishMode = false;
    eng.setConfig(cfg);
    r = eng.handleKeyEvent(keyChar('A'));
    assert(!r.handled && r.ui.mode == EzMode::IDLE);
}

void testPaginationNavigationAndCommitOnNext(const std::string &mainPath,
                                             const std::string &zhuyinPath) {
    EzCoreEngine eng;
    assert(initClassic(eng, mainPath, zhuyinPath));
    EzConfigData cfg = eng.config();
    cfg.pageSize = 3;
    cfg.learningMode = LearningOrder::Off;
    eng.setConfig(cfg);

    // 'bw' has >= 8 candidates -> >= 3 pages with pageSize=3
    typeCode(eng, "bw");
    auto r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    assert(r.ui.mode == EzMode::SHOWING);
    assert(r.ui.totalPages >= 3);
    assert(r.ui.currentPage == 0 && r.ui.cursorInPage == 0);
    const std::string firstWord = r.ui.pageItems[0].word;

    // Cursor movement across page boundary
    r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Right));
    assert(r.ui.cursorInPage == 1);
    r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Down));
    assert(r.ui.cursorInPage == 2);
    r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Tab));
    assert(r.ui.currentPage == 1 && r.ui.cursorInPage == 0);
    r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Tab, true));
    assert(r.ui.currentPage == 0 && r.ui.cursorInPage == 2);

    // PageDown / Space wrap-around and PageUp wrap-around
    const size_t totalPages = r.ui.totalPages;
    for (size_t i = 0; i < totalPages; ++i) {
        r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::PageDown));
    }
    assert(r.ui.currentPage == 0);
    r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::PageUp));
    assert(r.ui.currentPage == totalPages - 1);
    r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    assert(r.ui.currentPage == 0);

    // Out-of-range digit on pageSize=3 acts as continuing radical (CommitOnNextCode=true)
    r = eng.handleKeyEvent(keyChar('6'));
    assert(r.handled && r.commitUtf8 == firstWord);
    assert(r.ui.mode == EzMode::CODING && r.ui.preeditUtf8 == "雨");

    // BackSpace from SHOWING returns to CODING keeping code
    eng.handleKeyEvent(keyChar('\''));
    r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    assert(r.ui.mode == EzMode::SHOWING);
    r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::BackSpace));
    assert(r.handled && r.ui.mode == EzMode::CODING &&
           r.ui.preeditUtf8 == "雨Ｌ");

    // CommitOnNextCode=false commits raw code
    cfg.commitOnNextCode = false;
    eng.setConfig(cfg);
    r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    assert(r.ui.mode == EzMode::SHOWING);
    r = eng.handleKeyEvent(keyChar('a'));
    assert(r.handled && r.commitUtf8 == "6'" && r.ui.mode == EzMode::CODING &&
           r.ui.preeditUtf8 == "日");

    // Alt + digit quick selection & Numpad selection
    eng.reset();
    typeCode(eng, "bw");
    r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    const std::string secondWord = r.ui.pageItems[1].word;
    r = eng.handleKeyEvent(keyChar('2', false, false, true)); // Alt+2
    assert(r.handled && r.commitUtf8 == secondWord &&
           r.ui.mode == EzMode::IDLE);

    typeCode(eng, "bw");
    r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    const std::string thirdWord = r.ui.pageItems[2].word;
    r = eng.handleKeyEvent(keyNumpad(3));
    assert(r.handled && r.commitUtf8 == thirdWord &&
           r.ui.mode == EzMode::IDLE);

    // Mouse selection via selectCandidateAt
    typeCode(eng, "bw");
    eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    r = eng.selectCandidateAt(0);
    assert(r.handled && r.commitUtf8 == firstWord &&
           r.ui.mode == EzMode::IDLE);
}

void testLivePreviewAndNoMatchHint(const std::string &mainPath,
                                   const std::string &zhuyinPath) {
    EzCoreEngine eng;
    assert(initClassic(eng, mainPath, zhuyinPath));
    EzConfigData cfg = eng.config();
    cfg.livePreview = true;
    cfg.showNoMatchHint = true;
    eng.setConfig(cfg);

    auto r = eng.handleKeyEvent(keyChar('6'));
    assert(r.ui.mode == EzMode::CODING && r.ui.showCandidateWindow &&
           !r.ui.pageItems.empty());

    // Enter bogus code with no match
    eng.reset();
    typeCode(eng, "zzzzzz");
    r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    assert(r.handled && r.ui.mode == EzMode::CODING);
    assert(r.ui.auxDownUtf8 == "無符合字詞");

    // Cleared on BackSpace
    r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::BackSpace));
    assert(r.ui.auxDownUtf8.empty());

    // ShowNoMatchHint=false suppresses hint
    cfg.showNoMatchHint = false;
    eng.setConfig(cfg);
    eng.reset();
    typeCode(eng, "zzzzzz");
    r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    assert(r.ui.auxDownUtf8.empty());
}

void testZhuyinLazyLoadAndRadicalHints(const std::string &mainPath,
                                       const std::string &zhuyinPath) {
    EzCoreEngine eng;
    assert(initClassic(eng, mainPath, zhuyinPath));
    assert(!eng.isZhuyinLoaded());

    // Normal lookup does NOT load zhuyin
    typeCode(eng, "6'");
    eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    assert(!eng.isZhuyinLoaded());
    eng.reset();

    // ReverseLookup hint mode
    EzConfigData cfg = eng.config();
    cfg.radicalHintMode = RadicalHintMode::ReverseLookup;
    eng.setConfig(cfg);

    // Normal lookup still has empty auxDown
    typeCode(eng, "6'");
    auto rNorm = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    assert(rNorm.ui.auxDownUtf8.empty());
    eng.reset();

    // '\' triggers lazy zhuyin load and shows zhuyin preedit + hint without [code] in word
    typeCode(eng, "\\-3");
    auto rZy = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    assert(eng.isZhuyinLoaded());
    assert(rZy.ui.mode == EzMode::SHOWING);
    assert(rZy.ui.preeditUtf8 == "詞音：ㄦˇ");
    assert(!rZy.ui.pageItems.empty());
    for (const auto &item : rZy.ui.pageItems) {
        assert(item.word.find('[') == std::string::npos);
        assert(item.word.find(']') == std::string::npos);
    }
    assert(!rZy.ui.auxDownUtf8.empty());

    // Always hint mode shows radicals + code on normal lookup too
    eng.reset();
    cfg.radicalHintMode = RadicalHintMode::Always;
    eng.setConfig(cfg);
    typeCode(eng, "6'");
    auto rAlways = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    assert(rAlways.ui.pageItems[0].word == "電");
    assert(rAlways.ui.auxDownUtf8 == "雨Ｌ 6'");
}

void testDynamicPhraseSlicingFallback(const std::string &mainPath,
                                       const std::string &zhuyinPath) {
    ez75::EzDictionary dict;
    assert(dict.open(mainPath));
    // Verify "om,j" -> "人工智慧" exists and "om,j2" is not statically present
    std::vector<ez75::CandidateRankItem> base;
    dict.matchExact("om,j", base);
    assert(!base.empty());
    std::string targetPhrase;
    for (const auto &it : base) {
        if (utf8CharCount(it.word) >= 2) {
            targetPhrase = it.word;
            break;
        }
    }
    assert(!targetPhrase.empty());
    const std::string expectedSecondChar = utf8CharAt(targetPhrase, 1);
    assert(!expectedSecondChar.empty());

    // Check dynamic phrase slice works via engine
    std::vector<ez75::CandidateRankItem> exact;
    dict.matchExact("om,j2", exact);
    if (exact.empty()) {
        EzCoreEngine eng;
        assert(initClassic(eng, mainPath, zhuyinPath));
        typeCode(eng, "om,j2");
        auto r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
        assert(r.ui.mode == EzMode::SHOWING);
        bool found = false;
        for (const auto &it : r.ui.pageItems) {
            if (it.word == expectedSecondChar) {
                found = true;
                break;
            }
        }
        assert(found);
    }

    // Classic mode caps exact match at 4 keys (6-key stream phrase must not match)
    EzCoreEngine engCap;
    assert(initClassic(engCap, mainPath, zhuyinPath));
    typeCode(engCap, "o.mkmk");
    auto rCap = engCap.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    assert(rCap.ui.mode == EzMode::CODING);
    assert(rCap.ui.auxDownUtf8 == "無符合字詞");
}

void testLearningBigramAutoPhraseAndPersistence(
    const std::string &mainPath, const std::string &zhuyinPath) {
    namespace fs = std::filesystem;
    fs::path tsvPath = fs::temp_directory_path() / "ez75_engine_learning.tsv";
    fs::remove(tsvPath);

    // Pick two real single CJK chars with <= 2-char non-\ non-/ codes from mainDict
    ez75::EzDictionary dict;
    assert(dict.open(mainPath));
    std::vector<ez75::CandidateRankItem> c1, c2;
    dict.matchExact("6'", c1); // 電
    dict.matchExact("bw", c2); // 腦
    assert(!c1.empty() && !c2.empty());
    // Find a 2-char combo that doesn't already exist as an exact entry
    const std::string codeA = "6'";
    const std::string wordA = c1[0].word; // 電
    const std::string codeB = "y";
    std::vector<ez75::CandidateRankItem> yMatches;
    dict.matchExact(codeB, yMatches);
    std::string wordB;
    for (const auto &cand : yMatches) {
        if (ez75::isPureCJK(cand.word) && utf8CharCount(cand.word) == 1 &&
            !dict.hasExactEntry(codeA + codeB, wordA + cand.word)) {
            wordB = cand.word;
            break;
        }
    }
    assert(!wordB.empty());
    const std::string phraseCode = codeA + codeB;
    const std::string phraseWord = wordA + wordB;

    auto selectWord = [](EzCoreEngine &eng, const std::string &code,
                         const std::string &target) {
        typeCode(eng, code);
        auto r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
        assert(r.ui.mode == EzMode::SHOWING);
        for (size_t page = 0; page < r.ui.totalPages; ++page) {
            for (size_t i = 0; i < r.ui.pageItems.size(); ++i) {
                if (r.ui.pageItems[i].word == target) {
                    auto sel = eng.selectCandidateAt(i);
                    assert(sel.handled && sel.commitUtf8 == target);
                    return;
                }
            }
            r = eng.handleKeyEvent(
                keySpecial(EzKeyEvent::SpecialKey::PageDown));
        }
        assert(false && "Target word not found");
    };

    {
        EzCoreEngine eng;
        assert(initClassic(eng, mainPath, zhuyinPath, tsvPath.u8string()));

        // MRU test on bw: select 2nd candidate "幅" -> next query puts 幅 first
        selectWord(eng, "bw", "幅");
        eng.reset(true);
        typeCode(eng, "bw");
        auto rMru =
            eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
        assert(rMru.ui.pageItems[0].word == "幅");
        eng.reset(true);

        // Auto-phrase promotion after 2 observations (default threshold=2)
        selectWord(eng, codeA, wordA);
        selectWord(eng, codeB, wordB);
        eng.reset(true);
        selectWord(eng, codeA, wordA);
        selectWord(eng, codeB, wordB);
        eng.reset(true);

        // Phrase immediately available at runtime!
        typeCode(eng, phraseCode);
        auto rPhrase =
            eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
        assert(rPhrase.ui.mode == EzMode::SHOWING);
        assert(rPhrase.ui.pageItems[0].word == phraseWord);
        eng.reset(true);

        // Context cleared on unhandled key (e.g. direct Space in IDLE)
        selectWord(eng, "6'", "電");
        auto unhandled =
            eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
        assert(!unhandled.handled);

        assert(eng.flushLearning());
    }

    // Reload in a brand-new engine and verify persistence
    {
        EzCoreEngine eng2;
        assert(initClassic(eng2, mainPath, zhuyinPath, tsvPath.u8string()));
        typeCode(eng2, phraseCode);
        auto rReload =
            eng2.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
        assert(rReload.ui.mode == EzMode::SHOWING);
        assert(rReload.ui.pageItems[0].word == phraseWord);
    }

    fs::remove(tsvPath);
}

void testWillHandleKeyEventParity(const std::string &mainPath,
                                  const std::string &zhuyinPath) {
    EzCoreEngine eng;
    assert(initClassic(eng, mainPath, zhuyinPath));

    // IDLE
    assert(eng.mode() == EzMode::IDLE);
    assert(eng.willHandleKeyEvent(keyChar('a')));
    assert(eng.willHandleKeyEvent(keyChar('G')));
    assert(eng.willHandleKeyEvent(keyChar(0x2019)));
    assert(!eng.willHandleKeyEvent(keyChar('c', false, true)));
    assert(!eng.willHandleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space)));
    assert(!eng.willHandleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Enter)));
    eng.onUnhandledKeyInIdle();

    // CODING
    assert(eng.handleKeyEvent(keyChar('6')).handled);
    assert(eng.mode() == EzMode::CODING);
    assert(eng.willHandleKeyEvent(keyChar('\'')));
    assert(eng.willHandleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space)));
    assert(eng.willHandleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Enter)));
    assert(eng.willHandleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::BackSpace)));
    assert(eng.willHandleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Escape)));
    assert(!eng.willHandleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Left)));
    assert(!eng.willHandleKeyEvent(keyChar('c', false, true)));

    // SHOWING
    assert(eng.handleKeyEvent(keyChar('\'')).handled);
    assert(eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space)).handled);
    assert(eng.mode() == EzMode::SHOWING);
    assert(eng.willHandleKeyEvent(keyChar('1')));
    assert(eng.willHandleKeyEvent(keyChar('2', false, false, true))); // Alt+2
    assert(!eng.willHandleKeyEvent(keyChar('9', false, false, true))); // Alt+9 out of range
    assert(!eng.willHandleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Tab, false, false, true)));
    assert(eng.willHandleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::PageDown)));
    assert(eng.willHandleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Tab, true)));
    assert(eng.willHandleKeyEvent(keyChar('a'))); // continuing radical

    // ENGLISH
    eng.reset();
    assert(eng.handleKeyEvent(keyChar('A')).handled);
    assert(eng.mode() == EzMode::ENGLISH);
    assert(eng.willHandleKeyEvent(keyChar('b')));
    assert(eng.willHandleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space)));
    assert(eng.willHandleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Enter)));
    assert(eng.willHandleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::BackSpace)));
    assert(eng.willHandleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Escape)));
    assert(!eng.willHandleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Right)));
    assert(!eng.willHandleKeyEvent(keyChar('c', false, true)));
}

} // namespace

int main(int argc, char **argv) {
    assert(argc >= 3);
    const std::string mainPath = argv[1];
    const std::string zhuyinPath = argv[2];

    testBasicFlowAndApostrophe(mainPath, zhuyinPath);
    testTempEnglishMode(mainPath, zhuyinPath);
    testPaginationNavigationAndCommitOnNext(mainPath, zhuyinPath);
    testLivePreviewAndNoMatchHint(mainPath, zhuyinPath);
    testZhuyinLazyLoadAndRadicalHints(mainPath, zhuyinPath);
    testDynamicPhraseSlicingFallback(mainPath, zhuyinPath);
    testLearningBigramAutoPhraseAndPersistence(mainPath, zhuyinPath);
    testWillHandleKeyEventParity(mainPath, zhuyinPath);

    std::cout << "All ez75 headless engine unit tests passed.\n";
    return 0;
}
