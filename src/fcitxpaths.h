// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include <filesystem>
#include <string>
#if __has_include(<fcitx-utils/standardpaths.h>)
#include <fcitx-utils/standardpaths.h>
namespace fcitx::mixedpaths {
inline std::filesystem::path configHome() { return StandardPaths::global().userDirectory(StandardPathsType::Config); }
inline std::filesystem::path dataHome() { return StandardPaths::global().userDirectory(StandardPathsType::Data); }
inline std::filesystem::path locateData(const std::string &file) { return StandardPaths::global().locate(StandardPathsType::Data, file); }
}
#else
#include <fcitx-utils/standardpath.h>
namespace fcitx::mixedpaths {
inline std::filesystem::path configHome() { return StandardPath::global().userDirectory(StandardPath::Type::Config); }
inline std::filesystem::path dataHome() { return StandardPath::global().userDirectory(StandardPath::Type::Data); }
inline std::filesystem::path locateData(const std::string &file) { return StandardPath::global().locate(StandardPath::Type::Data, file); }
}
#endif
