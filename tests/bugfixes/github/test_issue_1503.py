# -*- coding: utf-8 -*-

import system_tests
import unittest

# test needs system_tests.BT.vv['enable_bmff']=1
bSkip = system_tests.BT.verbose_version().get("enable_bmff") != "1"
if bSkip:
    raise unittest.SkipTest("*** requires enable_bmff=1 ***")


class issue_1503_jxl_bmff(metaclass=system_tests.CaseMeta):
    url = "https://github.com/Exiv2/exiv2/issue/1503"
    filename = "$data_path/Reagan.jxl"
    # -pS and -g are checked by unitTests/test_print_structure.cpp and
    # test_decoded_values.cpp
    commands = ["$exiv2 $filename"]
    retval = [0] * len(commands)
    stderr = [""] * len(commands)
    stdin = [""] * len(commands)
    stdout = [
        """File name       : $filename
File size       : 32892 Bytes
MIME type       : image/jxl
Image size      : 200 x 130
Thumbnail       : image/jpeg, 4196 Bytes
Camera make     : NIKON CORPORATION
Camera model    : NIKON D1X
Image timestamp : 2004:06:21 23:37:53
File number     : 
Exposure time   : 1/125 s
Aperture        : F5
Exposure bias   : +1/3 EV
Flash           : No flash
Flash bias      : 
Focal length    : 42.0 mm
Subject distance: 
ISO speed       : 
Exposure mode   : Manual
Metering mode   : Center weighted average
Macro mode      : 
Image quality   : 
White balance   : Manual
Copyright       : 
Exif comment    : 

""",
    ]
