#include "ezengine_core.h"
#include "ezradical.h"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

using ez75::EzConfigData;
using ez75::EzCoreEngine;
using ez75::EzKeyEvent;
using ez75::EzMode;
using ez75::PreeditSegmentKind;
using ez75::SentenceMode;
using ez75::utf8CharAt;
using ez75::utf8CharCount;

namespace {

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

EzKeyEvent keySpecial(EzKeyEvent::SpecialKey sp, bool shift = false) {
    EzKeyEvent ev;
    ev.special = sp;
    ev.shift = shift;
    return ev;
}

void typeRaw(EzCoreEngine &eng, const std::string &keys) {
    for (unsigned char ch : keys) {
        auto r = eng.handleKeyEvent(keyChar(ch));
        assert(r.handled);
    }
}

void typeToken(EzCoreEngine &eng, const std::string &tok) {
    typeRaw(eng, tok);
    auto r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    assert(r.handled);
}

size_t lcsLen(const std::string &a, const std::string &b) {
    const size_t m = utf8CharCount(a);
    const size_t n = utf8CharCount(b);
    std::vector<std::string> ac(m), bc(n);
    for (size_t i = 0; i < m; ++i) ac[i] = utf8CharAt(a, i);
    for (size_t j = 0; j < n; ++j) bc[j] = utf8CharAt(b, j);
    std::vector<std::vector<size_t>> dp(m + 1, std::vector<size_t>(n + 1, 0));
    for (size_t i = 0; i < m; ++i) {
        for (size_t j = 0; j < n; ++j) {
            if (ac[i] == bc[j]) {
                dp[i + 1][j + 1] = dp[i][j] + 1;
            } else {
                dp[i + 1][j + 1] = (std::max)(dp[i][j + 1], dp[i + 1][j]);
            }
        }
    }
    return dp[m][n];
}

void testSpacedSentenceMode(const std::string &mainPath,
                            const std::string &zhuyinPath,
                            const std::string &lmPath) {
    EzCoreEngine eng;
    assert(eng.init(mainPath, zhuyinPath, "", lmPath));
    assert(eng.isLmLoaded());
    assert(eng.config().sentenceMode == SentenceMode::SpacedSentence);

    // 2-char phrase tokens
    typeToken(eng, "o.mk");
    typeToken(eng, "mk,'");
    typeToken(eng, ",[vb");
    assert(eng.mode() == EzMode::SENTENCE);
    assert(eng.uiSnapshot().preeditUtf8 == "今天天氣很好");
    assert(!eng.uiSnapshot().preeditSegments.empty());
    auto commit1 =
        eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Enter));
    assert(commit1.handled && commit1.commitUtf8 == "今天天氣很好");
    assert(eng.mode() == EzMode::IDLE);

    // Single-char auto-merge: o. Space mk Space mk Space ,' Space -> 今天天氣
    typeToken(eng, "o.");
    typeToken(eng, "mk");
    typeToken(eng, "mk");
    typeToken(eng, ",'");
    assert(eng.uiSnapshot().preeditUtf8 == "今天天氣");
    eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Escape));
    assert(eng.mode() == EzMode::IDLE);

    // 3-5 char phrase abbreviations
    typeToken(eng, "2m2o");
    assert(eng.uiSnapshot().preeditUtf8 == "輕鬆輸入法");
    eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Enter));

    typeToken(eng, ",bj");
    assert(eng.uiSnapshot().preeditUtf8 == "小朋友");
    eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Enter));

    // Zhuyin reverse lookup token inside sentence mode
    typeToken(eng, "\\5k6");
    assert(eng.isZhuyinLoaded());
    assert(!eng.uiSnapshot().preeditUtf8.empty());
    auto zyPop = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Left));
    assert(zyPop.handled);
    zyPop = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    assert(zyPop.handled && zyPop.ui.showCandidateWindow);
    bool foundZhe = false;
    for (size_t p = 0; p < zyPop.ui.totalPages && !foundZhe; ++p) {
        for (const auto &it : zyPop.ui.pageItems) {
            if (it.word == "喆") {
                foundZhe = true;
                break;
            }
        }
        if (!foundZhe) {
            zyPop = eng.handleKeyEvent(
                keySpecial(EzKeyEvent::SpecialKey::PageDown));
        }
    }
    assert(foundZhe);
    eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Escape));
    eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Enter));

    // Stroke code inside sentence mode
    typeToken(eng, "/'a5");
    assert(eng.uiSnapshot().preeditUtf8 == "旨");
    eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Enter));

    // Digit radical keys are NOT hijacked while typing codes
    auto d1 = eng.handleKeyEvent(keyChar('6'));
    assert(d1.handled && eng.mode() == EzMode::SENTENCE);
    auto d2 = eng.handleKeyEvent(keyChar('\''));
    assert(d2.handled);
    eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    assert(eng.uiSnapshot().preeditUtf8 == "電");
    eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Enter));

    // Uppercase A-Z commits current sentence and enters ENGLISH mode
    typeToken(eng, "o.mk");
    auto en = eng.handleKeyEvent(keyChar('A'));
    assert(en.handled && en.commitUtf8 == "今天" &&
           eng.mode() == EzMode::ENGLISH);
    assert(eng.uiSnapshot().preeditUtf8 == "A");
    eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Escape));
}

void testContinuousStreamAccuracyAndLatency(const std::string &mainPath,
                                            const std::string &zhuyinPath,
                                            const std::string &lmPath) {
    EzCoreEngine eng;
    assert(eng.init(mainPath, zhuyinPath, "", lmPath));
    EzConfigData cfg = eng.config();
    cfg.sentenceMode = SentenceMode::ContinuousStream;
    eng.setConfig(cfg);

    const std::vector<std::pair<std::string, std::string>> cases = {
        {"今天天氣很好", "o.mkmk,',[vb"},
        {"我想要吃牛肉麵", ",idpmvr',jbojw"},
        {"輕鬆輸入法很好用", "2mm/2boe/,[vbb1"},
        {"我們明天一起去吃飯", ",ioaabmkmg'g/r'ox"},
        {"請問這臺電腦多少錢", "4barz4gg6'bw,,,,ci"},
        {"中文電腦輸入法", "lyx6'bw2boe/"},
        {"今天星期幾", "o.mkagtb3i"},
        {"明天見", "abmkw-"},
        {"對不起", "t;myg'"},
        {"沒關係", "exa1o3"},
        {"我喜歡看電影", ",igrto,w6'a,"},
        {"這件事情很重要", "z4ojjbpb,[,gmv"},
        {"現在幾點鐘", "m-jg3iwfcg"},
        {"我們去喝咖啡", ",ioag/r=rrrm"},
        {"上班時間到了", "ymmga;aamb.b"},
        {"週末快樂", "zbjdpk3d"},
        {"生日快樂", ",gapk3d"},
        {"早點休息", "ajwfod,p"},
    };

    size_t exact = 0;
    size_t charOk = 0;
    size_t charTotal = 0;
    auto t0 = std::chrono::steady_clock::now();

    for (const auto &[expected, stream] : cases) {
        eng.reset(true);
        typeRaw(eng, stream);
        const std::string got = eng.uiSnapshot().preeditUtf8;
        const bool ok = (got == expected);
        if (ok) {
            ++exact;
        }
        const size_t elen = utf8CharCount(expected);
        charTotal += elen;
        charOk += lcsLen(expected, got);
        std::cout << (ok ? "[OK] " : "[XX] ") << expected << " -> " << got
                  << "\n";
    }

    auto t1 = std::chrono::steady_clock::now();
    const double avgMs =
        static_cast<double>(
            std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0)
                .count()) /
        1000.0 / static_cast<double>(cases.size());

    const double charAcc =
        100.0 * static_cast<double>(charOk) / static_cast<double>(charTotal);
    std::cout << "ContinuousStream exact=" << exact << "/" << cases.size()
              << ", charAcc=" << charAcc << "%, avgLatency=" << avgMs
              << " ms/sentence\n";

    assert(charAcc >= 90.0);
    assert(avgMs < 5.0);
}

void testNavigationLockingAndLearning(const std::string &mainPath,
                                     const std::string &zhuyinPath,
                                     const std::string &lmPath) {
    namespace fs = std::filesystem;
    fs::path tsvPath =
        fs::temp_directory_path() / "ez75_sentence_learning.tsv";
    fs::remove(tsvPath);

    {
        EzCoreEngine eng;
        assert(eng.init(mainPath, zhuyinPath, tsvPath.u8string(), lmPath));
        EzConfigData cfg = eng.config();
        cfg.sentenceMode = SentenceMode::ContinuousStream;
        eng.setConfig(cfg);

        // Type 明天見 (abmkw-) -> initially may decode as 明天四
        typeRaw(eng, "abmkw-");
        assert(eng.mode() == EzMode::SENTENCE);

        // Digit radical key works during active stream (not stolen!)
        assert(eng.willHandleKeyEvent(keyChar('6')));

        // Move left onto last segment (w-) and verify Target highlight
        auto mv = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Left));
        assert(mv.handled);
        bool sawTarget = false;
        for (const auto &seg : mv.ui.preeditSegments) {
            if (seg.kind == PreeditSegmentKind::Target) {
                sawTarget = true;
            }
        }
        assert(sawTarget);

        // Open candidate popup via Space and pick "見" via Alt+digit or mouse
        auto pop = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
        assert(pop.handled && pop.ui.showCandidateWindow &&
               !pop.ui.pageItems.empty());

        bool lockedJian = false;
        for (size_t i = 0; i < pop.ui.pageItems.size(); ++i) {
            if (pop.ui.pageItems[i].word == "見") {
                if (i < 9) {
                    auto sel = eng.handleKeyEvent(
                        keyChar(static_cast<uint32_t>('1' + i), false, false,
                                true)); // Alt+digit
                    assert(sel.handled);
                } else {
                    auto sel = eng.selectCandidateAt(i);
                    assert(sel.handled);
                }
                lockedJian = true;
                break;
            }
        }
        assert(lockedJian);
        assert(eng.uiSnapshot().preeditUtf8 == "明天見");

        // Verify locked segment attribute is Locked
        bool sawLocked = false;
        for (const auto &seg : eng.uiSnapshot().preeditSegments) {
            if (seg.kind == PreeditSegmentKind::Locked && seg.textUtf8 == "見") {
                sawLocked = true;
            }
        }
        assert(sawLocked);

        // BackSpace deletes last key from stream
        auto bs =
            eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::BackSpace));
        assert(bs.handled && eng.mode() == EzMode::SENTENCE);
        // Re-type '-' and commit via Enter
        eng.handleKeyEvent(keyChar('-'));
        // Open & select 見 again via mouse click
        eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Left));
        auto pop2 =
            eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
        for (size_t i = 0; i < pop2.ui.pageItems.size(); ++i) {
            if (pop2.ui.pageItems[i].word == "見") {
                eng.selectCandidateAt(i);
                break;
            }
        }
        auto commit =
            eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Enter));
        assert(commit.handled && commit.commitUtf8 == "明天見");
        assert(eng.mode() == EzMode::IDLE);
        assert(eng.learningStore().lookupContext("明天", "見").has_value());
        assert(eng.flushLearning());
    }

    // Reload engine: personal bigram should now boost 見 cleanly!
    {
        EzCoreEngine eng2;
        assert(eng2.init(mainPath, zhuyinPath, tsvPath.u8string(), lmPath));
        EzConfigData cfg = eng2.config();
        cfg.sentenceMode = SentenceMode::ContinuousStream;
        eng2.setConfig(cfg);
        typeRaw(eng2, "abmkw-");
        assert(eng2.uiSnapshot().preeditUtf8 == "明天見");
    }

    fs::remove(tsvPath);
}

void testOverflowAutoCommit(const std::string &mainPath,
                            const std::string &zhuyinPath,
                            const std::string &lmPath) {
    EzCoreEngine eng;
    assert(eng.init(mainPath, zhuyinPath, "", lmPath));
    EzConfigData cfg = eng.config();
    cfg.sentenceMode = SentenceMode::SpacedSentence;
    eng.setConfig(cfg);

    std::string committed;
    for (int i = 0; i < 14; ++i) {
        typeRaw(eng, "o.mk"); // 今天 (2 chars) -> 14*2 = 28 chars > 24
        auto r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
        committed += r.commitUtf8;
    }
    assert(!committed.empty());
    auto finalRes =
        eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Enter));
    committed += finalRes.commitUtf8;
    assert(utf8CharCount(committed) == 28);
}

} // namespace

int main(int argc, char **argv) {
    assert(argc >= 4);
    const std::string mainPath = argv[1];
    const std::string zhuyinPath = argv[2];
    const std::string lmPath = argv[3];

    testSpacedSentenceMode(mainPath, zhuyinPath, lmPath);
    testContinuousStreamAccuracyAndLatency(mainPath, zhuyinPath, lmPath);
    testNavigationLockingAndLearning(mainPath, zhuyinPath, lmPath);
    testOverflowAutoCommit(mainPath, zhuyinPath, lmPath);

    std::cout << "All ez75 sentence decoder tests passed.\n";
    return 0;
}
