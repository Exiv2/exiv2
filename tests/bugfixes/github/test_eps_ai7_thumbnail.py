# -*- coding: utf-8 -*-

import os

from system_tests import CaseMeta, path


def _ai7_thumbnail():
    # 1x1, depth 8: 256-entry RGB colour table plus one palette index.
    hex_data = (bytes(768) + b"\x00").hex()
    lines = ["%AI7_Thumbnail: 1 1 8", "%%BeginData: %d Hex" % len(hex_data)]
    lines += ["%" + hex_data[i : i + 64] for i in range(0, len(hex_data), 64)]
    lines.append("%%EndData")
    return lines


class DuplicateAi7Thumbnail(metaclass=CaseMeta):
    """A second %AI7_Thumbnail comment must not corrupt the first thumbnail.

    The position of %AI7_Thumbnail used to be overwritten by a later
    thumbnail comment while the position of %%EndData kept the first
    value, so the native preview size underflowed to roughly 4 GiB and
    the preview was lost.
    """

    filename = path("$tmp_path/eps_ai7_thumbnail.eps")

    commands = ["$exiv2 -pp $filename"]
    stdout = ["Preview 1: image/x-portable-anymap, 1x1 pixels, 14 bytes\n"]
    stderr = [""]
    retval = [0]

    def setUp(self):
        lines = ["%!PS-Adobe-3.0 EPSF-3.0", "%%BoundingBox: 0 0 10 10"]
        lines += _ai7_thumbnail()
        # Second thumbnail header after the first %%EndData, before
        # %%EndComments. Its data section is never terminated.
        lines += _ai7_thumbnail()[:-1]
        lines += [
            "%%EndComments",
            "%%Page: 1 1",
            "%%BeginPageSetup",
            "%%EndPageSetup",
            "%%PageTrailer",
            "%%EOF",
        ]
        with open(self.filename, "w") as f:
            f.write("\n".join(lines) + "\n")

    def tearDown(self):
        os.remove(self.filename)
