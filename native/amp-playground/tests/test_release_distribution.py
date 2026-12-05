"""Public-release gates: an unsigned or unverified Mac package must not ship."""
import copy
import importlib.util
from pathlib import Path
import unittest

MODULE_PATH = Path(__file__).resolve().parents[1] / "scripts" / "alpha-release.py"
SPEC = importlib.util.spec_from_file_location("amp_alpha_release", MODULE_PATH)
release = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(release)


class ReleaseDistributionTests(unittest.TestCase):
    def setUp(self):
        self.manifest = {"macOSDistribution": {
            "signature": "developer-id", "notarizationVerified": True,
            "stapled": True, "archiveRoundTripVerified": True,
            "notarizationSubmissionId": "12345678-1234-1234-1234-123456789abc",
        }}

    def test_complete_distribution_evidence_is_accepted(self):
        release.verify_macos_distribution(self.manifest)

    def test_legacy_or_development_package_is_rejected(self):
        for manifest in ({}, {"macOSDistribution": None},
                         {"macOSDistribution": {"signature": "development"}}):
            with self.subTest(manifest=manifest), self.assertRaises(RuntimeError):
                release.verify_macos_distribution(manifest)

    def test_each_real_verification_is_required(self):
        for key in ("notarizationVerified", "stapled", "archiveRoundTripVerified"):
            for value in (False, None, "true", 1):
                manifest = copy.deepcopy(self.manifest)
                manifest["macOSDistribution"][key] = value
                with self.subTest(key=key, value=value), self.assertRaises(RuntimeError):
                    release.verify_macos_distribution(manifest)

    def test_submission_id_is_required(self):
        for value in (None, "", True, "not-a-submission"):
            manifest = copy.deepcopy(self.manifest)
            manifest["macOSDistribution"]["notarizationSubmissionId"] = value
            with self.subTest(value=value), self.assertRaises(RuntimeError):
                release.verify_macos_distribution(manifest)


if __name__ == "__main__":
    unittest.main()
