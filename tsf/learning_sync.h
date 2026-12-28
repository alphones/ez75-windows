#ifndef EZTSF_LEARNING_SYNC_H
#define EZTSF_LEARNING_SYNC_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "ezlearning.h"

#include <string>

namespace ez75::tsf {

bool syncLoadLearning(const std::string &utf8Path,
                      ez75::EzLearningStore &store, FILETIME &outMtime);

bool syncSaveLearning(const std::string &utf8Path,
                      ez75::EzLearningStore &store, FILETIME &inOutMtime);

bool grantAppContainerUserDataAcl(const std::wstring &dirPath);

} // namespace ez75::tsf

#endif
