// SPDX-License-Identifier: GPL-2.0-or-later

#include <exiv2/basicio.hpp>
#include <exiv2/image.hpp>
#include <exiv2/jpgimage.hpp>

#include <gtest/gtest.h>

#include <sstream>

using namespace Exiv2;

// The EXV header starts with 0xff01 (TEM), a JPEG marker without a length
// (ITU T.81 B.1.1.3). printStructure() used to read the "Ex" of "Exiv2" as
// a segment length and fail on every .exv file.
TEST(ExvImage, printStructureSkipsTheHeader) {
  auto image = ImageFactory::open(TESTDATA_PATH "/glider.exv");
  std::ostringstream out;
  ASSERT_NO_THROW(image->printStructure(out, kpsBasic));
  const auto s = out.str();
  EXPECT_NE(s.find("       0 | 0xff01      \n"), std::string::npos) << s;
  EXPECT_NE(s.find("       7 | 0xffe1 APP1  |    6580 | Exif"), std::string::npos) << s;
  EXPECT_NE(s.find("    6589 | 0xffed APP13 |      66 | Photoshop 3.0"), std::string::npos) << s;
  EXPECT_NE(s.find("    6657 | 0xffd9 EOI"), std::string::npos) << s;
}

TEST(ExvImage, printStructureOfANewImage) {
  auto image = ImageFactory::create(ImageType::exv, std::make_unique<MemIo>());
  std::ostringstream out;
  ASSERT_NO_THROW(image->printStructure(out, kpsBasic));
  EXPECT_NE(out.str().find("       7 | 0xffd9 EOI"), std::string::npos) << out.str();
}

// https://github.com/Exiv2/exiv2/issues/1805: exiv2 -pR is only available in
// Debug builds, so this also runs the recursive print in Release builds
TEST(ExvImage, printStructureRecursive) {
  auto image = ImageFactory::open(TESTDATA_PATH "/exiv2-SonyDSC-HX60V.exv");
  std::ostringstream out;
  ASSERT_NO_THROW(image->printStructure(out, kpsRecursive));
  EXPECT_NE(out.str().find("STRUCTURE OF TIFF FILE"), std::string::npos);
}
