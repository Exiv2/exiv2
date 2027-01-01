// SPDX-License-Identifier: GPL-2.0-or-later

#include "crwimage_int.hpp"
#include "error.hpp"

#include <gtest/gtest.h>

using namespace Exiv2;

TEST(ACiffHeader, readsInlineValueRelativeToNestedDirectory) {
  // The root follows a 16-byte child with an inline Canon entry.
  const byte data[] = {
      'I', 'I', 14, 0, 0, 0, 'H', 'E', 'A', 'P',  'C',  'C', 'D', 'R', 1, 0, 0x0a, 0x48, 'C', 'a', 'n', 'o', 'n',
      0,   0,   0,  0, 0, 0, 0,   1,   0,   0x0a, 0x30, 16,  0,   0,   0, 0, 0,    0,    0,   16,  0,   0,   0,
  };
  Internal::CiffHeader header;
  header.read(data, sizeof(data));
  const auto* entry = header.findComponent(0x080a, 0x300a);
  ASSERT_NE(nullptr, entry);
  EXPECT_EQ(8U, entry->size());
  EXPECT_EQ(data + 18, entry->pData());
}

TEST(ACiffHeader, rejectsEmptyRootAndChildDirectories) {
  const byte data[] = {
      'I', 'I',  14,   0, 0, 0, 'H', 'E', 'A', 'P', 'C', 'C', 'D', 'R', 1,
      0,   0x0a, 0x30, 0, 0, 0, 0,   0,   0,   0,   0,   0,   0,   0,   0,
  };
  // The header alone has an empty root. The full buffer has an empty child.
  for (const size_t size : {size_t{14}, sizeof(data)}) {
    Internal::CiffHeader header;
    try {
      header.read(data, size);
      FAIL() << "Expected an empty directory to be rejected";
    } catch (const Error& e) {
      EXPECT_EQ(ErrorCode::kerCorruptedMetadata, e.code());
    }
  }
}
