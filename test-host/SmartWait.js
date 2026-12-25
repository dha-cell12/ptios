// Install this file as a script through the existing TLink script UI, then run
// with TestHost foreground. It changes only the fixture and its project output.
(function () {
  'use strict';
  var prefix = 'tlink.testhost.';
  var report = {schema: 'tlink_testhost_smart_wait_v1', cases: [], device_verified: false};
  function requireValue(ok, reason) { if (!ok) throw new Error(reason); }
  function context(result) {
    requireValue(result && result.ok !== false && result.bundle_id === 'com.tlinkauto.testhost' &&
      result.partial === false && result.truncated === false && result.context_changed === false,
      'testhost_context_incomplete_or_changed');
    return result;
  }
  function state() {
    var found = context(device.uiFind({identifier: prefix + 'state', match: 'exact', maxElements: 1000}));
    requireValue(found.found && found.match_count === 1, 'ground_truth_not_unique');
    var value = JSON.parse(found.element.value);
    requireValue(value.schema === 'tlink_testhost_state_v1', 'ground_truth_schema');
    return value;
  }
  function tap(suffix) {
    context(device.uiTree({maxElements: 1000, visibleOnly: true}));
    var selector = {identifier: prefix + suffix, match: 'exact', clickableOnly: true, maxElements: 1000};
    var found = context(device.uiFind(selector));
    requireValue(found.found && found.match_count === 1, 'action_selector_not_unique');
    var result = context(device.tapElement(selector));
    requireValue(result.tapped === true, 'tap_not_committed');
  }
  function test(name, body) {
    try { body(); report.cases.push({name: name, status: 'PASS', reason: 'app_ground_truth_matched'}); }
    catch (error) { report.cases.push({name: name, status: 'FAIL', reason: String(error.message || error)}); throw error; }
  }
  try {
    requireValue(typeof device.waitForElement === 'function' && typeof device.waitUntilElementGone === 'function', 'smart_wait_unavailable');
    var initial = state(); report.testhost_sha = initial.build_sha; report.ios = initial.ios; report.viewport = initial.viewport;
    report.runtime = device.uiTreeCapability().runtime;
    requireValue(initial.active_touches === 0, 'preexisting_touch_refuse_reset');
    tap('reset');
    test('native_smart_wait_appearance', function () {
      tap('delay');
      var appeared = device.waitForElement({identifier: prefix + 'delayed', match: 'exact', maxElements: 1000},
        {timeoutMs: 3000, intervalMs: 50, stableFrames: 2, ignoreErrors: false});
      requireValue(appeared.ok && state().delayed_visible === true, 'appearance_ground_truth');
    });
    test('native_smart_wait_disappearance', function () {
      tap('hideDelay');
      var gone = device.waitUntilElementGone({identifier: prefix + 'delayed', match: 'exact', maxElements: 1000},
        {timeoutMs: 3000, intervalMs: 50, stableFrames: 2, ignoreErrors: false});
      requireValue(gone.ok && state().delayed_visible === false, 'disappearance_ground_truth');
    });
    test('reset_discards_delayed_callback', function () {
      tap('delay'); tap('reset'); var reset = state();
      var slept = device.sleep(0.7); requireValue(!slept || slept.ok !== false, 'sleep_cancelled');
      var after = state();
      requireValue(after.generation === reset.generation && after.revision === reset.revision &&
        !after.delayed_visible && !after.delay_pending, 'late_callback_after_reset');
    });
    report.status = 'PASS';
  } catch (error) {
    report.status = 'FAIL'; report.error = String(error.message || error);
  } finally {
    try { tap('reset'); } catch (cleanup) { report.status = 'FAIL'; report.cleanup_error = String(cleanup.message || cleanup); }
    report.qualification_complete = false;
    var saved = device.writeJSON('qualification/testhost-smart-wait.json', report);
    if (!saved || saved.ok === false) throw new Error('testhost_report_write_failed');
    console.log('TestHost Smart Wait ' + report.status);
  }
  if (report.status !== 'PASS') throw new Error('TestHost Smart Wait qualification failed');
}());
