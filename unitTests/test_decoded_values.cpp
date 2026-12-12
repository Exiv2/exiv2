// SPDX-License-Identifier: GPL-2.0-or-later

// Values decoded from sample files, mostly lens names and makernote fields.
// These used to be Python system tests that ran "exiv2 -pa --grep ..." or
// "exiv2 -pa -K ..." and compared the output. The selection works like
// those options, and each row is what -pa printed: key, type, count and the
// interpreted value. Tests run with -q did not compare warnings and still
// do not.

#include <exiv2/error.hpp>
#include <exiv2/image.hpp>

#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "unittest_utils.hpp"

using namespace Exiv2;

namespace {
//! Which metadata the exiv2 command printed
enum class Scope {
  exif,  //!< -pt
  all,   //!< -pa: Exif, IPTC and XMP
};

struct Row {
  const char* key;
  const char* type;
  size_t count;
  const char* value;  //!< Metadatum::print()
};

struct DecodedFile {
  const char* name;  //!< test name, the issue or PR
  const char* file;  //!< file in test/data
  Scope scope;
  std::vector<std::string> greps;  //!< like exiv2 --grep: POSIX basic regex, "/i" ignores case
  std::vector<std::string> keys;   //!< like exiv2 -K: exact keys
  std::vector<Row> rows;
  const char* log;  //!< if set, the warnings and errors the library must log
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
std::string format(const std::string& key, const std::string& type, size_t count, const std::string& value) {
  std::ostringstream os;
  os << key << " | " << type << " | " << count << " | " << value << "\n";
  return os.str();
}

std::string expected(const DecodedFile& f) {
  std::string s;
  for (const auto& row : f.rows)
    s += format(row.key, row.type, row.count, row.value);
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
    if (!selected(md) || md.tagName().starts_with("0x"))
      return;
    std::string type = md.typeName() ? md.typeName() : "";
    s += format(md.key(), type, md.count(), md.print(&exifData));
  };
  for (const auto& md : exifData)
    add(md);
  if (f.scope == Scope::all) {
    for (const auto& md : image->iptcData())
      add(md);
    for (const auto& md : image->xmpData())
      add(md);
  }
  return s;
}

const std::vector<DecodedFile> decodedFiles = {
    {"issue_1069",
     "Tamron_SP_35mm_f1.4_Di_USD_F045.exv",
     Scope::all,
     {"lensid/i"},
     {},
     {{"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Tamron SP 35mm f/1.4 Di USD"}},
     ""},
    {"issue_1078",
     "Tokina_atx-i_11-16mm_F2.8_CF.exv",
     Scope::all,
     {"lensid/i"},
     {},
     {{"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Tokina atx-i 11-16mm F2.8 CF"}},
     ""},
    {"issue_1208",
     "exiv2-issue1208.exv",
     Scope::all,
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
     Scope::all,
     {},
     {"Exif.OlympusEq.LensType"},
     {{"Exif.OlympusEq.LensType", "Byte", 6, "Olympus M.Zuiko Digital ED 12-45mm F4.0 Pro"}},
     ""},
    {"issue_1782",
     "issue_1782_canon_lens_sigma_30mm_f1.4_DC_DN_C.exv",
     Scope::all,
     {"LensType"},
     {},
     {{"Exif.CanonCs.LensType", "Short", 1, "Sigma 30mm f/1.4 DC DN | C"},
      {"Exif.CanonFi.RFLensType", "SShort", 1, "n/a"}},
     ""},
    {"issue_2126",
     "test_issue_2126.exv",
     Scope::all,
     {},
     {"Exif.Olympus2.CameraID"},
     {{"Exif.Olympus2.CameraID", "Undefined", 32, "OM SYSTEM CAMERA               "}},
     nullptr},
    {"issue_2542",
     "poc_2542.exv",
     Scope::all,
     {},
     {"Exif.Olympus2.CameraID"},
     {{"Exif.Olympus2.CameraID", "Undefined", 32, "OLYMPUS DIGITAL CAMERA         "}},
     nullptr},
    {"issue_598",
     "Tamron_SP70-300_F4-5.6_Di_VC_USD_A030.exv",
     Scope::all,
     {"lensid/i"},
     {},
     {{"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Tamron SP 70-300mm F/4-5.6 Di VC USD"}},
     ""},
    {"issue_743",
     "issue_743.exv",
     Scope::all,
     {"lensid/i"},
     {},
     {{"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Sigma 24-70mm F2.8 DG OS HSM Art"}},
     ""},
    {"issue_990",
     "test_issue_990.exv",
     Scope::all,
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
     Scope::all,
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
     Scope::all,
     {},
     {"Exif.OlympusEq.LensType"},
     {{"Exif.OlympusEq.LensType", "Byte", 6, "Olympus M.Zuiko Digital ED 17mm F1.2 Pro"}},
     "Warning: Directory OlympusCs, entry 0x0101: Strip 0 is outside of the data area; ignored.\n"},
    {"pr_1384",
     "pr_1384.exv",
     Scope::all,
     {"ColorMatrix/i"},
     {},
     {{"Exif.Image.ColorMatrix1", "SRational", 9,
       "10236/10000 -4532/10000 397/10000 -3403/10000 10623/10000 3223/10000 -242/10000 968/10000 8530/10000"},
      {"Exif.Image.ColorMatrix2", "SRational", 9,
       "8695/10000 -2558/10000 -648/10000 -5015/10000 12711/10000 2575/10000 -1279/10000 2215/10000 7514/10000"}},
     ""},
    {"pr_1409",
     "exiv2-pr1409.exv",
     Scope::all,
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
     Scope::all,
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
     Scope::all,
     {"LensType"},
     {},
     {{"Exif.CanonCs.LensType", "Short", 1,
       "Tamron 100-400mm f/4.5-6.3 Di VC USD + 2x *OR* Canon EF 100-400mm f/4.5-5.6L IS II USM + 2x"}},
     ""},
    {"pr_1691",
     "Tamron_SP_24-70mm_F2.8_Di_VC_USD_G2_0E.exv",
     Scope::all,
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
     Scope::all,
     {"SonyMisc1"},
     {},
     {{"Exif.SonyMisc1.CameraTemperature", "SByte", 1, "26 °C"}},
     ""},
    {"pr_1808",
     "exiv2-SonyDSC-HX60V.exv",
     Scope::all,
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
     Scope::all,
     {"lensid/i"},
     {},
     {{"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Sigma 12-24mm F4 DG HSM | A"}},
     ""},
    {"pr_2072",
     "Tokina_ATX-i_11-20mm_F2.8_CF.exv",
     Scope::all,
     {"lensid/i"},
     {},
     {{"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Tokina ATX-i 11-20mm F2.8 CF"}},
     ""},
    {"pr_2073",
     "Tokina_AT-X_14-20_F2_PRO_DX.exv",
     Scope::all,
     {"lensid/i"},
     {},
     {{"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Tokina AT-X 14-20 F2 PRO DX (AF 14-20mm f/2)"}},
     ""},
    {"pr_317",
     "exiv2-pr317.exv",
     Scope::all,
     {"model/i"},
     {},
     {{"Exif.Image.Model", "Ascii", 15, "Canon EOS M100"},
      {"Exif.Canon.ModelID", "Long", 1, "EOS M100"},
      {"Exif.Photo.LensModel", "Ascii", 29, "EF-M15-45mm f/3.5-6.3 IS STM"}},
     ""},
    {"pr_906",
     "exiv2-pr906.exv",
     Scope::all,
     {"Sony2Fp"},
     {},
     {{"Exif.Sony2Fp.AmbientTemperature", "SByte", 1, "19 °C"},
      {"Exif.Sony2Fp.FocusMode", "Byte", 1, "DMF"},
      {"Exif.Sony2Fp.AFAreaMode", "Byte", 1, "Expanded Flexible Spot"},
      {"Exif.Sony2Fp.FocusPosition2", "Byte", 1, "140"}},
     ""},
    {"pr_9320",
     "pr_9320.jpg",
     Scope::all,
     {},
     {"Exif.Canon.SerialNumber"},
     {{"Exif.Canon.SerialNumber", "Ascii", 6, "bogus"}},
     ""},
    {"pr_992",
     "Sigma_APO_MACRO_180_F3.5_EX_DG_HSM.exv",
     Scope::all,
     {"lensid/i"},
     {},
     {{"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Sigma APO Macro 180mm F3.5 EX DG HSM"}},
     ""},
    {"redmine_issue_1024",
     "exiv2-bug1024.exv",
     Scope::all,
     {"gpsl/i"},
     {},
     {{"Exif.GPSInfo.GPSLatitudeRef", "Ascii", 2, "North"},
      {"Exif.GPSInfo.GPSLatitude", "Rational", 3, "52 deg 3' 49.02\""},
      {"Exif.GPSInfo.GPSLongitudeRef", "Ascii", 2, "East"},
      {"Exif.GPSInfo.GPSLongitude", "Rational", 3, "1 deg 13' 49.16\""}},
     ""},
    {"redmine_issue_1026",
     "exiv2-bug1026.jpg",
     Scope::all,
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
     Scope::all,
     {"PageNumber"},
     {},
     {{"Exif.Image.PageNumber", "Short", 2, "0 1"}},
     nullptr},
    {"redmine_issue_1062",
     "exiv2-bug1062.jpg",
     Scope::all,
     {"zone"},
     {},
     {{"Exif.NikonWt.Timezone", "SShort", 1, "UTC -06:00"}},
     ""},
    {"redmine_issue_1140",
     "exiv2-bug1140.exv",
     Scope::all,
     {"Lens"},
     {},
     {{"Exif.CanonCs.LensType", "Short", 1, "Canon EF-S 24mm f/2.8 STM"},
      {"Exif.CanonCs.Lens", "Short", 3, "24.0 mm"},
      {"Exif.CanonCf.LensAFStopButton", "Short", 1, "2304"},
      {"Exif.Canon.LensModel", "Ascii", 64, ""}},
     ""},
    {"redmine_issue_1166",
     "exiv2-bug1166.exv",
     Scope::all,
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
     Scope::all,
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
     Scope::all,
     {"Bar"},
     {},
     {{"Exif.Nikon3.BarometerInfo", "Undefined", 12, "1583"}},
     ""},
    {"redmine_issue_1348",
     "exiv2-bug1348.exv",
     Scope::all,
     {"lensidnumber/i"},
     {},
     {{"Exif.NikonLd3.LensIDNumber", "Byte", 1, "Tamron SP AF 150-600mm F/5-6.3 Di VC USD G2"}},
     ""},
    {"redmine_issue_876",
     "exiv2-bug876.jpg",
     Scope::exif,
     {"Model"},
     {},
     {{"Exif.Image.Model", "Ascii", 13, "Canon EOS 6D"},
      {"Exif.Canon.ModelID", "Long", 1, "EOS 6D"},
      {"Exif.Canon.LensModel", "Ascii", 74, "EF35mm f/2 IS USM"}},
     ""},
    {"issue_646",
     "_DSC8437.exv",
     Scope::all,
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
     Scope::all,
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
     Scope::all,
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
     Scope::all,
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
     Scope::all,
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
