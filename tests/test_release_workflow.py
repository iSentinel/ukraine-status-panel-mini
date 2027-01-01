#!/usr/bin/env python3
"""Check that the release workflow signs the release files.

.github/workflows/release.yml must ask GitHub for signed records
(attestations) of every file named in SHA256SUMS, with a pinned version
of actions/attest, after all checks and before the tag and the release
are made (docs/BUILD.md, "Checking a release file"). The release must
stay a draft until its downloaded files are compared with SHA256SUMS.
Plain text checks:
no YAML reader is needed. Run from any folder:

    python3 tests/test_release_workflow.py
"""
import re
import unittest
from pathlib import Path

WORKFLOW = (Path(__file__).resolve().parents[1]
            / ".github" / "workflows" / "release.yml")


class ReleaseSigningTests(unittest.TestCase):
    def setUp(self):
        self.text = WORKFLOW.read_text(encoding="utf-8")

    def position(self, step):
        """Where the step named `step` starts in the workflow."""
        found = self.text.find(f"- name: {step}")
        self.assertGreaterEqual(found, 0, f"no step {step!r}")
        return found

    def test_permissions_for_signing(self):
        for line in ("id-token: write", "attestations: write"):
            self.assertRegex(self.text, rf"(?m)^  {line}$")

    def test_pinned_action(self):
        # A full commit id, so a moved tag cannot change what runs.
        self.assertRegex(self.text, r"uses: actions/attest@[0-9a-f]{40}\b")

    def test_every_release_file_is_signed(self):
        self.assertIn("subject-checksums: ${{ env.RELEASE_DIR }}/SHA256SUMS",
                      self.text)
        self.assertIn('echo "RELEASE_DIR=firmware/${VERSION#v}"', self.text)

    def test_signed_after_checks_and_before_the_tag(self):
        sign = self.position("Sign the release files")
        self.assertLess(self.position("Run the host tests"), sign)
        self.assertLess(self.position("Check the release files"), sign)
        self.assertLess(sign, self.position("Put the tag on the checked commit"))
        self.assertLess(sign, self.position("Create the release"))

    def test_only_main_is_released(self):
        # Started by hand: only from main. Started by a tag: the commit
        # must be on main. Both before anything is signed.
        self.assertIn('[ "$GITHUB_REF_NAME" != "main" ]', self.text)
        guard = self.text.find('git merge-base --is-ancestor "$GITHUB_SHA"')
        self.assertGreaterEqual(guard, 0)
        self.assertLess(guard, self.position("Sign the release files"))
        self.assertLess(self.position("Check where the tag goes"),
                        self.position("Sign the release files"))

    def test_published_only_after_the_files_are_compared(self):
        # The release is a draft until its downloaded files match
        # SHA256SUMS (light part of audit A05).
        create = self.position("Create the release")
        check = self.position("Check the uploaded files")
        publish = self.position("Publish the release")
        self.assertLess(create, check)
        self.assertLess(check, publish)
        self.assertIn("--draft \\\n", self.text[create:check])
        self.assertIn('gh release download "v$version"',
                      self.text[check:publish])
        self.assertIn("tools/check_published_release.py",
                      self.text[check:publish])
        self.assertIn('files+=("$dir/TESTED.json")',
                      self.text[create:check])
        self.assertIn('elf="$dir/usp-mini-$version-elf.zip"\n',
                      self.text[create:check])
        self.assertIn("--draft=false", self.text[publish:])
        self.assertEqual(self.text.count("--draft=false"), 1)

    def test_folder_set_before_signing(self):
        folder = re.search(r"RELEASE_DIR=", self.text).start()
        self.assertLess(folder, self.position("Sign the release files"))


if __name__ == "__main__":
    unittest.main(verbosity=2)
