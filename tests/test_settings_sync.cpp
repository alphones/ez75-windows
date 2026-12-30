#include "config_store.h"
#include "learning_sync.h"
#include "resource.h"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using ez75::CommittedAtom;
using ez75::EzLearningStore;
using ez75::LearningOrder;
using ez75::RadicalHintMode;
using ez75::SentenceMode;
using ez75::tsf::EzWindowsSettings;
using ez75::tsf::loadSettings;
using ez75::tsf::reloadSettingsIfChanged;
using ez75::tsf::saveSettings;
using ez75::tsf::syncLoadLearning;
using ez75::tsf::syncSaveLearning;
using ez75::tsf::ToggleKeyMode;

namespace {

void testSettingsRoundTripAndClamping() {
    namespace fs = std::filesystem;
    fs::path dir = fs::temp_directory_path() / "ez75_settings_sync_test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const std::string path = (dir / "settings.json").u8string();

    // Missing file returns defaults
    EzWindowsSettings def;
    FILETIME mtime{};
    assert(loadSettings(path, def, &mtime));
    assert(def.core.pageSize == 10);
    assert(def.core.commitOnNextCode);
    assert(def.core.learningMode == LearningOrder::MRU);
    assert(!def.core.livePreview);
    assert(def.core.showNoMatchHint);
    assert(def.core.contextRanking);
    assert(def.core.autoPhrase);
    assert(def.core.autoPhraseThreshold == 2);
    assert(def.core.tempEnglishMode);
    assert(def.core.radicalHintMode == RadicalHintMode::Off);
    assert(def.core.sentenceMode == SentenceMode::ContinuousStream);
    assert(def.toggleKey == ToggleKeyMode::Both);

    // Save non-default values
    EzWindowsSettings custom;
    custom.core.pageSize = 6;
    custom.core.commitOnNextCode = false;
    custom.core.learningMode = LearningOrder::Frequency;
    custom.core.livePreview = true;
    custom.core.showNoMatchHint = false;
    custom.core.contextRanking = false;
    custom.core.autoPhrase = false;
    custom.core.autoPhraseThreshold = 4;
    custom.core.tempEnglishMode = false;
    custom.core.radicalHintMode = RadicalHintMode::Always;
    custom.core.sentenceMode = SentenceMode::Off;
    custom.toggleKey = ToggleKeyMode::CtrlSpace;

    assert(saveSettings(path, custom, &mtime));

    EzWindowsSettings loaded;
    FILETIME mtime2{};
    assert(loadSettings(path, loaded, &mtime2));
    assert(loaded.core.pageSize == 6);
    assert(!loaded.core.commitOnNextCode);
    assert(loaded.core.learningMode == LearningOrder::Frequency);
    assert(loaded.core.livePreview);
    assert(!loaded.core.showNoMatchHint);
    assert(!loaded.core.contextRanking);
    assert(!loaded.core.autoPhrase);
    assert(loaded.core.autoPhraseThreshold == 4);
    assert(!loaded.core.tempEnglishMode);
    assert(loaded.core.radicalHintMode == RadicalHintMode::Always);
    assert(loaded.core.sentenceMode == SentenceMode::Off);
    assert(loaded.toggleKey == ToggleKeyMode::CtrlSpace);

    // Same timestamp -> reloadSettingsIfChanged returns false
    assert(!reloadSettingsIfChanged(path, mtime2, loaded));

    // Corrupt JSON / out-of-range values clamp safely & fallback
    // Legacy "SpacedSentence" cleanly maps to ContinuousStream
    {
        std::ofstream out(dir / "settings.json",
                          std::ios::binary | std::ios::trunc);
        out << "{\"PageSize\": 99, \"AutoPhraseThreshold\": 1, \"Unknown\": [1,2,3], \"SentenceMode\": \"SpacedSentence\", \"ToggleKey\": \"Shift\"}";
    }
    EzWindowsSettings clamped;
    assert(loadSettings(path, clamped));
    assert(clamped.core.pageSize == 10);
    assert(clamped.core.autoPhraseThreshold == 2);
    assert(clamped.core.sentenceMode == SentenceMode::ContinuousStream);
    assert(clamped.toggleKey == ToggleKeyMode::Shift);

    // Verify reload detects modified mtime
    FILETIME oldMtime{};
    assert(reloadSettingsIfChanged(path, oldMtime, loaded));
    assert(loaded.toggleKey == ToggleKeyMode::Shift);

    fs::remove_all(dir);
}

void testMultiProcessLearningMergeAndLinuxImport() {
    namespace fs = std::filesystem;
    fs::path dir = fs::temp_directory_path() / "ez75_learning_sync_test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const fs::path tsvFile = dir / "ez75-learning.tsv";
    const std::string tsvPath = tsvFile.u8string();

    // Seed with Linux LF-only TSV (U, B, P, legacy 4-col)
    {
        std::ofstream out(tsvFile, std::ios::binary | std::ios::trunc);
        assert(out.is_open());
        out << "U\t6'\t電\t3\t10\n"
            << "B\t電\t腦\t2\t11\n"
            << "P\tom,j\t人工智慧\n"
            << "bw\t幅\t1\t5\n";
    }

    EzLearningStore procA;
    EzLearningStore procB;
    FILETIME mtimeA{};
    FILETIME mtimeB{};
    assert(syncLoadLearning(tsvPath, procA, mtimeA));
    assert(syncLoadLearning(tsvPath, procB, mtimeB));
    assert(procA.size() == 2 && procA.bigramSize() == 1 &&
           procA.autoPhrases().size() == 1);

    // Process A records a selection and saves
    procA.recordSelection("aa", "甲");
    assert(syncSaveLearning(tsvPath, procA, mtimeA));

    // Advance file mtime by +2s so Process B reliably sees a newer disk FILETIME
    {
        HANDLE h = CreateFileW(tsvFile.c_str(), FILE_WRITE_ATTRIBUTES,
                               FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        assert(h != INVALID_HANDLE_VALUE);
        ULARGE_INTEGER ui{};
        ui.LowPart = mtimeA.dwLowDateTime;
        ui.HighPart = mtimeA.dwHighDateTime;
        ui.QuadPart += 20000000ULL; // +2 seconds in 100ns units
        FILETIME bumped{ui.LowPart, ui.HighPart};
        assert(SetFileTime(h, nullptr, nullptr, &bumped));
        CloseHandle(h);
    }

    // Process B makes independent edits with stale mtimeB and saves -> must merge!
    procB.recordSelection("bb", "乙");
    auto existsNone = [](const std::string &, const std::string &) {
        return false;
    };
    std::vector<CommittedAtom> atoms = {{"a", "新"}, {"b", "詞"}};
    procB.observeConsecutiveAtoms(atoms, 2, existsNone);
    procB.observeConsecutiveAtoms(atoms, 2, existsNone);
    assert(syncSaveLearning(tsvPath, procB, mtimeB));

    // Verify zero lingering .tmp files
    for (const auto &entry : fs::directory_iterator(dir)) {
        assert(entry.path().filename() == "ez75-learning.tsv");
    }

    // Reload merged result and confirm both A's and B's edits survived
    EzLearningStore merged;
    FILETIME mtimeM{};
    assert(syncLoadLearning(tsvPath, merged, mtimeM));
    assert(merged.lookup("6'", "電")->count == 3);
    assert(merged.lookup("aa", "甲").has_value());
    assert(merged.lookup("bb", "乙").has_value());
    assert(merged.lookupContext("電", "腦").has_value());
    assert(merged.autoPhrases().size() == 2);

    fs::remove_all(dir);
}

void testSettingsExeExistsWithIcon(const wchar_t *exePath) {
    HMODULE hRes = LoadLibraryExW(exePath, nullptr, LOAD_LIBRARY_AS_DATAFILE);
    assert(hRes != nullptr);
    HICON hIcon = static_cast<HICON>(
        LoadImageW(hRes, MAKEINTRESOURCEW(IDI_EZ75_ICON), IMAGE_ICON, 16, 16,
                   0));
    assert(hIcon != nullptr);
    DestroyIcon(hIcon);
    FreeLibrary(hRes);
}

} // namespace

int wmain(int argc, wchar_t **argv) {
    assert(argc >= 2);
    testSettingsRoundTripAndClamping();
    testMultiProcessLearningMergeAndLinuxImport();
    testSettingsExeExistsWithIcon(argv[1]);
    std::cout << "All ez75 settings & learning sync tests passed.\n";
    return 0;
}
