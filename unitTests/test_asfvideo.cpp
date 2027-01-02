// SPDX-License-Identifier: GPL-2.0-or-later

#include <gtest/gtest.h>

#include <exiv2/asfvideo.hpp>
#include <exiv2/basicio.hpp>
#include "unittest_utils.hpp"

using namespace Exiv2;

TEST(AsfVideo, canBeOpenedWithEmptyMemIo) {
  auto memIo = std::make_unique<MemIo>();
  ASSERT_NO_THROW(AsfVideo asf(std::move(memIo), defaultImageCtorParams(false)));
}

TEST(AsfVideo, mimeTypeIsAsf) {
  auto memIo = std::make_unique<MemIo>();
  AsfVideo asf(std::move(memIo), defaultImageCtorParams(false));

  ASSERT_EQ("video/asf", asf.mimeType());
}

TEST(AsfVideo, isAsfTypewithEmptyDataReturnsFalse) {
  MemIo memIo;
  ASSERT_FALSE(isAsfType(memIo, false));
}

TEST(AsfVideo, emptyThrowError) {
  auto memIo = std::make_unique<MemIo>();
  AsfVideo asf(std::move(memIo), defaultImageCtorParams(false));
  ASSERT_THROW(asf.readMetadata(), Exiv2::Error);
}

TEST(AsfVideo, writeMetadataIsNotImplemented) {
  auto memIo = std::make_unique<MemIo>();
  AsfVideo asf(std::move(memIo), defaultImageCtorParams(false));

  try {
    asf.writeMetadata();
    FAIL();
  } catch (const Exiv2::Error& e) {
    ASSERT_EQ(ErrorCode::kerWritingImageFormatUnsupported, e.code());
    ASSERT_STREQ("Writing to ASF images is not supported", e.what());
  }
}

TEST(AsfVideo, printStructurePrintsNothingAndthrowError) {
  auto memIo = std::make_unique<MemIo>();
  AsfVideo asf(std::move(memIo), defaultImageCtorParams(false));

  std::ostringstream stream;

  ASSERT_THROW(asf.printStructure(stream, Exiv2::kpsNone, 1), Exiv2::Error);

  ASSERT_TRUE(stream.str().empty());
}

TEST(AsfVideo, readMetadata) {
  auto memIo = std::make_unique<MemIo>();
  AsfVideo asf(std::move(memIo), defaultImageCtorParams(false));
  XmpData xmpData;
  xmpData["Xmp.video.TotalStream"] = 1000;
  xmpData["Xmp.video.TimecodeScale"] = 10001;
  xmpData["Xmp.video.AspectRatio"] = "4:3";
  ASSERT_NO_THROW(asf.setXmpData(xmpData));
  auto data = asf.xmpData();
  ASSERT_FALSE(data.empty());
  ASSERT_EQ(xmpData["Xmp.video.TotalStream"].count(), 4u);
}
