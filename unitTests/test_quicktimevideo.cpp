// SPDX-License-Identifier: GPL-2.0-or-later

#include <gtest/gtest.h>

#include <exiv2/basicio.hpp>
#include <exiv2/quicktimevideo.hpp>
#include "unittest_utils.hpp"

using namespace Exiv2;

TEST(QuickTimeVideo, writeMetadataIsNotImplemented) {
  auto memIo = std::make_unique<MemIo>();
  QuickTimeVideo qt(std::move(memIo), defaultImageCtorParams(false));

  try {
    qt.writeMetadata();
    FAIL();
  } catch (const Exiv2::Error& e) {
    ASSERT_EQ(ErrorCode::kerWritingImageFormatUnsupported, e.code());
    ASSERT_STREQ("Writing to QuickTime images is not supported", e.what());
  }
}
