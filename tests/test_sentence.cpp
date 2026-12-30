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

void testClassicAndStreamDualModeIsolation(const std::string &mainPath,
                                           const std::string &zhuyinPath,
                                           const std::string &lmPath) {
    EzCoreEngine eng;
    assert(eng.init(mainPath, zhuyinPath, "", lmPath));
    assert(eng.isLmLoaded());
    assert(eng.config().sentenceMode == SentenceMode::ContinuousStream);

    // 1. Classic mode (Off): hits 3/4-key modern abbreviations & dynamic slicing
    EzConfigData classicCfg = eng.config();
    classicCfg.sentenceMode = SentenceMode::Off;
    eng.setConfig(classicCfg);

    auto checkClassicContains = [&](const std::string &code,
                                    const std::string &expected) {
        eng.reset(true);
        typeRaw(eng, code);
        auto r = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
        assert(r.handled && r.ui.mode == EzMode::SHOWING);
        bool found = false;
        for (size_t p = 0; p < r.ui.totalPages && !found; ++p) {
            for (const auto &it : r.ui.pageItems) {
                if (it.word == expected) {
                    found = true;
                    break;
                }
            }
            if (!found) {
                r = eng.handleKeyEvent(
                    keySpecial(EzKeyEvent::SpecialKey::PageDown));
            }
        }
        assert(found);
    };

    checkClassicContains(",bj", "小朋友");
    checkClassicContains(",bj", "牛肉麵");
    checkClassicContains("om,j", "人工智慧");
    checkClassicContains("y1y", "新北市");
    checkClassicContains("om,j2", "工");
    checkClassicContains("\\5k6", "喆");
    assert(eng.isZhuyinLoaded());

    // Classic mode: 1-key '\' + Space -> '的', next radical auto-commits '的'
    eng.reset(true);
    typeRaw(eng, "\\");
    auto rDe = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    assert(rDe.handled && rDe.ui.mode == EzMode::SHOWING &&
           !rDe.ui.pageItems.empty() && rDe.ui.pageItems[0].word == "的");
    auto rNext = eng.handleKeyEvent(keyChar('6'));
    assert(rNext.handled && rNext.commitUtf8 == "的");

    // Classic mode ignores 5..10-key continuous-stream words (4-key cap)
    eng.reset(true);
    typeRaw(eng, "o.mkmk");
    auto rCap = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    assert(rCap.handled && rCap.ui.mode == EzMode::CODING);
    assert(rCap.ui.auxDownUtf8 == "無符合字詞");

    // 2. ContinuousStream mode: decodes full-code multi-char words cleanly
    EzConfigData streamCfg = eng.config();
    streamCfg.sentenceMode = SentenceMode::ContinuousStream;
    eng.setConfig(streamCfg);

    typeRaw(eng, "o.mkmk,',[vb");
    assert(eng.mode() == EzMode::SENTENCE);
    assert(eng.uiSnapshot().preeditUtf8 == "今天天氣很好");
    assert(!eng.uiSnapshot().preeditSegments.empty());
    auto commit1 =
        eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Enter));
    assert(commit1.handled && commit1.commitUtf8 == "今天天氣很好");
    assert(eng.mode() == EzMode::IDLE);

    // Classic 3-key abbreviation ",bj" must NOT appear in ContinuousStream candidates
    typeRaw(eng, ",bj");
    auto abPop = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Down));
    if (abPop.ui.showCandidateWindow) {
        for (const auto &it : abPop.ui.pageItems) {
            assert(it.word != "小朋友" && it.word != "牛肉麵");
        }
    }
    eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Escape));
    eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Escape));

    // 1-key '\' -> '的' and continuous phrase ',i\6'bw' -> '我的電腦'
    eng.reset(true);
    typeRaw(eng, "\\");
    assert(eng.uiSnapshot().preeditUtf8 == "的");
    eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Escape));

    typeRaw(eng, ",i\\6'bw");
    assert(eng.uiSnapshot().preeditUtf8 == "我的電腦");
    eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Escape));

    // Digit radical keys are NOT hijacked while typing stream
    auto d1 = eng.handleKeyEvent(keyChar('6'));
    assert(d1.handled && eng.mode() == EzMode::SENTENCE);
    auto d2 = eng.handleKeyEvent(keyChar('\''));
    assert(d2.handled);
    assert(eng.uiSnapshot().preeditUtf8 == "電");
    eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Enter));

    // Uppercase A-Z commits current stream and enters ENGLISH mode
    typeRaw(eng, "o.mk");
    auto en = eng.handleKeyEvent(keyChar('A'));
    assert(en.handled && en.commitUtf8 == "今天" &&
           eng.mode() == EzMode::ENGLISH);
    assert(eng.uiSnapshot().preeditUtf8 == "A");
    eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Escape));
}

struct BenchMetrics {
    size_t exact = 0;
    size_t charOk = 0;
    size_t charTotal = 0;
    double avgMs = 0.0;
};

BenchMetrics runContinuousBenchmark(
    const char *label, EzCoreEngine &eng,
    const std::vector<std::pair<std::string, std::string>> &cases,
    bool printDiffs) {
    BenchMetrics m;
    auto t0 = std::chrono::steady_clock::now();
    for (const auto &[expected, stream] : cases) {
        eng.reset(true);
        typeRaw(eng, stream);
        const std::string got = eng.uiSnapshot().preeditUtf8;
        const bool ok = (got == expected);
        if (ok) {
            ++m.exact;
        }
        m.charTotal += utf8CharCount(expected);
        m.charOk += lcsLen(expected, got);
        if (printDiffs) {
            std::cout << "  " << (ok ? "[OK] " : "[XX] ") << expected << " -> "
                      << got << "\n";
        }
    }
    auto t1 = std::chrono::steady_clock::now();
    m.avgMs =
        static_cast<double>(
            std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0)
                .count()) /
        1000.0 / static_cast<double>(cases.size());

    const double exactPct =
        100.0 * static_cast<double>(m.exact) / static_cast<double>(cases.size());
    const double charPct =
        100.0 * static_cast<double>(m.charOk) / static_cast<double>(m.charTotal);
    std::cout << "[" << label << "] exact=" << m.exact << "/" << cases.size()
              << " (" << exactPct << "%), charAcc=" << m.charOk << "/"
              << m.charTotal << " (" << charPct << "%), avgLatency=" << m.avgMs
              << " ms/sentence\n"
              << std::flush;
    return m;
}

void testContinuousStreamBenchmark(const std::string &mainPath,
                                   const std::string &zhuyinPath,
                                   const std::string &lmPath) {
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
        {"不好意思請問一下", "myvbypwp4barmmy"},
        {"這個功能真的很方便", "z4owmn/'j8,n,[ynox"},
        {"我們去吃晚餐吧", ",ioag/r'a-y[r'"},
        {"人工智慧發展很快", "omm,ajp.xs[,[pk"},
        {"請幫我確認一下", "4bg1,im04pmmy"},
        {"明天早上九點開會", "abmkajym96wfatoa"},
        {"這台電腦多少錢", "z4/r6'bw,,,,ci"},
        {"大家一起去台北", "k7.mg'g//r1'"},
        {"下班後去逛夜市", "mymg,xg/zgy.y1"},
        {"手機輸入法很好打", "qdi2boe/,[vbqb"},
        {"我等一下回你電話", ",ih;mmywr`6'4r"},
        {"謝謝你的幫忙", "4;4;`,ng1p'"},
    };

    EzCoreEngine eng;
    assert(eng.init(mainPath, zhuyinPath, "", lmPath));
    EzConfigData cfg = eng.config();
    cfg.sentenceMode = SentenceMode::ContinuousStream;
    eng.setConfig(cfg);
    const BenchMetrics m =
        runContinuousBenchmark("Unified synth ez75-main", eng, cases, true);

    const double exactPct = 100.0 * static_cast<double>(m.exact) /
                            static_cast<double>(cases.size());
    const double charPct = 100.0 * static_cast<double>(m.charOk) /
                           static_cast<double>(m.charTotal);
    assert(exactPct >= 80.0);
    assert(charPct >= 95.0);
    assert(m.avgMs < 5.0);
}

void testNavigationLockingAndLearning(const std::string &mainPath,
                                     const std::string &zhuyinPath,
                                     const std::string &lmPath) {
    namespace fs = std::filesystem;
    fs::path tsvPath =
        fs::temp_directory_path() / "ez75_sentence_learning.tsv";
    fs::remove(tsvPath);

    std::string targetChar;
    auto selectWordInPopup = [](EzCoreEngine &eng, const std::string &word) {
        auto pop = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Down));
        assert(pop.handled && pop.ui.showCandidateWindow &&
               !pop.ui.compactHorizontalStrip && !pop.ui.pageItems.empty());
        for (size_t p = 0; p < pop.ui.totalPages; ++p) {
            for (size_t i = 0; i < pop.ui.pageItems.size(); ++i) {
                if (pop.ui.pageItems[i].word == word) {
                    if (p == 0 && i < 9) {
                        auto sel = eng.handleKeyEvent(
                            keyChar(static_cast<uint32_t>('1' + i), false,
                                    false, true)); // Alt+digit
                        assert(sel.handled);
                    } else {
                        auto sel = eng.selectCandidateAt(i);
                        assert(sel.handled);
                    }
                    return true;
                }
            }
            pop = eng.handleKeyEvent(
                keySpecial(EzKeyEvent::SpecialKey::PageDown));
        }
        return false;
    };

    {
        EzCoreEngine eng;
        assert(eng.init(mainPath, zhuyinPath, tsvPath.u8string(), lmPath));
        EzConfigData cfg = eng.config();
        cfg.sentenceMode = SentenceMode::ContinuousStream;
        eng.setConfig(cfg);

        // Type 明天見 (abmkw-) and pick the opposite of initial decode
        typeRaw(eng, "abmkw-");
        assert(eng.mode() == EzMode::SENTENCE);
        const std::string initial = eng.uiSnapshot().preeditUtf8;
        targetChar = (initial == "明天見") ? "四" : "見";
        const std::string expected = "明天" + targetChar;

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

        // Open full candidate popup via Down and lock target
        assert(selectWordInPopup(eng, targetChar));
        assert(eng.uiSnapshot().preeditUtf8 == expected);

        // Verify locked segment attribute is Locked
        bool sawLocked = false;
        for (const auto &seg : eng.uiSnapshot().preeditSegments) {
            if (seg.kind == PreeditSegmentKind::Locked &&
                seg.textUtf8 == targetChar) {
                sawLocked = true;
            }
        }
        assert(sawLocked);

        // BackSpace deletes last key from stream
        auto bs =
            eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::BackSpace));
        assert(bs.handled && eng.mode() == EzMode::SENTENCE);
        eng.handleKeyEvent(keyChar('-'));
        eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Left));
        assert(selectWordInPopup(eng, targetChar));
        auto commit =
            eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Enter));
        assert(commit.handled && commit.commitUtf8 == expected);
        assert(eng.mode() == EzMode::IDLE);
        assert(eng.learningStore().lookupContext("明天", targetChar).has_value());

        // Commit 3 more times (4 total) with target locked so personal bigram + MRU cleanly overtakes LM
        for (int rep = 0; rep < 3; ++rep) {
            typeRaw(eng, "abmkw-");
            eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Left));
            assert(selectWordInPopup(eng, targetChar));
            auto c =
                eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Enter));
            assert(c.handled && c.commitUtf8 == expected);
        }
        assert(eng.flushLearning());
    }

    // Reload engine: personal bigram + MRU should now boost targetChar cleanly!
    {
        EzCoreEngine eng2;
        assert(eng2.init(mainPath, zhuyinPath, tsvPath.u8string(), lmPath));
        EzConfigData cfg = eng2.config();
        cfg.sentenceMode = SentenceMode::ContinuousStream;
        eng2.setConfig(cfg);
        typeRaw(eng2, "abmkw-");
        assert(eng2.uiSnapshot().preeditUtf8 == "明天" + targetChar);
    }

    fs::remove(tsvPath);
}

void testOverflowAutoCommit(const std::string &mainPath,
                            const std::string &zhuyinPath,
                            const std::string &lmPath) {
    EzCoreEngine eng;
    assert(eng.init(mainPath, zhuyinPath, "", lmPath));
    EzConfigData cfg = eng.config();
    cfg.sentenceMode = SentenceMode::ContinuousStream;
    eng.setConfig(cfg);

    std::string committed;
    for (int i = 0; i < 14; ++i) {
        for (unsigned char ch : std::string("o.mk")) {
            auto r = eng.handleKeyEvent(keyChar(ch));
            assert(r.handled);
            committed += r.commitUtf8;
        }
    }
    assert(!committed.empty());
    auto finalRes =
        eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Enter));
    committed += finalRes.commitUtf8;
    assert(utf8CharCount(committed) == 28);
}

void testFastCorrectionAndAutoCommitPunct(const std::string &mainPath,
                                           const std::string &zhuyinPath,
                                           const std::string &lmPath) {
    EzCoreEngine eng;
    assert(eng.init(mainPath, zhuyinPath, "", lmPath));
    EzConfigData cfg = eng.config();
    cfg.sentenceMode = SentenceMode::ContinuousStream;
    eng.setConfig(cfg);

    // 1. Live horizontal strip appears during ContinuousStream without hijacking digits
    typeRaw(eng, "o.mkmk,',[vb");
    auto snap = eng.uiSnapshot();
    assert(snap.compactHorizontalStrip && snap.showCandidateWindow &&
           !snap.pageItems.empty());
    assert(eng.willHandleKeyEvent(keyChar('6'))); // digit stays radical!

    // 2. '!' and '?' auto-commit whole sentence + full-width punctuation
    auto bang = eng.handleKeyEvent(keyChar('!'));
    assert(bang.handled && bang.commitUtf8 == "今天天氣很好！" &&
           eng.mode() == EzMode::IDLE);

    typeRaw(eng, "4barz4gg6'bw,,,,ci");
    auto qmark = eng.handleKeyEvent(keyChar('?'));
    assert(qmark.handled && qmark.commitUtf8 == "請問這臺電腦多少錢？" &&
           eng.mode() == EzMode::IDLE);

    // 3. Ctrl+, / Ctrl+. / Ctrl+; / Ctrl+' work in both IDLE and SENTENCE
    assert(eng.handleKeyEvent(keyChar(',', false, true)).commitUtf8 == "，");
    assert(eng.handleKeyEvent(keyChar('.', false, true)).commitUtf8 == "。");
    assert(eng.handleKeyEvent(keyChar(';', false, true)).commitUtf8 == "；");
    assert(eng.handleKeyEvent(keyChar('\'', false, true)).commitUtf8 == "、");

    typeRaw(eng, "o.mk");
    auto cc = eng.handleKeyEvent(keyChar(',', false, true));
    assert(cc.handled && cc.commitUtf8 == "今天，" &&
           eng.mode() == EzMode::IDLE);

    // 4. Restored modern punctuation in ContinuousStream (..., ---, (), [])
    typeRaw(eng, "...");
    assert(eng.uiSnapshot().preeditUtf8 == "…");
    eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Escape));

    typeRaw(eng, "---");
    assert(eng.uiSnapshot().preeditUtf8 == "—");
    eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Escape));

    typeRaw(eng, "()");
    assert(eng.uiSnapshot().preeditUtf8 == "（）");
    eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Escape));

    typeRaw(eng, "[]");
    assert(eng.uiSnapshot().preeditUtf8 == "「」");
    eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Escape));

    // 5. 1-key Space instant flip on tail word (no popup opened) & Shift+Tab jump
    typeRaw(eng, "abmkw-");
    const std::string beforeFlip = eng.uiSnapshot().preeditUtf8;
    assert(eng.uiSnapshot().compactHorizontalStrip);
    auto flip = eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Space));
    assert(flip.handled && flip.ui.compactHorizontalStrip &&
           flip.ui.preeditUtf8 != beforeFlip);

    // Shift+Tab jumps left to previous segment without arrows
    auto jump =
        eng.handleKeyEvent(keySpecial(EzKeyEvent::SpecialKey::Tab, true));
    assert(jump.handled && jump.ui.compactHorizontalStrip);
    bool sawTarget = false;
    for (const auto &seg : jump.ui.preeditSegments) {
        if (seg.kind == PreeditSegmentKind::Target && seg.textUtf8 == "明天") {
            sawTarget = true;
        }
    }
    assert(sawTarget);

    // Alt+digit direct lock on live horizontal strip works directly
    eng.reset(true);
    typeRaw(eng, "abmkw-");
    auto liveSnap = eng.uiSnapshot();
    assert(liveSnap.compactHorizontalStrip && liveSnap.pageItems.size() >= 2);
    auto altSel = eng.handleKeyEvent(keyChar('2', false, false, true));
    assert(altSel.handled &&
           altSel.ui.preeditUtf8 == "明天" + liveSnap.pageItems[1].word);
}

} // namespace

int main(int argc, char **argv) {
    assert(argc >= 4);
    const std::string mainPath = argv[1];
    const std::string zhuyinPath = argv[2];
    const std::string lmPath = argv[3];

    testClassicAndStreamDualModeIsolation(mainPath, zhuyinPath, lmPath);
    testContinuousStreamBenchmark(mainPath, zhuyinPath, lmPath);
    testNavigationLockingAndLearning(mainPath, zhuyinPath, lmPath);
    testOverflowAutoCommit(mainPath, zhuyinPath, lmPath);
    testFastCorrectionAndAutoCommitPunct(mainPath, zhuyinPath, lmPath);

    std::cout << "All ez75 sentence decoder tests passed.\n";
    return 0;
}
