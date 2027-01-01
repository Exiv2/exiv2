// SPDX-License-Identifier: GPL-2.0-or-later

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <exiv2/basicio.hpp>
#include <exiv2/pgfimage.hpp>
#include <string>
#include <vector>
#include "unittest_utils.hpp"

using namespace Exiv2;

TEST(PgfImage, writeMetadataDropsOldUserData) {
  // PGF layout: signature (3) + magic (1) + headerSize (4, little-endian) +
  // header structure (16) + user data (embedded metadata image) + image data.
  // headerSize covers the header structure and the user data.
  const std::string oldUserData = "OLD-USER-DATA-THAT-MUST-BE-REPLACED";
  const std::string imageData = "PGF-IMAGE-DATA";
  const uint32_t headerSize = 16 + static_cast<uint32_t>(oldUserData.size());

  std::vector<byte> data = {'P', 'G', 'F', '6',
                            static_cast<byte>(headerSize & 0xff),
                            static_cast<byte>((headerSize >> 8) & 0xff),
                            static_cast<byte>((headerSize >> 16) & 0xff),
                            static_cast<byte>((headerSize >> 24) & 0xff),
                            // header structure: width=1, height=1, byte 12 != 2 (not indexed colour)
                            0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00,
                            0x00, 0x00, 0x18, 0x03, 0x03, 0x00, 0x00, 0x00};
  data.insert(data.end(), oldUserData.begin(), oldUserData.end());
  data.insert(data.end(), imageData.begin(), imageData.end());

  auto memIo = std::make_unique<MemIo>(data.data(), data.size());
  PgfImage pgf(std::move(memIo), defaultImageCtorParams(false));
  ASSERT_NO_THROW(pgf.writeMetadata());

  BasicIo& io = pgf.io();
  ASSERT_EQ(0, io.open());
  ASSERT_EQ(0, io.seek(0, BasicIo::beg));
  DataBuf buf = io.read(io.size());
  const std::string out(reinterpret_cast<const char*>(buf.c_data()), buf.size());

  // The old user data must not be retained anywhere in the output.
  ASSERT_EQ(std::string::npos, out.find(oldUserData));
  // The image data must start immediately after the declared header.
  ASSERT_GE(out.size(), 8u);
  const auto* p = reinterpret_cast<const unsigned char*>(out.data());
  const uint32_t newHeaderSize = p[4] | (p[5] << 8) | (p[6] << 16) | (static_cast<uint32_t>(p[7]) << 24);
  ASSERT_EQ(imageData, out.substr(8 + newHeaderSize));
}
