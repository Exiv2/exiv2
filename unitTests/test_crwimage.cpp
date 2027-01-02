// SPDX-License-Identifier: GPL-2.0-or-later

#include <gtest/gtest.h>

#include <cstdint>
#include <exiv2/error.hpp>
#include <exiv2/image.hpp>
#include <vector>

using namespace Exiv2;

namespace {
// Build a CRW file whose CIFF directories are nested `depth` levels deep.
// Each level occupies the last 16 bytes of its directory region:
// entry count (2 bytes), one directory entry (10 bytes) pointing at the
// region before it, and the offset of the entry table (4 bytes).
std::vector<byte> makeNestedCrw(uint32_t depth) {
  const uint32_t heapSize = 4 + depth * 16;
  std::vector<byte> heap(heapSize, 0);
  auto put16 = [&heap](size_t pos, uint16_t value) {
    heap[pos] = static_cast<byte>(value & 0xff);
    heap[pos + 1] = static_cast<byte>(value >> 8);
  };
  auto put32 = [&heap](size_t pos, uint32_t value) {
    for (int i = 0; i < 4; ++i) {
      heap[pos + i] = static_cast<byte>((value >> (8 * i)) & 0xff);
    }
  };
  for (uint32_t level = 0; level < depth; ++level) {
    const uint32_t entryTable = heapSize - (level + 1) * 16;
    put16(entryTable, 1);                // one entry
    put16(entryTable + 2, 0x2800);       // directory tag, value data
    put32(entryTable + 4, entryTable);   // sub-directory size
    put32(entryTable + 8, 0);            // sub-directory offset
    put32(entryTable + 12, entryTable);  // offset of the entry table
  }

  std::vector<byte> file = {'I', 'I', 26, 0, 0, 0, 'H', 'E', 'A', 'P', 'C', 'C', 'D',
                            'R', 1,   0,  2, 0, 0, 0,   0,   0,   0,   0,   0,   0};
  file.insert(file.end(), heap.begin(), heap.end());
  return file;
}
}  // namespace

TEST(CrwImage, shallowNestedDirectoriesAreAccepted) {
  const auto data = makeNestedCrw(10);
  auto image = ImageFactory::open(data.data(), data.size());
  ASSERT_NE(image, nullptr);
  ASSERT_NO_THROW(image->readMetadata());
}

TEST(CrwImage, deeplyNestedDirectoriesThrowInsteadOfOverflowingTheStack) {
  // 2000 levels is above the default recursion limit (1000) but far
  // below the depth that would exhaust the stack without a limit.
  const auto data = makeNestedCrw(2000);
  auto image = ImageFactory::open(data.data(), data.size());
  ASSERT_NE(image, nullptr);
  try {
    image->readMetadata();
    FAIL() << "expected Exiv2::Error";
  } catch (const Error& e) {
    ASSERT_EQ(ErrorCode::kerMaxRecursionDepth, e.code());
  }
}
