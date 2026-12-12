// SPDX-License-Identifier: GPL-2.0-or-later

#include "unittest_utils.hpp"

Exiv2::ImageCtorParams defaultImageCtorParams(bool create) {
  return Exiv2::ImageCtorParams(create, true, Exiv2::RecursionLimit(MAX_RECURSION_DEPTH));
}

Exiv2::DecodeParams defaultDecodeParams() {
  return Exiv2::DecodeParams(Exiv2::RecursionLimit(MAX_RECURSION_DEPTH));
}

namespace {
// LogMsg takes a plain function, so the text has to live outside the object
std::string logged;

void collectLog(int level, const char* msg) {
  switch (static_cast<Exiv2::LogMsg::Level>(level)) {
    case Exiv2::LogMsg::warn:
      logged += "Warning: ";
      break;
    case Exiv2::LogMsg::error:
      logged += "Error: ";
      break;
    default:
      break;
  }
  logged += msg;
}
}  // namespace

LogCapture::LogCapture() : oldHandler_(Exiv2::LogMsg::handler()), oldLevel_(Exiv2::LogMsg::level()) {
  logged.clear();
  Exiv2::LogMsg::setHandler(collectLog);
  Exiv2::LogMsg::setLevel(Exiv2::LogMsg::warn);
}

LogCapture::~LogCapture() {
  Exiv2::LogMsg::setHandler(oldHandler_);
  Exiv2::LogMsg::setLevel(oldLevel_);
}

const std::string& LogCapture::text() const {
  return logged;
}
