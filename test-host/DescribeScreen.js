// Opt-in D1 qualification. Uses only TestHost controls and its own retained frame.
(function () {
  'use strict';
  var report = {schema: 'tlink_testhost_describe_v1', cases: [], device_verified: false, qualification_complete: false};
  var owned = null;
  function check(ok, reason) { if (!ok) throw new Error(reason); }
  function context(result) {
    check(result && result.ok !== false && result.bundle_id === 'com.tlinkauto.testhost' &&
      result.partial === false && result.truncated === false && result.context_changed === false, 'testhost_context'); return result;
  }
  function state() {
    var found = context(device.uiFind({identifier: 'tlink.testhost.state', match: 'exact', maxElements: 1000}));
    check(found.found && found.match_count === 1, 'ground_truth_not_unique');
    var value = JSON.parse(found.element.value); check(value.schema === 'tlink_testhost_state_v1', 'ground_truth_schema'); return value;
  }
  function tap(name) {
    var result = context(device.tapElement({identifier: 'tlink.testhost.' + name, match: 'exact', clickableOnly: true, maxElements: 1000}));
    check(result.tapped === true, 'fixture_tap_failed');
  }
  function marker(text, letter) { return new RegExp('FRAME\\s*' + letter, 'i').test(text); }
  try {
    check(typeof device.describeScreen === 'function', 'describe_api_unsupported');
    var initial = state(); check(initial.active_touches === 0, 'preexisting_touch_refuse_reset');
    tap('reset'); tap('vision'); var before = state(); check(before.frame === 'A', 'fixture_not_frame_a');
    report.testhost_sha = before.build_sha; report.ios = before.ios; report.before = before.viewport;
    var observation = device.describeScreen({ocr: true, ocrLanguage: 'eng', retainFrame: true, timeoutMs: 3000, ocrTimeoutMs: 1500});
    // Adopt immediately so every later assertion still releases the owned handle.
    if (observation && observation.ok && observation.capture && observation.capture.retained) owned = observation.capture.sourceFrameId;
    check(observation && observation.ok && observation.schema === 'screen_describe_v1', 'describe_failed');
    check(owned > 0 && observation.geometry.frameId === owned && observation.geometry.pixelsVerified, 'frame_geometry_binding');
    check(observation.atomic === false && observation.uiStateVerified === false, 'false_atomic_claim');
    report.warnings = observation.warnings || [];
    report.observation_status = observation.status; report.consistency = observation.consistency;
    report.component_status = {capture: observation.capture.status, geometry: observation.geometry.status, ax: observation.ax.status, ocr: observation.ocr.status};
    report.cases.push({name: 'component_contract', status: 'PASS'});
    if (observation.ocr.ok && observation.ocr.status === 'success') {
      check(observation.ocr.sourceFrameId === owned && marker(observation.ocr.text, 'A'), 'describe_ocr_marker_a');
      tap('toggleFrame'); check(state().frame === 'B', 'fixture_not_frame_b');
      var held = device.ocrFrame(owned, {lang: 'eng', x: 0, y: 0, width: observation.capture.width,
        height: observation.capture.height, coord: 'pixel', psm: 3, scaleUp: 1, maxAgeMs: 5000});
      check(held && held.ok && marker(held.text, 'A') && !marker(held.text, 'B'), 'held_frame_recaptured_or_expired');
      report.cases.push({name: 'same_frame_after_ui_b', status: 'PASS'});
    } else report.cases.push({name: 'same_frame_after_ui_b', status: 'SKIP', reason: 'ocr_component_' + String(observation.ocr.status || 'unavailable')});
    report.cases.push({name: 'ui_mapping_rotation_atomicity', status: 'SKIP', reason: 'G1_ui_mapping_unverified_no_atomic_snapshot'});
    report.status = 'PARTIAL';
  } catch (error) { report.status = 'FAIL'; report.error = String(error.message || error); }
  finally {
    if (owned !== null) {
      try { var released = device.releaseFrame(owned); check(released && released.ok !== false, 'owned_frame_cleanup'); }
      catch (error) { report.status = 'FAIL'; report.cleanup_error = String(error.message || error); }
    }
    var saved = device.writeJSON('qualification/testhost-screen-describe.json', report);
    check(saved && saved.ok !== false, 'describe_report_write_failed'); console.log('TestHost Screen Describe ' + report.status);
  }
  if (report.status === 'FAIL') throw new Error('TestHost Screen Describe qualification failed');
}());
