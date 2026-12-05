"""Exercise fail-closed script paths with mocked Apple tools, not fake trust claims.

The macOS CI job separately runs the real codesign/stapler checks and verifies the
archive after extraction. These tests need only Python and bash on Linux/macOS.
"""
from pathlib import Path
import json
import os
import subprocess
import tempfile
import unittest


SCRIPTS = Path(__file__).resolve().parents[1] / "scripts"
SUBMISSION_ID = "11111111-1111-4111-8111-111111111111"
MOCK_TOOL = r'''#!/usr/bin/env python3
import json, os, pathlib, sys
name = pathlib.Path(sys.argv[0]).name
args = sys.argv[1:]
with open(os.environ["AMP_TEST_LOG"], "a") as log:
    log.write(json.dumps([name, *args]) + "\n")
if name == "uname":
    print("Darwin")
elif name == "codesign":
    if "--verify" in args and os.environ.get("AMP_TEST_BAD_BUNDLE", "<none>") in args[-1]:
        print("code or signature modified", file=sys.stderr)
        sys.exit(1)
    if "--display" in args:
        print("Authority=Developer ID Application: Test Identity" if os.environ.get("AMP_TEST_DEVELOPER_ID") else "Signature=adhoc", file=sys.stderr)
elif name == "xattr":
    if os.environ.get("AMP_TEST_QUARANTINE"):
        print("0083;download")
    else:
        sys.exit(1)
elif name == "xcrun":
    if args[0] == "--find":
        print("/mock/" + args[1])
    elif args[:2] == ["notarytool", "submit"]:
        print(json.dumps({"id": os.environ.get("AMP_TEST_SUBMISSION_ID", "11111111-1111-4111-8111-111111111111")}))
    elif args[:2] == ["notarytool", "wait"]:
        if os.environ.get("AMP_TEST_WAIT_EXIT"):
            sys.exit(int(os.environ["AMP_TEST_WAIT_EXIT"]))
        print(json.dumps({"id": args[2], "status": os.environ.get("AMP_TEST_NOTARY_STATUS", "Invalid")}))
    elif args[:2] == ["notarytool", "info"]:
        print(json.dumps({"id": args[2], "status": os.environ.get("AMP_TEST_NOTARY_STATUS", "Invalid")}))
    elif args[:2] == ["notarytool", "log"]:
        if os.environ.get("AMP_TEST_NOTARY_STATUS") == "In Progress":
            print("Submission log is not available yet", file=sys.stderr)
            sys.exit(69)
        pathlib.Path(args[-1]).write_text(json.dumps({"jobId": args[2], "status": os.environ.get("AMP_TEST_NOTARY_STATUS", "Invalid")}))
'''


class MacDistributionTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="amp-distribution-test-")
        self.root = Path(self.temporary.name)
        self.source = self.root / "build"
        self.source.mkdir()
        self.log = self.root / "tool-log.jsonl"
        self.bin = self.root / "bin"
        self.bin.mkdir()
        for name in ("uname", "codesign", "plutil", "xattr", "ditto", "xcrun"):
            tool = self.bin / name
            tool.write_text(MOCK_TOOL)
            tool.chmod(0o755)
        self.env = {key: value for key, value in os.environ.items()
                    if not key.startswith("AMP_MACOS_") and not key.startswith("AMP_TEST_")}
        self.env.update(PATH=str(self.bin) + os.pathsep + os.environ["PATH"],
                        AMP_TEST_LOG=str(self.log))
        for product in ("Live", "Studio"):
            for extension in ("component", "vst3"):
                bundle = self.source / f"Amp Playground {product}.{extension}"
                (bundle / "Contents").mkdir(parents=True)
                (bundle / "Contents/Info.plist").write_text("mock metadata")

    def tearDown(self):
        self.temporary.cleanup()

    def run_script(self, name, *args):
        return subprocess.run(["bash", str(SCRIPTS / name), *map(str, args)],
                              env=self.env, capture_output=True, text=True)

    def calls(self):
        return [json.loads(line) for line in self.log.read_text().splitlines()] if self.log.exists() else []

    def signing_env(self):
        self.env.update(AMP_MACOS_SIGN_IDENTITY="Developer ID Application: Test Identity",
                        AMP_MACOS_NOTARY_PROFILE="test-profile", AMP_TEST_DEVELOPER_ID="1")

    def test_invalid_last_bundle_prevents_any_install(self):
        self.env.update(AMP_TEST_BAD_BUNDLE="Studio.vst3", AMP_TEST_QUARANTINE="1")
        result = self.run_script("install-macos.sh", self.source)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Nothing was installed", result.stderr)
        self.assertIn("Download quarantine: present", result.stdout)
        self.assertFalse(any(call[0] == "ditto" for call in self.calls()))
        self.assertFalse(any(call[0] == "xattr" and "-d" in call for call in self.calls()))
        self.assertFalse(any(call[0] == "codesign" and "--sign" in call for call in self.calls()))

    def test_duplicate_source_bundle_is_not_chosen_arbitrarily(self):
        duplicate = self.source / "old/Amp Playground Live.component"
        duplicate.mkdir(parents=True)
        result = self.run_script("install-macos.sh", self.source)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("found 2", result.stderr)
        self.assertFalse(any(call[0] in ("codesign", "ditto") for call in self.calls()))

    def test_missing_credentials_cannot_sign_or_submit(self):
        result = self.run_script("sign-notarize-macos.sh", self.source)
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(any(call[0] in ("codesign", "ditto", "xcrun") for call in self.calls()))

    def test_rejected_notarization_never_staples(self):
        self.signing_env()
        result = self.run_script("sign-notarize-macos.sh", self.source)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("did not accept", result.stderr)
        self.assertFalse(any(call[:3] == ["xcrun", "stapler", "staple"] for call in self.calls()))
        report = json.loads((self.source / "validation/macos-notary-submission.json").read_text())
        self.assertEqual(report["id"], SUBMISSION_ID)

    def test_accepted_notarization_requires_each_bundle_ticket(self):
        self.signing_env()
        self.env["AMP_TEST_NOTARY_STATUS"] = "Accepted"
        result = self.run_script("sign-notarize-macos.sh", self.source)
        self.assertEqual(result.returncode, 0, result.stderr)
        calls = self.calls()
        self.assertEqual(sum(call[:3] == ["xcrun", "stapler", "staple"] for call in calls), 4)
        self.assertEqual(sum(call[:3] == ["xcrun", "stapler", "validate"] for call in calls), 4)
        self.assertEqual(sum(call[0] == "codesign" and "--sign" in call for call in calls), 4)
        submit = next(call for call in calls if call[:3] == ["xcrun", "notarytool", "submit"])
        self.assertIn("--no-wait", submit)
        self.assertNotIn("--wait", submit)
        wait = next(call for call in calls if call[:3] == ["xcrun", "notarytool", "wait"])
        self.assertEqual(wait[3], SUBMISSION_ID)
        self.assertEqual(wait[wait.index("--timeout") + 1], "15m")
        self.assertIn(SUBMISSION_ID, result.stdout)

    def test_timed_out_wait_retains_id_and_status_without_stapling_or_resubmitting(self):
        self.signing_env()
        self.env.update(AMP_TEST_WAIT_EXIT="75", AMP_TEST_NOTARY_STATUS="In Progress")
        result = self.run_script("sign-notarize-macos.sh", self.source)
        self.assertEqual(result.returncode, 75, result.stderr)
        self.assertIn(SUBMISSION_ID, result.stdout)
        self.assertIn("timed out", result.stderr)
        reports = self.source / "validation"
        self.assertEqual(json.loads((reports / "macos-notary-submission.json").read_text())["id"], SUBMISSION_ID)
        self.assertEqual(json.loads((reports / "macos-notary-info.json").read_text()),
                         {"id": SUBMISSION_ID, "status": "In Progress"})
        calls = self.calls()
        self.assertEqual(sum(call[:3] == ["xcrun", "notarytool", "submit"] for call in calls), 1)
        self.assertFalse(any(call[:2] == ["xcrun", "stapler"] for call in calls))

    def test_invalid_submission_uuid_never_waits_or_staples(self):
        self.signing_env()
        self.env["AMP_TEST_SUBMISSION_ID"] = "not-a-submission-id"
        result = self.run_script("sign-notarize-macos.sh", self.source)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("valid submission UUID", result.stderr)
        self.assertFalse(any(call[:3] == ["xcrun", "notarytool", "wait"] for call in self.calls()))
        self.assertFalse(any(call[:2] == ["xcrun", "stapler"] for call in self.calls()))

    def test_ad_hoc_identity_never_submits_to_notary(self):
        self.signing_env()
        del self.env["AMP_TEST_DEVELOPER_ID"]
        result = self.run_script("sign-notarize-macos.sh", self.source)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("did not produce a Developer ID", result.stderr)
        self.assertFalse(any(call[:3] == ["xcrun", "notarytool", "submit"] for call in self.calls()))


if __name__ == "__main__":
    unittest.main()
