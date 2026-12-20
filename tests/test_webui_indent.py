"""Regression checks for settings page script packing."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from gzip_webui import script_without_comments, without_parts  # noqa: E402


class ScriptIndent(unittest.TestCase):
    def test_only_standalone_source_notes_are_removed(self):
        kept = [b"<!-- ordinary -->", b"/* regular */", b"<!--@note a -->text",
                b"/*@note x */ body {} /* end */", b"<!--@note x --><p>ok</p>"]
        notes = [b"  <!--@note text -->", b"/*@note color */"]
        page = b"\n".join(notes + kept)
        self.assertEqual(without_parts("webui.html", page, set()), b"\n".join(kept))

    def test_keep_newlines_and_literals(self):
        raw = (b"  // note\n  return\n\t'  two spaces  ';\n"
               b"  const re = /  a/;\n    x ++;\n")
        expected = b"return\n'  two spaces  ';\nconst re = /  a/;\nx ++;\n"
        self.assertEqual(script_without_comments("webui.html", raw), expected)

    def test_other_pages_keep_indent(self):
        raw = b"  let x = 1;\n\tx++;\n"
        self.assertEqual(script_without_comments("loader/loader.html", raw), raw)

    def test_multiline_literals_still_stop_the_build(self):
        for raw in (b"const s = `a\n  b`;", b"const s = 'a\\\n  b';"):
            with self.subTest(raw=raw), self.assertRaises(ValueError):
                script_without_comments("webui.html", raw)


if __name__ == "__main__":
    unittest.main()
