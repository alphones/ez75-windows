#ifndef EZRADICAL_H
#define EZRADICAL_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace ez75 {

const char *radicalForCode(char c);
std::string codeToRadicals(std::string_view code);

const char *zhuyinForKey(char c);
std::string codeToZhuyin(std::string_view code);

bool isTempEnglishTrigger(uint32_t chr);
bool isTempEnglishChar(uint32_t chr);

std::string utf8CharAt(std::string_view text, size_t index0Based);
std::vector<std::string> phraseSlicePrefixes(std::string_view code,
                                             size_t &outPos1Based);

std::string formatRadicalHint(
    std::string_view word,
    const std::function<std::string(const std::string &singleChar)>
        &lookupCharCode,
    size_t maxChars = 4);

} // namespace ez75

#endif
