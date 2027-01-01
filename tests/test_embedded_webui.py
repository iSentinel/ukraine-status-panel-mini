#!/usr/bin/env python3
"""Reject stale embedded pages and stale browser cache identifiers."""
import contextlib
import io
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import gzip_webui as generator


class EmbeddedWebUiTests(unittest.TestCase):
    def test_repository_pages(self):
        self.assertEqual(generator.check(), 0)

    def test_stale_source_and_etag(self):
        original = generator.ROOT
        with tempfile.TemporaryDirectory() as tmp:
            try:
                generator.ROOT = Path(tmp)
                shutil.copytree(ROOT / "src", generator.ROOT / "src")
                for (src, name, _), stored in generator.STORED_PAGES:
                    html = generator.ROOT / "src" / src
                    header = generator.ROOT / "src" / stored
                    with self.subTest(page=src), contextlib.redirect_stdout(io.StringIO()):
                        html.write_bytes(html.read_bytes() + b"\n<!-- regression -->")
                        self.assertEqual(generator.check(), 1)
                        generator.main()
                        self.assertEqual(generator.check(), 0)
                        header.write_text(header.read_text().replace(
                            f"{name}_ETAG ", "WRONG_ETAG ", 1))
                        self.assertEqual(generator.check(), 1)
                        generator.main()
            finally:
                generator.ROOT = original

    def test_check_reads_the_settings_page(self):
        """A wrong marker in the settings page is found without a build."""
        original = generator.ROOT
        with tempfile.TemporaryDirectory() as tmp:
            try:
                generator.ROOT = Path(tmp)
                shutil.copytree(ROOT / "src", generator.ROOT / "src")
                html = generator.ROOT / "src" / generator.SETTINGS_PAGE[0]
                html.write_bytes(html.read_bytes() + b"\n<!--@endif-->\n")
                with self.assertRaisesRegex(ValueError, "@endif without @if"):
                    generator.check()
            finally:
                generator.ROOT = original

    def make_page(self, page: bytes, shared: bytes = b"") -> bytes:
        """Served text of a made-up page src/page.html with a shared
        file src/web/shared.js, built in a temporary folder."""
        original = generator.ROOT
        with tempfile.TemporaryDirectory() as tmp:
            try:
                generator.ROOT = Path(tmp)
                (generator.ROOT / "src/web").mkdir(parents=True)
                (generator.ROOT / "src/page.html").write_bytes(page)
                (generator.ROOT / "src/web/shared.js").write_bytes(shared)
                return generator.source("page.html")
            finally:
                generator.ROOT = original

    def test_comment_lines_left_out(self):
        """Comment-only script lines go, also in an included file; code
        with a comment after it, HTML text and other scripts stay."""
        served = self.make_page(
            b"<p>\n// HTML text, not a script\n</p>\n"
            b"<script>\n"
            b"  // Explains the next line.\n"
            b"var url='https://example.org/'; // kept: after code\n"
            b"//@include web/shared.js\n"
            b"</script>\n"
            b"<script type=\"application/json\">\n// kept\n</script>\n",
            shared=b"// shared comment\nvar shared=1;\n",
        )
        self.assertEqual(
            served,
            b"<p>\n// HTML text, not a script\n</p>\n"
            b"<script>\n"
            b"var url='https://example.org/'; // kept: after code\n"
            b"var shared=1;\n"
            b"</script>\n"
            b"<script type=\"application/json\">\n// kept\n</script>\n",
        )

    def test_unsupported_script_text(self):
        """A template string, a continued string line or the end of a
        /* ... */ block on a comment-looking line stops the build, also
        when it comes from an included file."""
        cases = [
            (b"<script>\nvar a=`x\n// y`;\n</script>\n", b""),
            (b"<script>\nvar a='x\\\n// y';\n</script>\n", b""),
            (b"<script>\n//@include web/shared.js\n</script>\n", b"var a=`x`;\n"),
            (b"<script>\n/* block\n// x */ code();\n</script>\n", b""),
        ]
        for page, shared in cases:
            with self.subTest(page=page, shared=shared):
                with self.assertRaises(ValueError):
                    self.make_page(page, shared)

    def test_deterministic_output(self):
        """Two runs write the same header, with the ETag of the served text."""
        original = generator.ROOT
        with tempfile.TemporaryDirectory() as tmp:
            try:
                generator.ROOT = Path(tmp)
                shutil.copytree(ROOT / "src", generator.ROOT / "src")
                header = generator.ROOT / "src" / generator.LOADER_HEADER
                with contextlib.redirect_stdout(io.StringIO()):
                    generator.main()
                    first = header.read_bytes()
                    generator.main()
                    self.assertEqual(header.read_bytes(), first)
                    self.assertEqual(generator.check(), 0)
                src, name, _ = generator.LOADER_PAGE
                served = generator.source(src)
                self.assertIn(generator.etag_line(name, served).encode(), first)
            finally:
                generator.ROOT = original

if __name__ == "__main__":
    unittest.main(verbosity=2)
