#!/usr/bin/env python3
"""Opt-in TestHost qualification through existing TLink tasks, with app ground truth."""
import argparse
import base64
import json
import math
from pathlib import Path
import re
import socket
import time
from contextlib import contextmanager
from datetime import datetime, timezone

# Reuse the existing benchmark's socket setup, wire touch encoder and percentile
# convention. This subclass supplies a strict, bounded legacy receive/request.
from benchmark_pc_tlinkauto import TLinkautoClient, touch_payload, percentile

BUNDLE = "com.tlinkauto.testhost"
PREFIX = "tlink.testhost."
UNICODE = "Lỗi thử nghiệm tiếng Việt 🚦"
MAX_WIRE = 1024 * 1024
TASKS = {24, 48, 61, 66, 67, 68, 69, 77, 78, 79, 80, 81, 91, 97}


class QualificationError(RuntimeError):
    pass


class SkipCase(QualificationError):
    pass


class Cancelled(QualificationError):
    pass


def check(condition, reason):
    if not condition:
        raise QualificationError(reason)


def encode(value):
    return base64.b64encode(json.dumps(value, ensure_ascii=False, separators=(",", ":"), allow_nan=False).encode()).decode()


def strict_json(value):
    def invalid(_):
        raise QualificationError("nonstandard_json_constant")
    def finite(text):
        number = float(text)
        check(math.isfinite(number), "nonfinite_json_number")
        return number
    def pairs(items):
        result = {}
        for key, item in items:
            check(key not in result, "duplicate_json_key")
            result[key] = item
        return result
    return json.loads(value, parse_constant=invalid, parse_float=finite, object_pairs_hook=pairs)


def valid_handle(value):
    return isinstance(value, str) and re.fullmatch(r"[1-9][0-9]{0,9}", value) is not None and int(value) <= 2147483647


class Client(TLinkautoClient):
    def __init__(self, host, port=6000, timeout=5.0, duration=120.0):
        super().__init__(host, port, "v0", timeout)
        self.deadline = time.monotonic() + duration
        self.samples = {}

    def connect(self):
        remaining = min(self.timeout, self.deadline - time.monotonic())
        check(remaining > 0, "qualification_connect_deadline")
        timeout = self.timeout
        try:
            self.timeout = remaining
            super().connect()
        finally:
            self.timeout = timeout

    def request(self, task, *args):
        check(task in TASKS, "task_not_in_qualification_scope")
        fields = [str(value) for value in args]
        check(all(not any(c in value for c in ("\r", "\n", "\0", ";;")) for value in fields), "invalid_wire_field")
        payload = (f"{task:02d}" + ";;".join(fields) + "\r\n").encode()
        check(len(payload) <= 8192, "request_too_large")
        started = time.monotonic()
        limit = min(self.deadline, started + self.timeout)
        check(self.sock is not None, "not_connected")
        check(limit > started, "qualification_request_deadline")
        try:
            self.sock.settimeout(max(0.001, limit - started))
            self._send(payload)
            while b"\n" not in self.v0_buf:
                remaining = limit - time.monotonic()
                if remaining <= 0:
                    raise TimeoutError("qualification_request_deadline")
                self.sock.settimeout(remaining)
                chunk = self.sock.recv(min(8192, MAX_WIRE + 1 - len(self.v0_buf)))
                check(chunk, "truncated_response")
                self.v0_buf.extend(chunk)
                check(len(self.v0_buf) <= MAX_WIRE, "response_too_large")
            newline = self.v0_buf.index(10) + 1
            line = bytes(self.v0_buf[:newline])
            del self.v0_buf[:newline]
            check(not self.v0_buf, "unexpected_unsolicited_response")
            check(time.monotonic() < limit, "qualification_request_deadline")
            check(line.endswith(b"\r\n") and b"\0" not in line and b"\r" not in line[:-2], "invalid_response_framing")
            parts = line[:-2].decode("utf-8", errors="strict").split(";;")
            check(parts[0] == "0", "task_%d_failed:%s" % (task, ";;".join(parts[1:])[:160]))
            return parts[1:]
        except BaseException:
            # Never replay an action after uncertain response delivery.
            self.close()
            raise
        finally:
            self.samples.setdefault(str(task), []).append((time.monotonic() - started) * 1000)

    def json(self, task, value=None):
        parts = self.request(task, *([] if value is None else [encode(value)]))
        check(len(parts) == 1, "invalid_json_response_columns")
        result = strict_json(base64.b64decode(parts[0], validate=True).decode("utf-8"))
        check(isinstance(result, dict), "invalid_json_response_type")
        check(result.get("ok") is not False and not result.get("error"), "query_error:" + str(result.get("error")))
        return result

    def cleanup(self, task, *args):
        check(task in (48, 61, 67), "invalid_cleanup_task")
        if task in (48, 67):
            check(len(args) == (2 if task == 48 else 1) and (task != 48 or args[0] == 3) and valid_handle(str(args[-1])), "invalid_cleanup_handle")
        else:
            check(len(args) == 2 and re.fullmatch(r"100[01][0-9]{10}", str(args[1])) is not None, "cleanup_only_owned_up")
        # Cleanup uses a bounded fresh connection if the previous reply failed.
        previous = self.deadline
        self.deadline = time.monotonic() + 2
        try:
            if self.sock is None:
                self.connect()
            return self.request(task, *args)
        finally:
            self.deadline = previous


def complete(result):
    check(result.get("partial") is False and result.get("truncated") is False, "ui_snapshot_incomplete")
    check(result.get("context_changed") is False, "ui_context_changed_or_unverified")
    check(result.get("bundle_id") == BUNDLE and type(result.get("pid")) is int and result["pid"] > 0, "testhost_not_foreground")


def number(value, low, high, name):
    check(type(value) in (int, float) and math.isfinite(value) and low <= value <= high, "invalid_" + name)
    return value


def ground_truth(snapshot):
    complete(snapshot)
    elements = snapshot.get("elements", [])
    check(isinstance(elements, list) and len(elements) <= 1000, "invalid_ax_elements")
    found = [e for e in elements if e.get("identifier") == PREFIX + "state"]
    check(len(found) == 1, "testhost_ground_truth_missing_or_ambiguous")
    text = found[0].get("value", "")
    check(isinstance(text, str) and len(text.encode()) <= 32768, "invalid_ground_truth_value")
    state = strict_json(text)
    check(state.get("schema") == "tlink_testhost_state_v1" and state.get("bundle_id") == BUNDLE, "ground_truth_schema")
    for field in ("generation", "revision", "counter", "active_touches", "peak_touches", "drag_drops", "scroll_events"):
        number(state.get(field), 0, 2**64 - 1, field)
    viewport = state.get("viewport", {})
    for field, low, high in (("width", 1, 8192), ("height", 1, 8192), ("scale", 0.1, 8)):
        number(viewport.get(field), low, high, field)
    check(state.get("frame") in ("A", "B"), "invalid_frame_marker")
    return state


class Runner:
    def __init__(self, client, runtime, clipboard=False, clock=time.monotonic, sleep=time.sleep):
        self.client, self.runtime, self.clipboard = client, runtime, clipboard
        self.clock, self.sleep = clock, sleep
        self.pid = None
        self.frames, self.images, self.held = set(), set(), {}
        self.cleanup_errors = []
        self.cancelled = False
        self.clipboard_started = False
        self.cancel_cleanup_ms = []

    def context(self, result):
        complete(result)
        check(result.get("runtime") == ("trollstore" if self.runtime == "trollstore" else "rootfull"), "runtime_mismatch")
        if self.pid is None:
            self.pid = result["pid"]
        check(result["pid"] == self.pid, "testhost_process_changed")

    def snapshot(self):
        value = self.client.json(78, {"visibleOnly": True, "maxElements": 1000, "timeoutMs": 1500})
        self.context(value)
        return value

    def state(self):
        return ground_truth(self.snapshot())

    def poll(self, predicate, seconds=3.0):
        deadline = self.clock() + seconds
        while True:
            if self.cancelled:
                raise Cancelled("runner_cancelled")
            state = self.state()
            if predicate(state):
                return state
            check(self.clock() < deadline, "ground_truth_timeout")
            self.sleep(min(0.05, max(0, deadline - self.clock())))

    def tap(self, suffix):
        self.snapshot()
        selector = {"identifier": PREFIX + suffix, "match": "exact", "visibleOnly": True,
                    "clickableOnly": True, "maxElements": 1000, "timeoutMs": 1500}
        found = self.client.json(79, selector)
        self.context(found)
        check(found.get("found") is True and found.get("match_count") == 1, "action_selector_not_unique")
        result = self.client.json(81, selector)
        self.context(result)
        check(result.get("tapped") is True, "tap_not_committed")

    def reset(self):
        before = self.state()
        check(before["active_touches"] == 0, "preexisting_touch_refuse_reset")
        self.tap("reset")
        state = self.poll(lambda s: s["generation"] > before["generation"])
        check(state["counter"] == 0 and state["frame"] == "A" and state["active_touches"] == 0, "reset_ground_truth")
        return state

    def rect(self, state, key, inset=0):
        rect = state.get("regions", {}).get(key, {})
        x, y = number(rect.get("x"), 0, 8192, "region_x"), number(rect.get("y"), 0, 8192, "region_y")
        w, h = number(rect.get("width"), 1, 8192, "region_width"), number(rect.get("height"), 1, 8192, "region_height")
        check(x + w <= state["viewport"]["width"] + 1 and y + h <= state["viewport"]["height"] + 1, "region_not_fully_visible")
        check(w > 2 * inset and h > 2 * inset, "region_too_small")
        return x + inset, y + inset, w - 2 * inset, h - 2 * inset

    def touches(self, events, state):
        self.snapshot()  # Revalidate foreground before each non-cleanup frame.
        scale = state["viewport"]["scale"]
        encoded = []
        for phase, finger, x, y in events:
            check(finger in (0, 1) and phase in (0, 1, 2), "invalid_owned_touch")
            number(x, 0, state["viewport"]["width"] - 0.01, "touch_x")
            number(y, 0, state["viewport"]["height"] - 0.01, "touch_y")
            check(x * scale < 9999.9 and y * scale < 9999.9, "touch_wire_overflow")
            encoded.append(touch_payload(phase, finger, x * scale, y * scale)[1:])
            # Track DOWN before delivery: a failed reply can follow commit.
            if phase in (1, 2):
                self.held[finger] = (x * scale, y * scale)
        self.client.touch_seq += 1
        data = self.client.request(61, self.client.touch_seq, str(len(events)) + "".join(encoded))
        check(data and data[0] == str(self.client.touch_seq), "touch_ack_sequence_mismatch")
        for phase, finger, _, _ in events:
            if phase == 0:
                self.held.pop(finger, None)

    def lift(self):
        errors = []
        for finger, (x, y) in list(self.held.items()):
            try:
                self.client.touch_seq += 1
                self.client.cleanup(61, self.client.touch_seq, touch_payload(0, finger, x, y))
                self.held.pop(finger, None)
            except Exception as exc:
                errors.append(type(exc).__name__)
        self.cleanup_errors.extend(errors)
        check(not errors, "owned_touch_cleanup_failed")

    def swipe(self, start, end, state, finger=0):
        try:
            self.touches([(1, finger, *start)], state)
            for index in range(1, 11):
                self.sleep(0.03)
                point = tuple(start[i] + (end[i] - start[i]) * index / 10 for i in (0, 1))
                self.touches([(2, finger, *point)], state)
            self.touches([(0, finger, *end)], state)
        finally:
            self.lift()

    @contextmanager
    def frame(self):
        self.snapshot()
        data = self.client.request(66, 1, 1, 5000)
        check(len(data) >= 5 and valid_handle(data[0]), "invalid_frame_response")
        fid = data[0]
        self.frames.add(fid)
        try:
            yield fid, data
        finally:
            self.client.cleanup(67, fid)
            self.frames.discard(fid)

    def counter(self):
        self.reset()
        self.tap("increment")
        check(self.poll(lambda s: s["counter"] >= 1)["counter"] == 1, "counter_not_exactly_once")

    def ax(self):
        snapshot = self.snapshot()
        rows = [e for e in snapshot["elements"] if e.get("identifier") == PREFIX + "increment"]
        check(len(rows) == 1 and rows[0].get("role") == "button", "ax_identifier_role")
        rect = rows[0].get("frame", {})
        check(rect.get("width", 0) > 0 and rect.get("height", 0) > 0, "ax_bounds")
        check(self.state().get("unicode") == UNICODE, "unicode_ground_truth")

    def delayed(self):
        self.reset()
        self.tap("delay")
        self.poll(lambda s: s["delayed_visible"] is True)
        self.tap("hideDelay")
        self.poll(lambda s: s["delayed_visible"] is False)
        self.tap("delay")
        self.reset()
        revision = self.state()["revision"]
        self.sleep(0.7)
        after = self.state()
        check(not after["delayed_visible"] and not after["delay_pending"] and after["revision"] == revision, "stale_delay_after_reset")

    def clipboard_unicode(self):
        if not self.clipboard:
            raise SkipCase("clipboard_not_authorized")
        self.reset()
        self.clipboard_started = True
        self.tap("copy")
        if self.state()["clipboard"] != "owned":
            self.clipboard_started = False
            raise SkipCase("clipboard_snapshot_unsupported_or_changed")
        try:
            self.tap("input")
            self.client.request(24, 5)  # Existing paste path; does not overwrite clipboard.
            self.poll(lambda s: s.get("text") == UNICODE)
        finally:
            self.tap("restore")
            status = self.state()["clipboard"]
            self.clipboard_started = False
            if status == "external_change_preserved":
                raise SkipCase("external_clipboard_change_preserved")
            check(status == "restored", "clipboard_restoration_not_verified")

    def scroll(self):
        self.reset()
        before = self.state()
        x, y, w, h = self.rect(before, "list", 8)
        self.swipe((x + w / 2, y + h * 0.8), (x + w / 2, y + h * 0.15), before)
        self.poll(lambda s: s["scroll_events"] > 0 and s["scroll_y"] > 10)

    def drag(self):
        self.reset()
        self.tap("gestures")
        state = self.state()
        x, y, w, h = self.rect(state, "drag")
        dx, dy, dw, dh = self.rect(state, "drop")
        self.swipe((x + w / 2, y + h / 2), (dx + dw / 2, dy + dh / 2), state)
        self.poll(lambda s: s["drag_drops"] == 1)

    def multitouch(self, cancel=False):
        self.reset()
        self.tap("gestures")
        state = self.state()
        x, y, w, h = self.rect(state, "touchpad", 10)
        points = [(x + w / 3, y + h / 2), (x + 2 * w / 3, y + h / 2)]
        try:
            self.touches([(1, i, *point) for i, point in enumerate(points)], state)
            self.poll(lambda s: s["active_touches"] == 2 and s["peak_touches"] == 2)
            if cancel:
                self.cancelled = True
                try:
                    self.poll(lambda _: False)
                except Cancelled:
                    pass
                else:
                    raise QualificationError("cancel_not_observed")
            else:
                self.touches([(2, i, point[0], point[1] + 5) for i, point in enumerate(points)], state)
        finally:
            self.cancelled = False
            cleanup_start = self.clock()
            self.lift()
        self.poll(lambda s: s["active_touches"] == 0 and s["touch_ended"] == 2)
        if cancel:
            self.cancel_cleanup_ms.append((self.clock() - cleanup_start) * 1000)

    def vision(self):
        self.reset()
        self.tap("vision")
        self.sleep(0.1)
        state = self.state()
        x, y, w, h = self.rect(state, "color", 8)
        with self.frame() as (fid, data):
            scale = float(data[4])
            check(abs(float(data[1]) - state["viewport"]["width"] * scale) <= 1 and
                  abs(float(data[2]) - state["viewport"]["height"] * scale) <= 1, "capture_geometry_mismatch")
            rgb = self.client.request(69, fid, "pick", round((x + w / 2) * scale), round((y + h / 2) * scale), "pixel", 5000)
            check(len(rgb) >= 3 and all(abs(int(rgb[i]) - (224, 32, 32)[i]) <= 6 for i in range(3)), "capture_marker_color")

    def template(self):
        self.reset()
        self.tap("vision")
        self.sleep(0.1)
        state = self.state()
        x, y, w, h = self.rect(state, "template", 2)
        scale = state["viewport"]["scale"]
        region = [round(value * scale) for value in (x, y, w, h)]
        image = self.client.request(48, 1, *region)
        check(len(image) >= 3 and valid_handle(image[0]), "invalid_template_response")
        identifier = image[0]
        self.images.add(identifier)
        try:
            with self.frame() as (fid, _):
                result = self.client.request(68, fid, identifier, *region, 0.98, 1, 1, 1, 1, "pixel", 5000)
                check(len(result) >= 4 and abs(int(result[0]) - region[0]) <= 2 and abs(int(result[1]) - region[1]) <= 2, "template_ground_truth_location")
        finally:
            self.client.cleanup(48, 3, identifier)
            self.images.discard(identifier)

    def ocr(self, fid, region):
        text = self.client.request(91, fid, *region, "eng", 1, 7, "", 1, 0, "pixel", 5000)
        check(len(text) >= 6, "invalid_ocr_response")
        return " ".join(base64.b64decode(text[0], validate=True).decode("utf-8").split())

    def parity(self):
        self.reset()
        self.tap("vision")
        self.sleep(0.1)
        state = self.state()
        region = [round(value * state["viewport"]["scale"]) for value in self.rect(state, "marker")]
        with self.frame() as (fid, _):
            self.tap("toggleFrame")
            self.poll(lambda s: s["frame"] == "B")
            self.sleep(0.1)
            check(self.ocr(fid, region) == "FRAME A", "stored_frame_recaptured_or_ocr_mismatch")
        with self.frame() as (fid, _):
            check(self.ocr(fid, region) == "FRAME B", "fresh_frame_b_ocr_mismatch")

    def cleanup(self):
        try:
            self.lift()
        except Exception:
            pass
        for task, identifiers in ((67, self.frames), (48, self.images)):
            for identifier in list(identifiers):
                try:
                    self.client.cleanup(task, *([3, identifier] if task == 48 else [identifier]))
                    identifiers.discard(identifier)
                except Exception as exc:
                    self.cleanup_errors.append(type(exc).__name__)
        if self.clipboard_started:
            previous = self.client.deadline
            self.client.deadline = time.monotonic() + 2
            try:
                if self.client.sock is None:
                    self.client.connect()
                self.tap("restore")
                check(self.state()["clipboard"] in ("restored", "external_change_preserved"), "clipboard_cleanup_unverified")
                self.clipboard_started = False
            except Exception as exc:
                self.cleanup_errors.append(type(exc).__name__)
            finally:
                self.client.deadline = previous


def execute(runner, iterations=1, idle_seconds=0):
    report = {"schema": "tlink_testhost_qualification_v1", "runtime_requested": runner.runtime,
              "package_runtime_verified": False, "device_verified": False, "cases": [], "metrics": {}}
    memory = {"scope": "TestHost_self_only_not_streamd", "samples": 0,
              "max_observed_resident_bytes": None, "max_observed_physical_footprint_bytes": None}
    def sample(state):
        values = state.get("metrics", {})
        memory["samples"] += 1
        for key in ("resident_bytes", "physical_footprint_bytes"):
            value = values.get(key)
            if type(value) in (int, float) and math.isfinite(value) and value >= 0:
                previous = memory["max_observed_" + key]
                memory["max_observed_" + key] = max(previous or 0, value)
    try:
        capability = runner.client.json(77)
        state = runner.state()
        sample(state)
        report["observed"] = {key: state.get(key) for key in ("build_sha", "build_dirty", "ios", "viewport")}
        report["ax_capability"] = {key: capability.get(key) for key in ("runtime", "service", "state", "implementation_version", "source")}
        if idle_seconds:
            before = state.get("metrics", {})
            runner.sleep(idle_seconds)
            after = runner.state().get("metrics", {})
            report["metrics"]["idle_baseline"] = {"seconds": idle_seconds, "before": before, "after": after,
                                                      "scope": "TestHost_self_only_not_streamd"}
        tests = [("counter_exactly_once", runner.counter), ("ax_unicode_role_bounds", runner.ax),
                 ("delay_appear_disappear_reset", runner.delayed), ("clipboard_unicode_input", runner.clipboard_unicode),
                 ("scroll_ground_truth", runner.scroll), ("drag_ground_truth", runner.drag),
                 ("multitouch_ground_truth", runner.multitouch), ("runner_cancel_cleanup", lambda: runner.multitouch(True)),
                 ("capture_marker_geometry", runner.vision), ("template_ground_truth", runner.template),
                 ("stored_frame_a_b", runner.parity)]
        for iteration in range(iterations):
            for name, operation in tests:
                started = runner.clock()
                result = {"name": name, "iteration": iteration + 1}
                try:
                    operation()
                    result.update(status="PASS", reason="app_ground_truth_matched")
                except SkipCase as exc:
                    result.update(status="SKIP", reason=str(exc))
                except Exception as exc:
                    result.update(status="FAIL", reason=type(exc).__name__ + ":" + str(exc)[:180])
                result["elapsed_ms"] = (runner.clock() - started) * 1000
                report["cases"].append(result)
                # Uncertain input, context or I/O stops the suite; no action replay.
                if result["status"] == "FAIL":
                    raise QualificationError("case_failed:" + name)
                sample(runner.state())
        for name, reason in (("native_smart_wait", "run_test_host_smart_wait_companion_with_existing_script_runtime"),
                             ("native_stop_late_callback", "owned_native_script_stop_not_available_on_this_runner"),
                             ("ocr_boxes_and_emoji_glyphs", "task_91_does_not_advertise_boxes_or_emoji_recognition"),
                             ("rotation_matrix", "manual_orientation_runs_required_no_system_setting_changed"),
                             ("streamd_store_charge_cpu_fps", "existing_transport_has_no_verified_scoped_metrics_for_these_fields")):
            report["cases"].append({"name": name, "status": "SKIP", "reason": reason})
        final = runner.state()
        report["final_state"] = {key: final.get(key) for key in ("active_touches", "metrics")}
    except KeyboardInterrupt:
        report["error"] = "operator_cancelled"
        report["cancelled"] = True
    except Exception as exc:
        report["error"] = type(exc).__name__ + ":" + str(exc)[:180]
    finally:
        runner.cleanup()
        report["cleanup_errors"] = runner.cleanup_errors
        if runner.cleanup_errors or runner.held or runner.frames or runner.images:
            report["cases"].append({"name": "owned_resource_cleanup", "status": "FAIL", "reason": "cleanup_unverified"})
        report["metrics"]["roundtrip_ms_by_task"] = {
            task: {"count": len(values), "p50": percentile(values, 50), "p95": percentile(values, 95), "p99": percentile(values, 99)}
            for task, values in runner.client.samples.items() if values}
        report["metrics"]["sampled_memory"] = memory
        values = runner.cancel_cleanup_ms
        report["metrics"]["runner_cancel_cleanup_ms"] = {"count": len(values), "p50": percentile(values, 50),
                                                           "p95": percentile(values, 95), "scope": "host_UP_to_TestHost_zero_touches_not_native_stop"}
    failed = "error" in report or any(case["status"] == "FAIL" for case in report["cases"])
    report["status"] = "FAIL" if failed else "PARTIAL" if any(case["status"] == "SKIP" for case in report["cases"]) else "PASS"
    report["qualification_complete"] = False  # No single run certifies the device/runtime/orientation matrix.
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host")
    parser.add_argument("--port", type=int, default=6000)
    parser.add_argument("--runtime", choices=["rootfull", "rootless", "roothide", "trollstore"], default="trollstore")
    parser.add_argument("--device-authorized", action="store_true", help="Explicit opt-in for actions on a dedicated TestHost device")
    parser.add_argument("--clipboard-authorized", action="store_true")
    parser.add_argument("--runtime-sha", default="unknown", help="Operator-declared installed runtime commit; not remotely attested")
    parser.add_argument("--device-label", default="unspecified", help="Non-sensitive operator label; no serial/UDID")
    parser.add_argument("--iterations", type=int, default=1)
    parser.add_argument("--idle-seconds", type=float, default=0)
    parser.add_argument("--duration", type=float, default=120)
    parser.add_argument("--output", type=Path, default=Path("testhost-result.json"))
    args = parser.parse_args()
    if not (1 <= args.port <= 65535 and 1 <= args.iterations <= 1000 and math.isfinite(args.duration) and 5 <= args.duration <= 3600 and math.isfinite(args.idle_seconds) and 0 <= args.idle_seconds <= 300):
        parser.error("invalid qualification limits")
    if args.runtime_sha != "unknown" and re.fullmatch(r"[0-9a-f]{40}", args.runtime_sha) is None:
        parser.error("runtime-sha must be a full lowercase Git SHA")
    if args.host and not args.device_authorized:
        parser.error("--device-authorized is required before contacting a device")
    if not args.host:
        report = {"schema": "tlink_testhost_qualification_v1", "status": "SKIP", "reason": "no_device_requested",
                  "device_verified": False, "qualification_complete": False, "cases": []}
    else:
        client = Client(args.host, args.port, duration=args.duration)
        try:
            client.connect()
            report = execute(Runner(client, args.runtime, args.clipboard_authorized), args.iterations, args.idle_seconds)
        except Exception as exc:
            report = {"schema": "tlink_testhost_qualification_v1", "status": "FAIL", "error": type(exc).__name__, "device_verified": False, "qualification_complete": False, "cases": []}
        finally:
            client.close()
    # Record the exact requested case plan even for a no-device/connection
    # failure report. The offline reviewer can detect incomplete/extra cases;
    # this does not attest the installed runtime or authorize a device action.
    report["runtime_requested"] = args.runtime
    report["package_runtime_verified"] = False
    report["run_plan"] = {"schema": "tlink_testhost_run_plan_v1", "iterations": args.iterations,
                          "duration_seconds": args.duration, "idle_seconds": args.idle_seconds,
                          "device_requested": bool(args.host),
                          "device_authorized": bool(args.host and args.device_authorized),
                          "clipboard_authorized": bool(args.host and args.clipboard_authorized)}
    report["runtime_sha_declared"] = args.runtime_sha
    report["runtime_sha_verified"] = False
    report["device_label"] = args.device_label[:80]
    report["created_at_utc"] = datetime.now(timezone.utc).isoformat()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2, allow_nan=False) + "\n", encoding="utf-8")
    print(json.dumps({key: report[key] for key in ("schema", "status", "qualification_complete")}, ensure_ascii=False))
    return 1 if report["status"] == "FAIL" else 0


if __name__ == "__main__":
    raise SystemExit(main())
