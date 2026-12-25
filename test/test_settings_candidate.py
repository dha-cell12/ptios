import copy
import json
from pathlib import Path
import plistlib
import sys
import tempfile
import unittest
from unittest import mock
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import build_tlink_testhost as builder
from settings_candidate_source import generate, GATE
import validate_settings_candidate_report as review


class SettingsCandidateBuildTests(unittest.TestCase):
    def test_generator_preserves_production_and_renames_only_test_copy(self):
        path = ROOT / "shared/TLinkSettingMutationNative.mm"
        before = path.read_bytes()
        generated, provenance = generate(before.decode())
        self.assertIn(GATE, path.read_text())
        self.assertEqual(path.read_bytes(), before)
        self.assertIn("THSettingsCandidateExecutionAllowed()", generated)
        self.assertIn("THSettingsCandidateRun", generated)
        self.assertIn("THCandidateBrightnessBackend", generated)
        self.assertNotIn("NSDictionary *TLinkRunSettingMutation(", generated)
        self.assertEqual(len(provenance["candidate_native_source_sha256"]), 64)
        self.assertNotEqual(provenance["candidate_native_source_sha256"], provenance["candidate_generated_source_sha256"])
        for source in (before.decode().replace(GATE, GATE.replace("false", "true")), before.decode() + "\n" + GATE):
            with self.assertRaisesRegex(ValueError, "requires review"):
                generate(source)

    def test_separate_artifacts_only_with_explicit_variant(self):
        for sdk in ("iphoneos", "iphonesimulator"):
            commands = []
            generated = []
            def query(*args):
                if args[:2] == ("git", "rev-parse"):
                    return "a" * 40
                if args[:2] == ("git", "status"):
                    return ""
                return "/fixture/clang++" if "--find" in args else "fixture_sdk"
            def compile_stub(command, **_):
                commands.append(command)
                if "-o" in command:
                    for value in command:
                        if str(value).endswith("THSettingMutationCandidate.mm"):
                            generated.append(Path(value).read_text())
                    Path(command[command.index("-o") + 1]).write_bytes(b"stub_not_apple_binary")
            with tempfile.TemporaryDirectory() as temporary, mock.patch.object(builder.platform, "system", return_value="Darwin"), \
                    mock.patch.object(builder.platform, "machine", return_value="arm64"), mock.patch.object(builder, "run", side_effect=query), \
                    mock.patch.object(builder.subprocess, "run", side_effect=compile_stub):
                base = Path(temporary)
                standard = builder.build(sdk, base / "standard")
                app = "Payload/TLinkTestHost.app/"
                with zipfile.ZipFile(standard) as archive:
                    manifest = plistlib.loads(archive.read(app + "TestHostBuildInfo.plist"))
                    self.assertNotIn("mutating_test_target", manifest)
                    self.assertEqual(plistlib.loads(archive.read(app + "Info.plist"))["CFBundleIdentifier"], "com.tlinkauto.testhost")
                original_commands = list(commands)
                with self.assertRaisesRegex(RuntimeError, "separate output"):
                    builder.build(sdk, base / "standard", settings_candidate=True)
                artifact = builder.build(sdk, base / "candidate", settings_candidate=True)
                self.assertTrue(artifact.name.startswith("TLinkSettingsCandidate"))
                app = "Payload/TLinkSettingsCandidate.app/"
                with zipfile.ZipFile(artifact) as archive:
                    info = plistlib.loads(archive.read(app + "Info.plist"))
                    self.assertEqual(info["CFBundleIdentifier"], "com.tlinkauto.testhost.settingscandidate")
                    self.assertEqual(info["CFBundleExecutable"], "TLinkSettingsCandidate")
                    self.assertNotIn("CFBundleURLTypes", info)
                    self.assertNotIn("UIBackgroundModes", info)
                    manifest = plistlib.loads(archive.read(app + "TestHostBuildInfo.plist"))
                    self.assertTrue(manifest["mutating_test_target"])
                    for key in ("installed", "device_verified", "production_write_supported"):
                        self.assertFalse(manifest[key])
                    self.assertEqual(manifest["qualification_scope"], "foreground_testhost_candidate_only")
                    self.assertEqual(archive.getinfo(app + "TLinkSettingsCandidate").external_attr >> 16, 0o100755)
                    self.assertFalse(any(name.endswith(".mm") for name in archive.namelist()))
                self.assertEqual(len(generated), 1)
                self.assertTrue(any("-DTH_SETTINGS_CANDIDATE_APP=1" in command for command in commands))
                triple = "arm64-apple-ios14.0-simulator" if sdk == "iphonesimulator" else "arm64-apple-ios14.0"
                self.assertTrue(any(triple in command for command in commands))
                self.assertFalse(any("-DTH_SETTINGS_CANDIDATE_APP=1" in command for command in original_commands))
                self.assertFalse(any("--entitlements" in command or "install" in command or "launch" in command for command in commands))
                self.assertFalse((base / "standard" / artifact.name).exists())
                with self.assertRaisesRegex(RuntimeError, "separate output"):
                    builder.build(sdk, base / "candidate")

    def test_no_fake_apple_package_on_windows(self):
        with tempfile.TemporaryDirectory() as temporary, mock.patch.object(builder.platform, "system", return_value="Windows"):
            output = Path(temporary) / "artifact"
            with self.assertRaisesRegex(RuntimeError, "NOT RUN"):
                builder.build("iphoneos", output, settings_candidate=True)
            self.assertFalse(output.exists())


def report_fixture():
    _, provenance = generate((ROOT / "shared/TLinkSettingMutationNative.mm").read_text(encoding="utf-8"))
    return {"schema": "tlink_settings_candidate_qualification_v1", "status": "PARTIAL", "scope": "foreground_testhost_candidate_only",
            "device_verified": False, "qualification_complete": False, "production_write_supported": False,
            "root_runtime_qualified": False, "streamd_runtime_qualified": False, "original": 0.25, "phase": "captured", "ios": "17.0",
            "intent_pending": False, "needs_manual_attention": False, "operator_observation": "not_recorded",
            "observation_provenance": "operator_declaration_not_independent_verification",
            "build": {**provenance, "schema": "tlink_testhost_build_v1", "source_sha": "a" * 40, "source_dirty": False, "sdk": "iphoneos", "architecture": "arm64",
                      "variant": "settings_candidate", "mutating_test_target": True, "simulator": False,
                      "bundle_identifier": "com.tlinkauto.testhost.settingscandidate", "production_write_supported": False, "device_verified": False}}


def receipt_fixture(before, after):
    return {"schema": "device_setting_mutation_candidate_v1", "version": 1, "status": "readback_matched", "ok": True,
            "attempted": True, "accepted": True, "readbackMatched": True, "mayHaveChanged": True, "verified": False,
            "deviceQualified": False, "before": before, "observedAfter": after}


class SettingsCandidateReportTests(unittest.TestCase):
    def test_observation_and_restoration_never_become_device_pass(self):
        report = report_fixture()
        result = review.validate(report)
        self.assertEqual(result["status"], "PARTIAL")
        self.assertTrue(result["current_native_source_matches"])
        report.update(phase="restored_reported", production_denial_observed=True, mutation_receipt=receipt_fixture(0.25, 0.5),
                      restore_receipt=receipt_fixture(0.5, 0.25), observer={"source": "separate_UIScreen_getter_not_independent_OS_verification", "first": 0.25, "second": 0.25},
                      operator_observation="declared_match")
        result = review.validate(report)
        for key in ("eligible_for_production", "device_verified", "root_runtime_qualified", "streamd_runtime_qualified"):
            self.assertFalse(result[key])
        self.assertEqual(result["status"], "PARTIAL")
        report["build"]["candidate_native_source_sha256"] = "a" * 64
        self.assertFalse(review.validate(report)["current_native_source_matches"])

    def test_fabricated_qualification_and_uncertainty_are_rejected(self):
        for key in ("device_verified", "qualification_complete", "production_write_supported", "root_runtime_qualified", "streamd_runtime_qualified"):
            report = report_fixture(); report[key] = True
            with self.assertRaises(ValueError): review.validate(report)
        mutations = [lambda r: r.update(status="PASS"), lambda r: r.update(original=float("nan")), lambda r: r.update(original=10**400),
                     lambda r: r.update(intent_pending=True), lambda r: r.update(phase="restored_reported"),
                     lambda r: r.update(phase="restore_pending"), lambda r: r["build"].update(device_verified=True),
                     lambda r: r.update(mutation_receipt={"status": "no_receipt_uncertain"})]
        for mutate in mutations:
            report = report_fixture(); mutate(report)
            with self.assertRaises(ValueError): review.validate(report)
        report = report_fixture(); report.update(phase="uncertain_manual_review", needs_manual_attention=True, mutation_receipt={"status": "no_receipt_uncertain"})
        self.assertEqual(review.validate(report)["status"], "PARTIAL")

    def test_restore_ownership_and_observer_must_match(self):
        report = report_fixture()
        report.update(phase="restored_reported", production_denial_observed=True, mutation_receipt=receipt_fixture(0.25, 0.5), restore_receipt=receipt_fixture(0.5, 0.25),
                      observer={"source": "separate_UIScreen_getter_not_independent_OS_verification", "first": 0.25, "second": 0.25})
        for mutate in (lambda r: r["restore_receipt"].update(before=0.9), lambda r: r["restore_receipt"].update(observedAfter=0.9),
                       lambda r: r["observer"].update(second=0.8), lambda r: r["mutation_receipt"].update(accepted=False),
                       lambda r: r["mutation_receipt"].update(version=True)):
            changed = copy.deepcopy(report); mutate(changed)
            with self.assertRaises(ValueError): review.validate(changed)

    def test_input_bounds_and_nonfinite_or_duplicate_json(self):
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / "report.json"
            for data in (b"x" * (review.LIMIT + 1), b'{"original":NaN}', b'{"original":1e999}', b'{"status":"PASS","status":"PARTIAL"}'):
                path.write_bytes(data)
                with self.assertRaises(ValueError): review.load(path)
            path.write_text(json.dumps(report_fixture()), encoding="utf-8")
            self.assertEqual(review.validate(review.load(path))["status"], "PARTIAL")


if __name__ == "__main__":
    unittest.main()
