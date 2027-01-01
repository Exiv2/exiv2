// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef EXIV2_FSPATH_INT_HPP
#define EXIV2_FSPATH_INT_HPP

#include "config.h"

#ifdef EXV_ENABLE_FILESYSTEM
#include "error.hpp"

#include <filesystem>
#include <string>

namespace Exiv2::Internal {
//! Convert a path from the API to fs::path. Narrow paths are UTF-8 on Windows, not in the ANSI code page.
inline std::filesystem::path toFsPath(const std::string& path) {
#ifdef _WIN32
  try {
    return std::u8string(path.begin(), path.end());
  } catch (const std::exception&) {
    throw Error(ErrorCode::kerCallFailed, path, "path is not valid UTF-8", "fs::path");
  }
#else
  return path;
#endif
}

//! Inverse of toFsPath()
inline std::string fromFsPath(const std::filesystem::path& path) {
#ifdef _WIN32
  try {
    const auto s = path.u8string();
    return {s.begin(), s.end()};
  } catch (const std::exception&) {
    throw Error(ErrorCode::kerCallFailed, "path", "path is not valid UTF-16", "fs::path::u8string");
  }
#else
  return path.string();
#endif
}
}  // namespace Exiv2::Internal
#endif

#endif  // EXIV2_FSPATH_INT_HPP
