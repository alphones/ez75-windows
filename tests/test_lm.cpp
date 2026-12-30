#include "ezlm.h"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

using ez75::EzLanguageModel;

namespace {

void testOpenAndQueries(const std::string &lmPath, EzLanguageModel &lm) {
    auto t0 = std::chrono::steady_clock::now();
    assert(lm.open(lmPath));
    auto t1 = std::chrono::steady_clock::now();
    auto us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0)
                  .count();
    std::cout << "LM mapped in " << us << " us (unigrams=" << lm.unigramCount()
              << ", bigrams=" << lm.bigramCount() << ")\n";

    assert(lm.isOpen());
    assert(lm.unigramCount() >= 80000);
    assert(lm.bigramCount() >= 50000);

    // Core zh-TW unigram frequency ordering
    assert(lm.hasWord("天氣"));
    assert(lm.hasWord("天色"));
    assert(lm.unigramLogProb("天氣") > lm.unigramLogProb("天色"));
    assert(lm.unigramLogProb("我們") > lm.unigramLogProb("犧牲"));
    assert(lm.unigramLogProb("電腦") > lm.unigramLogProb("埋"));

    // Derived bigrams beat backoff
    const double bgBeefNoodle = lm.bigramLogProb("牛肉", "麵");
    const double boBeefNoodle =
        lm.unigramLogProb("麵") + lm.defaultBackoffLogProb();
    assert(bgBeefNoodle > boBeefNoodle);
    assert(lm.bigramLogProb("看", "電影") >
           lm.unigramLogProb("電影") + lm.defaultBackoffLogProb());
    assert(lm.hasWord("這臺"));
    assert(lm.bigramLogProb("一起", "去") >
           lm.unigramLogProb("去") + lm.defaultBackoffLogProb());

    // Unseen word returns default fallback
    assert(!lm.hasWord("不存在的罕見測試詞XYZ"));
    assert(lm.unigramLogProb("不存在的罕見測試詞XYZ") ==
           lm.defaultUnigramLogProb());

    // Query latency check (1000 lookups should be well under 50 ms)
    auto q0 = std::chrono::steady_clock::now();
    volatile double sink = 0.0;
    for (int i = 0; i < 1000; ++i) {
        sink += lm.bigramLogProb("牛肉", "麵");
    }
    auto q1 = std::chrono::steady_clock::now();
    auto qUs = std::chrono::duration_cast<std::chrono::microseconds>(q1 - q0)
                   .count();
    std::cout << "1000 LM bigram lookups in " << qUs << " us (sink=" << sink
              << ")\n";
    assert(qUs < 50000);
}

void testMalformedRejected() {
    namespace fs = std::filesystem;
    fs::path bad = fs::temp_directory_path() / "ez75_bad_lm.ezlm";
    {
        std::ofstream out(bad, std::ios::binary | std::ios::trunc);
        const std::string garbage(128, 'Z');
        out.write(garbage.data(), static_cast<std::streamsize>(garbage.size()));
    }
    EzLanguageModel lm;
    assert(!lm.open(bad.u8string()));
    assert(!lm.isOpen());
    assert(!lm.open(
        (fs::temp_directory_path() / "ez75_missing.ezlm").u8string()));
    fs::remove(bad);
}

#ifdef _WIN32
void testRenameWhileMapped(const std::string &lmPath) {
    namespace fs = std::filesystem;
    const fs::path src =
        fs::temp_directory_path() / "ez75_rename_while_mapped.ezlm";
    const fs::path dst =
        fs::temp_directory_path() / "ez75_rename_while_mapped.ezlm.old";
    fs::remove(src);
    fs::remove(dst);
    fs::copy_file(fs::u8path(lmPath), src,
                  fs::copy_options::overwrite_existing);

    EzLanguageModel lm;
    assert(lm.open(src.u8string()));
    assert(MoveFileExW(src.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING));
    assert(lm.hasWord("天氣"));
    lm.close();
    assert(fs::remove(dst));
}
#endif

} // namespace

int main(int argc, char **argv) {
    assert(argc >= 2);
    EzLanguageModel lm;
    testOpenAndQueries(argv[1], lm);
    testMalformedRejected();
#ifdef _WIN32
    testRenameWhileMapped(argv[1]);
#endif
    std::cout << "All ez75 language model unit tests passed.\n";
    return 0;
}
