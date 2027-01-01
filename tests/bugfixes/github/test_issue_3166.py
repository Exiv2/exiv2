# -*- coding: utf-8 -*-

from pathlib import Path
import struct
import subprocess
import tempfile
import unittest

import system_tests


@unittest.skipUnless(
    system_tests.BT.verbose_version().get("enable_video") == "1",
    "Nikon video regressions require video support",
)
class NikonVideoMetadata(unittest.TestCase):
    """Read synthetic Nikon MP4 metadata without footage or an XMP toolkit."""

    @staticmethod
    def atom(kind, data):
        """Encode an ordinary bounded atom for the metadata-only movie."""
        return struct.pack(">I4s", len(data) + 8, kind.encode("ascii")) + data

    def test_malformed_record_rejects(self):
        """Check the CLI exit status and empty stdout when a Nikon record is truncated."""
        malformed = struct.pack(">IHH", 2, 2, 100) + b"x"
        data = self.atom("ftyp", b"mp42\0\0\0\1mp42") + self.atom("free", bytes(128)) + self.atom(
            "moov", self.atom("udta", self.atom("NCDT", self.atom("NCTG", malformed)))
        )
        with tempfile.TemporaryDirectory(prefix="exiv2-3166-") as directory:
            path = Path(directory) / "synthetic.mp4"
            path.write_bytes(data)
            result = subprocess.run(
                [system_tests.exiv2, "-pa", str(path)], capture_output=True,
                text=True, check=False, timeout=30,
            )
        self.assertEqual(1, result.returncode, result.stderr)
        self.assertEqual("", result.stdout)
