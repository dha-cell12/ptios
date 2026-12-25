#!/usr/bin/env python3
"""Offline structural review of a TestHost candidate report, never a device PASS."""
import argparse
import hashlib
import json
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LIMIT = 32768
PHASES = {"not_started", "captured", "applying", "restore_pending", "restoring", "restored_reported",
          "external_change_preserved", "uncertain_manual_review", "closed_without_further_write"}
STATUSES = {"readback_matched", "invalid_request", "context_missing", "read_only", "unsupported", "device_qualification_pending",
            "busy", "unavailable", "provider_failed", "precondition_failed", "external_change_before_attempt", "write_uncertain",
            "readback_unavailable", "external_change_after_attempt", "readback_mismatch", "cancelled", "timeout", "output_limit",
            "cancelled_after_attempt", "timeout_after_attempt", "output_limit_after_attempt"}


def check(value, message):
    if not value:
        raise ValueError(message)


def level(value):
    return type(value) in (int, float) and 0 <= value <= 1 and math.isfinite(value)


def close(a, b, tolerance=0.000001):
    return level(a) and level(b) and abs(a - b) <= tolerance


def receipt(value):
    check(type(value) is dict, "invalid receipt")
    if value == {"status": "no_receipt_uncertain"}:
        return False
    check(value.get("schema") == "device_setting_mutation_candidate_v1" and type(value.get("version")) is int and value["version"] == 1, "receipt schema")
    check(value.get("status") in STATUSES, "receipt status")
    for key in ("ok", "attempted", "accepted", "readbackMatched", "mayHaveChanged", "verified", "deviceQualified"):
        check(type(value.get(key)) is bool, "receipt boolean")
    check(value["verified"] is False and value["deviceQualified"] is False, "false receipt qualification")
    check(value["mayHaveChanged"] == value["attempted"], "mutation uncertainty hidden")
    check(not value["accepted"] or value["attempted"], "accepted without attempt")
    check(not value["readbackMatched"] or value["accepted"], "matched without acceptance")
    matched = value["status"] == "readback_matched"
    check(value["ok"] == matched, "receipt success mismatch")
    if matched:
        check(value["attempted"] and value["accepted"] and value["readbackMatched"] and level(value.get("before")) and level(value.get("observedAfter")), "invalid matched receipt")
    return matched


def validate(report):
    check(type(report) is dict, "report object required")
    check(report.get("schema") == "tlink_settings_candidate_qualification_v1" and report.get("status") == "PARTIAL", "report schema/status")
    check(report.get("scope") == "foreground_testhost_candidate_only", "runtime scope")
    for key in ("device_verified", "qualification_complete", "production_write_supported", "root_runtime_qualified", "streamd_runtime_qualified"):
        check(report.get(key) is False, "false device/runtime qualification")
    check(report.get("phase") in PHASES and level(report.get("original")), "phase/original")
    check(type(report.get("intent_pending")) is bool and type(report.get("needs_manual_attention")) is bool, "journal state")
    if report["intent_pending"]:
        check(report["needs_manual_attention"], "pending intent requires attention")
    check(report.get("operator_observation") in {"not_recorded", "declared_match", "declared_mismatch"}, "operator observation")
    check(report.get("observation_provenance") == "operator_declaration_not_independent_verification", "observation provenance")
    build = report.get("build")
    check(type(build) is dict and build.get("variant") == "settings_candidate" and build.get("mutating_test_target") is True, "wrong build variant")
    check(build.get("bundle_identifier") == "com.tlinkauto.testhost.settingscandidate" and build.get("production_write_supported") is False and build.get("device_verified") is False, "build qualification")
    check(type(build.get("simulator")) is bool, "build SDK provenance")
    check(build.get("schema") == "tlink_testhost_build_v1" and type(build.get("source_dirty")) is bool, "build source provenance")
    sha = build.get("source_sha")
    check(type(sha) is str and len(sha) == 40 and all(c in "0123456789abcdef" for c in sha), "build SHA")
    check(build.get("sdk") == ("iphonesimulator" if build["simulator"] else "iphoneos") and build.get("architecture") in {"arm64", "x86_64"}, "SDK architecture")
    check(type(report.get("ios")) is str and 0 < len(report["ios"]) <= 32 and all(c in "0123456789." for c in report["ios"]), "OS provenance")
    for key in ("candidate_native_source_sha256", "candidate_generated_source_sha256"):
        digest = build.get(key)
        check(type(digest) is str and len(digest) == 64 and all(c in "0123456789abcdef" for c in digest), "source digest")
    matched = {}
    for key in ("mutation_receipt", "restore_receipt"):
        if key in report:
            matched[key] = receipt(report[key])
            if report[key].get("attempted"):
                check(report.get("production_denial_observed") is True, "missing production denial observation")
            if report[key] == {"status": "no_receipt_uncertain"}:
                check(report["phase"] in {"uncertain_manual_review", "closed_without_further_write"} and report["needs_manual_attention"], "lost receipt requires review")
            if report[key].get("attempted") and report["phase"] in {"not_started", "captured"}:
                check(False, "attempt hidden by idle phase")
    if report["phase"] in {"restore_pending", "restored_reported"}:
        check(matched.get("mutation_receipt") and close(report["mutation_receipt"]["before"], report["original"]), "missing owned mutation")
    if report["phase"] == "restore_pending":
        check(report["needs_manual_attention"], "owned value needs explicit restore/review")
    if report["phase"] == "uncertain_manual_review":
        check(report["needs_manual_attention"], "uncertainty requires review")
    if report["phase"] == "restored_reported":
        check(matched.get("restore_receipt") and not report["intent_pending"] and not report["needs_manual_attention"], "false restoration")
        check(close(report["restore_receipt"]["before"], report["mutation_receipt"]["observedAfter"]), "restore ownership mismatch")
        check(close(report["restore_receipt"]["observedAfter"], report["original"], 0.01), "restore target mismatch")
        observed = report.get("observer", {})
        check(observed.get("source") == "separate_UIScreen_getter_not_independent_OS_verification" and close(observed.get("first"), observed.get("second")) and
              close(observed.get("second"), report["restore_receipt"]["observedAfter"]), "observer mismatch")
    current = (ROOT / "shared/TLinkSettingMutationNative.mm").read_bytes().replace(b"\r\n", b"\n")
    return {"schema": "settings_candidate_review_v1", "status": "PARTIAL", "device_verified": False,
            "eligible_for_production": False, "root_runtime_qualified": False, "streamd_runtime_qualified": False,
            "current_native_source_matches": hashlib.sha256(current).hexdigest() == build["candidate_native_source_sha256"],
            "simulator": build["simulator"], "reported_phase": report["phase"], "needs_manual_attention": report["needs_manual_attention"], "intent_pending": report["intent_pending"],
            "warnings": ["build_and_operator_metadata_not_independently_verified", "same_getter_is_not_physical_brightness_ground_truth", "device_and_runtime_review_required"]}


def load(path):
    check(Path(path).is_file(), "regular report file required")
    with Path(path).open("rb") as stream:
        data = stream.read(LIMIT + 1)
    check(len(data) <= LIMIT, "report too large")
    def constant(_):
        raise ValueError("non-finite JSON number")
    def number(text):
        value = float(text)
        check(math.isfinite(value), "non-finite JSON number")
        return value
    def pairs(items):
        value = {}
        for key, item in items:
            check(key not in value, "duplicate JSON key")
            value[key] = item
        return value
    return json.loads(data, parse_constant=constant, parse_float=number, object_pairs_hook=pairs)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("report", type=Path)
    args = parser.parse_args()
    try:
        result = validate(load(args.report))
    except (ValueError, TypeError, KeyError, OSError, RecursionError):
        print(json.dumps({"status": "FAIL", "device_verified": False, "eligible_for_production": False, "error": "invalid_candidate_report"}))
        return 1
    print(json.dumps(result, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
