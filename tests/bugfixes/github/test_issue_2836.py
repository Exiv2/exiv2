# -*- coding: utf-8 -*-

import os
import shutil

from system_tests import CaseMeta, path


class ModifyEmptyValueAfterType(metaclass=CaseMeta):
    """A type followed only by white space is an empty value for the types
    whose value is optional, as written by exiv2 -PVk for an empty tag."""

    url = "https://github.com/Exiv2/exiv2/issues/2836"

    original_file = path("$data_path/exiv2-empty.jpg")
    filename = path("$tmp_path/issue_2836.jpg")

    commands = [
        "$exiv2 -m- $filename",
        "$exiv2 -pa -K Exif.Photo.LensMake -K Xmp.xmp.Label $filename",
        "$exiv2 -m- $filename",
    ]
    stdin = [
        "set Exif.Photo.LensMake                          Ascii      \n"
        "set Xmp.xmp.Label                                XmpText\t\n",
        None,
        "set Exif.Photo.Flash                             Short      \n",
    ]
    stdout = [
        "",
        """Exif.Photo.LensMake                          Ascii       1  
Xmp.xmp.Label                                XmpText     0  
""",
        """Usage: exiv2 [ option [ arg ] ]+ [ action ] file ...

Image metadata manipulation tool.
""",
    ]
    stderr = [
        "",
        "",
        """-, line 1: Invalid command line 
exiv2: Error parsing -m option arguments
""",
    ]
    retval = [0, 0, 1]

    def setUp(self):
        shutil.copyfile(self.original_file, self.filename)

    def tearDown(self):
        os.remove(self.filename)
