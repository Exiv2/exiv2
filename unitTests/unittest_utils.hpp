// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef UNITTEST_UTILS_HPP_
#define UNITTEST_UTILS_HPP_

#include <exiv2/error.hpp>
#include <exiv2/image.hpp>

#include <string>

constexpr size_t MAX_RECURSION_DEPTH = 500;

Exiv2::ImageCtorParams defaultImageCtorParams(bool create);
Exiv2::DecodeParams defaultDecodeParams();

//! Collects the warnings and errors the library logs while it is in scope,
//! prefixed like LogMsg::defaultHandler prints them
class LogCapture {
 public:
  LogCapture();
  ~LogCapture();
  LogCapture(const LogCapture&) = delete;
  LogCapture& operator=(const LogCapture&) = delete;

  //! What has been logged so far
  [[nodiscard]] const std::string& text() const;

 private:
  Exiv2::LogMsg::Handler oldHandler_;
  Exiv2::LogMsg::Level oldLevel_;
};

#endif  // #ifndef UNITTEST_UTILS_HPP_
