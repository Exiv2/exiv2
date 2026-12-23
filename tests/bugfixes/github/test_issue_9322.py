# -*- coding: utf-8 -*-

from system_tests import CaseMeta, path


class XmpDeeplyNestedStackOverflow(metaclass=CaseMeta):
    """
    Regression test for the bug described in:
    https://github.com/Exiv2/exiv2/issues/9322

    A deeply nested XMP packet (a long rdf:parseType="Resource" chain) recursed
    without bound in the third-party xmpsdk RDF parser, overflowing the call
    stack and crashing on reduced-stack configurations. The XML validator now
    caps XMP nesting at a stack-safe depth, so an over-deep packet is rejected
    cleanly instead of crashing.
    """

    url = "https://github.com/Exiv2/exiv2/issues/9322"

    filename = path("$data_path/issue_9322_poc.xmp")
    commands = ["$exiv2 -Ph $filename"]

    stderr = [
        """Error: XMP Toolkit error 201: Error in XMLValidator
Warning: Failed to decode XMP metadata.
"""
    ]
    retval = [0]

    def compare_stdout(self, i, command, got_stdout, expected_stdout):
        """We don't care about the stdout, just don't crash"""
