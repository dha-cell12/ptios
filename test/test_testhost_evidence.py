import hashlib
import io
import json
import os
from pathlib import Path
import plistlib
import struct
import subprocess
import sys
import tempfile
import unittest
import warnings
from unittest import mock
import zipfile
from copy import deepcopy

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import review_tlink_testhost as review
import qualify_tlink_testhost as runner
import test_testhost_qualification as fixtures

SHA = "a" * 40
OTHER = "b" * 40


def synthetic_macho(arch="arm64", sdk="iphoneos", sdk_version="26.5", *, platform=None,
                    minimum="14.0", corrupt_signature=False):
    # Synthetic structural bytes ONLY; neither iOS executable nor a valid
    # code signature. The offline reviewer must never report codesign PASS.
    cpu, subtype = (0x0100000c, 0) if arch == "arm64" else (0x01000007, 3)
    platform = platform if platform is not None else (7 if sdk == "iphonesimulator" else 2)
    directory = struct.pack(">2I", 0xfade0c02 if not corrupt_signature else 0, 44) + bytes(36)
    signature = struct.pack(">5I", 0xfade0cc0, 20 + len(directory), 1, 0, 20) + directory
    target = struct.pack("<6I", 0x32, 24, platform, review.version_number(minimum), review.version_number(sdk_version), 0)
    offset = 32 + len(target) + 16
    signed = struct.pack("<4I", 0x1d, 16, offset, len(signature))
    header = struct.pack("<8I", 0xfeedfacf, cpu, subtype, 2, 2, len(target)+len(signed), 0, 0)
    return header + target + signed + signature


def build_info(variant, sdk, arch):
    info = {"schema": "tlink_testhost_build_v1", "source_sha": SHA, "source_dirty": False,
            "sdk": sdk, "sdk_version": "26.5", "architecture": arch, "minimum_ios": "14.0",
            "signing_identity": "ad_hoc", "entitlements": [], "installed": False, "device_verified": False}
    if variant == "settings_candidate":
        info.update(variant=variant, mutating_test_target=True, bundle_identifier="com.tlinkauto.testhost.settingscandidate",
                    production_write_supported=False, qualification_scope="foreground_testhost_candidate_only",
                    simulator=sdk == "iphonesimulator", candidate_native_source_sha256="c" * 64,
                    candidate_generated_source_sha256="d" * 64)
    return info


class PackageFixture:
    def __init__(self, root, variant="standard", sdk="iphoneos", arch="arm64"):
        self.root = root
        self.variant, self.sdk, self.arch = variant, sdk, arch
        executable, bundle, filename = review.variant_values(variant, sdk)
        self.artifact = root / filename
        self.manifest = root / "TestHostBuildInfo.json"
        self.embedded = build_info(variant, sdk, arch)
        self.external = dict(self.embedded)
        self.app = plistlib.loads((ROOT / "test-host/Info.plist").read_bytes())
        self.app.update(CFBundleSupportedPlatforms=["iPhoneOS" if sdk == "iphoneos" else "iPhoneSimulator"], DTPlatformName=sdk)
        if variant == "settings_candidate":
            self.app.update(CFBundleIdentifier=bundle, CFBundleExecutable=executable, CFBundleName=executable,
                            CFBundleDisplayName="Settings LAB CANDIDATE")
        self.prefix = "Payload/" + executable + ".app/"
        self.executable = executable
        self.binary = synthetic_macho(arch, sdk)
        self.resource = b"synthetic resource envelope, not a code signature"

    def write(self, *, extra=(), skip=(), modes=None, app_bytes=None, embedded_bytes=None, trailing=b""):
        files = [(self.prefix + "Info.plist", app_bytes if app_bytes is not None else plistlib.dumps(self.app), 0o100644),
                 (self.prefix + "TestHostBuildInfo.plist", embedded_bytes if embedded_bytes is not None else plistlib.dumps(self.embedded), 0o100644),
                 (self.prefix + self.executable, self.binary, 0o100755),
                 (self.prefix + "_CodeSignature/CodeResources", self.resource, 0o100644)]
        modes = modes or {}
        with warnings.catch_warnings():
            warnings.simplefilter("ignore", UserWarning)
            with zipfile.ZipFile(self.artifact, "w", compression=zipfile.ZIP_DEFLATED) as archive:
                for name, data, mode in files + list(extra):
                    if name in skip:
                        continue
                    member = zipfile.ZipInfo(name)
                    member.create_system = 3
                    member.external_attr = modes.get(name, mode) << 16
                    archive.writestr(member, data, compress_type=zipfile.ZIP_DEFLATED)
        if trailing:
            with self.artifact.open("ab") as stream:
                stream.write(trailing)
        self.write_manifest()
        return self

    def write_manifest(self):
        contents = self.artifact.read_bytes()
        external = dict(self.external, artifact_filename=self.artifact.name, artifact_bytes=len(contents),
                        artifact_sha256=hashlib.sha256(contents).hexdigest())
        self.manifest.write_text(json.dumps(external), encoding="utf-8")
        return external

    def verify(self, sha=SHA, variant=None, sdk=None):
        return review.review_package(self.artifact, self.manifest, sha, variant or self.variant, sdk or self.sdk)


class PackageReviewTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)

    def test_device_simulator_and_settings_separated(self):
        for variant, sdk, arch in (("standard", "iphoneos", "arm64"), ("standard", "iphonesimulator", "arm64"),
                                    ("standard", "iphonesimulator", "x86_64"), ("settings_candidate", "iphoneos", "arm64")):
            with self.subTest(variant=variant, sdk=sdk, arch=arch):
                fixture = PackageFixture(self.root, variant, sdk, arch).write()
                result = fixture.verify()
                self.assertTrue(result["structure_valid"] and result["artifact_digest_matches_sidecar"] and result["macho_target_matches"])
                self.assertFalse(result["codesign_verified"])
                self.assertEqual(result["source_sha"], SHA)

    def test_wrong_variant_sdk_and_sha(self):
        fixture = PackageFixture(self.root).write()
        with self.assertRaisesRegex(review.ReviewError, "source_sha_mismatch"):
            fixture.verify(OTHER)
        with self.assertRaisesRegex(review.ReviewError, "sdk_mismatch"):
            fixture.verify(sdk="iphonesimulator")
        with self.assertRaisesRegex(review.ReviewError, "missing_or_unknown_build_metadata"):
            fixture.verify(variant="settings_candidate")

    def test_dirty_and_missing_digest_and_modified_bytes(self):
        fixture = PackageFixture(self.root).write()
        manifest = fixture.write_manifest()
        del manifest["artifact_sha256"]
        fixture.manifest.write_text(json.dumps(manifest), encoding="utf-8")
        with self.assertRaisesRegex(review.ReviewError, "missing_or_unknown_build_metadata"):
            fixture.verify()
        fixture.write_manifest()
        data = bytearray(fixture.artifact.read_bytes())
        data[40] ^= 1
        fixture.artifact.write_bytes(data)
        with self.assertRaisesRegex(review.ReviewError, "artifact_sha256_mismatch"):
            fixture.verify()
        fixture.external["source_dirty"] = True
        fixture.write()
        with self.assertRaisesRegex(review.ReviewError, "dirty_build_source"):
            fixture.verify()

    def test_embedded_conflict_and_false_flags(self):
        fixture = PackageFixture(self.root)
        fixture.embedded["sdk_version"] = "26.4"
        fixture.write()
        with self.assertRaisesRegex(review.ReviewError, "embedded_manifest_mismatch"):
            fixture.verify()
        fixture.embedded = dict(fixture.external)
        fixture.embedded["device_verified"] = True
        fixture.write()
        with self.assertRaisesRegex(review.ReviewError, "false_build_qualification"):
            fixture.verify()

    def test_info_contract_and_plist_duplicate(self):
        fixture = PackageFixture(self.root)
        fixture.app["NSCameraUsageDescription"] = "not allowed"
        fixture.write()
        with self.assertRaisesRegex(review.ReviewError, "app_info_mismatch"):
            fixture.verify()
        del fixture.app["NSCameraUsageDescription"]
        data = plistlib.dumps(fixture.app).replace(b"</dict>\n</plist>", b"<key>MinimumOSVersion</key><string>13.0</string></dict>\n</plist>")
        fixture.write(app_bytes=data)
        with self.assertRaisesRegex(review.ReviewError, "duplicate_metadata_key"):
            fixture.verify()

    def test_archive_extra_missing_duplicate_and_link(self):
        fixture = PackageFixture(self.root)
        fixture.write(extra=[("../escape", b"fixture", 0o100644)])
        with self.assertRaisesRegex(review.ReviewError, "missing_or_unexpected_archive_member"):
            fixture.verify()
        fixture.write(skip=(fixture.prefix + "_CodeSignature/CodeResources",))
        with self.assertRaisesRegex(review.ReviewError, "missing_or_unexpected_archive_member"):
            fixture.verify()
        fixture.write(extra=[(fixture.prefix + "Info.plist", b"duplicate", 0o100644)])
        with self.assertRaisesRegex(review.ReviewError, "missing_or_unexpected_archive_member"):
            fixture.verify()
        fixture.write(modes={fixture.prefix + "Info.plist": 0o120777})
        with self.assertRaisesRegex(review.ReviewError, "unsafe_archive_member"):
            fixture.verify()

    def test_central_envelope_bounded_before_zip_parser(self):
        fixture = PackageFixture(self.root).write()
        raw = bytearray(fixture.artifact.read_bytes())
        offset = len(raw)-22
        # Falsify a large central count while retaining the remaining bytes.
        struct.pack_into("<2H", raw, offset+8, 65534, 65534)
        fixture.artifact.write_bytes(raw);fixture.write_manifest()
        with mock.patch.object(review.zipfile, "ZipFile", side_effect=AssertionError("parser called before envelope bounds")):
            with self.assertRaisesRegex(review.ReviewError, "missing_or_unexpected_archive_member"):
                fixture.verify()
        fixture.write()
        raw = bytearray(fixture.artifact.read_bytes())
        offset = len(raw)-22
        # A directory with the right count but additional padding is invalid.
        central_size = struct.unpack_from("<I", raw, offset+12)[0]
        raw[offset:offset] = b"x" * 4096
        struct.pack_into("<I", raw, offset+4096+12, central_size+4096)
        fixture.artifact.write_bytes(raw);fixture.write_manifest()
        with mock.patch.object(review.zipfile, "ZipFile", side_effect=AssertionError("parser called before envelope bounds")):
            with self.assertRaisesRegex(review.ReviewError, "invalid_zip_central_layout"):
                fixture.verify()

    def test_deflate_must_consume_exactly_bounded_member(self):
        import zlib
        data = b"bounded fixture"
        compressor = zlib.compressobj(wbits=-15)
        compressed = compressor.compress(data) + compressor.flush()
        member = zipfile.ZipInfo("member")
        member.header_offset = 0
        member.compress_type = zipfile.ZIP_DEFLATED
        member.file_size = len(data)
        member.CRC = zlib.crc32(data)
        prefix = bytes(30 + len(member.filename))
        member.compress_size = len(compressed)
        self.assertEqual(review.member_bytes(prefix + compressed, member, 1024), data)
        member.compress_size += 1
        with self.assertRaisesRegex(review.ReviewError, "invalid_archive_member_compression"):
            review.member_bytes(prefix + compressed + b"x", member, 1024)
        member.compress_size = len(compressed)
        member.file_size -= 1
        with self.assertRaises(review.ReviewError):
            review.member_bytes(prefix + compressed, member, 1024)

    def test_unreferenced_trailing_and_oversized_resource(self):
        fixture = PackageFixture(self.root).write(trailing=b"hidden")
        with self.assertRaisesRegex(review.ReviewError, "invalid_zip_layout"):
            fixture.verify()
        fixture.resource = b"x" * (review.MAX_RESOURCES + 1)
        fixture.write()
        with self.assertRaisesRegex(review.ReviewError, "oversized_archive_member"):
            fixture.verify()

    def test_macho_platform_minimum_and_signature(self):
        fixture = PackageFixture(self.root)
        for binary, reason in (
            (b"stub_not_apple_binary", "invalid_macho_header"),
            (synthetic_macho("x86_64"), "macho_architecture_or_type_mismatch"),
            (synthetic_macho(platform=7), "macho_platform_sdk_or_minimum_mismatch"),
            (synthetic_macho(minimum="13.0"), "macho_platform_sdk_or_minimum_mismatch"),
            (synthetic_macho(sdk_version="26.4"), "macho_platform_sdk_or_minimum_mismatch"),
            (synthetic_macho(corrupt_signature=True), "invalid_macho_code_directory"),
        ):
            with self.subTest(reason=reason):
                fixture.binary = binary
                fixture.write()
                with self.assertRaisesRegex(review.ReviewError, reason):
                    fixture.verify()

    def test_macho_command_bounds(self):
        data = bytearray(synthetic_macho())
        struct.pack_into("<I", data, 36, 0)
        with self.assertRaisesRegex(review.ReviewError, "invalid_macho_command"):
            review.validate_macho(data, "arm64", "iphoneos", "26.5")
        data = bytearray(synthetic_macho())
        struct.pack_into("<I", data, 64, 0xffffffff)
        with self.assertRaisesRegex(review.ReviewError, "invalid_macho_signature_range"):
            review.validate_macho(data, "arm64", "iphoneos", "26.5")

    def test_json_duplicate_nonfinite_and_external_entity(self):
        for data in (b'{"x":1,"x":2}', b'{"x":NaN}', b'{"x":1e999}', b'{"x":123456789012345678901}'):
            with self.assertRaises(review.ReviewError):
                review.json_blob(data)
        with self.assertRaises(review.ReviewError):
            review.plist_blob(review.PLIST_DECL + b'<!DOCTYPE plist [<!ENTITY e SYSTEM "file:///private">]><plist version="1.0"><dict/></plist>')

    def test_manifest_input_symlink_or_oversized(self):
        fixture = PackageFixture(self.root).write()
        link = self.root / "linked.json"
        try:
            link.symlink_to(fixture.manifest)
        except (OSError, NotImplementedError):
            # Windows policy may deny creating a fixture symlink, never
            # weaken the production refusal. The real POSIX test runs too.
            pass
        else:
            with self.assertRaisesRegex(review.ReviewError, "unsafe_or_oversized_input"):
                review.review_package(fixture.artifact, link, SHA, "standard", "iphoneos")
        fixture.manifest.write_bytes(b"x" * (review.MAX_MANIFEST + 1))
        with self.assertRaisesRegex(review.ReviewError, "unsafe_or_oversized_input"):
            fixture.verify()


class RecordingFixture(fixtures.FixtureClient):
    def __init__(self, clock):
        super().__init__(clock)
        self.state["ios"] = "16.7.1"
        self.state["viewport"].update(native_scale=2, source="UIKit_window", orientation_verified=True)
        self.state["metrics"]["source"] = "self_mach_task_info"

    def json(self, task, value=None):
        self.samples.setdefault(str(task), []).append(1.0)
        return super().json(task, value)

    def request(self, task, *args):
        self.samples.setdefault(str(task), []).append(1.0)
        return super().request(task, *args)


def fixture_report(iterations=2, clipboard=False, failed=False):
    # Exercise the real runner orchestrator against independent controlled
    # app observations. This is a unit fixture, never a device qualification.
    clock = fixtures.Clock()
    client = RecordingFixture(clock)
    if failed:
        client.mode = "ack_only"
    report = runner.execute(runner.Runner(client, "trollstore", clipboard, clock, clock.sleep), iterations, 1)
    report.update(runtime_sha_declared=SHA, runtime_sha_verified=False, device_label="fixture-private-label",
                  created_at_utc="2026-12-26T00:00:00+00:00",
                  run_plan={"schema": "tlink_testhost_run_plan_v1", "iterations": iterations,
                            "duration_seconds": 120, "idle_seconds": 1, "device_requested": True,
                            "device_authorized": True, "clipboard_authorized": clipboard})
    return report


class ReportReviewTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.path = self.root / "report.json"
        self.report = fixture_report()

    def verify(self, report=None, sha=SHA):
        self.path.write_text(json.dumps(self.report if report is None else report), encoding="utf-8")
        return review.review_report(self.path, sha)

    def test_real_runner_fixture_complete_partial_and_clipboard(self):
        result = self.verify()
        self.assertFalse(result["review_blocked"])
        self.assertEqual(result["reported_status"], "PARTIAL")
        self.assertEqual(result["reported_case_counts"], {"PASS": 20, "SKIP": 7, "FAIL": 0})
        self.assertFalse(result["device_verified"] or result["runtime_sha_verified"] or result["package_runtime_verified"])
        self.assertNotIn("fixture-private-label", json.dumps(result))
        clipboard = self.verify(fixture_report(iterations=1, clipboard=True))
        self.assertEqual(clipboard["reported_case_counts"], {"PASS": 11, "SKIP": 5, "FAIL": 0})

    def test_missing_cases_iteration_and_manual_gap(self):
        for change in ("case", "iteration", "manual"):
            value = deepcopy(self.report)
            if change == "case":
                del value["cases"][1]
            elif change == "iteration":
                del value["cases"][11:22]
            else:
                value["cases"].pop()
            with self.assertRaises(review.ReviewError):
                self.verify(value)

    def test_wrong_sha_dirty_runtime_and_forged_flags(self):
        for field, value in (("runtime_sha_declared", OTHER), ("device_verified", True),
                             ("qualification_complete", True), ("runtime_sha_verified", True),
                             ("package_runtime_verified", True), ("status", "PASS"), ("source_verified", True)):
            changed = deepcopy(self.report);changed[field] = value
            with self.assertRaises(review.ReviewError):
                self.verify(changed)
        changed = deepcopy(self.report);changed["observed"]["build_sha"] = OTHER
        with self.assertRaisesRegex(review.ReviewError, "observed_testhost_sha_mismatch"):
            self.verify(changed)
        changed = deepcopy(self.report);changed["observed"]["build_dirty"] = True
        with self.assertRaisesRegex(review.ReviewError, "dirty_observed_testhost"):
            self.verify(changed)
        changed = deepcopy(self.report);changed["ax_capability"]["runtime"] = "rootfull"
        with self.assertRaisesRegex(review.ReviewError, "reported_wire_runtime_mismatch"):
            self.verify(changed)

    def test_cleanup_and_metric_contradictions(self):
        for field in ("cleanup_errors", "touch", "memory", "roundtrip", "cancel", "permission"):
            changed = deepcopy(self.report)
            if field == "cleanup_errors": changed["cleanup_errors"] = ["private-error-not-for-output"]
            if field == "touch": changed["final_state"]["active_touches"] = 1
            if field == "memory": changed["metrics"]["sampled_memory"]["samples"] -= 1
            if field == "roundtrip": del changed["metrics"]["roundtrip_ms_by_task"]["91"]
            if field == "cancel": changed["metrics"]["runner_cancel_cleanup_ms"]["count"] = 0
            if field == "permission":
                changed["cases"][3].update(status="PASS", reason="app_ground_truth_matched")
            with self.assertRaises(review.ReviewError):
                self.verify(changed)

    def test_missing_plan_unknown_sha_and_reported_failure(self):
        value = deepcopy(self.report);del value["run_plan"]
        with self.assertRaisesRegex(review.ReviewError, "missing_or_invalid_report_run_plan"):
            self.verify(value)
        value = deepcopy(self.report);value["runtime_sha_declared"] = "unknown"
        result = self.verify(value);self.assertTrue(result["review_blocked"])
        self.assertEqual(result["reason"], "runtime_sha_not_declared")
        result = self.verify(fixture_report(iterations=1, failed=True))
        self.assertTrue(result["review_blocked"])
        self.assertEqual(result["reason"], "reported_failure")

    def test_cli_no_host_skip_and_package_only(self):
        fixture = PackageFixture(self.root).write()
        result = subprocess.run([sys.executable, str(ROOT/"scripts/qualify_tlink_testhost.py"),
                                 "--runtime-sha", SHA, "--output", str(self.path)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        report = json.loads(self.path.read_text(encoding="utf-8"))
        result = self.verify(report)
        self.assertEqual(result["reason"], "no_device_requested")
        command = [sys.executable, str(ROOT/"scripts/review_tlink_testhost.py"), "--artifact", str(fixture.artifact),
                   "--manifest", str(fixture.manifest), "--expected-sha", SHA, "--sdk", "iphoneos"]
        process = subprocess.run(command, capture_output=True, text=True)
        self.assertEqual(process.returncode, 0, process.stdout + process.stderr)
        data = json.loads(process.stdout)
        self.assertEqual(data["status"], "PARTIAL")
        self.assertFalse(data["device_verified"] or data["qualification_complete"] or data["eligible_for_production"])
        process = subprocess.run(command + ["--report", str(self.path)], capture_output=True, text=True)
        self.assertEqual(process.returncode, 1)
        self.assertEqual(json.loads(process.stdout)["status"], "BLOCKED")

    def test_runner_strict_json(self):
        for content in ('{"x":1,"x":2}', '{"x":NaN}', '{"x":1e999}'):
            with self.assertRaises(runner.QualificationError):
                runner.strict_json(content)


if __name__ == "__main__":
    unittest.main()
