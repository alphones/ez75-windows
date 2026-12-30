#include "config_store.h"

#include "utf_util.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace ez75::tsf {

namespace {

std::filesystem::path toPath(const std::string &utf8) {
    return std::filesystem::u8path(utf8);
}

bool getFileMtime(const std::wstring &widePath, FILETIME &outMtime) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(widePath.c_str(), GetFileExInfoStandard, &data)) {
        outMtime = {};
        return false;
    }
    outMtime = data.ftLastWriteTime;
    return true;
}

const char *learningModeToString(LearningOrder m) {
    switch (m) {
    case LearningOrder::Off:
        return "Off";
    case LearningOrder::Frequency:
        return "Frequency";
    case LearningOrder::MRU:
    default:
        return "MRU";
    }
}

LearningOrder stringToLearningMode(const std::string &s) {
    if (s == "Off") {
        return LearningOrder::Off;
    }
    if (s == "Frequency") {
        return LearningOrder::Frequency;
    }
    return LearningOrder::MRU;
}

const char *radicalHintModeToString(RadicalHintMode m) {
    switch (m) {
    case RadicalHintMode::ReverseLookup:
        return "ReverseLookup";
    case RadicalHintMode::Always:
        return "Always";
    case RadicalHintMode::Off:
    default:
        return "Off";
    }
}

RadicalHintMode stringToRadicalHintMode(const std::string &s) {
    if (s == "ReverseLookup") {
        return RadicalHintMode::ReverseLookup;
    }
    if (s == "Always") {
        return RadicalHintMode::Always;
    }
    return RadicalHintMode::Off;
}

const char *sentenceModeToString(SentenceMode m) {
    switch (m) {
    case SentenceMode::Off:
        return "Off";
    case SentenceMode::ContinuousStream:
        return "ContinuousStream";
    case SentenceMode::SpacedSentence:
    default:
        return "SpacedSentence";
    }
}

SentenceMode stringToSentenceMode(const std::string &s) {
    if (s == "Off") {
        return SentenceMode::Off;
    }
    if (s == "ContinuousStream") {
        return SentenceMode::ContinuousStream;
    }
    return SentenceMode::SpacedSentence;
}

const char *toggleKeyToString(ToggleKeyMode m) {
    switch (m) {
    case ToggleKeyMode::Shift:
        return "Shift";
    case ToggleKeyMode::CtrlSpace:
        return "CtrlSpace";
    case ToggleKeyMode::None:
        return "None";
    case ToggleKeyMode::Both:
    default:
        return "Both";
    }
}

ToggleKeyMode stringToToggleKey(const std::string &s) {
    if (s == "Shift") {
        return ToggleKeyMode::Shift;
    }
    if (s == "CtrlSpace") {
        return ToggleKeyMode::CtrlSpace;
    }
    if (s == "None") {
        return ToggleKeyMode::None;
    }
    return ToggleKeyMode::Both;
}

void skipWs(const std::string &s, size_t &pos) {
    while (pos < s.size() &&
           std::isspace(static_cast<unsigned char>(s[pos]))) {
        ++pos;
    }
}

bool parseJsonString(const std::string &s, size_t &pos, std::string &out) {
    skipWs(s, pos);
    if (pos >= s.size() || s[pos] != '"') {
        return false;
    }
    ++pos;
    out.clear();
    while (pos < s.size()) {
        char ch = s[pos++];
        if (ch == '"') {
            return true;
        }
        if (ch == '\\' && pos < s.size()) {
            char esc = s[pos++];
            switch (esc) {
            case '"':
            case '\\':
            case '/':
                out.push_back(esc);
                break;
            case 'n':
                out.push_back('\n');
                break;
            case 'r':
                out.push_back('\r');
                break;
            case 't':
                out.push_back('\t');
                break;
            default:
                out.push_back(esc);
                break;
            }
        } else {
            out.push_back(ch);
        }
    }
    return false;
}

void skipUnknownValue(const std::string &s, size_t &pos) {
    skipWs(s, pos);
    if (pos >= s.size()) {
        return;
    }
    if (s[pos] == '"') {
        std::string dummy;
        parseJsonString(s, pos, dummy);
        return;
    }
    int depth = 0;
    while (pos < s.size()) {
        char ch = s[pos];
        if (ch == '{' || ch == '[') {
            ++depth;
        } else if (ch == '}' || ch == ']') {
            if (depth == 0) {
                return;
            }
            --depth;
        } else if (ch == ',' && depth == 0) {
            return;
        }
        ++pos;
    }
}

bool parseJsonBool(const std::string &s, size_t &pos, bool &out) {
    skipWs(s, pos);
    if (s.compare(pos, 4, "true") == 0) {
        out = true;
        pos += 4;
        return true;
    }
    if (s.compare(pos, 5, "false") == 0) {
        out = false;
        pos += 5;
        return true;
    }
    return false;
}

bool parseJsonInt(const std::string &s, size_t &pos, int &out) {
    skipWs(s, pos);
    size_t start = pos;
    if (pos < s.size() && s[pos] == '-') {
        ++pos;
    }
    while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) {
        ++pos;
    }
    if (pos == start || (pos == start + 1 && s[start] == '-')) {
        return false;
    }
    try {
        out = std::stoi(s.substr(start, pos - start));
        return true;
    } catch (const std::exception &) {
        return false;
    }
}

void applyKeyValue(EzWindowsSettings &cfg, const std::string &key,
                   const std::string &s, size_t &pos) {
    skipWs(s, pos);
    bool bVal = false;
    int iVal = 0;
    std::string strVal;

    if (key == "PageSize") {
        if (parseJsonInt(s, pos, iVal)) {
            cfg.core.pageSize = std::clamp(iVal, 3, 10);
        } else {
            skipUnknownValue(s, pos);
        }
    } else if (key == "CommitOnNextCode") {
        if (parseJsonBool(s, pos, bVal)) {
            cfg.core.commitOnNextCode = bVal;
        } else {
            skipUnknownValue(s, pos);
        }
    } else if (key == "LearningMode") {
        if (parseJsonString(s, pos, strVal)) {
            cfg.core.learningMode = stringToLearningMode(strVal);
        } else {
            skipUnknownValue(s, pos);
        }
    } else if (key == "LivePreview") {
        if (parseJsonBool(s, pos, bVal)) {
            cfg.core.livePreview = bVal;
        } else {
            skipUnknownValue(s, pos);
        }
    } else if (key == "ShowNoMatchHint") {
        if (parseJsonBool(s, pos, bVal)) {
            cfg.core.showNoMatchHint = bVal;
        } else {
            skipUnknownValue(s, pos);
        }
    } else if (key == "ContextRanking") {
        if (parseJsonBool(s, pos, bVal)) {
            cfg.core.contextRanking = bVal;
        } else {
            skipUnknownValue(s, pos);
        }
    } else if (key == "AutoPhrase") {
        if (parseJsonBool(s, pos, bVal)) {
            cfg.core.autoPhrase = bVal;
        } else {
            skipUnknownValue(s, pos);
        }
    } else if (key == "AutoPhraseThreshold") {
        if (parseJsonInt(s, pos, iVal)) {
            cfg.core.autoPhraseThreshold = std::clamp(iVal, 2, 5);
        } else {
            skipUnknownValue(s, pos);
        }
    } else if (key == "TempEnglishMode") {
        if (parseJsonBool(s, pos, bVal)) {
            cfg.core.tempEnglishMode = bVal;
        } else {
            skipUnknownValue(s, pos);
        }
    } else if (key == "RadicalHintMode") {
        if (parseJsonString(s, pos, strVal)) {
            cfg.core.radicalHintMode = stringToRadicalHintMode(strVal);
        } else {
            skipUnknownValue(s, pos);
        }
    } else if (key == "SentenceMode") {
        if (parseJsonString(s, pos, strVal)) {
            cfg.core.sentenceMode = stringToSentenceMode(strVal);
        } else {
            skipUnknownValue(s, pos);
        }
    } else if (key == "ToggleKey") {
        if (parseJsonString(s, pos, strVal)) {
            cfg.toggleKey = stringToToggleKey(strVal);
        } else {
            skipUnknownValue(s, pos);
        }
    } else {
        skipUnknownValue(s, pos);
    }
}

void parseSettingsJson(const std::string &json, EzWindowsSettings &out) {
    size_t pos = 0;
    skipWs(json, pos);
    if (pos >= json.size() || json[pos] != '{') {
        return;
    }
    ++pos;

    while (pos < json.size()) {
        skipWs(json, pos);
        if (pos >= json.size() || json[pos] == '}') {
            break;
        }
        if (json[pos] == ',') {
            ++pos;
            continue;
        }
        std::string key;
        if (!parseJsonString(json, pos, key)) {
            break;
        }
        skipWs(json, pos);
        if (pos >= json.size() || json[pos] != ':') {
            break;
        }
        ++pos;
        applyKeyValue(out, key, json, pos);
    }
}

std::string serializeSettingsJson(const EzWindowsSettings &s) {
    auto b = [](bool v) { return v ? "true" : "false"; };
    std::ostringstream os;
    os << "{\n"
       << "  \"PageSize\": " << std::clamp(s.core.pageSize, 3, 10) << ",\n"
       << "  \"CommitOnNextCode\": " << b(s.core.commitOnNextCode) << ",\n"
       << "  \"LearningMode\": \"" << learningModeToString(s.core.learningMode) << "\",\n"
       << "  \"LivePreview\": " << b(s.core.livePreview) << ",\n"
       << "  \"ShowNoMatchHint\": " << b(s.core.showNoMatchHint) << ",\n"
       << "  \"ContextRanking\": " << b(s.core.contextRanking) << ",\n"
       << "  \"AutoPhrase\": " << b(s.core.autoPhrase) << ",\n"
       << "  \"AutoPhraseThreshold\": "
       << std::clamp(s.core.autoPhraseThreshold, 2, 5) << ",\n"
       << "  \"TempEnglishMode\": " << b(s.core.tempEnglishMode) << ",\n"
       << "  \"RadicalHintMode\": \""
       << radicalHintModeToString(s.core.radicalHintMode) << "\",\n"
       << "  \"SentenceMode\": \""
       << sentenceModeToString(s.core.sentenceMode) << "\",\n"
       << "  \"ToggleKey\": \"" << toggleKeyToString(s.toggleKey) << "\"\n"
       << "}\n";
    return os.str();
}

} // namespace

bool loadSettings(const std::string &utf8Path, EzWindowsSettings &out,
                  FILETIME *outMtime) {
    out = EzWindowsSettings{};
    if (utf8Path.empty()) {
        if (outMtime != nullptr) {
            *outMtime = {};
        }
        return false;
    }

    const std::wstring widePath = utf8ToWide(utf8Path);
    FILETIME mtime{};
    if (!getFileMtime(widePath, mtime)) {
        if (outMtime != nullptr) {
            *outMtime = {};
        }
        return true; // missing file cleanly uses defaults
    }

    std::ifstream in(toPath(utf8Path), std::ios::binary);
    if (!in.is_open()) {
        if (outMtime != nullptr) {
            *outMtime = {};
        }
        return false;
    }

    std::ostringstream ss;
    ss << in.rdbuf();
    parseSettingsJson(ss.str(), out);
    if (outMtime != nullptr) {
        *outMtime = mtime;
    }
    return true;
}

bool saveSettings(const std::string &utf8Path,
                  const EzWindowsSettings &settings, FILETIME *outMtime) {
    if (utf8Path.empty()) {
        return false;
    }

    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path targetPath = toPath(utf8Path);
    if (targetPath.has_parent_path()) {
        fs::create_directories(targetPath.parent_path(), ec);
        if (ec) {
            return false;
        }
    }

    const std::string tmpUtf8 =
        utf8Path + ".tmp." + std::to_string(GetCurrentProcessId());
    const std::wstring tmpW = utf8ToWide(tmpUtf8);
    const std::wstring targetW = utf8ToWide(utf8Path);
    const std::string content = serializeSettingsJson(settings);

    {
        std::ofstream out(toPath(tmpUtf8), std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            return false;
        }
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
        out.flush();
        if (!out.good()) {
            out.close();
            DeleteFileW(tmpW.c_str());
            return false;
        }
    }

    if (!MoveFileExW(tmpW.c_str(), targetW.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmpW.c_str());
        return false;
    }

    if (outMtime != nullptr) {
        getFileMtime(targetW, *outMtime);
    }
    return true;
}

bool reloadSettingsIfChanged(const std::string &utf8Path, FILETIME &inOutMtime,
                             EzWindowsSettings &inOutSettings) {
    if (utf8Path.empty()) {
        return false;
    }
    FILETIME diskMtime{};
    const bool exists = getFileMtime(utf8ToWide(utf8Path), diskMtime);
    if (!exists) {
        return false;
    }
    if (CompareFileTime(&diskMtime, &inOutMtime) == 0) {
        return false;
    }
    EzWindowsSettings loaded;
    if (!loadSettings(utf8Path, loaded, &inOutMtime)) {
        return false;
    }
    inOutSettings = loaded;
    return true;
}

} // namespace ez75::tsf
