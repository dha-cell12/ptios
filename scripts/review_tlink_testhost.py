#!/usr/bin/env python3
"""Offline consistency review of TestHost artifacts and reports. Never installs or contacts a device."""
import argparse
from contextlib import contextmanager
from datetime import datetime, timezone
import hashlib
import io
import json
import math
import os
from pathlib import Path
import plistlib
import re
import stat
import struct
import zipfile
import zlib
from xml.parsers.expat import ExpatError

MAX_ARCHIVE = 64 * 1024 * 1024
MAX_EXECUTABLE = 32 * 1024 * 1024
MAX_PLIST = 65536
MAX_MANIFEST = 16384
MAX_RESOURCES = 1024 * 1024
MAX_REPORT = 8 * 1024 * 1024
BASE_KEYS = {"schema", "source_sha", "source_dirty", "sdk", "sdk_version", "architecture", "minimum_ios",
             "signing_identity", "entitlements", "installed", "device_verified"}
CANDIDATE_KEYS = {"variant", "mutating_test_target", "bundle_identifier", "production_write_supported",
                  "qualification_scope", "simulator", "candidate_native_source_sha256", "candidate_generated_source_sha256"}
ARTIFACT_KEYS = {"artifact_filename", "artifact_bytes", "artifact_sha256"}
SHA = re.compile(r"[0-9a-f]{40}")
DIGEST = re.compile(r"[0-9a-f]{64}")
VERSION = re.compile(r"[0-9]{1,3}\.[0-9]{1,3}(?:\.[0-9]{1,3})?")
PLIST_DECL = b'<?xml version="1.0" encoding="UTF-8"?>'
PLIST_DTD = b'<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">'
ORIENTATIONS = ["UIInterfaceOrientationPortrait", "UIInterfaceOrientationPortraitUpsideDown",
                "UIInterfaceOrientationLandscapeLeft", "UIInterfaceOrientationLandscapeRight"]


class ReviewError(ValueError):
    pass


def require(condition, code):
    if not condition:
        raise ReviewError(code)


def matches(pattern, value):
    return type(value) is str and pattern.fullmatch(value) is not None


def integer(value, low, high):
    return type(value) is int and low <= value <= high


def finite(value, low, high):
    return type(value) in (int, float) and low <= value <= high and math.isfinite(value)


class UniqueDict(dict):
    def __setitem__(self, key, value):
        require(key not in self, "duplicate_metadata_key")
        super().__setitem__(key, value)


def json_blob(data):
    def pairs(items):
        value = UniqueDict()
        for key, item in items:
            value[key] = item
        return value

    def bad_constant(_):
        raise ReviewError("nonfinite_json_value")

    def float_value(text):
        value = float(text)
        require(math.isfinite(value), "nonfinite_json_value")
        return value

    def int_value(text):
        require(len(text.lstrip("-")) <= 20, "oversized_json_integer")
        return int(text)

    return json.loads(data.decode("utf-8", errors="strict"), object_pairs_hook=pairs,
                      parse_constant=bad_constant, parse_float=float_value, parse_int=int_value)


def plist_blob(data):
    # The TestHost builder writes these two files as XML plists. Refuse a
    # different format and custom DTD/entity declarations; no external loader.
    require(data.startswith(PLIST_DECL) and data.count(b"<!DOCTYPE") == 1 and PLIST_DTD in data and
            b"<!ENTITY" not in data and b"<![" not in data, "unsupported_plist_format")
    data.decode("utf-8", errors="strict")
    value = plistlib.loads(data, fmt=plistlib.FMT_XML, dict_type=UniqueDict)
    require(isinstance(value, dict), "invalid_plist_object")
    return value


def exact(a, b):
    # Python's ordinary dict equality conflates booleans, ints and floats.
    if isinstance(a, dict) and isinstance(b, dict):
        return a.keys() == b.keys() and all(exact(a[k], b[k]) for k in a)
    if type(a) is list and type(b) is list:
        return len(a) == len(b) and all(exact(x, y) for x, y in zip(a, b))
    return type(a) is type(b) and a == b


def stamp(value):
    # Python on Windows reports birth time from lstat's st_ctime, while
    # fstat can report the last metadata change instead. Compare birth
    # time explicitly across APIs, plus identity and last write time.
    creation_or_change = (getattr(value, "st_birthtime_ns", 0) if os.name == "nt" else value.st_ctime_ns)
    return (value.st_dev, value.st_ino, value.st_mode, value.st_size, value.st_mtime_ns, creation_or_change)


def safe_regular(value, cap):
    reparse = getattr(stat, "FILE_ATTRIBUTE_REPARSE_POINT", 0)
    return (stat.S_ISREG(value.st_mode) and value.st_ino != 0 and 0 < value.st_size <= cap and
            not (getattr(value, "st_file_attributes", 0) & reparse))


@contextmanager
def bounded_file(path, cap):
    # Explicit input paths only, no auto-discovery, no symlink/fifo/device.
    # On hosts without O_NOFOLLOW, compare the open descriptor before reading.
    before = os.lstat(path)
    require(safe_regular(before, cap), "unsafe_or_oversized_input")
    flags = os.O_RDONLY | getattr(os, "O_BINARY", 0) | getattr(os, "O_CLOEXEC", 0)
    flags |= getattr(os, "O_NOFOLLOW", 0) | getattr(os, "O_NONBLOCK", 0)
    fd = os.open(path, flags)
    try:
        opened = os.fstat(fd)
        require(safe_regular(opened, cap) and stamp(before) == stamp(opened), "input_changed")
        with os.fdopen(fd, "rb", closefd=False) as stream:
            yield stream, opened.st_size
        after, named = os.fstat(fd), os.lstat(path)
        require(safe_regular(after, cap) and safe_regular(named, cap) and
                stamp(opened) == stamp(after) == stamp(named) and
                opened.st_ctime_ns == after.st_ctime_ns, "input_changed")
    finally:
        os.close(fd)


def read_json(path, cap):
    with bounded_file(path, cap) as (stream, size):
        data = stream.read(cap + 1)
        require(len(data) == size, "input_changed")
        value = json_blob(data)
    require(isinstance(value, dict), "invalid_json_object")
    return value


def version_number(value):
    require(matches(VERSION, value), "invalid_sdk_version")
    parts = [int(x) for x in value.split(".")]
    parts += [0] * (3 - len(parts))
    require(all(x <= 255 for x in parts), "invalid_sdk_version")
    return parts[0] << 16 | parts[1] << 8 | parts[2]


def variant_values(variant, sdk):
    require(variant in {"standard", "settings_candidate"} and sdk in {"iphoneos", "iphonesimulator"}, "invalid_review_target")
    candidate = variant == "settings_candidate"
    executable = "TLinkSettingsCandidate" if candidate else "TLinkTestHost"
    bundle = "com.tlinkauto.testhost.settingscandidate" if candidate else "com.tlinkauto.testhost"
    name = executable + ("-simulator.zip" if sdk == "iphonesimulator" else ".ipa")
    return executable, bundle, name


def validate_build(info, expected_sha, variant, sdk, external=False):
    executable, bundle, filename = variant_values(variant, sdk)
    candidate = variant == "settings_candidate"
    keys = BASE_KEYS | (CANDIDATE_KEYS if candidate else set()) | (ARTIFACT_KEYS if external else set())
    require(isinstance(info, dict) and set(info) == keys, "missing_or_unknown_build_metadata")
    require(info["schema"] == "tlink_testhost_build_v1", "invalid_build_schema")
    require(matches(SHA, info["source_sha"]) and info["source_sha"] == expected_sha, "source_sha_mismatch")
    require(info["source_dirty"] is False, "dirty_build_source")
    require(info["sdk"] == sdk, "sdk_mismatch")
    require(version_number(info["sdk_version"]) >= version_number("14.0"), "invalid_sdk_version")
    require(info["architecture"] in (("arm64", "x86_64") if sdk == "iphonesimulator" else ("arm64",)), "architecture_mismatch")
    require(info["minimum_ios"] == "14.0", "minimum_ios_mismatch")
    require(info["signing_identity"] in ("ad_hoc", "specified_identity") and exact(info["entitlements"], []),
            "unexpected_declared_signing_metadata")
    require(info["installed"] is False and info["device_verified"] is False, "false_build_qualification")
    if candidate:
        require(info["variant"] == "settings_candidate" and info["mutating_test_target"] is True and
                info["bundle_identifier"] == bundle and info["production_write_supported"] is False and
                info["qualification_scope"] == "foreground_testhost_candidate_only" and
                info["simulator"] is (sdk == "iphonesimulator"), "settings_variant_mismatch")
        for key in ("candidate_native_source_sha256", "candidate_generated_source_sha256"):
            require(matches(DIGEST, info[key]), "invalid_candidate_source_digest")
    if external:
        require(info["artifact_filename"] == filename and integer(info["artifact_bytes"], 1, MAX_ARCHIVE) and
                matches(DIGEST, info["artifact_sha256"]), "missing_or_invalid_artifact_identity")
    return executable, bundle


def expected_info(variant, sdk):
    executable, bundle, _ = variant_values(variant, sdk)
    return {
        "CFBundleIdentifier": bundle, "CFBundleExecutable": executable, "CFBundleName": executable,
        "CFBundleDisplayName": "TLink TestHost" if variant == "standard" else "Settings LAB CANDIDATE",
        "CFBundlePackageType": "APPL", "CFBundleInfoDictionaryVersion": "6.0",
        "CFBundleShortVersionString": "1.0", "CFBundleVersion": "1", "MinimumOSVersion": "14.0",
        "LSRequiresIPhoneOS": True, "UIDeviceFamily": [1, 2],
        "UIApplicationSceneManifest": {"UIApplicationSupportsMultipleScenes": False,
            "UISceneConfigurations": {"UIWindowSceneSessionRoleApplication": [
                {"UISceneConfigurationName": "Default", "UISceneDelegateClassName": "THSceneDelegate"}]}},
        "UISupportedInterfaceOrientations": ORIENTATIONS, "UISupportedInterfaceOrientations~ipad": ORIENTATIONS,
        "UILaunchScreen": {}, "CFBundleSupportedPlatforms": ["iPhoneSimulator" if sdk == "iphonesimulator" else "iPhoneOS"],
        "DTPlatformName": sdk,
    }


def validate_macho(data, architecture, sdk, sdk_version):
    # Thin little-endian MH_EXECUTE is what this single-arch builder emits.
    # A header/load-command consistency check is not codesign verification.
    require(len(data) >= 32, "invalid_macho_header")
    magic, cpu, subtype, filetype, ncmds, command_bytes, _flags, reserved = struct.unpack_from("<8I", data)
    expected_cpu = 0x0100000c if architecture == "arm64" else 0x01000007
    expected_subtype = (0, 1) if architecture == "arm64" else (3,)
    require(magic == 0xfeedfacf and cpu == expected_cpu and (subtype & 0xffffff) in expected_subtype and
            filetype == 2 and reserved == 0, "macho_architecture_or_type_mismatch")
    require(1 <= ncmds <= 512 and 8 <= command_bytes <= 1024 * 1024 and 32 + command_bytes <= len(data), "invalid_macho_commands")
    position, end = 32, 32 + command_bytes
    builds, signatures = [], []
    for _ in range(ncmds):
        require(position + 8 <= end, "invalid_macho_command")
        cmd, size = struct.unpack_from("<2I", data, position)
        require(size >= 8 and size % 8 == 0 and position + size <= end, "invalid_macho_command")
        if cmd == 0x32:  # LC_BUILD_VERSION
            require(size >= 24, "invalid_macho_build_version")
            platform, minimum, sdk_number, tools = struct.unpack_from("<4I", data, position + 8)
            require(tools <= 64 and size == 24 + 8 * tools, "invalid_macho_build_version")
            builds.append((platform, minimum, sdk_number))
        elif cmd in (0x24, 0x25, 0x2f, 0x30):  # legacy min-version commands
            raise ReviewError("ambiguous_macho_platform")
        elif cmd == 0x1d:  # LC_CODE_SIGNATURE
            require(size == 16, "invalid_macho_signature_command")
            offset, length = struct.unpack_from("<2I", data, position + 8)
            require(offset >= end and length >= 12 and offset + length <= len(data), "invalid_macho_signature_range")
            signatures.append((offset, length))
        position += size
    require(position == end and len(builds) == 1 and len(signatures) == 1, "missing_or_duplicate_macho_evidence")
    required_platform = 7 if sdk == "iphonesimulator" else 2
    require(builds[0] == (required_platform, version_number("14.0"), version_number(sdk_version)), "macho_platform_sdk_or_minimum_mismatch")
    offset, size = signatures[0]
    magic, length, count = struct.unpack_from(">3I", data, offset)
    require(magic == 0xfade0cc0 and 1 <= count <= 64 and 12 + count * 8 <= length <= size, "invalid_macho_signature_blob")
    seen, ranges = set(), []
    for i in range(count):
        slot, start = struct.unpack_from(">2I", data, offset + 12 + 8 * i)
        require(slot not in seen and 12 + count * 8 <= start and start + 8 <= length, "invalid_macho_signature_index")
        seen.add(slot)
        blob_magic, blob_length = struct.unpack_from(">2I", data, offset + start)
        require(8 <= blob_length <= length - start, "invalid_macho_signature_index")
        require(all(start + blob_length <= a or start >= b for a, b in ranges), "overlapping_macho_signature_blob")
        ranges.append((start, start + blob_length))
        if slot == 0:
            require(blob_magic == 0xfade0c02 and blob_length >= 44, "invalid_macho_code_directory")
    require(0 in seen, "missing_macho_code_directory")


def member_bytes(archive_data, member, cap):
    require(0 < member.file_size <= cap and 0 < member.compress_size <= MAX_ARCHIVE, "oversized_archive_member")
    # Layout validation already proved the local header and compressed range.
    # Check exact deflate consumption; ZipExtFile alone can ignore additional
    # compressed bytes after the declared uncompressed length.
    start = member.header_offset + 30 + len(member.filename)
    compressed = memoryview(archive_data)[start:start + member.compress_size]
    if member.compress_type == zipfile.ZIP_DEFLATED:
        decompressor = zlib.decompressobj(-15)
        data = decompressor.decompress(compressed, member.file_size + 1)
        require(decompressor.eof and not decompressor.unused_data and not decompressor.unconsumed_tail,
                "invalid_archive_member_compression")
    else:
        require(member.compress_size == member.file_size, "archive_member_size_mismatch")
        data = bytes(compressed)
    require(len(data) == member.file_size and zlib.crc32(data) == member.CRC, "archive_member_integrity_mismatch")
    return data


def validate_zip_envelope(data, allowed):
    # Bound the central directory BEFORE ZipFile instantiates ZipInfo objects.
    # Exactly these ASCII names, four fixed headers, no extra/comment fields.
    require(len(data) >= 22, "invalid_zip_layout")
    magic, disk, start_disk, on_disk, total, size, offset, comment = struct.unpack_from("<4s4H2IH", data, len(data)-22)
    require(magic == bytes((0x50,0x4b,0x05,0x06)) and disk == start_disk == comment == 0 and
            offset + size == len(data)-22, "invalid_zip_layout")
    require(on_disk == total == len(allowed), "missing_or_unexpected_archive_member")
    require(0 < offset and size == sum(46+len(name) for name in allowed), "invalid_zip_central_layout")
    return offset


def validate_zip_layout(data, members, offset):
    # The builder creates a simple seekable, non-ZIP64 ZIP with no comments,
    # data descriptors or unreferenced local entries. Reject extra payload.
    position = 0
    for m in sorted(members, key=lambda item: item.header_offset):
        require(m.header_offset == position and position + 30 <= offset, "invalid_zip_local_layout")
        sig, _ver, flags, method, _time, _date, crc, compressed, plain, name_len, extra_len = struct.unpack_from("<4s5H3I2H", data, position)
        name_start = position + 30; data_start = name_start + name_len + extra_len
        require(sig == bytes((0x50,0x4b,0x03,0x04)) and flags == m.flag_bits == 0 and method == m.compress_type and crc == m.CRC and
                compressed == m.compress_size and plain == m.file_size and extra_len == 0 and not m.extra and not m.comment and
                data_start <= offset and data[name_start:name_start+name_len] == m.filename.encode("ascii"), "invalid_zip_local_layout")
        position = data_start + compressed
        require(position <= offset, "invalid_zip_local_layout")
    require(position == offset, "unreferenced_zip_payload")


def review_package(artifact_path, manifest_path, expected_sha, variant, sdk):
    require(matches(SHA, expected_sha), "invalid_expected_sha")
    external = read_json(manifest_path, MAX_MANIFEST)
    executable, bundle = validate_build(external, expected_sha, variant, sdk, external=True)
    prefix = "Payload/" + executable + ".app/"
    allowed = {prefix + "Info.plist": (MAX_PLIST, 0o100644),
               prefix + "TestHostBuildInfo.plist": (MAX_MANIFEST, 0o100644),
               prefix + executable: (MAX_EXECUTABLE, 0o100755),
               prefix + "_CodeSignature/CodeResources": (MAX_RESOURCES, 0o100644)}
    with bounded_file(artifact_path, MAX_ARCHIVE) as (stream, size):
        require(size == external["artifact_bytes"], "artifact_size_mismatch")
        data = stream.read(size + 1)
        require(len(data) == size, "input_changed")
        require(hashlib.sha256(data).hexdigest() == external["artifact_sha256"], "artifact_sha256_mismatch")
    # Parse only the bounded byte snapshot: a concurrently growing file
    # cannot change the ZIP directory or produce unbounded reads.
    central_offset = validate_zip_envelope(data, allowed)
    with zipfile.ZipFile(io.BytesIO(data), "r") as archive:
        members = archive.infolist()
        require(len(members) == len(allowed) and len({m.filename for m in members}) == len(allowed) and
                {m.filename for m in members} == set(allowed), "missing_or_unexpected_archive_member")
        validate_zip_layout(data, members, central_offset)
        extracted = {}
        for m in members:
            cap, mode = allowed[m.filename]
            require(m.orig_filename == m.filename and not m.is_dir() and m.external_attr >> 16 == mode and
                    m.flag_bits == 0 and m.compress_type in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED), "unsafe_archive_member")
            extracted[m.filename] = member_bytes(data, m, cap)
    require(exact(plist_blob(extracted[prefix + "Info.plist"]), expected_info(variant, sdk)), "app_info_mismatch")
    embedded = plist_blob(extracted[prefix + "TestHostBuildInfo.plist"])
    validate_build(embedded, expected_sha, variant, sdk)
    require(exact(embedded, {k: v for k, v in external.items() if k not in ARTIFACT_KEYS}), "embedded_manifest_mismatch")
    validate_macho(extracted[prefix + executable], external["architecture"], sdk, external["sdk_version"])
    return {"structure_valid": True, "artifact_digest_matches_sidecar": True, "embedded_metadata_matches": True,
            "macho_target_matches": True, "code_signature_structure_present": True, "codesign_verified": False,
            "source_sha": expected_sha, "sdk": sdk, "architecture": external["architecture"], "variant": variant,
            "bundle_identifier": bundle, "artifact_sha256": external["artifact_sha256"]}

# The primary runner currently executes these cases in order, then records the
# five explicit gaps. Validate that a claimed partial run did not silently
# omit a case or iteration. A single report never certifies the matrix.
NORMAL_CASES = ("counter_exactly_once", "ax_unicode_role_bounds", "delay_appear_disappear_reset",
                "clipboard_unicode_input", "scroll_ground_truth", "drag_ground_truth", "multitouch_ground_truth",
                "runner_cancel_cleanup", "capture_marker_geometry", "template_ground_truth", "stored_frame_a_b")
MANUAL_CASES = (
    ("native_smart_wait", "run_test_host_smart_wait_companion_with_existing_script_runtime"),
    ("native_stop_late_callback", "owned_native_script_stop_not_available_on_this_runner"),
    ("ocr_boxes_and_emoji_glyphs", "task_91_does_not_advertise_boxes_or_emoji_recognition"),
    ("rotation_matrix", "manual_orientation_runs_required_no_system_setting_changed"),
    ("streamd_store_charge_cpu_fps", "existing_transport_has_no_verified_scoped_metrics_for_these_fields"),
)
CLIPBOARD_SKIPS = {"clipboard_snapshot_unsupported_or_changed", "external_clipboard_change_preserved"}
RUNTIMES = {"rootfull", "rootless", "roothide", "trollstore"}
WIRE_TASKS = {"24", "48", "61", "66", "67", "68", "69", "77", "78", "79", "80", "81", "91", "97"}


def validate_plan(plan):
    require(isinstance(plan, dict) and set(plan) == {"schema", "iterations", "duration_seconds", "idle_seconds",
            "device_requested", "device_authorized", "clipboard_authorized"} and plan["schema"] == "tlink_testhost_run_plan_v1",
            "missing_or_invalid_report_run_plan")
    require(integer(plan["iterations"], 1, 1000) and finite(plan["duration_seconds"], 5, 3600) and
            finite(plan["idle_seconds"], 0, 300), "invalid_report_run_limits")
    require(all(type(plan[k]) is bool for k in ("device_requested", "device_authorized", "clipboard_authorized")),
            "invalid_report_authorization")
    require(plan["device_requested"] == plan["device_authorized"] and
            (not plan["clipboard_authorized"] or plan["device_authorized"]), "invalid_report_authorization")
    return plan


def text_field(value, limit):
    return type(value) is str and 0 < len(value) <= limit


def validate_cases(cases, plan, status):
    require(type(cases) is list, "invalid_report_cases")
    total_normal = plan["iterations"] * len(NORMAL_CASES)
    require(len(cases) <= total_normal + len(MANUAL_CASES) + 1, "extra_report_case")
    cleanup = bool(cases and isinstance(cases[-1], dict) and cases[-1].get("name") == "owned_resource_cleanup")
    main = cases[:-1] if cleanup else cases
    if cleanup:
        require(exact(cases[-1], {"name": "owned_resource_cleanup", "status": "FAIL", "reason": "cleanup_unverified"}),
                "invalid_cleanup_case")
    counts = {"PASS": 0, "SKIP": 0, "FAIL": int(cleanup)}
    case_failed = False
    for position, case in enumerate(main):
        require(isinstance(case, dict) and not case_failed, "case_after_failure")
        if position >= total_normal:
            offset = position-total_normal
            require(offset < len(MANUAL_CASES), "extra_report_case")
            name, reason = MANUAL_CASES[offset]
            require(exact(case, {"name": name, "status": "SKIP", "reason": reason}), "missing_or_wrong_manual_gap")
            counts["SKIP"] += 1
            continue
        expected = NORMAL_CASES[position % len(NORMAL_CASES)]
        iteration = position // len(NORMAL_CASES) + 1
        require(set(case) == {"name", "iteration", "status", "reason", "elapsed_ms"} and case["name"] == expected and
                type(case["iteration"]) is int and case["iteration"] == iteration, "wrong_case_order_or_iteration")
        require(case["status"] in ("PASS", "SKIP", "FAIL") and text_field(case["reason"], 256) and
                finite(case["elapsed_ms"], 0, 10**8), "invalid_case_result")
        outcome, reason = case["status"], case["reason"]
        if outcome == "PASS":
            require(reason == "app_ground_truth_matched" and
                    (expected != "clipboard_unicode_input" or plan["clipboard_authorized"]), "false_case_success_or_permission")
        elif outcome == "SKIP":
            require(expected == "clipboard_unicode_input", "unexpected_automated_skip")
            require(reason in CLIPBOARD_SKIPS if plan["clipboard_authorized"] else reason == "clipboard_not_authorized",
                    "unexpected_clipboard_outcome")
        else:
            case_failed = True
        counts[outcome] += 1
    if status == "PARTIAL":
        require(len(main) == total_normal + len(MANUAL_CASES) and not cleanup and not case_failed, "incomplete_claimed_run")
    elif status == "SKIP":
        require(not cases, "unexpected_cases_without_device")
    return counts, cleanup


def self_metrics(value):
    require(isinstance(value, dict) and set(value) == {"source", "resident_bytes", "physical_footprint_bytes", "cpu_seconds"} and
            value["source"] == "self_mach_task_info", "invalid_self_metrics_scope")
    for key in ("resident_bytes", "physical_footprint_bytes"):
        require(value[key] is None or integer(value[key], 0, 2**64-1), "invalid_self_memory_metric")
    require(value["cpu_seconds"] is None or finite(value["cpu_seconds"], 0, 10**9), "invalid_self_cpu_metric")


def validate_metrics(metrics, plan, complete):
    require(isinstance(metrics, dict), "invalid_report_metrics")
    expected = {"roundtrip_ms_by_task", "sampled_memory", "runner_cancel_cleanup_ms"}
    if "idle_baseline" in metrics:
        expected.add("idle_baseline")
    require(set(metrics) == expected, "invalid_report_metrics")
    if complete:
        require(("idle_baseline" in metrics) == (plan["idle_seconds"] > 0), "missing_idle_observation")
    sampled = metrics["sampled_memory"]
    require(isinstance(sampled, dict) and set(sampled) == {"scope", "samples", "max_observed_resident_bytes", "max_observed_physical_footprint_bytes"} and
            sampled["scope"] == "TestHost_self_only_not_streamd" and integer(sampled["samples"], 0, 11001), "invalid_memory_scope")
    for key in ("max_observed_resident_bytes", "max_observed_physical_footprint_bytes"):
        require(sampled[key] is None or finite(sampled[key], 0, 2**64-1), "invalid_sampled_memory")
    if complete:
        require(sampled["samples"] == plan["iterations"]*len(NORMAL_CASES)+1, "incomplete_memory_observations")
    roundtrip = metrics["roundtrip_ms_by_task"]
    require(isinstance(roundtrip, dict) and set(roundtrip).issubset(WIRE_TASKS), "invalid_roundtrip_scope")
    if complete:
        require({"77", "78", "79", "81", "61", "66", "67", "48", "68", "69", "91"}.issubset(roundtrip), "missing_roundtrip_observations")
    for value in roundtrip.values():
        require(isinstance(value, dict) and set(value) == {"count", "p50", "p95", "p99"} and integer(value["count"], 1, 10**7) and
                all(finite(value[k], 0, 10**8) for k in ("p50", "p95", "p99")) and
                value["p50"] <= value["p95"] <= value["p99"], "invalid_roundtrip_metric")
    cancel = metrics["runner_cancel_cleanup_ms"]
    require(isinstance(cancel, dict) and set(cancel) == {"count", "p50", "p95", "scope"} and
            cancel["scope"] == "host_UP_to_TestHost_zero_touches_not_native_stop" and integer(cancel["count"], 0, plan["iterations"]) and
            finite(cancel["p50"], 0, 10**8) and finite(cancel["p95"], 0, 10**8) and cancel["p50"] <= cancel["p95"], "invalid_cancel_metric")
    if complete:
        require(cancel["count"] == plan["iterations"], "missing_cancel_observation")
    if "idle_baseline" in metrics:
        idle = metrics["idle_baseline"]
        require(isinstance(idle, dict) and set(idle) == {"scope", "seconds", "before", "after"} and
                idle["scope"] == "TestHost_self_only_not_streamd" and finite(idle["seconds"], 0, 300) and
                idle["seconds"] == plan["idle_seconds"] and idle["seconds"] > 0, "invalid_idle_observation")
        self_metrics(idle["before"])
        self_metrics(idle["after"])


def validate_observed(observed, expected_sha):
    require(isinstance(observed, dict) and set(observed) == {"build_sha", "build_dirty", "ios", "viewport"}, "invalid_testhost_observation")
    sha = observed["build_sha"]
    require(sha == "unknown" or matches(SHA, sha), "invalid_observed_testhost_sha")
    require(sha == "unknown" or sha == expected_sha, "observed_testhost_sha_mismatch")
    require(type(observed["build_dirty"]) is bool and observed["build_dirty"] is False, "dirty_observed_testhost")
    require(matches(re.compile(r"[0-9]{1,3}(?:\.[0-9]{1,3}){1,2}"), observed["ios"]), "invalid_observed_os")
    viewport = observed["viewport"]
    require(isinstance(viewport, dict) and set(viewport) == {"width", "height", "scale", "native_scale", "orientation",
            "orientation_verified", "source"} and viewport["source"] == "UIKit_window", "invalid_viewport_provenance")
    require(finite(viewport["width"], 1, 8192) and finite(viewport["height"], 1, 8192) and
            finite(viewport["scale"], 0.1, 8) and finite(viewport["native_scale"], 0.1, 8), "invalid_viewport_geometry")
    orientation = viewport["orientation"]
    require(orientation in ("unknown", "portrait", "portrait_upside_down", "landscape_left", "landscape_right") and
            viewport["orientation_verified"] is (orientation != "unknown"), "invalid_viewport_orientation")
    return sha == expected_sha, orientation


def review_report(report_path, expected_sha):
    report = read_json(report_path, MAX_REPORT)
    require(report.get("schema") == "tlink_testhost_qualification_v1", "wrong_or_unknown_report_schema")
    allowlist = {"schema", "runtime_requested", "package_runtime_verified", "device_verified", "cases", "metrics", "observed",
                 "ax_capability", "final_state", "error", "cancelled", "cleanup_errors", "status", "qualification_complete", "reason",
                 "runtime_sha_declared", "runtime_sha_verified", "device_label", "created_at_utc", "run_plan"}
    require(set(report).issubset(allowlist), "unknown_primary_report_fields")
    for key in ("device_verified", "package_runtime_verified", "runtime_sha_verified", "qualification_complete"):
        require(report.get(key) is False, "missing_or_false_report_qualification_flag")
    plan = validate_plan(report.get("run_plan"))
    status = report.get("status")
    require(status in ("SKIP", "PARTIAL", "FAIL"), "invalid_or_overstated_report_status")
    runtime = report.get("runtime_requested")
    require(type(runtime) is str and runtime in RUNTIMES, "invalid_report_runtime")
    declared = report.get("runtime_sha_declared")
    require(declared == "unknown" or matches(SHA, declared), "invalid_declared_runtime_sha")
    require(declared == "unknown" or declared == expected_sha, "declared_runtime_sha_mismatch")
    require(type(report.get("device_label")) is str and len(report["device_label"]) <= 80 and
            text_field(report.get("created_at_utc"), 64), "missing_report_provenance")
    try:
        created = datetime.fromisoformat(report["created_at_utc"])
    except ValueError as error:
        raise ReviewError("invalid_report_timestamp") from error
    require(created.tzinfo is not None and created.utcoffset() == timezone.utc.utcoffset(None), "invalid_report_timestamp")
    if "cancelled" in report:
        require(report["cancelled"] is True and status == "FAIL" and report.get("error") == "operator_cancelled", "invalid_cancellation_report")
    counts, cleanup = validate_cases(report.get("cases"), plan, status)
    if status == "SKIP":
        require(not plan["device_requested"] and report.get("reason") == "no_device_requested" and
                not any(k in report for k in ("observed", "metrics", "final_state", "error", "cleanup_errors")), "false_no_device_report")
    else:
        require(plan["device_requested"] and plan["device_authorized"], "missing_device_opt_in")
        executed = bool(report["cases"]) or any(k in report for k in ("metrics", "cleanup_errors", "observed", "ax_capability", "final_state"))
        if executed:
            require("metrics" in report and "cleanup_errors" in report and (("observed" in report) == ("ax_capability" in report)),
                    "incomplete_runner_observation")
            require("final_state" not in report or "observed" in report, "incomplete_runner_observation")
        if status == "PARTIAL":
            require("observed" in report and "ax_capability" in report and "metrics" in report and "final_state" in report and
                    "cleanup_errors" in report and "error" not in report and not report.get("cancelled", False), "missing_report_observation")
        else:
            require(counts["FAIL"] or text_field(report.get("error"), 256), "failure_without_reason")
    observed_match, orientation = False, "unknown"
    if "observed" in report:
        observed_match, orientation = validate_observed(report["observed"], expected_sha)
    if "ax_capability" in report:
        capability = report["ax_capability"]
        require(isinstance(capability, dict) and set(capability) == {"runtime", "service", "state", "implementation_version", "source"} and
                capability["runtime"] == ("trollstore" if runtime == "trollstore" else "rootfull"),
                "reported_wire_runtime_mismatch")
        require(all(capability[k] is None or text_field(capability[k], 256) for k in ("service", "state", "source")) and
                (capability["implementation_version"] is None or integer(capability["implementation_version"], 0, 2**32-1)),
                "invalid_reported_capability_metadata")
    if "cleanup_errors" in report:
        errors = report["cleanup_errors"]
        require(type(errors) is list and len(errors) <= 10000 and all(text_field(e, 256) for e in errors), "invalid_cleanup_evidence")
        require(not errors or cleanup, "hidden_cleanup_failure")
        if status == "PARTIAL":
            require(not errors and not cleanup, "unverified_cleanup")
    if "metrics" in report:
        validate_metrics(report["metrics"], plan, status == "PARTIAL")
        if status == "PARTIAL" and any(c.get("name") == "clipboard_unicode_input" and c.get("status") == "PASS" for c in report["cases"]):
            require("24" in report["metrics"]["roundtrip_ms_by_task"], "missing_clipboard_roundtrip_observation")
    if "final_state" in report:
        final = report["final_state"]
        require(isinstance(final, dict) and set(final) == {"active_touches", "metrics"} and
                integer(final["active_touches"], 0, 64), "invalid_final_state")
        self_metrics(final["metrics"])
        if status == "PARTIAL":
            require(final["active_touches"] == 0, "unverified_final_touch_cleanup")
    matched = declared == expected_sha
    blocked = status != "PARTIAL" or not observed_match or not matched
    reason = ("reported_failure" if status == "FAIL" else "no_device_requested" if status == "SKIP" else
              "runtime_sha_not_declared" if not matched else "testhost_sha_not_observed" if not observed_match else "partial_report_only")
    return {"reported_status": status, "review_blocked": blocked, "reason": reason,
            "reported_case_counts": counts, "requested_iterations": plan["iterations"],
            "runtime_requested": runtime, "reported_runtime_sha_matches": matched,
            "reported_testhost_sha_matches": observed_match, "reported_orientation": orientation,
            "runtime_sha_verified": False, "package_runtime_verified": False, "device_verified": False}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--artifact", required=True, type=Path, help="Inner .ipa or simulator ZIP from TestHost builder")
    parser.add_argument("--manifest", required=True, type=Path, help="Matching external TestHostBuildInfo.json with archive digest")
    parser.add_argument("--expected-sha", required=True, help="Exact intended full lowercase Git SHA")
    parser.add_argument("--variant", choices=("standard", "settings_candidate"), default="standard")
    parser.add_argument("--sdk", choices=("iphoneos", "iphonesimulator"), required=True)
    parser.add_argument("--report", type=Path, help="Optional primary TestHost runner JSON; standard device artifact only")
    args = parser.parse_args()
    result = {"schema": "tlink_testhost_evidence_review_v1", "status": "PARTIAL", "device_verified": False,
              "qualification_complete": False, "eligible_for_production": False,
              "artifact_authenticity_verified": False, "installed_runtime_verified": False,
              "warnings": ["structural_consistency_only", "codesign_and_device_identity_require_independent_review"]}
    try:
        result["package"] = review_package(args.artifact, args.manifest, args.expected_sha, args.variant, args.sdk)
        if args.report is not None:
            require(args.variant == "standard" and args.sdk == "iphoneos", "primary_report_requires_standard_device_package")
            result["report"] = review_report(args.report, args.expected_sha)
            if result["report"]["review_blocked"]:
                result["status"] = "BLOCKED"
        else:
            result["report"] = {"reported_status": "NOT_PROVIDED", "device_verified": False}
    except ReviewError as error:
        result.update(status="FAIL", error=str(error))
    except (ValueError, TypeError, KeyError, OSError, RecursionError, OverflowError, RuntimeError, zipfile.BadZipFile, zipfile.LargeZipFile, struct.error, plistlib.InvalidFileException, ExpatError, zlib.error):
        result.update(status="FAIL", error="invalid_or_unreadable_evidence")
    print(json.dumps(result, indent=2, allow_nan=False))
    return 0 if result["status"] == "PARTIAL" else 1


if __name__ == "__main__":
    raise SystemExit(main())
