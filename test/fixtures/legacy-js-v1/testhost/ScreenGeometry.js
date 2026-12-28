// Opt-in G1 read/capture qualification companion. Run with TestHost foreground,
// once in each device-supported orientation. Never rotates or changes settings.
(function () {
  'use strict';
  var report = {schema: 'tlink_testhost_geometry_v2', cases: [], device_verified: false, qualification_complete: false};
  var owned = null;
  function check(ok, reason) { if (!ok) throw new Error(reason); }
  function state() {
    var found = device.uiFind({identifier: 'tlink.testhost.state', match: 'exact', maxElements: 1000});
    check(found && found.ok !== false && found.bundle_id === 'com.tlinkauto.testhost' && found.partial === false &&
      found.truncated === false && found.context_changed === false && found.found && found.match_count === 1, 'ground_truth_context');
    var value = JSON.parse(found.element.value); check(value.schema === 'tlink_testhost_state_v1', 'ground_truth_schema'); return value;
  }
  function geometry(options) {
    var result = device.screenGeometry(options || {});
    check(result && result.ok === true && result.geometry && result.geometry.schema === 'screen_geometry_v2', 'geometry_response');
    return result.geometry;
  }
  function pass(name) { report.cases.push({name: name, status: 'PASS'}); }
  try {
    check(typeof device.screenGeometry === 'function', 'geometry_api_unsupported');
    var before = state(); report.testhost_sha = before.build_sha; report.ios = before.ios; report.viewport = before.viewport;
    report.live = geometry();
    var frame = device.captureFrame({gray: false, bgra: true, ttlMs: 5000});
    check(frame && frame.ok && frame.id > 0, 'capture_failed'); owned = frame.id;
    var stored = geometry({frameId: owned}); report.stored = stored;
    check(stored.pixelsVerified && stored.capturePixels.width === frame.width && stored.capturePixels.height === frame.height, 'stored_pixel_extent');
    pass('actual_frame_pixels');
    var center = geometry({frameId: owned, convert: {from: 'normalized', to: 'capture_pixels', point: [0.5, 0.5]}}).converted;
    check(center[0] === frame.width / 2 && center[1] === frame.height / 2, 'stored_normalized_center'); pass('normalized_pixel_conversion');
    var after = state(); report.after_viewport = after.viewport;
    var held = geometry({frameId: owned});
    check(held.generation === stored.generation && held.scale === stored.scale &&
      held.capturePixels.width === stored.capturePixels.width && held.capturePixels.height === stored.capturePixels.height, 'stored_geometry_mutated');
    pass('immutable_snapshot');
    if (!stored.verified) {
      check(stored.orientation === 'unknown' && stored.uiMapping === 'unsupported' && stored.orientationSource === 'unavailable', 'unsupported_orientation_claim');
      var unsupported = device.screenGeometry({frameId: owned, convert: {from: 'ui_points', to: 'capture_pixels', point: [0, 0]}});
      check(unsupported && unsupported.ok === false, 'unverified_ui_transform_accepted'); pass('honest_unknown_mapping');
      report.cases.push({name: 'ui_marker_rotation_parity', status: 'SKIP', reason: 'backend_ui_mapping_unverified'});
    } else {
      // A future provider must add its TestHost orientation/marker oracle before
      // this companion can qualify that new mapping contract.
      throw new Error('new_verified_provider_requires_device_oracle');
    }
    report.status = 'PARTIAL';
  } catch (error) { report.status = 'FAIL'; report.error = String(error.message || error); }
  finally {
    if (owned !== null) {
      try { var released = device.releaseFrame(owned); check(released && released.ok !== false, 'frame_cleanup_failed'); }
      catch (error) { report.status = 'FAIL'; report.cleanup_error = String(error.message || error); }
    }
    var written = device.writeJSON('qualification/testhost-screen-geometry.json', report);
    check(written && written.ok !== false, 'geometry_report_write_failed');
    console.log('TestHost Screen Geometry ' + report.status);
  }
  if (report.status === 'FAIL') throw new Error('TestHost Screen Geometry qualification failed');
}());
