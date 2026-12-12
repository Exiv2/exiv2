// SPDX-License-Identifier: GPL-2.0-or-later

// Values decoded from sample files, mostly lens names and makernote fields.
// These used to be Python system tests that ran "exiv2 -pa --grep ...",
// "exiv2 -pa -K ..." and the like, and compared the output. The selection
// works like those options, and each row is what exiv2 printed: key, type,
// count and the interpreted value (or with -pv, the plain value). Tests run with -q did not compare warnings and still
// do not.

#include <exiv2/error.hpp>
#include <exiv2/image.hpp>
#include <exiv2/value.hpp>

#include <regex>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "unittest_utils.hpp"

using namespace Exiv2;
using namespace std::string_view_literals;

namespace {
//! How the exiv2 command printed the metadata
enum class Print {
  pa,  //!< -pa: Exif, IPTC and XMP, interpreted values
  pt,  //!< -pt: Exif, interpreted values
  pv,  //!< -pv: Exif, plain values
  px,  //!< -px: XMP, interpreted values
  pi,  //!< -pi: IPTC, interpreted values
};

struct Row {
  std::string_view key;
  std::string_view type;
  size_t count;
  std::string_view value;  //!< Metadatum::print(), or the plain value for -pv; may hold NUL
};

struct DecodedFile {
  const char* name;  //!< test name, the issue or PR
  const char* file;  //!< file in test/data
  Print print;
  std::vector<std::string> greps;  //!< like exiv2 --grep: POSIX basic regex, "/i" ignores case
  std::vector<std::string> keys;   //!< like exiv2 -K: exact keys
  std::vector<Row> rows;
  const char* log;           //!< if set, the warnings and errors the library must log
  bool showUnknown = false;  //!< -u: also tags exiv2 has no name for
};

// Lets gtest print the parameter in failure messages
std::ostream& operator<<(std::ostream& os, const DecodedFile& f) {
  return os << f.file;
}

std::regex grepRegex(const std::string& grep) {
  const bool ignoreCase = grep.size() > 2 && grep.ends_with("/i");
  auto flags = std::regex::basic | std::regex::nosubs;
  if (ignoreCase)
    flags |= std::regex::icase;
  return std::regex(ignoreCase ? grep.substr(0, grep.size() - 2) : grep, flags);
}

//! One line per row, so that a mismatch shows as a diff
std::string formatRow(const std::string& key, const std::string& type, size_t count, const std::string& value) {
  std::ostringstream os;
  os << key << " | " << type << " | " << count << " | " << value << "\n";
  return os.str();
}

//! The value as exiv2 -pv prints it
std::string plainValue(const Metadatum& md) {
  if (md.size() == 0)
    return "";
  std::ostringstream os;
  // exiv2 prints SByte values as negative numbers, see #1114
  if (md.typeId() == signedByte) {
    for (size_t c = 0; c < md.value().count(); c++) {
      const auto value = md.value().toInt64(c);
      os << (c ? " " : "") << (value < 128 ? value : value - 256);
    }
  } else {
    os << md.value();
  }
  return os.str();
}

std::string expected(const DecodedFile& f) {
  std::string s;
  for (const auto& row : f.rows)
    s += formatRow(std::string(row.key), std::string(row.type), row.count, std::string(row.value));
  return s;
}

std::string decoded(const DecodedFile& f) {
  auto image = ImageFactory::open(std::string(TESTDATA_PATH "/") + f.file);
  image->readMetadata();

  std::vector<std::regex> greps;
  for (const auto& g : f.greps)
    greps.push_back(grepRegex(g));
  auto selected = [&](const Metadatum& md) {
    const auto key = md.key();
    bool grepped = greps.empty();
    for (const auto& g : greps)
      grepped = grepped || std::regex_search(key, g);
    bool keyed = f.keys.empty();
    for (const auto& k : f.keys)
      keyed = keyed || key == k;
    return grepped && keyed;
  };

  const auto& exifData = image->exifData();
  std::string s;
  auto add = [&](const Metadatum& md) {
    // exiv2 hides tags it has no name for unless given -u
    if (!selected(md) || (!f.showUnknown && md.tagName().starts_with("0x")))
      return;
    std::string type = md.typeName() ? md.typeName() : "";
    s += formatRow(md.key(), type, md.count(), f.print == Print::pv ? plainValue(md) : md.print(&exifData));
  };
  if (f.print != Print::px && f.print != Print::pi) {
    for (const auto& md : exifData)
      add(md);
  }
  if (f.print == Print::pa || f.print == Print::pi) {
    for (const auto& md : image->iptcData())
      add(md);
  }
  if (f.print == Print::pa || f.print == Print::px) {
    for (const auto& md : image->xmpData())
      add(md);
  }
  return s;
}

const std::vector<DecodedFile> decodedFiles = {
    {"issue_1069",
     "Tamron_SP_35mm_f1.4_Di_USD_F045.exv",
     Print::pa,
     {"lensid/i"},
     {},
     {{"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Tamron SP 35mm f/1.4 Di USD"}},
     ""},
    {"issue_1078",
     "Tokina_atx-i_11-16mm_F2.8_CF.exv",
     Print::pa,
     {"lensid/i"},
     {},
     {{"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Tokina atx-i 11-16mm F2.8 CF"}},
     ""},
    {"issue_1208",
     "exiv2-issue1208.exv",
     Print::pa,
     {"lens/i"},
     {},
     {{"Exif.Nikon3.LensType", "Byte", 1, "D G "},
      {"Exif.Nikon3.Lens", "Rational", 4, "85mm F1.4"},
      {"Exif.Nikon3.LensFStops", "Undefined", 4, "7"},
      {"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Sigma 85mm F1.4 DG HSM | A"},
      {"Exif.NikonLd3.LensFStops", "Byte", 1, "F7.0"}},
     ""},
    {"issue_1723",
     "olympus-m.zuiko-12-45mm-f4-pro.exv",
     Print::pa,
     {},
     {"Exif.OlympusEq.LensType"},
     {{"Exif.OlympusEq.LensType", "Byte", 6, "Olympus M.Zuiko Digital ED 12-45mm F4.0 Pro"}},
     ""},
    {"issue_1782",
     "issue_1782_canon_lens_sigma_30mm_f1.4_DC_DN_C.exv",
     Print::pa,
     {"LensType"},
     {},
     {{"Exif.CanonCs.LensType", "Short", 1, "Sigma 30mm f/1.4 DC DN | C"},
      {"Exif.CanonFi.RFLensType", "SShort", 1, "n/a"}},
     ""},
    {"issue_2126",
     "test_issue_2126.exv",
     Print::pa,
     {},
     {"Exif.Olympus2.CameraID"},
     {{"Exif.Olympus2.CameraID", "Undefined", 32, "OM SYSTEM CAMERA               "}},
     nullptr},
    {"issue_2542",
     "poc_2542.exv",
     Print::pa,
     {},
     {"Exif.Olympus2.CameraID"},
     {{"Exif.Olympus2.CameraID", "Undefined", 32, "OLYMPUS DIGITAL CAMERA         "}},
     nullptr},
    {"issue_598",
     "Tamron_SP70-300_F4-5.6_Di_VC_USD_A030.exv",
     Print::pa,
     {"lensid/i"},
     {},
     {{"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Tamron SP 70-300mm F/4-5.6 Di VC USD"}},
     ""},
    {"issue_743",
     "issue_743.exv",
     Print::pa,
     {"lensid/i"},
     {},
     {{"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Sigma 24-70mm F2.8 DG OS HSM Art"}},
     ""},
    {"issue_990",
     "test_issue_990.exv",
     Print::pa,
     {"lens/i"},
     {},
     {{"Exif.Nikon3.LensType", "Byte", 1, "D G VR"},
      {"Exif.Nikon3.Lens", "Rational", 4, "70-200mm F2.8"},
      {"Exif.Nikon3.LensFStops", "Undefined", 4, "7"},
      {"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Tamron SP 70-200mm F/2.8 Di VC USD"},
      {"Exif.NikonLd3.LensFStops", "Byte", 1, "F7.0"}},
     ""},
    {"pr_1105",
     "exiv2-pr1105.exv",
     Print::pa,
     {"lens/i"},
     {},
     {{"Exif.Nikon3.LensType", "Byte", 1, "D G "},
      {"Exif.Nikon3.Lens", "Rational", 4, "17-35mm F2.8-4"},
      {"Exif.Nikon3.LensFStops", "Undefined", 4, "5"},
      {"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Tamron 17-35mm F/2.8-4 Di OSD"},
      {"Exif.NikonLd3.LensFStops", "Byte", 1, "F5.0"}},
     ""},
    {"pr_1375",
     "olympus-m.zuiko-17mm-f1.2-pro.exv",
     Print::pa,
     {},
     {"Exif.OlympusEq.LensType"},
     {{"Exif.OlympusEq.LensType", "Byte", 6, "Olympus M.Zuiko Digital ED 17mm F1.2 Pro"}},
     "Warning: Directory OlympusCs, entry 0x0101: Strip 0 is outside of the data area; ignored.\n"},
    {"pr_1384",
     "pr_1384.exv",
     Print::pa,
     {"ColorMatrix/i"},
     {},
     {{"Exif.Image.ColorMatrix1", "SRational", 9,
       "10236/10000 -4532/10000 397/10000 -3403/10000 10623/10000 3223/10000 -242/10000 968/10000 8530/10000"},
      {"Exif.Image.ColorMatrix2", "SRational", 9,
       "8695/10000 -2558/10000 -648/10000 -5015/10000 12711/10000 2575/10000 -1279/10000 2215/10000 7514/10000"}},
     ""},
    {"pr_1409",
     "exiv2-pr1409.exv",
     Print::pa,
     {"Fujifilm"},
     {},
     {{"Exif.Fujifilm.Version", "Undefined", 4, "48 49 51 48"},
      {"Exif.Fujifilm.SerialNumber", "Ascii", 48, "FF02B4550110     593534373734180817925330110168"},
      {"Exif.Fujifilm.Quality", "Ascii", 8, "NORMAL "},
      {"Exif.Fujifilm.Sharpness", "Short", 1, "0 (normal)"},
      {"Exif.Fujifilm.WhiteBalance", "Short", 1, "Auto"},
      {"Exif.Fujifilm.Color", "Short", 1, "0 (normal)"},
      {"Exif.Fujifilm.WhiteBalanceFineTune", "SLong", 2, "R: 0 B: 0"},
      {"Exif.Fujifilm.NoiseReduction", "Short", 1, "n/a"},
      {"Exif.Fujifilm.HighIsoNoiseReduction", "Short", 1, "0 (normal)"},
      {"Exif.Fujifilm.FlashMode", "Short", 1, "Manual"},
      {"Exif.Fujifilm.FlashStrength", "SRational", 1, "0/100"},
      {"Exif.Fujifilm.FocusMode", "Short", 1, "Auto"},
      {"Exif.Fujifilm.FocusArea", "Short", 1, "Single Point"},
      {"Exif.Fujifilm.FocusPoint", "Short", 2, "3598 2090"},
      {"Exif.Fujifilm.FocusPrioritySetting", "Short", 1, "17"},
      {"Exif.Fujifilm.FocusSetting", "Long", 1, "16401"},
      {"Exif.Fujifilm.ContinuousFocusSetting", "Long", 1, "258"},
      {"Exif.Fujifilm.SlowSync", "Short", 1, "Off"},
      {"Exif.Fujifilm.PictureMode", "Short", 1, "Aperture-priority AE"},
      {"Exif.Fujifilm.ExposureCount", "Short", 1, "1"},
      {"Exif.Fujifilm.ShadowTone", "SLong", 1, "0"},
      {"Exif.Fujifilm.HighlightTone", "SLong", 1, "0"},
      {"Exif.Fujifilm.LensModulationOptimizer", "Long", 1, "On"},
      {"Exif.Fujifilm.GrainEffectRoughness", "SLong", 1, "Off"},
      {"Exif.Fujifilm.ColorChromeEffect", "SLong", 1, "Off"},
      {"Exif.Fujifilm.CropMode", "Short", 1, "None"},
      {"Exif.Fujifilm.ShutterType", "Short", 1, "Mechanical"},
      {"Exif.Fujifilm.Continuous", "Short", 1, "Off"},
      {"Exif.Fujifilm.SequenceNumber", "Short", 1, "0"},
      {"Exif.Fujifilm.DriveSetting", "Long", 1, "Single"},
      {"Exif.Fujifilm.BlurWarning", "Short", 1, "Off"},
      {"Exif.Fujifilm.FocusWarning", "Short", 1, "Off"},
      {"Exif.Fujifilm.ExposureWarning", "Short", 1, "Off"},
      {"Exif.Fujifilm.DynamicRange", "Short", 1, "Standard"},
      {"Exif.Fujifilm.FilmMode", "Short", 1, "PROVIA (F0/Standard)"},
      {"Exif.Fujifilm.DynamicRangeSetting", "Short", 1, "Manual"},
      {"Exif.Fujifilm.DevelopmentDynamicRange", "Short", 1, "100"},
      {"Exif.Fujifilm.MinFocalLength", "Rational", 1, "1800/100"},
      {"Exif.Fujifilm.MaxFocalLength", "Rational", 1, "5500/100"},
      {"Exif.Fujifilm.MaxApertureAtMinFocal", "Rational", 1, "280/100"},
      {"Exif.Fujifilm.MaxApertureAtMaxFocal", "Rational", 1, "400/100"},
      {"Exif.Fujifilm.ImageStabilization", "Short", 3, "1 1 0"},
      {"Exif.Fujifilm.Rating", "Long", 1, "0"},
      {"Exif.Fujifilm.ImageGeneration", "Short", 1, "Original Image"},
      {"Exif.Fujifilm.ImageNumber", "Short", 1, "32775"},
      {"Exif.Fujifilm.FacesDetected", "Short", 1, "0"},
      {"Exif.Fujifilm.NumberFaceElements", "Short", 1, "0"},
      {"Exif.Fujifilm.RawImageFullWidth", "Long", 1, "6384"},
      {"Exif.Fujifilm.RawImageFullHeight", "Long", 1, "4182"},
      {"Exif.Fujifilm.BitsPerSample", "Long", 1, "14"},
      {"Exif.Fujifilm.StripOffsets", "Long", 1, "2048"},
      {"Exif.Fujifilm.StripByteCounts", "Long", 1, "53395776"},
      {"Exif.Fujifilm.BlackLevel", "Long", 36,
       "1022 1022 1022 1022 1022 1022 1022 1022 1022 1022 1022 1022 1022 1022 1022 1022 1022 1022 1022 1022 1022 1022 "
       "1022 1022 1022 1022 1022 1022 1022 1022 1022 1022 1022 1022 1022 1022"},
      {"Exif.Fujifilm.GeometricDistortionParams", "SRational", 19,
       "3749/9 502/1420 710/1420 870/1420 1004/1420 1123/1420 1230/1420 1328/1420 1420/1420 1506/1420 35789/65536 "
       "64000/65536 92105/65536 121578/65536 152315/65536 183578/65536 216947/65536 251473/65536 286000/65536"},
      {"Exif.Fujifilm.WB_GRBLevelsStandard", "Long", 8, "302 371 826 17 302 626 485 21"},
      {"Exif.Fujifilm.WB_GRBLevelsAuto", "Long", 3, "302 561 552"},
      {"Exif.Fujifilm.WB_GRBLevels", "Long", 3, "302 561 552"},
      {"Exif.Fujifilm.ChromaticAberrationParams", "SRational", 29,
       "3749/9 502/1420 710/1420 870/1420 1004/1420 1123/1420 1230/1420 1328/1420 1420/1420 1506/1420 4/65536 2/65536 "
       "-2/65536 -6/65536 -8/65536 -12/65536 -14/65536 -18/65536 -18/65536 -58/65536 -54/65536 -50/65536 -46/65536 "
       "-40/65536 -32/65536 -24/65536 -16/65536 -16/65536 3749/9"},
      {"Exif.Fujifilm.VignettingParams", "SRational", 19,
       "3749/9 502/1420 710/1420 870/1420 1004/1420 1123/1420 1230/1420 1328/1420 1420/1420 1506/1420 192752/2048 "
       "183960/2048 176751/2048 171126/2048 158275/2048 138976/2048 119700/2048 101213/2048 87673/2048"}},
     ""},
    {"pr_1437",
     "CH0_0174.exv",
     Print::pa,
     {"lens/i", "aperture/i", "shutter/i"},
     {},
     {{"Exif.Nikon3.ShutterMode", "Short", 1, "Auto (Electronic Front Curtain)"},
      {"Exif.Nikon3.MechanicalShutterCount", "Long", 1, "174"},
      {"Exif.Nikon3.LensType", "Byte", 1, "D G VR"},
      {"Exif.Nikon3.Lens", "Rational", 4, "70-200mm F2.8"},
      {"Exif.Nikon3.LensFStops", "Undefined", 4, "6"},
      {"Exif.NikonLd4.AFAperture", "Byte", 1, "F2.8"},
      {"Exif.NikonLd4.LensIDNumber", "Byte", 1, "Nikon AF-S VR Zoom-Nikkor 70-200mm f/2.8G IF-ED"},
      {"Exif.NikonLd4.LensFStops", "Byte", 1, "F6.0"},
      {"Exif.NikonLd4.MaxApertureAtMinFocal", "Byte", 1, "F2.8"},
      {"Exif.NikonLd4.MaxApertureAtMaxFocal", "Byte", 1, "F2.8"},
      {"Exif.NikonLd4.EffectiveMaxAperture", "Byte", 1, "F2.8"},
      {"Exif.NikonLd4.LensID", "Short", 1, "n/a"},
      {"Exif.NikonLd4.MaxAperture", "Short", 1, "n/a"},
      {"Exif.Nikon3.ShutterCount", "Long", 1, "174"},
      {"Exif.Photo.LensSpecification", "Rational", 4, "70-200mm F2.8"},
      {"Exif.Photo.LensMake", "Ascii", 6, ""},
      {"Exif.Photo.LensModel", "Ascii", 65, ""},
      {"Exif.Photo.LensSerialNumber", "Ascii", 11, ""}},
     ""},
    {"pr_1688",
     "canon_ef_100_400mm_f4.5_5.6_2x_.exv",
     Print::pa,
     {"LensType"},
     {},
     {{"Exif.CanonCs.LensType", "Short", 1,
       "Tamron 100-400mm f/4.5-6.3 Di VC USD + 2x *OR* Canon EF 100-400mm f/4.5-5.6L IS II USM + 2x"}},
     ""},
    {"pr_1691",
     "Tamron_SP_24-70mm_F2.8_Di_VC_USD_G2_0E.exv",
     Print::pa,
     {"lens/i"},
     {},
     {{"Exif.Nikon3.LensType", "Byte", 1, "D G VR"},
      {"Exif.Nikon3.Lens", "Rational", 4, "24-70mm F2.8"},
      {"Exif.Nikon3.LensFStops", "Undefined", 4, "5.91667"},
      {"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Tamron SP 24-70mm F/2.8 Di VC USD G2"},
      {"Exif.NikonLd3.LensFStops", "Byte", 1, "F5.9"}},
     ""},
    {"pr_1772",
     "exiv2-pr906.exv",
     Print::pa,
     {"SonyMisc1"},
     {},
     {{"Exif.SonyMisc1.CameraTemperature", "SByte", 1, "26 °C"}},
     ""},
    {"pr_1808",
     "exiv2-SonyDSC-HX60V.exv",
     Print::pa,
     {"SonySInfo1"},
     {},
     {{"Exif.SonySInfo1.SonyDateTime", "Ascii", 20, "2014:01:01 00:52:22"},
      {"Exif.SonySInfo1.SonyImageHeight", "Short", 1, "3888"},
      {"Exif.SonySInfo1.SonyImageWidth", "Short", 1, "5184"},
      {"Exif.SonySInfo1.FacesDetected", "Short", 1, "0"},
      {"Exif.SonySInfo1.MetaVersion", "Ascii", 16, "DC7303320222000"}},
     ""},
    {"pr_2069",
     "Sigma_12-24mm_F4_DG_HSM_Art.exv",
     Print::pa,
     {"lensid/i"},
     {},
     {{"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Sigma 12-24mm F4 DG HSM | A"}},
     ""},
    {"pr_2072",
     "Tokina_ATX-i_11-20mm_F2.8_CF.exv",
     Print::pa,
     {"lensid/i"},
     {},
     {{"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Tokina ATX-i 11-20mm F2.8 CF"}},
     ""},
    {"pr_2073",
     "Tokina_AT-X_14-20_F2_PRO_DX.exv",
     Print::pa,
     {"lensid/i"},
     {},
     {{"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Tokina AT-X 14-20 F2 PRO DX (AF 14-20mm f/2)"}},
     ""},
    {"pr_317",
     "exiv2-pr317.exv",
     Print::pa,
     {"model/i"},
     {},
     {{"Exif.Image.Model", "Ascii", 15, "Canon EOS M100"},
      {"Exif.Canon.ModelID", "Long", 1, "EOS M100"},
      {"Exif.Photo.LensModel", "Ascii", 29, "EF-M15-45mm f/3.5-6.3 IS STM"}},
     ""},
    {"pr_906",
     "exiv2-pr906.exv",
     Print::pa,
     {"Sony2Fp"},
     {},
     {{"Exif.Sony2Fp.AmbientTemperature", "SByte", 1, "19 °C"},
      {"Exif.Sony2Fp.FocusMode", "Byte", 1, "DMF"},
      {"Exif.Sony2Fp.AFAreaMode", "Byte", 1, "Expanded Flexible Spot"},
      {"Exif.Sony2Fp.FocusPosition2", "Byte", 1, "140"}},
     ""},
    {"pr_9320",
     "pr_9320.jpg",
     Print::pa,
     {},
     {"Exif.Canon.SerialNumber"},
     {{"Exif.Canon.SerialNumber", "Ascii", 6, "bogus"}},
     ""},
    {"pr_992",
     "Sigma_APO_MACRO_180_F3.5_EX_DG_HSM.exv",
     Print::pa,
     {"lensid/i"},
     {},
     {{"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Sigma APO Macro 180mm F3.5 EX DG HSM"}},
     ""},
    {"redmine_issue_1024",
     "exiv2-bug1024.exv",
     Print::pa,
     {"gpsl/i"},
     {},
     {{"Exif.GPSInfo.GPSLatitudeRef", "Ascii", 2, "North"},
      {"Exif.GPSInfo.GPSLatitude", "Rational", 3, "52 deg 3' 49.02\""},
      {"Exif.GPSInfo.GPSLongitudeRef", "Ascii", 2, "East"},
      {"Exif.GPSInfo.GPSLongitude", "Rational", 3, "1 deg 13' 49.16\""}},
     ""},
    {"redmine_issue_1026",
     "exiv2-bug1026.jpg",
     Print::pa,
     {"Lens"},
     {},
     {{"Exif.Nikon3.LensType", "Byte", 1, "D G VR"},
      {"Exif.Nikon3.Lens", "Rational", 4, "18-200mm F3.5-5.6"},
      {"Exif.Nikon3.LensFStops", "Undefined", 4, "5.33333"},
      {"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Nikon AF-S DX VR Zoom-Nikkor 18-200mm f/3.5-5.6G IF-ED II"},
      {"Exif.NikonLd3.LensFStops", "Byte", 1, "F5.3"}},
     nullptr},
    {"redmine_issue_1044",
     "exiv2-bug1044.tif",
     Print::pa,
     {"PageNumber"},
     {},
     {{"Exif.Image.PageNumber", "Short", 2, "0 1"}},
     nullptr},
    {"redmine_issue_1062",
     "exiv2-bug1062.jpg",
     Print::pa,
     {"zone"},
     {},
     {{"Exif.NikonWt.Timezone", "SShort", 1, "UTC -06:00"}},
     ""},
    {"redmine_issue_1140",
     "exiv2-bug1140.exv",
     Print::pa,
     {"Lens"},
     {},
     {{"Exif.CanonCs.LensType", "Short", 1, "Canon EF-S 24mm f/2.8 STM"},
      {"Exif.CanonCs.Lens", "Short", 3, "24.0 mm"},
      {"Exif.CanonCf.LensAFStopButton", "Short", 1, "2304"},
      {"Exif.Canon.LensModel", "Ascii", 64, ""}},
     ""},
    {"redmine_issue_1166",
     "exiv2-bug1166.exv",
     Print::pa,
     {"lens/i"},
     {},
     {{"Exif.CanonCs.LensType", "Short", 1, "Tokina AT-X 11-20 f/2.8 PRO DX Aspherical 11-20mm f/2.8"},
      {"Exif.CanonCs.Lens", "Short", 3, "11.0 - 20.0 mm"},
      {"Exif.Canon.LensModel", "Ascii", 74, "11-20mm"},
      {"Exif.CanonLe.LensSerialNumber", "Byte", 5, "0000000000"},
      {"Exif.Photo.LensSpecification", "Rational", 4, "11-20mm"},
      {"Exif.Photo.LensModel", "Ascii", 8, "11-20mm"},
      {"Exif.Photo.LensSerialNumber", "Ascii", 11, "0000000000"}},
     ""},
    {"redmine_issue_1167",
     "exiv2-bug1167.exv",
     Print::pa,
     {"lens/i"},
     {},
     {{"Exif.CanonCs.LensType", "Short", 1, "Sigma 17-70mm f/2.8-4 DC Macro OS HSM"},
      {"Exif.CanonCs.Lens", "Short", 3, "17.0 - 70.0 mm"},
      {"Exif.Canon.LensModel", "Ascii", 74, "17-70mm"},
      {"Exif.CanonLe.LensSerialNumber", "Byte", 5, "0000000000"},
      {"Exif.Photo.LensSpecification", "Rational", 4, "17-70mm"},
      {"Exif.Photo.LensModel", "Ascii", 8, "17-70mm"},
      {"Exif.Photo.LensSerialNumber", "Ascii", 11, "0000000000"}},
     ""},
    {"redmine_issue_1225",
     "exiv2-bug1225.exv",
     Print::pa,
     {"Bar"},
     {},
     {{"Exif.Nikon3.BarometerInfo", "Undefined", 12, "1583"}},
     ""},
    {"redmine_issue_1348",
     "exiv2-bug1348.exv",
     Print::pa,
     {"lensidnumber/i"},
     {},
     {{"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Tamron SP AF 150-600mm F/5-6.3 Di VC USD G2"}},
     ""},
    {"redmine_issue_876",
     "exiv2-bug876.jpg",
     Print::pt,
     {"Model"},
     {},
     {{"Exif.Image.Model", "Ascii", 13, "Canon EOS 6D"},
      {"Exif.Canon.ModelID", "Long", 1, "EOS 6D"},
      {"Exif.Canon.LensModel", "Ascii", 74, "EF35mm f/2 IS USM"}},
     ""},
    {"issue_646",
     "_DSC8437.exv",
     Print::pa,
     {"NikonAf"},
     {},
     {
         {"Exif.NikonAf22.Version", "Undefined", 4, "1.01"},
         {"Exif.NikonAf22.ContrastDetectAF", "Byte", 1, "On"},
         {"Exif.NikonAf22.AFAreaMode", "Byte", 1, "1"},
         {"Exif.NikonAf22.PhaseDetectAF", "Byte", 1, "Off"},
         {"Exif.NikonAf22.PrimaryAFPoint", "Byte", 1, "0"},
         {"Exif.NikonAf22.AFPointsUsed", "Byte", 7, "0 0 0 0 0 0 0"},
         {"Exif.NikonAf22.AFImageWidth", "Short", 1, "8256"},
         {"Exif.NikonAf22.AFImageHeight", "Short", 1, "5504"},
         {"Exif.NikonAf22.AFAreaXPosition", "Short", 1, "3950"},
         {"Exif.NikonAf22.AFAreaYPosition", "Short", 1, "2871"},
         {"Exif.NikonAf22.AFAreaWidth", "Short", 1, "435"},
         {"Exif.NikonAf22.AFAreaHeight", "Short", 1, "360"},
         {"Exif.NikonAf22.ContrastDetectAFInFocus", "Byte", 1, "Yes"},
     },
     ""},
    {"redmine_issue_1170",
     "exiv2-bug1170.exv",
     Print::pa,
     {"lens/i"},
     {},
     {
         {"Exif.CanonCs.LensType", "Short", 1,
          "Sigma 35mm f/1.4 DG HSM *OR* Sigma 35mm f/1.5 FF High-Speed Prime | 017"},
         {"Exif.CanonCs.Lens", "Short", 3, "35.0 mm"},
         {"Exif.Canon.LensModel", "Ascii", 74, "35mm"},
         {"Exif.CanonLe.LensSerialNumber", "Byte", 5, "0000000000"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "35mm"},
         {"Exif.Photo.LensModel", "Ascii", 5, "35mm"},
         {"Exif.Photo.LensSerialNumber", "Ascii", 11, "0000000000"},
     },
     ""},
    // was the summary of "exiv2 -q file": its subject distance
    {"issue_2352",
     "issue_2352_poc.jpg",
     Print::pa,
     {},
     {"Exif.Image.SubjectDistance"},
     {
         {"Exif.Image.SubjectDistance", "Float", 1, "-214748.50 m"},
     },
     nullptr},
#ifdef EXV_HAVE_XMP_TOOLKIT
    // These were the summary of "exiv2 file" for a fuzzed TIFF: the camera make,
    // model and copyright it printed. The file also has broken XMP, which only
    // the toolkit reports.
    {"CVE_2017_14857",
     "010_bad_free",
     Print::pa,
     {},
     {"Exif.Image.Make", "Exif.Image.Model", "Exif.Image.Copyright"},
     {
         {"Exif.Image.Make", "Ascii", 9, "00000000"},
         {"Exif.Image.Model", "Ascii", 13, "000000000000"},
         {"Exif.Image.Copyright", "Ascii", 5, "00000"},
     },
     "Warning: Directory Image, entry 0x0111: Strip 0 is outside of the data area; ignored.\n"
     "Warning: Directory Image, entry 0x0111: Strip 1 is outside of the data area; ignored.\n"
     "Warning: Directory Image, entry 0x0111: Strip 2 is outside of the data area; ignored.\n"
     "Warning: Directory Image, entry 0x0111: Strip 3 is outside of the data area; ignored.\n"
     "Warning: Directory Image, entry 0x0111: Strip 4 is outside of the data area; ignored.\n"
     "Warning: Directory Image, entry 0x0111: Strip 5 is outside of the data area; ignored.\n"
     "Warning: Directory Image, entry 0x0111: Strip 6 is outside of the data area; ignored.\n"
     "Warning: Directory Image, entry 0x0111: Strip 7 is outside of the data area; ignored.\n"
     "Warning: Directory Image, entry 0x0111: Strip 8 is outside of the data area; ignored.\n"
     "Warning: Directory Image, entry 0x0111: Strip 9 is outside of the data area; ignored.\n"
     "Error: Offset of directory Image, entry 0x0132 is out of bounds: Offset = 0x30003030; truncating the entry\n"
     "Error: Directory Image, entry 0x8649 has invalid size 4294967295*1; skipping entry.\n"
     "Error: Directory Image, entry 0x8769 Sub-IFD pointer 0 is out of bounds; ignoring it.\n"
     "Error: XMP Toolkit error 201: Error in XMLValidator\n"
     "Warning: Failed to decode XMP metadata.\n"},
    {"CVE_2017_14858",
     "007-heap-buffer-over",
     Print::pa,
     {},
     {"Exif.Image.Make", "Exif.Image.Model", "Exif.Image.Copyright"},
     {
         // the make has an escape character in it
         {"Exif.Image.Make", "Ascii", 6,
          "000\x1B"
          "0"},
         {"Exif.Image.Model", "Ascii", 13, "0000000000000"},
     },
     "Error: Directory Image, entry 0x0100 has invalid size 262145*2; skipping entry.\n"
     "Warning: Directory Image, entry 0x0111: Strip 17 is outside of the data area; ignored.\n"
     "Error: Directory Photo with 8224 entries considered invalid; not read.\n"
     "Warning: Removing 913 characters from the beginning of the XMP packet\n"
     "Error: XMP Toolkit error 201: Error in XMLValidator\n"
     "Warning: Failed to decode XMP metadata.\n"},
#endif
    {"issue_1014_1",
     "exiv2-bug1014.exv",
     Print::pa,
     {"lens/i"},
     {},
     {
         {"Exif.Nikon3.LensType", "Byte", 1, "D G VR"},
         {"Exif.Nikon3.Lens", "Rational", 4, "24-70mm F2.8"},
         {"Exif.Nikon3.LensFStops", "Undefined", 4, "6"},
         {"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Nikon AF-S Nikkor 24-70mm f/2.8E ED VR"},
         {"Exif.NikonLd3.LensFStops", "Byte", 1, "F6.0"},
     },
     ""},
    {"issue_1014_2",
     "exiv2-bug1014_2.exv",
     Print::pa,
     {"lens/i"},
     {},
     {
         {"Exif.Nikon3.LensType", "Byte", 1, "D G VR"},
         {"Exif.Nikon3.Lens", "Rational", 4, "70-200mm F2.8"},
         {"Exif.Nikon3.LensFStops", "Undefined", 4, "6"},
         {"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Nikon AF-S Nikkor 70-200mm f/2.8E FL ED VR"},
         {"Exif.NikonLd3.LensFStops", "Byte", 1, "F6.0"},
     },
     ""},
    {"issue_1368_1",
     "Canon_Sigma_18_35_F18_DC_HSM_firmware_1xx.exv",
     Print::pa,
     {},
     {"Exif.CanonCs.LensType"},
     {
         {"Exif.CanonCs.LensType", "Short", 1, "Sigma 18-35mm f/1.8 DC HSM | A"},
     },
     ""},
    {"issue_1368_2",
     "Canon_Sigma_18_35_F18_DC_HSM_firmware_2xx.exv",
     Print::pa,
     {},
     {"Exif.CanonCs.LensType"},
     {
         {"Exif.CanonCs.LensType", "Short", 1, "Sigma 18-35mm f/1.8 DC HSM | A"},
     },
     ""},
    {"issue_1791_1",
     "issue_1791_old.raf",
     Print::pa,
     {},
     {},
     {
         {"Exif.Image2.JPEGInterchangeFormat", "Long", 1, "104"},
         {"Exif.Image2.JPEGInterchangeFormatLength", "Long", 1, "12"},
     },
     ""},
    {"issue_1791_2",
     "issue_1791_new.raf",
     Print::pa,
     {},
     {},
     {
         {"Exif.Image2.JPEGInterchangeFormat", "Long", 1, "104"},
         {"Exif.Image2.JPEGInterchangeFormatLength", "Long", 1, "12"},
         {"Exif.Image.NewSubfileType", "Long", 1, "Primary image"},
     },
     ""},
    {"issue_1941_1",
     "exiv2-issue1941-1.exv",
     Print::pa,
     {"NikonFl7"},
     {},
     {
         {"Exif.NikonFl7.Version", "Undefined", 4, "1.08"},
         {"Exif.NikonFl7.FlashSource", "Byte", 1, "External"},
         {"Exif.NikonFl7.ExternalFlashFirmware", "Short", 1, "5.01 (SB-900)"},
         {"Exif.NikonFl7.ExternalFlashData1", "Byte", 1, "External flash on, No external flash zoom override"},
         {"Exif.NikonFl7.ExternalFlashData2", "Byte", 1, "Off"},
         {"Exif.NikonFl7.FlashCompensationMaster", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.FlashFocalLength", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.RepeatingFlashRate", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.RepeatingFlashCount", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.FlashGNDistance", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.FlashColorFilter", "Byte", 1, "None"},
         {"Exif.NikonFl7.FlashGroupAControlData", "Byte", 1, "Manual"},
         {"Exif.NikonFl7.FlashGroupBCControlData", "Byte", 1, "Off, Off"},
         {"Exif.NikonFl7.FlashCompensationGroupA", "Byte", 1, "1/16 (-2/3 EV)"},
         {"Exif.NikonFl7.FlashCompensationGroupB", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.FlashCompensationGroupC", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.ExternalFlashData3", "Byte", 1, "Exposure Comp.: Entire frame"},
         {"Exif.NikonFl7.CameraFlashOutput", "Byte", 1, "0.0 EV"},
         {"Exif.NikonFl7.CameraExposureCompensation", "Byte", 1, "0.0 EV"},
         {"Exif.NikonFl7.CameraFlashCompensation", "Byte", 1, "0.0 EV"},
         {"Exif.NikonFl7.ExternalFlashData4", "Byte", 1, "Illumination Pat.: Standard"},
         {"Exif.NikonFl7.FlashZoomHeadPosition", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.FlashMasterOutput", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.FlashGroupAOutput", "Byte", 1, "1/16 (-2/3 EV)"},
         {"Exif.NikonFl7.FlashGroupBOutput", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.FlashGroupCOutput", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.WirelessFlashData", "Byte", 1, "Optical AWL"},
     },
     ""},
    {"issue_1941_2",
     "exiv2-bug1014_2.exv",
     Print::pa,
     {"NikonFl7"},
     {},
     {
         {"Exif.NikonFl7.Version", "Undefined", 4, "1.07"},
         {"Exif.NikonFl7.FlashSource", "Byte", 1, "None"},
         {"Exif.NikonFl7.ExternalFlashFirmware", "Short", 1, "n/a"},
         {"Exif.NikonFl7.ExternalFlashData1", "Byte", 1, "External flash off"},
         {"Exif.NikonFl7.ExternalFlashData2", "Byte", 1, "Off"},
         {"Exif.NikonFl7.FlashCompensationMaster", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.FlashFocalLength", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.RepeatingFlashRate", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.RepeatingFlashCount", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.FlashGNDistance", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.FlashColorFilter", "Byte", 1, "None"},
         {"Exif.NikonFl7.FlashGroupAControlData", "Byte", 1, "Off"},
         {"Exif.NikonFl7.FlashGroupBCControlData", "Byte", 1, "Off, Off"},
         {"Exif.NikonFl7.FlashCompensationGroupA", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.FlashCompensationGroupB", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.FlashCompensationGroupC", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.ExternalFlashData3", "Byte", 1, "Exposure Comp.: Entire frame"},
         {"Exif.NikonFl7.CameraFlashOutput", "Byte", 1, "0.0 EV"},
         {"Exif.NikonFl7.CameraExposureCompensation", "Byte", 1, "0.0 EV"},
         {"Exif.NikonFl7.CameraFlashCompensation", "Byte", 1, "0.0 EV"},
         {"Exif.NikonFl7.ExternalFlashData4", "Byte", 1, "Illumination Pat.: Standard"},
         {"Exif.NikonFl7.FlashZoomHeadPosition", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.FlashMasterOutput", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.FlashGroupAOutput", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.FlashGroupBOutput", "Byte", 1, "n/a"},
         {"Exif.NikonFl7.FlashGroupCOutput", "Byte", 1, "n/a"},
     },
     ""},
    {"issue_20_1",
     "exiv2-g20.exv",
     Print::pa,
     {"lens/i"},
     {},
     {
         {"Exif.CanonCs.LensType", "Short", 1, "Tamron SP 90mm f/2.8 Di VC USD Macro 1:1"},
         {"Exif.CanonCs.Lens", "Short", 3, "90.0 mm"},
         {"Exif.Canon.LensModel", "Ascii", 70, "TAMRON SP 90mm F/2.8 Di VC USD MACRO1:1 F017"},
         {"Exif.CanonLe.LensSerialNumber", "Byte", 5, "0000000000"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "90mm"},
         {"Exif.Photo.LensModel", "Ascii", 70, "TAMRON SP 90mm F/2.8 Di VC USD MACRO1:1 F017"},
         {"Exif.Photo.LensSerialNumber", "Ascii", 12, "0000000000"},
     },
     ""},
    {"issue_20_2",
     "CanonEF100mmF2.8LMacroISUSM.exv",
     Print::pa,
     {"lenstype/i"},
     {},
     {
         {"Exif.CanonCs.LensType", "Short", 1, "Canon EF 100mm f/2.8L Macro IS USM"},
     },
     ""},
    {"issue_20_3",
     "TamronSP15-30mmF2.8DiVCUSDA012.exv",
     Print::pa,
     {"lenstype/i"},
     {},
     {
         {"Exif.CanonCs.LensType", "Short", 1, "Tamron SP 15-30mm f/2.8 Di VC USD"},
     },
     ""},
    {"issue_20_4",
     "TamronSP90mmF2.8DiVCUSDMacroF004.exv",
     Print::pa,
     {"lenstype/i"},
     {},
     {
         {"Exif.CanonCs.LensType", "Short", 1, "Tamron SP 90mm f/2.8 Di VC USD Macro 1:1"},
     },
     ""},
    {"issue_20_5",
     "TamronSP90mmF2.8DiVCUSDMacroF017.exv",
     Print::pa,
     {"lenstype/i"},
     {},
     {
         {"Exif.CanonCs.LensType", "Short", 1, "Tamron SP 90mm f/2.8 Di VC USD Macro 1:1"},
     },
     ""},
    {"issue_227_1",
     "Sigma_120-300_DG_OS_HSM_Sport_lens.exv",
     Print::pa,
     {"lens/i"},
     {},
     {
         {"Exif.Nikon3.LensType", "Byte", 1, "D G VR"},
         {"Exif.Nikon3.Lens", "Rational", 4, "120-300mm F2.8"},
         {"Exif.Nikon3.LensFStops", "Undefined", 4, "6"},
         {"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Sigma 120-300mm F2.8 DG OS HSM | S"},
         {"Exif.NikonLd3.LensFStops", "Byte", 1, "F6.0"},
     },
     ""},
    {"issue_227_2",
     "Sigma_20mm_F1.4_DG_HSM_A.exv",
     Print::pa,
     {"lens/i"},
     {},
     {
         {"Exif.Nikon3.LensType", "Byte", 1, "D G "},
         {"Exif.Nikon3.Lens", "Rational", 4, "20mm F1.4"},
         {"Exif.Nikon3.LensFStops", "Undefined", 4, "7"},
         {"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Sigma 20mm F1.4 DG HSM | A"},
         {"Exif.NikonLd3.LensFStops", "Byte", 1, "F7.0"},
     },
     ""},
    {"issue_227_3",
     "Sigma_50mm_F1.4_DG_HSM_A.exv",
     Print::pa,
     {"lens/i"},
     {},
     {
         {"Exif.Nikon3.LensType", "Byte", 1, "D G "},
         {"Exif.Nikon3.Lens", "Rational", 4, "50mm F1.4"},
         {"Exif.Nikon3.LensFStops", "Undefined", 4, "7"},
         {"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Sigma 50mm F1.4 DG HSM | A"},
         {"Exif.NikonLd3.LensFStops", "Byte", 1, "F7.0"},
     },
     ""},
    {"issue_45",
     "exiv2-g45.exv",
     Print::pa,
     {"lens/i"},
     {},
     {
         {"Exif.CanonCs.LensType", "Short", 1, "Sigma 24-105mm f/4 DG OS HSM | A"},
         {"Exif.CanonCs.Lens", "Short", 3, "24.0 - 105.0 mm"},
         {"Exif.CanonCf.LensAFStopButton", "Short", 1, "0"},
         {"Exif.Canon.LensModel", "Ascii", 74, "24-105mm F4 DG OS HSM | Art 013"},
         {"Exif.CanonLe.LensSerialNumber", "Byte", 5, "0000000000"},
     },
     ""},
    {"issue_247",
     "2-invalid-memory-access",
     Print::pt,
     {},
     {},
     {
         {"Exif.Image.Make", "Ascii", 6, "Canon"},
         {"Exif.Image.Orientation", "Short", 1, "top, left"},
         {"Exif.Image.XResolution", "Rational", 1, "180"},
         {"Exif.Image.YResolution", "Rational", 1, "180"},
         {"Exif.Image.ResolutionUnit", "Short", 1, "inch"},
         {"Exif.Image.DateTime", "Ascii", 20, "2003:12:14 12:01:44"},
         {"Exif.Image.YCbCrPositioning", "Short", 1, "Centered"},
         {"Exif.Image.ExifTag", "Long", 1, "196"},
         {"Exif.Photo.ExposureTime", "Rational", 1, "1/500 s"},
         {"Exif.Photo.FNumber", "Rational", 1, "F4.9"},
         {"Exif.Photo.ExifVersion", "Undefined", 4, "2.20"},
         {"Exif.Photo.DateTimeOriginal", "Ascii", 20, "2003:12:14 12:01:44"},
         {"Exif.Photo.DateTimeDigitized", "Ascii", 20, "2003:12:14 12:01:44"},
         {"Exif.Photo.ComponentsConfiguration", "Undefined", 4, "YCbCr"},
         {"Exif.Photo.CompressedBitsPerPixel", "Rational", 1, "5"},
         {"Exif.Photo.ShutterSpeedValue", "SRational", 1, "1/501 s"},
         {"Exif.Photo.ApertureValue", "Rational", 1, "F5"},
         {"Exif.Photo.ExposureBiasValue", "SRational", 1, "0 EV"},
         {"Exif.Photo.MaxApertureValue", "Rational", 1, "F2.8"},
         {"Exif.Photo.MeteringMode", "Short", 1, "Center weighted average"},
         {"Exif.Photo.Flash", "Short", 1, "No, auto"},
         {"Exif.Photo.FocalLength", "Rational", 1, "21.3 mm"},
         {"Exif.Photo.MakerNote", "Undefined", 450,
          "12 0 1 0 3 0 40 0 0 0 68 4 0 0 2 0 3 0 4 0 0 0 148 4 0 0 3 0 3 0 4 0 0 0 156 4 0 0 4 0 3 0 27 0 0 0 164 4 0 "
          "0 0 0 3 0 6 0 0 0 218 4 0 0 0 0 3 0 4 0 0 0 230 4 0 0 6 0 2 0 32 0 0 0 238 4 0 0 7 0 2 0 24 0 0 0 14 5 0 0 "
          "8 0 4 0 1 0 0 0 59 225 17 0 9 0 2 0 32 0 0 0 38 5 0 0 16 0 4 0 1 0 0 0 0 0 17 1 13 0 3 0 21 0 0 0 70 5 0 0 "
          "0 0 0 0 80 0 2 0 0 0 5 0 1 0 0 0 0 0 4 0 0 0 1 0 0 0 1 0 0 0 0 0 0 0 0 0 17 0 5 0 1 0 3 48 1 0 255 255 255 "
          "255 170 2 227 0 32 0 149 0 192 0 0 0 0 0 0 0 0 0 0 0 0 0 255 255 49 0 224 8 224 8 0 0 1 0 2 0 170 2 30 1 "
          "215 0 0 0 0 0 0 0 0 0 54 0 0 0 160 0 20 1 149 0 31 1 0 0 0 0 0 0 0 0 6 0 0 0 0 0 0 0 2 48 0 0 0 0 0 0 1 0 "
          "14 3 0 0 149 0 33 1 0 0 0 0 0 0 250 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 73 77 71 58 80 111 119 101 "
          "114 83 104 111 116 32 83 52 48 32 74 80 69 71 0 0 0 0 0 0 0 0 0 0 70 105 114 109 119 97 114 101 32 86 101 "
          "114 115 105 111 110 32 49 46 49 48 0 0 0 65 110 100 114 101 97 115 32 72 117 103 103 101 108 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 0 42 0 3 0 1 128 122 1 1 128 0 0 0 0 0 0 3 1 2 0 0 0 10 0 0 0 0 0 0 0 57 0 198 0 5 0 0 "
          "0 0 0 0 0"},
         {"Exif.MakerNote.Offset", "Long", 1, "942"},
         {"Exif.MakerNote.ByteOrder", "Ascii", 3, "II"},
         {"Exif.CanonCs.Macro", "Short", 1, "Off"},
         {"Exif.CanonCs.Selftimer", "Short", 1, "Off"},
         {"Exif.CanonCs.Quality", "Short", 1, "Superfine"},
         {"Exif.CanonCs.FlashMode", "Short", 1, "Auto"},
         {"Exif.CanonCs.DriveMode", "Short", 1, "Single / timer"},
         {"Exif.CanonCs.FocusMode", "Short", 1, "Single"},
         {"Exif.CanonCs.RecordMode", "Short", 1, "JPEG"},
         {"Exif.CanonCs.ImageSize", "Short", 1, "Large"},
         {"Exif.CanonCs.EasyMode", "Short", 1, "Manual"},
         {"Exif.CanonCs.DigitalZoom", "Short", 1, "None"},
         {"Exif.CanonCs.Contrast", "Short", 1, "Normal"},
         {"Exif.CanonCs.Saturation", "Short", 1, "Normal"},
         {"Exif.CanonCs.Sharpness", "Short", 1, "Normal"},
         {"Exif.CanonCs.ISOSpeed", "Short", 1, "100"},
         {"Exif.CanonCs.MeteringMode", "Short", 1, "Center-weighted average"},
         {"Exif.CanonCs.FocusType", "Short", 1, "Auto"},
         {"Exif.CanonCs.AFPoint", "Short", 1, "Center"},
         {"Exif.CanonCs.ExposureProgram", "Short", 1, "Program (P)"},
         {"Exif.CanonCs.LensType", "Short", 1, "n/a"},
         {"Exif.CanonCs.Lens", "Short", 3, "7.1 - 21.3 mm"},
         {"Exif.CanonCs.MaxAperture", "Short", 1, "F5"},
         {"Exif.CanonCs.MinAperture", "Short", 1, "F8"},
         {"Exif.CanonCs.FlashActivity", "Short", 1, "Did not fire"},
         {"Exif.CanonCs.FlashDetails", "Short", 1, ""},
         {"Exif.CanonCs.FocusContinuous", "Short", 1, "Single"},
         {"Exif.CanonCs.AESetting", "Short", 1, "Normal AE"},
         {"Exif.CanonCs.ImageStabilization", "Short", 1, "(65535)"},
         {"Exif.CanonCs.DisplayAperture", "Short", 1, "49"},
         {"Exif.CanonCs.ZoomSourceWidth", "Short", 1, "2272"},
         {"Exif.CanonCs.ZoomTargetWidth", "Short", 1, "2272"},
         {"Exif.CanonCs.SpotMeteringMode", "Short", 1, "AF Point"},
         {"Exif.Canon.FocalLength", "Short", 4, "21.3 mm"},
         {"Exif.Canon.CanonFlashInfo", "Short", 4, "0 0 0 0"},
         {"Exif.CanonSi.AutoISO", "Short", 1, "100"},
         {"Exif.CanonSi.ISOSpeed", "Short", 1, "100"},
         {"Exif.CanonSi.MeasuredEV", "Short", 1, "13.63"},
         {"Exif.CanonSi.TargetAperture", "Short", 1, "F5"},
         {"Exif.CanonSi.TargetShutterSpeed", "Short", 1, "1/501 s"},
         {"Exif.CanonSi.ExposureCompensation", "Short", 1, "0"},
         {"Exif.CanonSi.WhiteBalance", "Short", 1, "Auto"},
         {"Exif.CanonSi.SlowShutter", "Short", 1, "Off"},
         {"Exif.CanonSi.Sequence", "Short", 1, "0"},
         {"Exif.CanonSi.OpticalZoomCode", "Short", 1, "6"},
         {"Exif.CanonSi.CameraTemperature", "Short", 1, "--"},
         {"Exif.CanonSi.FlashGuideNumber", "Short", 1, "0"},
         {"Exif.CanonSi.AFPointUsed", "Short", 1, "3 focus points; center used"},
         {"Exif.CanonSi.FlashBias", "Short", 1, "0 EV"},
         {"Exif.CanonSi.AutoExposureBracketing", "Short", 1, "Off"},
         {"Exif.CanonSi.AEBBracketValue", "Short", 1, "0"},
         {"Exif.CanonSi.ControlMode", "Short", 1, "1"},
         {"Exif.CanonSi.SubjectDistance", "Short", 1, "7.82 m"},
         {"Exif.CanonSi.ApertureValue", "Short", 1, "F5"},
         {"Exif.CanonSi.ShutterSpeedValue", "Short", 1, "1/523 s"},
         {"Exif.CanonSi.MeasuredEV2", "Short", 1, "-6.00"},
         {"Exif.CanonSi.BulbDuration", "Short", 1, "0"},
         {"Exif.CanonSi.CameraType", "Short", 1, "Compact"},
         {"Exif.Canon.ImageType", "Ascii", 32, "IMG:PowerShot S40 JPEG"},
         {"Exif.Canon.FirmwareVersion", "Ascii", 24, "Firmware Version 1.10"},
         {"Exif.Canon.FileNumber", "Long", 1, "117-1771"},
         {"Exif.Canon.OwnerName", "Ascii", 32, "Andreas Huggel"},
         {"Exif.Canon.ModelID", "Long", 1, "PowerShot S40"},
         {"Exif.Canon.CameraInfo", "Short", 21, "42 3 32769 378 32769 0 0 0 259 2 0 10 0 0 0 57 198 5 0 0 0"},
         {"Exif.Photo.UserComment", "Undefined", 264, ""},
         {"Exif.Photo.FlashpixVersion", "Undefined", 4, "1.00"},
         {"Exif.Photo.ColorSpace", "Short", 1, "sRGB"},
         {"Exif.Photo.PixelXDimension", "Short", 1, "2272"},
         {"Exif.Photo.PixelYDimension", "Short", 1, "1704"},
         {"Exif.Photo.InteroperabilityTag", "Long", 1, "1416"},
         {"Exif.Iop.InteroperabilityIndex", "Ascii", 4, "R98"},
         {"Exif.Iop.InteroperabilityVersion", "Undefined", 4, "1.00"},
         {"Exif.Iop.RelatedImageWidth", "Short", 1, "2272"},
         {"Exif.Iop.RelatedImageLength", "Short", 1, "1704"},
         {"Exif.Photo.FocalPlaneXResolution", "Rational", 1, "8114.29"},
         {"Exif.Photo.FocalPlaneYResolution", "Rational", 1, "8114.29"},
         {"Exif.Photo.FocalPlaneResolutionUnit", "Short", 1, "inch"},
         {"Exif.Photo.SensingMethod", "Short", 1, "One-chip color area"},
         {"Exif.Photo.FileSource", "Undefined", 1, "Digital still camera"},
         {"Exif.Photo.CustomRendered", "Short", 1, "Normal process"},
         {"Exif.Photo.ExposureMode", "Short", 1, "Auto"},
         {"Exif.Photo.WhiteBalance", "Short", 1, "Auto"},
         {"Exif.Photo.DigitalZoomRatio", "Rational", 1, "1.0"},
         {"Exif.Photo.SceneCaptureType", "Short", 1, "Standard"},
         {"Exif.Thumbnail.Compression", "Short", 1, "JPEG (old-style)"},
         {"Exif.Thumbnail.XResolution", "Rational", 1, "180"},
         {"Exif.Thumbnail.YResolution", "Rational", 1, "180"},
         {"Exif.Thumbnail.ResolutionUnit", "Short", 1, "inch"},
         {"Exif.Thumbnail.JPEGInterchangeFormat", "Long", 1, "2036"},
         {"Exif.Thumbnail.JPEGInterchangeFormatLength", "Long", 1, "5448"},
     },
     ""},
    {"issue_981_1",
     "test_issue_981a.exv",
     Print::pa,
     {"Canon.AF"},
     {},
     {
         {"Exif.Canon.AFInfo", "Short", 48,
          "96 2 9 9 4752 3168 4272 2848 115 115 115 162 200 162 115 115 115 153 153 153 105 199 105 153 153 153 64409 "
          "64862 64862 0 0 0 674 674 1127 0 321 65215 603 0 64933 321 65215 0 16 256 0 65535"},
         {"Exif.Canon.AFInfoSize", "SShort", 1, "96"},
         {"Exif.Canon.AFAreaMode", "SShort", 1, "Single-point AF"},
         {"Exif.Canon.AFNumPoints", "SShort", 1, "9"},
         {"Exif.Canon.AFValidPoints", "SShort", 1, "9"},
         {"Exif.Canon.AFCanonImageWidth", "SShort", 1, "4752"},
         {"Exif.Canon.AFCanonImageHeight", "SShort", 1, "3168"},
         {"Exif.Canon.AFImageWidth", "SShort", 1, "4272"},
         {"Exif.Canon.AFImageHeight", "SShort", 1, "2848"},
         {"Exif.Canon.AFAreaWidths", "SShort", 9, "115 115 115 162 200 162 115 115 115"},
         {"Exif.Canon.AFAreaHeights", "SShort", 9, "153 153 153 105 199 105 153 153 153"},
         {"Exif.Canon.AFXPositions", "SShort", 9, "-1127 -674 -674 0 0 0 674 674 1127"},
         {"Exif.Canon.AFYPositions", "SShort", 9, "0 321 -321 603 0 -603 321 -321 0"},
         {"Exif.Canon.AFPointsInFocus", "Short", 1, "4"},
         {"Exif.Canon.AFPointsSelected", "Short", 1, "8"},
         {"Exif.Canon.AFPointsUnusable", "Short", 1, "(none)"},
     },
     ""},
    {"issue_981_2",
     "test_issue_981b.exv",
     Print::pa,
     {"Canon.AF"},
     {},
     {
         {"Exif.Canon.AFInfo", "Short", 273,
          "546 2 63 61 6720 4480 6720 4480 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 "
          "218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 "
          "218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 0 0 218 218 218 218 218 218 218 218 218 218 218 "
          "218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 "
          "218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 0 0 65200 64790 "
          "64435 64099 63764 336 0 65200 64099 63764 1772 1437 1101 746 336 0 1437 1101 746 336 0 65200 64790 64435 "
          "336 0 65200 64790 64435 64099 63764 1772 64790 64435 64099 63764 1772 1437 1101 746 63764 1772 1437 1101 "
          "746 336 0 65200 1101 746 336 0 65200 64790 64435 64099 336 0 65200 1772 1437 0 0 547 625 625 625 625 821 "
          "821 821 308 308 625 625 625 625 547 547 308 308 308 274 274 274 308 308 0 0 0 0 0 0 0 308 65228 65228 65228 "
          "65228 0 0 0 0 64911 65228 65228 65228 65228 65262 65262 65262 64911 64911 64989 64989 64989 64911 64911 "
          "64911 64715 64715 64715 64911 64911 0 0 0 512 0 0 0 512 0 0 0 0 0 0 65535"},
         {"Exif.Canon.AFInfoSize", "SShort", 1, "546"},
         {"Exif.Canon.AFAreaMode", "SShort", 1, "Single-point AF"},
         {"Exif.Canon.AFNumPoints", "SShort", 1, "63"},
         {"Exif.Canon.AFValidPoints", "SShort", 1, "61"},
         {"Exif.Canon.AFCanonImageWidth", "SShort", 1, "6720"},
         {"Exif.Canon.AFCanonImageHeight", "SShort", 1, "4480"},
         {"Exif.Canon.AFImageWidth", "SShort", 1, "6720"},
         {"Exif.Canon.AFImageHeight", "SShort", 1, "4480"},
         {"Exif.Canon.AFAreaWidths", "SShort", 63,
          "218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 "
          "218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 "
          "218 218 218 218 218 218 218 0 0"},
         {"Exif.Canon.AFAreaHeights", "SShort", 63,
          "218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 "
          "218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 218 "
          "218 218 218 218 218 218 218 0 0"},
         {"Exif.Canon.AFXPositions", "SShort", 63,
          "-336 -746 -1101 -1437 -1772 336 0 -336 -1437 -1772 1772 1437 1101 746 336 0 1437 1101 746 336 0 -336 -746 "
          "-1101 336 0 -336 -746 -1101 -1437 -1772 1772 -746 -1101 -1437 -1772 1772 1437 1101 746 -1772 1772 1437 1101 "
          "746 336 0 -336 1101 746 336 0 -336 -746 -1101 -1437 336 0 -336 1772 1437 0 0"},
         {"Exif.Canon.AFYPositions", "SShort", 63,
          "547 625 625 625 625 821 821 821 308 308 625 625 625 625 547 547 308 308 308 274 274 274 308 308 0 0 0 0 0 0 "
          "0 308 -308 -308 -308 -308 0 0 0 0 -625 -308 -308 -308 -308 -274 -274 -274 -625 -625 -547 -547 -547 -625 "
          "-625 -625 -821 -821 -821 -625 -625 0 0"},
         {"Exif.Canon.AFPointsInFocus", "Short", 4, "25"},
         {"Exif.Canon.AFPointsSelected", "Short", 4, "25"},
         {"Exif.Canon.AFPointsUnusable", "Short", 4, "(none)"},
     },
     ""},
    {"issue_981_3",
     "test_issue_981c.exv",
     Print::pv,
     {"Points"},
     {},
     {
         {"Exif.Canon.AFNumPoints", "SShort", 1, "63"},
         {"Exif.Canon.AFValidPoints", "SShort", 1, "61"},
         {"Exif.Canon.AFPointsInFocus", "Short", 4, "0 560 57344 0"},
         {"Exif.Canon.AFPointsSelected", "Short", 4, "0 1848 57344 0"},
         {"Exif.Canon.AFPointsUnusable", "Short", 4, "0 0 0 0"},
     },
     ""},
    {"issue_981_4",
     "test_issue_981c.exv",
     Print::pt,
     {"Points"},
     {},
     {
         {"Exif.Canon.AFNumPoints", "SShort", 1, "63"},
         {"Exif.Canon.AFValidPoints", "SShort", 1, "61"},
         {"Exif.Canon.AFPointsInFocus", "Short", 4, "20,21,25,45,46,47"},
         {"Exif.Canon.AFPointsSelected", "Short", 4, "19,20,21,24,25,26,45,46,47"},
         {"Exif.Canon.AFPointsUnusable", "Short", 4, "(none)"},
     },
     ""},
    {"issue_981_5",
     "test_issue_981d.exv",
     Print::pv,
     {"Unusable"},
     {},
     {
         {"Exif.Canon.AFPointsUnusable", "Short", 4, "3608 49152 792 6272"},
     },
     ""},
    {"issue_981_6",
     "test_issue_981d.exv",
     Print::pt,
     {"Unusable"},
     {},
     {
         {"Exif.Canon.AFPointsUnusable", "Short", 4, "3,4,9,10,11,30,31,35,36,40,41,55,59,60"},
     },
     ""},
    {"pr_1456_1",
     "Sigma_14-24mm_F2.8_DG_HSM_A_for_EOS.exv",
     Print::pa,
     {"lensType/i"},
     {},
     {
         {"Exif.CanonCs.LensType", "Short", 1, "Sigma 14-24mm f/2.8 DG HSM | A"},
     },
     ""},
    {"pr_1456_2",
     "Sigma_28mm_F1.4_DG_HSM_A_for_EOS.exv",
     Print::pa,
     {"lensType/i"},
     {},
     {
         {"Exif.CanonCs.LensType", "Short", 1, "Sigma 28mm f/1.4 DG HSM | A"},
     },
     ""},
    {"pr_1456_3",
     "Sigma_35mm_F1.4_DG_HSM_A_for_EOS.exv",
     Print::pa,
     {"lensType/i"},
     {},
     {
         {"Exif.CanonCs.LensType", "Short", 1, "Sigma 35mm f/1.4 DG HSM | A"},
     },
     ""},
    {"pr_1456_4",
     "Sigma_40mm_F1.4_DG_HSM_A_for_EOS.exv",
     Print::pa,
     {"lensType/i"},
     {},
     {
         {"Exif.CanonCs.LensType", "Short", 1, "Sigma 40mm f/1.4 DG HSM | A"},
     },
     ""},
    {"pr_1456_5",
     "Sigma_50mm_F1.4_DG_HSM_A_for_EOS.exv",
     Print::pa,
     {"lensType/i"},
     {},
     {
         {"Exif.CanonCs.LensType", "Short", 1, "Sigma 50mm f/1.4 DG HSM | A"},
     },
     ""},
    {"pr_1456_6",
     "Sigma_60-600mm_F4.5-6.3_DG_OS_HSM_S_for_EOS.exv",
     Print::pa,
     {"lensType/i"},
     {},
     {
         {"Exif.CanonCs.LensType", "Short", 1, "Sigma 60-600mm f/4.5-6.3 DG OS HSM | S"},
     },
     ""},
    {"pr_1792_1",
     "test_issue_1464.exv",
     Print::pa,
     {"SonyMisc2b"},
     {},
     {
         {"Exif.SonyMisc2b.ExposureProgram", "Byte", 1, "Shutter speed priority AE"},
         {"Exif.SonyMisc2b.IntelligentAuto", "Byte", 1, "Off"},
         {"Exif.SonyMisc2b.LensZoomPosition", "Short", 1, "100%"},
         {"Exif.SonyMisc2b.FocusPosition2", "Byte", 1, "0"},
     },
     ""},
    {"pr_1792_2",
     "exiv2-bug1153Aa.exv",
     Print::pa,
     {"SonyMisc2b"},
     {},
     {
         {"Exif.SonyMisc2b.ExposureProgram", "Byte", 1, "Aperture-priority AE"},
         {"Exif.SonyMisc2b.IntelligentAuto", "Byte", 1, "Off"},
         {"Exif.SonyMisc2b.LensZoomPosition", "Short", 1, "0%"},
         {"Exif.SonyMisc2b.FocusPosition2", "Byte", 1, "0"},
     },
     ""},
    {"pr_1792_3", "exiv2-pr906.exv", Print::pa, {"SonyMisc2b"}, {}, {}, ""},
    {"pr_1800_1",
     "exiv2-SonyILCE-7SM3.exv",
     Print::pa,
     {"SonyMisc3c"},
     {},
     {
         {"Exif.SonyMisc3c.ReleaseMode2", "Byte", 1, "Normal"},
         {"Exif.SonyMisc3c.ShotNumberSincePowerUp", "Long", 1, "n/a"},
         {"Exif.SonyMisc3c.SequenceImageNumber", "Long", 1, "1"},
         {"Exif.SonyMisc3c.SequenceLength1", "Byte", 1, "1 shot"},
         {"Exif.SonyMisc3c.SequenceFileNumber", "Long", 1, "1"},
         {"Exif.SonyMisc3c.SequenceLength2", "Byte", 1, "1 file"},
         {"Exif.SonyMisc3c.CameraOrientation", "Byte", 1, "Horizontal (normal)"},
         {"Exif.SonyMisc3c.Quality2", "Byte", 1, "Raw + JPEG"},
         {"Exif.SonyMisc3c.SonyImageHeight", "Short", 1, "n/a"},
         {"Exif.SonyMisc3c.ModelReleaseYear", "Byte", 1, "n/a"},
     },
     ""},
    {"pr_1800_2",
     "exiv2-SonyDSC-HX60V.exv",
     Print::pa,
     {"SonyMisc3c"},
     {},
     {
         {"Exif.SonyMisc3c.ReleaseMode2", "Byte", 1, "Normal"},
         {"Exif.SonyMisc3c.ShotNumberSincePowerUp", "Long", 1, "4"},
         {"Exif.SonyMisc3c.SequenceImageNumber", "Long", 1, "1"},
         {"Exif.SonyMisc3c.SequenceLength1", "Byte", 1, "1 shot"},
         {"Exif.SonyMisc3c.SequenceFileNumber", "Long", 1, "1"},
         {"Exif.SonyMisc3c.SequenceLength2", "Byte", 1, "1 file"},
         {"Exif.SonyMisc3c.CameraOrientation", "Byte", 1, "Horizontal (normal)"},
         {"Exif.SonyMisc3c.Quality2", "Byte", 1, "JPEG"},
         {"Exif.SonyMisc3c.SonyImageHeight", "Short", 1, "3888"},
         {"Exif.SonyMisc3c.ModelReleaseYear", "Byte", 1, "2014"},
     },
     ""},
    {"pr_1800_3",
     "exiv2-bug1153Aa.exv",
     Print::pa,
     {"SonyMisc3c"},
     {},
     {
         {"Exif.SonyMisc3c.ReleaseMode2", "Byte", 1, "Normal"},
         {"Exif.SonyMisc3c.ShotNumberSincePowerUp", "Long", 1, "2"},
         {"Exif.SonyMisc3c.SequenceImageNumber", "Long", 1, "1"},
         {"Exif.SonyMisc3c.SequenceLength1", "Byte", 1, "1 shot"},
         {"Exif.SonyMisc3c.SequenceFileNumber", "Long", 1, "1"},
         {"Exif.SonyMisc3c.SequenceLength2", "Byte", 1, "1 file"},
         {"Exif.SonyMisc3c.CameraOrientation", "Byte", 1, "Horizontal (normal)"},
         {"Exif.SonyMisc3c.Quality2", "Byte", 1, "Raw + JPEG"},
         {"Exif.SonyMisc3c.SonyImageHeight", "Short", 1, "4000"},
         {"Exif.SonyMisc3c.ModelReleaseYear", "Byte", 1, "2014"},
     },
     ""},
    {"pr_1800_4", "test_issue_1464.exv", Print::pa, {"SonyMisc3c"}, {}, {}, ""},
    {"pr_1926_1",
     "exiv2-bug1153Ja.exv",
     Print::pa,
     {"AmbientTemperature"},
     {},
     {
         {"Exif.Sony2Fp.AmbientTemperature", "SByte", 1, "n/a"},
     },
     ""},
    {"pr_1926_2",
     "exiv2-bug1145a.exv",
     Print::pa,
     {"SonyMisc1"},
     {},
     {
         {"Exif.SonyMisc1.CameraTemperature", "SByte", 1, "n/a"},
     },
     ""},
    {"pr_1994_1",
     "pr_1994_poc1.jpg",
     Print::pa,
     {"NikonFl3"},
     {},
     {
         {"Exif.NikonFl3.Version", "Undefined", 4, "1.04"},
         {"Exif.NikonFl3.FlashSource", "Byte", 1, "None"},
         {"Exif.NikonFl3.ExternalFlashFirmware", "Short", 1, "n/a"},
         {"Exif.NikonFl3.ExternalFlashFlags", "Byte", 1, "Fired"},
         {"Exif.NikonFl3.FlashFocalLength", "Byte", 1, "n/a"},
         {"Exif.NikonFl3.RepeatingFlashRate", "Byte", 1, "n/a"},
         {"Exif.NikonFl3.RepeatingFlashCount", "Byte", 1, "n/a"},
         {"Exif.NikonFl3.FlashGNDistance", "Byte", 1, "n/a"},
         {"Exif.NikonFl3.FlashColorFilter", "Byte", 1, "None"},
     },
     ""},
    {"pr_1994_2",
     "pr_1994_poc2.jpg",
     Print::pa,
     {"NikonFl3"},
     {},
     {
         {"Exif.NikonFl3.Version", "Undefined", 4, "1.05"},
         {"Exif.NikonFl3.FlashSource", "Byte", 1, "None"},
         {"Exif.NikonFl3.ExternalFlashFirmware", "Short", 1, "n/a"},
         {"Exif.NikonFl3.ExternalFlashFlags", "Byte", 1, "Fired"},
         {"Exif.NikonFl3.FlashFocalLength", "Byte", 1, "n/a"},
         {"Exif.NikonFl3.RepeatingFlashRate", "Byte", 1, "n/a"},
         {"Exif.NikonFl3.RepeatingFlashCount", "Byte", 1, "n/a"},
         {"Exif.NikonFl3.FlashGNDistance", "Byte", 1, "n/a"},
         {"Exif.NikonFl3.FlashColorFilter", "Byte", 1, "None"},
     },
     ""},
    {"pr_1436",
     "IMG_1361.dng",
     Print::pa,
     {"NewSubfile", "Photometric", "ProfileGainTableMap", "Semantic"},
     {},
     {
         {"Exif.Image.NewSubfileType", "Long", 1, "Thumbnail/Preview image"},
         {"Exif.Image.PhotometricInterpretation", "Short", 1, "YCbCr"},
         {"Exif.SubImage1.NewSubfileType", "Long", 1, "Primary image"},
         {"Exif.SubImage1.PhotometricInterpretation", "Short", 1, "Linear Raw"},
         {"Exif.SubImage1.ProfileGainTableMap", "Undefined", 49408,
          "0 0 0 6 0 0 0 8 63 195 163 229 0 0 0 0 63 190 121 231 192 0 0 0 63 189 204 135 160 0 0 0 63 181 85 85 96 0 "
          "0 0 0 0 1 1 60 214 111 0 61 180 87 147 60 17 165 57 0 0 0 0 61 252 39 250 64 18 29 225 64 18 29 225 64 18 "
          "29 225 64 18 29 225 64 18 29 225 63 255 23 191 63 234 192 16 63 220 55 158 63 209 66 191 63 200 203 149 63 "
          "194 5 64 63 188 111 233 63 183 210 200 63 181 236 197 63 180 85 43 63 177 47 135 63 176 16 209 63 176 170 "
          "33 63 177 43 111 63 176 64 150 63 176 186 60 63 175 234 146 63 175 45 202 63 175 163 1 63 174 248 240 63 "
          "174 87 180 63 174 204 180 63 174 57 13 63 174 167 78 63 175 75 216 63 176 54 17 63 177 119 144 63 180 37 1 "
          "63 178 238 38 63 179 26 86 63 179 161 100 63 179 86 173 63 178 35 218 63 177 54 27 63 177 243 251 63 177 "
          "191 238 63 174 228 163 63 173 191 140 63 172 229 51 63 170 165 31 63 168 147 5 63 166 176 80 63 163 37 169 "
          "63 161 147 3 63 158 71 85 63 157 1 183 63 153 238 24 63 150 248 197 63 148 31 192 63 145 97 188 63 142 189 "
          "63 63 142 8 160 63 139 138 205 63 137 34 248 63 134 208 4 63 132 144 228 63 130 100 149 63 128 74 54 63 124 "
          "129 225 63 120 143 230 63 116 188 249 63 113 7 181 63 109 110 197 63 105 240 239 63 102 140 251 63 99 65 "
          "213 63 96 14 110 63 92 241 203 63 89 234 250 63 86 249 27 63 84 27 84 63 81 80 223 63 78 152 246 63 75 242 "
          "231 63 73 94 1 63 70 217 162 63 68 101 43 63 66 0 9 63 63 169 172 63 61 97 142 63 59 39 48 63 56 250 21 63 "
          "54 217 202 63 52 197 220 63 50 189 227 63 48 193 119 63 46 208 56 63 44 233 200 63 43 13 206 63 41 59 246 "
          "63 39 115 236 63 37 181 99 63 36 0 13 63 34 83 165 63 32 175 229 63 31 20 137 63 29 129 83 63 27 246 6 63 "
          "26 114 102 63 24 246 57 63 23 129 75 63 22 19 101 63 20 172 86 63 19 75 238 63 17 241 253 63 16 158 87 63 "
          "15 80 206 63 14 9 59 63 12 199 118 63 11 139 84 63 10 84 178 63 9 35 108 63 7 247 93 63 6 208 100 63 5 174 "
          "97 63 4 145 51 63 3 120 187 63 2 100 220 63 1 85 123 63 0 74 122 62 254 135 127 62 252 130 93 62 250 133 99 "
          "62 248 144 92 62 246 163 27 62 244 189 112 62 242 223 48 62 241 8 48 62 239 56 70 62 237 111 73 62 235 173 "
          "17 62 233 241 119 62 232 60 88 62 230 141 141 62 228 228 246 62 227 66 110 62 225 165 216 62 224 15 15 62 "
          "222 125 249 62 220 242 116 62 219 108 99 62 217 235 170 62 216 112 45 62 214 249 207 62 213 136 121 62 212 "
          "28 14 62 210 180 121 62 209 81 158 62 207 243 104 62 206 153 188 62 205 68 136 62 203 243 179 62 202 167 40 "
          "62 201 94 212 62 200 26 160 62 198 218 122 62 197 158 78 62 196 102 9 62 195 49 153 62 194 0 236 62 192 211 "
          "240 62 191 170 147 62 190 132 199 62 189 98 122 62 188 67 158 62 187 40 32 62 186 15 245 62 184 251 11 62 "
          "183 233 84 62 182 218 195 62 181 207 71 62 180 198 216 62 179 193 100 62 178 190 226 62 177 191 66 62 176 "
          "194 121 62 175 200 124 62 174 209 62 62 173 220 179 62 172 234 210 62 171 251 141 62 171 14 218 62 170 36 "
          "175 62 169 61 2 62 168 87 202 62 167 116 251 62 166 148 141 62 165 182 117 62 164 218 168 62 164 1 33 62 "
          "163 41 213 62 162 84 187 62 161 129 204 62 160 176 254 62 159 226 72 62 159 21 166 62 158 75 10 62 157 130 "
          "113 62 156 187 211 62 155 247 37 62 155 52 100 62 154 115 134 62 153 180 133 62 152 247 90 62 152 59 255 62 "
          "151 130 108 62 150 202 156 62 150 20 136 62 149 96 41 62 148 173 122 62 147 252 115 62 147 77 17 62 146 159 "
          "77 62 145 243 32 62 145 72 136 62 144 159 123 62 143 247 246 62 143 81 244 62 142 173 111 62 142 10 97 62 "
          "141 104 199 62 140 200 155 62 140 41 216 62 139 140 121 62 138 240 123 62 138 85 216 62 137 188 139 62 137 "
          "36 145 62 136 141 230 62 135 248 130 62 135 100 100 62 134 209 137 62 134 63 235 62 133 175 132 62 133 32 "
          "84 62 132 146 86 62 132 5 133 62 131 121 221 62 130 239 93 62 130 101 255 62 129 221 192 62 129 86 156 62 "
          "128 208 145 62 128 75 154 62 127 143 102 62 126 137 185 62 125 134 32 62 124 132 151 62 123 133 22 62 122 "
          "135 152 62 121 140 26 62 120 146 143 64 18 31 160 64 18 31 160 64 18 31 160 64 18 31 160 64 18 31 160 64 2 "
          "51 226 63 239 45 112 63 223 241 212 63 209 68 151 63 200 204 154 63 194 5 156 63 188 111 190 63 183 210 42 "
          "63 179 225 132 63 178 110 165 63 175 104 214 63 172 189 221 63 173 136 190 63 172 195 143 63 173 114 169 63 "
          "172 194 198 63 172 29 67 63 171 140 131 63 171 2 226 63 170 137 247 63 171 41 221 63 170 180 155 63 170 76 "
          "56 63 169 230 204 63 170 128 236 63 171 88 4 63 172 119 93 63 173 235 81 63 172 160 190 63 172 159 83 63 "
          "172 230 117 63 172 101 243 63 172 43 141 63 171 16 78 63 170 51 177 63 169 152 26 63 167 250 106 63 166 142 "
          "219 63 165 90 6 63 164 96 157 63 162 42 150 63 160 24 113 63 158 47 78 63 156 108 184 63 154 207 239 63 153 "
          "90 7 63 150 89 46 63 149 36 44 63 146 84 89 63 143 159 47 63 142 187 124 63 140 47 146 63 137 186 59 63 135 "
          "90 151 63 133 15 140 63 130 216 20 63 128 179 16 63 128 73 208 63 124 129 64 63 120 143 115 63 116 188 156 "
          "63 113 7 112 63 109 110 152 63 105 240 215 63 102 140 233 63 99 65 200 63 96 14 103 63 92 241 200 63 89 234 "
          "249 63 86 249 27 63 84 27 86 63 81 80 224 63 78 152 249 63 75 242 233 63 73 94 5 63 70 217 165 63 68 101 46 "
          "63 66 0 11 63 63 169 175 63 61 97 146 63 59 39 51 63 56 250 24 63 54 217 205 63 52 197 224 63 50 189 230 63 "
          "48 193 123 63 46 208 59 63 44 233 203 63 43 13 209 63 41 59 249 63 39 115 238 63 37 181 100 63 36 0 14 63 "
          "34 83 167 63 32 175 231 63 31 20 139 63 29 129 85 63 27 246 7 63 26 114 102 63 24 246 57 63 23 129 75 63 22 "
          "19 103 63 20 172 88 63 19 75 240 63 17 241 255 63 16 158 89 63 15 80 210 63 14 9 63 63 12 199 120 63 11 139 "
          "86 63 10 84 181 63 9 35 110 63 7 247 95 63 6 208 102 63 5 174 98 63 4 145 52 63 3 120 188 63 2 100 222 63 1 "
          "85 124 63 0 74 122 62 254 135 126 62 252 130 95 62 250 133 101 62 248 144 94 62 246 163 30 62 244 189 116 "
          "62 242 223 53 62 241 8 51 62 239 56 73 62 237 111 74 62 235 173 18 62 233 241 119 62 232 60 88 62 230 141 "
          "142 62 228 228 247 62 227 66 114 62 225 165 218 62 224 15 17 62 222 125 249 62 220 242 116 62 219 108 99 62 "
          "217 235 171 62 216 112 46 62 214 249 210 62 213 136 125 62 212 28 18 62 210 180 124 62 209 81 161 62 207 "
          "243 107 62 206 153 191 62 205 68 139 62 203 243 182 62 202 167 44 62 201 94 214 62 200 26 163 62 198 218 "
          "125 62 197 158 80 62 196 102 11 62 195 49 154 62 194 0 236 62 192 211 240 62 191 170 149 62 190 132 201 62 "
          "189 98 124 62 188 67 159 62 187 40 34 62 186 15 246 62 184 251 11 62 183 233 84 62 182 218 195 62 181 207 "
          "71 62 180 198 216 62 179 193 100 62 178 190 226 62 177 191 66 62 176 194 121 62 175 200 124 62 174 209 62 "
          "62 173 220 179 62 172 234 210 62 171 251 141 62 171 14 219 62 170 36 177 62 169 61 5 62 168 87 205 62 167 "
          "116 253 62 166 148 143 62 165 182 119 62 164 218 171 62 164 1 35 62 163 41 216 62 162 84 190 62 161 129 206 "
          "62 160 176 254 62 159 226 73 62 159 21 166 62 158 75 10 62 157 130 113 62 156 187 211 62 155 247 37 62 155 "
          "52 100 62 154 115 134 62 153 180 133 62 152 247 90 62 152 59 255 62 151 130 108 62 150 202 156 62 150 20 "
          "136 62 149 96 42 62 148 173 122 62 147 252 117 62 147 77 19 62 146 159 78 62 145 243 33 62 145 72 136 62 "
          "144 159 123 62 143 247 246 62 143 81 244 62 142 173 111 62 142 10 97 62 141 104 199 62 140 200 155 62 140 "
          "41 216 62 139 140 121 62 138 240 123 62 138 85 216 62 137 188 139 62 137 36 145 62 136 141 230 62 135 248 "
          "130 62 135 100 100 62 134 209 137 62 134 63 235 62 133 175 132 62 133 32 84 62 132 146 86 62 132 5 133 62 "
          "131 121 221 62 130 239 93 62 130 101 255 62 129 221 192 62 129 86 156 62 128 208 145 62 128 75 154 62 127 "
          "143 102 62 126 137 185 62 125 134 32 62 124 132 151 62 123 133 22 62 122 135 152 62 121 140 26 62 120 146 "
          "143 64 21 116 42 64 21 116 42 64 21 116 42 64 21 116 42 64 21 116 42 64 7 135 50 63 252 125 27 63 239 39 "
          "239 63 229 55 199 63 218 122 140 63 209 239 187 63 202 242 133 63 197 21 9 63 192 40 40 63 187 239 103 63 "
          "184 64 118 63 181 13 72 63 179 203 32 63 177 44 200 63 176 64 197 63 175 102 19 63 174 165 243 63 173 247 "
          "72 63 172 43 77 63 171 165 163 63 171 42 31 63 169 175 64 63 169 79 245 63 168 242 251 63 168 161 147 63 "
          "168 132 46 63 168 157 232 63 168 253 181 63 167 174 96 63 167 140 93 63 166 173 179 63 167 14 155 63 165 "
          "158 193 63 164 96 83 63 164 109 166 63 163 161 209 63 161 230 113 63 161 131 187 63 160 41 190 63 158 252 "
          "142 63 157 255 199 63 155 225 143 63 153 226 236 63 153 108 27 63 151 185 106 63 150 41 133 63 147 57 4 63 "
          "145 225 205 63 144 172 45 63 141 255 38 63 141 1 218 63 138 126 27 63 136 16 130 63 135 89 219 63 133 14 "
          "255 63 130 215 178 63 128 178 193 63 125 63 10 63 121 58 78 63 120 143 56 63 116 188 115 63 113 7 85 63 109 "
          "110 141 63 105 240 217 63 102 140 241 63 99 65 211 63 96 14 118 63 92 241 219 63 89 235 12 63 86 249 46 63 "
          "84 27 107 63 81 80 245 63 78 153 14 63 75 242 254 63 73 94 25 63 70 217 186 63 68 101 67 63 66 0 34 63 63 "
          "169 197 63 61 97 168 63 59 39 73 63 56 250 45 63 54 217 224 63 52 197 243 63 50 189 248 63 48 193 140 63 46 "
          "208 78 63 44 233 222 63 43 13 229 63 41 60 12 63 39 116 2 63 37 181 120 63 36 0 34 63 34 83 187 63 32 175 "
          "250 63 31 20 158 63 29 129 103 63 27 246 26 63 26 114 120 63 24 246 75 63 23 129 93 63 22 19 119 63 20 172 "
          "105 63 19 76 1 63 17 242 17 63 16 158 105 63 15 80 226 63 14 9 78 63 12 199 135 63 11 139 102 63 10 84 195 "
          "63 9 35 125 63 7 247 109 63 6 208 116 63 5 174 112 63 4 145 65 63 3 120 202 63 2 100 235 63 1 85 137 63 0 "
          "74 135 62 254 135 152 62 252 130 122 62 250 133 128 62 248 144 121 62 246 163 55 62 244 189 139 62 242 223 "
          "75 62 241 8 73 62 239 56 93 62 237 111 96 62 235 173 38 62 233 241 140 62 232 60 108 62 230 141 162 62 228 "
          "229 11 62 227 66 133 62 225 165 238 62 224 15 37 62 222 126 13 62 220 242 135 62 219 108 119 62 217 235 188 "
          "62 216 112 63 62 214 249 226 62 213 136 140 62 212 28 32 62 210 180 140 62 209 81 177 62 207 243 122 62 206 "
          "153 207 62 205 68 153 62 203 243 198 62 202 167 57 62 201 94 228 62 200 26 175 62 198 218 136 62 197 158 92 "
          "62 196 102 23 62 195 49 167 62 194 0 250 62 192 211 254 62 191 170 161 62 190 132 213 62 189 98 136 62 188 "
          "67 170 62 187 40 45 62 186 16 0 62 184 251 21 62 183 233 94 62 182 218 205 62 181 207 83 62 180 198 226 62 "
          "179 193 110 62 178 190 235 62 177 191 75 62 176 194 129 62 175 200 132 62 174 209 70 62 173 220 187 62 172 "
          "234 217 62 171 251 149 62 171 14 226 62 170 36 185 62 169 61 13 62 168 87 211 62 167 117 4 62 166 148 148 "
          "62 165 182 123 62 164 218 175 62 164 1 40 62 163 41 220 62 162 84 194 62 161 129 211 62 160 177 5 62 159 "
          "226 80 62 159 21 173 62 158 75 17 62 157 130 118 62 156 187 215 62 155 247 42 62 155 52 104 62 154 115 138 "
          "62 153 180 138 62 152 247 95 62 152 60 2 62 151 130 112 62 150 202 159 62 150 20 139 62 149 96 43 62 148 "
          "173 125 62 147 252 119 62 147 77 21 62 146 159 81 62 145 243 37 62 145 72 139 62 144 159 127 62 143 247 249 "
          "62 143 81 247 62 142 173 112 62 142 10 99 62 141 104 201 62 140 200 156 62 140 41 218 62 139 140 124 62 138 "
          "240 125 62 138 85 218 62 137 188 141 62 137 36 147 62 136 141 229 62 135 248 131 62 135 100 102 62 134 209 "
          "137 62 134 63 235 62 133 175 133 62 133 32 85 62 132 146 87 62 132 5 133 62 131 121 223 62 130 239 93 62 "
          "130 101 255 62 129 221 192 62 129 86 156 62 128 208 145 62 128 75 154 62 127 143 102 62 126 137 185 62 125 "
          "134 32 62 124 132 151 62 123 133 22 62 122 135 152 62 121 140 26 62 120 146 143 64 38 19 116 64 38 19 116 "
          "64 38 19 116 64 38 19 116 64 38 19 116 64 26 38 142 64 18 41 152 64 12 116 147 64 9 220 200 64 3 99 89 63 "
          "252 119 95 63 244 8 27 63 236 248 137 63 231 5 60 63 223 253 226 63 219 179 52 63 214 73 189 63 211 12 18 "
          "63 208 49 145 63 205 157 88 63 204 164 185 63 201 60 172 63 199 82 165 63 196 113 167 63 194 227 150 63 191 "
          "90 188 63 189 33 224 63 187 61 156 63 185 164 89 63 183 82 217 63 182 83 193 63 180 145 117 63 180 37 53 63 "
          "177 218 171 63 176 226 49 63 175 21 135 63 173 130 52 63 172 43 253 63 171 15 242 63 169 0 216 63 168 88 "
          "188 63 166 179 189 63 163 250 170 63 162 175 61 63 161 151 211 63 159 88 206 63 158 163 5 63 156 175 145 63 "
          "154 227 2 63 153 58 67 63 150 42 213 63 148 189 238 63 147 116 154 63 144 173 22 63 143 158 72 63 141 2 144 "
          "63 140 47 25 63 137 185 222 63 135 90 85 63 133 15 99 63 130 216 4 63 128 179 9 63 128 73 210 63 124 129 89 "
          "63 120 143 159 63 116 188 205 63 113 7 163 63 109 110 207 63 105 241 17 63 102 141 36 63 99 66 3 63 96 14 "
          "163 63 92 242 5 63 89 235 53 63 86 249 86 63 84 27 144 63 81 81 27 63 78 153 49 63 75 243 34 63 73 94 60 63 "
          "70 217 220 63 68 101 101 63 66 0 66 63 63 169 228 63 61 97 198 63 59 39 103 63 56 250 75 63 54 217 255 63 "
          "52 198 18 63 50 190 24 63 48 193 172 63 46 208 109 63 44 233 253 63 43 14 3 63 41 60 41 63 39 116 30 63 37 "
          "181 147 63 36 0 61 63 34 83 212 63 32 176 19 63 31 20 183 63 29 129 129 63 27 246 50 63 26 114 145 63 24 "
          "246 100 63 23 129 118 63 22 19 144 63 20 172 130 63 19 76 25 63 17 242 40 63 16 158 129 63 15 80 249 63 14 "
          "9 101 63 12 199 158 63 11 139 124 63 10 84 218 63 9 35 146 63 7 247 131 63 6 208 138 63 5 174 133 63 4 145 "
          "87 63 3 120 223 63 2 101 0 63 1 85 158 63 0 74 156 62 254 135 192 62 252 130 160 62 250 133 165 62 248 144 "
          "157 62 246 163 92 62 244 189 175 62 242 223 110 62 241 8 108 62 239 56 129 62 237 111 130 62 235 173 72 62 "
          "233 241 174 62 232 60 140 62 230 141 193 62 228 229 40 62 227 66 161 62 225 166 7 62 224 15 63 62 222 126 "
          "38 62 220 242 162 62 219 108 143 62 217 235 214 62 216 112 88 62 214 249 252 62 213 136 164 62 212 28 56 62 "
          "210 180 162 62 209 81 198 62 207 243 143 62 206 153 227 62 205 68 176 62 203 243 218 62 202 167 78 62 201 "
          "94 249 62 200 26 196 62 198 218 157 62 197 158 111 62 196 102 42 62 195 49 186 62 194 1 11 62 192 212 15 62 "
          "191 170 179 62 190 132 229 62 189 98 153 62 188 67 187 62 187 40 62 62 186 16 17 62 184 251 37 62 183 233 "
          "109 62 182 218 220 62 181 207 96 62 180 198 239 62 179 193 124 62 178 190 248 62 177 191 88 62 176 194 143 "
          "62 175 200 144 62 174 209 82 62 173 220 200 62 172 234 230 62 171 251 160 62 171 14 238 62 170 36 195 62 "
          "169 61 22 62 168 87 221 62 167 117 14 62 166 148 158 62 165 182 133 62 164 218 185 62 164 1 50 62 163 41 "
          "230 62 162 84 204 62 161 129 221 62 160 177 13 62 159 226 87 62 159 21 179 62 158 75 24 62 157 130 126 62 "
          "156 187 222 62 155 247 49 62 155 52 111 62 154 115 144 62 153 180 145 62 152 247 101 62 152 60 9 62 151 130 "
          "119 62 150 202 166 62 150 20 145 62 149 96 49 62 148 173 130 62 147 252 124 62 147 77 26 62 146 159 84 62 "
          "145 243 41 62 145 72 144 62 144 159 131 62 143 247 253 62 143 81 250 62 142 173 117 62 142 10 103 62 141 "
          "104 205 62 140 200 161 62 140 41 222 62 139 140 128 62 138 240 128 62 138 85 221 62 137 188 144 62 137 36 "
          "148 62 136 141 232 62 135 248 133 62 135 100 103 62 134 209 138 62 134 63 236 62 133 175 136 62 133 32 87 "
          "62 132 146 89 62 132 5 136 62 131 121 224 62 130 239 96 62 130 102 1 62 129 221 193 62 129 86 158 62 128 "
          "208 146 62 128 75 155 62 127 143 108 62 126 137 190 62 125 134 35 62 124 132 154 62 123 133 25 62 122 135 "
          "154 62 121 140 26 62 120 146 143 64 61 92 71 64 61 92 71 64 61 92 71 64 61 92 71 64 61 92 71 64 50 15 80 64 "
          "44 188 41 64 40 238 122 64 38 28 19 64 31 117 166 64 26 40 107 64 21 204 64 64 18 42 28 64 14 21 233 64 10 "
          "150 123 64 7 139 5 64 4 228 142 64 2 138 92 64 0 118 147 63 254 148 12 63 251 94 134 63 246 35 236 63 241 "
          "167 152 63 239 48 224 63 235 251 108 63 231 246 207 63 227 26 200 63 224 33 233 63 221 166 239 63 218 56 "
          "187 63 213 194 158 63 211 35 100 63 208 232 253 63 204 15 123 63 201 6 152 63 198 74 98 63 194 81 72 63 190 "
          "152 139 63 188 178 4 63 185 114 194 63 182 111 78 63 179 157 145 63 177 2 206 63 172 230 109 63 170 164 230 "
          "63 168 146 130 63 164 233 76 63 163 36 142 63 159 191 106 63 158 70 0 63 155 28 57 63 152 18 51 63 150 247 "
          "200 63 148 30 243 63 145 97 27 63 142 188 200 63 140 48 158 63 137 187 36 63 137 34 209 63 134 207 241 63 "
          "132 144 231 63 130 100 158 63 128 74 71 63 124 130 17 63 120 144 36 63 116 189 60 63 113 7 252 63 109 111 "
          "20 63 105 241 65 63 102 141 77 63 99 66 39 63 96 14 193 63 92 242 27 63 89 235 74 63 86 249 105 63 84 27 "
          "161 63 81 81 42 63 78 153 66 63 75 243 50 63 73 94 76 63 70 217 235 63 68 101 115 63 66 0 80 63 63 169 242 "
          "63 61 97 212 63 59 39 117 63 56 250 90 63 54 218 12 63 52 198 30 63 50 190 36 63 48 193 184 63 46 208 120 "
          "63 44 234 7 63 43 14 13 63 41 60 51 63 39 116 41 63 37 181 159 63 36 0 72 63 34 83 224 63 32 176 31 63 31 "
          "20 195 63 29 129 141 63 27 246 62 63 26 114 157 63 24 246 111 63 23 129 128 63 22 19 154 63 20 172 138 63 "
          "19 76 33 63 17 242 48 63 16 158 138 63 15 81 2 63 14 9 110 63 12 199 167 63 11 139 132 63 10 84 226 63 9 35 "
          "155 63 7 247 140 63 6 208 145 63 5 174 142 63 4 145 95 63 3 120 232 63 2 101 7 63 1 85 165 63 0 74 164 62 "
          "254 135 208 62 252 130 175 62 250 133 178 62 248 144 172 62 246 163 105 62 244 189 189 62 242 223 125 62 "
          "241 8 122 62 239 56 144 62 237 111 144 62 235 173 86 62 233 241 188 62 232 60 155 62 230 141 206 62 228 229 "
          "54 62 227 66 173 62 225 166 21 62 224 15 76 62 222 126 53 62 220 242 173 62 219 108 155 62 217 235 225 62 "
          "216 112 98 62 214 250 5 62 213 136 174 62 212 28 66 62 210 180 172 62 209 81 207 62 207 243 153 62 206 153 "
          "237 62 205 68 184 62 203 243 227 62 202 167 87 62 201 95 2 62 200 26 205 62 198 218 165 62 197 158 121 62 "
          "196 102 51 62 195 49 194 62 194 1 19 62 192 212 22 62 191 170 185 62 190 132 236 62 189 98 158 62 188 67 "
          "192 62 187 40 66 62 186 16 23 62 184 251 43 62 183 233 115 62 182 218 225 62 181 207 102 62 180 198 245 62 "
          "179 193 130 62 178 190 255 62 177 191 95 62 176 194 149 62 175 200 153 62 174 209 89 62 173 220 206 62 172 "
          "234 235 62 171 251 165 62 171 14 242 62 170 36 200 62 169 61 27 62 168 87 226 62 167 117 18 62 166 148 163 "
          "62 165 182 139 62 164 218 190 62 164 1 54 62 163 41 233 62 162 84 207 62 161 129 223 62 160 177 17 62 159 "
          "226 92 62 159 21 184 62 158 75 28 62 157 130 131 62 156 187 226 62 155 247 53 62 155 52 116 62 154 115 148 "
          "62 153 180 147 62 152 247 103 62 152 60 12 62 151 130 121 62 150 202 169 62 150 20 147 62 149 96 51 62 148 "
          "173 132 62 147 252 126 62 147 77 27 62 146 159 87 62 145 243 43 62 145 72 145 62 144 159 133 62 143 248 0 "
          "62 143 81 253 62 142 173 119 62 142 10 105 62 141 104 207 62 140 200 162 62 140 41 223 62 139 140 128 62 "
          "138 240 129 62 138 85 222 62 137 188 145 62 137 36 151 62 136 141 234 62 135 248 135 62 135 100 105 62 134 "
          "209 140 62 134 63 238 62 133 175 137 62 133 32 87 62 132 146 89 62 132 5 136 62 131 121 224 62 130 239 96 "
          "62 130 102 1 62 129 221 193 62 129 86 158 62 128 208 146 62 128 75 155 62 127 143 108 62 126 137 190 62 125 "
          "134 35 62 124 132 154 62 123 133 25 62 122 135 154 62 121 140 26 62 120 146 143 64 91 61 27 64 91 61 27 64 "
          "91 61 27 64 91 61 27 64 91 61 27 64 81 240 43 64 75 188 223 64 71 81 85 64 67 254 183 64 60 255 156 64 54 "
          "13 37 64 49 146 126 64 44 193 111 64 39 162 136 64 35 67 100 64 30 147 22 64 27 97 110 64 24 7 66 64 21 92 "
          "222 64 20 43 205 64 18 186 76 64 15 49 123 64 13 12 246 64 10 124 143 64 9 80 51 64 5 180 85 64 3 112 102 "
          "64 0 134 68 63 253 237 252 63 247 67 36 63 243 62 195 63 237 143 109 63 234 161 80 63 227 134 131 63 223 28 "
          "95 63 216 189 212 63 212 254 82 63 207 61 100 63 204 22 204 63 198 219 232 63 193 227 247 63 191 120 90 63 "
          "186 233 194 63 182 145 106 63 178 107 165 63 174 116 220 63 170 170 52 63 167 8 217 63 163 142 56 63 162 82 "
          "236 63 159 19 244 63 155 245 146 63 152 245 229 63 150 19 34 63 147 75 188 63 144 158 52 63 142 9 42 63 139 "
          "139 70 63 137 35 98 63 134 208 94 63 132 145 48 63 130 100 218 63 128 74 117 63 124 130 78 63 120 144 73 63 "
          "116 189 86 63 113 8 13 63 109 111 25 63 105 241 62 63 102 141 72 63 99 66 31 63 96 14 182 63 92 242 16 63 "
          "89 235 61 63 86 249 93 63 84 27 148 63 81 81 30 63 78 153 53 63 75 243 35 63 73 94 61 63 70 217 220 63 68 "
          "101 101 63 66 0 66 63 63 169 228 63 61 97 198 63 59 39 103 63 56 250 75 63 54 217 255 63 52 198 18 63 50 "
          "190 24 63 48 193 172 63 46 208 109 63 44 233 253 63 43 14 3 63 41 60 41 63 39 116 30 63 37 181 147 63 36 0 "
          "61 63 34 83 212 63 32 176 19 63 31 20 183 63 29 129 129 63 27 246 50 63 26 114 145 63 24 246 100 63 23 129 "
          "118 63 22 19 144 63 20 172 130 63 19 76 25 63 17 242 40 63 16 158 129 63 15 80 249 63 14 9 101 63 12 199 "
          "158 63 11 139 124 63 10 84 218 63 9 35 146 63 7 247 131 63 6 208 138 63 5 174 133 63 4 145 87 63 3 120 223 "
          "63 2 101 0 63 1 85 158 63 0 74 156 62 254 135 192 62 252 130 160 62 250 133 165 62 248 144 157 62 246 163 "
          "92 62 244 189 175 62 242 223 110 62 241 8 108 62 239 56 129 62 237 111 130 62 235 173 72 62 233 241 174 62 "
          "232 60 140 62 230 141 193 62 228 229 40 62 227 66 161 62 225 166 7 62 224 15 63 62 222 126 38 62 220 242 "
          "162 62 219 108 143 62 217 235 214 62 216 112 88 62 214 249 252 62 213 136 164 62 212 28 56 62 210 180 162 "
          "62 209 81 198 62 207 243 143 62 206 153 227 62 205 68 176 62 203 243 218 62 202 167 78 62 201 94 249 62 200 "
          "26 196 62 198 218 157 62 197 158 111 62 196 102 42 62 195 49 186 62 194 1 11 62 192 212 15 62 191 170 179 "
          "62 190 132 229 62 189 98 153 62 188 67 187 62 187 40 62 62 186 16 17 62 184 251 37 62 183 233 109 62 182 "
          "218 220 62 181 207 96 62 180 198 239 62 179 193 125 62 178 190 249 62 177 191 89 62 176 194 145 62 175 200 "
          "146 62 174 209 83 62 173 220 201 62 172 234 230 62 171 251 160 62 171 14 238 62 170 36 195 62 169 61 22 62 "
          "168 87 222 62 167 117 14 62 166 148 160 62 165 182 135 62 164 218 187 62 164 1 52 62 163 41 231 62 162 84 "
          "204 62 161 129 221 62 160 177 13 62 159 226 87 62 159 21 179 62 158 75 24 62 157 130 126 62 156 187 222 62 "
          "155 247 49 62 155 52 111 62 154 115 144 62 153 180 145 62 152 247 101 62 152 60 9 62 151 130 119 62 150 202 "
          "166 62 150 20 145 62 149 96 49 62 148 173 130 62 147 252 124 62 147 77 26 62 146 159 84 62 145 243 41 62 "
          "145 72 144 62 144 159 131 62 143 247 253 62 143 81 250 62 142 173 117 62 142 10 103 62 141 104 205 62 140 "
          "200 161 62 140 41 222 62 139 140 128 62 138 240 128 62 138 85 221 62 137 188 144 62 137 36 148 62 136 141 "
          "232 62 135 248 133 62 135 100 103 62 134 209 138 62 134 63 236 62 133 175 136 62 133 32 87 62 132 146 89 62 "
          "132 5 136 62 131 121 224 62 130 239 96 62 130 102 1 62 129 221 193 62 129 86 158 62 128 208 146 62 128 75 "
          "155 62 127 143 108 62 126 137 190 62 125 134 35 62 124 132 154 62 123 133 25 62 122 135 154 62 121 140 26 "
          "62 120 146 143 64 124 114 123 64 124 114 123 64 124 114 123 64 124 114 123 64 124 114 123 64 113 212 14 64 "
          "108 247 227 64 103 152 62 64 99 144 129 64 90 130 167 64 81 247 92 64 74 244 11 64 69 27 243 64 62 44 166 "
          "64 55 148 252 64 50 55 96 64 46 236 28 64 41 140 203 64 38 7 232 64 35 82 85 64 32 81 255 64 27 215 114 64 "
          "23 239 251 64 20 149 247 64 17 189 5 64 14 51 121 64 11 21 239 64 7 35 135 64 4 194 159 64 1 115 203 63 252 "
          "219 240 63 247 88 86 63 242 91 109 63 235 4 56 63 228 27 139 63 224 75 213 63 218 17 187 63 212 45 75 63 "
          "206 152 63 63 201 76 124 63 198 216 232 63 193 255 119 63 189 97 35 63 184 249 205 63 180 197 182 63 176 "
          "193 91 63 172 233 183 63 169 59 239 63 165 181 100 63 162 83 168 63 159 20 141 63 155 246 11 63 152 246 62 "
          "63 150 19 105 63 147 75 242 63 144 158 90 63 142 9 63 63 139 139 84 63 137 35 105 63 134 208 93 63 132 145 "
          "41 63 130 100 208 63 128 74 105 63 124 130 54 63 120 144 45 63 116 189 56 63 113 7 239 63 109 110 252 63 "
          "105 241 30 63 102 141 41 63 99 66 0 63 96 14 152 63 92 241 241 63 89 235 32 63 86 249 63 63 84 27 118 63 81 "
          "80 255 63 78 153 23 63 75 243 7 63 73 94 34 63 70 217 194 63 68 101 75 63 66 0 40 63 63 169 202 63 61 97 "
          "173 63 59 39 79 63 56 250 52 63 54 217 231 63 52 197 250 63 50 190 0 63 48 193 148 63 46 208 84 63 44 233 "
          "228 63 43 13 234 63 41 60 18 63 39 116 7 63 37 181 124 63 36 0 39 63 34 83 190 63 32 175 254 63 31 20 163 "
          "63 29 129 108 63 27 246 30 63 26 114 125 63 24 246 80 63 23 129 97 63 22 19 124 63 20 172 110 63 19 76 6 63 "
          "17 242 21 63 16 158 110 63 15 80 230 63 14 9 83 63 12 199 140 63 11 139 106 63 10 84 200 63 9 35 128 63 7 "
          "247 114 63 6 208 119 63 5 174 116 63 4 145 69 63 3 120 206 63 2 100 240 63 1 85 141 63 0 74 139 62 254 135 "
          "160 62 252 130 129 62 250 133 134 62 248 144 128 62 246 163 61 62 244 189 147 62 242 223 81 62 241 8 80 62 "
          "239 56 101 62 237 111 102 62 235 173 44 62 233 241 147 62 232 60 114 62 230 141 168 62 228 229 16 62 227 66 "
          "137 62 225 165 240 62 224 15 40 62 222 126 16 62 220 242 138 62 219 108 121 62 217 235 192 62 216 112 66 62 "
          "214 249 230 62 213 136 144 62 212 28 36 62 210 180 143 62 209 81 180 62 207 243 126 62 206 153 210 62 205 "
          "68 157 62 203 243 200 62 202 167 61 62 201 94 232 62 200 26 181 62 198 218 142 62 197 158 97 62 196 102 28 "
          "62 195 49 171 62 194 0 253 62 192 212 0 62 191 170 165 62 190 132 217 62 189 98 138 62 188 67 173 62 187 40 "
          "48 62 186 16 2 62 184 251 24 62 183 233 97 62 182 218 207 62 181 207 85 62 180 198 229 62 179 193 113 62 "
          "178 190 238 62 177 191 78 62 176 194 132 62 175 200 135 62 174 209 72 62 173 220 190 62 172 234 219 62 171 "
          "251 151 62 171 14 229 62 170 36 187 62 169 61 16 62 168 87 214 62 167 117 6 62 166 148 151 62 165 182 126 "
          "62 164 218 178 62 164 1 43 62 163 41 223 62 162 84 197 62 161 129 213 62 160 177 6 62 159 226 80 62 159 21 "
          "173 62 158 75 18 62 157 130 120 62 156 187 218 62 155 247 45 62 155 52 106 62 154 115 140 62 153 180 138 62 "
          "152 247 95 62 152 60 3 62 151 130 114 62 150 202 161 62 150 20 140 62 149 96 46 62 148 173 127 62 147 252 "
          "121 62 147 77 24 62 146 159 83 62 145 243 38 62 145 72 139 62 144 159 127 62 143 247 250 62 143 81 247 62 "
          "142 173 114 62 142 10 102 62 141 104 203 62 140 200 158 62 140 41 218 62 139 140 124 62 138 240 125 62 138 "
          "85 218 62 137 188 141 62 137 36 147 62 136 141 230 62 135 248 132 62 135 100 103 62 134 209 138 62 134 63 "
          "236 62 133 175 134 62 133 32 86 62 132 146 87 62 132 5 133 62 131 121 223 62 130 239 93 62 130 101 255 62 "
          "129 221 192 62 129 86 156 62 128 208 145 62 128 75 154 62 127 143 102 62 126 137 185 62 125 134 32 62 124 "
          "132 151 62 123 133 22 62 122 135 152 62 121 140 26 62 120 146 143 64 136 52 59 64 136 52 59 64 136 52 59 64 "
          "136 52 59 64 136 52 59 64 131 142 73 64 126 183 31 64 122 145 70 64 117 212 160 64 106 198 228 64 97 232 "
          "209 64 90 167 125 64 83 209 102 64 75 82 50 64 68 123 12 64 63 5 186 64 58 201 65 64 53 96 163 64 47 203 18 "
          "64 44 62 121 64 40 89 185 64 35 249 143 64 30 251 220 64 26 144 163 64 22 173 74 64 17 242 175 64 13 159 48 "
          "64 9 173 203 64 7 117 56 64 2 202 111 63 255 151 28 63 250 44 40 63 242 92 217 63 237 227 40 63 230 228 188 "
          "63 224 76 157 63 218 18 73 63 212 45 192 63 206 152 154 63 203 242 17 63 198 217 26 63 193 255 157 63 189 "
          "97 62 63 184 249 223 63 180 197 189 63 176 193 95 63 172 233 183 63 169 59 236 63 165 181 93 63 162 83 160 "
          "63 159 20 132 63 155 246 1 63 152 246 51 63 150 19 94 63 147 75 231 63 144 158 78 63 142 9 49 63 139 139 71 "
          "63 137 35 92 63 134 208 82 63 132 145 28 63 130 100 196 63 128 74 94 63 124 130 31 63 120 144 22 63 116 189 "
          "34 63 113 7 218 63 109 110 230 63 105 241 9 63 102 141 21 63 99 65 236 63 96 14 132 63 92 241 223 63 89 235 "
          "12 63 86 249 43 63 84 27 100 63 81 80 236 63 78 153 6 63 75 242 246 63 73 94 16 63 70 217 176 63 68 101 57 "
          "63 66 0 23 63 63 169 186 63 61 97 156 63 59 39 63 63 56 250 36 63 54 217 215 63 52 197 234 63 50 189 241 63 "
          "48 193 133 63 46 208 69 63 44 233 213 63 43 13 219 63 41 60 3 63 39 115 249 63 37 181 110 63 36 0 25 63 34 "
          "83 176 63 32 175 240 63 31 20 148 63 29 129 94 63 27 246 17 63 26 114 112 63 24 246 67 63 23 129 84 63 22 "
          "19 110 63 20 172 97 63 19 75 248 63 17 242 8 63 16 158 97 63 15 80 217 63 14 9 70 63 12 199 128 63 11 139 "
          "95 63 10 84 189 63 9 35 117 63 7 247 103 63 6 208 110 63 5 174 107 63 4 145 60 63 3 120 196 63 2 100 229 63 "
          "1 85 132 63 0 74 130 62 254 135 140 62 252 130 110 62 250 133 116 62 248 144 110 62 246 163 43 62 244 189 "
          "129 62 242 223 64 62 241 8 62 62 239 56 83 62 237 111 85 62 235 173 28 62 233 241 130 62 232 60 98 62 230 "
          "141 152 62 228 229 2 62 227 66 124 62 225 165 227 62 224 15 27 62 222 126 4 62 220 242 125 62 219 108 109 "
          "62 217 235 179 62 216 112 54 62 214 249 217 62 213 136 131 62 212 28 24 62 210 180 130 62 209 81 167 62 207 "
          "243 113 62 206 153 198 62 205 68 145 62 203 243 188 62 202 167 49 62 201 94 221 62 200 26 169 62 198 218 "
          "130 62 197 158 86 62 196 102 18 62 195 49 161 62 194 0 244 62 192 211 248 62 191 170 155 62 190 132 208 62 "
          "189 98 130 62 188 67 165 62 187 40 40 62 186 15 250 62 184 251 16 62 183 233 89 62 182 218 200 62 181 207 "
          "77 62 180 198 221 62 179 193 106 62 178 190 231 62 177 191 72 62 176 194 128 62 175 200 128 62 174 209 67 "
          "62 173 220 184 62 172 234 214 62 171 251 146 62 171 14 222 62 170 36 180 62 169 61 8 62 168 87 207 62 167 "
          "117 0 62 166 148 146 62 165 182 121 62 164 218 173 62 164 1 38 62 163 41 218 62 162 84 193 62 161 129 208 "
          "62 160 177 2 62 159 226 78 62 159 21 169 62 158 75 15 62 157 130 118 62 156 187 212 62 155 247 39 62 155 52 "
          "102 62 154 115 136 62 153 180 135 62 152 247 93 62 152 60 0 62 151 130 110 62 150 202 159 62 150 20 139 62 "
          "149 96 42 62 148 173 123 62 147 252 117 62 147 77 19 62 146 159 78 62 145 243 35 62 145 72 137 62 144 159 "
          "124 62 143 247 248 62 143 81 246 62 142 173 112 62 142 10 99 62 141 104 201 62 140 200 156 62 140 41 218 62 "
          "139 140 124 62 138 240 125 62 138 85 216 62 137 188 140 62 137 36 145 62 136 141 230 62 135 248 130 62 135 "
          "100 100 62 134 209 137 62 134 63 235 62 133 175 133 62 133 32 85 62 132 146 87 62 132 5 133 62 131 121 223 "
          "62 130 239 93 62 130 101 255 62 129 221 192 62 129 86 156 62 128 208 145 62 128 75 154 62 127 143 102 62 "
          "126 137 185 62 125 134 32 62 124 132 151 62 123 133 22 62 122 135 152 62 121 140 26 62 120 146 143 64 14 "
          "219 204 64 14 219 204 64 14 219 204 64 14 219 204 64 14 219 204 63 255 22 216 63 234 192 1 63 220 56 39 63 "
          "209 67 190 63 200 204 217 63 196 161 88 63 190 218 119 63 186 10 17 63 183 248 187 63 182 59 253 63 180 188 "
          "27 63 179 99 101 63 178 59 197 63 178 167 3 63 179 13 146 63 179 99 154 63 178 115 157 63 178 200 44 63 177 "
          "243 208 63 177 49 37 63 177 136 154 63 176 217 42 63 177 45 101 63 176 151 199 63 177 64 220 63 179 59 102 "
          "63 180 144 207 63 182 77 147 63 181 32 117 63 181 96 206 63 180 209 0 63 181 208 65 63 180 174 52 63 179 "
          "221 106 63 179 94 44 63 179 67 29 63 176 103 241 63 175 87 25 63 174 155 113 63 172 103 207 63 170 100 112 "
          "63 166 177 83 63 165 2 159 63 163 140 62 63 160 54 54 63 157 2 86 63 153 238 157 63 150 249 50 63 148 32 29 "
          "63 145 98 10 63 144 157 200 63 142 8 214 63 139 138 251 63 137 35 30 63 134 208 33 63 132 144 251 63 130 "
          "100 166 63 128 74 68 63 124 129 245 63 120 143 245 63 116 189 6 63 113 7 192 63 109 110 207 63 105 240 244 "
          "63 102 141 2 63 99 65 218 63 96 14 115 63 92 241 207 63 89 234 254 63 86 249 30 63 84 27 86 63 81 80 224 63 "
          "78 152 248 63 75 242 232 63 73 94 2 63 70 217 162 63 68 101 44 63 66 0 10 63 63 169 174 63 61 97 146 63 59 "
          "39 51 63 56 250 23 63 54 217 202 63 52 197 220 63 50 189 227 63 48 193 120 63 46 208 58 63 44 233 203 63 43 "
          "13 209 63 41 59 249 63 39 115 238 63 37 181 100 63 36 0 14 63 34 83 167 63 32 175 231 63 31 20 139 63 29 "
          "129 85 63 27 246 7 63 26 114 102 63 24 246 57 63 23 129 75 63 22 19 103 63 20 172 88 63 19 75 240 63 17 241 "
          "255 63 16 158 89 63 15 80 210 63 14 9 63 63 12 199 119 63 11 139 85 63 10 84 179 63 9 35 108 63 7 247 93 63 "
          "6 208 100 63 5 174 97 63 4 145 51 63 3 120 187 63 2 100 220 63 1 85 123 63 0 74 122 62 254 135 126 62 252 "
          "130 95 62 250 133 101 62 248 144 94 62 246 163 30 62 244 189 116 62 242 223 50 62 241 8 48 62 239 56 70 62 "
          "237 111 73 62 235 173 17 62 233 241 119 62 232 60 88 62 230 141 141 62 228 228 246 62 227 66 110 62 225 165 "
          "216 62 224 15 15 62 222 125 249 62 220 242 116 62 219 108 99 62 217 235 170 62 216 112 45 62 214 249 207 62 "
          "213 136 121 62 212 28 14 62 210 180 121 62 209 81 158 62 207 243 105 62 206 153 191 62 205 68 139 62 203 "
          "243 182 62 202 167 44 62 201 94 214 62 200 26 163 62 198 218 125 62 197 158 80 62 196 102 11 62 195 49 154 "
          "62 194 0 236 62 192 211 240 62 191 170 149 62 190 132 201 62 189 98 124 62 188 67 159 62 187 40 34 62 186 "
          "15 246 62 184 251 11 62 183 233 84 62 182 218 195 62 181 207 71 62 180 198 216 62 179 193 100 62 178 190 "
          "226 62 177 191 66 62 176 194 121 62 175 200 124 62 174 209 62 62 173 220 179 62 172 234 210 62 171 251 141 "
          "62 171 14 219 62 170 36 177 62 169 61 5 62 168 87 205 62 167 116 253 62 166 148 143 62 165 182 119 62 164 "
          "218 170 62 164 1 34 62 163 41 214 62 162 84 187 62 161 129 204 62 160 176 254 62 159 226 72 62 159 21 166 "
          "62 158 75 10 62 157 130 113 62 156 187 211 62 155 247 37 62 155 52 100 62 154 115 134 62 153 180 133 62 152 "
          "247 90 62 152 59 255 62 151 130 108 62 150 202 156 62 150 20 136 62 149 96 41 62 148 173 122 62 147 252 115 "
          "62 147 77 17 62 146 159 77 62 145 243 32 62 145 72 136 62 144 159 123 62 143 247 246 62 143 81 244 62 142 "
          "173 111 62 142 10 97 62 141 104 199 62 140 200 155 62 140 41 216 62 139 140 121 62 138 240 123 62 138 85 "
          "216 62 137 188 139 62 137 36 145 62 136 141 230 62 135 248 130 62 135 100 100 62 134 209 137 62 134 63 235 "
          "62 133 175 132 62 133 32 84 62 132 146 86 62 132 5 133 62 131 121 221 62 130 239 93 62 130 101 255 62 129 "
          "221 192 62 129 86 156 62 128 208 145 62 128 75 154 62 127 143 102 62 126 137 185 62 125 134 32 62 124 132 "
          "151 62 123 133 22 62 122 135 152 62 121 140 26 62 120 146 143 64 14 220 79 64 14 220 79 64 14 220 79 64 14 "
          "220 79 64 14 220 79 63 255 23 20 63 234 191 180 63 220 55 121 63 209 66 197 63 200 203 142 63 194 5 46 63 "
          "188 111 207 63 183 210 165 63 181 236 154 63 180 84 249 63 177 47 77 63 176 16 144 63 176 169 241 63 175 "
          "178 80 63 176 64 130 63 176 186 51 63 175 234 171 63 176 97 240 63 175 163 81 63 174 249 89 63 175 103 120 "
          "63 174 204 246 63 175 52 146 63 174 167 110 63 175 75 195 63 176 53 197 63 177 119 10 63 179 21 15 63 178 "
          "237 64 63 177 252 176 63 178 118 85 63 178 34 8 63 176 230 153 63 175 237 101 63 175 65 79 63 174 226 235 "
          "63 173 106 168 63 172 51 206 63 171 66 136 63 168 248 44 63 166 217 194 63 164 232 124 63 163 36 59 63 161 "
          "145 190 63 158 70 62 63 155 28 124 63 152 18 124 63 150 248 28 63 148 31 51 63 145 97 73 63 142 188 229 63 "
          "140 48 170 63 137 187 38 63 137 34 200 63 134 207 223 63 132 144 203 63 130 100 128 63 128 74 38 63 124 129 "
          "199 63 120 143 213 63 116 188 234 63 113 7 169 63 109 110 192 63 105 240 235 63 102 140 249 63 99 65 211 63 "
          "96 14 110 63 92 241 203 63 89 234 250 63 86 249 27 63 84 27 84 63 81 80 223 63 78 152 246 63 75 242 231 63 "
          "73 94 1 63 70 217 162 63 68 101 43 63 66 0 9 63 63 169 172 63 61 97 142 63 59 39 48 63 56 250 21 63 54 217 "
          "202 63 52 197 220 63 50 189 227 63 48 193 120 63 46 208 58 63 44 233 203 63 43 13 209 63 41 59 249 63 39 "
          "115 238 63 37 181 100 63 36 0 14 63 34 83 167 63 32 175 231 63 31 20 139 63 29 129 85 63 27 246 7 63 26 114 "
          "102 63 24 246 57 63 23 129 75 63 22 19 103 63 20 172 88 63 19 75 240 63 17 241 255 63 16 158 89 63 15 80 "
          "210 63 14 9 63 63 12 199 119 63 11 139 85 63 10 84 179 63 9 35 108 63 7 247 93 63 6 208 100 63 5 174 97 63 "
          "4 145 51 63 3 120 187 63 2 100 220 63 1 85 123 63 0 74 122 62 254 135 127 62 252 130 93 62 250 133 99 62 "
          "248 144 92 62 246 163 27 62 244 189 112 62 242 223 48 62 241 8 48 62 239 56 70 62 237 111 73 62 235 173 17 "
          "62 233 241 119 62 232 60 88 62 230 141 141 62 228 228 246 62 227 66 110 62 225 165 216 62 224 15 15 62 222 "
          "125 249 62 220 242 116 62 219 108 99 62 217 235 170 62 216 112 45 62 214 249 207 62 213 136 121 62 212 28 "
          "14 62 210 180 121 62 209 81 158 62 207 243 105 62 206 153 191 62 205 68 139 62 203 243 182 62 202 167 42 62 "
          "201 94 213 62 200 26 161 62 198 218 122 62 197 158 78 62 196 102 9 62 195 49 153 62 194 0 236 62 192 211 "
          "240 62 191 170 149 62 190 132 201 62 189 98 124 62 188 67 159 62 187 40 34 62 186 15 246 62 184 251 11 62 "
          "183 233 84 62 182 218 195 62 181 207 71 62 180 198 216 62 179 193 100 62 178 190 226 62 177 191 66 62 176 "
          "194 121 62 175 200 124 62 174 209 62 62 173 220 179 62 172 234 210 62 171 251 141 62 171 14 219 62 170 36 "
          "177 62 169 61 5 62 168 87 204 62 167 116 253 62 166 148 141 62 165 182 117 62 164 218 168 62 164 1 33 62 "
          "163 41 213 62 162 84 187 62 161 129 204 62 160 176 254 62 159 226 72 62 159 21 166 62 158 75 10 62 157 130 "
          "113 62 156 187 211 62 155 247 37 62 155 52 100 62 154 115 134 62 153 180 133 62 152 247 90 62 152 59 255 62 "
          "151 130 108 62 150 202 156 62 150 20 136 62 149 96 41 62 148 173 122 62 147 252 115 62 147 77 17 62 146 159 "
          "77 62 145 243 32 62 145 72 136 62 144 159 123 62 143 247 246 62 143 81 244 62 142 173 111 62 142 10 97 62 "
          "141 104 199 62 140 200 155 62 140 41 216 62 139 140 121 62 138 240 123 62 138 85 216 62 137 188 139 62 137 "
          "36 145 62 136 141 230 62 135 248 130 62 135 100 100 62 134 209 137 62 134 63 235 62 133 175 132 62 133 32 "
          "84 62 132 146 86 62 132 5 133 62 131 121 221 62 130 239 93 62 130 101 255 62 129 221 192 62 129 86 156 62 "
          "128 208 145 62 128 75 154 62 127 143 102 62 126 137 185 62 125 134 32 62 124 132 151 62 123 133 22 62 122 "
          "135 152 62 121 140 26 62 120 146 143 64 21 113 166 64 21 113 166 64 21 113 166 64 21 113 166 64 21 113 166 "
          "64 7 133 110 63 248 15 157 63 235 92 189 63 225 230 75 63 218 122 10 63 209 239 208 63 202 243 20 63 197 21 "
          "255 63 192 41 198 63 189 214 76 63 186 7 137 63 182 184 130 63 182 236 138 63 181 155 214 63 181 217 219 63 "
          "180 184 25 63 179 183 118 63 178 200 114 63 177 243 174 63 177 48 163 63 176 120 24 63 175 210 149 63 175 "
          "52 171 63 174 167 10 63 174 83 192 63 174 61 9 63 175 113 13 63 175 244 79 63 174 176 18 63 174 185 35 63 "
          "173 252 97 63 173 130 54 63 173 80 228 63 172 62 64 63 171 106 20 63 170 223 58 63 169 70 59 63 167 231 68 "
          "63 166 193 144 63 165 217 144 63 163 166 182 63 161 159 44 63 159 192 79 63 158 10 28 63 156 123 165 63 153 "
          "91 75 63 152 17 18 63 149 37 79 63 146 85 89 63 145 96 127 63 142 188 75 63 140 48 63 63 137 186 209 63 135 "
          "91 23 63 133 15 246 63 132 144 175 63 130 100 105 63 128 74 24 63 124 129 184 63 120 143 213 63 116 188 241 "
          "63 113 7 181 63 109 110 209 63 105 241 4 63 102 141 17 63 99 65 238 63 96 14 139 63 92 241 232 63 89 235 23 "
          "63 86 249 55 63 84 27 112 63 81 80 249 63 78 153 17 63 75 243 2 63 73 94 28 63 70 217 189 63 68 101 70 63 "
          "66 0 35 63 63 169 199 63 61 97 171 63 59 39 74 63 56 250 47 63 54 217 226 63 52 197 244 63 50 189 251 63 48 "
          "193 144 63 46 208 81 63 44 233 225 63 43 13 232 63 41 60 15 63 39 116 4 63 37 181 123 63 36 0 37 63 34 83 "
          "188 63 32 175 252 63 31 20 160 63 29 129 106 63 27 246 27 63 26 114 122 63 24 246 78 63 23 129 94 63 22 19 "
          "121 63 20 172 106 63 19 76 1 63 17 242 17 63 16 158 105 63 15 80 226 63 14 9 78 63 12 199 136 63 11 139 102 "
          "63 10 84 196 63 9 35 126 63 7 247 112 63 6 208 118 63 5 174 114 63 4 145 67 63 3 120 203 63 2 100 238 63 1 "
          "85 139 63 0 74 137 62 254 135 154 62 252 130 124 62 250 133 127 62 248 144 121 62 246 163 56 62 244 189 141 "
          "62 242 223 77 62 241 8 76 62 239 56 98 62 237 111 98 62 235 173 42 62 233 241 143 62 232 60 111 62 230 141 "
          "164 62 228 229 12 62 227 66 133 62 225 165 238 62 224 15 37 62 222 126 13 62 220 242 135 62 219 108 119 62 "
          "217 235 188 62 216 112 63 62 214 249 226 62 213 136 140 62 212 28 32 62 210 180 140 62 209 81 177 62 207 "
          "243 122 62 206 153 207 62 205 68 153 62 203 243 198 62 202 167 58 62 201 94 229 62 200 26 178 62 198 218 "
          "140 62 197 158 95 62 196 102 25 62 195 49 169 62 194 0 250 62 192 211 254 62 191 170 161 62 190 132 213 62 "
          "189 98 136 62 188 67 171 62 187 40 46 62 186 16 2 62 184 251 24 62 183 233 96 62 182 218 206 62 181 207 83 "
          "62 180 198 226 62 179 193 111 62 178 190 236 62 177 191 77 62 176 194 132 62 175 200 134 62 174 209 70 62 "
          "173 220 188 62 172 234 217 62 171 251 149 62 171 14 226 62 170 36 185 62 169 61 13 62 168 87 212 62 167 117 "
          "5 62 166 148 151 62 165 182 126 62 164 218 178 62 164 1 41 62 163 41 221 62 162 84 194 62 161 129 211 62 "
          "160 177 5 62 159 226 80 62 159 21 173 62 158 75 17 62 157 130 118 62 156 187 215 62 155 247 42 62 155 52 "
          "104 62 154 115 138 62 153 180 138 62 152 247 95 62 152 60 3 62 151 130 114 62 150 202 161 62 150 20 140 62 "
          "149 96 46 62 148 173 125 62 147 252 120 62 147 77 21 62 146 159 81 62 145 243 37 62 145 72 139 62 144 159 "
          "127 62 143 247 249 62 143 81 247 62 142 173 112 62 142 10 99 62 141 104 201 62 140 200 156 62 140 41 218 62 "
          "139 140 124 62 138 240 125 62 138 85 218 62 137 188 141 62 137 36 147 62 136 141 229 62 135 248 131 62 135 "
          "100 102 62 134 209 137 62 134 63 235 62 133 175 133 62 133 32 85 62 132 146 87 62 132 5 133 62 131 121 223 "
          "62 130 239 93 62 130 101 255 62 129 221 192 62 129 86 156 62 128 208 145 62 128 75 154 62 127 143 102 62 "
          "126 137 185 62 125 134 32 62 124 132 151 62 123 133 22 62 122 135 152 62 121 140 26 62 120 146 143 64 38 22 "
          "23 64 38 22 23 64 38 22 23 64 38 22 23 64 38 22 23 64 28 196 73 64 22 152 56 64 16 65 235 64 13 49 41 64 6 "
          "89 106 64 2 57 150 63 251 65 253 63 245 214 90 63 237 43 24 63 231 152 155 63 226 204 176 63 222 146 104 63 "
          "218 223 253 63 217 8 189 63 214 4 142 63 212 160 228 63 208 209 120 63 206 148 225 63 203 93 149 63 201 138 "
          "224 63 198 226 135 63 195 134 7 63 193 152 227 63 192 8 229 63 189 180 141 63 188 200 222 63 188 46 149 63 "
          "186 201 35 63 184 136 59 63 183 182 34 63 182 2 143 63 180 145 167 63 179 102 76 63 177 53 115 63 175 65 "
          "107 63 174 226 24 63 172 0 73 63 170 186 26 63 169 180 128 63 167 95 70 63 165 54 187 63 163 57 38 63 161 "
          "102 94 63 159 190 104 63 156 124 142 63 155 27 145 63 152 17 194 63 150 247 131 63 148 30 187 63 145 96 241 "
          "63 142 188 171 63 140 48 141 63 137 187 21 63 137 34 196 63 134 207 231 63 132 144 223 63 130 100 151 63 "
          "128 74 65 63 124 130 4 63 120 144 26 63 116 189 49 63 113 7 242 63 109 111 9 63 105 241 55 63 102 141 68 63 "
          "99 66 31 63 96 14 184 63 92 242 22 63 89 235 68 63 86 249 100 63 84 27 155 63 81 81 36 63 78 153 59 63 75 "
          "243 42 63 73 94 67 63 70 217 227 63 68 101 108 63 66 0 72 63 63 169 236 63 61 97 206 63 59 39 111 63 56 250 "
          "83 63 54 218 5 63 52 198 22 63 50 190 28 63 48 193 178 63 46 208 114 63 44 234 2 63 43 14 9 63 41 60 47 63 "
          "39 116 36 63 37 181 154 63 36 0 68 63 34 83 220 63 32 176 26 63 31 20 190 63 29 129 135 63 27 246 57 63 26 "
          "114 152 63 24 246 106 63 23 129 123 63 22 19 150 63 20 172 135 63 19 76 30 63 17 242 44 63 16 158 132 63 15 "
          "80 253 63 14 9 105 63 12 199 162 63 11 139 128 63 10 84 222 63 9 35 150 63 7 247 135 63 6 208 142 63 5 174 "
          "137 63 4 145 91 63 3 120 227 63 2 101 4 63 1 85 162 63 0 74 159 62 254 135 200 62 252 130 167 62 250 133 "
          "172 62 248 144 164 62 246 163 98 62 244 189 183 62 242 223 116 62 241 8 115 62 239 56 135 62 237 111 137 62 "
          "235 173 79 62 233 241 180 62 232 60 146 62 230 141 200 62 228 229 46 62 227 66 167 62 225 166 14 62 224 15 "
          "70 62 222 126 45 62 220 242 167 62 219 108 150 62 217 235 218 62 216 112 93 62 214 249 255 62 213 136 168 "
          "62 212 28 62 62 210 180 167 62 209 81 204 62 207 243 148 62 206 153 233 62 205 68 178 62 203 243 221 62 202 "
          "167 81 62 201 94 251 62 200 26 199 62 198 218 160 62 197 158 114 62 196 102 45 62 195 49 187 62 194 1 13 62 "
          "192 212 18 62 191 170 181 62 190 132 232 62 189 98 155 62 188 67 189 62 187 40 64 62 186 16 19 62 184 251 "
          "40 62 183 233 113 62 182 218 223 62 181 207 99 62 180 198 243 62 179 193 127 62 178 190 251 62 177 191 93 "
          "62 176 194 147 62 175 200 149 62 174 209 87 62 173 220 204 62 172 234 232 62 171 251 164 62 171 14 240 62 "
          "170 36 198 62 169 61 25 62 168 87 223 62 167 117 16 62 166 148 161 62 165 182 135 62 164 218 187 62 164 1 "
          "52 62 163 41 232 62 162 84 207 62 161 129 222 62 160 177 15 62 159 226 89 62 159 21 181 62 158 75 26 62 157 "
          "130 128 62 156 187 224 62 155 247 51 62 155 52 112 62 154 115 147 62 153 180 145 62 152 247 101 62 152 60 "
          "10 62 151 130 120 62 150 202 167 62 150 20 147 62 149 96 51 62 148 173 132 62 147 252 126 62 147 77 27 62 "
          "146 159 87 62 145 243 42 62 145 72 144 62 144 159 131 62 143 247 254 62 143 81 252 62 142 173 119 62 142 10 "
          "105 62 141 104 207 62 140 200 162 62 140 41 223 62 139 140 128 62 138 240 128 62 138 85 221 62 137 188 144 "
          "62 137 36 148 62 136 141 233 62 135 248 134 62 135 100 104 62 134 209 140 62 134 63 238 62 133 175 137 62 "
          "133 32 87 62 132 146 89 62 132 5 136 62 131 121 224 62 130 239 96 62 130 102 1 62 129 221 193 62 129 86 158 "
          "62 128 208 146 62 128 75 155 62 127 143 108 62 126 137 190 62 125 134 35 62 124 132 154 62 123 133 25 62 "
          "122 135 154 62 121 140 26 62 120 146 143 64 64 177 119 64 64 177 119 64 64 177 119 64 64 177 119 64 64 177 "
          "119 64 58 9 0 64 51 98 205 64 48 135 167 64 44 189 31 64 37 96 22 64 32 201 16 64 27 216 241 64 24 209 7 64 "
          "20 58 89 64 17 57 89 64 13 192 225 64 11 135 152 64 8 205 2 64 7 25 211 64 5 10 95 64 4 40 66 64 1 126 105 "
          "63 254 111 77 63 250 163 67 63 247 134 243 63 242 16 92 63 238 179 84 63 234 99 60 63 230 147 166 63 225 "
          "179 191 63 222 214 133 63 218 212 98 63 215 57 13 63 211 250 200 63 207 105 76 63 204 222 97 63 200 231 44 "
          "63 197 57 220 63 193 203 181 63 190 160 206 63 187 180 60 63 183 33 117 63 180 157 83 63 178 81 46 63 174 "
          "69 1 63 172 87 126 63 168 153 22 63 165 3 118 63 163 140 148 63 160 54 117 63 157 2 130 63 153 238 183 63 "
          "150 249 56 63 148 32 39 63 147 75 70 63 144 157 222 63 142 8 241 63 139 139 26 63 137 35 65 63 134 208 72 "
          "63 132 145 36 63 130 100 210 63 128 74 114 63 124 130 81 63 120 144 83 63 116 189 99 63 113 8 27 63 109 111 "
          "41 63 105 241 78 63 102 141 90 63 99 66 49 63 96 14 200 63 92 242 34 63 89 235 81 63 86 249 112 63 84 27 "
          "167 63 81 81 48 63 78 153 71 63 75 243 54 63 73 94 79 63 70 217 238 63 68 101 118 63 66 0 84 63 63 169 248 "
          "63 61 97 218 63 59 39 121 63 56 250 93 63 54 218 16 63 52 198 34 63 50 190 40 63 48 193 188 63 46 208 124 "
          "63 44 234 13 63 43 14 19 63 41 60 57 63 39 116 47 63 37 181 163 63 36 0 76 63 34 83 227 63 32 176 34 63 31 "
          "20 197 63 29 129 144 63 27 246 66 63 26 114 160 63 24 246 116 63 23 129 132 63 22 19 159 63 20 172 143 63 "
          "19 76 38 63 17 242 53 63 16 158 141 63 15 81 6 63 14 9 114 63 12 199 170 63 11 139 136 63 10 84 230 63 9 35 "
          "158 63 7 247 144 63 6 208 150 63 5 174 146 63 4 145 99 63 3 120 234 63 2 101 12 63 1 85 170 63 0 74 167 62 "
          "254 135 214 62 252 130 182 62 250 133 187 62 248 144 178 62 246 163 112 62 244 189 197 62 242 223 132 62 "
          "241 8 129 62 239 56 148 62 237 111 149 62 235 173 90 62 233 241 190 62 232 60 157 62 230 141 210 62 228 229 "
          "57 62 227 66 176 62 225 166 25 62 224 15 79 62 222 126 55 62 220 242 177 62 219 108 159 62 217 235 228 62 "
          "216 112 102 62 214 250 9 62 213 136 176 62 212 28 69 62 210 180 174 62 209 81 211 62 207 243 155 62 206 153 "
          "241 62 205 68 187 62 203 243 230 62 202 167 90 62 201 95 4 62 200 26 208 62 198 218 169 62 197 158 123 62 "
          "196 102 53 62 195 49 196 62 194 1 22 62 192 212 25 62 191 170 187 62 190 132 238 62 189 98 161 62 188 67 "
          "195 62 187 40 69 62 186 16 25 62 184 251 46 62 183 233 118 62 182 218 228 62 181 207 104 62 180 198 248 62 "
          "179 193 132 62 178 190 255 62 177 191 95 62 176 194 149 62 175 200 153 62 174 209 89 62 173 220 206 62 172 "
          "234 235 62 171 251 166 62 171 14 244 62 170 36 202 62 169 61 30 62 168 87 229 62 167 117 20 62 166 148 166 "
          "62 165 182 141 62 164 218 192 62 164 1 55 62 163 41 235 62 162 84 209 62 161 129 224 62 160 177 17 62 159 "
          "226 93 62 159 21 184 62 158 75 28 62 157 130 131 62 156 187 226 62 155 247 53 62 155 52 116 62 154 115 148 "
          "62 153 180 147 62 152 247 103 62 152 60 13 62 151 130 122 62 150 202 169 62 150 20 149 62 149 96 54 62 148 "
          "173 135 62 147 252 127 62 147 77 30 62 146 159 89 62 145 243 44 62 145 72 146 62 144 159 133 62 143 248 0 "
          "62 143 81 253 62 142 173 119 62 142 10 105 62 141 104 207 62 140 200 163 62 140 41 223 62 139 140 129 62 "
          "138 240 130 62 138 85 223 62 137 188 145 62 137 36 151 62 136 141 234 62 135 248 135 62 135 100 105 62 134 "
          "209 140 62 134 63 238 62 133 175 137 62 133 32 87 62 132 146 89 62 132 5 136 62 131 121 224 62 130 239 96 "
          "62 130 102 1 62 129 221 193 62 129 86 158 62 128 208 146 62 128 75 155 62 127 143 108 62 126 137 190 62 125 "
          "134 35 62 124 132 154 62 123 133 25 62 122 135 154 62 121 140 26 62 120 146 143 64 91 61 182 64 91 61 182 "
          "64 91 61 182 64 91 61 182 64 91 61 182 64 81 241 32 64 77 243 143 64 73 55 104 64 69 168 86 64 62 122 128 "
          "64 56 181 242 64 51 253 220 64 46 249 156 64 42 180 109 64 38 29 15 64 34 31 33 64 30 220 212 64 27 123 32 "
          "64 25 180 133 64 23 179 142 64 22 90 85 64 18 212 211 64 15 212 217 64 14 73 170 64 12 74 44 64 8 178 194 "
          "64 5 119 220 64 3 170 158 64 1 39 11 63 251 163 31 63 247 208 140 63 242 51 40 63 237 14 185 63 232 90 4 63 "
          "225 133 189 63 221 148 157 63 215 110 39 63 209 156 59 63 204 24 185 63 201 74 135 63 196 66 227 63 191 121 "
          "200 63 186 235 2 63 182 146 129 63 178 108 146 63 176 192 175 63 172 233 43 63 169 59 129 63 165 181 21 63 "
          "162 83 104 63 159 20 93 63 155 245 234 63 152 246 44 63 150 19 95 63 147 75 238 63 144 158 92 63 142 9 70 "
          "63 139 139 95 63 137 35 117 63 134 208 110 63 132 145 60 63 130 100 227 63 128 74 126 63 124 130 95 63 120 "
          "144 89 63 116 189 99 63 113 8 24 63 109 111 35 63 105 241 69 63 102 141 79 63 99 66 39 63 96 14 190 63 92 "
          "242 25 63 89 235 71 63 86 249 101 63 84 27 156 63 81 81 36 63 78 153 59 63 75 243 42 63 73 94 67 63 70 217 "
          "227 63 68 101 108 63 66 0 72 63 63 169 236 63 61 97 206 63 59 39 111 63 56 250 83 63 54 218 5 63 52 198 22 "
          "63 50 190 28 63 48 193 178 63 46 208 114 63 44 234 2 63 43 14 9 63 41 60 47 63 39 116 36 63 37 181 154 63 "
          "36 0 68 63 34 83 220 63 32 176 26 63 31 20 190 63 29 129 135 63 27 246 57 63 26 114 152 63 24 246 106 63 23 "
          "129 123 63 22 19 150 63 20 172 135 63 19 76 30 63 17 242 44 63 16 158 132 63 15 80 253 63 14 9 105 63 12 "
          "199 162 63 11 139 128 63 10 84 222 63 9 35 150 63 7 247 135 63 6 208 142 63 5 174 137 63 4 145 91 63 3 120 "
          "227 63 2 101 4 63 1 85 162 63 0 74 159 62 254 135 200 62 252 130 167 62 250 133 172 62 248 144 164 62 246 "
          "163 98 62 244 189 183 62 242 223 116 62 241 8 115 62 239 56 135 62 237 111 137 62 235 173 79 62 233 241 180 "
          "62 232 60 146 62 230 141 200 62 228 229 46 62 227 66 167 62 225 166 14 62 224 15 70 62 222 126 45 62 220 "
          "242 167 62 219 108 150 62 217 235 218 62 216 112 93 62 214 249 255 62 213 136 168 62 212 28 62 62 210 180 "
          "167 62 209 81 204 62 207 243 148 62 206 153 233 62 205 68 178 62 203 243 221 62 202 167 81 62 201 94 251 62 "
          "200 26 199 62 198 218 160 62 197 158 114 62 196 102 45 62 195 49 187 62 194 1 13 62 192 212 18 62 191 170 "
          "181 62 190 132 232 62 189 98 155 62 188 67 189 62 187 40 64 62 186 16 19 62 184 251 40 62 183 233 113 62 "
          "182 218 223 62 181 207 99 62 180 198 243 62 179 193 127 62 178 190 251 62 177 191 93 62 176 194 147 62 175 "
          "200 149 62 174 209 87 62 173 220 204 62 172 234 232 62 171 251 164 62 171 14 240 62 170 36 198 62 169 61 25 "
          "62 168 87 223 62 167 117 16 62 166 148 161 62 165 182 135 62 164 218 187 62 164 1 52 62 163 41 232 62 162 "
          "84 207 62 161 129 222 62 160 177 15 62 159 226 89 62 159 21 181 62 158 75 26 62 157 130 128 62 156 187 224 "
          "62 155 247 51 62 155 52 112 62 154 115 147 62 153 180 145 62 152 247 101 62 152 60 10 62 151 130 120 62 150 "
          "202 167 62 150 20 147 62 149 96 51 62 148 173 132 62 147 252 126 62 147 77 27 62 146 159 87 62 145 243 42 "
          "62 145 72 144 62 144 159 131 62 143 247 254 62 143 81 252 62 142 173 119 62 142 10 105 62 141 104 207 62 "
          "140 200 162 62 140 41 223 62 139 140 128 62 138 240 128 62 138 85 221 62 137 188 144 62 137 36 148 62 136 "
          "141 233 62 135 248 134 62 135 100 104 62 134 209 140 62 134 63 238 62 133 175 137 62 133 32 87 62 132 146 "
          "89 62 132 5 136 62 131 121 224 62 130 239 96 62 130 102 1 62 129 221 193 62 129 86 158 62 128 208 146 62 "
          "128 75 155 62 127 143 108 62 126 137 190 62 125 134 35 62 124 132 154 62 123 133 25 62 122 135 154 62 121 "
          "140 26 62 120 146 143 64 121 29 32 64 121 29 32 64 121 29 32 64 121 29 32 64 121 29 32 64 111 40 241 64 104 "
          "136 198 64 99 202 249 64 96 60 159 64 87 148 15 64 79 78 93 64 72 137 50 64 67 255 160 64 60 23 50 64 54 "
          "143 181 64 49 54 164 64 45 235 120 64 41 140 28 64 37 4 193 64 34 73 1 64 31 66 196 64 26 198 27 64 22 220 "
          "118 64 19 120 210 64 16 150 150 64 13 9 133 64 8 187 181 64 5 239 153 64 3 128 245 64 0 46 94 63 250 70 11 "
          "63 244 179 251 63 239 158 45 63 232 92 100 63 228 26 8 63 221 150 185 63 218 16 182 63 212 44 116 63 206 "
          "151 145 63 201 75 248 63 196 68 37 63 191 122 222 63 189 96 228 63 184 249 161 63 180 197 156 63 176 193 73 "
          "63 172 233 171 63 169 59 234 63 165 181 100 63 162 83 170 63 159 20 145 63 155 246 16 63 152 246 68 63 150 "
          "19 113 63 147 75 250 63 144 158 98 63 142 9 70 63 139 139 91 63 137 35 112 63 134 208 100 63 132 145 48 63 "
          "130 100 215 63 128 74 113 63 124 130 67 63 120 144 58 63 116 189 70 63 113 7 252 63 109 111 9 63 105 241 45 "
          "63 102 141 55 63 99 66 14 63 96 14 165 63 92 241 255 63 89 235 45 63 86 249 75 63 84 27 132 63 81 81 12 63 "
          "78 153 36 63 75 243 20 63 73 94 46 63 70 217 207 63 68 101 87 63 66 0 52 63 63 169 214 63 61 97 184 63 59 "
          "39 90 63 56 250 62 63 54 217 242 63 52 198 3 63 50 190 9 63 48 193 157 63 46 208 94 63 44 233 238 63 43 13 "
          "244 63 41 60 27 63 39 116 16 63 37 181 135 63 36 0 49 63 34 83 201 63 32 176 8 63 31 20 172 63 29 129 118 "
          "63 27 246 39 63 26 114 134 63 24 246 89 63 23 129 106 63 22 19 133 63 20 172 118 63 19 76 15 63 17 242 30 "
          "63 16 158 118 63 15 80 238 63 14 9 91 63 12 199 148 63 11 139 114 63 10 84 208 63 9 35 137 63 7 247 121 63 "
          "6 208 128 63 5 174 124 63 4 145 77 63 3 120 214 63 2 100 247 63 1 85 148 63 0 74 146 62 254 135 174 62 252 "
          "130 141 62 250 133 146 62 248 144 139 62 246 163 73 62 244 189 159 62 242 223 94 62 241 8 94 62 239 56 114 "
          "62 237 111 114 62 235 173 56 62 233 241 157 62 232 60 123 62 230 141 178 62 228 229 26 62 227 66 146 62 225 "
          "165 250 62 224 15 49 62 222 126 26 62 220 242 148 62 219 108 130 62 217 235 201 62 216 112 76 62 214 249 "
          "238 62 213 136 153 62 212 28 46 62 210 180 152 62 209 81 189 62 207 243 134 62 206 153 217 62 205 68 164 62 "
          "203 243 205 62 202 167 67 62 201 94 238 62 200 26 186 62 198 218 149 62 197 158 102 62 196 102 34 62 195 49 "
          "177 62 194 1 2 62 192 212 6 62 191 170 170 62 190 132 221 62 189 98 144 62 188 67 178 62 187 40 53 62 186 "
          "16 8 62 184 251 29 62 183 233 103 62 182 218 212 62 181 207 91 62 180 198 235 62 179 193 118 62 178 190 243 "
          "62 177 191 82 62 176 194 137 62 175 200 140 62 174 209 78 62 173 220 195 62 172 234 224 62 171 251 156 62 "
          "171 14 233 62 170 36 190 62 169 61 17 62 168 87 217 62 167 117 10 62 166 148 155 62 165 182 130 62 164 218 "
          "182 62 164 1 46 62 163 41 226 62 162 84 200 62 161 129 216 62 160 177 10 62 159 226 84 62 159 21 176 62 158 "
          "75 21 62 157 130 124 62 156 187 219 62 155 247 47 62 155 52 108 62 154 115 141 62 153 180 140 62 152 247 97 "
          "62 152 60 6 62 151 130 115 62 150 202 162 62 150 20 143 62 149 96 47 62 148 173 128 62 147 252 121 62 147 "
          "77 24 62 146 159 83 62 145 243 38 62 145 72 142 62 144 159 129 62 143 247 252 62 143 81 248 62 142 173 115 "
          "62 142 10 102 62 141 104 204 62 140 200 158 62 140 41 220 62 139 140 125 62 138 240 127 62 138 85 219 62 "
          "137 188 142 62 137 36 147 62 136 141 230 62 135 248 132 62 135 100 103 62 134 209 138 62 134 63 236 62 133 "
          "175 134 62 133 32 86 62 132 146 87 62 132 5 133 62 131 121 223 62 130 239 93 62 130 101 255 62 129 221 192 "
          "62 129 86 156 62 128 208 145 62 128 75 154 62 127 143 102 62 126 137 185 62 125 134 32 62 124 132 151 62 "
          "123 133 22 62 122 135 152 62 121 140 26 62 120 146 143 64 134 137 135 64 134 137 135 64 134 137 135 64 134 "
          "137 135 64 134 137 135 64 128 229 97 64 122 71 218 64 118 204 206 64 114 135 172 64 103 209 184 64 95 63 "
          "147 64 88 60 92 64 82 165 9 64 74 46 17 64 67 90 17 64 61 227 216 64 57 165 174 64 52 59 245 64 47 202 127 "
          "64 44 62 10 64 40 89 113 64 34 188 161 64 29 188 45 64 26 144 94 64 22 173 6 64 17 242 106 64 13 158 231 64 "
          "9 173 127 64 6 19 201 64 2 202 38 63 255 150 150 63 247 89 246 63 242 92 113 63 235 5 12 63 230 228 109 63 "
          "224 76 95 63 218 18 27 63 212 45 154 63 206 152 124 63 201 76 170 63 198 217 11 63 193 255 147 63 189 97 57 "
          "63 184 249 222 63 180 197 191 63 176 193 99 63 172 233 188 63 169 59 240 63 165 181 99 63 162 83 166 63 159 "
          "20 138 63 155 246 7 63 152 246 57 63 150 19 100 63 147 75 237 63 144 158 84 63 142 9 56 63 139 139 78 63 "
          "137 35 98 63 134 208 88 63 132 145 35 63 130 100 202 63 128 74 100 63 124 130 42 63 120 144 34 63 116 189 "
          "45 63 113 7 227 63 109 110 239 63 105 241 17 63 102 141 28 63 99 65 245 63 96 14 141 63 92 241 232 63 89 "
          "235 23 63 86 249 53 63 84 27 109 63 81 80 245 63 78 153 13 63 75 242 253 63 73 94 23 63 70 217 183 63 68 "
          "101 65 63 66 0 30 63 63 169 194 63 61 97 164 63 59 39 70 63 56 250 42 63 54 217 221 63 52 197 239 63 50 189 "
          "246 63 48 193 139 63 46 208 76 63 44 233 221 63 43 13 227 63 41 60 10 63 39 115 255 63 37 181 117 63 36 0 "
          "32 63 34 83 183 63 32 175 247 63 31 20 156 63 29 129 102 63 27 246 24 63 26 114 118 63 24 246 74 63 23 129 "
          "91 63 22 19 117 63 20 172 102 63 19 76 0 63 17 242 15 63 16 158 103 63 15 80 224 63 14 9 76 63 12 199 134 "
          "63 11 139 100 63 10 84 194 63 9 35 122 63 7 247 108 63 6 208 113 63 5 174 110 63 4 145 64 63 3 120 201 63 2 "
          "100 234 63 1 85 136 63 0 74 135 62 254 135 151 62 252 130 119 62 250 133 124 62 248 144 116 62 246 163 51 "
          "62 244 189 136 62 242 223 71 62 241 8 69 62 239 56 91 62 237 111 94 62 235 173 36 62 233 241 140 62 232 60 "
          "107 62 230 141 161 62 228 229 9 62 227 66 130 62 225 165 234 62 224 15 33 62 222 126 9 62 220 242 131 62 "
          "219 108 114 62 217 235 185 62 216 112 59 62 214 249 223 62 213 136 136 62 212 28 31 62 210 180 136 62 209 "
          "81 174 62 207 243 119 62 206 153 204 62 205 68 151 62 203 243 194 62 202 167 55 62 201 94 226 62 200 26 175 "
          "62 198 218 136 62 197 158 92 62 196 102 22 62 195 49 166 62 194 0 247 62 192 211 250 62 191 170 159 62 190 "
          "132 210 62 189 98 133 62 188 67 168 62 187 40 44 62 186 16 1 62 184 251 21 62 183 233 94 62 182 218 203 62 "
          "181 207 80 62 180 198 224 62 179 193 108 62 178 190 234 62 177 191 74 62 176 194 129 62 175 200 132 62 174 "
          "209 70 62 173 220 187 62 172 234 217 62 171 251 148 62 171 14 225 62 170 36 182 62 169 61 10 62 168 87 209 "
          "62 167 117 2 62 166 148 147 62 165 182 123 62 164 218 175 62 164 1 40 62 163 41 220 62 162 84 194 62 161 "
          "129 210 62 160 177 3 62 159 226 78 62 159 21 169 62 158 75 15 62 157 130 117 62 156 187 215 62 155 247 42 "
          "62 155 52 104 62 154 115 138 62 153 180 138 62 152 247 95 62 152 60 2 62 151 130 112 62 150 202 159 62 150 "
          "20 139 62 149 96 43 62 148 173 125 62 147 252 119 62 147 77 21 62 146 159 81 62 145 243 37 62 145 72 139 62 "
          "144 159 127 62 143 247 249 62 143 81 247 62 142 173 112 62 142 10 99 62 141 104 201 62 140 200 156 62 140 "
          "41 218 62 139 140 124 62 138 240 125 62 138 85 218 62 137 188 141 62 137 36 147 62 136 141 229 62 135 248 "
          "131 62 135 100 102 62 134 209 137 62 134 63 235 62 133 175 133 62 133 32 85 62 132 146 87 62 132 5 133 62 "
          "131 121 223 62 130 239 93 62 130 101 255 62 129 221 192 62 129 86 156 62 128 208 145 62 128 75 154 62 127 "
          "143 102 62 126 137 185 62 125 134 32 62 124 132 151 62 123 133 22 62 122 135 152 62 121 140 26 62 120 146 "
          "143 64 14 218 69 64 14 218 69 64 14 218 69 64 14 218 69 64 14 218 69 64 2 50 243 63 239 48 52 63 227 193 79 "
          "63 219 61 215 63 212 158 176 63 207 69 255 63 200 136 176 63 197 21 245 63 194 53 184 63 193 165 12 63 191 "
          "89 220 63 189 95 110 63 190 185 25 63 190 122 87 63 190 59 147 63 191 92 171 63 189 212 236 63 189 170 241 "
          "63 188 88 31 63 187 38 196 63 187 24 31 63 186 10 114 63 186 50 238 63 185 164 147 63 186 120 204 63 186 "
          "150 109 63 188 47 96 63 190 75 248 63 189 71 145 63 188 156 23 63 188 80 231 63 188 111 29 63 186 34 247 63 "
          "184 23 120 63 183 219 240 63 182 112 7 63 181 83 252 63 178 196 52 63 176 106 16 63 174 68 224 63 172 87 "
          "149 63 168 153 99 63 167 7 46 63 163 141 85 63 160 55 33 63 157 3 27 63 153 239 58 63 152 245 170 63 150 18 "
          "240 63 147 75 147 63 144 158 18 63 142 9 15 63 139 139 44 63 137 35 71 63 134 208 67 63 132 145 21 63 130 "
          "100 190 63 128 74 89 63 124 130 24 63 120 144 20 63 116 189 31 63 113 7 215 63 109 110 228 63 105 241 6 63 "
          "102 141 17 63 99 65 233 63 96 14 128 63 92 241 219 63 89 235 10 63 86 249 42 63 84 27 99 63 81 80 236 63 78 "
          "153 4 63 75 242 244 63 73 94 14 63 70 217 174 63 68 101 56 63 66 0 21 63 63 169 185 63 61 97 156 63 59 39 "
          "61 63 56 250 34 63 54 217 213 63 52 197 231 63 50 189 238 63 48 193 131 63 46 208 68 63 44 233 213 63 43 13 "
          "219 63 41 60 3 63 39 115 249 63 37 181 110 63 36 0 25 63 34 83 176 63 32 175 240 63 31 20 148 63 29 129 94 "
          "63 27 246 17 63 26 114 112 63 24 246 67 63 23 129 84 63 22 19 110 63 20 172 97 63 19 75 248 63 17 242 8 63 "
          "16 158 97 63 15 80 217 63 14 9 70 63 12 199 127 63 11 139 93 63 10 84 188 63 9 35 116 63 7 247 102 63 6 208 "
          "108 63 5 174 104 63 4 145 58 63 3 120 195 63 2 100 228 63 1 85 131 63 0 74 130 62 254 135 139 62 252 130 "
          "108 62 250 133 113 62 248 144 105 62 246 163 42 62 244 189 126 62 242 223 63 62 241 8 62 62 239 56 83 62 "
          "237 111 85 62 235 173 28 62 233 241 130 62 232 60 97 62 230 141 150 62 228 228 255 62 227 66 120 62 225 165 "
          "226 62 224 15 25 62 222 126 3 62 220 242 125 62 219 108 109 62 217 235 179 62 216 112 54 62 214 249 217 62 "
          "213 136 131 62 212 28 24 62 210 180 130 62 209 81 167 62 207 243 113 62 206 153 198 62 205 68 145 62 203 "
          "243 188 62 202 167 49 62 201 94 221 62 200 26 169 62 198 218 130 62 197 158 85 62 196 102 16 62 195 49 159 "
          "62 194 0 241 62 192 211 246 62 191 170 155 62 190 132 207 62 189 98 130 62 188 67 165 62 187 40 40 62 186 "
          "15 250 62 184 251 16 62 183 233 89 62 182 218 200 62 181 207 77 62 180 198 221 62 179 193 106 62 178 190 "
          "231 62 177 191 72 62 176 194 128 62 175 200 129 62 174 209 66 62 173 220 184 62 172 234 212 62 171 251 144 "
          "62 171 14 222 62 170 36 180 62 169 61 8 62 168 87 207 62 167 117 0 62 166 148 146 62 165 182 121 62 164 218 "
          "173 62 164 1 38 62 163 41 218 62 162 84 193 62 161 129 207 62 160 177 1 62 159 226 76 62 159 21 168 62 158 "
          "75 12 62 157 130 116 62 156 187 212 62 155 247 39 62 155 52 102 62 154 115 136 62 153 180 135 62 152 247 93 "
          "62 152 60 0 62 151 130 110 62 150 202 159 62 150 20 139 62 149 96 42 62 148 173 123 62 147 252 117 62 147 "
          "77 19 62 146 159 78 62 145 243 35 62 145 72 137 62 144 159 124 62 143 247 248 62 143 81 246 62 142 173 112 "
          "62 142 10 99 62 141 104 201 62 140 200 156 62 140 41 218 62 139 140 124 62 138 240 125 62 138 85 216 62 137 "
          "188 140 62 137 36 145 62 136 141 230 62 135 248 130 62 135 100 100 62 134 209 137 62 134 63 235 62 133 175 "
          "133 62 133 32 85 62 132 146 87 62 132 5 133 62 131 121 223 62 130 239 93 62 130 101 255 62 129 221 192 62 "
          "129 86 156 62 128 208 145 62 128 75 154 62 127 143 102 62 126 137 185 62 125 134 32 62 124 132 151 62 123 "
          "133 22 62 122 135 152 62 121 140 26 62 120 146 143 64 14 218 66 64 14 218 66 64 14 218 66 64 14 218 66 64 "
          "14 218 66 63 255 22 175 63 239 44 213 63 223 243 145 63 212 152 81 63 206 182 23 63 201 244 138 63 198 27 "
          "202 63 192 177 18 63 192 40 110 63 189 215 18 63 189 146 236 63 187 181 21 63 189 40 55 63 189 0 25 63 190 "
          "58 188 63 190 8 233 63 189 212 251 63 189 171 125 63 189 128 37 63 189 93 165 63 188 41 49 63 188 22 217 63 "
          "188 71 152 63 187 189 126 63 188 157 125 63 189 227 50 63 190 121 121 63 192 183 19 63 191 197 156 63 191 "
          "47 245 63 189 167 139 63 189 219 142 63 187 147 86 63 185 148 131 63 185 114 144 63 184 27 74 63 181 84 184 "
          "63 178 196 194 63 176 106 110 63 174 69 10 63 172 87 184 63 168 153 124 63 167 7 64 63 163 141 94 63 160 55 "
          "41 63 157 3 32 63 153 239 63 63 152 245 173 63 150 18 241 63 147 75 147 63 144 158 17 63 142 9 12 63 139 "
          "139 40 63 137 35 67 63 134 208 62 63 132 145 16 63 130 100 184 63 128 74 83 63 124 130 13 63 120 144 8 63 "
          "116 189 20 63 113 7 205 63 109 110 216 63 105 240 252 63 102 141 7 63 99 65 223 63 96 14 119 63 92 241 210 "
          "63 89 235 0 63 86 249 31 63 84 27 87 63 81 80 224 63 78 152 249 63 75 242 233 63 73 94 5 63 70 217 165 63 "
          "68 101 46 63 66 0 11 63 63 169 175 63 61 97 146 63 59 39 51 63 56 250 24 63 54 217 205 63 52 197 224 63 50 "
          "189 230 63 48 193 123 63 46 208 59 63 44 233 203 63 43 13 209 63 41 59 249 63 39 115 238 63 37 181 100 63 "
          "36 0 14 63 34 83 167 63 32 175 231 63 31 20 139 63 29 129 85 63 27 246 7 63 26 114 102 63 24 246 57 63 23 "
          "129 75 63 22 19 103 63 20 172 88 63 19 75 240 63 17 241 255 63 16 158 89 63 15 80 210 63 14 9 63 63 12 199 "
          "120 63 11 139 86 63 10 84 181 63 9 35 110 63 7 247 95 63 6 208 102 63 5 174 98 63 4 145 52 63 3 120 188 63 "
          "2 100 222 63 1 85 124 63 0 74 122 62 254 135 126 62 252 130 95 62 250 133 101 62 248 144 94 62 246 163 30 "
          "62 244 189 116 62 242 223 53 62 241 8 51 62 239 56 73 62 237 111 74 62 235 173 18 62 233 241 119 62 232 60 "
          "88 62 230 141 142 62 228 228 247 62 227 66 114 62 225 165 218 62 224 15 17 62 222 125 249 62 220 242 116 62 "
          "219 108 99 62 217 235 170 62 216 112 45 62 214 249 207 62 213 136 123 62 212 28 16 62 210 180 124 62 209 81 "
          "161 62 207 243 107 62 206 153 191 62 205 68 139 62 203 243 182 62 202 167 44 62 201 94 214 62 200 26 163 62 "
          "198 218 125 62 197 158 80 62 196 102 11 62 195 49 154 62 194 0 236 62 192 211 240 62 191 170 149 62 190 132 "
          "201 62 189 98 124 62 188 67 159 62 187 40 34 62 186 15 246 62 184 251 11 62 183 233 84 62 182 218 195 62 "
          "181 207 71 62 180 198 216 62 179 193 100 62 178 190 226 62 177 191 66 62 176 194 121 62 175 200 124 62 174 "
          "209 62 62 173 220 179 62 172 234 210 62 171 251 141 62 171 14 219 62 170 36 177 62 169 61 5 62 168 87 205 "
          "62 167 116 253 62 166 148 143 62 165 182 119 62 164 218 171 62 164 1 35 62 163 41 216 62 162 84 190 62 161 "
          "129 206 62 160 176 254 62 159 226 73 62 159 21 166 62 158 75 10 62 157 130 113 62 156 187 211 62 155 247 37 "
          "62 155 52 100 62 154 115 134 62 153 180 133 62 152 247 90 62 152 59 255 62 151 130 108 62 150 202 156 62 "
          "150 20 136 62 149 96 42 62 148 173 122 62 147 252 117 62 147 77 19 62 146 159 78 62 145 243 33 62 145 72 "
          "136 62 144 159 123 62 143 247 246 62 143 81 244 62 142 173 111 62 142 10 97 62 141 104 199 62 140 200 155 "
          "62 140 41 216 62 139 140 121 62 138 240 123 62 138 85 216 62 137 188 139 62 137 36 145 62 136 141 230 62 "
          "135 248 130 62 135 100 100 62 134 209 137 62 134 63 235 62 133 175 132 62 133 32 84 62 132 146 86 62 132 5 "
          "133 62 131 121 221 62 130 239 93 62 130 101 255 62 129 221 192 62 129 86 156 62 128 208 145 62 128 75 154 "
          "62 127 143 102 62 126 137 185 62 125 134 32 62 124 132 151 62 123 133 22 62 122 135 152 62 121 140 26 62 "
          "120 146 143 64 21 114 228 64 21 114 228 64 21 114 228 64 21 114 228 64 21 114 228 64 7 135 184 64 0 117 98 "
          "63 242 246 132 63 235 222 179 63 224 102 148 63 217 236 211 63 212 149 15 63 208 43 187 63 204 112 229 63 "
          "201 55 186 63 198 114 221 63 195 254 194 63 196 252 23 63 196 93 75 63 195 213 211 63 196 168 234 63 194 "
          "230 195 63 194 129 102 63 192 249 116 63 192 177 159 63 191 90 195 63 191 60 147 63 190 97 220 63 189 223 "
          "48 63 190 206 125 63 191 5 79 63 191 162 87 63 192 183 85 63 191 197 160 63 189 227 114 63 189 167 11 63 "
          "188 112 53 63 187 146 108 63 185 147 128 63 183 219 243 63 182 111 159 63 179 158 116 63 177 4 75 63 176 "
          "105 82 63 174 68 0 63 170 101 158 63 168 152 188 63 165 3 116 63 163 140 236 63 160 54 206 63 157 2 218 63 "
          "153 239 14 63 152 245 139 63 150 18 217 63 147 75 132 63 144 158 11 63 142 9 15 63 139 139 45 63 137 35 74 "
          "63 134 208 73 63 132 145 28 63 130 100 198 63 128 74 98 63 124 130 42 63 120 144 36 63 116 189 49 63 113 7 "
          "232 63 109 110 245 63 105 241 23 63 102 141 34 63 99 65 250 63 96 14 145 63 92 241 235 63 89 235 27 63 86 "
          "249 59 63 84 27 115 63 81 80 253 63 78 153 20 63 75 243 4 63 73 94 30 63 70 217 189 63 68 101 70 63 66 0 35 "
          "63 63 169 198 63 61 97 168 63 59 39 73 63 56 250 46 63 54 217 226 63 52 197 244 63 50 189 251 63 48 193 144 "
          "63 46 208 81 63 44 233 225 63 43 13 231 63 41 60 13 63 39 116 3 63 37 181 120 63 36 0 34 63 34 83 187 63 32 "
          "175 250 63 31 20 158 63 29 129 104 63 27 246 26 63 26 114 122 63 24 246 78 63 23 129 94 63 22 19 121 63 20 "
          "172 106 63 19 76 1 63 17 242 17 63 16 158 105 63 15 80 226 63 14 9 78 63 12 199 136 63 11 139 102 63 10 84 "
          "196 63 9 35 126 63 7 247 112 63 6 208 118 63 5 174 114 63 4 145 67 63 3 120 203 63 2 100 238 63 1 85 139 63 "
          "0 74 137 62 254 135 154 62 252 130 124 62 250 133 127 62 248 144 121 62 246 163 56 62 244 189 141 62 242 "
          "223 77 62 241 8 76 62 239 56 98 62 237 111 98 62 235 173 42 62 233 241 143 62 232 60 111 62 230 141 164 62 "
          "228 229 12 62 227 66 133 62 225 165 238 62 224 15 37 62 222 126 13 62 220 242 135 62 219 108 119 62 217 235 "
          "188 62 216 112 63 62 214 249 226 62 213 136 140 62 212 28 32 62 210 180 140 62 209 81 177 62 207 243 122 62 "
          "206 153 207 62 205 68 153 62 203 243 198 62 202 167 58 62 201 94 229 62 200 26 178 62 198 218 140 62 197 "
          "158 95 62 196 102 25 62 195 49 169 62 194 0 250 62 192 211 254 62 191 170 161 62 190 132 213 62 189 98 136 "
          "62 188 67 170 62 187 40 45 62 186 16 0 62 184 251 21 62 183 233 94 62 182 218 205 62 181 207 83 62 180 198 "
          "226 62 179 193 111 62 178 190 236 62 177 191 77 62 176 194 132 62 175 200 134 62 174 209 70 62 173 220 188 "
          "62 172 234 217 62 171 251 149 62 171 14 226 62 170 36 185 62 169 61 13 62 168 87 212 62 167 117 5 62 166 "
          "148 151 62 165 182 126 62 164 218 178 62 164 1 41 62 163 41 221 62 162 84 194 62 161 129 211 62 160 177 5 "
          "62 159 226 80 62 159 21 173 62 158 75 17 62 157 130 118 62 156 187 215 62 155 247 42 62 155 52 104 62 154 "
          "115 138 62 153 180 138 62 152 247 95 62 152 60 3 62 151 130 114 62 150 202 161 62 150 20 140 62 149 96 46 "
          "62 148 173 125 62 147 252 120 62 147 77 21 62 146 159 81 62 145 243 37 62 145 72 139 62 144 159 127 62 143 "
          "247 249 62 143 81 247 62 142 173 112 62 142 10 99 62 141 104 201 62 140 200 156 62 140 41 218 62 139 140 "
          "124 62 138 240 125 62 138 85 218 62 137 188 141 62 137 36 147 62 136 141 229 62 135 248 131 62 135 100 102 "
          "62 134 209 137 62 134 63 235 62 133 175 133 62 133 32 85 62 132 146 87 62 132 5 133 62 131 121 223 62 130 "
          "239 93 62 130 101 255 62 129 221 192 62 129 86 156 62 128 208 145 62 128 75 154 62 127 143 102 62 126 137 "
          "185 62 125 134 32 62 124 132 151 62 123 133 22 62 122 135 152 62 121 140 26 62 120 146 143 64 48 14 21 64 "
          "48 14 21 64 48 14 21 64 48 14 21 64 48 14 21 64 36 191 144 64 29 64 92 64 25 193 59 64 21 121 195 64 15 55 "
          "19 64 10 48 54 64 4 227 41 64 1 146 163 63 253 128 70 63 246 205 78 63 242 187 4 63 237 138 190 63 234 127 "
          "157 63 231 210 8 63 229 101 255 63 228 145 142 63 224 0 16 63 221 19 12 63 218 148 202 63 215 95 156 63 212 "
          "167 138 63 210 96 201 63 208 137 206 63 207 28 44 63 204 217 187 63 204 67 83 63 202 207 192 63 203 35 46 "
          "63 199 187 119 63 198 14 96 63 195 72 248 63 194 80 233 63 192 41 99 63 188 179 59 63 187 28 236 63 185 220 "
          "156 63 183 32 0 63 180 156 98 63 176 106 233 63 174 69 51 63 172 87 217 63 168 153 145 63 167 7 77 63 163 "
          "141 96 63 160 55 48 63 157 3 42 63 153 239 77 63 152 245 193 63 150 19 9 63 147 75 174 63 144 158 50 63 142 "
          "9 48 63 139 139 77 63 137 35 105 63 134 208 101 63 132 145 56 63 130 100 225 63 128 74 123 63 124 130 90 63 "
          "120 144 83 63 116 189 96 63 113 8 21 63 109 111 33 63 105 241 69 63 102 141 79 63 99 66 39 63 96 14 190 63 "
          "92 242 25 63 89 235 71 63 86 249 101 63 84 27 156 63 81 81 36 63 78 153 59 63 75 243 42 63 73 94 67 63 70 "
          "217 227 63 68 101 108 63 66 0 72 63 63 169 236 63 61 97 206 63 59 39 111 63 56 250 83 63 54 218 5 63 52 198 "
          "22 63 50 190 28 63 48 193 178 63 46 208 114 63 44 234 2 63 43 14 8 63 41 60 46 63 39 116 35 63 37 181 151 "
          "63 36 0 66 63 34 83 217 63 32 176 24 63 31 20 188 63 29 129 134 63 27 246 56 63 26 114 149 63 24 246 104 63 "
          "23 129 122 63 22 19 148 63 20 172 134 63 19 76 30 63 17 242 44 63 16 158 132 63 15 80 253 63 14 9 105 63 12 "
          "199 162 63 11 139 128 63 10 84 222 63 9 35 150 63 7 247 135 63 6 208 142 63 5 174 137 63 4 145 91 63 3 120 "
          "227 63 2 101 4 63 1 85 162 63 0 74 159 62 254 135 200 62 252 130 167 62 250 133 172 62 248 144 164 62 246 "
          "163 98 62 244 189 183 62 242 223 116 62 241 8 115 62 239 56 135 62 237 111 135 62 235 173 78 62 233 241 178 "
          "62 232 60 145 62 230 141 198 62 228 229 45 62 227 66 167 62 225 166 14 62 224 15 70 62 222 126 45 62 220 "
          "242 167 62 219 108 150 62 217 235 218 62 216 112 93 62 214 249 255 62 213 136 168 62 212 28 62 62 210 180 "
          "167 62 209 81 204 62 207 243 148 62 206 153 233 62 205 68 178 62 203 243 221 62 202 167 81 62 201 94 251 62 "
          "200 26 199 62 198 218 160 62 197 158 114 62 196 102 45 62 195 49 187 62 194 1 13 62 192 212 18 62 191 170 "
          "181 62 190 132 232 62 189 98 155 62 188 67 189 62 187 40 64 62 186 16 19 62 184 251 40 62 183 233 113 62 "
          "182 218 223 62 181 207 99 62 180 198 243 62 179 193 126 62 178 190 251 62 177 191 90 62 176 194 145 62 175 "
          "200 148 62 174 209 85 62 173 220 202 62 172 234 232 62 171 251 164 62 171 14 240 62 170 36 198 62 169 61 25 "
          "62 168 87 223 62 167 117 16 62 166 148 161 62 165 182 135 62 164 218 187 62 164 1 52 62 163 41 231 62 162 "
          "84 204 62 161 129 220 62 160 177 14 62 159 226 89 62 159 21 181 62 158 75 26 62 157 130 128 62 156 187 224 "
          "62 155 247 51 62 155 52 112 62 154 115 147 62 153 180 145 62 152 247 101 62 152 60 10 62 151 130 120 62 150 "
          "202 167 62 150 20 147 62 149 96 51 62 148 173 132 62 147 252 126 62 147 77 27 62 146 159 87 62 145 243 42 "
          "62 145 72 144 62 144 159 131 62 143 247 254 62 143 81 252 62 142 173 119 62 142 10 105 62 141 104 207 62 "
          "140 200 162 62 140 41 223 62 139 140 128 62 138 240 128 62 138 85 221 62 137 188 144 62 137 36 148 62 136 "
          "141 233 62 135 248 134 62 135 100 104 62 134 209 140 62 134 63 238 62 133 175 137 62 133 32 87 62 132 146 "
          "89 62 132 5 136 62 131 121 224 62 130 239 96 62 130 102 1 62 129 221 193 62 129 86 158 62 128 208 146 62 "
          "128 75 155 62 127 143 108 62 126 137 190 62 125 134 35 62 124 132 154 62 123 133 25 62 122 135 154 62 121 "
          "140 26 62 120 146 143 64 74 157 145 64 74 157 145 64 74 157 145 64 74 157 145 64 74 157 145 64 68 161 73 64 "
          "62 120 193 64 58 9 175 64 54 184 87 64 47 178 72 64 42 26 28 64 37 128 161 64 34 198 34 64 29 107 218 64 25 "
          "195 50 64 22 155 154 64 19 213 11 64 17 109 172 64 14 201 151 64 13 128 4 64 11 240 203 64 9 65 10 64 7 3 "
          "114 64 4 97 158 64 2 251 63 64 0 65 36 63 251 189 74 63 245 217 154 63 242 71 14 63 237 124 160 63 233 46 "
          "144 63 229 92 19 63 226 5 39 63 221 34 244 63 216 153 139 63 212 107 65 63 208 144 163 63 205 5 93 63 201 "
          "199 70 63 196 156 35 63 193 226 137 63 189 40 183 63 184 168 128 63 182 145 13 63 178 107 163 63 174 116 "
          "242 63 170 170 96 63 167 9 27 63 165 180 231 63 162 83 71 63 159 20 72 63 155 245 224 63 152 246 44 63 150 "
          "19 97 63 147 75 242 63 144 158 99 63 142 9 78 63 139 139 102 63 137 35 125 63 134 208 116 63 132 145 65 63 "
          "130 100 233 63 128 74 130 63 124 130 104 63 120 144 94 63 116 189 106 63 113 8 32 63 109 111 44 63 105 241 "
          "78 63 102 141 88 63 99 66 47 63 96 14 198 63 92 242 31 63 89 235 77 63 86 249 107 63 84 27 162 63 81 81 42 "
          "63 78 153 65 63 75 243 48 63 73 94 74 63 70 217 232 63 68 101 114 63 66 0 78 63 63 169 242 63 61 97 212 63 "
          "59 39 116 63 56 250 88 63 54 218 11 63 52 198 28 63 50 190 34 63 48 193 183 63 46 208 119 63 44 234 7 63 43 "
          "14 13 63 41 60 51 63 39 116 41 63 37 181 159 63 36 0 72 63 34 83 224 63 32 176 31 63 31 20 195 63 29 129 "
          "141 63 27 246 62 63 26 114 157 63 24 246 111 63 23 129 128 63 22 19 154 63 20 172 138 63 19 76 33 63 17 242 "
          "48 63 16 158 138 63 15 81 2 63 14 9 110 63 12 199 167 63 11 139 132 63 10 84 226 63 9 35 155 63 7 247 140 "
          "63 6 208 145 63 5 174 142 63 4 145 95 63 3 120 232 63 2 101 7 63 1 85 165 63 0 74 164 62 254 135 208 62 252 "
          "130 175 62 250 133 178 62 248 144 172 62 246 163 105 62 244 189 189 62 242 223 125 62 241 8 122 62 239 56 "
          "142 62 237 111 142 62 235 173 84 62 233 241 184 62 232 60 152 62 230 141 204 62 228 229 53 62 227 66 173 62 "
          "225 166 21 62 224 15 76 62 222 126 53 62 220 242 173 62 219 108 155 62 217 235 225 62 216 112 98 62 214 250 "
          "5 62 213 136 174 62 212 28 66 62 210 180 172 62 209 81 207 62 207 243 153 62 206 153 237 62 205 68 184 62 "
          "203 243 227 62 202 167 87 62 201 95 2 62 200 26 205 62 198 218 165 62 197 158 120 62 196 102 48 62 195 49 "
          "191 62 194 1 16 62 192 212 20 62 191 170 184 62 190 132 236 62 189 98 158 62 188 67 192 62 187 40 66 62 186 "
          "16 23 62 184 251 43 62 183 233 115 62 182 218 225 62 181 207 102 62 180 198 245 62 179 193 129 62 178 190 "
          "253 62 177 191 93 62 176 194 147 62 175 200 150 62 174 209 87 62 173 220 205 62 172 234 235 62 171 251 165 "
          "62 171 14 242 62 170 36 200 62 169 61 27 62 168 87 226 62 167 117 18 62 166 148 163 62 165 182 139 62 164 "
          "218 190 62 164 1 54 62 163 41 233 62 162 84 207 62 161 129 222 62 160 177 15 62 159 226 89 62 159 21 181 62 "
          "158 75 26 62 157 130 128 62 156 187 224 62 155 247 51 62 155 52 113 62 154 115 148 62 153 180 147 62 152 "
          "247 103 62 152 60 12 62 151 130 121 62 150 202 169 62 150 20 147 62 149 96 51 62 148 173 132 62 147 252 126 "
          "62 147 77 27 62 146 159 87 62 145 243 43 62 145 72 145 62 144 159 133 62 143 248 0 62 143 81 253 62 142 173 "
          "119 62 142 10 105 62 141 104 207 62 140 200 162 62 140 41 223 62 139 140 128 62 138 240 129 62 138 85 222 "
          "62 137 188 145 62 137 36 151 62 136 141 234 62 135 248 135 62 135 100 105 62 134 209 140 62 134 63 238 62 "
          "133 175 137 62 133 32 87 62 132 146 89 62 132 5 136 62 131 121 224 62 130 239 96 62 130 102 1 62 129 221 "
          "193 62 129 86 158 62 128 208 146 62 128 75 155 62 127 143 108 62 126 137 190 62 125 134 35 62 124 132 154 "
          "62 123 133 25 62 122 135 154 62 121 140 26 62 120 146 143 64 97 227 198 64 97 227 198 64 97 227 198 64 97 "
          "227 198 64 97 227 198 64 87 68 30 64 82 100 128 64 78 235 151 64 76 78 240 64 68 93 186 64 63 92 189 64 58 "
          "10 126 64 53 155 74 64 48 216 183 64 43 205 97 64 40 132 42 64 37 50 210 64 33 206 209 64 31 47 141 64 29 "
          "75 77 64 28 40 91 64 24 175 94 64 21 203 247 64 18 100 46 64 16 150 169 64 13 9 212 64 9 228 189 64 7 34 "
          "173 64 4 194 0 64 1 115 66 63 252 219 7 63 247 87 155 63 242 90 221 63 235 3 185 63 228 27 31 63 224 75 113 "
          "63 218 17 103 63 212 45 5 63 206 152 3 63 201 76 77 63 196 68 94 63 193 255 89 63 189 97 16 63 184 249 196 "
          "63 180 197 182 63 176 193 95 63 172 233 191 63 169 59 250 63 165 181 116 63 162 83 184 63 159 20 160 63 155 "
          "246 32 63 152 246 85 63 150 19 127 63 147 76 7 63 144 158 111 63 142 9 83 63 139 139 104 63 137 35 125 63 "
          "134 208 114 63 132 145 61 63 130 100 228 63 128 74 126 63 124 130 93 63 120 144 83 63 116 189 96 63 113 8 "
          "21 63 109 111 33 63 105 241 69 63 102 141 79 63 99 66 38 63 96 14 189 63 92 242 22 63 89 235 68 63 86 249 "
          "98 63 84 27 153 63 81 81 33 63 78 153 56 63 75 243 39 63 73 94 65 63 70 217 224 63 68 101 105 63 66 0 70 63 "
          "63 169 234 63 61 97 204 63 59 39 109 63 56 250 80 63 54 218 3 63 52 198 21 63 50 190 27 63 48 193 174 63 46 "
          "208 112 63 44 233 255 63 43 14 6 63 41 60 44 63 39 116 34 63 37 181 151 63 36 0 66 63 34 83 217 63 32 176 "
          "24 63 31 20 188 63 29 129 134 63 27 246 56 63 26 114 149 63 24 246 104 63 23 129 121 63 22 19 147 63 20 172 "
          "132 63 19 76 27 63 17 242 42 63 16 158 132 63 15 80 252 63 14 9 103 63 12 199 160 63 11 139 126 63 10 84 "
          "220 63 9 35 148 63 7 247 133 63 6 208 139 63 5 174 136 63 4 145 89 63 3 120 226 63 2 101 2 63 1 85 160 63 0 "
          "74 158 62 254 135 197 62 252 130 163 62 250 133 168 62 248 144 161 62 246 163 94 62 244 189 178 62 242 223 "
          "115 62 241 8 111 62 239 56 133 62 237 111 133 62 235 173 76 62 233 241 178 62 232 60 145 62 230 141 197 62 "
          "228 229 44 62 227 66 163 62 225 166 11 62 224 15 66 62 222 126 42 62 220 242 163 62 219 108 147 62 217 235 "
          "217 62 216 112 91 62 214 249 255 62 213 136 168 62 212 28 59 62 210 180 164 62 209 81 201 62 207 243 146 62 "
          "206 153 231 62 205 68 178 62 203 243 221 62 202 167 81 62 201 94 251 62 200 26 199 62 198 218 160 62 197 "
          "158 114 62 196 102 45 62 195 49 187 62 194 1 13 62 192 212 18 62 191 170 181 62 190 132 232 62 189 98 155 "
          "62 188 67 189 62 187 40 64 62 186 16 19 62 184 251 40 62 183 233 113 62 182 218 223 62 181 207 99 62 180 "
          "198 243 62 179 193 126 62 178 190 251 62 177 191 90 62 176 194 145 62 175 200 146 62 174 209 83 62 173 220 "
          "201 62 172 234 230 62 171 251 162 62 171 14 239 62 170 36 198 62 169 61 25 62 168 87 223 62 167 117 16 62 "
          "166 148 161 62 165 182 135 62 164 218 187 62 164 1 52 62 163 41 231 62 162 84 204 62 161 129 220 62 160 177 "
          "14 62 159 226 89 62 159 21 181 62 158 75 26 62 157 130 128 62 156 187 224 62 155 247 51 62 155 52 112 62 "
          "154 115 147 62 153 180 145 62 152 247 101 62 152 60 9 62 151 130 119 62 150 202 166 62 150 20 145 62 149 96 "
          "50 62 148 173 131 62 147 252 126 62 147 77 27 62 146 159 87 62 145 243 42 62 145 72 144 62 144 159 131 62 "
          "143 247 253 62 143 81 250 62 142 173 117 62 142 10 103 62 141 104 205 62 140 200 161 62 140 41 222 62 139 "
          "140 128 62 138 240 128 62 138 85 221 62 137 188 144 62 137 36 148 62 136 141 233 62 135 248 134 62 135 100 "
          "104 62 134 209 140 62 134 63 238 62 133 175 137 62 133 32 87 62 132 146 89 62 132 5 136 62 131 121 224 62 "
          "130 239 96 62 130 102 1 62 129 221 193 62 129 86 158 62 128 208 146 62 128 75 155 62 127 143 108 62 126 137 "
          "190 62 125 134 35 62 124 132 154 62 123 133 25 62 122 135 154 62 121 140 26 62 120 146 143 64 117 202 109 "
          "64 117 202 109 64 117 202 109 64 117 202 109 64 117 202 109 64 108 128 93 64 102 81 158 64 97 228 216 64 94 "
          "147 64 64 86 27 3 64 79 78 32 64 73 189 199 64 68 0 18 64 61 33 194 64 55 149 3 64 51 59 164 64 47 244 32 "
          "64 42 144 83 64 39 14 211 64 36 95 134 64 33 103 154 64 28 238 98 64 25 10 238 64 20 150 27 64 17 188 214 "
          "64 14 51 36 64 9 229 91 64 7 34 230 64 3 129 215 64 0 47 37 63 250 71 97 63 244 181 23 63 239 159 17 63 235 "
          "3 54 63 228 26 185 63 221 151 75 63 218 17 53 63 212 44 225 63 206 151 236 63 201 76 65 63 196 68 94 63 193 "
          "255 89 63 189 97 16 63 184 249 196 63 180 197 182 63 176 193 94 63 172 233 188 63 169 59 247 63 165 181 110 "
          "63 162 83 180 63 159 20 153 63 155 246 24 63 152 246 75 63 150 19 118 63 147 76 0 63 144 158 103 63 142 9 "
          "74 63 139 139 96 63 137 35 116 63 134 208 105 63 132 145 52 63 130 100 219 63 128 74 117 63 124 130 76 63 "
          "120 144 67 63 116 189 79 63 113 8 4 63 109 111 17 63 105 241 50 63 102 141 60 63 99 66 20 63 96 14 170 63 "
          "92 242 5 63 89 235 50 63 86 249 81 63 84 27 137 63 81 81 17 63 78 153 40 63 75 243 23 63 73 94 48 63 70 217 "
          "208 63 68 101 90 63 66 0 56 63 63 169 218 63 61 97 189 63 59 39 94 63 56 250 67 63 54 217 245 63 52 198 7 "
          "63 50 190 13 63 48 193 162 63 46 208 99 63 44 233 243 63 43 13 249 63 41 60 32 63 39 116 22 63 37 181 140 "
          "63 36 0 53 63 34 83 205 63 32 176 12 63 31 20 176 63 29 129 123 63 27 246 44 63 26 114 139 63 24 246 93 63 "
          "23 129 110 63 22 19 136 63 20 172 121 63 19 76 17 63 17 242 31 63 16 158 120 63 15 80 241 63 14 9 93 63 12 "
          "199 151 63 11 139 117 63 10 84 211 63 9 35 140 63 7 247 125 63 6 208 131 63 5 174 127 63 4 145 79 63 3 120 "
          "216 63 2 100 249 63 1 85 152 63 0 74 150 62 254 135 181 62 252 130 149 62 250 133 153 62 248 144 146 62 246 "
          "163 80 62 244 189 164 62 242 223 99 62 241 8 97 62 239 56 118 62 237 111 120 62 235 173 62 62 233 241 164 "
          "62 232 60 131 62 230 141 184 62 228 229 33 62 227 66 154 62 225 166 1 62 224 15 56 62 222 126 32 62 220 242 "
          "153 62 219 108 136 62 217 235 206 62 216 112 79 62 214 249 242 62 213 136 155 62 212 28 49 62 210 180 155 "
          "62 209 81 193 62 207 243 136 62 206 153 222 62 205 68 170 62 203 243 212 62 202 167 73 62 201 94 242 62 200 "
          "26 191 62 198 218 150 62 197 158 105 62 196 102 37 62 195 49 180 62 194 1 5 62 192 212 9 62 191 170 173 62 "
          "190 132 225 62 189 98 146 62 188 67 181 62 187 40 57 62 186 16 11 62 184 251 32 62 183 233 105 62 182 218 "
          "215 62 181 207 93 62 180 198 237 62 179 193 121 62 178 190 246 62 177 191 85 62 176 194 139 62 175 200 141 "
          "62 174 209 78 62 173 220 195 62 172 234 224 62 171 251 156 62 171 14 234 62 170 36 193 62 169 61 20 62 168 "
          "87 219 62 167 117 12 62 166 148 156 62 165 182 130 62 164 218 183 62 164 1 47 62 163 41 227 62 162 84 202 "
          "62 161 129 217 62 160 177 11 62 159 226 85 62 159 21 176 62 158 75 21 62 157 130 124 62 156 187 219 62 155 "
          "247 47 62 155 52 109 62 154 115 143 62 153 180 142 62 152 247 99 62 152 60 7 62 151 130 116 62 150 202 164 "
          "62 150 20 143 62 149 96 48 62 148 173 128 62 147 252 124 62 147 77 26 62 146 159 84 62 145 243 40 62 145 72 "
          "143 62 144 159 129 62 143 247 252 62 143 81 250 62 142 173 117 62 142 10 103 62 141 104 204 62 140 200 160 "
          "62 140 41 221 62 139 140 125 62 138 240 127 62 138 85 219 62 137 188 143 62 137 36 148 62 136 141 232 62 "
          "135 248 133 62 135 100 103 62 134 209 138 62 134 63 236 62 133 175 134 62 133 32 86 62 132 146 87 62 132 5 "
          "133 62 131 121 223 62 130 239 93 62 130 101 255 62 129 221 192 62 129 86 156 62 128 208 145 62 128 75 154 "
          "62 127 143 102 62 126 137 185 62 125 134 32 62 124 132 151 62 123 133 22 62 122 135 152 62 121 140 26 62 "
          "120 146 143 64 131 54 245 64 131 54 245 64 131 54 245 64 131 54 245 64 131 54 245 64 127 32 0 64 120 14 133 "
          "64 114 255 199 64 111 52 188 64 100 220 244 64 92 150 185 64 85 209 162 64 80 83 73 64 73 10 254 64 66 62 "
          "27 64 61 227 87 64 57 165 130 64 52 60 8 64 47 202 206 64 44 62 156 64 41 151 139 64 35 250 44 64 30 252 "
          "136 64 26 145 93 64 22 174 22 64 19 72 118 64 14 248 92 64 11 10 49 64 7 117 164 64 2 202 197 63 255 151 "
          "167 63 250 44 143 63 242 93 22 63 237 227 95 63 230 228 231 63 224 76 191 63 218 18 97 63 212 45 211 63 206 "
          "152 171 63 203 242 34 63 198 217 40 63 193 255 171 63 189 97 77 63 184 249 236 63 180 197 202 63 176 193 "
          "107 63 172 233 196 63 169 59 246 63 165 181 103 63 162 83 170 63 159 20 143 63 155 246 11 63 152 246 62 63 "
          "150 19 105 63 147 75 241 63 144 158 89 63 142 9 59 63 139 139 81 63 137 35 101 63 134 208 91 63 132 145 39 "
          "63 130 100 206 63 128 74 103 63 124 130 48 63 120 144 41 63 116 189 53 63 113 7 236 63 109 110 248 63 105 "
          "241 27 63 102 141 38 63 99 65 253 63 96 14 149 63 92 241 239 63 89 235 30 63 86 249 60 63 84 27 116 63 81 "
          "80 253 63 78 153 20 63 75 243 4 63 73 94 30 63 70 217 189 63 68 101 70 63 66 0 35 63 63 169 199 63 61 97 "
          "171 63 59 39 74 63 56 250 47 63 54 217 226 63 52 197 244 63 50 189 251 63 48 193 144 63 46 208 81 63 44 233 "
          "225 63 43 13 232 63 41 60 15 63 39 116 4 63 37 181 123 63 36 0 37 63 34 83 188 63 32 175 252 63 31 20 160 "
          "63 29 129 106 63 27 246 27 63 26 114 122 63 24 246 78 63 23 129 96 63 22 19 122 63 20 172 108 63 19 76 2 63 "
          "17 242 19 63 16 158 108 63 15 80 228 63 14 9 80 63 12 199 137 63 11 139 104 63 10 84 197 63 9 35 126 63 7 "
          "247 112 63 6 208 118 63 5 174 114 63 4 145 67 63 3 120 203 63 2 100 238 63 1 85 139 63 0 74 137 62 254 135 "
          "157 62 252 130 126 62 250 133 130 62 248 144 124 62 246 163 58 62 244 189 144 62 242 223 79 62 241 8 76 62 "
          "239 56 98 62 237 111 98 62 235 173 42 62 233 241 143 62 232 60 111 62 230 141 164 62 228 229 12 62 227 66 "
          "133 62 225 165 237 62 224 15 39 62 222 126 15 62 220 242 138 62 219 108 121 62 217 235 192 62 216 112 66 62 "
          "214 249 230 62 213 136 143 62 212 28 35 62 210 180 140 62 209 81 177 62 207 243 122 62 206 153 207 62 205 "
          "68 153 62 203 243 198 62 202 167 58 62 201 94 229 62 200 26 178 62 198 218 140 62 197 158 95 62 196 102 25 "
          "62 195 49 169 62 194 0 250 62 192 211 255 62 191 170 163 62 190 132 215 62 189 98 138 62 188 67 173 62 187 "
          "40 48 62 186 16 2 62 184 251 24 62 183 233 96 62 182 218 206 62 181 207 83 62 180 198 226 62 179 193 111 62 "
          "178 190 236 62 177 191 77 62 176 194 132 62 175 200 135 62 174 209 72 62 173 220 190 62 172 234 219 62 171 "
          "251 150 62 171 14 228 62 170 36 186 62 169 61 13 62 168 87 212 62 167 117 5 62 166 148 151 62 165 182 126 "
          "62 164 218 178 62 164 1 41 62 163 41 221 62 162 84 194 62 161 129 211 62 160 177 5 62 159 226 80 62 159 21 "
          "173 62 158 75 17 62 157 130 118 62 156 187 215 62 155 247 42 62 155 52 104 62 154 115 138 62 153 180 138 62 "
          "152 247 95 62 152 60 3 62 151 130 114 62 150 202 161 62 150 20 140 62 149 96 46 62 148 173 125 62 147 252 "
          "120 62 147 77 21 62 146 159 81 62 145 243 37 62 145 72 139 62 144 159 127 62 143 247 250 62 143 81 247 62 "
          "142 173 114 62 142 10 102 62 141 104 203 62 140 200 158 62 140 41 218 62 139 140 124 62 138 240 125 62 138 "
          "85 218 62 137 188 141 62 137 36 147 62 136 141 229 62 135 248 131 62 135 100 102 62 134 209 137 62 134 63 "
          "235 62 133 175 133 62 133 32 85 62 132 146 87 62 132 5 133 62 131 121 223 62 130 239 93 62 130 101 255 62 "
          "129 221 192 62 129 86 156 62 128 208 145 62 128 75 154 62 127 143 102 62 126 137 185 62 125 134 32 62 124 "
          "132 151 62 123 133 22 62 122 135 152 62 121 140 26 62 120 146 143 64 18 31 131 64 18 31 131 64 18 31 131 64 "
          "18 31 131 64 18 31 131 64 10 46 214 64 2 163 196 63 254 92 54 63 245 203 197 63 239 46 61 63 233 214 213 63 "
          "229 131 122 63 223 179 94 63 220 203 21 63 220 56 183 63 217 237 20 63 215 242 195 63 214 45 235 63 214 27 "
          "90 63 214 4 33 63 213 244 225 63 211 90 81 63 210 53 238 63 207 254 120 63 207 44 115 63 205 156 167 63 204 "
          "121 144 63 203 193 135 63 203 115 180 63 203 155 66 63 202 251 241 63 204 36 218 63 204 138 227 63 202 149 "
          "26 63 201 6 147 63 199 221 180 63 199 45 131 63 195 121 116 63 193 203 86 63 190 161 137 63 189 164 134 63 "
          "185 5 211 63 182 144 251 63 180 91 229 63 178 106 101 63 174 115 246 63 170 169 164 63 167 8 156 63 163 142 "
          "73 63 162 83 6 63 159 20 19 63 155 245 182 63 152 246 15 63 150 19 69 63 147 75 217 63 144 158 74 63 142 9 "
          "56 63 139 139 80 63 137 35 103 63 134 208 95 63 132 145 44 63 130 100 212 63 128 74 110 63 124 130 63 63 "
          "120 144 55 63 116 189 67 63 113 7 248 63 109 111 4 63 105 241 38 63 102 141 48 63 99 66 9 63 96 14 161 63 "
          "92 241 252 63 89 235 41 63 86 249 72 63 84 27 127 63 81 81 8 63 78 153 32 63 75 243 14 63 73 94 41 63 70 "
          "217 200 63 68 101 81 63 66 0 47 63 63 169 211 63 61 97 182 63 59 39 86 63 56 250 59 63 54 217 237 63 52 197 "
          "255 63 50 190 6 63 48 193 154 63 46 208 91 63 44 233 235 63 43 13 242 63 41 60 25 63 39 116 15 63 37 181 "
          "132 63 36 0 46 63 34 83 198 63 32 176 5 63 31 20 170 63 29 129 115 63 27 246 37 63 26 114 132 63 24 246 87 "
          "63 23 129 104 63 22 19 130 63 20 172 115 63 19 76 11 63 17 242 25 63 16 158 114 63 15 80 234 63 14 9 88 63 "
          "12 199 144 63 11 139 111 63 10 84 205 63 9 35 134 63 7 247 119 63 6 208 126 63 5 174 121 63 4 145 75 63 3 "
          "120 212 63 2 100 245 63 1 85 146 63 0 74 145 62 254 135 170 62 252 130 138 62 250 133 142 62 248 144 136 62 "
          "246 163 70 62 244 189 154 62 242 223 89 62 241 8 87 62 239 56 108 62 237 111 109 62 235 173 52 62 233 241 "
          "153 62 232 60 122 62 230 141 173 62 228 229 23 62 227 66 144 62 225 165 248 62 224 15 47 62 222 126 23 62 "
          "220 242 144 62 219 108 127 62 217 235 197 62 216 112 73 62 214 249 235 62 213 136 150 62 212 28 43 62 210 "
          "180 149 62 209 81 186 62 207 243 130 62 206 153 217 62 205 68 163 62 203 243 205 62 202 167 66 62 201 94 "
          "237 62 200 26 184 62 198 218 145 62 197 158 100 62 196 102 30 62 195 49 174 62 194 0 255 62 192 212 4 62 "
          "191 170 168 62 190 132 221 62 189 98 144 62 188 67 178 62 187 40 53 62 186 16 8 62 184 251 29 62 183 233 "
          "101 62 182 218 212 62 181 207 88 62 180 198 231 62 179 193 116 62 178 190 241 62 177 191 82 62 176 194 137 "
          "62 175 200 139 62 174 209 76 62 173 220 192 62 172 234 222 62 171 251 154 62 171 14 232 62 170 36 190 62 "
          "169 61 17 62 168 87 216 62 167 117 9 62 166 148 154 62 165 182 128 62 164 218 181 62 164 1 46 62 163 41 225 "
          "62 162 84 200 62 161 129 216 62 160 177 8 62 159 226 83 62 159 21 174 62 158 75 19 62 157 130 123 62 156 "
          "187 219 62 155 247 47 62 155 52 108 62 154 115 141 62 153 180 140 62 152 247 97 62 152 60 6 62 151 130 115 "
          "62 150 202 162 62 150 20 143 62 149 96 47 62 148 173 128 62 147 252 121 62 147 77 24 62 146 159 83 62 145 "
          "243 38 62 145 72 142 62 144 159 129 62 143 247 252 62 143 81 248 62 142 173 115 62 142 10 102 62 141 104 "
          "204 62 140 200 158 62 140 41 220 62 139 140 125 62 138 240 127 62 138 85 219 62 137 188 142 62 137 36 147 "
          "62 136 141 230 62 135 248 132 62 135 100 103 62 134 209 138 62 134 63 236 62 133 175 134 62 133 32 86 62 "
          "132 146 87 62 132 5 133 62 131 121 223 62 130 239 93 62 130 101 255 62 129 221 192 62 129 86 156 62 128 208 "
          "145 62 128 75 154 62 127 143 102 62 126 137 185 62 125 134 32 62 124 132 151 62 123 133 24 62 122 135 154 "
          "62 121 140 28 62 124 39 250 64 11 134 249 64 11 134 249 64 11 134 249 64 11 134 249 64 11 134 249 64 2 51 "
          "184 63 248 13 99 63 239 40 210 63 232 141 26 63 227 90 233 63 223 63 81 63 219 215 127 63 217 11 117 63 216 "
          "177 80 63 214 134 18 63 214 96 224 63 212 160 19 63 214 44 154 63 214 27 16 63 215 105 231 63 215 67 250 63 "
          "213 226 180 63 212 155 217 63 211 118 225 63 210 165 204 63 210 68 63 63 209 47 4 63 209 194 106 63 209 156 "
          "221 63 209 250 243 63 209 146 34 63 209 177 200 63 211 253 118 63 208 179 52 63 207 104 116 63 204 223 82 "
          "63 202 181 115 63 200 238 89 63 197 149 93 63 194 129 214 63 191 177 207 63 189 39 160 63 184 167 196 63 "
          "182 144 155 63 178 107 139 63 174 116 224 63 170 170 85 63 167 9 22 63 165 180 231 63 162 83 66 63 159 20 "
          "62 63 155 245 209 63 152 246 26 63 150 19 76 63 147 75 218 63 144 158 72 63 142 9 49 63 139 139 72 63 137 "
          "35 95 63 134 208 86 63 132 145 35 63 130 100 202 63 128 74 100 63 124 130 42 63 120 144 34 63 116 189 45 63 "
          "113 7 228 63 109 110 241 63 105 241 19 63 102 141 30 63 99 65 246 63 96 14 142 63 92 241 232 63 89 235 23 "
          "63 86 249 53 63 84 27 109 63 81 80 245 63 78 153 14 63 75 242 254 63 73 94 25 63 70 217 186 63 68 101 66 63 "
          "66 0 31 63 63 169 194 63 61 97 164 63 59 39 70 63 56 250 44 63 54 217 223 63 52 197 243 63 50 189 249 63 48 "
          "193 140 63 46 208 76 63 44 233 221 63 43 13 227 63 41 60 10 63 39 115 255 63 37 181 117 63 36 0 32 63 34 83 "
          "183 63 32 175 247 63 31 20 156 63 29 129 102 63 27 246 24 63 26 114 118 63 24 246 74 63 23 129 91 63 22 19 "
          "117 63 20 172 102 63 19 76 0 63 17 242 15 63 16 158 103 63 15 80 224 63 14 9 76 63 12 199 134 63 11 139 100 "
          "63 10 84 194 63 9 35 122 63 7 247 108 63 6 208 113 63 5 174 110 63 4 145 64 63 3 120 201 63 2 100 234 63 1 "
          "85 136 63 0 74 135 62 254 135 151 62 252 130 119 62 250 133 124 62 248 144 116 62 246 163 52 62 244 189 138 "
          "62 242 223 74 62 241 8 73 62 239 56 93 62 237 111 96 62 235 173 38 62 233 241 140 62 232 60 107 62 230 141 "
          "161 62 228 229 9 62 227 66 130 62 225 165 234 62 224 15 33 62 222 126 9 62 220 242 131 62 219 108 114 62 "
          "217 235 185 62 216 112 59 62 214 249 223 62 213 136 136 62 212 28 31 62 210 180 136 62 209 81 174 62 207 "
          "243 119 62 206 153 204 62 205 68 151 62 203 243 194 62 202 167 55 62 201 94 226 62 200 26 175 62 198 218 "
          "136 62 197 158 92 62 196 102 22 62 195 49 166 62 194 0 247 62 192 211 251 62 191 170 160 62 190 132 212 62 "
          "189 98 136 62 188 67 170 62 187 40 45 62 186 16 0 62 184 251 21 62 183 233 94 62 182 218 203 62 181 207 80 "
          "62 180 198 224 62 179 193 108 62 178 190 234 62 177 191 74 62 176 194 129 62 175 200 132 62 174 209 70 62 "
          "173 220 187 62 172 234 217 62 171 251 148 62 171 14 225 62 170 36 182 62 169 61 10 62 168 87 209 62 167 117 "
          "2 62 166 148 147 62 165 182 123 62 164 218 175 62 164 1 40 62 163 41 220 62 162 84 194 62 161 129 210 62 "
          "160 177 3 62 159 226 78 62 159 21 169 62 158 75 15 62 157 130 117 62 156 187 215 62 155 247 42 62 155 52 "
          "104 62 154 115 138 62 153 180 138 62 152 247 95 62 152 60 2 62 151 130 112 62 150 202 159 62 150 20 139 62 "
          "149 96 43 62 148 173 125 62 147 252 119 62 147 77 21 62 146 159 81 62 145 243 37 62 145 72 139 62 144 159 "
          "127 62 143 247 249 62 143 81 247 62 142 173 112 62 142 10 99 62 141 104 201 62 140 200 156 62 140 41 218 62 "
          "139 140 124 62 138 240 125 62 138 85 218 62 137 188 141 62 137 36 147 62 136 141 229 62 135 248 131 62 135 "
          "100 102 62 134 209 137 62 134 63 235 62 133 175 133 62 133 32 85 62 132 146 87 62 132 5 133 62 131 121 223 "
          "62 130 239 93 62 130 101 255 62 129 221 192 62 129 86 156 62 128 208 145 62 128 75 154 62 127 143 102 62 "
          "126 137 185 62 125 134 32 62 124 132 151 62 123 133 22 62 122 135 152 62 121 140 26 62 120 146 143 64 21 "
          "113 205 64 21 113 205 64 21 113 205 64 21 113 205 64 21 113 205 64 10 48 147 64 4 218 199 63 254 94 245 63 "
          "249 30 136 63 242 34 215 63 236 128 29 63 231 239 35 63 228 25 35 63 224 226 105 63 223 252 247 63 221 122 "
          "21 63 219 63 183 63 220 111 222 63 219 254 65 63 221 4 91 63 220 150 174 63 218 244 119 63 217 114 142 63 "
          "216 46 210 63 215 95 197 63 215 20 35 63 214 14 3 63 213 129 191 63 213 120 129 63 212 167 50 63 213 193 "
          "158 63 214 31 79 63 215 55 208 63 211 250 217 63 209 30 129 63 206 165 23 63 204 144 213 63 200 239 196 63 "
          "197 150 139 63 194 130 197 63 191 178 124 63 189 40 56 63 184 168 57 63 182 144 247 63 178 107 195 63 174 "
          "117 14 63 170 170 121 63 169 59 56 63 165 180 250 63 162 83 82 63 159 20 76 63 155 245 221 63 152 246 36 63 "
          "150 19 84 63 147 75 225 63 144 158 79 63 142 9 56 63 139 139 79 63 137 35 101 63 134 208 92 63 132 145 41 "
          "63 130 100 208 63 128 74 105 63 124 130 54 63 120 144 45 63 116 189 56 63 113 7 237 63 109 110 249 63 105 "
          "241 27 63 102 141 39 63 99 65 254 63 96 14 151 63 92 241 241 63 89 235 32 63 86 249 63 63 84 27 118 63 81 "
          "80 255 63 78 153 22 63 75 243 5 63 73 94 32 63 70 217 191 63 68 101 73 63 66 0 38 63 63 169 203 63 61 97 "
          "173 63 59 39 77 63 56 250 50 63 54 217 229 63 52 197 246 63 50 189 254 63 48 193 147 63 46 208 83 63 44 233 "
          "228 63 43 13 234 63 41 60 18 63 39 116 7 63 37 181 124 63 36 0 39 63 34 83 190 63 32 175 254 63 31 20 163 "
          "63 29 129 108 63 27 246 30 63 26 114 125 63 24 246 80 63 23 129 97 63 22 19 124 63 20 172 110 63 19 76 6 63 "
          "17 242 21 63 16 158 110 63 15 80 230 63 14 9 83 63 12 199 140 63 11 139 106 63 10 84 200 63 9 35 128 63 7 "
          "247 114 63 6 208 119 63 5 174 116 63 4 145 69 63 3 120 206 63 2 100 240 63 1 85 141 63 0 74 139 62 254 135 "
          "160 62 252 130 129 62 250 133 134 62 248 144 128 62 246 163 61 62 244 189 147 62 242 223 81 62 241 8 80 62 "
          "239 56 101 62 237 111 102 62 235 173 44 62 233 241 147 62 232 60 114 62 230 141 168 62 228 229 16 62 227 66 "
          "137 62 225 165 240 62 224 15 40 62 222 126 16 62 220 242 138 62 219 108 121 62 217 235 192 62 216 112 66 62 "
          "214 249 230 62 213 136 144 62 212 28 36 62 210 180 143 62 209 81 180 62 207 243 126 62 206 153 210 62 205 "
          "68 157 62 203 243 200 62 202 167 61 62 201 94 231 62 200 26 178 62 198 218 140 62 197 158 95 62 196 102 26 "
          "62 195 49 170 62 194 0 253 62 192 212 0 62 191 170 165 62 190 132 217 62 189 98 138 62 188 67 173 62 187 40 "
          "48 62 186 16 2 62 184 251 24 62 183 233 97 62 182 218 207 62 181 207 85 62 180 198 229 62 179 193 113 62 "
          "178 190 238 62 177 191 78 62 176 194 132 62 175 200 135 62 174 209 72 62 173 220 190 62 172 234 219 62 171 "
          "251 150 62 171 14 228 62 170 36 186 62 169 61 13 62 168 87 212 62 167 117 5 62 166 148 151 62 165 182 126 "
          "62 164 218 178 62 164 1 43 62 163 41 223 62 162 84 197 62 161 129 213 62 160 177 6 62 159 226 80 62 159 21 "
          "173 62 158 75 18 62 157 130 120 62 156 187 218 62 155 247 45 62 155 52 106 62 154 115 140 62 153 180 138 62 "
          "152 247 95 62 152 60 3 62 151 130 114 62 150 202 161 62 150 20 140 62 149 96 46 62 148 173 125 62 147 252 "
          "120 62 147 77 21 62 146 159 81 62 145 243 37 62 145 72 139 62 144 159 127 62 143 247 250 62 143 81 247 62 "
          "142 173 114 62 142 10 102 62 141 104 203 62 140 200 158 62 140 41 218 62 139 140 124 62 138 240 125 62 138 "
          "85 218 62 137 188 141 62 137 36 147 62 136 141 230 62 135 248 132 62 135 100 103 62 134 209 138 62 134 63 "
          "236 62 133 175 134 62 133 32 86 62 132 146 87 62 132 5 133 62 131 121 223 62 130 239 93 62 130 101 255 62 "
          "129 221 192 62 129 86 156 62 128 208 145 62 128 75 154 62 127 143 102 62 126 137 185 62 125 134 32 62 124 "
          "132 151 62 123 133 22 62 122 135 152 62 121 140 26 62 120 146 143 64 51 100 4 64 51 100 4 64 51 100 4 64 51 "
          "100 4 64 51 100 4 64 42 19 94 64 35 221 155 64 33 91 189 64 29 202 95 64 22 157 179 64 18 44 161 64 14 137 "
          "238 64 10 108 214 64 7 241 165 64 4 227 85 64 3 27 85 64 0 188 53 63 254 209 99 63 252 124 203 63 250 96 97 "
          "63 247 59 15 63 243 106 164 63 240 73 100 63 237 209 129 63 235 250 216 63 233 88 119 63 229 228 20 63 228 "
          "103 39 63 227 131 30 63 225 178 122 63 222 215 104 63 222 41 151 63 222 47 213 63 217 74 77 63 214 160 195 "
          "63 210 105 69 63 208 143 203 63 205 4 223 63 199 161 88 63 196 156 102 63 193 227 56 63 189 41 91 63 186 "
          "233 169 63 182 145 170 63 178 108 53 63 174 117 110 63 172 233 2 63 169 59 119 63 165 181 37 63 162 83 121 "
          "63 159 20 111 63 155 245 251 63 152 246 61 63 150 19 107 63 147 75 248 63 144 158 98 63 142 9 74 63 139 139 "
          "97 63 137 35 117 63 134 208 108 63 132 145 56 63 130 100 223 63 128 74 120 63 124 130 83 63 120 144 73 63 "
          "116 189 84 63 113 8 10 63 109 111 21 63 105 241 55 63 102 141 65 63 99 66 25 63 96 14 178 63 92 242 12 63 "
          "89 235 57 63 86 249 87 63 84 27 143 63 81 81 24 63 78 153 47 63 75 243 30 63 73 94 55 63 70 217 215 63 68 "
          "101 96 63 66 0 62 63 63 169 225 63 61 97 196 63 59 39 100 63 56 250 72 63 54 217 251 63 52 198 12 63 50 190 "
          "18 63 48 193 166 63 46 208 104 63 44 233 247 63 43 13 254 63 41 60 37 63 39 116 27 63 37 181 145 63 36 0 57 "
          "63 34 83 209 63 32 176 16 63 31 20 179 63 29 129 125 63 27 246 47 63 26 114 142 63 24 246 98 63 23 129 115 "
          "63 22 19 141 63 20 172 125 63 19 76 21 63 17 242 36 63 16 158 125 63 15 80 245 63 14 9 97 63 12 199 154 63 "
          "11 139 120 63 10 84 214 63 9 35 143 63 7 247 127 63 6 208 134 63 5 174 129 63 4 145 83 63 3 120 219 63 2 "
          "100 252 63 1 85 154 63 0 74 153 62 254 135 184 62 252 130 152 62 250 133 158 62 248 144 150 62 246 163 84 "
          "62 244 189 170 62 242 223 105 62 241 8 104 62 239 56 125 62 237 111 125 62 235 173 67 62 233 241 167 62 232 "
          "60 134 62 230 141 188 62 228 229 36 62 227 66 156 62 225 166 4 62 224 15 60 62 222 126 35 62 220 242 158 62 "
          "219 108 141 62 217 235 211 62 216 112 85 62 214 249 248 62 213 136 161 62 212 28 54 62 210 180 159 62 209 "
          "81 196 62 207 243 140 62 206 153 225 62 205 68 172 62 203 243 215 62 202 167 76 62 201 94 246 62 200 26 194 "
          "62 198 218 154 62 197 158 109 62 196 102 39 62 195 49 183 62 194 1 8 62 192 212 12 62 191 170 175 62 190 "
          "132 227 62 189 98 149 62 188 67 184 62 187 40 59 62 186 16 14 62 184 251 35 62 183 233 107 62 182 218 217 "
          "62 181 207 95 62 180 198 237 62 179 193 121 62 178 190 247 62 177 191 87 62 176 194 143 62 175 200 144 62 "
          "174 209 81 62 173 220 198 62 172 234 228 62 171 251 158 62 171 14 236 62 170 36 193 62 169 61 20 62 168 87 "
          "219 62 167 117 13 62 166 148 158 62 165 182 133 62 164 218 184 62 164 1 49 62 163 41 229 62 162 84 202 62 "
          "161 129 218 62 160 177 12 62 159 226 87 62 159 21 179 62 158 75 24 62 157 130 126 62 156 187 222 62 155 247 "
          "49 62 155 52 111 62 154 115 144 62 153 180 143 62 152 247 99 62 152 60 8 62 151 130 117 62 150 202 165 62 "
          "150 20 145 62 149 96 49 62 148 173 130 62 147 252 124 62 147 77 26 62 146 159 84 62 145 243 41 62 145 72 "
          "144 62 144 159 131 62 143 247 253 62 143 81 250 62 142 173 117 62 142 10 103 62 141 104 204 62 140 200 160 "
          "62 140 41 221 62 139 140 125 62 138 240 127 62 138 85 219 62 137 188 143 62 137 36 148 62 136 141 232 62 "
          "135 248 133 62 135 100 103 62 134 209 138 62 134 63 236 62 133 175 136 62 133 32 87 62 132 146 89 62 132 5 "
          "136 62 131 121 224 62 130 239 96 62 130 102 1 62 129 221 193 62 129 86 158 62 128 208 146 62 128 75 155 62 "
          "127 143 105 62 126 137 187 62 125 134 33 62 124 132 151 62 123 133 22 62 122 135 152 62 121 140 26 62 120 "
          "146 143 64 84 151 109 64 84 151 109 64 84 151 109 64 84 151 109 64 84 151 109 64 76 158 35 64 71 77 73 64 "
          "67 131 124 64 64 178 8 64 56 145 1 64 51 99 124 64 45 248 57 64 42 137 177 64 37 151 7 64 34 80 39 64 30 "
          "146 192 64 27 97 149 64 24 225 129 64 22 54 182 64 20 44 65 64 18 186 222 64 16 21 85 64 13 13 62 64 10 124 "
          "177 64 9 80 46 64 5 180 91 64 3 112 122 64 0 134 101 63 253 238 94 63 249 101 54 63 243 63 248 63 239 211 "
          "32 63 237 13 132 63 229 224 21 63 225 133 78 63 219 21 83 63 215 110 132 63 209 156 175 63 206 150 131 63 "
          "201 75 50 63 196 67 165 63 191 122 122 63 186 235 167 63 184 249 107 63 180 197 128 63 176 193 53 63 172 "
          "233 158 63 169 59 227 63 165 181 100 63 162 83 172 63 159 20 148 63 155 246 21 63 152 246 75 63 150 19 119 "
          "63 147 76 0 63 144 158 104 63 142 9 76 63 139 139 98 63 137 35 117 63 134 208 107 63 132 145 54 63 130 100 "
          "221 63 128 74 119 63 124 130 81 63 120 144 73 63 116 189 84 63 113 8 10 63 109 111 21 63 105 241 55 63 102 "
          "141 64 63 99 66 23 63 96 14 175 63 92 242 9 63 89 235 54 63 86 249 84 63 84 27 140 63 81 81 21 63 78 153 44 "
          "63 75 243 28 63 73 94 55 63 70 217 215 63 68 101 95 63 66 0 60 63 63 169 222 63 61 97 193 63 59 39 98 63 56 "
          "250 70 63 54 217 250 63 52 198 12 63 50 190 19 63 48 193 166 63 46 208 103 63 44 233 246 63 43 13 251 63 41 "
          "60 35 63 39 116 24 63 37 181 142 63 36 0 56 63 34 83 207 63 32 176 15 63 31 20 179 63 29 129 124 63 27 246 "
          "46 63 26 114 140 63 24 246 95 63 23 129 112 63 22 19 139 63 20 172 125 63 19 76 21 63 17 242 36 63 16 158 "
          "125 63 15 80 245 63 14 9 97 63 12 199 154 63 11 139 120 63 10 84 214 63 9 35 143 63 7 247 127 63 6 208 134 "
          "63 5 174 129 63 4 145 83 63 3 120 219 63 2 100 252 63 1 85 154 63 0 74 153 62 254 135 184 62 252 130 152 62 "
          "250 133 158 62 248 144 150 62 246 163 83 62 244 189 169 62 242 223 104 62 241 8 101 62 239 56 123 62 237 "
          "111 122 62 235 173 66 62 233 241 167 62 232 60 134 62 230 141 188 62 228 229 36 62 227 66 156 62 225 166 4 "
          "62 224 15 60 62 222 126 35 62 220 242 158 62 219 108 139 62 217 235 209 62 216 112 82 62 214 249 245 62 213 "
          "136 159 62 212 28 52 62 210 180 157 62 209 81 196 62 207 243 140 62 206 153 225 62 205 68 172 62 203 243 "
          "215 62 202 167 76 62 201 94 246 62 200 26 194 62 198 218 154 62 197 158 109 62 196 102 39 62 195 49 183 62 "
          "194 1 8 62 192 212 12 62 191 170 175 62 190 132 227 62 189 98 149 62 188 67 184 62 187 40 59 62 186 16 14 "
          "62 184 251 35 62 183 233 107 62 182 218 217 62 181 207 95 62 180 198 237 62 179 193 121 62 178 190 247 62 "
          "177 191 87 62 176 194 143 62 175 200 144 62 174 209 81 62 173 220 198 62 172 234 228 62 171 251 158 62 171 "
          "14 236 62 170 36 193 62 169 61 20 62 168 87 219 62 167 117 13 62 166 148 158 62 165 182 133 62 164 218 184 "
          "62 164 1 49 62 163 41 229 62 162 84 202 62 161 129 217 62 160 177 11 62 159 226 85 62 159 21 176 62 158 75 "
          "22 62 157 130 125 62 156 187 222 62 155 247 49 62 155 52 111 62 154 115 144 62 153 180 143 62 152 247 99 62 "
          "152 60 8 62 151 130 117 62 150 202 165 62 150 20 145 62 149 96 49 62 148 173 130 62 147 252 124 62 147 77 "
          "26 62 146 159 84 62 145 243 40 62 145 72 143 62 144 159 129 62 143 247 252 62 143 81 250 62 142 173 117 62 "
          "142 10 103 62 141 104 204 62 140 200 160 62 140 41 221 62 139 140 125 62 138 240 127 62 138 85 219 62 137 "
          "188 143 62 137 36 148 62 136 141 232 62 135 248 133 62 135 100 103 62 134 209 138 62 134 63 236 62 133 175 "
          "136 62 133 32 87 62 132 146 89 62 132 5 136 62 131 121 224 62 130 239 96 62 130 102 1 62 129 221 193 62 129 "
          "86 158 62 128 208 146 62 128 75 155 62 127 143 108 62 126 137 190 62 125 134 35 62 124 132 154 62 123 133 "
          "25 62 122 135 154 62 121 140 26 62 120 146 143 64 101 57 223 64 101 57 223 64 101 57 223 64 101 57 223 64 "
          "101 57 223 64 95 61 183 64 89 10 199 64 84 159 128 64 81 77 20 64 74 71 79 64 68 169 22 64 62 225 161 64 59 "
          "38 64 64 53 241 206 64 48 151 224 64 45 68 64 64 42 238 73 64 38 147 129 64 36 4 168 64 34 72 244 64 32 82 "
          "57 64 28 238 50 64 25 11 107 64 21 184 107 64 20 32 7 64 15 105 147 64 12 85 184 64 9 172 225 64 6 19 203 "
          "64 2 202 69 63 255 151 14 63 250 44 101 63 242 93 92 63 237 227 173 63 230 229 54 63 224 77 16 63 218 18 "
          "178 63 212 46 26 63 209 80 15 63 203 242 93 63 198 217 90 63 193 255 216 63 189 97 114 63 184 250 13 63 180 "
          "197 231 63 176 193 134 63 172 233 221 63 169 60 13 63 165 181 124 63 162 83 191 63 159 20 163 63 155 246 32 "
          "63 152 246 81 63 150 19 124 63 147 76 2 63 144 158 105 63 142 9 76 63 139 139 98 63 137 35 117 63 134 208 "
          "107 63 132 145 54 63 130 100 220 63 128 74 118 63 124 130 78 63 120 144 69 63 116 189 81 63 113 8 7 63 109 "
          "111 20 63 105 241 55 63 102 141 64 63 99 66 23 63 96 14 175 63 92 242 9 63 89 235 54 63 86 249 84 63 84 27 "
          "140 63 81 81 21 63 78 153 44 63 75 243 27 63 73 94 53 63 70 217 212 63 68 101 93 63 66 0 59 63 63 169 222 "
          "63 61 97 193 63 59 39 98 63 56 250 70 63 54 217 250 63 52 198 12 63 50 190 19 63 48 193 166 63 46 208 103 "
          "63 44 233 246 63 43 13 251 63 41 60 35 63 39 116 24 63 37 181 142 63 36 0 56 63 34 83 207 63 32 176 15 63 "
          "31 20 179 63 29 129 124 63 27 246 46 63 26 114 140 63 24 246 95 63 23 129 113 63 22 19 138 63 20 172 123 63 "
          "19 76 18 63 17 242 34 63 16 158 123 63 15 80 243 63 14 9 95 63 12 199 153 63 11 139 119 63 10 84 213 63 9 "
          "35 143 63 7 247 127 63 6 208 132 63 5 174 128 63 4 145 81 63 3 120 217 63 2 100 252 63 1 85 153 63 0 74 153 "
          "62 254 135 184 62 252 130 152 62 250 133 158 62 248 144 150 62 246 163 83 62 244 189 169 62 242 223 104 62 "
          "241 8 101 62 239 56 123 62 237 111 122 62 235 173 66 62 233 241 167 62 232 60 134 62 230 141 186 62 228 229 "
          "34 62 227 66 154 62 225 166 1 62 224 15 56 62 222 126 32 62 220 242 153 62 219 108 137 62 217 235 206 62 "
          "216 112 82 62 214 249 245 62 213 136 159 62 212 28 52 62 210 180 157 62 209 81 196 62 207 243 139 62 206 "
          "153 224 62 205 68 169 62 203 243 212 62 202 167 74 62 201 94 244 62 200 26 192 62 198 218 154 62 197 158 "
          "109 62 196 102 39 62 195 49 183 62 194 1 8 62 192 212 12 62 191 170 175 62 190 132 227 62 189 98 149 62 188 "
          "67 184 62 187 40 59 62 186 16 14 62 184 251 35 62 183 233 107 62 182 218 217 62 181 207 95 62 180 198 237 "
          "62 179 193 121 62 178 190 246 62 177 191 85 62 176 194 139 62 175 200 142 62 174 209 80 62 173 220 198 62 "
          "172 234 228 62 171 251 158 62 171 14 236 62 170 36 193 62 169 61 20 62 168 87 219 62 167 117 13 62 166 148 "
          "158 62 165 182 133 62 164 218 184 62 164 1 49 62 163 41 229 62 162 84 202 62 161 129 217 62 160 177 11 62 "
          "159 226 85 62 159 21 176 62 158 75 22 62 157 130 125 62 156 187 222 62 155 247 49 62 155 52 111 62 154 115 "
          "144 62 153 180 143 62 152 247 99 62 152 60 8 62 151 130 117 62 150 202 165 62 150 20 145 62 149 96 49 62 "
          "148 173 130 62 147 252 124 62 147 77 26 62 146 159 84 62 145 243 40 62 145 72 143 62 144 159 129 62 143 247 "
          "252 62 143 81 250 62 142 173 117 62 142 10 103 62 141 104 204 62 140 200 160 62 140 41 221 62 139 140 125 "
          "62 138 240 127 62 138 85 219 62 137 188 143 62 137 36 148 62 136 141 232 62 135 248 133 62 135 100 103 62 "
          "134 209 138 62 134 63 236 62 133 175 136 62 133 32 87 62 132 146 89 62 132 5 136 62 131 121 224 62 130 239 "
          "96 62 130 102 1 62 129 221 193 62 129 86 158 62 128 208 146 62 128 75 155 62 127 143 108 62 126 137 190 62 "
          "125 134 35 62 124 132 154 62 123 133 25 62 122 135 154 62 121 140 26 62 120 146 143 64 117 202 182 64 117 "
          "202 182 64 117 202 182 64 117 202 182 64 117 202 182 64 108 128 213 64 102 82 51 64 99 202 54 64 96 60 25 "
          "64 87 148 80 64 80 162 137 64 74 243 125 64 69 28 49 64 63 60 95 64 57 164 96 64 53 74 142 64 50 5 88 64 45 "
          "170 108 64 42 56 37 64 39 163 160 64 36 199 147 64 32 85 7 64 28 133 196 64 24 19 82 64 21 98 243 64 16 167 "
          "61 64 13 158 198 64 9 173 161 64 7 117 81 64 2 202 144 63 255 151 109 63 250 44 143 63 242 93 74 63 237 227 "
          "152 63 230 229 31 63 224 76 248 63 218 18 152 63 212 46 5 63 209 79 249 63 203 242 75 63 198 217 76 63 193 "
          "255 203 63 189 97 105 63 184 250 4 63 180 197 224 63 176 193 128 63 172 233 213 63 169 60 8 63 165 181 120 "
          "63 162 83 187 63 159 20 160 63 155 246 27 63 152 246 78 63 150 19 119 63 147 76 0 63 144 158 102 63 142 9 "
          "73 63 139 139 94 63 137 35 116 63 134 208 105 63 132 145 52 63 130 100 219 63 128 74 117 63 124 130 76 63 "
          "120 144 67 63 116 189 77 63 113 8 2 63 109 111 14 63 105 241 48 63 102 141 59 63 99 66 17 63 96 14 168 63 "
          "92 242 2 63 89 235 48 63 86 249 78 63 84 27 135 63 81 81 15 63 78 153 39 63 75 243 22 63 73 94 49 63 70 217 "
          "208 63 68 101 89 63 66 0 54 63 63 169 217 63 61 97 186 63 59 39 92 63 56 250 65 63 54 217 244 63 52 198 7 "
          "63 50 190 13 63 48 193 162 63 46 208 99 63 44 233 243 63 43 13 249 63 41 60 31 63 39 116 20 63 37 181 137 "
          "63 36 0 51 63 34 83 202 63 32 176 10 63 31 20 175 63 29 129 120 63 27 246 42 63 26 114 136 63 24 246 91 63 "
          "23 129 108 63 22 19 135 63 20 172 121 63 19 76 17 63 17 242 31 63 16 158 120 63 15 80 241 63 14 9 93 63 12 "
          "199 150 63 11 139 116 63 10 84 210 63 9 35 138 63 7 247 123 63 6 208 130 63 5 174 126 63 4 145 79 63 3 120 "
          "216 63 2 100 248 63 1 85 151 63 0 74 148 62 254 135 177 62 252 130 146 62 250 133 149 62 248 144 142 62 246 "
          "163 78 62 244 189 162 62 242 223 99 62 241 8 97 62 239 56 117 62 237 111 118 62 235 173 60 62 233 241 161 "
          "62 232 60 128 62 230 141 182 62 228 229 28 62 227 66 150 62 225 165 254 62 224 15 54 62 222 126 29 62 220 "
          "242 151 62 219 108 134 62 217 235 204 62 216 112 79 62 214 249 242 62 213 136 155 62 212 28 49 62 210 180 "
          "155 62 209 81 193 62 207 243 137 62 206 153 220 62 205 68 167 62 203 243 208 62 202 167 71 62 201 94 240 62 "
          "200 26 189 62 198 218 150 62 197 158 105 62 196 102 37 62 195 49 180 62 194 1 5 62 192 212 9 62 191 170 173 "
          "62 190 132 225 62 189 98 146 62 188 67 181 62 187 40 57 62 186 16 11 62 184 251 32 62 183 233 105 62 182 "
          "218 213 62 181 207 91 62 180 198 235 62 179 193 119 62 178 190 244 62 177 191 84 62 176 194 139 62 175 200 "
          "141 62 174 209 78 62 173 220 195 62 172 234 224 62 171 251 156 62 171 14 234 62 170 36 193 62 169 61 20 62 "
          "168 87 219 62 167 117 12 62 166 148 156 62 165 182 130 62 164 218 182 62 164 1 46 62 163 41 226 62 162 84 "
          "200 62 161 129 216 62 160 177 10 62 159 226 84 62 159 21 176 62 158 75 21 62 157 130 124 62 156 187 219 62 "
          "155 247 47 62 155 52 109 62 154 115 143 62 153 180 142 62 152 247 99 62 152 60 7 62 151 130 116 62 150 202 "
          "164 62 150 20 143 62 149 96 48 62 148 173 128 62 147 252 124 62 147 77 26 62 146 159 84 62 145 243 40 62 "
          "145 72 143 62 144 159 129 62 143 247 252 62 143 81 250 62 142 173 117 62 142 10 103 62 141 104 204 62 140 "
          "200 160 62 140 41 221 62 139 140 125 62 138 240 127 62 138 85 219 62 137 188 143 62 137 36 148 62 136 141 "
          "232 62 135 248 133 62 135 100 103 62 134 209 138 62 134 63 236 62 133 175 134 62 133 32 86 62 132 146 87 62 "
          "132 5 133 62 131 121 223 62 130 239 93 62 130 101 255 62 129 221 192 62 129 86 156 62 128 208 145 62 128 75 "
          "154 62 127 143 102 62 126 137 185 62 125 134 32 62 124 132 151 62 123 133 22 62 122 135 152 62 121 140 26 "
          "62 120 146 143 64 131 54 13 64 131 54 13 64 131 54 13 64 131 54 13 64 131 54 13 64 124 119 229 64 117 215 "
          "181 64 113 25 231 64 109 139 138 64 100 220 67 64 92 150 86 64 85 209 125 64 80 83 90 64 73 11 90 64 67 89 "
          "224 64 63 5 12 64 58 201 119 64 53 97 111 64 50 33 84 64 46 173 180 64 44 44 146 64 38 142 30 64 33 151 106 "
          "64 29 58 160 64 25 108 95 64 20 177 19 64 16 99 183 64 12 122 84 64 8 236 133 64 4 52 137 64 1 66 9 63 250 "
          "46 180 63 245 83 121 63 237 228 207 63 230 230 16 63 224 77 165 63 218 19 9 63 214 248 78 63 209 80 67 63 "
          "203 242 124 63 198 217 102 63 193 255 220 63 189 97 113 63 184 250 6 63 180 197 218 63 176 193 120 63 172 "
          "233 204 63 169 59 253 63 165 181 109 63 162 83 174 63 159 20 146 63 155 246 14 63 152 246 64 63 150 19 106 "
          "63 147 75 242 63 144 158 89 63 142 9 59 63 139 139 82 63 137 35 103 63 134 208 93 63 132 145 41 63 130 100 "
          "208 63 128 74 105 63 124 130 54 63 120 144 45 63 116 189 56 63 113 7 237 63 109 110 249 63 105 241 27 63 "
          "102 141 38 63 99 65 253 63 96 14 149 63 92 241 239 63 89 235 30 63 86 249 60 63 84 27 116 63 81 80 253 63 "
          "78 153 21 63 75 243 4 63 73 94 31 63 70 217 191 63 68 101 72 63 66 0 37 63 63 169 200 63 61 97 171 63 59 39 "
          "76 63 56 250 49 63 54 217 228 63 52 197 246 63 50 189 254 63 48 193 147 63 46 208 83 63 44 233 228 63 43 13 "
          "234 63 41 60 16 63 39 116 5 63 37 181 123 63 36 0 37 63 34 83 188 63 32 175 252 63 31 20 160 63 29 129 106 "
          "63 27 246 27 63 26 114 122 63 24 246 78 63 23 129 96 63 22 19 122 63 20 172 108 63 19 76 2 63 17 242 19 63 "
          "16 158 108 63 15 80 228 63 14 9 80 63 12 199 138 63 11 139 105 63 10 84 199 63 9 35 128 63 7 247 113 63 6 "
          "208 119 63 5 174 114 63 4 145 67 63 3 120 205 63 2 100 238 63 1 85 141 63 0 74 139 62 254 135 160 62 252 "
          "130 126 62 250 133 132 62 248 144 124 62 246 163 59 62 244 189 145 62 242 223 81 62 241 8 80 62 239 56 101 "
          "62 237 111 102 62 235 173 44 62 233 241 147 62 232 60 114 62 230 141 168 62 228 229 16 62 227 66 137 62 225 "
          "165 240 62 224 15 40 62 222 126 16 62 220 242 138 62 219 108 121 62 217 235 192 62 216 112 66 62 214 249 "
          "230 62 213 136 144 62 212 28 36 62 210 180 143 62 209 81 180 62 207 243 126 62 206 153 210 62 205 68 157 62 "
          "203 243 200 62 202 167 61 62 201 94 231 62 200 26 178 62 198 218 140 62 197 158 95 62 196 102 25 62 195 49 "
          "169 62 194 0 250 62 192 211 255 62 191 170 163 62 190 132 215 62 189 98 138 62 188 67 173 62 187 40 48 62 "
          "186 16 2 62 184 251 24 62 183 233 96 62 182 218 206 62 181 207 83 62 180 198 226 62 179 193 111 62 178 190 "
          "236 62 177 191 77 62 176 194 132 62 175 200 135 62 174 209 72 62 173 220 190 62 172 234 219 62 171 251 150 "
          "62 171 14 228 62 170 36 186 62 169 61 13 62 168 87 212 62 167 117 5 62 166 148 151 62 165 182 126 62 164 "
          "218 178 62 164 1 43 62 163 41 223 62 162 84 197 62 161 129 213 62 160 177 6 62 159 226 80 62 159 21 173 62 "
          "158 75 18 62 157 130 120 62 156 187 218 62 155 247 45 62 155 52 106 62 154 115 140 62 153 180 138 62 152 "
          "247 95 62 152 60 3 62 151 130 114 62 150 202 161 62 150 20 140 62 149 96 46 62 148 173 125 62 147 252 120 "
          "62 147 77 21 62 146 159 81 62 145 243 37 62 145 72 139 62 144 159 127 62 143 247 250 62 143 81 247 62 142 "
          "173 114 62 142 10 102 62 141 104 203 62 140 200 158 62 140 41 218 62 139 140 124 62 138 240 125 62 138 85 "
          "218 62 137 188 141 62 137 36 147 62 136 141 229 62 135 248 131 62 135 100 102 62 134 209 137 62 134 63 235 "
          "62 133 175 133 62 133 32 85 62 132 146 87 62 132 5 133 62 131 121 223 62 130 239 93 62 130 101 255 62 129 "
          "221 192 62 129 86 156 62 128 208 145 62 128 75 154 62 127 143 102 62 126 137 185 62 125 134 32 62 124 132 "
          "151 62 123 133 22 62 122 135 152 62 121 140 26 62 120 146 143 64 31 110 178 64 31 110 178 64 31 110 178 64 "
          "31 110 178 64 31 110 178 64 26 38 112 64 20 97 190 64 18 39 84 64 14 219 66 64 10 200 77 64 7 141 97 64 4 "
          "226 105 64 2 168 239 63 255 141 95 63 252 119 141 63 248 15 4 63 245 211 208 63 243 228 21 63 242 36 117 63 "
          "241 255 183 63 240 133 19 63 236 197 53 63 233 166 241 63 232 116 14 63 230 143 79 63 227 222 85 63 227 25 "
          "179 63 225 137 137 63 224 138 217 63 222 160 220 63 222 214 46 63 222 40 240 63 222 47 210 63 217 74 111 63 "
          "214 161 13 63 212 105 168 63 208 144 112 63 205 5 128 63 201 199 200 63 196 156 251 63 193 227 205 63 191 "
          "120 116 63 186 234 30 63 182 146 9 63 178 108 127 63 176 192 173 63 172 233 59 63 169 59 164 63 165 181 72 "
          "63 162 83 151 63 159 20 136 63 155 246 16 63 152 246 78 63 150 19 123 63 147 76 6 63 144 158 111 63 142 9 "
          "85 63 139 139 107 63 137 35 128 63 134 208 118 63 132 145 65 63 130 100 233 63 128 74 130 63 124 130 102 63 "
          "120 144 92 63 116 189 103 63 113 8 27 63 109 111 38 63 105 241 72 63 102 141 82 63 99 66 40 63 96 14 191 63 "
          "92 242 25 63 89 235 72 63 86 249 102 63 84 27 158 63 81 81 39 63 78 153 61 63 75 243 44 63 73 94 69 63 70 "
          "217 228 63 68 101 110 63 66 0 76 63 63 169 238 63 61 97 209 63 59 39 113 63 56 250 85 63 54 218 8 63 52 198 "
          "25 63 50 190 32 63 48 193 180 63 46 208 117 63 44 234 5 63 43 14 10 63 41 60 48 63 39 116 37 63 37 181 154 "
          "63 36 0 68 63 34 83 220 63 32 176 26 63 31 20 190 63 29 129 135 63 27 246 57 63 26 114 152 63 24 246 106 63 "
          "23 129 125 63 22 19 151 63 20 172 136 63 19 76 31 63 17 242 46 63 16 158 135 63 15 80 255 63 14 9 108 63 12 "
          "199 165 63 11 139 131 63 10 84 224 63 9 35 151 63 7 247 137 63 6 208 144 63 5 174 140 63 4 145 92 63 3 120 "
          "229 63 2 101 6 63 1 85 164 63 0 74 161 62 254 135 204 62 252 130 172 62 250 133 175 62 248 144 168 62 246 "
          "163 102 62 244 189 186 62 242 223 121 62 241 8 118 62 239 56 138 62 237 111 138 62 235 173 80 62 233 241 "
          "180 62 232 60 148 62 230 141 202 62 228 229 50 62 227 66 170 62 225 166 17 62 224 15 73 62 222 126 49 62 "
          "220 242 171 62 219 108 151 62 217 235 221 62 216 112 97 62 214 250 2 62 213 136 171 62 212 28 62 62 210 180 "
          "168 62 209 81 204 62 207 243 149 62 206 153 235 62 205 68 180 62 203 243 224 62 202 167 84 62 201 94 255 62 "
          "200 26 203 62 198 218 162 62 197 158 117 62 196 102 48 62 195 49 191 62 194 1 16 62 192 212 20 62 191 170 "
          "184 62 190 132 236 62 189 98 158 62 188 67 192 62 187 40 65 62 186 16 19 62 184 251 40 62 183 233 113 62 "
          "182 218 223 62 181 207 101 62 180 198 245 62 179 193 129 62 178 190 253 62 177 191 93 62 176 194 147 62 175 "
          "200 149 62 174 209 87 62 173 220 204 62 172 234 232 62 171 251 164 62 171 14 240 62 170 36 198 62 169 61 25 "
          "62 168 87 224 62 167 117 17 62 166 148 163 62 165 182 139 62 164 218 190 62 164 1 54 62 163 41 233 62 162 "
          "84 207 62 161 129 222 62 160 177 15 62 159 226 89 62 159 21 181 62 158 75 26 62 157 130 128 62 156 187 224 "
          "62 155 247 51 62 155 52 112 62 154 115 147 62 153 180 145 62 152 247 101 62 152 60 10 62 151 130 120 62 150 "
          "202 167 62 150 20 147 62 149 96 51 62 148 173 132 62 147 252 126 62 147 77 27 62 146 159 87 62 145 243 42 "
          "62 145 72 144 62 144 159 131 62 143 247 254 62 143 81 252 62 142 173 119 62 142 10 105 62 141 104 207 62 "
          "140 200 162 62 140 41 223 62 139 140 128 62 138 240 128 62 138 85 221 62 137 188 144 62 137 36 148 62 136 "
          "141 233 62 135 248 134 62 135 100 104 62 134 209 140 62 134 63 238 62 133 175 137 62 133 32 87 62 132 146 "
          "89 62 132 5 136 62 131 121 224 62 130 239 96 62 130 102 1 62 129 221 193 62 129 86 158 62 128 208 146 62 "
          "128 75 155 62 127 143 108 62 126 137 190 62 125 134 35 62 124 132 154 62 123 133 27 62 122 135 157 62 121 "
          "140 29 62 124 39 250 64 18 33 17 64 18 33 17 64 18 33 17 64 18 33 17 64 18 33 17 64 15 129 33 64 11 129 53 "
          "64 8 174 207 64 6 137 41 64 3 99 50 64 0 228 179 63 253 172 11 63 250 70 21 63 247 92 90 63 244 230 30 63 "
          "242 187 139 63 240 222 35 63 240 193 213 63 239 47 175 63 239 51 158 63 239 48 225 63 236 196 250 63 234 "
          "243 67 63 233 199 225 63 231 229 45 63 230 150 64 63 229 227 78 63 228 103 170 63 229 7 49 63 227 71 211 63 "
          "226 31 202 63 225 168 111 63 226 4 134 63 223 40 0 63 218 169 184 63 214 134 40 63 212 253 141 63 207 61 48 "
          "63 204 23 42 63 198 220 212 63 196 66 223 63 191 121 226 63 186 235 60 63 182 146 215 63 180 197 102 63 176 "
          "193 32 63 172 233 146 63 169 59 221 63 165 181 100 63 162 83 172 63 159 20 148 63 155 246 21 63 152 246 75 "
          "63 150 19 119 63 147 76 0 63 144 158 104 63 142 9 76 63 139 139 98 63 137 35 117 63 134 208 107 63 132 145 "
          "54 63 130 100 220 63 128 74 118 63 124 130 78 63 120 144 69 63 116 189 80 63 113 8 5 63 109 111 16 63 105 "
          "241 50 63 102 141 62 63 99 66 22 63 96 14 174 63 92 242 9 63 89 235 54 63 86 249 84 63 84 27 140 63 81 81 "
          "21 63 78 153 44 63 75 243 27 63 73 94 53 63 70 217 212 63 68 101 93 63 66 0 59 63 63 169 222 63 61 97 193 "
          "63 59 39 97 63 56 250 69 63 54 217 248 63 52 198 9 63 50 190 16 63 48 193 164 63 46 208 101 63 44 233 246 "
          "63 43 13 251 63 41 60 35 63 39 116 24 63 37 181 142 63 36 0 55 63 34 83 206 63 32 176 13 63 31 20 176 63 29 "
          "129 123 63 27 246 45 63 26 114 140 63 24 246 95 63 23 129 113 63 22 19 138 63 20 172 123 63 19 76 18 63 17 "
          "242 34 63 16 158 123 63 15 80 243 63 14 9 95 63 12 199 153 63 11 139 118 63 10 84 212 63 9 35 140 63 7 247 "
          "125 63 6 208 132 63 5 174 127 63 4 145 81 63 3 120 217 63 2 100 251 63 1 85 152 63 0 74 150 62 254 135 182 "
          "62 252 130 151 62 250 133 156 62 248 144 150 62 246 163 83 62 244 189 169 62 242 223 104 62 241 8 101 62 "
          "239 56 123 62 237 111 122 62 235 173 66 62 233 241 167 62 232 60 134 62 230 141 186 62 228 229 34 62 227 66 "
          "154 62 225 166 1 62 224 15 56 62 222 126 32 62 220 242 153 62 219 108 137 62 217 235 206 62 216 112 82 62 "
          "214 249 245 62 213 136 159 62 212 28 52 62 210 180 157 62 209 81 196 62 207 243 139 62 206 153 224 62 205 "
          "68 169 62 203 243 212 62 202 167 73 62 201 94 242 62 200 26 191 62 198 218 150 62 197 158 107 62 196 102 37 "
          "62 195 49 181 62 194 1 8 62 192 212 12 62 191 170 175 62 190 132 227 62 189 98 149 62 188 67 184 62 187 40 "
          "59 62 186 16 14 62 184 251 35 62 183 233 107 62 182 218 217 62 181 207 95 62 180 198 237 62 179 193 121 62 "
          "178 190 246 62 177 191 85 62 176 194 139 62 175 200 142 62 174 209 80 62 173 220 198 62 172 234 228 62 171 "
          "251 158 62 171 14 236 62 170 36 193 62 169 61 20 62 168 87 219 62 167 117 13 62 166 148 158 62 165 182 133 "
          "62 164 218 184 62 164 1 49 62 163 41 229 62 162 84 202 62 161 129 217 62 160 177 11 62 159 226 85 62 159 21 "
          "176 62 158 75 22 62 157 130 125 62 156 187 222 62 155 247 49 62 155 52 111 62 154 115 144 62 153 180 143 62 "
          "152 247 99 62 152 60 7 62 151 130 116 62 150 202 164 62 150 20 143 62 149 96 48 62 148 173 128 62 147 252 "
          "124 62 147 77 26 62 146 159 84 62 145 243 40 62 145 72 143 62 144 159 129 62 143 247 252 62 143 81 250 62 "
          "142 173 117 62 142 10 103 62 141 104 204 62 140 200 160 62 140 41 221 62 139 140 125 62 138 240 127 62 138 "
          "85 219 62 137 188 143 62 137 36 148 62 136 141 232 62 135 248 133 62 135 100 103 62 134 209 138 62 134 63 "
          "236 62 133 175 136 62 133 32 87 62 132 146 89 62 132 5 136 62 131 121 224 62 130 239 96 62 130 102 1 62 129 "
          "221 193 62 129 86 158 62 128 208 146 62 128 75 155 62 127 143 108 62 126 137 190 62 125 134 35 62 124 132 "
          "154 62 123 133 25 62 122 135 154 62 121 140 26 62 120 146 143 64 24 198 132 64 24 198 132 64 24 198 132 64 "
          "24 198 132 64 24 198 132 64 18 43 100 64 13 185 129 64 10 149 75 64 8 50 254 64 4 221 166 64 2 57 65 64 0 "
          "11 144 63 252 125 122 63 249 104 91 63 246 204 242 63 244 130 36 63 242 135 209 63 242 83 129 63 242 36 94 "
          "63 242 0 203 63 241 218 127 63 239 102 248 63 237 153 29 63 236 119 232 63 235 251 112 63 234 195 180 63 "
          "232 192 238 63 232 219 16 63 232 41 92 63 230 134 81 63 229 145 31 63 229 90 101 63 228 11 189 63 223 42 25 "
          "63 220 212 13 63 216 188 173 63 212 254 195 63 209 154 232 63 204 23 253 63 201 74 86 63 196 67 73 63 191 "
          "122 53 63 186 235 119 63 184 249 79 63 180 197 123 63 176 193 48 63 172 233 154 63 169 59 224 63 165 181 99 "
          "63 162 83 168 63 159 20 145 63 155 246 15 63 152 246 68 63 150 19 112 63 147 75 248 63 144 158 97 63 142 9 "
          "69 63 139 139 89 63 137 35 110 63 134 208 99 63 132 145 47 63 130 100 214 63 128 74 112 63 124 130 64 63 "
          "120 144 55 63 116 189 67 63 113 7 249 63 109 111 5 63 105 241 40 63 102 141 51 63 99 66 9 63 96 14 161 63 "
          "92 241 252 63 89 235 41 63 86 249 72 63 84 27 127 63 81 81 8 63 78 153 32 63 75 243 14 63 73 94 41 63 70 "
          "217 200 63 68 101 81 63 66 0 47 63 63 169 211 63 61 97 182 63 59 39 86 63 56 250 59 63 54 217 237 63 52 197 "
          "255 63 50 190 6 63 48 193 154 63 46 208 91 63 44 233 235 63 43 13 242 63 41 60 25 63 39 116 15 63 37 181 "
          "132 63 36 0 46 63 34 83 198 63 32 176 5 63 31 20 170 63 29 129 115 63 27 246 37 63 26 114 132 63 24 246 87 "
          "63 23 129 104 63 22 19 130 63 20 172 115 63 19 76 11 63 17 242 25 63 16 158 114 63 15 80 234 63 14 9 88 63 "
          "12 199 144 63 11 139 111 63 10 84 205 63 9 35 134 63 7 247 119 63 6 208 126 63 5 174 121 63 4 145 75 63 3 "
          "120 212 63 2 100 245 63 1 85 146 63 0 74 145 62 254 135 170 62 252 130 138 62 250 133 142 62 248 144 136 62 "
          "246 163 70 62 244 189 156 62 242 223 92 62 241 8 90 62 239 56 112 62 237 111 112 62 235 173 55 62 233 241 "
          "157 62 232 60 123 62 230 141 176 62 228 229 24 62 227 66 144 62 225 165 248 62 224 15 49 62 222 126 25 62 "
          "220 242 148 62 219 108 130 62 217 235 199 62 216 112 74 62 214 249 235 62 213 136 150 62 212 28 43 62 210 "
          "180 149 62 209 81 186 62 207 243 130 62 206 153 217 62 205 68 163 62 203 243 205 62 202 167 66 62 201 94 "
          "237 62 200 26 184 62 198 218 145 62 197 158 100 62 196 102 30 62 195 49 174 62 194 0 255 62 192 212 4 62 "
          "191 170 168 62 190 132 221 62 189 98 144 62 188 67 178 62 187 40 53 62 186 16 8 62 184 251 29 62 183 233 "
          "101 62 182 218 212 62 181 207 88 62 180 198 231 62 179 193 116 62 178 190 241 62 177 191 82 62 176 194 137 "
          "62 175 200 139 62 174 209 76 62 173 220 192 62 172 234 222 62 171 251 154 62 171 14 232 62 170 36 190 62 "
          "169 61 17 62 168 87 216 62 167 117 9 62 166 148 154 62 165 182 128 62 164 218 181 62 164 1 46 62 163 41 225 "
          "62 162 84 200 62 161 129 216 62 160 177 8 62 159 226 83 62 159 21 174 62 158 75 19 62 157 130 123 62 156 "
          "187 219 62 155 247 47 62 155 52 108 62 154 115 141 62 153 180 140 62 152 247 97 62 152 60 6 62 151 130 115 "
          "62 150 202 162 62 150 20 143 62 149 96 47 62 148 173 128 62 147 252 121 62 147 77 24 62 146 159 83 62 145 "
          "243 38 62 145 72 142 62 144 159 129 62 143 247 252 62 143 81 248 62 142 173 115 62 142 10 102 62 141 104 "
          "204 62 140 200 158 62 140 41 220 62 139 140 125 62 138 240 127 62 138 85 219 62 137 188 142 62 137 36 147 "
          "62 136 141 230 62 135 248 132 62 135 100 103 62 134 209 138 62 134 63 236 62 133 175 134 62 133 32 86 62 "
          "132 146 87 62 132 5 133 62 131 121 223 62 130 239 93 62 130 101 255 62 129 221 192 62 129 86 156 62 128 208 "
          "145 62 128 75 154 62 127 143 102 62 126 137 185 62 125 134 32 62 124 132 151 62 123 133 22 62 122 135 152 "
          "62 121 140 26 62 120 146 143 64 54 183 136 64 54 183 136 64 54 183 136 64 54 183 136 64 54 183 136 64 47 "
          "100 235 64 42 131 47 64 39 6 128 64 34 200 188 64 29 250 186 64 24 212 34 64 21 204 5 64 18 42 133 64 16 33 "
          "121 64 13 108 3 64 11 23 52 64 9 9 19 64 7 60 158 64 5 159 213 64 5 9 234 64 4 40 89 64 2 59 227 64 0 183 "
          "109 63 255 45 188 63 253 186 11 63 249 217 103 63 246 165 118 63 245 215 243 63 244 26 24 63 241 55 89 63 "
          "237 0 237 63 235 102 58 63 234 160 246 63 227 134 218 63 223 29 106 63 219 20 149 63 215 110 104 63 209 156 "
          "173 63 206 150 156 63 201 75 102 63 196 67 240 63 191 122 187 63 189 96 206 63 184 249 156 63 180 197 168 "
          "63 176 193 84 63 172 233 182 63 169 59 244 63 165 181 110 63 162 83 178 63 159 20 151 63 155 246 21 63 152 "
          "246 74 63 150 19 117 63 147 75 252 63 144 158 100 63 142 9 73 63 139 139 93 63 137 35 114 63 134 208 103 63 "
          "132 145 51 63 130 100 218 63 128 74 115 63 124 130 71 63 120 144 62 63 116 189 73 63 113 7 255 63 109 111 "
          "10 63 105 241 45 63 102 141 55 63 99 66 15 63 96 14 167 63 92 242 2 63 89 235 48 63 86 249 78 63 84 27 135 "
          "63 81 81 15 63 78 153 38 63 75 243 21 63 73 94 47 63 70 217 207 63 68 101 88 63 66 0 53 63 63 169 217 63 61 "
          "97 186 63 59 39 91 63 56 250 63 63 54 217 242 63 52 198 3 63 50 190 10 63 48 193 160 63 46 208 96 63 44 233 "
          "240 63 43 13 247 63 41 60 30 63 39 116 19 63 37 181 137 63 36 0 51 63 34 83 202 63 32 176 10 63 31 20 175 "
          "63 29 129 120 63 27 246 42 63 26 114 136 63 24 246 91 63 23 129 108 63 22 19 134 63 20 172 119 63 19 76 15 "
          "63 17 242 30 63 16 158 118 63 15 80 238 63 14 9 91 63 12 199 148 63 11 139 115 63 10 84 209 63 9 35 138 63 "
          "7 247 123 63 6 208 128 63 5 174 125 63 4 145 77 63 3 120 214 63 2 100 248 63 1 85 150 63 0 74 148 62 254 "
          "135 177 62 252 130 146 62 250 133 149 62 248 144 142 62 246 163 76 62 244 189 161 62 242 223 96 62 241 8 94 "
          "62 239 56 114 62 237 111 117 62 235 173 59 62 233 241 161 62 232 60 128 62 230 141 182 62 228 229 28 62 227 "
          "66 150 62 225 165 254 62 224 15 54 62 222 126 29 62 220 242 151 62 219 108 134 62 217 235 204 62 216 112 79 "
          "62 214 249 242 62 213 136 154 62 212 28 48 62 210 180 153 62 209 81 189 62 207 243 133 62 206 153 220 62 "
          "205 68 166 62 203 243 208 62 202 167 70 62 201 94 239 62 200 26 187 62 198 218 149 62 197 158 102 62 196 "
          "102 34 62 195 49 177 62 194 1 2 62 192 212 8 62 191 170 171 62 190 132 224 62 189 98 146 62 188 67 181 62 "
          "187 40 57 62 186 16 11 62 184 251 32 62 183 233 105 62 182 218 213 62 181 207 91 62 180 198 235 62 179 193 "
          "118 62 178 190 243 62 177 191 82 62 176 194 137 62 175 200 140 62 174 209 78 62 173 220 195 62 172 234 224 "
          "62 171 251 156 62 171 14 233 62 170 36 190 62 169 61 17 62 168 87 217 62 167 117 10 62 166 148 155 62 165 "
          "182 130 62 164 218 182 62 164 1 46 62 163 41 226 62 162 84 200 62 161 129 216 62 160 177 10 62 159 226 84 "
          "62 159 21 176 62 158 75 21 62 157 130 124 62 156 187 219 62 155 247 47 62 155 52 108 62 154 115 141 62 153 "
          "180 140 62 152 247 97 62 152 60 6 62 151 130 115 62 150 202 162 62 150 20 143 62 149 96 47 62 148 173 128 "
          "62 147 252 121 62 147 77 24 62 146 159 83 62 145 243 38 62 145 72 142 62 144 159 129 62 143 247 252 62 143 "
          "81 248 62 142 173 115 62 142 10 102 62 141 104 204 62 140 200 158 62 140 41 220 62 139 140 125 62 138 240 "
          "127 62 138 85 219 62 137 188 142 62 137 36 147 62 136 141 230 62 135 248 132 62 135 100 103 62 134 209 138 "
          "62 134 63 236 62 133 175 134 62 133 32 86 62 132 146 87 62 132 5 133 62 131 121 223 62 130 239 93 62 130 "
          "101 255 62 129 221 192 62 129 86 156 62 128 208 145 62 128 75 154 62 127 143 102 62 126 137 185 62 125 134 "
          "32 62 124 132 151 62 123 133 22 62 122 135 152 62 121 140 26 62 120 146 143 64 87 233 168 64 87 233 168 64 "
          "87 233 168 64 87 233 168 64 87 233 168 64 79 70 226 64 73 133 11 64 69 106 139 64 66 91 248 64 59 133 141 "
          "64 54 12 190 64 49 146 162 64 45 220 198 64 40 168 216 64 37 42 9 64 33 60 36 64 30 220 85 64 27 122 174 64 "
          "24 209 97 64 23 179 50 64 22 90 5 64 18 212 167 64 15 212 208 64 14 73 199 64 12 74 112 64 9 189 61 64 6 "
          "134 226 64 4 201 37 64 2 79 183 63 253 242 13 63 250 69 213 63 244 180 107 63 239 159 79 63 235 3 142 63 "
          "228 27 38 63 224 75 173 63 218 17 213 63 212 45 108 63 206 152 99 63 201 76 166 63 198 217 29 63 193 255 "
          "166 63 189 97 78 63 184 249 244 63 180 197 216 63 176 193 121 63 172 233 209 63 169 60 4 63 165 181 117 63 "
          "162 83 183 63 159 20 156 63 155 246 24 63 152 246 74 63 150 19 116 63 147 75 252 63 144 158 98 63 142 9 70 "
          "63 139 139 91 63 137 35 112 63 134 208 100 63 132 145 48 63 130 100 215 63 128 74 113 63 124 130 67 63 120 "
          "144 58 63 116 189 70 63 113 7 252 63 109 111 9 63 105 241 45 63 102 141 55 63 99 66 14 63 96 14 165 63 92 "
          "241 255 63 89 235 45 63 86 249 75 63 84 27 132 63 81 81 12 63 78 153 36 63 75 243 20 63 73 94 46 63 70 217 "
          "207 63 68 101 87 63 66 0 52 63 63 169 214 63 61 97 184 63 59 39 90 63 56 250 62 63 54 217 242 63 52 198 3 "
          "63 50 190 9 63 48 193 157 63 46 208 94 63 44 233 238 63 43 13 244 63 41 60 27 63 39 116 16 63 37 181 135 63 "
          "36 0 49 63 34 83 201 63 32 176 8 63 31 20 172 63 29 129 118 63 27 246 39 63 26 114 134 63 24 246 89 63 23 "
          "129 106 63 22 19 133 63 20 172 118 63 19 76 15 63 17 242 30 63 16 158 118 63 15 80 238 63 14 9 91 63 12 199 "
          "148 63 11 139 114 63 10 84 208 63 9 35 137 63 7 247 121 63 6 208 128 63 5 174 124 63 4 145 77 63 3 120 214 "
          "63 2 100 247 63 1 85 148 63 0 74 146 62 254 135 174 62 252 130 141 62 250 133 146 62 248 144 139 62 246 163 "
          "73 62 244 189 159 62 242 223 94 62 241 8 94 62 239 56 114 62 237 111 114 62 235 173 56 62 233 241 157 62 "
          "232 60 123 62 230 141 178 62 228 229 26 62 227 66 146 62 225 165 250 62 224 15 49 62 222 126 26 62 220 242 "
          "148 62 219 108 130 62 217 235 201 62 216 112 76 62 214 249 238 62 213 136 153 62 212 28 46 62 210 180 152 "
          "62 209 81 189 62 207 243 133 62 206 153 220 62 205 68 166 62 203 243 208 62 202 167 70 62 201 94 239 62 200 "
          "26 187 62 198 218 149 62 197 158 102 62 196 102 34 62 195 49 177 62 194 1 2 62 192 212 6 62 191 170 170 62 "
          "190 132 221 62 189 98 144 62 188 67 178 62 187 40 53 62 186 16 8 62 184 251 29 62 183 233 103 62 182 218 "
          "212 62 181 207 91 62 180 198 235 62 179 193 118 62 178 190 243 62 177 191 82 62 176 194 137 62 175 200 140 "
          "62 174 209 78 62 173 220 195 62 172 234 224 62 171 251 156 62 171 14 233 62 170 36 190 62 169 61 17 62 168 "
          "87 217 62 167 117 10 62 166 148 155 62 165 182 130 62 164 218 182 62 164 1 46 62 163 41 226 62 162 84 200 "
          "62 161 129 216 62 160 177 10 62 159 226 84 62 159 21 176 62 158 75 21 62 157 130 124 62 156 187 219 62 155 "
          "247 47 62 155 52 108 62 154 115 141 62 153 180 140 62 152 247 97 62 152 60 6 62 151 130 115 62 150 202 162 "
          "62 150 20 143 62 149 96 47 62 148 173 128 62 147 252 121 62 147 77 24 62 146 159 83 62 145 243 38 62 145 72 "
          "142 62 144 159 129 62 143 247 252 62 143 81 248 62 142 173 115 62 142 10 102 62 141 104 204 62 140 200 158 "
          "62 140 41 220 62 139 140 125 62 138 240 127 62 138 85 219 62 137 188 142 62 137 36 147 62 136 141 230 62 "
          "135 248 132 62 135 100 103 62 134 209 138 62 134 63 236 62 133 175 134 62 133 32 86 62 132 146 87 62 132 5 "
          "133 62 131 121 223 62 130 239 93 62 130 101 255 62 129 221 192 62 129 86 156 62 128 208 145 62 128 75 154 "
          "62 127 143 102 62 126 137 185 62 125 134 32 62 124 132 151 62 123 133 22 62 122 135 152 62 121 140 26 62 "
          "120 146 143 64 104 139 31 64 104 139 31 64 104 139 31 64 104 139 31 64 104 139 31 64 95 62 177 64 89 11 190 "
          "64 86 133 39 64 82 246 34 64 75 193 44 64 68 169 233 64 64 22 219 64 60 65 189 64 53 242 130 64 49 147 222 "
          "64 46 60 131 64 42 239 4 64 39 140 140 64 37 4 80 64 34 73 178 64 33 103 137 64 28 238 250 64 26 44 157 64 "
          "22 224 51 64 20 32 227 64 16 166 164 64 13 158 112 64 9 173 151 64 7 117 148 64 2 202 210 63 255 151 252 63 "
          "250 45 38 63 245 82 158 63 237 228 37 63 230 229 148 63 224 77 85 63 218 18 224 63 214 248 45 63 209 80 46 "
          "63 203 242 116 63 198 217 105 63 193 255 226 63 189 97 123 63 184 250 17 63 180 197 231 63 176 193 134 63 "
          "172 233 219 63 169 60 11 63 165 181 123 63 162 83 188 63 159 20 160 63 155 246 27 63 152 246 78 63 150 19 "
          "119 63 147 76 0 63 144 158 102 63 142 9 73 63 139 139 94 63 137 35 116 63 134 208 105 63 132 145 52 63 130 "
          "100 219 63 128 74 117 63 124 130 76 63 120 144 67 63 116 189 77 63 113 8 2 63 109 111 14 63 105 241 48 63 "
          "102 141 59 63 99 66 17 63 96 14 168 63 92 242 2 63 89 235 48 63 86 249 78 63 84 27 135 63 81 81 15 63 78 "
          "153 39 63 75 243 22 63 73 94 49 63 70 217 208 63 68 101 89 63 66 0 54 63 63 169 217 63 61 97 186 63 59 39 "
          "92 63 56 250 65 63 54 217 244 63 52 198 7 63 50 190 13 63 48 193 162 63 46 208 99 63 44 233 243 63 43 13 "
          "249 63 41 60 31 63 39 116 20 63 37 181 137 63 36 0 51 63 34 83 202 63 32 176 10 63 31 20 175 63 29 129 120 "
          "63 27 246 42 63 26 114 136 63 24 246 91 63 23 129 108 63 22 19 135 63 20 172 121 63 19 76 17 63 17 242 31 "
          "63 16 158 120 63 15 80 241 63 14 9 93 63 12 199 150 63 11 139 116 63 10 84 210 63 9 35 138 63 7 247 123 63 "
          "6 208 130 63 5 174 126 63 4 145 79 63 3 120 216 63 2 100 248 63 1 85 151 63 0 74 148 62 254 135 177 62 252 "
          "130 146 62 250 133 149 62 248 144 142 62 246 163 78 62 244 189 162 62 242 223 99 62 241 8 97 62 239 56 117 "
          "62 237 111 118 62 235 173 60 62 233 241 161 62 232 60 128 62 230 141 182 62 228 229 28 62 227 66 150 62 225 "
          "165 254 62 224 15 54 62 222 126 29 62 220 242 151 62 219 108 134 62 217 235 204 62 216 112 79 62 214 249 "
          "242 62 213 136 155 62 212 28 49 62 210 180 155 62 209 81 193 62 207 243 137 62 206 153 220 62 205 68 167 62 "
          "203 243 208 62 202 167 71 62 201 94 240 62 200 26 189 62 198 218 150 62 197 158 105 62 196 102 37 62 195 49 "
          "180 62 194 1 5 62 192 212 9 62 191 170 173 62 190 132 225 62 189 98 146 62 188 67 181 62 187 40 57 62 186 "
          "16 11 62 184 251 32 62 183 233 105 62 182 218 213 62 181 207 91 62 180 198 235 62 179 193 119 62 178 190 "
          "244 62 177 191 84 62 176 194 139 62 175 200 141 62 174 209 78 62 173 220 195 62 172 234 224 62 171 251 156 "
          "62 171 14 234 62 170 36 193 62 169 61 20 62 168 87 219 62 167 117 12 62 166 148 156 62 165 182 130 62 164 "
          "218 182 62 164 1 46 62 163 41 226 62 162 84 200 62 161 129 216 62 160 177 10 62 159 226 84 62 159 21 176 62 "
          "158 75 21 62 157 130 124 62 156 187 219 62 155 247 47 62 155 52 109 62 154 115 143 62 153 180 142 62 152 "
          "247 99 62 152 60 7 62 151 130 116 62 150 202 164 62 150 20 143 62 149 96 48 62 148 173 128 62 147 252 124 "
          "62 147 77 26 62 146 159 84 62 145 243 40 62 145 72 143 62 144 159 129 62 143 247 252 62 143 81 250 62 142 "
          "173 117 62 142 10 103 62 141 104 204 62 140 200 160 62 140 41 221 62 139 140 125 62 138 240 127 62 138 85 "
          "219 62 137 188 143 62 137 36 148 62 136 141 232 62 135 248 133 62 135 100 103 62 134 209 138 62 134 63 236 "
          "62 133 175 134 62 133 32 86 62 132 146 87 62 132 5 133 62 131 121 223 62 130 239 93 62 130 101 255 62 129 "
          "221 192 62 129 86 156 62 128 208 145 62 128 75 154 62 127 143 102 62 126 137 185 62 125 134 32 62 124 132 "
          "151 62 123 133 22 62 122 135 152 62 121 140 26 62 120 146 143 64 117 202 12 64 117 202 12 64 117 202 12 64 "
          "117 202 12 64 117 202 12 64 108 128 81 64 102 81 197 64 97 229 37 64 96 59 201 64 87 148 45 64 80 162 136 "
          "64 74 243 151 64 70 55 36 64 63 60 202 64 57 165 0 64 54 83 169 64 51 21 39 64 46 185 155 64 43 77 87 64 40 "
          "193 216 64 39 33 67 64 34 187 229 64 29 188 37 64 26 145 22 64 24 7 30 64 19 73 29 64 14 249 49 64 11 11 57 "
          "64 8 235 252 64 4 52 36 64 1 65 191 63 250 46 98 63 245 83 102 63 237 228 196 63 230 230 13 63 224 77 170 "
          "63 218 19 20 63 214 248 91 63 209 80 81 63 203 242 138 63 198 217 115 63 193 255 235 63 189 97 129 63 184 "
          "250 21 63 180 197 234 63 176 193 136 63 172 233 221 63 169 60 12 63 165 181 123 63 162 83 188 63 159 20 160 "
          "63 155 246 26 63 152 246 75 63 150 19 118 63 147 75 254 63 144 158 101 63 142 9 73 63 139 139 93 63 137 35 "
          "114 63 134 208 103 63 132 145 51 63 130 100 218 63 128 74 115 63 124 130 71 63 120 144 62 63 116 189 74 63 "
          "113 8 0 63 109 111 12 63 105 241 48 63 102 141 59 63 99 66 17 63 96 14 168 63 92 242 2 63 89 235 48 63 86 "
          "249 78 63 84 27 135 63 81 81 15 63 78 153 38 63 75 243 21 63 73 94 47 63 70 217 207 63 68 101 88 63 66 0 53 "
          "63 63 169 217 63 61 97 186 63 59 39 91 63 56 250 63 63 54 217 242 63 52 198 3 63 50 190 10 63 48 193 160 63 "
          "46 208 96 63 44 233 240 63 43 13 247 63 41 60 30 63 39 116 19 63 37 181 137 63 36 0 51 63 34 83 202 63 32 "
          "176 10 63 31 20 175 63 29 129 120 63 27 246 42 63 26 114 136 63 24 246 91 63 23 129 108 63 22 19 134 63 20 "
          "172 119 63 19 76 15 63 17 242 30 63 16 158 118 63 15 80 238 63 14 9 91 63 12 199 148 63 11 139 115 63 10 84 "
          "209 63 9 35 138 63 7 247 123 63 6 208 128 63 5 174 125 63 4 145 77 63 3 120 214 63 2 100 248 63 1 85 150 63 "
          "0 74 148 62 254 135 177 62 252 130 146 62 250 133 149 62 248 144 142 62 246 163 76 62 244 189 161 62 242 "
          "223 96 62 241 8 94 62 239 56 114 62 237 111 117 62 235 173 59 62 233 241 161 62 232 60 128 62 230 141 182 "
          "62 228 229 28 62 227 66 150 62 225 165 254 62 224 15 54 62 222 126 29 62 220 242 151 62 219 108 134 62 217 "
          "235 204 62 216 112 79 62 214 249 242 62 213 136 154 62 212 28 48 62 210 180 153 62 209 81 189 62 207 243 "
          "133 62 206 153 220 62 205 68 166 62 203 243 208 62 202 167 70 62 201 94 239 62 200 26 187 62 198 218 149 62 "
          "197 158 102 62 196 102 34 62 195 49 177 62 194 1 2 62 192 212 8 62 191 170 171 62 190 132 224 62 189 98 146 "
          "62 188 67 181 62 187 40 57 62 186 16 11 62 184 251 32 62 183 233 105 62 182 218 213 62 181 207 91 62 180 "
          "198 235 62 179 193 118 62 178 190 243 62 177 191 82 62 176 194 137 62 175 200 140 62 174 209 78 62 173 220 "
          "195 62 172 234 224 62 171 251 156 62 171 14 233 62 170 36 190 62 169 61 17 62 168 87 217 62 167 117 10 62 "
          "166 148 155 62 165 182 130 62 164 218 182 62 164 1 46 62 163 41 226 62 162 84 200 62 161 129 216 62 160 177 "
          "10 62 159 226 84 62 159 21 176 62 158 75 21 62 157 130 124 62 156 187 219 62 155 247 47 62 155 52 109 62 "
          "154 115 143 62 153 180 142 62 152 247 99 62 152 60 7 62 151 130 116 62 150 202 164 62 150 20 143 62 149 96 "
          "48 62 148 173 128 62 147 252 124 62 147 77 26 62 146 159 84 62 145 243 40 62 145 72 143 62 144 159 129 62 "
          "143 247 252 62 143 81 250 62 142 173 117 62 142 10 103 62 141 104 204 62 140 200 160 62 140 41 221 62 139 "
          "140 125 62 138 240 127 62 138 85 219 62 137 188 143 62 137 36 148 62 136 141 232 62 135 248 133 62 135 100 "
          "103 62 134 209 138 62 134 63 236 62 133 175 134 62 133 32 86 62 132 146 87 62 132 5 133 62 131 121 223 62 "
          "130 239 93 62 130 101 255 62 129 221 192 62 129 86 156 62 128 208 145 62 128 75 154 62 127 143 102 62 126 "
          "137 185 62 125 134 32 62 124 132 151 62 123 133 22 62 122 135 152 62 121 140 26 62 120 146 143 64 129 141 "
          "41 64 129 141 41 64 129 141 41 64 129 141 41 64 129 141 41 64 124 118 161 64 117 214 161 64 113 24 245 64 "
          "109 138 178 64 99 98 192 64 92 150 22 64 85 209 117 64 81 121 77 64 74 45 165 64 68 122 31 64 63 5 245 64 "
          "59 241 66 64 55 182 15 64 51 86 16 64 47 236 241 64 45 129 175 64 39 231 121 64 34 247 171 64 30 164 11 64 "
          "26 227 145 64 22 42 139 64 17 225 156 64 13 254 180 64 10 125 99 64 5 183 116 64 2 214 142 63 253 61 98 63 "
          "245 84 165 63 237 229 199 63 230 230 217 63 227 64 254 63 220 241 71 63 214 248 180 63 209 80 146 63 203 "
          "242 183 63 198 217 139 63 193 255 251 63 189 97 137 63 184 250 23 63 180 197 229 63 176 193 129 63 172 233 "
          "213 63 169 60 4 63 165 181 113 63 162 83 177 63 159 20 148 63 155 246 15 63 152 246 64 63 150 19 107 63 147 "
          "75 244 63 144 158 91 63 142 9 63 63 139 139 84 63 137 35 105 63 134 208 93 63 132 145 41 63 130 100 208 63 "
          "128 74 105 63 124 130 54 63 120 144 45 63 116 189 56 63 113 7 237 63 109 110 249 63 105 241 27 63 102 141 "
          "39 63 99 65 254 63 96 14 151 63 92 241 241 63 89 235 32 63 86 249 63 63 84 27 118 63 81 80 255 63 78 153 22 "
          "63 75 243 5 63 73 94 32 63 70 217 191 63 68 101 73 63 66 0 38 63 63 169 203 63 61 97 173 63 59 39 77 63 56 "
          "250 50 63 54 217 229 63 52 197 246 63 50 189 254 63 48 193 147 63 46 208 83 63 44 233 228 63 43 13 234 63 "
          "41 60 18 63 39 116 7 63 37 181 124 63 36 0 39 63 34 83 190 63 32 175 254 63 31 20 163 63 29 129 108 63 27 "
          "246 30 63 26 114 125 63 24 246 80 63 23 129 97 63 22 19 123 63 20 172 109 63 19 76 2 63 17 242 19 63 16 158 "
          "108 63 15 80 228 63 14 9 80 63 12 199 138 63 11 139 105 63 10 84 199 63 9 35 128 63 7 247 114 63 6 208 119 "
          "63 5 174 116 63 4 145 69 63 3 120 206 63 2 100 240 63 1 85 141 63 0 74 139 62 254 135 160 62 252 130 126 62 "
          "250 133 132 62 248 144 124 62 246 163 59 62 244 189 145 62 242 223 81 62 241 8 80 62 239 56 101 62 237 111 "
          "102 62 235 173 44 62 233 241 147 62 232 60 114 62 230 141 168 62 228 229 16 62 227 66 137 62 225 165 240 62 "
          "224 15 40 62 222 126 16 62 220 242 138 62 219 108 121 62 217 235 192 62 216 112 66 62 214 249 230 62 213 "
          "136 144 62 212 28 36 62 210 180 143 62 209 81 180 62 207 243 126 62 206 153 210 62 205 68 157 62 203 243 "
          "200 62 202 167 61 62 201 94 231 62 200 26 178 62 198 218 140 62 197 158 95 62 196 102 26 62 195 49 170 62 "
          "194 0 253 62 192 212 0 62 191 170 165 62 190 132 217 62 189 98 138 62 188 67 173 62 187 40 48 62 186 16 2 "
          "62 184 251 24 62 183 233 97 62 182 218 207 62 181 207 85 62 180 198 229 62 179 193 113 62 178 190 238 62 "
          "177 191 78 62 176 194 132 62 175 200 135 62 174 209 72 62 173 220 190 62 172 234 219 62 171 251 150 62 171 "
          "14 228 62 170 36 186 62 169 61 13 62 168 87 212 62 167 117 5 62 166 148 151 62 165 182 126 62 164 218 178 "
          "62 164 1 43 62 163 41 223 62 162 84 197 62 161 129 213 62 160 177 6 62 159 226 80 62 159 21 173 62 158 75 "
          "18 62 157 130 120 62 156 187 218 62 155 247 45 62 155 52 106 62 154 115 140 62 153 180 138 62 152 247 95 62 "
          "152 60 3 62 151 130 114 62 150 202 161 62 150 20 140 62 149 96 46 62 148 173 125 62 147 252 120 62 147 77 "
          "21 62 146 159 81 62 145 243 37 62 145 72 139 62 144 159 127 62 143 247 250 62 143 81 247 62 142 173 114 62 "
          "142 10 102 62 141 104 203 62 140 200 158 62 140 41 218 62 139 140 124 62 138 240 125 62 138 85 218 62 137 "
          "188 141 62 137 36 147 62 136 141 230 62 135 248 132 62 135 100 103 62 134 209 138 62 134 63 236 62 133 175 "
          "134 62 133 32 86 62 132 146 87 62 132 5 133 62 131 121 223 62 130 239 93 62 130 101 255 62 129 221 192 62 "
          "129 86 156 62 128 208 145 62 128 75 154 62 127 143 102 62 126 137 185 62 125 134 32 62 124 132 151 62 123 "
          "133 22 62 122 135 152 62 121 140 26 62 120 146 143 64 44 189 143 64 44 189 143 64 44 189 143 64 44 189 143 "
          "64 44 189 143 64 39 105 82 64 35 219 214 64 31 118 121 64 29 202 182 64 24 17 128 64 20 213 86 64 16 245 "
          "151 64 13 192 95 64 11 4 36 64 8 176 111 64 6 167 246 64 4 228 122 64 3 82 185 64 1 237 154 64 1 103 165 64 "
          "0 129 231 63 253 41 16 63 250 16 251 63 249 39 193 63 247 134 109 63 243 149 50 63 241 208 86 63 240 193 "
          "200 63 240 126 208 63 237 123 99 63 235 16 23 63 233 78 65 63 232 84 6 63 227 133 67 63 223 28 28 63 219 19 "
          "143 63 215 109 176 63 209 156 29 63 206 150 43 63 201 75 29 63 196 67 206 63 191 122 166 63 189 96 199 63 "
          "184 249 161 63 180 197 186 63 176 193 106 63 172 233 206 63 169 60 14 63 165 181 140 63 162 83 208 63 159 "
          "20 181 63 155 246 53 63 152 246 104 63 150 19 146 63 147 76 25 63 144 158 128 63 142 9 99 63 139 139 120 63 "
          "137 35 140 63 134 208 128 63 132 145 75 63 130 100 242 63 128 74 140 63 124 130 123 63 120 144 114 63 116 "
          "189 124 63 113 8 48 63 109 111 59 63 105 241 92 63 102 141 102 63 99 66 60 63 96 14 211 63 92 242 45 63 89 "
          "235 90 63 86 249 119 63 84 27 175 63 81 81 54 63 78 153 78 63 75 243 61 63 73 94 88 63 70 217 246 63 68 101 "
          "126 63 66 0 90 63 63 169 253 63 61 97 223 63 59 39 127 63 56 250 98 63 54 218 21 63 52 198 38 63 50 190 44 "
          "63 48 193 193 63 46 208 129 63 44 234 18 63 43 14 23 63 41 60 62 63 39 116 52 63 37 181 168 63 36 0 83 63 "
          "34 83 234 63 32 176 40 63 31 20 205 63 29 129 150 63 27 246 70 63 26 114 166 63 24 246 119 63 23 129 136 63 "
          "22 19 162 63 20 172 148 63 19 76 42 63 17 242 57 63 16 158 146 63 15 81 9 63 14 9 118 63 12 199 175 63 11 "
          "139 140 63 10 84 234 63 9 35 162 63 7 247 146 63 6 208 153 63 5 174 149 63 4 145 103 63 3 120 239 63 2 101 "
          "16 63 1 85 173 63 0 74 171 62 254 135 222 62 252 130 187 62 250 133 191 62 248 144 183 62 246 163 116 62 "
          "244 189 200 62 242 223 136 62 241 8 133 62 239 56 154 62 237 111 153 62 235 173 97 62 233 241 198 62 232 60 "
          "164 62 230 141 216 62 228 229 63 62 227 66 182 62 225 166 30 62 224 15 84 62 222 126 60 62 220 242 180 62 "
          "219 108 163 62 217 235 233 62 216 112 107 62 214 250 14 62 213 136 184 62 212 28 75 62 210 180 180 62 209 "
          "81 216 62 207 243 160 62 206 153 245 62 205 68 191 62 203 243 233 62 202 167 92 62 201 95 7 62 200 26 211 "
          "62 198 218 170 62 197 158 126 62 196 102 56 62 195 49 199 62 194 1 26 62 192 212 28 62 191 170 191 62 190 "
          "132 241 62 189 98 164 62 188 67 198 62 187 40 73 62 186 16 27 62 184 251 49 62 183 233 121 62 182 218 230 "
          "62 181 207 107 62 180 198 250 62 179 193 134 62 178 191 3 62 177 191 98 62 176 194 153 62 175 200 154 62 "
          "174 209 91 62 173 220 208 62 172 234 237 62 171 251 168 62 171 14 246 62 170 36 203 62 169 61 30 62 168 87 "
          "229 62 167 117 20 62 166 148 166 62 165 182 141 62 164 218 192 62 164 1 57 62 163 41 237 62 162 84 211 62 "
          "161 129 227 62 160 177 20 62 159 226 94 62 159 21 186 62 158 75 31 62 157 130 133 62 156 187 228 62 155 247 "
          "56 62 155 52 117 62 154 115 151 62 153 180 149 62 152 247 107 62 152 60 14 62 151 130 123 62 150 202 170 62 "
          "150 20 149 62 149 96 54 62 148 173 135 62 147 252 127 62 147 77 30 62 146 159 89 62 145 243 44 62 145 72 "
          "146 62 144 159 133 62 143 248 1 62 143 81 254 62 142 173 120 62 142 10 107 62 141 104 208 62 140 200 163 62 "
          "140 41 225 62 139 140 129 62 138 240 130 62 138 85 223 62 137 188 145 62 137 36 151 62 136 141 234 62 135 "
          "248 135 62 135 100 105 62 134 209 140 62 134 63 238 62 133 175 137 62 133 32 87 62 132 146 89 62 132 5 136 "
          "62 131 121 224 62 130 239 96 62 130 102 1 62 129 221 193 62 129 86 158 62 128 208 146 62 128 75 155 62 127 "
          "143 108 62 126 137 190 62 125 134 35 62 124 132 154 62 123 133 27 62 122 135 157 62 121 140 29 62 124 39 "
          "250 64 38 19 195 64 38 19 195 64 38 19 195 64 38 19 195 64 38 19 195 64 31 108 139 64 27 7 138 64 23 218 "
          "252 64 21 121 146 64 16 178 60 64 14 46 37 64 10 239 1 64 8 53 38 64 6 235 87 64 4 226 202 64 3 27 116 64 1 "
          "144 246 64 0 249 54 63 255 114 163 63 254 148 186 63 254 45 122 63 250 81 247 63 248 160 235 63 247 173 166 "
          "63 246 7 45 63 243 148 168 63 241 208 34 63 240 193 241 63 240 127 95 63 237 124 1 63 235 16 202 63 233 79 "
          "15 63 232 84 246 63 227 134 31 63 223 28 228 63 219 20 70 63 215 110 84 63 209 156 165 63 206 150 160 63 "
          "201 75 116 63 196 68 10 63 191 122 214 63 189 96 236 63 184 249 186 63 180 197 197 63 176 193 111 63 172 "
          "233 208 63 169 60 11 63 165 181 132 63 162 83 199 63 159 20 173 63 155 246 41 63 152 246 93 63 150 19 135 "
          "63 147 76 15 63 144 158 118 63 142 9 89 63 139 139 110 63 137 35 130 63 134 208 119 63 132 145 65 63 130 "
          "100 233 63 128 74 130 63 124 130 102 63 120 144 92 63 116 189 103 63 113 8 27 63 109 111 38 63 105 241 72 "
          "63 102 141 83 63 99 66 41 63 96 14 194 63 92 242 27 63 89 235 73 63 86 249 103 63 84 27 158 63 81 81 39 63 "
          "78 153 61 63 75 243 44 63 73 94 69 63 70 217 228 63 68 101 110 63 66 0 76 63 63 169 238 63 61 97 209 63 59 "
          "39 113 63 56 250 85 63 54 218 8 63 52 198 25 63 50 190 32 63 48 193 180 63 46 208 117 63 44 234 5 63 43 14 "
          "11 63 41 60 50 63 39 116 38 63 37 181 157 63 36 0 69 63 34 83 220 63 32 176 27 63 31 20 190 63 29 129 136 "
          "63 27 246 58 63 26 114 154 63 24 246 109 63 23 129 126 63 22 19 152 63 20 172 136 63 19 76 31 63 17 242 46 "
          "63 16 158 135 63 15 80 255 63 14 9 108 63 12 199 165 63 11 139 131 63 10 84 224 63 9 35 151 63 7 247 137 63 "
          "6 208 144 63 5 174 140 63 4 145 92 63 3 120 229 63 2 101 6 63 1 85 164 63 0 74 161 62 254 135 204 62 252 "
          "130 172 62 250 133 175 62 248 144 168 62 246 163 102 62 244 189 186 62 242 223 121 62 241 8 118 62 239 56 "
          "138 62 237 111 138 62 235 173 80 62 233 241 180 62 232 60 148 62 230 141 202 62 228 229 50 62 227 66 170 62 "
          "225 166 17 62 224 15 73 62 222 126 49 62 220 242 171 62 219 108 151 62 217 235 221 62 216 112 97 62 214 250 "
          "2 62 213 136 171 62 212 28 62 62 210 180 168 62 209 81 204 62 207 243 149 62 206 153 235 62 205 68 180 62 "
          "203 243 224 62 202 167 84 62 201 94 255 62 200 26 203 62 198 218 162 62 197 158 117 62 196 102 48 62 195 49 "
          "191 62 194 1 16 62 192 212 20 62 191 170 184 62 190 132 236 62 189 98 158 62 188 67 192 62 187 40 65 62 186 "
          "16 19 62 184 251 40 62 183 233 113 62 182 218 223 62 181 207 101 62 180 198 245 62 179 193 129 62 178 190 "
          "253 62 177 191 93 62 176 194 147 62 175 200 149 62 174 209 87 62 173 220 204 62 172 234 232 62 171 251 164 "
          "62 171 14 240 62 170 36 198 62 169 61 25 62 168 87 224 62 167 117 17 62 166 148 163 62 165 182 139 62 164 "
          "218 190 62 164 1 54 62 163 41 233 62 162 84 207 62 161 129 222 62 160 177 15 62 159 226 89 62 159 21 181 62 "
          "158 75 26 62 157 130 128 62 156 187 224 62 155 247 51 62 155 52 113 62 154 115 148 62 153 180 147 62 152 "
          "247 103 62 152 60 12 62 151 130 121 62 150 202 169 62 150 20 147 62 149 96 51 62 148 173 132 62 147 252 126 "
          "62 147 77 27 62 146 159 87 62 145 243 43 62 145 72 145 62 144 159 133 62 143 248 0 62 143 81 253 62 142 173 "
          "119 62 142 10 105 62 141 104 207 62 140 200 162 62 140 41 223 62 139 140 128 62 138 240 129 62 138 85 222 "
          "62 137 188 145 62 137 36 151 62 136 141 234 62 135 248 135 62 135 100 105 62 134 209 140 62 134 63 238 62 "
          "133 175 137 62 133 32 87 62 132 146 89 62 132 5 136 62 131 121 224 62 130 239 96 62 130 102 1 62 129 221 "
          "193 62 129 86 158 62 128 208 146 62 128 75 155 62 127 143 108 62 126 137 190 62 125 134 35 62 124 132 154 "
          "62 123 133 27 62 122 135 157 62 121 140 29 62 124 39 250 64 34 194 142 64 34 194 142 64 34 194 142 64 34 "
          "194 142 64 34 194 142 64 28 196 134 64 24 208 80 64 21 244 82 64 18 39 54 64 15 55 116 64 11 134 11 64 9 "
          "185 66 64 7 25 75 64 5 233 254 64 3 239 234 64 2 56 249 64 1 144 225 64 0 249 85 64 0 118 29 63 255 250 203 "
          "63 255 149 142 63 251 187 28 63 250 16 184 63 249 40 85 63 249 11 130 63 246 172 11 63 243 104 30 63 242 "
          "107 163 63 242 70 197 63 239 81 215 63 237 0 104 63 235 102 29 63 234 161 82 63 229 222 122 63 223 29 206 "
          "63 219 21 2 63 215 110 224 63 212 43 134 63 206 150 250 63 201 75 178 63 196 68 45 63 193 255 51 63 189 96 "
          "251 63 184 249 190 63 180 197 191 63 176 193 103 63 172 233 197 63 169 59 254 63 165 181 117 63 162 83 184 "
          "63 159 20 158 63 155 246 26 63 152 246 78 63 150 19 121 63 147 76 0 63 144 158 103 63 142 9 74 63 139 139 "
          "96 63 137 35 116 63 134 208 105 63 132 145 52 63 130 100 219 63 128 74 117 63 124 130 76 63 120 144 67 63 "
          "116 189 79 63 113 8 4 63 109 111 17 63 105 241 50 63 102 141 60 63 99 66 20 63 96 14 170 63 92 242 5 63 89 "
          "235 50 63 86 249 81 63 84 27 137 63 81 81 17 63 78 153 40 63 75 243 23 63 73 94 48 63 70 217 208 63 68 101 "
          "90 63 66 0 56 63 63 169 218 63 61 97 189 63 59 39 95 63 56 250 68 63 54 217 248 63 52 198 9 63 50 190 16 63 "
          "48 193 163 63 46 208 99 63 44 233 243 63 43 13 249 63 41 60 32 63 39 116 22 63 37 181 140 63 36 0 53 63 34 "
          "83 205 63 32 176 12 63 31 20 176 63 29 129 123 63 27 246 44 63 26 114 139 63 24 246 93 63 23 129 110 63 22 "
          "19 136 63 20 172 121 63 19 76 17 63 17 242 31 63 16 158 120 63 15 80 241 63 14 9 93 63 12 199 151 63 11 139 "
          "117 63 10 84 211 63 9 35 140 63 7 247 125 63 6 208 132 63 5 174 127 63 4 145 81 63 3 120 217 63 2 100 251 "
          "63 1 85 152 63 0 74 150 62 254 135 181 62 252 130 149 62 250 133 153 62 248 144 146 62 246 163 80 62 244 "
          "189 164 62 242 223 99 62 241 8 97 62 239 56 118 62 237 111 120 62 235 173 62 62 233 241 164 62 232 60 131 "
          "62 230 141 184 62 228 229 33 62 227 66 154 62 225 166 1 62 224 15 56 62 222 126 32 62 220 242 153 62 219 "
          "108 136 62 217 235 206 62 216 112 79 62 214 249 242 62 213 136 155 62 212 28 49 62 210 180 155 62 209 81 "
          "193 62 207 243 136 62 206 153 222 62 205 68 170 62 203 243 212 62 202 167 73 62 201 94 242 62 200 26 191 62 "
          "198 218 150 62 197 158 105 62 196 102 37 62 195 49 180 62 194 1 5 62 192 212 9 62 191 170 173 62 190 132 "
          "225 62 189 98 146 62 188 67 181 62 187 40 57 62 186 16 11 62 184 251 32 62 183 233 105 62 182 218 215 62 "
          "181 207 93 62 180 198 237 62 179 193 121 62 178 190 246 62 177 191 85 62 176 194 139 62 175 200 141 62 174 "
          "209 78 62 173 220 195 62 172 234 224 62 171 251 156 62 171 14 234 62 170 36 193 62 169 61 20 62 168 87 219 "
          "62 167 117 12 62 166 148 156 62 165 182 130 62 164 218 183 62 164 1 47 62 163 41 227 62 162 84 202 62 161 "
          "129 217 62 160 177 11 62 159 226 85 62 159 21 176 62 158 75 21 62 157 130 124 62 156 187 219 62 155 247 47 "
          "62 155 52 109 62 154 115 143 62 153 180 142 62 152 247 99 62 152 60 7 62 151 130 116 62 150 202 164 62 150 "
          "20 143 62 149 96 48 62 148 173 128 62 147 252 124 62 147 77 26 62 146 159 84 62 145 243 40 62 145 72 143 62 "
          "144 159 129 62 143 247 252 62 143 81 250 62 142 173 117 62 142 10 103 62 141 104 204 62 140 200 160 62 140 "
          "41 221 62 139 140 125 62 138 240 127 62 138 85 219 62 137 188 143 62 137 36 148 62 136 141 232 62 135 248 "
          "133 62 135 100 103 62 134 209 138 62 134 63 236 62 133 175 136 62 133 32 87 62 132 146 89 62 132 5 136 62 "
          "131 121 224 62 130 239 96 62 130 102 1 62 129 221 193 62 129 86 158 62 128 208 146 62 128 75 155 62 127 143 "
          "108 62 126 137 190 62 125 134 35 62 124 132 154 62 123 133 25 62 122 135 154 62 121 140 26 62 120 146 143 "
          "64 58 10 174 64 58 10 174 64 58 10 174 64 58 10 174 64 58 10 174 64 50 14 238 64 44 188 109 64 42 211 236 "
          "64 39 197 102 64 34 106 52 64 30 31 200 64 26 162 199 64 23 181 97 64 20 58 129 64 18 44 196 64 15 130 238 "
          "64 14 6 78 64 11 235 24 64 10 225 136 64 9 142 66 64 8 191 35 64 6 216 200 64 5 99 196 64 4 97 72 64 3 215 "
          "201 64 2 1 239 63 255 78 43 63 253 37 85 63 251 219 41 63 247 66 201 63 243 63 205 63 239 212 0 63 237 15 "
          "157 63 232 91 71 63 228 25 97 63 221 150 155 63 218 17 34 63 212 44 225 63 206 152 1 63 201 76 105 63 198 "
          "217 0 63 193 255 144 63 189 97 62 63 184 249 234 63 180 197 212 63 176 193 119 63 172 233 208 63 169 60 4 "
          "63 165 181 117 63 162 83 183 63 159 20 156 63 155 246 24 63 152 246 74 63 150 19 116 63 147 75 252 63 144 "
          "158 98 63 142 9 70 63 139 139 91 63 137 35 112 63 134 208 100 63 132 145 48 63 130 100 215 63 128 74 113 63 "
          "124 130 67 63 120 144 58 63 116 189 69 63 113 7 250 63 109 111 6 63 105 241 40 63 102 141 52 63 99 66 12 63 "
          "96 14 164 63 92 241 255 63 89 235 45 63 86 249 75 63 84 27 132 63 81 81 12 63 78 153 35 63 75 243 18 63 73 "
          "94 44 63 70 217 204 63 68 101 84 63 66 0 50 63 63 169 214 63 61 97 184 63 59 39 89 63 56 250 61 63 54 217 "
          "240 63 52 198 2 63 50 190 9 63 48 193 156 63 46 208 94 63 44 233 238 63 43 13 244 63 41 60 27 63 39 116 16 "
          "63 37 181 135 63 36 0 49 63 34 83 201 63 32 176 8 63 31 20 172 63 29 129 118 63 27 246 39 63 26 114 134 63 "
          "24 246 89 63 23 129 105 63 22 19 132 63 20 172 116 63 19 76 12 63 17 242 27 63 16 158 117 63 15 80 237 63 "
          "14 9 89 63 12 199 146 63 11 139 113 63 10 84 207 63 9 35 137 63 7 247 121 63 6 208 128 63 5 174 124 63 4 "
          "145 77 63 3 120 214 63 2 100 247 63 1 85 148 63 0 74 146 62 254 135 174 62 252 130 141 62 250 133 146 62 "
          "248 144 139 62 246 163 73 62 244 189 158 62 242 223 91 62 241 8 90 62 239 56 112 62 237 111 112 62 235 173 "
          "55 62 233 241 157 62 232 60 123 62 230 141 178 62 228 229 26 62 227 66 146 62 225 165 250 62 224 15 49 62 "
          "222 126 26 62 220 242 148 62 219 108 130 62 217 235 201 62 216 112 76 62 214 249 238 62 213 136 153 62 212 "
          "28 46 62 210 180 152 62 209 81 189 62 207 243 134 62 206 153 217 62 205 68 164 62 203 243 205 62 202 167 67 "
          "62 201 94 238 62 200 26 186 62 198 218 149 62 197 158 102 62 196 102 34 62 195 49 177 62 194 1 2 62 192 212 "
          "6 62 191 170 170 62 190 132 221 62 189 98 144 62 188 67 178 62 187 40 53 62 186 16 8 62 184 251 29 62 183 "
          "233 103 62 182 218 212 62 181 207 91 62 180 198 235 62 179 193 118 62 178 190 243 62 177 191 82 62 176 194 "
          "137 62 175 200 140 62 174 209 78 62 173 220 195 62 172 234 224 62 171 251 156 62 171 14 233 62 170 36 190 "
          "62 169 61 17 62 168 87 217 62 167 117 10 62 166 148 155 62 165 182 130 62 164 218 182 62 164 1 46 62 163 41 "
          "226 62 162 84 200 62 161 129 216 62 160 177 8 62 159 226 83 62 159 21 174 62 158 75 19 62 157 130 123 62 "
          "156 187 219 62 155 247 47 62 155 52 108 62 154 115 141 62 153 180 140 62 152 247 97 62 152 60 6 62 151 130 "
          "115 62 150 202 162 62 150 20 143 62 149 96 47 62 148 173 128 62 147 252 121 62 147 77 24 62 146 159 83 62 "
          "145 243 38 62 145 72 142 62 144 159 129 62 143 247 252 62 143 81 248 62 142 173 115 62 142 10 102 62 141 "
          "104 204 62 140 200 158 62 140 41 220 62 139 140 125 62 138 240 127 62 138 85 219 62 137 188 142 62 137 36 "
          "147 62 136 141 230 62 135 248 132 62 135 100 103 62 134 209 138 62 134 63 236 62 133 175 134 62 133 32 86 "
          "62 132 146 87 62 132 5 133 62 131 121 223 62 130 239 93 62 130 101 255 62 129 221 192 62 129 86 156 62 128 "
          "208 145 62 128 75 154 62 127 143 102 62 126 137 185 62 125 134 32 62 124 132 151 62 123 133 22 62 122 135 "
          "152 62 121 140 26 62 120 146 143 64 84 152 65 64 84 152 65 64 84 152 65 64 84 152 65 64 84 152 65 64 79 69 "
          "239 64 73 132 62 64 69 105 216 64 66 91 92 64 59 133 58 64 54 12 168 64 49 146 189 64 45 221 10 64 40 169 "
          "60 64 37 42 135 64 34 30 236 64 30 221 10 64 28 92 213 64 25 181 0 64 24 155 112 64 23 73 237 64 19 197 37 "
          "64 17 190 110 64 15 73 45 64 14 100 68 64 10 206 27 64 7 157 198 64 5 239 107 64 3 129 177 64 0 47 59 63 "
          "252 219 56 63 247 88 74 63 242 92 27 63 235 4 229 63 230 228 115 63 224 76 149 63 218 18 123 63 212 45 242 "
          "63 206 152 205 63 203 242 76 63 198 217 86 63 193 255 212 63 189 97 112 63 184 250 11 63 180 197 229 63 176 "
          "193 131 63 172 233 216 63 169 60 10 63 165 181 120 63 162 83 185 63 159 20 157 63 155 246 23 63 152 246 74 "
          "63 150 19 116 63 147 75 252 63 144 158 98 63 142 9 70 63 139 139 91 63 137 35 112 63 134 208 100 63 132 145 "
          "48 63 130 100 215 63 128 74 113 63 124 130 67 63 120 144 58 63 116 189 69 63 113 7 250 63 109 111 6 63 105 "
          "241 40 63 102 141 51 63 99 66 9 63 96 14 161 63 92 241 252 63 89 235 42 63 86 249 73 63 84 27 130 63 81 81 "
          "12 63 78 153 35 63 75 243 18 63 73 94 44 63 70 217 204 63 68 101 84 63 66 0 50 63 63 169 214 63 61 97 184 "
          "63 59 39 89 63 56 250 61 63 54 217 240 63 52 198 2 63 50 190 9 63 48 193 156 63 46 208 94 63 44 233 238 63 "
          "43 13 243 63 41 60 26 63 39 116 14 63 37 181 132 63 36 0 46 63 34 83 198 63 32 176 5 63 31 20 170 63 29 129 "
          "116 63 27 246 38 63 26 114 133 63 24 246 89 63 23 129 105 63 22 19 132 63 20 172 116 63 19 76 12 63 17 242 "
          "27 63 16 158 117 63 15 80 237 63 14 9 89 63 12 199 145 63 11 139 111 63 10 84 206 63 9 35 134 63 7 247 119 "
          "63 6 208 126 63 5 174 121 63 4 145 75 63 3 120 212 63 2 100 246 63 1 85 148 63 0 74 146 62 254 135 174 62 "
          "252 130 141 62 250 133 146 62 248 144 139 62 246 163 73 62 244 189 158 62 242 223 91 62 241 8 90 62 239 56 "
          "112 62 237 111 112 62 235 173 55 62 233 241 157 62 232 60 123 62 230 141 178 62 228 229 26 62 227 66 146 62 "
          "225 165 250 62 224 15 49 62 222 126 26 62 220 242 148 62 219 108 130 62 217 235 201 62 216 112 76 62 214 "
          "249 238 62 213 136 152 62 212 28 43 62 210 180 150 62 209 81 186 62 207 243 130 62 206 153 217 62 205 68 "
          "163 62 203 243 205 62 202 167 67 62 201 94 238 62 200 26 186 62 198 218 149 62 197 158 102 62 196 102 34 62 "
          "195 49 177 62 194 1 2 62 192 212 6 62 191 170 170 62 190 132 221 62 189 98 144 62 188 67 178 62 187 40 53 "
          "62 186 16 8 62 184 251 29 62 183 233 101 62 182 218 212 62 181 207 88 62 180 198 231 62 179 193 116 62 178 "
          "190 241 62 177 191 82 62 176 194 137 62 175 200 139 62 174 209 76 62 173 220 192 62 172 234 222 62 171 251 "
          "154 62 171 14 232 62 170 36 190 62 169 61 17 62 168 87 216 62 167 117 9 62 166 148 154 62 165 182 128 62 "
          "164 218 181 62 164 1 46 62 163 41 225 62 162 84 200 62 161 129 216 62 160 177 8 62 159 226 83 62 159 21 174 "
          "62 158 75 19 62 157 130 123 62 156 187 219 62 155 247 47 62 155 52 108 62 154 115 141 62 153 180 140 62 152 "
          "247 97 62 152 60 6 62 151 130 115 62 150 202 162 62 150 20 143 62 149 96 47 62 148 173 128 62 147 252 121 "
          "62 147 77 24 62 146 159 83 62 145 243 38 62 145 72 142 62 144 159 129 62 143 247 252 62 143 81 248 62 142 "
          "173 115 62 142 10 102 62 141 104 204 62 140 200 158 62 140 41 220 62 139 140 125 62 138 240 127 62 138 85 "
          "219 62 137 188 142 62 137 36 147 62 136 141 230 62 135 248 132 62 135 100 103 62 134 209 138 62 134 63 236 "
          "62 133 175 134 62 133 32 86 62 132 146 87 62 132 5 133 62 131 121 223 62 130 239 93 62 130 101 255 62 129 "
          "221 192 62 129 86 156 62 128 208 145 62 128 75 154 62 127 143 102 62 126 137 185 62 125 134 32 62 124 132 "
          "151 62 123 133 22 62 122 135 152 62 121 140 26 62 120 146 143 64 104 138 182 64 104 138 182 64 104 138 182 "
          "64 104 138 182 64 104 138 182 64 95 62 81 64 89 11 99 64 84 160 27 64 82 245 204 64 74 71 231 64 68 169 169 "
          "64 64 22 166 64 60 65 145 64 53 242 109 64 49 147 221 64 46 60 150 64 42 239 42 64 39 140 184 64 37 4 130 "
          "64 35 82 107 64 33 103 202 64 30 11 11 64 26 44 221 64 22 224 115 64 21 98 87 64 16 166 224 64 13 158 168 "
          "64 9 173 200 64 7 117 196 64 4 51 50 63 255 152 58 63 250 45 87 63 245 82 191 63 237 228 63 63 230 229 168 "
          "63 224 77 99 63 218 18 233 63 214 248 52 63 209 80 52 63 203 242 118 63 198 217 105 63 193 255 226 63 189 "
          "97 123 63 184 250 17 63 180 197 231 63 176 193 134 63 172 233 219 63 169 60 11 63 165 181 123 63 162 83 188 "
          "63 159 20 160 63 155 246 26 63 152 246 75 63 150 19 118 63 147 75 254 63 144 158 101 63 142 9 73 63 139 139 "
          "93 63 137 35 114 63 134 208 103 63 132 145 51 63 130 100 218 63 128 74 115 63 124 130 71 63 120 144 62 63 "
          "116 189 73 63 113 7 255 63 109 111 10 63 105 241 45 63 102 141 55 63 99 66 15 63 96 14 167 63 92 242 2 63 "
          "89 235 48 63 86 249 78 63 84 27 135 63 81 81 15 63 78 153 38 63 75 243 21 63 73 94 47 63 70 217 207 63 68 "
          "101 88 63 66 0 53 63 63 169 217 63 61 97 186 63 59 39 91 63 56 250 63 63 54 217 242 63 52 198 3 63 50 190 "
          "10 63 48 193 160 63 46 208 96 63 44 233 240 63 43 13 247 63 41 60 30 63 39 116 19 63 37 181 137 63 36 0 51 "
          "63 34 83 202 63 32 176 10 63 31 20 175 63 29 129 120 63 27 246 42 63 26 114 136 63 24 246 91 63 23 129 108 "
          "63 22 19 134 63 20 172 119 63 19 76 15 63 17 242 30 63 16 158 118 63 15 80 238 63 14 9 91 63 12 199 148 63 "
          "11 139 115 63 10 84 209 63 9 35 138 63 7 247 123 63 6 208 128 63 5 174 125 63 4 145 77 63 3 120 214 63 2 "
          "100 248 63 1 85 150 63 0 74 148 62 254 135 177 62 252 130 146 62 250 133 149 62 248 144 142 62 246 163 76 "
          "62 244 189 161 62 242 223 96 62 241 8 94 62 239 56 114 62 237 111 117 62 235 173 59 62 233 241 161 62 232 "
          "60 128 62 230 141 182 62 228 229 28 62 227 66 150 62 225 165 254 62 224 15 54 62 222 126 29 62 220 242 151 "
          "62 219 108 134 62 217 235 204 62 216 112 79 62 214 249 242 62 213 136 154 62 212 28 48 62 210 180 153 62 "
          "209 81 189 62 207 243 133 62 206 153 220 62 205 68 166 62 203 243 208 62 202 167 70 62 201 94 239 62 200 26 "
          "187 62 198 218 149 62 197 158 102 62 196 102 34 62 195 49 177 62 194 1 2 62 192 212 8 62 191 170 171 62 190 "
          "132 224 62 189 98 146 62 188 67 181 62 187 40 57 62 186 16 11 62 184 251 32 62 183 233 105 62 182 218 213 "
          "62 181 207 91 62 180 198 235 62 179 193 118 62 178 190 243 62 177 191 82 62 176 194 137 62 175 200 140 62 "
          "174 209 78 62 173 220 195 62 172 234 224 62 171 251 156 62 171 14 233 62 170 36 190 62 169 61 17 62 168 87 "
          "217 62 167 117 10 62 166 148 155 62 165 182 130 62 164 218 182 62 164 1 46 62 163 41 226 62 162 84 200 62 "
          "161 129 216 62 160 177 10 62 159 226 84 62 159 21 176 62 158 75 21 62 157 130 124 62 156 187 219 62 155 247 "
          "47 62 155 52 109 62 154 115 143 62 153 180 142 62 152 247 99 62 152 60 7 62 151 130 116 62 150 202 164 62 "
          "150 20 143 62 149 96 48 62 148 173 128 62 147 252 124 62 147 77 26 62 146 159 84 62 145 243 40 62 145 72 "
          "143 62 144 159 129 62 143 247 252 62 143 81 250 62 142 173 117 62 142 10 103 62 141 104 204 62 140 200 160 "
          "62 140 41 221 62 139 140 125 62 138 240 127 62 138 85 219 62 137 188 142 62 137 36 147 62 136 141 230 62 "
          "135 248 132 62 135 100 103 62 134 209 138 62 134 63 236 62 133 175 134 62 133 32 86 62 132 146 87 62 132 5 "
          "133 62 131 121 223 62 130 239 93 62 130 101 255 62 129 221 192 62 129 86 156 62 128 208 145 62 128 75 154 "
          "62 127 143 102 62 126 137 185 62 125 134 32 62 124 132 151 62 123 133 22 62 122 135 152 62 121 140 26 62 "
          "120 146 143 64 117 201 59 64 117 201 59 64 117 201 59 64 117 201 59 64 117 201 59 64 108 127 161 64 102 81 "
          "48 64 97 228 159 64 94 147 52 64 86 27 134 64 80 162 99 64 74 243 144 64 70 55 52 64 63 61 4 64 58 174 164 "
          "64 54 84 55 64 52 37 17 64 47 203 255 64 44 101 99 64 41 229 224 64 40 89 15 64 35 249 138 64 30 252 133 64 "
          "27 225 44 64 24 8 1 64 20 176 64 64 16 99 35 64 12 122 1 64 8 236 117 64 4 52 131 64 1 66 11 63 250 46 202 "
          "63 245 83 164 63 237 228 244 63 230 230 51 63 224 77 196 63 220 240 230 63 214 248 103 63 209 80 90 63 203 "
          "242 145 63 198 217 119 63 193 255 236 63 189 97 129 63 184 250 21 63 180 197 231 63 176 193 134 63 172 233 "
          "219 63 169 60 11 63 165 181 123 63 162 83 188 63 159 20 160 63 155 246 26 63 152 246 75 63 150 19 118 63 "
          "147 75 254 63 144 158 101 63 142 9 73 63 139 139 93 63 137 35 114 63 134 208 103 63 132 145 51 63 130 100 "
          "218 63 128 74 115 63 124 130 71 63 120 144 62 63 116 189 73 63 113 7 255 63 109 111 10 63 105 241 45 63 102 "
          "141 55 63 99 66 14 63 96 14 165 63 92 241 255 63 89 235 45 63 86 249 77 63 84 27 133 63 81 81 15 63 78 153 "
          "38 63 75 243 21 63 73 94 47 63 70 217 207 63 68 101 87 63 66 0 52 63 63 169 214 63 61 97 184 63 59 39 90 63 "
          "56 250 62 63 54 217 242 63 52 198 3 63 50 190 10 63 48 193 160 63 46 208 96 63 44 233 240 63 43 13 246 63 "
          "41 60 28 63 39 116 18 63 37 181 135 63 36 0 49 63 34 83 201 63 32 176 8 63 31 20 172 63 29 129 118 63 27 "
          "246 39 63 26 114 134 63 24 246 89 63 23 129 106 63 22 19 133 63 20 172 118 63 19 76 15 63 17 242 30 63 16 "
          "158 118 63 15 80 238 63 14 9 91 63 12 199 148 63 11 139 114 63 10 84 208 63 9 35 137 63 7 247 121 63 6 208 "
          "128 63 5 174 124 63 4 145 77 63 3 120 214 63 2 100 247 63 1 85 148 63 0 74 146 62 254 135 174 62 252 130 "
          "144 62 250 133 150 62 248 144 142 62 246 163 76 62 244 189 161 62 242 223 96 62 241 8 94 62 239 56 114 62 "
          "237 111 117 62 235 173 59 62 233 241 161 62 232 60 128 62 230 141 182 62 228 229 28 62 227 66 150 62 225 "
          "165 254 62 224 15 54 62 222 126 29 62 220 242 151 62 219 108 133 62 217 235 203 62 216 112 76 62 214 249 "
          "238 62 213 136 153 62 212 28 46 62 210 180 152 62 209 81 189 62 207 243 133 62 206 153 220 62 205 68 166 62 "
          "203 243 208 62 202 167 70 62 201 94 239 62 200 26 187 62 198 218 149 62 197 158 102 62 196 102 34 62 195 49 "
          "177 62 194 1 2 62 192 212 6 62 191 170 170 62 190 132 221 62 189 98 144 62 188 67 178 62 187 40 53 62 186 "
          "16 8 62 184 251 29 62 183 233 103 62 182 218 212 62 181 207 91 62 180 198 235 62 179 193 118 62 178 190 243 "
          "62 177 191 82 62 176 194 137 62 175 200 140 62 174 209 78 62 173 220 195 62 172 234 224 62 171 251 156 62 "
          "171 14 233 62 170 36 190 62 169 61 17 62 168 87 217 62 167 117 10 62 166 148 155 62 165 182 130 62 164 218 "
          "182 62 164 1 46 62 163 41 226 62 162 84 200 62 161 129 216 62 160 177 10 62 159 226 84 62 159 21 176 62 158 "
          "75 21 62 157 130 124 62 156 187 219 62 155 247 47 62 155 52 108 62 154 115 141 62 153 180 140 62 152 247 97 "
          "62 152 60 6 62 151 130 115 62 150 202 162 62 150 20 143 62 149 96 47 62 148 173 128 62 147 252 121 62 147 "
          "77 24 62 146 159 83 62 145 243 38 62 145 72 142 62 144 159 129 62 143 247 252 62 143 81 248 62 142 173 115 "
          "62 142 10 102 62 141 104 204 62 140 200 158 62 140 41 220 62 139 140 125 62 138 240 127 62 138 85 219 62 "
          "137 188 142 62 137 36 147 62 136 141 230 62 135 248 132 62 135 100 103 62 134 209 138 62 134 63 236 62 133 "
          "175 134 62 133 32 86 62 132 146 87 62 132 5 133 62 131 121 223 62 130 239 93 62 130 101 255 62 129 221 192 "
          "62 129 86 156 62 128 208 145 62 128 75 154 62 127 143 102 62 126 137 185 62 125 134 32 62 124 132 151 62 "
          "123 133 22 62 122 135 152 62 121 140 26 62 120 146 143 64 129 140 31 64 129 140 31 64 129 140 31 64 129 140 "
          "31 64 129 140 31 64 121 206 52 64 115 159 120 64 111 50 178 64 107 225 29 64 99 97 147 64 91 65 218 64 85 "
          "208 181 64 80 82 229 64 73 11 82 64 67 90 69 64 63 5 221 64 61 27 216 64 55 182 62 64 51 86 85 64 47 237 83 "
          "64 45 130 50 64 39 231 249 64 36 95 143 64 32 23 76 64 28 107 116 64 23 182 127 64 17 226 2 64 13 255 15 64 "
          "10 125 179 64 5 183 180 64 2 214 196 63 253 61 179 63 245 84 218 63 237 229 242 63 230 230 252 63 227 65 27 "
          "63 220 241 91 63 214 248 196 63 209 80 161 63 203 242 193 63 198 217 148 63 194 0 2 63 189 97 142 63 184 "
          "250 28 63 180 197 231 63 176 193 131 63 172 233 213 63 169 60 4 63 165 181 113 63 162 83 178 63 159 20 150 "
          "63 155 246 17 63 152 246 67 63 150 19 109 63 147 75 245 63 144 158 92 63 142 9 64 63 139 139 85 63 137 35 "
          "106 63 134 208 95 63 132 145 42 63 130 100 210 63 128 74 107 63 124 130 56 63 120 144 48 63 116 189 58 63 "
          "113 7 240 63 109 110 252 63 105 241 30 63 102 141 41 63 99 66 0 63 96 14 152 63 92 241 241 63 89 235 33 63 "
          "86 249 64 63 84 27 121 63 81 81 2 63 78 153 25 63 75 243 8 63 73 94 34 63 70 217 194 63 68 101 75 63 66 0 "
          "40 63 63 169 202 63 61 97 173 63 59 39 79 63 56 250 52 63 54 217 231 63 52 197 250 63 50 190 0 63 48 193 "
          "149 63 46 208 86 63 44 233 230 63 43 13 235 63 41 60 19 63 39 116 7 63 37 181 124 63 36 0 39 63 34 83 190 "
          "63 32 175 254 63 31 20 163 63 29 129 109 63 27 246 32 63 26 114 126 63 24 246 81 63 23 129 99 63 22 19 125 "
          "63 20 172 110 63 19 76 6 63 17 242 21 63 16 158 110 63 15 80 230 63 14 9 83 63 12 199 140 63 11 139 107 63 "
          "10 84 201 63 9 35 130 63 7 247 114 63 6 208 120 63 5 174 117 63 4 145 69 63 3 120 206 63 2 100 240 63 1 85 "
          "142 63 0 74 141 62 254 135 162 62 252 130 131 62 250 133 135 62 248 144 128 62 246 163 63 62 244 189 148 62 "
          "242 223 84 62 241 8 83 62 239 56 104 62 237 111 106 62 235 173 48 62 233 241 151 62 232 60 117 62 230 141 "
          "171 62 228 229 19 62 227 66 139 62 225 165 244 62 224 15 43 62 222 126 20 62 220 242 142 62 219 108 124 62 "
          "217 235 194 62 216 112 69 62 214 249 233 62 213 136 145 62 212 28 38 62 210 180 144 62 209 81 180 62 207 "
          "243 126 62 206 153 210 62 205 68 157 62 203 243 200 62 202 167 61 62 201 94 232 62 200 26 181 62 198 218 "
          "142 62 197 158 97 62 196 102 28 62 195 49 171 62 194 0 253 62 192 212 0 62 191 170 165 62 190 132 217 62 "
          "189 98 138 62 188 67 173 62 187 40 48 62 186 16 2 62 184 251 24 62 183 233 97 62 182 218 207 62 181 207 85 "
          "62 180 198 229 62 179 193 114 62 178 190 239 62 177 191 79 62 176 194 135 62 175 200 136 62 174 209 74 62 "
          "173 220 191 62 172 234 219 62 171 251 151 62 171 14 229 62 170 36 187 62 169 61 16 62 168 87 214 62 167 117 "
          "6 62 166 148 151 62 165 182 126 62 164 218 178 62 164 1 43 62 163 41 223 62 162 84 197 62 161 129 213 62 "
          "160 177 6 62 159 226 80 62 159 21 173 62 158 75 18 62 157 130 120 62 156 187 218 62 155 247 45 62 155 52 "
          "106 62 154 115 140 62 153 180 138 62 152 247 95 62 152 60 3 62 151 130 114 62 150 202 161 62 150 20 140 62 "
          "149 96 46 62 148 173 127 62 147 252 121 62 147 77 24 62 146 159 83 62 145 243 38 62 145 72 139 62 144 159 "
          "127 62 143 247 250 62 143 81 247 62 142 173 114 62 142 10 102 62 141 104 203 62 140 200 158 62 140 41 218 "
          "62 139 140 124 62 138 240 125 62 138 85 218 62 137 188 141 62 137 36 147 62 136 141 230 62 135 248 132 62 "
          "135 100 103 62 134 209 138 62 134 63 236 62 133 175 134 62 133 32 86 62 132 146 87 62 132 5 133 62 131 121 "
          "223 62 130 239 93 62 130 101 255 62 129 221 192 62 129 86 156 62 128 208 145 62 128 75 154 62 127 143 102 "
          "62 126 137 185 62 125 134 32 62 124 132 151 62 123 133 22 62 122 135 152 62 121 140 26 62 120 146 143"},
         {"Exif.SubImage2.NewSubfileType", "Long", 1, "Primary image, Semantic mask"},
         {"Exif.SubImage2.PhotometricInterpretation", "Short", 1, "Photometric Mask"},
         {"Exif.SubImage2.SemanticName", "Ascii", 46, "urn:com:apple:photo:2020:aux:semanticskymatte"},
     },
     nullptr},
    {"issue_2339",
     "issue_2339_poc.tiff",
     Print::pa,
     {},
     {},
     {
         {"Exif.Image.ExifTag", "SLong", 7, "2 10 538976288 -2023161847 7 4 -822083584"},
         {"Exif.GPSInfo.GPSDestLatitude", "Float", 3, "(9.80908925027372e-45 5.60519385729927e-45 -2147483648)"},
     },
     nullptr},
    {"fuji_tags_1",
     "FujiTagsDRangeAutoRating1.jpg",
     Print::pa,
     {},
     {"Exif.Fujifilm.ShadowTone", "Exif.Fujifilm.HighlightTone", "Exif.Fujifilm.Rating", "Exif.Fujifilm.DRangePriority",
      "Exif.Fujifilm.DRangePriorityAuto", "Exif.Fujifilm.DRangePriorityFixed"},
     {
         {"Exif.Fujifilm.ShadowTone", "SLong", 1, "0"},
         {"Exif.Fujifilm.HighlightTone", "SLong", 1, "0"},
         {"Exif.Fujifilm.Rating", "Long", 1, "1"},
         {"Exif.Fujifilm.DRangePriority", "Short", 1, "Auto"},
         {"Exif.Fujifilm.DRangePriorityAuto", "Short", 1, "Weak"},
     },
     ""},
    {"fuji_tags_2",
     "FujiTagsDRangeWeakRating2.jpg",
     Print::pa,
     {},
     {"Exif.Fujifilm.ShadowTone", "Exif.Fujifilm.HighlightTone", "Exif.Fujifilm.Rating", "Exif.Fujifilm.DRangePriority",
      "Exif.Fujifilm.DRangePriorityAuto", "Exif.Fujifilm.DRangePriorityFixed"},
     {
         {"Exif.Fujifilm.ShadowTone", "SLong", 1, "0"},
         {"Exif.Fujifilm.HighlightTone", "SLong", 1, "0"},
         {"Exif.Fujifilm.Rating", "Long", 1, "2"},
         {"Exif.Fujifilm.DRangePriority", "Short", 1, "Fixed"},
         {"Exif.Fujifilm.DRangePriorityFixed", "Short", 1, "Weak"},
     },
     ""},
    {"fuji_tags_3",
     "FujiTagsDRangeStrongRating3.jpg",
     Print::pa,
     {},
     {"Exif.Fujifilm.ShadowTone", "Exif.Fujifilm.HighlightTone", "Exif.Fujifilm.Rating", "Exif.Fujifilm.DRangePriority",
      "Exif.Fujifilm.DRangePriorityAuto", "Exif.Fujifilm.DRangePriorityFixed"},
     {
         {"Exif.Fujifilm.ShadowTone", "SLong", 1, "0"},
         {"Exif.Fujifilm.HighlightTone", "SLong", 1, "0"},
         {"Exif.Fujifilm.Rating", "Long", 1, "3"},
         {"Exif.Fujifilm.DRangePriority", "Short", 1, "Fixed"},
         {"Exif.Fujifilm.DRangePriorityFixed", "Short", 1, "Strong"},
     },
     ""},
    {"fuji_tags_4",
     "FujiTagsSTone0HTone0Rating4.jpg",
     Print::pa,
     {},
     {"Exif.Fujifilm.ShadowTone", "Exif.Fujifilm.HighlightTone", "Exif.Fujifilm.Rating", "Exif.Fujifilm.DRangePriority",
      "Exif.Fujifilm.DRangePriorityAuto", "Exif.Fujifilm.DRangePriorityFixed"},
     {
         {"Exif.Fujifilm.ShadowTone", "SLong", 1, "0"},
         {"Exif.Fujifilm.HighlightTone", "SLong", 1, "0"},
         {"Exif.Fujifilm.Rating", "Long", 1, "4"},
     },
     ""},
    {"fuji_tags_5",
     "FujiTagsSTone1HTone-1Rating5.jpg",
     Print::pa,
     {},
     {"Exif.Fujifilm.ShadowTone", "Exif.Fujifilm.HighlightTone", "Exif.Fujifilm.Rating", "Exif.Fujifilm.DRangePriority",
      "Exif.Fujifilm.DRangePriorityAuto", "Exif.Fujifilm.DRangePriorityFixed"},
     {
         {"Exif.Fujifilm.ShadowTone", "SLong", 1, "+1"},
         {"Exif.Fujifilm.HighlightTone", "SLong", 1, "-1"},
         {"Exif.Fujifilm.Rating", "Long", 1, "5"},
     },
     ""},
    {"fuji_tags_6",
     "FujiTagsSTone4HTone-2.jpg",
     Print::pa,
     {},
     {"Exif.Fujifilm.ShadowTone", "Exif.Fujifilm.HighlightTone", "Exif.Fujifilm.Rating", "Exif.Fujifilm.DRangePriority",
      "Exif.Fujifilm.DRangePriorityAuto", "Exif.Fujifilm.DRangePriorityFixed"},
     {
         {"Exif.Fujifilm.ShadowTone", "SLong", 1, "+4"},
         {"Exif.Fujifilm.HighlightTone", "SLong", 1, "-2"},
         {"Exif.Fujifilm.Rating", "Long", 1, "0"},
     },
     ""},
    {"fuji_tags_7",
     "FujiTagsSTone-2HTone4.jpg",
     Print::pa,
     {},
     {"Exif.Fujifilm.ShadowTone", "Exif.Fujifilm.HighlightTone", "Exif.Fujifilm.Rating", "Exif.Fujifilm.DRangePriority",
      "Exif.Fujifilm.DRangePriorityAuto", "Exif.Fujifilm.DRangePriorityFixed"},
     {
         {"Exif.Fujifilm.ShadowTone", "SLong", 1, "-2"},
         {"Exif.Fujifilm.HighlightTone", "SLong", 1, "+4"},
         {"Exif.Fujifilm.Rating", "Long", 1, "0"},
     },
     ""},
    {"redmine_issue_1080",
     "exiv2-bug1080.jpg",
     Print::pa,
     {},
     {},
     {
         {"Exif.Image.ExifTag", "Long", 1, "26"},
         {"Exif.Photo.ExposureBiasValue", "SRational", 1, "0 EV"},
     },
     ""},
    {"redmine_issue_1122_1",
     "exiv2-bug1122.exv",
     Print::pv,
     {"Lens"},
     {},
     {
         {"Exif.CanonCs.LensType", "Short", 1, "173"},
         {"Exif.CanonCs.Lens", "Short", 3, "1000 300 1"},
         {"Exif.Canon.LensModel", "Ascii", 74, "300-1000mm"},
         {"Exif.CanonLe.LensSerialNumber", "Byte", 5, "0 0 0 0 0"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "300/1 1000/1 0/1 0/1"},
         {"Exif.Photo.LensModel", "Ascii", 11, "300-1000mm"},
         {"Exif.Photo.LensSerialNumber", "Ascii", 11, "0000000000"},
     },
     ""},
    {"redmine_issue_1122_2",
     "exiv2-bug1122.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.CanonCs.LensType", "Short", 1, "Sigma 150-500mm f/5-6.3 APO DG OS HSM + 2x"},
         {"Exif.CanonCs.Lens", "Short", 3, "300.0 - 1000.0 mm"},
         {"Exif.Canon.LensModel", "Ascii", 74, "300-1000mm"},
         {"Exif.CanonLe.LensSerialNumber", "Byte", 5, "0000000000"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "300-1000mm"},
         {"Exif.Photo.LensModel", "Ascii", 11, "300-1000mm"},
         {"Exif.Photo.LensSerialNumber", "Ascii", 11, "0000000000"},
     },
     ""},
    {"redmine_issue_1144_1",
     "exiv2-bug1144a.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.PentaxDng.LensType", "Byte", 3, "Sigma AF 10-20mm F4-5.6 EX DC"},
         {"Exif.PentaxDng.LensInfo", "Undefined", 69,
          "131 0 0 44 0 40 148 55 134 102 102 234 65 108 170 80 56 1 78 108 3 255 255 255 0 0 102 102 234 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0"},
     },
     ""},
    {"redmine_issue_1144_2",
     "exiv2-bug1144b.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.PentaxDng.LensType", "Byte", 4, "Sigma AF 10-20mm F4-5.6 EX DC"},
         {"Exif.PentaxDng.LensInfo", "Undefined", 128,
          "0 131 128 0 0 44 0 80 0 0 0 0 0 0 0 0 40 148 55 99 83 134 237 65 64 136 80 56 1 64 108 3 255 255 255 0 0 83 "
          "134 237 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0"},
     },
     ""},
    {"redmine_issue_1144_3",
     "exiv2-bug1144c.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.PentaxDng.LensType", "Byte", 4, "Sigma AF 10-20mm F4-5.6 EX DC"},
         {"Exif.PentaxDng.LensInfo", "Undefined", 128,
          "0 131 128 0 0 44 0 140 0 0 0 0 0 0 0 0 40 148 55 122 102 102 234 65 112 170 80 56 1 78 108 3 255 255 255 0 "
          "0 102 102 234 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0"},
     },
     ""},
    {"redmine_issue_1144_4",
     "exiv2-bug1144d.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.PentaxDng.LensType", "Byte", 4, "Sigma AF 10-20mm F4-5.6 EX DC"},
         {"Exif.PentaxDng.LensInfo", "Undefined", 128,
          "0 131 128 0 0 44 0 160 0 0 0 0 0 0 0 0 40 148 55 98 104 70 234 65 128 170 80 56 1 80 108 3 255 255 255 0 0 "
          "104 70 234 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0"},
     },
     ""},
    {"redmine_issue_1144_5",
     "exiv2-bug1144e.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.PentaxDng.LensType", "Byte", 3, "Sigma AF 10-20mm F4-5.6 EX DC"},
         {"Exif.PentaxDng.LensInfo", "Undefined", 69,
          "131 0 0 44 0 40 148 54 99 83 134 237 65 64 136 80 56 1 64 108 3 255 255 255 0 0 83 134 237 0 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0"},
     },
     ""},
    {"redmine_issue_1144_6",
     "exiv2-bug1144f.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.PentaxDng.LensType", "Byte", 3, "Sigma AF 10-20mm F4-5.6 EX DC"},
         {"Exif.PentaxDng.LensInfo", "Undefined", 69,
          "131 0 0 44 0 40 148 55 134 102 102 234 65 108 170 80 56 1 78 108 3 255 255 255 0 0 102 102 234 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0"},
     },
     ""},
    {"redmine_issue_1144_7",
     "exiv2-bug1144g.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.PentaxDng.LensType", "Byte", 3, "Sigma AF 10-20mm F4-5.6 EX DC"},
         {"Exif.PentaxDng.LensInfo", "Undefined", 69,
          "131 0 0 44 0 40 148 55 98 104 70 234 65 128 170 80 56 1 80 108 3 255 255 255 0 0 104 70 234 0 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0"},
     },
     ""},
    {"redmine_issue_1145_1",
     "exiv2-bug1145a.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.Sony1.LensID", "Long", 1, "Tamron SP AF 11-18mm F4.5-5.6 Di II LD Aspherical IF"},
         {"Exif.Sony1.LensSpec", "Byte", 8, "Unknown"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "11-18mm F4.5-5.6"},
         {"Exif.Photo.LensModel", "Ascii", 20, "DT 11-18mm F4.5-5.6"},
     },
     ""},
    {"redmine_issue_1145_2",
     "exiv2-bug1145b.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.Sony1.LensID", "Long", 1, "Tamron SP AF 17-50mm F2.8 XR Di II LD Aspherical"},
         {"Exif.Sony1.LensSpec", "Byte", 8, "Unknown"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "n/a"},
         {"Exif.Photo.LensModel", "Ascii", 5, "----"},
     },
     ""},
    {"redmine_issue_1145_3",
     "exiv2-bug1145c.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.Sony1.LensID", "Long", 1, "Tamron AF 18-200mm F3.5-6.3 XR Di II LD Aspherical [IF] Macro"},
         {"Exif.Sony1.LensSpec", "Byte", 8, "Unknown"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "n/a"},
         {"Exif.Photo.LensModel", "Ascii", 5, "----"},
     },
     ""},
    {"redmine_issue_1145_4",
     "exiv2-bug1145d.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.Sony1.LensID", "Long", 1, "Tamron SP 70-300mm F4-5.6 Di USD"},
         {"Exif.Sony1.LensSpec", "Byte", 8, "70-300mm F4.0-5.6"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "70-300mm F4-5.6"},
         {"Exif.Photo.LensModel", "Ascii", 16, "70-300mm F4-5.6"},
     },
     ""},
    {"redmine_issue_1145_5",
     "exiv2-bug1145e.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.Sony1.LensID", "Long", 1, "Tamron SP AF 90mm F2.8 Di Macro"},
         {"Exif.Sony1.LensSpec", "Byte", 8, "Unknown"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "100mm F2.8"},
         {"Exif.Photo.LensModel", "Ascii", 17, "100mm F2.8 Macro"},
     },
     ""},
    {"redmine_issue_1153_1",
     "exiv2-bug1153Aa.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony2.LensID", "Long", 1, "Sony E 50mm F1.8 OSS"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "50mm F1.8"},
         {"Exif.Photo.LensModel", "Ascii", 16, "E 50mm F1.8 OSS"},
     },
     ""},
    {"redmine_issue_1153_2",
     "exiv2-bug1153Ab.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony2.LensID", "Long", 1, "Sony E 50mm F1.8 OSS"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "50mm F1.8"},
         {"Exif.Photo.LensModel", "Ascii", 16, "E 50mm F1.8 OSS"},
     },
     ""},
    {"redmine_issue_1153_3",
     "exiv2-bug1153Ac.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony2.LensID", "Long", 1, "E PZ 16-50mm F3.5-5.6 OSS"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "16-50mm F3.5-5.6"},
         {"Exif.Photo.LensModel", "Ascii", 26, "E PZ 16-50mm F3.5-5.6 OSS"},
     },
     ""},
    {"redmine_issue_1153_4",
     "exiv2-bug1153Ad.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony2.LensID", "Long", 1, "E PZ 16-50mm F3.5-5.6 OSS"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "16-50mm F3.5-5.6"},
         {"Exif.Photo.LensModel", "Ascii", 26, "E PZ 16-50mm F3.5-5.6 OSS"},
     },
     ""},
    {"redmine_issue_1153_5",
     "exiv2-bug1153Ae.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony2.LensID", "Long", 1, "E PZ 16-50mm F3.5-5.6 OSS"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "16-50mm F3.5-5.6"},
         {"Exif.Photo.LensModel", "Ascii", 26, "E PZ 16-50mm F3.5-5.6 OSS"},
     },
     ""},
    {"redmine_issue_1153_6",
     "exiv2-bug1153Af.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony2.LensID", "Long", 1, "E PZ 16-50mm F3.5-5.6 OSS"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "16-50mm F3.5-5.6"},
         {"Exif.Photo.LensModel", "Ascii", 26, "E PZ 16-50mm F3.5-5.6 OSS"},
     },
     ""},
    {"redmine_issue_1153_7",
     "exiv2-bug1153Ag.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony2.LensID", "Long", 1, "E PZ 16-50mm F3.5-5.6 OSS"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "16-50mm F3.5-5.6"},
         {"Exif.Photo.LensModel", "Ascii", 26, "E PZ 16-50mm F3.5-5.6 OSS"},
     },
     ""},
    {"redmine_issue_1153_8",
     "exiv2-bug1153Ah.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony2.LensID", "Long", 1, "E PZ 16-50mm F3.5-5.6 OSS"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "16-50mm F3.5-5.6"},
         {"Exif.Photo.LensModel", "Ascii", 26, "E PZ 16-50mm F3.5-5.6 OSS"},
     },
     ""},
    {"redmine_issue_1153_9",
     "exiv2-bug1153Ai.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony2.LensID", "Long", 1, "E PZ 16-50mm F3.5-5.6 OSS"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "16-50mm F3.5-5.6"},
         {"Exif.Photo.LensModel", "Ascii", 26, "E PZ 16-50mm F3.5-5.6 OSS"},
     },
     ""},
    {"redmine_issue_1153_10",
     "exiv2-bug1153Aj.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony2.LensID", "Long", 1, "E PZ 16-50mm F3.5-5.6 OSS"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "16-50mm F3.5-5.6"},
         {"Exif.Photo.LensModel", "Ascii", 26, "E PZ 16-50mm F3.5-5.6 OSS"},
     },
     ""},
    {"redmine_issue_1153_11",
     "exiv2-bug1153Ak.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony2.LensID", "Long", 1, "E PZ 16-50mm F3.5-5.6 OSS"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "16-50mm F3.5-5.6"},
         {"Exif.Photo.LensModel", "Ascii", 26, "E PZ 16-50mm F3.5-5.6 OSS"},
     },
     ""},
    {"redmine_issue_1153_12",
     "exiv2-bug1153Ja.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony1.LensID", "Long", 1, "Sony E 50mm F1.8 OSS"},
     },
     ""},
    {"redmine_issue_1153_13",
     "exiv2-bug1153Jb.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony1.LensID", "Long", 1, "E PZ 16-50mm F3.5-5.6 OSS"},
     },
     ""},
    {"redmine_issue_1153_14",
     "exiv2-bug1153Jc.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony1.LensID", "Long", 1, "E PZ 16-50mm F3.5-5.6 OSS"},
     },
     ""},
    {"redmine_issue_1153_15",
     "exiv2-bug1153Jd.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony1.LensID", "Long", 1, "E PZ 16-50mm F3.5-5.6 OSS"},
     },
     ""},
    {"redmine_issue_1153_16",
     "exiv2-bug1153Je.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony1.LensID", "Long", 1, "E PZ 16-50mm F3.5-5.6 OSS"},
     },
     ""},
    {"redmine_issue_1153_17",
     "exiv2-bug1153Jf.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony1.LensID", "Long", 1, "E PZ 16-50mm F3.5-5.6 OSS"},
     },
     ""},
    {"redmine_issue_1153_18",
     "exiv2-bug1153Jg.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony1.LensID", "Long", 1, "E PZ 16-50mm F3.5-5.6 OSS"},
     },
     ""},
    {"redmine_issue_1153_19",
     "exiv2-bug1153Jh.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony1.LensID", "Long", 1, "E PZ 16-50mm F3.5-5.6 OSS"},
     },
     ""},
    {"redmine_issue_1153_20",
     "exiv2-bug1153Ji.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony1.LensID", "Long", 1, "E PZ 16-50mm F3.5-5.6 OSS"},
     },
     ""},
    {"redmine_issue_1153_21",
     "exiv2-bug1153Jj.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony1.LensID", "Long", 1, "E PZ 16-50mm F3.5-5.6 OSS"},
     },
     ""},
    {"redmine_issue_1153_22",
     "exiv2-bug1153Jk.exv",
     Print::pa,
     {"LensSpecification", "LensModel", "LensID"},
     {},
     {
         {"Exif.Sony1.LensID", "Long", 1, "E PZ 16-50mm F3.5-5.6 OSS"},
     },
     ""},
    {"redmine_issue_1155_1",
     "exiv2-bug1155a.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.PentaxDng.LensType", "Byte", 4, "Sigma 70-300mm F4-5.6 Macro"},
         {"Exif.PentaxDng.LensInfo", "Undefined", 128,
          "0 131 128 0 0 255 5 240 0 0 0 0 0 0 0 0 40 148 110 65 69 6 238 65 78 153 80 40 1 73 107 251 255 255 255 0 0 "
          "69 6 238 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0"},
     },
     ""},
    {"redmine_issue_1155_2",
     "exiv2-bug1155b.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.PentaxDng.LensType", "Byte", 4, "Sigma 18-50mm F2.8-4.5 HSM OS"},
         {"Exif.PentaxDng.LensInfo", "Undefined", 128,
          "0 168 144 114 0 255 1 144 0 0 0 0 0 0 0 0 40 214 30 20 144 3 19 109 81 155 113 32 1 69 108 251 255 255 255 "
          "255 41 144 3 19 0 119 7 97 0 0 0 0 239 255 255 224 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0"},
     },
     ""},
    {"redmine_issue_1155_3",
     "exiv2-bug1155c.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.PentaxDng.LensType", "Byte", 4, "Sigma Zoom 70-210mm F4-5.6 UC-II"},
         {"Exif.PentaxDng.LensInfo", "Undefined", 128,
          "0 131 128 2 0 25 6 213 0 0 0 0 0 0 0 0 40 148 103 108 169 6 248 65 86 170 64 44 1 80 107 251 255 255 255 0 "
          "0 169 6 248 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0"},
     },
     ""},
    {"redmine_issue_1155_4",
     "exiv2-bug1155d.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.Pentax.LensType", "Byte", 2, "Sigma 70-300mm F4-5.6 Macro"},
         {"Exif.Pentax.LensInfo", "Undefined", 44,
          "3 255 0 0 40 148 110 102 84 38 240 65 121 136 88 74 1 64 107 251 255 255 255 0 0 84 38 240 0 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0"},
     },
     ""},
    {"redmine_issue_1155_5",
     "exiv2-bug1155e.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.Pentax.LensType", "Byte", 2, "Sigma Zoom 70-210mm F4-5.6 UC-II"},
         {"Exif.Pentax.LensInfo", "Undefined", 44,
          "3 25 0 0 40 148 100 108 169 6 248 65 86 170 64 44 1 80 107 251 255 255 255 0 0 169 6 248 0 0 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0"},
     },
     ""},
    {"redmine_issue_1155_6",
     "exiv2-bug1155f.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.Pentax.LensType", "Byte", 2, "Sigma AF 10-20mm F4-5.6 EX DC"},
         {"Exif.Pentax.LensInfo", "Undefined", 44,
          "3 44 0 0 40 148 52 75 84 134 236 65 72 137 80 56 1 68 108 3 255 255 255 0 0 84 134 236 0 0 0 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0"},
     },
     ""},
    {"redmine_issue_1155_7",
     "exiv2-bug1155g.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.Pentax.LensType", "Byte", 2, "Sigma AF 10-20mm F4-5.6 EX DC"},
         {"Exif.Pentax.LensInfo", "Undefined", 36,
          "3 44 0 0 40 148 52 83 83 134 236 65 68 137 80 56 1 66 108 3 255 255 255 0 0 83 134 236 0 0 0 0 0 0 0 0"},
     },
     ""},
    {"redmine_issue_1155_8",
     "exiv2-bug1155h.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.Pentax.LensType", "Byte", 2, "Sigma Zoom 70-210mm F4-5.6 UC-II"},
         {"Exif.Pentax.LensInfo", "Undefined", 36,
          "3 25 0 0 40 148 102 85 243 6 248 65 177 153 96 62 1 69 107 251 255 255 255 0 0 243 6 248 0 0 0 0 0 0 0 0"},
     },
     ""},
    {"redmine_issue_1155_9",
     "exiv2-bug1155i.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.Pentax.LensType", "Byte", 2, "Sigma 70-300mm F4-5.6 Macro"},
         {"Exif.Pentax.LensInfo", "Undefined", 36,
          "3 255 0 0 40 148 110 114 84 38 240 65 113 136 88 77 1 64 107 251 255 255 255 0 0 84 38 240 0 0 0 0 0 0 0 0"},
     },
     ""},
    {"redmine_issue_1223_1",
     "RAW_PENTAX_K30.exv",
     Print::pa,
     {"Shutter"},
     {},
     {
         {"Exif.PentaxDng.ShutterCount", "Undefined", 4, "115"},
     },
     ""},
    {"redmine_issue_1223_2",
     "RAW_PENTAX_K100.exv",
     Print::pa,
     {"Shutter"},
     {},
     {
         {"Exif.Pentax.ShutterCount", "Undefined", 4, "24757"},
     },
     ""},
    {"redmine_issue_1231_1",
     "exiv2-bug1231a.jpg",
     Print::pa,
     {"CanonTi/i"},
     {},
     {
         {"Exif.CanonTi.TimeZone", "SLong", 1, "60"},
         {"Exif.CanonTi.TimeZoneCity", "SLong", 1, "n/a"},
         {"Exif.CanonTi.DaylightSavings", "SLong", 1, "0"},
     },
     ""},
    {"redmine_issue_1231_2",
     "exiv2-bug1231b.jpg",
     Print::pa,
     {"CanonTi/i"},
     {},
     {
         {"Exif.CanonTi.TimeZone", "SLong", 1, "120"},
         {"Exif.CanonTi.TimeZoneCity", "SLong", 1, "n/a"},
         {"Exif.CanonTi.DaylightSavings", "SLong", 1, "60"},
     },
     ""},
    {"redmine_issue_1252_1",
     "exiv2-bug1252a.exv",
     Print::pa,
     {"lens/i"},
     {},
     {
         {"Exif.CanonCs.LensType", "Short", 1,
          "Sigma APO 120-300mm f/2.8 EX DG OS HSM *OR* Sigma 120-300mm f/2.8 DG OS HSM S013"},
         {"Exif.CanonCs.Lens", "Short", 3, "120.0 - 300.0 mm"},
         {"Exif.Canon.LensModel", "Ascii", 74, "120-300mm"},
         {"Exif.CanonLe.LensSerialNumber", "Byte", 5, "0000000000"},
         {"Exif.CanonAfC.USMLensElectronicMF", "SLong", 1, "Enable After AF"},
         {"Exif.CanonAfC.LensDriveWhenAFImpossible", "SLong", 1, "Continue Focus Search"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "120-300mm"},
         {"Exif.Photo.LensModel", "Ascii", 10, "120-300mm"},
         {"Exif.Photo.LensSerialNumber", "Ascii", 11, "0000000000"},
     },
     ""},
    {"redmine_issue_1252_2",
     "exiv2-bug1252b.exv",
     Print::pa,
     {"lens/i"},
     {},
     {
         {"Exif.CanonCs.LensType", "Short", 1, "Sigma 150-500mm f/5-6.3 APO DG OS HSM"},
         {"Exif.CanonCs.Lens", "Short", 3, "150.0 - 500.0 mm"},
         {"Exif.Canon.LensModel", "Ascii", 74, "150-500mm"},
         {"Exif.CanonLe.LensSerialNumber", "Byte", 5, "0000000000"},
         {"Exif.CanonAfC.USMLensElectronicMF", "SLong", 1, "Enable After AF"},
         {"Exif.CanonAfC.LensDriveWhenAFImpossible", "SLong", 1, "Continue Focus Search"},
         {"Exif.Photo.LensSpecification", "Rational", 4, "150-500mm"},
         {"Exif.Photo.LensModel", "Ascii", 10, "150-500mm"},
         {"Exif.Photo.LensSerialNumber", "Ascii", 11, "0000000000"},
     },
     ""},
    {"redmine_issue_816_1",
     "exiv2-bug816a.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.Pentax.LensType", "Byte", 2, "Sigma 55-200mm F4-5.6 DC"},
         {"Exif.Pentax.LensInfo", "Undefined", 36,
          "3 255 0 0 40 148 71 152 80 6 241 65 237 153 88 36 1 76 107 251 255 255 255 0 0 80 6 241 0 0 0 0 0 0 0 0"},
     },
     ""},
    {"redmine_issue_816_2",
     "exiv2-bug816b.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.PentaxDng.LensType", "Byte", 3, "Sigma 55-200mm F4-5.6 DC"},
         {"Exif.PentaxDng.LensInfo", "Undefined", 69,
          "131 0 0 255 0 40 148 68 244 112 6 243 65 197 153 88 35 1 73 107 251 255 255 255 0 0 112 6 243 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0"},
     },
     ""},
    {"redmine_issue_816_3",
     "exiv2-bug816c.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.Pentax.LensType", "Byte", 3, "Sigma 55-200mm F4-5.6 DC"},
         {"Exif.Pentax.LensInfo", "Undefined", 69,
          "131 0 0 255 0 40 148 68 244 112 6 243 65 197 153 88 35 1 73 107 251 255 255 255 0 0 112 6 243 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0"},
     },
     ""},
    {"redmine_issue_816_4",
     "exiv2-bug816d.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.Pentax.LensType", "Byte", 3, "Sigma 55-200mm F4-5.6 DC"},
         {"Exif.Pentax.LensInfo", "Undefined", 69,
          "131 0 0 255 0 40 148 68 244 112 6 243 65 197 153 88 35 1 73 107 251 255 255 255 0 0 112 6 243 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0"},
     },
     ""},
    {"redmine_issue_816_5",
     "exiv2-bug816e.exv",
     Print::pa,
     {"Lens"},
     {},
     {
         {"Exif.PentaxDng.LensType", "Byte", 4, "Sigma 55-200mm F4-5.6 DC"},
         {"Exif.PentaxDng.LensInfo", "Undefined", 128,
          "0 131 128 0 0 255 1 184 0 0 0 0 0 0 0 0 40 148 71 78 128 70 244 65 89 136 88 61 1 64 107 251 255 255 255 0 "
          "0 128 70 244 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0"},
     },
     ""},
    {"redmine_issue_884_1",
     "exiv2-bug884a.jpg",
     Print::pt,
     {"LensType"},
     {},
     {
         {"Exif.Pentax.LensType", "Byte", 2, "Tamron SP AF 17-50mm F2.8 XR Di II"},
     },
     ""},
    {"redmine_issue_884_2",
     "exiv2-bug884b.jpg",
     Print::pt,
     {"LensType"},
     {},
     {
         {"Exif.Pentax.LensType", "Byte", 2, "smc PENTAX-F 35-70mm F3.5-4.5"},
     },
     ""},
    {"redmine_issue_884_3",
     "exiv2-bug884c.jpg",
     Print::pt,
     {"LensType"},
     {},
     {
         {"Exif.Pentax.LensType", "Byte", 2, "PENTAX-F 28-80mm F3.5-4.5"},
     },
     ""},
    {"redmine_issue_855",
     "exiv2-bug855.jpg",
     Print::pa,
     {},
     {},
     {
         {"Exif.Image.NewSubfileType", "Long", 1, "Thumbnail/Preview image"},
         {"Exif.Image.Make", "Ascii", 20, "PENTAX             "},
         {"Exif.Image.Model", "Ascii", 20, "PENTAX K-x         "},
         {"Exif.Image.Orientation", "Short", 1, "top, left"},
         {"Exif.Image.Software", "Ascii", 16, "darktable 0.9.3"},
         {"Exif.Image.DateTime", "Ascii", 20, "2012:01:22 01:54:26"},
         {"Exif.Image.Artist", "Ascii", 17, "SEBASTIAN WAGNER"},
         {"Exif.Image.Rating", "SLong", 1, "1"},
         {"Exif.Image.RatingPercent", "SLong", 1, "20"},
         {"Exif.Image.Copyright", "Ascii", 33, "CREATIVECOMMONS ATTRIBUTION CCBY"},
         {"Exif.Image.ExifTag", "Long", 1, "666"},
         {"Exif.Photo.ExposureTime", "Rational", 1, "1/20 s"},
         {"Exif.Photo.FNumber", "Rational", 1, "F5.6"},
         {"Exif.Photo.ExposureProgram", "Short", 1, "Landscape mode"},
         {"Exif.Photo.ISOSpeedRatings", "Short", 1, "2500"},
         {"Exif.Photo.DateTimeOriginal", "Ascii", 20, "2012:01:22 01:54:26"},
         {"Exif.Photo.DateTimeDigitized", "Ascii", 20, "2012:01:22 01:54:26"},
         {"Exif.Photo.ExposureBiasValue", "SRational", 1, "0 EV"},
         {"Exif.Photo.MeteringMode", "Short", 1, "Multi-segment"},
         {"Exif.Photo.Flash", "Short", 1, "No, compulsory"},
         {"Exif.Photo.FocalLength", "Rational", 0, ""},
         {"Exif.Photo.ColorSpace", "Short", 1, "sRGB"},
         {"Exif.Photo.SensingMethod", "Short", 1, "One-chip color area"},
         {"Exif.Photo.CustomRendered", "Short", 1, "Normal process"},
         {"Exif.Photo.ExposureMode", "Short", 1, "Auto"},
         {"Exif.Photo.WhiteBalance", "Short", 1, "Auto"},
         {"Exif.Photo.FocalLengthIn35mmFilm", "Short", 1, "82.0 mm"},
         {"Exif.Photo.SceneCaptureType", "Short", 1, "Landscape"},
         {"Exif.Photo.Contrast", "Short", 1, "Hard"},
         {"Exif.Photo.Saturation", "Short", 1, "Normal"},
         {"Exif.Photo.Sharpness", "Short", 1, "Hard"},
         {"Exif.Photo.SubjectDistanceRange", "Short", 1, "Macro"},
         {"Exif.Image.DNGVersion", "Byte", 4, "1 1 0 0"},
         {"Exif.Image.DNGBackwardVersion", "Byte", 4, "1 1 0 0"},
         {"Exif.Image.UniqueCameraModel", "Ascii", 11, "PENTAX K-x"},
         {"Exif.Image.ColorMatrix1", "SRational", 9,
          "71147/65536 -36788/65536 223/65536 -28867/65536 69463/65536 28977/65536 -1276/65536 2064/65536 45215/65536"},
         {"Exif.Image.ColorMatrix2", "SRational", 9,
          "68429/65536 -21793/65536 -7522/65536 -36512/65536 89125/65536 14083/65536 -7905/65536 11496/65536 "
          "48817/65536"},
         {"Exif.Image.AnalogBalance", "Rational", 3, "1/1 1/1 1/1"},
         {"Exif.Image.AsShotNeutral", "Rational", 3, "256/352 256/264 256/762"},
         {"Exif.Image.BaselineExposure", "SRational", 1, "-31775/65536"},
         {"Exif.Image.BaselineNoise", "Rational", 1, "1/1"},
         {"Exif.Image.BaselineSharpness", "Rational", 1, "1/1"},
         {"Exif.Image.LinearResponseLimit", "Rational", 1, "1/1"},
         {"Exif.Image.CalibrationIlluminant1", "Short", 1, "Standard light A"},
         {"Exif.Image.CalibrationIlluminant2", "Short", 1, "D65"},
     },
     "Error: Upper boundary of data for directory Photo, entry 0x920a is out of bounds: Offset = 0x000003dc, size = 8, "
     "exceeds buffer size by 6 Bytes; truncating the entry\n"},
    {"redmine_issue_1114",
     "exiv2-bug1114.jpg",
     Print::pv,
     {"TuneAdj"},
     {},
     {
         {"Exif.NikonAFT.AFFineTuneAdj", "SByte", 1, "-2"},
     },
     ""},
    {"redmine_issue_825_1",
     "exiv2-bug825a.exv",
     Print::pv,
     {"mano/i"},
     {},
     {
         {"Exif.Panasonic.ManometerPressure", "Short", 1, "65535"},
     },
     ""},
    {"redmine_issue_825_2",
     "exiv2-bug825a.exv",
     Print::pa,
     {"mano/i"},
     {},
     {
         {"Exif.Panasonic.ManometerPressure", "Short", 1, "infinite"},
     },
     ""},
    {"redmine_issue_825_3",
     "exiv2-bug825b.exv",
     Print::pv,
     {"mano/i"},
     {},
     {
         {"Exif.Panasonic.ManometerPressure", "Short", 1, "1007"},
     },
     ""},
    {"redmine_issue_825_4",
     "exiv2-bug825b.exv",
     Print::pa,
     {"mano/i"},
     {},
     {
         {"Exif.Panasonic.ManometerPressure", "Short", 1, "1007 hPa"},
     },
     ""},
    {"redmine_issue_443",
     "exiv2-bug443.jpg",
     Print::pt,
     {},
     {},
     {
         {"Exif.Image.Make", "Ascii", 22, "EASTMAN KODAK COMPANY"},
         {"Exif.Image.Model", "Ascii", 28, "KODAK DX3600 DIGITAL CAMERA"},
         {"Exif.Image.Orientation", "Short", 1, "top, left"},
         {"Exif.Image.XResolution", "Rational", 1, "170"},
         {"Exif.Image.YResolution", "Rational", 1, "170"},
         {"Exif.Image.ResolutionUnit", "Short", 1, "inch"},
         {"Exif.Image.DateTime", "Ascii", 20, "2003:07:27 13:08:24"},
         {"Exif.Image.YCbCrPositioning", "Short", 1, "Centered"},
         {"Exif.Image.ExifTag", "Long", 1, "208"},
         {"Exif.Photo.ExposureTime", "Rational", 1, "0.002 s"},
         {"Exif.Photo.FNumber", "Rational", 1, "F3.4"},
         {"Exif.Photo.ExposureProgram", "Short", 1, "Auto"},
         {"Exif.Photo.ExifVersion", "Undefined", 4, "2.00"},
         {"Exif.Photo.DateTimeOriginal", "Ascii", 20, "2003:07:27 16:22:28"},
         {"Exif.Photo.DateTimeDigitized", "Ascii", 20, "2003:07:27 16:22:28"},
         {"Exif.Photo.ComponentsConfiguration", "Undefined", 4, "YCbCr"},
         {"Exif.Photo.ShutterSpeedValue", "SRational", 1, "1/512 s"},
         {"Exif.Photo.ApertureValue", "Rational", 1, "F3.4"},
         {"Exif.Photo.ExposureBiasValue", "SRational", 1, "0 EV"},
         {"Exif.Photo.MaxApertureValue", "Rational", 1, "F3.2"},
         {"Exif.Photo.SubjectDistance", "Rational", 1, "1.10 m"},
         {"Exif.Photo.MeteringMode", "Short", 1, "Average"},
         {"Exif.Photo.LightSource", "Short", 1, "Unknown"},
         {"Exif.Photo.Flash", "Short", 1, "No flash"},
         {"Exif.Photo.FocalLength", "Rational", 1, "5.6 mm"},
         {"Exif.Photo.MakerNote", "Undefined", 872,
          "75 68 75 48 48 48 49 73 68 88 51 54 48 48 32 32 3 1 0 0 8 7 176 4 211 7 7 27 16 22 28 37 0 0 0 0 0 0 75 1 "
          "173 0 0 0 0 0 0 3 89 49 0 0 89 49 0 0 176 48 0 0 218 48 0 0 0 2 0 0 110 0 0 0 0 1 0 0 0 0 0 0 0 0 0 0 0 0 0 "
          "0 96 126 1 0 0 0 1 0 128 52 1 0 0 0 0 0 100 0 100 0 0 0 32 0 100 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 166 165 166 173 138 113 "
          "169 170 194 108 58 12 167 171 177 186 101 73 84 106 181 163 83 20 171 170 177 179 43 26 52 81 172 195 86 26 "
          "167 171 173 175 76 12 52 165 165 104 69 76 113 106 85 141 11 16 48 141 125 116 114 103 19 22 72 69 8 65 125 "
          "107 110 104 104 96 22 53 76 31 32 100 120 85 95 94 91 89 66 76 69 43 45 81 57 85 85 77 75 74 193 181 193 "
          "189 157 124 186 200 219 130 91 15 198 189 192 210 104 100 104 131 196 180 108 42 190 191 189 187 55 34 65 "
          "84 197 209 113 73 188 197 190 203 70 18 58 187 199 123 86 107 147 113 121 148 11 26 65 162 145 137 136 137 "
          "32 32 109 59 9 96 119 126 129 126 132 125 35 83 97 34 38 142 143 100 110 119 116 121 83 101 97 44 56 94 76 "
          "108 108 104 103 102 0 0 0 0 0 0 0 0 96 126 1 0 0 0 1 0 128 52 1 0 195 132 1 0 0 0 1 0 184 44 1 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 96 126 1 0 0 0 1 0 128 52 1 0 0 0 1 0 0 0 1 0 0 0 1 0 0 96 125 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 147 0 25 26 0 0 82 124 254 255 0 0 141 0 0 0 0 0 0 0 0 0 0 176 77 0 0 0 0 0 0 0 0 0 192 7 0 "
          "0 0 0 0 0 128 0 0 0 192 17 0 0 96 4 0 0 0 0 0 0 51 179 0 0 124 3 0 0 0 0 0 0 0 0 0 0 0 0 20 0 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 0 0 0 244 50 0 0 6 0 0 0 72 250 164 1 230 253 129 255 221 0 16 0 177 3 79 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 100 0 176 48 1 0 0 0 2 1 0 0 27 24 0 0 175 1 0 0 232 0 0 0 0 0 0 0 55 0 0 0 218 48 0 0 "
          "0 0 0 0 0 0 0 0 100 0 89 49 1 0 0 0 2 0 0 0 200 6 0 0 175 1 0 0 134 0 0 0 81 2 0 0 55 0 0 0 89 49 0 0 0 0 0 "
          "0 0 0 0 0 9 61 129 37 0 0 0 0 60 1 0 0 0 0 0 0 1 0 1 0 29 0 33 0 0 0 100 20 40 255 29 47 195 49 227 48 38 "
          "49 51 48 0 0 0 0 0 0 0 0 0 0 16 16 15 15 15 0 0 0 0 0 0 0 0 0 10 10 10 10 100 10 10 10 100 100 100 10 10 "
          "100 100 0 0 0 0 0 0 100 0 0 0 0 0 0 10 10 10 10 100 10 10 10 100 100 100 10 29 100 100 0 0 0 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 1 0 0 0 1 0 0 0 1 0 0 118 1 0 176 163 255 255 80 230 255 255 160 224 255 255 144 113 1 0 "
          "208 173 255 255 224 6 0 0 64 146 255 255 224 102 1 0 0 0 0 0 0 0 0 0 0 0 0 0"},
         {"Exif.Photo.UserComment", "Undefined", 1, ""},
         {"Exif.Photo.FlashpixVersion", "Undefined", 4, "1.01"},
         {"Exif.Photo.ColorSpace", "Short", 1, "sRGB"},
         {"Exif.Photo.PixelXDimension", "Long", 1, "1024"},
         {"Exif.Photo.PixelYDimension", "Long", 1, "683"},
         {"Exif.Photo.InteroperabilityTag", "Long", 1, "1850"},
         {"Exif.Photo.ExposureIndex", "Rational", 1, "1677721600/16777216"},
         {"Exif.Photo.SensingMethod", "Short", 1, "One-chip color area"},
         {"Exif.Photo.FileSource", "Undefined", 1, "Digital still camera"},
         {"Exif.Photo.SceneType", "Undefined", 1, "Directly photographed"},
         {"Exif.Thumbnail.Compression", "Short", 1, "JPEG (old-style)"},
         {"Exif.Thumbnail.Orientation", "Short", 1, "top, left"},
         {"Exif.Thumbnail.XResolution", "Rational", 1, "72"},
         {"Exif.Thumbnail.YResolution", "Rational", 1, "72"},
         {"Exif.Thumbnail.ResolutionUnit", "Short", 1, "inch"},
         {"Exif.Thumbnail.JPEGInterchangeFormat", "Long", 1, "1628"},
         {"Exif.Thumbnail.JPEGInterchangeFormatLength", "Long", 1, "33779"},
     },
     "Error: Directory Iop with 5233 entries considered invalid; not read.\n",
     true},
    {"redmine_issue_479",
     "exiv2-bug479.jpg",
     Print::pt,
     {},
     {},
     {
         {"Exif.Image.ImageWidth", "Short", 1, "3173"},
         {"Exif.Image.ImageLength", "Short", 1, "2011"},
         {"Exif.Image.Software", "Ascii", 10, "LightZone"},
         {"Exif.Image.HostComputer", "Ascii", 20, "Linux 2.6.15-23-686"},
         {"Exif.Image.ExposureTime", "Rational", 1, "3.2 s"},
         {"Exif.Image.FNumber", "Rational", 1, "F9"},
         {"Exif.Image.ExifTag", "Long", 1, "784"},
         {"Exif.Photo.ExifVersion", "Undefined", 4, "2.20"},
         {"Exif.Photo.PixelXDimension", "Short", 1, "3173"},
         {"Exif.Photo.PixelYDimension", "Short", 1, "2011"},
         {"Exif.Image.ExposureProgram", "Short", 1, "Manual"},
         {"Exif.Image.ISOSpeedRatings", "Short", 1, "250"},
         {"Exif.Image.0x9000", "Undefined", 4, "48 50 50 49"},
         {"Exif.Image.DateTimeOriginal", "Ascii", 20, "2006:05:27 12:37:03"},
         {"Exif.Image.0x9004", "Ascii", 20, "2006:05:27 12:37:03"},
         {"Exif.Image.0x9101", "Undefined", 4, "0 0 0 0"},
         {"Exif.Image.ShutterSpeedValue", "SRational", 1, "3 s"},
         {"Exif.Image.ApertureValue", "Rational", 1, "F9"},
         {"Exif.Image.ExposureBiasValue", "SRational", 1, "0 EV"},
         {"Exif.Image.MeteringMode", "Short", 1, "Multi-segment"},
         {"Exif.Image.Flash", "Short", 1, "No, compulsory"},
         {"Exif.Image.FocalLength", "Rational", 1, "24.0 mm"},
         {"Exif.Image.0x9286", "Undefined", 264,
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 "
          "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0"},
     },
     "Error: Directory Image: Next pointer is out of bounds; ignored.\n",
     true},
    {"redmine_426",
     "exiv2-bug426.jpg",
     Print::pi,
     {},
     {},
     {
         {"Iptc.Application2.RecordVersion", "Short", 1, "2"},
         {"Iptc.Application2.FixtureId", "String", 22, "2005 Oregon Coast Tour"},
         {"Iptc.Application2.Byline", "String", 14, "Julie V. Early"},
         {"Iptc.Application2.City", "String", 21, "159 km SW of Portland"},
         {"Iptc.Application2.ProvinceState", "String", 6, "Oregon"},
         {"Iptc.Application2.CountryName", "String", 13, "United States"},
         {"Iptc.Application2.Contact", "String", 16, "Jeffrey J. Early"},
     },
     "",
     true},
    {"redmine_440",
     "exiv2-bug440.jpg",
     Print::pi,
     {},
     {},
     {
         {"Iptc.Application2.RecordVersion", "Short", 1, "1"},
         {"Iptc.Application2.ObjectName", "String", 16, "WHITE SOX TIGERS"},
         {"Iptc.Application2.Category", "String", 1, "S"},
         {"Iptc.Application2.SuppCategory", "String", 3, "BBA"},
         {"Iptc.Application2.DateCreated", "Date", 8, "2005-09-29"},
         {"Iptc.Application2.TimeCreated", "Time", 11, "16:51:00+00:00"},
         {"Iptc.Application2.Byline", "String", 11, "PAUL SANCYA"},
         {"Iptc.Application2.BylineTitle", "String", 3, "STF"},
         {"Iptc.Application2.City", "String", 7, "DETROIT"},
         {"Iptc.Application2.ProvinceState", "String", 2, "MI"},
         {"Iptc.Application2.CountryName", "String", 3, "USA"},
         {"Iptc.Application2.TransmissionReference", "String", 6, "DTS112"},
         {"Iptc.Application2.Headline", "String", 14, "GARCIA GARLAND"},
         {"Iptc.Application2.Credit", "String", 2, "AP"},
         {"Iptc.Application2.Source", "String", 2, "AP"},
         {"Iptc.Application2.Caption", "String", 282,
          "Chicago White Sox pitcher John Garland, left, pours champagne on Freddy Garcia in the locker room after "
          "their 4-2 win against the Detroit Tigers in Detroit, Thursday, Sept. 29, 2005. With the win the White Sox "
          "clinched their first AL Central title since 2000. (AP Photo/Paul Sancya)"},
         {"Iptc.Application2.Writer", "String", 15, "DD PCS DD**NY**"},
     },
     "",
     true},
    {"redmine_issue_444",
     "exiv2-bug444.jpg",
     Print::pi,
     {},
     {},
     {
         {"Iptc.Envelope.CharacterSet", "String", 4, "\000\304\034\002"sv},
         {"Iptc.Application2.Urgency", "String", 2, "GT"},
         {"Iptc.Application2.SuppCategory", "String", 8, "portrait"},
         {"Iptc.Application2.Caption", "String", 18, "Witty caption here"},
         {"Iptc.Application2.Keywords", "String", 3, "ize"},
         {"Iptc.Application2.0x007b", "String", 4, "n123"},
     },
     "",
     true},
    {"redmine_issue_447",
     "exiv2-bug447.jpg",
     Print::pi,
     {},
     {},
     {
         {"Iptc.Application2.Caption", "String", 0, ""},
         {"Iptc.Application2.DateCreated", "Date", 8, "2005-08-09"},
         {"Iptc.Application2.TimeCreated", "Time", 11, "01:28:31-07:00"},
     },
     "Error: Directory NikonPreview with 8224 entries considered invalid; not read.\n"
     "Warning: Directory Photo, entry 0x9286 has unknown Exif (TIFF) type 14; setting type size 1.\n",
     true},
    {"redmine_issue_501",
     "exiv2-bug501.jpg",
     Print::pi,
     {},
     {},
     {
         {"Iptc.Application2.RecordVersion", "Short", 1, "2"},
         {"Iptc.Application2.Caption", "String", 15, "Portr\344tt p\345 Eva"},
         {"Iptc.Application2.Writer", "String", 10, "Elsa Nordh"},
         {"Iptc.Application2.Byline", "String", 10, "Elsa Nordh"},
         {"Iptc.Application2.ObjectName", "String", 7, "Hundbus"},
         {"Iptc.Application2.DateCreated", "Date", 8, "2006-10-31"},
         {"Iptc.Application2.City", "String", 8, "G\366teborg"},
         {"Iptc.Application2.ProvinceState", "String", 15, "V\344stra G\366taland"},
         {"Iptc.Application2.CountryName", "String", 6, "Sweden"},
         {"Iptc.Application2.Keywords", "String", 3, "Eva"},
         {"Iptc.Application2.Keywords", "String", 7, "Gallery"},
         {"Iptc.Application2.Keywords", "String", 21, "Framkalla jul06 mamma"},
         {"Iptc.Application2.Copyright", "String", 19, "http://nordharna.se"},
         {"Iptc.Application2.ExpirationTime", "String", 2, "SE"},
         {"Iptc.Application2.SubLocation", "String", 9, "Kålltorp"},
         {"Iptc.Application2.0x00d1", "String", 9, "Göteborg"},
         {"Iptc.Application2.0x00d2", "String", 17, "Västra Götaland"},
         {"Iptc.Application2.0x00d3", "String", 6, "416 81"},
         {"Iptc.Application2.0x00d4", "String", 6, "Sweden"},
         {"Iptc.Application2.0x00d5", "String", 19, "+46-(0)736-21 50 74"},
         {"Iptc.Application2.0x00d6", "String", 17, "foto@nordharna.se"},
         {"Iptc.Application2.0x00d7", "String", 27, "http://gallery.nordharna.se"},
         {"Iptc.Application2.0x00e3", "String", 27, "http://gallery.nordharna.se"},
         {"Iptc.Application2.0x00f2", "String", 1, "4"},
     },
     "Warning: Unsupported time format\n",
     true},
#ifdef EXV_HAVE_XMP_TOOLKIT
    // without the toolkit XMP is not decoded
    {"issue_818_1",
     "Reagan.jpg",
     Print::pa,
     {"Date"},
     {},
     {
         {"Exif.Image.DateTime", "Ascii", 20, "2016:09:13 11:58:16"},
         {"Exif.Photo.DateTimeOriginal", "Ascii", 20, "2004:06:21 23:37:53"},
         {"Exif.Photo.DateTimeDigitized", "Ascii", 20, "2004:06:21 23:37:53"},
         {"Iptc.Application2.DateCreated", "Date", 8, "2004-06-21"},
         {"Iptc.Application2.DigitizationDate", "Date", 8, "2004-06-21"},
         {"Xmp.xmp.ModifyDate", "XmpText", 25, "2016-09-13T11:58:16+01:00"},
         {"Xmp.xmp.CreateDate", "XmpText", 25, "2004-06-21T23:37:53+01:00"},
         {"Xmp.xmp.MetadataDate", "XmpText", 25, "2016-09-13T11:58:16+01:00"},
         {"Xmp.photoshop.DateCreated", "XmpText", 10, "2004-06-21"},
     },
     ""},
    {"issue_818_2",
     "Reagan.jpg",
     Print::px,
     {"Date"},
     {},
     {
         {"Xmp.xmp.ModifyDate", "XmpText", 25, "2016-09-13T11:58:16+01:00"},
         {"Xmp.xmp.CreateDate", "XmpText", 25, "2004-06-21T23:37:53+01:00"},
         {"Xmp.xmp.MetadataDate", "XmpText", 25, "2016-09-13T11:58:16+01:00"},
         {"Xmp.photoshop.DateCreated", "XmpText", 10, "2004-06-21"},
     },
     ""},
    {"redmine_issue_1040",
     "exiv2-bug1040.jpg",
     Print::px,
     {},
     {},
     {
         {"Xmp.mwg-kw.Keywords", "XmpText", 13, "type=\"Struct\""},
         {"Xmp.mwg-kw.Keywords/mwg-kw:Hierarchy", "XmpText", 10, "type=\"Bag\""},
         {"Xmp.mwg-kw.Keywords/mwg-kw:Hierarchy[1]", "XmpText", 13, "type=\"Struct\""},
         {"Xmp.mwg-kw.Keywords/mwg-kw:Hierarchy[1]/mwg-kw:Keyword", "XmpText", 3, "cat"},
         {"Xmp.mwg-kw.Keywords/mwg-kw:Hierarchy[1]/mwg-kw:Children", "XmpText", 10, "type=\"Bag\""},
         {"Xmp.mwg-kw.Keywords/mwg-kw:Hierarchy[1]/mwg-kw:Children[1]", "XmpText", 13, "type=\"Struct\""},
         {"Xmp.mwg-kw.Keywords/mwg-kw:Hierarchy[1]/mwg-kw:Children[1]/mwg-kw:Keyword", "XmpText", 7, "Siamese"},
         {"Xmp.mwg-kw.Keywords/mwg-kw:Hierarchy[2]", "XmpText", 13, "type=\"Struct\""},
         {"Xmp.mwg-kw.Keywords/mwg-kw:Hierarchy[2]/mwg-kw:Keyword", "XmpText", 7, "Felidae"},
         {"Xmp.mwg-kw.Keywords/mwg-kw:Hierarchy[2]/mwg-kw:Children", "XmpText", 10, "type=\"Bag\""},
         {"Xmp.mwg-kw.Keywords/mwg-kw:Hierarchy[2]/mwg-kw:Children[1]", "XmpText", 13, "type=\"Struct\""},
         {"Xmp.mwg-kw.Keywords/mwg-kw:Hierarchy[2]/mwg-kw:Children[1]/mwg-kw:Keyword", "XmpText", 6, "Jaguar"},
     },
     ""},
    {"redmine_issue_540",
     "exiv2-bug540.jpg",
     Print::px,
     {},
     {},
     {
         {"Xmp.dc.creator", "XmpSeq", 1, "Ian Britton"},
         {"Xmp.dc.description", "LangAlt", 1, "lang=\"x-default\" Communications"},
         {"Xmp.dc.rights", "LangAlt", 1, "lang=\"x-default\" ian Britton - FreeFoto.com"},
         {"Xmp.dc.source", "XmpText", 12, "FreeFoto.com"},
         {"Xmp.dc.subject", "XmpBag", 1, "Communications"},
         {"Xmp.dc.title", "LangAlt", 1, "lang=\"x-default\" Communications"},
         {"Xmp.exif.ApertureValue", "XmpText", 3, "F16"},
         {"Xmp.exif.BrightnessValue", "XmpText", 8, "0.260156"},
         {"Xmp.exif.ColorSpace", "XmpText", 1, "sRGB"},
         {"Xmp.exif.DateTimeOriginal", "XmpText", 20, "2002:07:13 15:58:28"},
         {"Xmp.exif.ExifVersion", "XmpText", 4, "2.00"},
         {"Xmp.exif.ExposureBiasValue", "XmpText", 6, "-13/20 EV"},
         {"Xmp.exif.ExposureProgram", "XmpText", 1, "Shutter priority"},
         {"Xmp.exif.FNumber", "XmpText", 3, "F0.6"},
         {"Xmp.exif.FileSource", "XmpText", 1, "(0)"},
         {"Xmp.exif.FlashpixVersion", "XmpText", 4, "1.00"},
         {"Xmp.exif.FocalLength", "XmpText", 3, "0.0 mm"},
         {"Xmp.exif.FocalPlaneResolutionUnit", "XmpText", 1, "inch"},
         {"Xmp.exif.FocalPlaneXResolution", "XmpText", 8, "12.0508"},
         {"Xmp.exif.FocalPlaneYResolution", "XmpText", 8, "12.0508"},
         {"Xmp.exif.GPSLatitude", "XmpText", 13, "54,59.380000N"},
         {"Xmp.exif.GPSLongitude", "XmpText", 12, "1,54.850000W"},
         {"Xmp.exif.GPSMapDatum", "XmpText", 5, "WGS84"},
         {"Xmp.exif.GPSTimeStamp", "XmpText", 20, "2002:07:13 14:58:24"},
         {"Xmp.exif.GPSVersionID", "XmpText", 7, "2.0.0.0"},
         {"Xmp.exif.ISOSpeedRatings", "XmpSeq", 1, "0"},
         {"Xmp.exif.MeteringMode", "XmpText", 1, "Multi-segment"},
         {"Xmp.exif.PixelXDimension", "XmpText", 4, "2400"},
         {"Xmp.exif.PixelYDimension", "XmpText", 4, "1600"},
         {"Xmp.exif.SceneType", "XmpText", 1, "(0)"},
         {"Xmp.exif.SensingMethod", "XmpText", 1, "One-chip color area"},
         {"Xmp.exif.ShutterSpeedValue", "XmpText", 10, "1/724 s"},
         {"Xmp.pdf.Keywords", "XmpText", 14, "Communications"},
         {"Xmp.photoshop.AuthorsPosition", "XmpText", 12, "Photographer"},
         {"Xmp.photoshop.CaptionWriter", "XmpText", 11, "Ian Britton"},
         {"Xmp.photoshop.Category", "XmpText", 3, "BUS"},
         {"Xmp.photoshop.City", "XmpText", 1, " "},
         {"Xmp.photoshop.Country", "XmpText", 14, "Ubited Kingdom"},
         {"Xmp.photoshop.Credit", "XmpText", 11, "Ian Britton"},
         {"Xmp.photoshop.DateCreated", "XmpText", 10, "2002-06-20"},
         {"Xmp.photoshop.Headline", "XmpText", 14, "Communications"},
         {"Xmp.photoshop.State", "XmpText", 1, " "},
         {"Xmp.photoshop.SupplementalCategories", "XmpBag", 1, "Communications"},
         {"Xmp.photoshop.Urgency", "XmpText", 1, "5"},
         {"Xmp.tiff.Artist", "XmpText", 11, "Ian Britton"},
         {"Xmp.tiff.BitsPerSample", "XmpSeq", 1, "8"},
         {"Xmp.tiff.Compression", "XmpText", 1, "6"},
         {"Xmp.tiff.Copyright", "LangAlt", 1, "lang=\"x-default\" ian Britton - FreeFoto.com"},
         {"Xmp.tiff.ImageDescription", "LangAlt", 1, "lang=\"x-default\" Communications"},
         {"Xmp.tiff.ImageLength", "XmpText", 3, "400"},
         {"Xmp.tiff.ImageWidth", "XmpText", 3, "600"},
         {"Xmp.tiff.Make", "XmpText", 8, "FUJIFILM"},
         {"Xmp.tiff.Model", "XmpText", 12, "FinePixS1Pro"},
         {"Xmp.tiff.Orientation", "XmpText", 1, "top, left"},
         {"Xmp.tiff.ResolutionUnit", "XmpText", 1, "inch"},
         {"Xmp.tiff.Software", "XmpText", 19, "Adobe Photoshop 7.0"},
         {"Xmp.tiff.XResolution", "XmpText", 5, "300"},
         {"Xmp.tiff.YCbCrPositioning", "XmpText", 1, "Co-sited"},
         {"Xmp.tiff.YResolution", "XmpText", 5, "300"},
         {"Xmp.xmp.CreateDate", "XmpText", 20, "2002-07-13T15:58:28Z"},
         {"Xmp.xmp.ModifyDate", "XmpText", 20, "2002-07-19T13:28:10Z"},
         {"Xmp.xmpBJ.JobRef", "XmpText", 10, "type=\"Bag\""},
         {"Xmp.xmpBJ.JobRef[1]", "XmpText", 13, "type=\"Struct\""},
         {"Xmp.xmpBJ.JobRef[1]/stJob:name", "XmpText", 12, "Photographer"},
         {"Xmp.xmpMM.DocumentID", "XmpText", 58, "adobe:docid:photoshop:84d4dba8-9b11-11d6-895d-c4d063a70fb0"},
         {"Xmp.xmpRights.Marked", "XmpText", 4, "True"},
         {"Xmp.xmpRights.WebStatement", "XmpText", 16, "www.freefoto.com"},
     },
     "",
     true},
#endif
#ifdef EXV_ENABLE_BMFF
    {"issue_9292_sony_orientation_1",
     "issue_9292_sony_1_top_left.HIF",
     Print::pa,
     {"SonyMisc3c.CameraOrientation"},
     {},
     {
         {"Exif.SonyMisc3c.CameraOrientation", "Byte", 1, "Horizontal (normal)"},
     },
     ""},
    {"issue_9292_sony_orientation_2",
     "issue_9292_sony_3_bottom_right.HIF",
     Print::pa,
     {"SonyMisc3c.CameraOrientation"},
     {},
     {
         {"Exif.SonyMisc3c.CameraOrientation", "Byte", 1, "Rotate 180°"},
     },
     ""},
    {"issue_9292_sony_orientation_3",
     "issue_9292_sony_6_right_top.HIF",
     Print::pa,
     {"SonyMisc3c.CameraOrientation"},
     {},
     {
         {"Exif.SonyMisc3c.CameraOrientation", "Byte", 1, "Rotate 90° CW"},
     },
     ""},
    {"issue_9292_sony_orientation_4",
     "issue_9292_sony_8_left-bottom.HIF",
     Print::pa,
     {"SonyMisc3c.CameraOrientation"},
     {},
     {
         {"Exif.SonyMisc3c.CameraOrientation", "Byte", 1, "Rotate 270° CW"},
     },
     ""},
#endif
#ifdef EXV_HAVE_ICONV
    // the comment is converted from UCS-2
    {"redmine_issue_460",
     "exiv2-bug460.jpg",
     Print::pt,
     {},
     {},
     {
         {"Exif.Image.XPTitle", "Byte", 40, "Titel und ähnliches"},
         {"Exif.Image.XPComment", "Byte", 46, "And a standard comment"},
         {"Exif.Image.XPAuthor", "Byte", 44, "Українська (Russian?)"},
         {"Exif.Image.XPKeywords", "Byte", 30, "עברית (Hebrew)"},
         {"Exif.Image.XPSubject", "Byte", 32, "తెలుగు (Telugu)"},
     },
     "",
     true},
#endif
#if defined(EXV_ENABLE_BMFF)
    {"pr1475_AVIF_1",
     "avif.avif",
     Print::pa,
     {},
     {},
     {
         {"Exif.Image.ExifTag", "Long", 1, "26"},
         {"Exif.Photo.DateTimeOriginal", "Ascii", 20, "2018:08:15 11:37:35"},
         {"Exif.Photo.SubSecTimeOriginal", "Ascii", 3, "59"},
     },
     ""},
    {"pr1475_HEIC_1",
     "2021-02-13-1929.heic",
     Print::pa,
     {"Image.Make", "Date", "Xm", "Expo", "Flash"},
     {},
     {
         {"Exif.Image.Make", "Ascii", 6, "Apple"},
         {"Exif.Image.DateTime", "Ascii", 20, "2021:02:13 11:03:31"},
         {"Exif.Photo.ExposureTime", "Rational", 1, "1/30 s"},
         {"Exif.Photo.ExposureProgram", "Short", 1, "Auto"},
         {"Exif.Photo.DateTimeOriginal", "Ascii", 20, "2021:02:13 11:03:31"},
         {"Exif.Photo.DateTimeDigitized", "Ascii", 20, "2021:02:13 11:03:31"},
         {"Exif.Photo.ExposureBiasValue", "SRational", 1, "0 EV"},
         {"Exif.Photo.Flash", "Short", 1, "No, compulsory"},
         {"Exif.Photo.FlashpixVersion", "Undefined", 4, "1.00"},
         {"Exif.Photo.ExposureMode", "Short", 1, "Auto"},
         {"Exif.GPSInfo.GPSDateStamp", "Ascii", 11, "2021:02:13"},
     },
     ""},
    {"pr1475_HEIC_2",
     "IMG_3578.heic",
     Print::pa,
     {"Image.Make", "Date", "Xm", "Expo", "Flash"},
     {},
     {
         {"Exif.Image.Make", "Ascii", 6, "Apple"},
         {"Exif.Image.DateTime", "Ascii", 20, "2020:04:17 10:03:40"},
         {"Exif.Photo.ExposureTime", "Rational", 1, "1/60 s"},
         {"Exif.Photo.ExposureProgram", "Short", 1, "Auto"},
         {"Exif.Photo.DateTimeOriginal", "Ascii", 20, "2020:04:17 10:03:40"},
         {"Exif.Photo.DateTimeDigitized", "Ascii", 20, "2020:04:17 10:03:40"},
         {"Exif.Photo.ExposureBiasValue", "SRational", 1, "0 EV"},
         {"Exif.Photo.Flash", "Short", 1, "No, compulsory"},
         {"Exif.Photo.FlashpixVersion", "Undefined", 4, "1.00"},
         {"Exif.Photo.ExposureMode", "Short", 1, "Auto"},
     },
     ""},
    {"pr1475_HEIC_4", "heic.heic", Print::pa, {}, {}, {}, ""},
#endif
#if defined(EXV_ENABLE_BMFF) && defined(EXV_HAVE_XMP_TOOLKIT)
    {"pr1475_AVIF_2",
     "avif_exif_xmp.avif",
     Print::pa,
     {"Image.Make", "Date", "Xm", "Expo", "Flash"},
     {},
     {
         {"Exif.Image.DateTime", "Ascii", 20, "2021:02:13 21:19:50"},
         {"Xmp.iptcExt.DigitalSourceType", "XmpText", 61, "Digital capture"},
         {"Xmp.iptcExt.LocationCreated", "XmpBag", 0, ""},
         {"Xmp.iptcExt.LocationShown", "XmpBag", 0, ""},
         {"Xmp.iptcExt.ArtworkOrObject", "XmpBag", 0, ""},
         {"Xmp.iptcExt.RegistryId", "XmpBag", 0, ""},
         {"Xmp.xmpMM.DocumentID", "XmpText", 52, "gimp:docid:gimp:8cf1b29a-9b12-4dec-9930-f2c608b298de"},
         {"Xmp.xmpMM.InstanceID", "XmpText", 44, "xmp.iid:33e259b4-7237-4b2a-87bf-4609986012a8"},
         {"Xmp.xmpMM.OriginalDocumentID", "XmpText", 44, "xmp.did:02dfa8e8-ce11-4de7-971d-566a5bba5edb"},
         {"Xmp.xmpMM.History", "XmpText", 10, "type=\"Seq\""},
         {"Xmp.xmpMM.History[1]", "XmpText", 13, "type=\"Struct\""},
         {"Xmp.xmpMM.History[1]/stEvt:action", "XmpText", 5, "saved"},
         {"Xmp.xmpMM.History[1]/stEvt:changed", "XmpText", 9, "/metadata"},
         {"Xmp.xmpMM.History[1]/stEvt:instanceID", "XmpText", 44, "xmp.iid:446f9de2-f964-4680-8461-ddf05bfcc53e"},
         {"Xmp.xmpMM.History[1]/stEvt:softwareAgent", "XmpText", 19, "GIMP 2.99.5 (Linux)"},
         {"Xmp.xmpMM.History[1]/stEvt:when", "XmpText", 25, "2021-02-13T21:19:04+01:00"},
         {"Xmp.xmpMM.History[2]", "XmpText", 13, "type=\"Struct\""},
         {"Xmp.xmpMM.History[2]/stEvt:action", "XmpText", 5, "saved"},
         {"Xmp.xmpMM.History[2]/stEvt:changed", "XmpText", 1, "/"},
         {"Xmp.xmpMM.History[2]/stEvt:instanceID", "XmpText", 44, "xmp.iid:017dc808-2418-4f70-99f3-aa05905adb88"},
         {"Xmp.xmpMM.History[2]/stEvt:softwareAgent", "XmpText", 19, "GIMP 2.99.5 (Linux)"},
         {"Xmp.xmpMM.History[2]/stEvt:when", "XmpText", 25, "2021-02-13T21:20:14+01:00"},
         {"Xmp.plus.ModelReleaseStatus", "XmpText", 38, "None"},
         {"Xmp.plus.ImageSupplier", "XmpSeq", 0, ""},
         {"Xmp.plus.ImageCreator", "XmpSeq", 0, ""},
         {"Xmp.plus.CopyrightOwner", "XmpSeq", 0, ""},
         {"Xmp.plus.Licensor", "XmpSeq", 0, ""},
         {"Xmp.GIMP.API", "XmpText", 3, "3.0"},
         {"Xmp.GIMP.Platform", "XmpText", 5, "Linux"},
         {"Xmp.GIMP.TimeStamp", "XmpText", 16, "1613247614397805"},
         {"Xmp.GIMP.Version", "XmpText", 6, "2.99.5"},
         {"Xmp.dc.Format", "XmpText", 10, "image/avif"},
         {"Xmp.dc.creator", "XmpSeq", 1, "type=\"Seq\" Developer"},
         {"Xmp.dc.description", "LangAlt", 1, "lang=\"x-default\" This is a testfile"},
         {"Xmp.dc.rights", "LangAlt", 1, "lang=\"x-default\" It is forbidden to use for evil purposes"},
         {"Xmp.dc.title", "LangAlt", 1, "lang=\"x-default\" Personal photo"},
         {"Xmp.photoshop.AuthorsPosition", "XmpText", 18, "Computer Scientist"},
         {"Xmp.xmp.CreatorTool", "XmpText", 4, "GIMP"},
         {"Xmp.xmp.Rating", "XmpText", 1, "5"},
         {"Xmp.xmpRights.Marked", "XmpText", 4, "True"},
     },
     ""},
    {"pr1475_AVIF_3",
     "avif_metadata2.avif",
     Print::pa,
     {"Image.Make", "Date", "Xm", "Expo", "Flash"},
     {},
     {
         {"Exif.Image.DateTime", "Ascii", 20, "2021:02:13 21:25:32"},
         {"Xmp.iptcExt.DigitalSourceType", "XmpText", 61, "Digital capture"},
         {"Xmp.iptcExt.LocationCreated", "XmpBag", 0, ""},
         {"Xmp.iptcExt.LocationShown", "XmpBag", 0, ""},
         {"Xmp.iptcExt.ArtworkOrObject", "XmpBag", 0, ""},
         {"Xmp.iptcExt.RegistryId", "XmpBag", 0, ""},
         {"Xmp.xmpMM.DocumentID", "XmpText", 52, "gimp:docid:gimp:e38231ee-2d28-42e6-b17e-6fa80c9fd85b"},
         {"Xmp.xmpMM.InstanceID", "XmpText", 44, "xmp.iid:34774f89-42e3-4411-a691-f8cdb5b11def"},
         {"Xmp.xmpMM.OriginalDocumentID", "XmpText", 44, "xmp.did:e2129b55-045f-4085-bbd2-e11d11edfa0c"},
         {"Xmp.xmpMM.History", "XmpText", 10, "type=\"Seq\""},
         {"Xmp.xmpMM.History[1]", "XmpText", 13, "type=\"Struct\""},
         {"Xmp.xmpMM.History[1]/stEvt:action", "XmpText", 5, "saved"},
         {"Xmp.xmpMM.History[1]/stEvt:changed", "XmpText", 9, "/metadata"},
         {"Xmp.xmpMM.History[1]/stEvt:instanceID", "XmpText", 44, "xmp.iid:928b36e2-0239-4616-847a-eff7a31816e3"},
         {"Xmp.xmpMM.History[1]/stEvt:softwareAgent", "XmpText", 19, "GIMP 2.99.5 (Linux)"},
         {"Xmp.xmpMM.History[1]/stEvt:when", "XmpText", 25, "2021-02-13T21:24:26+01:00"},
         {"Xmp.xmpMM.History[2]", "XmpText", 13, "type=\"Struct\""},
         {"Xmp.xmpMM.History[2]/stEvt:action", "XmpText", 5, "saved"},
         {"Xmp.xmpMM.History[2]/stEvt:changed", "XmpText", 1, "/"},
         {"Xmp.xmpMM.History[2]/stEvt:instanceID", "XmpText", 44, "xmp.iid:23f267c5-c40a-45c8-947d-11313b4881c1"},
         {"Xmp.xmpMM.History[2]/stEvt:softwareAgent", "XmpText", 19, "GIMP 2.99.5 (Linux)"},
         {"Xmp.xmpMM.History[2]/stEvt:when", "XmpText", 25, "2021-02-13T21:25:41+01:00"},
         {"Xmp.plus.ModelReleaseStatus", "XmpText", 38, "None"},
         {"Xmp.plus.ImageSupplier", "XmpSeq", 0, ""},
         {"Xmp.plus.ImageCreator", "XmpSeq", 0, ""},
         {"Xmp.plus.CopyrightOwner", "XmpSeq", 0, ""},
         {"Xmp.plus.Licensor", "XmpSeq", 0, ""},
         {"Xmp.GIMP.API", "XmpText", 3, "3.0"},
         {"Xmp.GIMP.Platform", "XmpText", 5, "Linux"},
         {"Xmp.GIMP.TimeStamp", "XmpText", 16, "1613247941462908"},
         {"Xmp.GIMP.Version", "XmpText", 6, "2.99.5"},
         {"Xmp.dc.Format", "XmpText", 10, "image/avif"},
         {"Xmp.dc.creator", "XmpSeq", 1, "type=\"Seq\" me"},
         {"Xmp.dc.description", "LangAlt", 1, "lang=\"x-default\" bla bla bla"},
         {"Xmp.xmp.CreatorTool", "XmpText", 4, "GIMP"},
     },
     ""},
    {"pr1475_HEIC_3",
     "Stonehenge.heic",
     Print::pa,
     {"Image.Make", "Date", "Xm", "Expo", "Flash"},
     {},
     {
         {"Exif.Image.Make", "Ascii", 18, "NIKON CORPORATION"},
         {"Exif.Image.DateTime", "Ascii", 20, "2015:07:16 20:25:28"},
         {"Exif.Photo.ExposureTime", "Rational", 1, "1/400 s"},
         {"Exif.Photo.ExposureProgram", "Short", 1, "Not defined"},
         {"Exif.Photo.DateTimeOriginal", "Ascii", 20, "2015:07:16 15:38:54"},
         {"Exif.Photo.DateTimeDigitized", "Ascii", 20, "2015:07:16 15:38:54"},
         {"Exif.Photo.ExposureBiasValue", "SRational", 1, "0 EV"},
         {"Exif.Photo.Flash", "Short", 1, "No, compulsory"},
         {"Exif.Photo.FlashpixVersion", "Undefined", 4, "1.00"},
         {"Exif.Photo.ExposureMode", "Short", 1, "Auto"},
         {"Xmp.aux.SerialNumber", "XmpText", 7, "2567806"},
         {"Xmp.aux.FlashCompensation", "XmpText", 3, "0/1"},
         {"Xmp.aux.LensInfo", "XmpText", 20, "18/1 250/1 7/2 63/10"},
         {"Xmp.aux.Lens", "XmpText", 23, "18.0-250.0 mm f/3.5-6.3"},
         {"Xmp.aux.ImageNumber", "XmpText", 4, "9608"},
         {"Xmp.aux.LensID", "XmpText", 20, "-7910804157571773682"},
         {"Xmp.xmp.Rating", "XmpText", 1, "0"},
         {"Xmp.xmp.CreatorTool", "XmpText", 9, "Ver.1.00 "},
         {"Xmp.xmp.CreateDate", "XmpText", 22, "2015-07-16T15:38:54.00"},
         {"Xmp.xmp.ModifyDate", "XmpText", 28, "2015-07-16T20:25:28.00+01:00"},
         {"Xmp.cm2e.Father", "XmpText", 11, "Robin Mills"},
         {"Xmp.cm2e.Family", "XmpBag", 0, ""},
         {"Xmp.photoshop.DateCreated", "XmpText", 22, "2015-07-16T15:38:54.00"},
         {"Xmp.dc.description", "LangAlt", 1, "lang=\"x-default\" Classic View"},
         {"Xmp.dc.Family", "XmpBag", 1, "Robin"},
     },
     ""},
    {"pr1475_HIF_1",
     "Canon.HIF",
     Print::pa,
     {"Image.Make", "Date", "Xm", "Expo", "Flash"},
     {},
     {
         {"Exif.Image.Make", "Ascii", 6, "Canon"},
         {"Exif.Image.DateTime", "Ascii", 20, "2021:02:18 19:54:47"},
         {"Exif.Photo.ExposureTime", "Rational", 1, "1/1000 s"},
         {"Exif.Photo.ExposureProgram", "Short", 1, "Manual"},
         {"Exif.Photo.RecommendedExposureIndex", "Long", 1, "100"},
         {"Exif.Photo.DateTimeOriginal", "Ascii", 20, "2021:02:18 19:54:47"},
         {"Exif.Photo.DateTimeDigitized", "Ascii", 20, "2021:02:18 19:54:47"},
         {"Exif.Photo.ExposureBiasValue", "SRational", 1, "0 EV"},
         {"Exif.Photo.Flash", "Short", 1, "No flash"},
         {"Exif.CanonCs.FlashMode", "Short", 1, "Off"},
         {"Exif.CanonCs.ExposureProgram", "Short", 1, "Manual (M)"},
         {"Exif.CanonCs.FlashActivity", "Short", 1, "Did not fire"},
         {"Exif.CanonCs.FlashDetails", "Short", 1, "E-TTL"},
         {"Exif.CanonCs.ManualFlashOutput", "Short", 1, "n/a"},
         {"Exif.Canon.CanonFlashInfo", "Short", 4, "0 0 0 0"},
         {"Exif.CanonSi.ExposureCompensation", "Short", 1, "0"},
         {"Exif.CanonSi.FlashGuideNumber", "Short", 1, "0"},
         {"Exif.CanonSi.FlashBias", "Short", 1, "0 EV"},
         {"Exif.CanonSi.AutoExposureBracketing", "Short", 1, "Off"},
         {"Exif.CanonSi.FlashOutput", "Short", 1, "0"},
         {"Exif.CanonFi.FlashExposureLock", "SShort", 1, "Off"},
         {"Exif.CanonLiOp.LongExposureNoiseReduction", "SLong", 1, "Off"},
         {"Exif.CanonMe.MultiExposure", "SLong", 1, "Off"},
         {"Exif.CanonMe.MultiExposureControl", "SLong", 1, "Additive"},
         {"Exif.CanonMe.MultiExposureShots", "SLong", 1, "Off"},
         {"Exif.Photo.FlashpixVersion", "Undefined", 4, "1.00"},
         {"Exif.Photo.ExposureMode", "Short", 1, "Manual"},
         {"Xmp.xmp.Rating", "XmpText", 1, "0"},
     },
     ""},
    {"pr1475_HIF_2",
     "Sony.HIF",
     Print::pa,
     {"Image.Make", "Date", "Xm", "Expo", "Flash"},
     {},
     {
         {"Exif.Image.Make", "Ascii", 5, "SONY"},
         {"Exif.Image.DateTime", "Ascii", 20, "2021:02:18 19:55:41"},
         {"Exif.Photo.ExposureTime", "Rational", 1, "1/1000 s"},
         {"Exif.Photo.ExposureProgram", "Short", 1, "Manual"},
         {"Exif.Photo.RecommendedExposureIndex", "Long", 1, "100"},
         {"Exif.Photo.DateTimeOriginal", "Ascii", 20, "2021:02:18 19:55:41"},
         {"Exif.Photo.DateTimeDigitized", "Ascii", 20, "2021:02:18 19:55:41"},
         {"Exif.Photo.ExposureBiasValue", "SRational", 1, "0 EV"},
         {"Exif.Photo.Flash", "Short", 1, "No, compulsory"},
         {"Exif.Sony1.LongExposureNoiseReduction", "Long", 1, "Off"},
         {"Exif.Sony1.FlashExposureComp", "SRational", 1, "0 EV"},
         {"Exif.Sony1.FlashAction", "Long", 1, "Did not fire"},
         {"Exif.Sony1.ExposureStandardAdjustment", "SRational", 1, "0.0"},
         {"Exif.Sony1.ExposureMode", "Short", 1, "Manual"},
         {"Exif.Sony1.FlashLevel", "SShort", 1, "Normal"},
         {"Exif.Photo.FlashpixVersion", "Undefined", 4, "1.00"},
         {"Exif.Photo.ExposureMode", "Short", 1, "Manual"},
         {"Xmp.xmp.Rating", "XmpText", 1, "0"},
     },
     ""},
    {"issue_1503",
     "Reagan.jxl",
     Print::pa,
     {"Date/i"},
     {},
     {
         {"Exif.Image.DateTime", "Ascii", 20, "2016:09:13 11:58:16"},
         {"Exif.Photo.DateTimeOriginal", "Ascii", 20, "2004:06:21 23:37:53"},
         {"Exif.Photo.DateTimeDigitized", "Ascii", 20, "2004:06:21 23:37:53"},
         {"Xmp.xmp.ModifyDate", "XmpText", 25, "2016-09-13T11:58:16+01:00"},
         {"Xmp.xmp.CreateDate", "XmpText", 25, "2004-06-21T23:37:53+01:00"},
         {"Xmp.xmp.MetadataDate", "XmpText", 25, "2016-09-13T11:58:16+01:00"},
         {"Xmp.photoshop.DateCreated", "XmpText", 10, "2004-06-21"},
     },
     ""},
#endif
};

class DecodedValues : public ::testing::TestWithParam<DecodedFile> {};
}  // namespace

TEST_P(DecodedValues, matchWhatExiv2Printed) {
  const auto& f = GetParam();
  LogCapture log;
  EXPECT_EQ(decoded(f), expected(f));
  if (f.log) {
    EXPECT_EQ(log.text(), f.log);
  }
}

INSTANTIATE_TEST_SUITE_P(Decoded, DecodedValues, ::testing::ValuesIn(decodedFiles),
                         [](const auto& info) { return std::string(info.param.name); });
