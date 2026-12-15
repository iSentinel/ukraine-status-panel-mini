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
                html = generator.ROOT / "src/webui.html"
                header = generator.ROOT / "src/webui.h"
                with contextlib.redirect_stdout(io.StringIO()):
                    html.write_bytes(html.read_bytes() + b"\n<!-- regression -->")
                    self.assertEqual(generator.check(), 1)
                    generator.main()
                    self.assertEqual(generator.check(), 0)
                    header.write_text(header.read_text().replace(
                        'WEBUI_HTML_GZ_ETAG ', 'WRONG_ETAG ', 1))
                    self.assertEqual(generator.check(), 1)
            finally:
                generator.ROOT = original


if __name__ == "__main__":
    unittest.main(verbosity=2)
