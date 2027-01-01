// SPDX-License-Identifier: GPL-2.0-or-later

#include <gtest/gtest.h>
#include "basicio.hpp"
#include "error.hpp"
#include "exif.hpp"
#include "futils.hpp"
#include "image.hpp"
#include "preview.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace fs = std::filesystem;
using namespace Exiv2;

namespace {
constexpr auto imagePath = TESTDATA_PATH "/DSC_3079.jpg";
constexpr auto nonExistingImagePath = TESTDATA_PATH "/nonExisting.jpg";
}  // namespace

TEST(AFileIO, canBeInstantiatedWithFilePath) {
  ASSERT_NO_THROW(FileIo file(imagePath));
}

TEST(AFileIO, canBeOpenInReadBinaryMode) {
  FileIo file(imagePath);
  ASSERT_EQ(0, file.open());
}

TEST(AFileIO, isOpenDoItsJob) {
  FileIo file(imagePath);
  ASSERT_FALSE(file.isopen());
  ASSERT_EQ(0, file.open());
  ASSERT_TRUE(file.isopen());
}

TEST(AFileIO, failsToOpenANonExistingFile) {
  FileIo file(nonExistingImagePath);
  ASSERT_FALSE(file.isopen());
  ASSERT_EQ(1, file.open());
  ASSERT_FALSE(file.isopen());
}

TEST(AFileIO, canChangeItsPathWithSetPath) {
  FileIo file(nonExistingImagePath);
  ASSERT_EQ(nonExistingImagePath, file.path());
  file.setPath(imagePath);
  ASSERT_EQ(imagePath, file.path());
}

TEST(AFileIO, returnsFileSizeIfItsOpened) {
  FileIo file(imagePath);
  file.open();
  ASSERT_EQ(118685UL, file.size());
}

TEST(AFileIO, returnsFileSizeEvenWhenFileItIsNotOpened) {
  FileIo file(imagePath);
  ASSERT_EQ(118685UL, file.size());
}

TEST(AFileIO, isOpenedAtPosition0) {
  FileIo file(imagePath);
  file.open();
  ASSERT_EQ(0u, file.tell());
}

TEST(AFileIO, canSeekToExistingPositions) {
  FileIo file(imagePath);
  file.open();

  ASSERT_EQ(0, file.seek(100, BasicIo::beg));
  ASSERT_EQ(0, file.seek(-50, BasicIo::cur));
  ASSERT_EQ(0, file.seek(-50, BasicIo::end));

  ASSERT_FALSE(file.error());
  ASSERT_FALSE(file.eof());
}

TEST(AFileIO, canSeekBeyondEOF) {
  FileIo file(imagePath);
  file.open();

  // POSIX allows seeking beyond the existing end of file.
  ASSERT_EQ(0, file.seek(200000, BasicIo::beg));
  ASSERT_FALSE(file.error());
  ASSERT_FALSE(file.eof());
}

TEST(AFileIO, mappedRegionStaysReadableWhileTheFileIsWritten) {
#ifdef _WIN32
  // write() reopens the file with _wfopen_s, which opens files without
  // sharing, while mmap() holds a duplicate of the read handle. Exiv2 itself
  // only writes to a mapped file after mmap(true).
  GTEST_SKIP() << "FileIo can't reopen a read-only mapped file for writing on Windows";
#endif
  const auto path = fs::path(::testing::TempDir()) / "mmap-test.jpg";
  fs::copy_file(imagePath, path, fs::copy_options::overwrite_existing);
  {
    FileIo file(path.string());
    ASSERT_EQ(0, file.open("rb"));
    const byte* pData = file.mmap();
    ASSERT_NE(nullptr, pData);
    Blob buf(pData, pData + file.size());

    // Switches the file to write mode while it is mapped
    ASSERT_EQ(buf.size(), file.write(buf.data(), buf.size()));

    EXPECT_TRUE(std::equal(buf.begin(), buf.end(), pData));
    file.close();
  }
  fs::remove(path);
}

TEST(AFileIO, transferReplacesAnExistingFile) {
  const auto dir = fs::temp_directory_path();
  for (const fs::path name : {u8"exiv2_transfer_Reagan", u8"exiv2_transfer_Реган"}) {
    const fs::path target = dir / fs::path(name).concat(".dat");
    const fs::path source = dir / fs::path(name).concat(".tmp");
    std::ofstream(target, std::ios::binary) << "old contents";
    std::ofstream(source, std::ios::binary) << "new";

    FileIo targetIo(target);
    FileIo sourceIo(source);
    EXPECT_NO_THROW(targetIo.transfer(sourceIo));

    EXPECT_FALSE(fs::exists(source));
    std::string contents;
    std::ifstream(target, std::ios::binary) >> contents;
    EXPECT_EQ("new", contents);

    fs::remove(target);
    fs::remove(source);
  }
}

TEST(AnXPathIO, transferKeepsTheGeneratedFile) {
  const auto readAll = [](const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file), {});
  };

  fs::path tempPath;
  fs::path genPath;
  {
    XPathIo io("data://image/jpeg;base64,b2xkIGRhdGE=");
    tempPath = io.path();
    EXPECT_EQ(XPathIo::TEMP_FILE_EXT, tempPath.extension());
    EXPECT_EQ("old data", readAll(tempPath));

    genPath = fs::path(tempPath).replace_extension(XPathIo::GEN_FILE_EXT);
    for (const std::string contents : {"first", "second"}) {
      MemIo src(reinterpret_cast<const byte*>(contents.data()), contents.size());
      ASSERT_NO_THROW(io.transfer(src));
      EXPECT_EQ(genPath, io.path());
      EXPECT_EQ(contents, readAll(genPath));
    }
  }
  EXPECT_FALSE(fs::exists(tempPath));
  EXPECT_TRUE(fs::remove(genPath));
}

TEST(AnXPathIO, removesTheTemporaryFile) {
  fs::path tempPath;
  {
    XPathIo io("data://image/jpeg;base64,b2xkIGRhdGE=");
    tempPath = io.path();
    EXPECT_EQ(0, io.open());
    EXPECT_TRUE(fs::exists(tempPath));
  }
  EXPECT_FALSE(fs::exists(tempPath));
}

TEST(AFileIO, freeFunctionsAcceptUtf8Paths) {
  // Narrow paths are UTF-8 on every platform
  const fs::path path = fs::temp_directory_path() / u8"exiv2_free_functions_Реган.dat";
  const auto u8Path = path.u8string();
  const std::string narrowPath(u8Path.begin(), u8Path.end());
  fs::remove(path);
  EXPECT_FALSE(fileExists(narrowPath));

  const std::string contents = "contents";
  const DataBuf buf(reinterpret_cast<const byte*>(contents.data()), contents.size());
  EXPECT_EQ(contents.size(), writeFile(buf, narrowPath));
  EXPECT_TRUE(fs::exists(path));
  EXPECT_TRUE(fileExists(narrowPath));

  const DataBuf read = readFile(narrowPath);
  EXPECT_EQ(contents, std::string(read.c_str(), read.size()));
  EXPECT_TRUE(fs::remove(path));
  EXPECT_THROW(readFile(narrowPath), Error);
}

// fs::path converts to std::string or, on Windows, std::wstring
TEST(AFileIO, freeFunctionsAcceptFsPath) {
  const fs::path path = fs::temp_directory_path() / u8"exiv2_fs_path_Реган.dat";
  fs::remove(path);
  EXPECT_FALSE(fileExists(path));

  const std::string contents = "contents";
  const DataBuf buf(reinterpret_cast<const byte*>(contents.data()), contents.size());
  EXPECT_EQ(contents.size(), writeFile(buf, path));
  EXPECT_TRUE(fileExists(path));
  EXPECT_EQ(contents.size(), readFile(path).size());
  EXPECT_TRUE(fs::remove(path));
}

TEST(AFileIO, thumbnailsAndPreviewsAcceptFsPath) {
  const fs::path base = fs::temp_directory_path() / u8"exiv2_thumbnail_Реган";
  const fs::path file = fs::path(base).concat(".jpg");
  fs::remove(file);

  auto image = ImageFactory::open(TESTDATA_PATH "/exiv2-gc.jpg");
  image->readMetadata();
  const auto size = ExifThumbC(image->exifData()).writeFile(base);
  EXPECT_GT(size, 0U);
  ASSERT_TRUE(fs::exists(file));
  EXPECT_EQ(size, fs::file_size(file));

  ExifData exifData;
  ExifThumb thumb(exifData);
  thumb.setJpegThumbnail(file);
  EXPECT_EQ(size, thumb.copy().size());
  EXPECT_TRUE(fs::remove(file));

  PreviewManager manager(*image);
  const auto previews = manager.getPreviewProperties();
  ASSERT_FALSE(previews.empty());
  const auto preview = manager.getPreviewImage(previews.front());
  const fs::path previewFile = fs::path(base).concat(preview.extension());
  EXPECT_EQ(preview.size(), preview.writeFile(base));
  EXPECT_EQ(preview.size(), fs::file_size(previewFile));
  EXPECT_TRUE(fs::remove(previewFile));
}
