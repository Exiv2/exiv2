// SPDX-License-Identifier: GPL-2.0-or-later

#include <gtest/gtest.h>

#include <exiv2/basicio.hpp>
#include <exiv2/matroskavideo.hpp>
#include "unittest_utils.hpp"

using namespace Exiv2;

TEST(MatroskaVideo, canBeOpenedWithEmptyMemIo) {
  auto memIo = std::make_unique<MemIo>();
  ASSERT_NO_THROW(MatroskaVideo mkv(std::move(memIo), defaultImageCtorParams(false)));
}

TEST(MatroskaVideo, mimeTypeIsMkv) {
  auto memIo = std::make_unique<MemIo>();
  MatroskaVideo mkv(std::move(memIo), defaultImageCtorParams(false));

  ASSERT_EQ("video/matroska", mkv.mimeType());
}

TEST(MatroskaVideo, isMkvTypewithEmptyDataReturnsFalse) {
  MemIo memIo;
  ASSERT_FALSE(isMkvType(memIo, false));
}

TEST(MatroskaVideo, emptyThrowError) {
  auto memIo = std::make_unique<MemIo>();
  MatroskaVideo mkv(std::move(memIo), defaultImageCtorParams(false));
  ASSERT_THROW(mkv.readMetadata(), Exiv2::Error);
}

TEST(MatroskaVideo, writeMetadataIsNotImplemented) {
  auto memIo = std::make_unique<MemIo>();
  MatroskaVideo mkv(std::move(memIo), defaultImageCtorParams(false));

  try {
    mkv.writeMetadata();
    FAIL();
  } catch (const Exiv2::Error& e) {
    ASSERT_EQ(ErrorCode::kerWritingImageFormatUnsupported, e.code());
    ASSERT_STREQ("Writing to Matroska images is not supported", e.what());
  }
}

TEST(MatroskaVideo, printStructurePrintsNothingAndthrowError) {
  auto memIo = std::make_unique<MemIo>();
  MatroskaVideo mkv(std::move(memIo), defaultImageCtorParams(false));

  std::ostringstream stream;

  ASSERT_THROW(mkv.printStructure(stream, Exiv2::kpsNone, 1), Exiv2::Error);

  ASSERT_TRUE(stream.str().empty());
}

TEST(MatroskaVideo, readMetadata) {
  auto memIo = std::make_unique<MemIo>();
  MatroskaVideo mkv(std::move(memIo), defaultImageCtorParams(false));
  XmpData xmpData;
  xmpData["Xmp.video.TotalStream"] = 1000;
  xmpData["Xmp.video.TimecodeScale"] = 10001;
  xmpData["Xmp.video.AspectRatio"] = "4:3";
  ASSERT_NO_THROW(mkv.setXmpData(xmpData));
  auto data = mkv.xmpData();
  ASSERT_FALSE(data.empty());
  ASSERT_EQ(xmpData["Xmp.video.TotalStream"].count(), 4u);
}
