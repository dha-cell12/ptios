import base64
import hashlib
from copy import deepcopy
from contextlib import redirect_stderr, redirect_stdout
import io
import json
import plistlib
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import threading
import time
import unittest
import zipfile
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import qualify_tlink_testhost as q
import build_tlink_testhost as builder


class Clock:
    def __init__(self):
        self.now = 0.0

    def __call__(self):
        return self.now

    def sleep(self, seconds):
        self.now += seconds


class FixtureClient:
    """Independent app observations for the real runner, not a fake PASS report."""
    def __init__(self, clock):
        self.clock = clock
        self.touch_seq = 0
        self.samples = {}
        self.deadline = 120
        self.sock = True
        self.frames = {}
        self.images = set()
        self.next_handle = 1
        self.held = set()
        self.due = None
        self.page = "controls"
        self.mode = "normal"
        self.calls = []
        self.dragging = False
        self.scrolling = False
        self.state = {"schema": "tlink_testhost_state_v1", "bundle_id": q.BUNDLE, "build_sha": "a" * 40,
                      "build_dirty": False, "ios": "fixture", "generation": 1, "revision": 1,
                      "counter": 0, "active_touches": 0, "peak_touches": 0, "touch_ended": 0,
                      "drag_drops": 0, "scroll_events": 0, "scroll_y": 0, "frame": "A", "text": "",
                      "unicode": q.UNICODE, "clipboard": "not_requested", "delayed_visible": False,
                      "delay_pending": False, "viewport": {"width": 400, "height": 800, "scale": 2, "orientation": "portrait"},
                      "regions": {"list": {"x": 10, "y": 350, "width": 380, "height": 140},
                                  "touchpad": {"x": 10, "y": 150, "width": 380, "height": 130},
                                  "drag": {"x": 18, "y": 345, "width": 60, "height": 50},
                                  "drop": {"x": 300, "y": 335, "width": 80, "height": 70},
                                  "marker": {"x": 10, "y": 100, "width": 380, "height": 80},
                                  "color": {"x": 10, "y": 250, "width": 380, "height": 56},
                                  "template": {"x": 10, "y": 320, "width": 380, "height": 80}},
                      "metrics": {"resident_bytes": 1000000, "physical_footprint_bytes": 1200000, "cpu_seconds": 0.01}}

    def context(self):
        return {"bundle_id": q.BUNDLE if self.mode != "wrong_app" else "com.other.app", "runtime": "trollstore", "pid": 17,
                "partial": self.mode == "partial", "truncated": False, "context_changed": False}

    def tick(self):
        if self.due is not None and self.clock() >= self.due:
            self.state.update(delay_pending=False, delayed_visible=True)
            self.state["revision"] += 1
            self.due = None

    def json(self, task, value=None):
        self.tick()
        self.calls.append((task, deepcopy(value)))
        context = self.context()
        if task == 77:
            return {"runtime": "trollstore", "state": "ready", "service": "fixture"}
        if task == 78:
            return dict(context, elements=[{"identifier": q.PREFIX + "state", "value": json.dumps(self.state)},
                                           {"identifier": q.PREFIX + "increment", "role": "button", "frame": {"width": 60, "height": 40}}])
        if task == 79:
            return dict(context, found=True, match_count=2 if self.mode == "ambiguous" else 1, element={})
        if task != 81:
            raise AssertionError(task)
        suffix = value["identifier"].removeprefix(q.PREFIX)
        if self.mode != "ack_only":
            if suffix == "reset":
                self.state.update(counter=0, frame="A", active_touches=len(self.held), peak_touches=len(self.held),
                                  touch_ended=0, drag_drops=0, scroll_y=0, scroll_events=0, delayed_visible=False,
                                  delay_pending=False, text="")
                self.state["generation"] += 1
                self.state["revision"] += 1
                if self.mode != "late_delay":
                    self.due = None
                self.page = "controls"
            elif suffix == "increment":
                self.state["counter"] += 1
                self.state["revision"] += 1
            elif suffix in ("controls", "gestures", "vision"):
                self.page = suffix
            elif suffix == "delay":
                self.due = self.clock() + 0.5
                self.state.update(delay_pending=True, delayed_visible=False)
                self.state["revision"] += 1
            elif suffix == "hideDelay":
                self.due = None
                self.state.update(delay_pending=False, delayed_visible=False)
                self.state["revision"] += 1
            elif suffix == "toggleFrame":
                self.state["frame"] = "B" if self.state["frame"] == "A" else "A"
            elif suffix == "copy":
                self.state["clipboard"] = "unsupported_clipboard_format" if self.mode == "clipboard_unsupported" else "owned"
            elif suffix == "restore":
                self.state["clipboard"] = "external_change_preserved" if self.mode == "external_clipboard" else "restored"
        return dict(context, tapped=True)

    @staticmethod
    def inside(point, rect):
        return rect["x"] <= point[0] < rect["x"] + rect["width"] and rect["y"] <= point[1] < rect["y"] + rect["height"]

    def request(self, task, *args):
        self.calls.append((task, args))
        if task == 61:
            sequence, body = args
            count = int(body[0])
            assert len(body) == 1 + count * 13
            for i in range(count):
                row = body[1 + i * 13:1 + (i + 1) * 13]
                phase, finger = int(row[0]), int(row[1:3])
                point = (int(row[3:8]) / 20, int(row[8:13]) / 20)
                if self.page == "gestures" and self.inside(point, self.state["regions"]["touchpad"]):
                    if phase == 1:
                        self.held.add(finger)
                    elif phase == 0:
                        self.held.discard(finger)
                        self.state["touch_ended"] += 1
                    self.state["active_touches"] = len(self.held)
                    self.state["peak_touches"] = max(self.state["peak_touches"], len(self.held))
                if phase == 1:
                    self.dragging = self.page == "gestures" and self.inside(point, self.state["regions"]["drag"])
                    self.scrolling = self.page == "controls" and self.inside(point, self.state["regions"]["list"])
                if phase == 2 and self.scrolling:
                    self.state["scroll_y"] += 12
                    self.state["scroll_events"] += 1
                if phase == 0 and self.dragging:
                    self.state["drag_drops"] += int(self.inside(point, self.state["regions"]["drop"]))
            if self.mode == "lost_ack":
                raise ConnectionError("ack lost after action")
            return [str(sequence), "10"]
        if task == 24:
            self.state["text"] = q.UNICODE
            return ["pasted"]
        if task == 66:
            fid = str(self.next_handle)
            self.next_handle += 1
            self.frames[fid] = self.state["frame"]
            return [fid, "800", "1600", "3200", "2", "1", "1"]
        if task == 67:
            self.frames.pop(str(args[0]), None)
            return ["1"]
        if task == 69:
            return ["0", "0", "0"] if self.mode == "bad_color" else ["224", "32", "32"]
        if task == 91:
            marker = self.state["frame"] if self.mode == "recapture" else self.frames[str(args[0])]
            return [base64.b64encode(("FRAME " + marker).encode()).decode(), "99", "10", "1", "1", "2", "fixture"]
        if task == 48:
            if args[0] == 3:
                self.images.discard(str(args[1]))
                return ["1"]
            self.images.add("42")
            return ["42", str(args[3]), str(args[4])]
        if task == 68:
            return list(map(str, args[2:6])) + ["0", "0", "1"]
        raise AssertionError(task)

    def cleanup(self, task, *args):
        if self.mode == "cleanup_failure":
            raise ConnectionError("cleanup unavailable")
        mode = self.mode
        if mode == "lost_ack":
            self.mode = "normal"
        try:
            return self.request(task, *args)
        finally:
            self.mode = mode


class RunnerTests(unittest.TestCase):
    def setUp(self):
        self.clock = Clock()
        self.client = FixtureClient(self.clock)
        self.runner = q.Runner(self.client, "trollstore", True, self.clock, self.clock.sleep)

    def test_all_actual_runner_cases_and_partial_report(self):
        report = q.execute(self.runner, iterations=2, idle_seconds=1)
        self.assertNotIn("error", report, report)
        self.assertEqual(sum(c["status"] == "PASS" for c in report["cases"]), 22)
        self.assertEqual(report["status"], "PARTIAL")
        self.assertFalse(report["device_verified"])
        self.assertFalse(report["qualification_complete"])
        self.assertFalse(self.client.held or self.client.frames or self.client.images)
        self.assertEqual(self.client.state["clipboard"], "restored")

    def test_ack_without_counter_effect_fails(self):
        self.client.mode = "ack_only"
        with self.assertRaises(q.QualificationError):
            self.runner.counter()

    def test_recapture_fallback_fails_parity_and_releases_frame(self):
        self.client.mode = "recapture"
        with self.assertRaisesRegex(q.QualificationError, "recaptured"):
            self.runner.parity()
        self.assertFalse(self.client.frames or self.runner.frames)

    def test_wrong_marker_color_is_failure(self):
        self.client.mode = "bad_color"
        with self.assertRaisesRegex(q.QualificationError, "marker_color"):
            self.runner.vision()
        self.assertFalse(self.client.frames)

    def test_partial_or_other_app_never_taps(self):
        for mode in ("partial", "wrong_app"):
            self.client.mode = mode
            self.client.calls.clear()
            with self.assertRaises(q.QualificationError):
                self.runner.tap("increment")
            self.assertFalse(any(task == 81 for task, _ in self.client.calls))

    def test_ambiguous_selector_never_taps(self):
        self.client.mode = "ambiguous"
        with self.assertRaisesRegex(q.QualificationError, "selector_not_unique"):
            self.runner.tap("increment")
        self.assertFalse(any(task == 81 for task, _ in self.client.calls))

    def test_late_callback_refused(self):
        self.client.mode = "late_delay"
        with self.assertRaisesRegex(q.QualificationError, "stale_delay"):
            self.runner.delayed()

    def test_default_clipboard_skip_has_no_write(self):
        self.runner.clipboard = False
        with self.assertRaises(q.SkipCase):
            self.runner.clipboard_unicode()
        self.assertFalse(self.client.calls)

    def test_external_clipboard_change_preserved(self):
        self.client.mode = "external_clipboard"
        with self.assertRaisesRegex(q.SkipCase, "external_clipboard"):
            self.runner.clipboard_unicode()
        self.assertFalse(self.runner.clipboard_started)

    def test_unsupported_clipboard_is_skip(self):
        self.client.mode = "clipboard_unsupported"
        with self.assertRaises(q.SkipCase):
            self.runner.clipboard_unicode()
        self.assertFalse(any(task == 24 for task, _ in self.client.calls))

    def test_lost_ack_still_cleans_known_down(self):
        self.runner.tap("gestures")
        state = self.runner.state()
        self.client.mode = "lost_ack"
        with self.assertRaises(ConnectionError):
            self.runner.touches([(1, 0, 100, 200)], state)
        self.assertTrue(self.runner.held)
        self.runner.lift()
        self.assertFalse(self.runner.held or self.client.held)

    def test_cleanup_failure_is_not_reported_as_success(self):
        self.runner.held[0] = (200, 400)
        self.client.mode = "cleanup_failure"
        report = q.execute(self.runner)
        self.assertEqual(report["status"], "FAIL")
        self.assertTrue(report["cleanup_errors"])

    def test_nonfinite_or_offscreen_region_fails(self):
        state = self.runner.state()
        state["regions"]["marker"]["x"] = float("inf")
        with self.assertRaises(q.QualificationError):
            self.runner.rect(state, "marker")

    def test_nonstandard_json_constants_are_rejected(self):
        snapshot = self.client.json(78)
        state = deepcopy(self.client.state)
        state["metrics"]["resident_bytes"] = float("nan")
        snapshot["elements"][0]["value"] = json.dumps(state)
        with self.assertRaisesRegex(q.QualificationError, "nonstandard_json"):
            q.ground_truth(snapshot)

    def test_operator_interrupt_records_failure_and_runs_cleanup(self):
        def interrupted():
            raise KeyboardInterrupt()
        self.runner.counter = interrupted
        report = q.execute(self.runner)
        self.assertTrue(report["cancelled"])
        self.assertEqual(report["status"], "FAIL")
        self.assertFalse(self.runner.frames or self.runner.held)


class WireTests(unittest.TestCase):
    def exchange(self, responder, task=77, args=(), timeout=0.3):
        listener = socket.socket()
        listener.bind(("127.0.0.1", 0))
        listener.listen(1)
        errors = []

        def serve():
            try:
                connection, _ = listener.accept()
                with connection:
                    connection.settimeout(1)
                    request = bytearray()
                    while b"\n" not in request:
                        request.extend(connection.recv(8192))
                    responder(connection, bytes(request))
            except (BrokenPipeError, ConnectionResetError, OSError):
                pass
            except BaseException as exc:
                errors.append(exc)
            finally:
                listener.close()

        thread = threading.Thread(target=serve, daemon=True)
        thread.start()
        client = q.Client("127.0.0.1", listener.getsockname()[1], timeout=timeout, duration=2)
        try:
            client.connect()
            return client.request(task, *args)
        finally:
            client.close()
            thread.join(2)
            self.assertFalse(thread.is_alive())
            if errors:
                raise errors[0]

    def test_fragmented_response_and_exact_request(self):
        payload = ("0;;" + q.encode({"runtime": "fixture", "text": q.UNICODE}) + "\r\n").encode()
        def responder(connection, request):
            self.assertEqual(request, b"77\r\n")
            for index in range(0, len(payload), 3):
                connection.sendall(payload[index:index + 3])
        parts = self.exchange(responder)
        self.assertEqual(json.loads(base64.b64decode(parts[0]))["text"], q.UNICODE)

    def test_truncation_invalid_status_utf8_nul_and_oversize(self):
        for payload in (b"0;;truncated", b"0junk;;ok\r\n", b"0;;\xff\r\n", b"0;;\0\r\n", b"x" * (q.MAX_WIRE + 1)):
            with self.subTest(payload=payload[:20]), self.assertRaises((q.QualificationError, UnicodeError)):
                self.exchange(lambda connection, _: connection.sendall(payload), timeout=2)

    def test_slow_trickle_obeys_total_request_deadline(self):
        def responder(connection, _):
            for _ in range(50):
                connection.sendall(b"x")
                time.sleep(0.01)
        start = time.monotonic()
        with self.assertRaises((TimeoutError, q.QualificationError)):
            self.exchange(responder, timeout=0.05)
        self.assertLess(time.monotonic() - start, 1)

    def test_expired_budget_sends_nothing(self):
        client = q.Client("unused")
        client.sock = mock.Mock()
        client.deadline = time.monotonic() - 1
        with self.assertRaises(q.QualificationError):
            client.request(81, "fixture")
        client.sock.sendall.assert_not_called()

    def test_cleanup_cannot_release_all_or_inject_down(self):
        client = q.Client("unused")
        for task, args in ((67, ("all",)), (48, (1, "12")), (61, (1, "11000000000000"))):
            with self.assertRaises(q.QualificationError):
                client.cleanup(task, *args)


class PackagingAndCLITests(unittest.TestCase):
    def test_unprivileged_plist_and_four_orientation_declarations(self):
        with (ROOT / "test-host/Info.plist").open("rb") as stream:
            info = plistlib.load(stream)
        self.assertEqual(info["CFBundleIdentifier"], q.BUNDLE)
        self.assertEqual(info["UIDeviceFamily"], [1, 2])
        self.assertEqual(len(info["UISupportedInterfaceOrientations"]), 4)
        configuration = info["UIApplicationSceneManifest"]["UISceneConfigurations"]["UIWindowSceneSessionRoleApplication"][0]
        self.assertEqual(configuration["UISceneDelegateClassName"], "THSceneDelegate")
        self.assertNotIn("UIBackgroundModes", info)
        self.assertNotIn("CFBundleURLTypes", info)
        self.assertFalse(any(key.startswith("NS") and key.endswith("UsageDescription") for key in info))

    def test_package_assembly_with_stub_compiler_is_not_device_build(self):
        for sdk in ("iphoneos", "iphonesimulator"):
            commands = []
            def query(*args):
                if args[:2] == ("git", "rev-parse"):
                    return "a" * 40
                if args[:2] == ("git", "status"):
                    return ""
                return "/fixture/clang++" if "--find" in args else "fixture_sdk"
            def fake_run(command, **_):
                commands.append(command)
                if "-o" in command:
                    Path(command[command.index("-o") + 1]).write_bytes(b"fixture_executable_not_a_device_binary")
            with tempfile.TemporaryDirectory() as temporary, mock.patch.object(builder.platform, "system", return_value="Darwin"), \
                    mock.patch.object(builder.platform, "machine", return_value="arm64"), \
                    mock.patch.object(builder, "run", side_effect=query), mock.patch.object(builder.subprocess, "run", side_effect=fake_run):
                artifact = builder.build(sdk, Path(temporary) / "output")
                with zipfile.ZipFile(artifact) as archive:
                    app = "Payload/TLinkTestHost.app/"
                    info = plistlib.loads(archive.read(app + "Info.plist"))
                    self.assertEqual(info["CFBundleSupportedPlatforms"], ["iPhoneOS" if sdk == "iphoneos" else "iPhoneSimulator"])
                    manifest = plistlib.loads(archive.read(app + "TestHostBuildInfo.plist"))
                    self.assertFalse(manifest["device_verified"] or manifest["installed"])
                    self.assertEqual(manifest["source_sha"], "a" * 40)
                    self.assertEqual(manifest["entitlements"], [])
                    self.assertEqual(archive.getinfo(app + "TLinkTestHost").external_attr >> 16, 0o100755)
                external = json.loads((artifact.parent / "TestHostBuildInfo.json").read_text(encoding="utf-8"))
                identities = {"artifact_filename", "artifact_bytes", "artifact_sha256"}
                self.assertEqual({k: v for k, v in external.items() if k not in identities}, manifest)
                self.assertTrue(identities.isdisjoint(manifest))
                self.assertEqual(external["artifact_filename"], artifact.name)
                self.assertEqual(external["artifact_bytes"], len(artifact.read_bytes()))
                self.assertEqual(external["artifact_sha256"], hashlib.sha256(artifact.read_bytes()).hexdigest())
                self.assertTrue(any(command[0] == "codesign" and "--verify" in command for command in commands))
                self.assertFalse(any("--entitlements" in command for command in commands))
                compiler = [command for command in commands if command[0] == "/fixture/clang++"]
                self.assertEqual(len(compiler), 1)
                self.assertIn(str(ROOT / "test-host/main.mm"), compiler[0])
                self.assertIn(str(ROOT / "test-host/THUIReadinessPanel.mm"), compiler[0])
                self.assertIn("JavaScriptCore", compiler[0])
                self.assertIn("-Werror", compiler[0])

    def test_same_sources_in_compile_only_path(self):
        for sdk, arch in (("iphoneos", "arm64"), ("iphonesimulator", "x86_64")):
            def query(*args):
                return "/fixture/clang++" if "--find" in args else "/fixture/sdk"
            with mock.patch.object(builder.platform, "system", return_value="Darwin"), \
                    mock.patch.object(builder.platform, "machine", return_value="x86_64"), \
                    mock.patch.object(builder, "run", side_effect=query), \
                    mock.patch.object(builder.subprocess, "run") as compiler:
                # A stub compiler is not Apple compiler evidence. Suppress
                # the normal command's success line in this synthetic test.
                with redirect_stdout(io.StringIO()):
                    builder.syntax_check(sdk)
                compiler.assert_called_once()
                command = compiler.call_args.args[0]
                self.assertEqual(command[0], "/fixture/clang++")
                self.assertEqual(command[command.index("-arch") + 1], arch)
                self.assertEqual(command[command.index("-isysroot") + 1], "/fixture/sdk")
                self.assertIn("-Werror", command)
                self.assertIn("-fobjc-arc", command)
                self.assertIn("-fsyntax-only", command)
                self.assertNotIn("-framework", command)
                self.assertNotIn("-o", command)
                self.assertIn(str(ROOT / "test-host/main.mm"), command)
                self.assertIn(str(ROOT / "test-host/THUIReadinessPanel.mm"), command)
        with mock.patch.object(builder.platform, "system", return_value="Windows"), \
                mock.patch.object(builder.subprocess, "run") as compiler:
            with self.assertRaisesRegex(RuntimeError, "NOT RUN"):
                builder.syntax_check("iphoneos")
            compiler.assert_not_called()

    def test_no_network_without_explicit_device_opt_in(self):
        with mock.patch.object(sys, "argv", ["qualify", "--host", "127.0.0.1"]), mock.patch.object(socket, "create_connection") as connect:
            with self.assertRaises(SystemExit) as raised, redirect_stderr(io.StringIO()):
                q.main()
            self.assertEqual(raised.exception.code, 2)
            connect.assert_not_called()

    def test_no_host_writes_skip_report(self):
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary) / "new-output" / "report.json"
            result = subprocess.run([sys.executable, str(ROOT / "scripts/qualify_tlink_testhost.py"), "--output", str(output)], capture_output=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(json.loads(output.read_text())["status"], "SKIP")

    def test_missing_apple_host_does_not_create_fake_artifact(self):
        with tempfile.TemporaryDirectory() as temporary, mock.patch.object(builder.platform, "system", return_value="Windows"):
            output = Path(temporary) / "build"
            with self.assertRaisesRegex(RuntimeError, "NOT RUN"):
                builder.build("iphoneos", output)
            self.assertFalse(output.exists())


if __name__ == "__main__":
    unittest.main()
