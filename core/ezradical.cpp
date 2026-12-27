#include "ezradical.h"

namespace ez75 {

namespace {

bool decodeNextUtf8(std::string_view text, size_t &pos, uint32_t &cp,
                    size_t &charLen) {
    if (pos >= text.size()) {
        return false;
    }
    unsigned char b0 = static_cast<unsigned char>(text[pos]);
    if (b0 < 0x80) {
        cp = b0;
        charLen = 1;
        return true;
    }
    if ((b0 & 0xE0) == 0xC0 && pos + 1 < text.size()) {
        unsigned char b1 = static_cast<unsigned char>(text[pos + 1]);
        if ((b1 & 0xC0) != 0x80) {
            return false;
        }
        cp = ((b0 & 0x1F) << 6) | (b1 & 0x3F);
        if (cp < 0x80) {
            return false;
        }
        charLen = 2;
        return true;
    }
    if ((b0 & 0xF0) == 0xE0 && pos + 2 < text.size()) {
        unsigned char b1 = static_cast<unsigned char>(text[pos + 1]);
        unsigned char b2 = static_cast<unsigned char>(text[pos + 2]);
        if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80) {
            return false;
        }
        cp = ((b0 & 0x0F) << 12) | ((b1 & 0x3F) << 6) | (b2 & 0x3F);
        if (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF)) {
            return false;
        }
        charLen = 3;
        return true;
    }
    if ((b0 & 0xF8) == 0xF0 && pos + 3 < text.size()) {
        unsigned char b1 = static_cast<unsigned char>(text[pos + 1]);
        unsigned char b2 = static_cast<unsigned char>(text[pos + 2]);
        unsigned char b3 = static_cast<unsigned char>(text[pos + 3]);
        if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80 ||
            (b3 & 0xC0) != 0x80) {
            return false;
        }
        cp = ((b0 & 0x07) << 18) | ((b1 & 0x3F) << 12) | ((b2 & 0x3F) << 6) |
             (b3 & 0x3F);
        if (cp < 0x10000 || cp > 0x10FFFF) {
            return false;
        }
        charLen = 4;
        return true;
    }
    return false;
}

bool isCJKCodepoint(uint32_t cp) {
    return (cp >= 0x4E00 && cp <= 0x9FFF) || (cp >= 0x3400 && cp <= 0x4DBF);
}

} // namespace

const char *radicalForCode(char c) {
    switch (c) {
    case '\\': return "的";
    case ',':  return "／";
    case '-':  return "ㄦ";
    case '.':  return "＼";
    case '/':  return "ㄥ";
    case '0':  return "鳥";
    case '1':  return "│";
    case '2':  return "車";
    case '3':  return "糸";
    case '4':  return "言";
    case '5':  return "貝";
    case '6':  return "雨";
    case '7':  return "ㄇ";
    case '8':  return "八";
    case '9':  return "耳";
    case 'a':  return "日";
    case 'b':  return "月";
    case 'c':  return "金";
    case 'd':  return "木";
    case 'e':  return "水";
    case 'f':  return "火";
    case 'g':  return "土";
    case 'h':  return "竹";
    case 'i':  return "戈";
    case 'j':  return "十";
    case 'k':  return "大";
    case 'l':  return "中";
    case 'm':  return "一";
    case 'n':  return "弓";
    case 'o':  return "人";
    case 'p':  return "心";
    case 'q':  return "手";
    case 'r':  return "口";
    case 's':  return "尸";
    case 't':  return "廾";
    case 'u':  return "山";
    case 'v':  return "女";
    case 'w':  return "田";
    case 'x':  return "又";
    case 'y':  return "、";
    case 'z':  return "Ｚ";
    case '[':  return "匚";
    case '`':  return "ㄏ";
    case ']':  return "】";
    case '=':  return "母";
    case ';':  return "寸";
    case '\'': return "Ｌ";
    case '!':  return "！";
    case '#':  return "＃";
    case '?':  return "？";
    case '$':  return "＄";
    case '*':  return "＊";
    case '^':  return "︿";
    case '(':  return "（";
    case ')':  return "）";
    case '+':  return "＋";
    case '{':  return "【";
    case '}':  return "】";
    case ':':  return "：";
    case '<':  return "＜";
    case '>':  return "＞";
    case '@':  return "＠";
    case '%':  return "％";
    case '&':  return "＆";
    case '_':  return "＿";
    case '"':  return "”";
    case '~':  return "～";
    default:   return nullptr;
    }
}

std::string codeToRadicals(std::string_view code) {
    std::string result;
    for (char c : code) {
        const char *r = radicalForCode(c);
        if (r) {
            result += r;
        }
    }
    return result;
}

const char *zhuyinForKey(char c) {
    switch (c) {
    case '1': return "ㄅ";
    case 'q': return "ㄆ";
    case 'a': return "ㄇ";
    case 'z': return "ㄈ";
    case '2': return "ㄉ";
    case 'w': return "ㄊ";
    case 's': return "ㄋ";
    case 'x': return "ㄌ";
    case 'e': return "ㄍ";
    case 'd': return "ㄎ";
    case 'c': return "ㄏ";
    case 'r': return "ㄐ";
    case 'f': return "ㄑ";
    case 'v': return "ㄒ";
    case '5': return "ㄓ";
    case 't': return "ㄔ";
    case 'g': return "ㄕ";
    case 'b': return "ㄖ";
    case 'y': return "ㄗ";
    case 'h': return "ㄘ";
    case 'n': return "ㄙ";
    case 'u': return "ㄧ";
    case 'j': return "ㄨ";
    case 'm': return "ㄩ";
    case '8': return "ㄚ";
    case 'i': return "ㄛ";
    case 'k': return "ㄜ";
    case ',': return "ㄝ";
    case '9': return "ㄞ";
    case 'o': return "ㄟ";
    case 'l': return "ㄠ";
    case '.': return "ㄡ";
    case '0': return "ㄢ";
    case 'p': return "ㄣ";
    case ';': return "ㄤ";
    case '/': return "ㄥ";
    case '-': return "ㄦ";
    case '6': return "ˊ";
    case '3': return "ˇ";
    case '4': return "ˋ";
    case '7': return "˙";
    default:  return nullptr;
    }
}

std::string codeToZhuyin(std::string_view code) {
    std::string result = "詞音：";
    size_t start = (!code.empty() && code[0] == '\\') ? 1 : 0;
    for (size_t i = start; i < code.size(); ++i) {
        const char *z = zhuyinForKey(code[i]);
        if (z) {
            result += z;
        } else {
            result.push_back(code[i]);
        }
    }
    return result;
}

bool isTempEnglishTrigger(uint32_t chr) {
    return chr >= 'A' && chr <= 'Z';
}

bool isTempEnglishChar(uint32_t chr) {
    return chr >= 0x21 && chr <= 0x7E;
}

std::string utf8CharAt(std::string_view text, size_t index0Based) {
    size_t pos = 0;
    size_t cur = 0;
    uint32_t cp = 0;
    size_t charLen = 0;
    while (pos < text.size()) {
        if (!decodeNextUtf8(text, pos, cp, charLen)) {
            return {};
        }
        if (cur == index0Based) {
            return std::string(text.substr(pos, charLen));
        }
        pos += charLen;
        ++cur;
    }
    return {};
}

std::vector<std::string> phraseSlicePrefixes(std::string_view code,
                                             size_t &outPos1Based) {
    outPos1Based = 0;
    if (code.size() < 4) {
        return {};
    }
    char last = code.back();
    if (last < '1' || last > '9') {
        return {};
    }
    outPos1Based = static_cast<size_t>(last - '0');
    std::vector<std::string> prefixes;
    prefixes.reserve(2);
    prefixes.emplace_back(code.substr(0, code.size() - 1));
    if (code.size() >= 5) {
        char prev = code[code.size() - 2];
        if ((code[0] == '\\' && prev == '\\') ||
            (code[0] != '\\' && prev == '`')) {
            prefixes.emplace_back(code.substr(0, code.size() - 2));
        }
    }
    return prefixes;
}

std::string formatRadicalHint(
    std::string_view word,
    const std::function<std::string(const std::string &singleChar)>
        &lookupCharCode,
    size_t maxChars) {
    if (word.empty() || !lookupCharCode || maxChars == 0) {
        return {};
    }

    std::vector<std::pair<std::string, std::string>> pairs;
    size_t pos = 0;
    uint32_t cp = 0;
    size_t charLen = 0;

    while (pos < word.size() && pairs.size() < maxChars) {
        if (!decodeNextUtf8(word, pos, cp, charLen)) {
            break;
        }
        std::string ch(word.substr(pos, charLen));
        pos += charLen;
        if (!isCJKCodepoint(cp)) {
            continue;
        }

        std::string code = lookupCharCode(ch);
        if (code.empty() || code[0] == '\\') {
            continue;
        }

        pairs.emplace_back(std::move(ch), std::move(code));
    }

    if (pairs.empty()) {
        return {};
    }
    if (pairs.size() == 1) {
        std::string radicals = codeToRadicals(pairs[0].second);
        if (!radicals.empty()) {
            return radicals + " " + pairs[0].second;
        }
        return pairs[0].second;
    }

    std::string hint;
    for (size_t i = 0; i < pairs.size(); ++i) {
        if (i > 0) {
            hint.push_back(' ');
        }
        hint += pairs[i].first;
        hint += pairs[i].second;
    }
    return hint;
}

} // namespace ez75
