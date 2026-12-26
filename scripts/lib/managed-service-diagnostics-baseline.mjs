import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
const hash=s=>createHash('sha256').update(s).digest('hex');
// Reverse only the exact additive M1 observations. Existing predecessor
// source hashes and frozen parity fixtures are not modified.
const sourceEdits=[
 [
  "#include \"../../shared/TLinkSupervisorEnsureAdmission.h\"\n",
  "#include \"../../shared/TLinkSupervisorEnsureAdmission.h\"\n#include \"../../shared/TLinkManagedServiceDiagnosticsNative.h\"\n"
 ],
 [
  "    std::shared_ptr<TLinkSupervisorEnsureAdmission::State> _ensureAdmission;\n",
  "    std::shared_ptr<TLinkSupervisorEnsureAdmission::State> _ensureAdmission;\n    TLinkManagedServiceDiagnostics::Store _serviceDiagnostics;\n"
 ],
 [
  "- (pid_t)childPid { return _pid; }\n",
  "- (pid_t)childPid { return _pid; }\n\n- (NSDictionary *)localManagedServiceDiagnostics\n{\n    return SCServiceDiagnosticSnapshot(_serviceDiagnostics);\n}\n"
 ],
 [
  "        [self emitLog:@\"supervisor: respawn token unavailable; explicit ensure required\"];\n",
  "        self->_serviceDiagnostics.failure(TLinkManagedServiceDiagnostics::Cause::RespawnUnavailable,SCServiceDiagnosticNow());\n        [self emitLog:@\"supervisor: respawn token unavailable; explicit ensure required\"];\n"
 ],
 [
  "        [self emitLog:@\"supervisor: respawn timer unavailable; explicit ensure required\"];\n",
  "        self->_serviceDiagnostics.failure(TLinkManagedServiceDiagnostics::Cause::RespawnUnavailable,SCServiceDiagnosticNow());\n        [self emitLog:@\"supervisor: respawn timer unavailable; explicit ensure required\"];\n"
 ],
 [
  "        [self cancelPendingRespawnLocked];\n        self->_autoRespawn = YES;\n        BOOL running = [self ensureServiceLockedWithReplace:NO reason:@\"ensure\"];",
  "        self->_serviceDiagnostics.action(TLinkManagedServiceDiagnostics::Action::Ensure,SCServiceDiagnosticNow());\n        [self cancelPendingRespawnLocked];\n        self->_autoRespawn = YES;\n        BOOL running = [self ensureServiceLockedWithReplace:NO reason:@\"ensure\"];"
 ],
 [
  "        if (completion) {\n            NSString *detail = [NSString stringWithFormat:@\"streamd_probe_%@",
  "        if (!running) self->_serviceDiagnostics.failure(TLinkManagedServiceDiagnostics::Cause::EnsureProbeFailed,SCServiceDiagnosticNow());\n        if (completion) {\n            NSString *detail = [NSString stringWithFormat:@\"streamd_probe_%@"
 ],
 [
  "        if ([self helperBusyLocked:@\"stop\"]) return;\n        self->_directChildIdentity = nil;",
  "        if ([self helperBusyLocked:@\"stop\"]) return;\n        self->_serviceDiagnostics.action(TLinkManagedServiceDiagnostics::Action::Stop,SCServiceDiagnosticNow());\n        self->_directChildIdentity = nil;"
 ],
 [
  "            [self runPrivhelperKillStreamdLocked];\n        }\n    });\n}\n\n- (void)restart",
  "            [self runPrivhelperKillStreamdLocked];\n        }\n        // The legacy stop has no final identity-checked observation of exit.\n        self->_serviceDiagnostics.unknown(TLinkManagedServiceDiagnostics::Cause::StopUnverified,SCServiceDiagnosticNow());\n    });\n}\n\n- (void)restart"
 ],
 [
  "        if ([self helperBusyLocked:@\"restart\"]) return;\n        self->_directChildIdentity = nil;",
  "        if ([self helperBusyLocked:@\"restart\"]) return;\n        self->_serviceDiagnostics.action(TLinkManagedServiceDiagnostics::Action::Restart,SCServiceDiagnosticNow());\n        self->_directChildIdentity = nil;"
 ],
 [
  "    if (status.length == 0) {\n        [self emitLog:",
  "    if (status.length == 0) {\n        self->_serviceDiagnostics.unknown(TLinkManagedServiceDiagnostics::Cause::NoResponse,SCServiceDiagnosticNow());\n        [self emitLog:"
 ],
 [
  "    BOOL pathMatches = YES;\n    NSString *runningPath = @\"\";",
  "    BOOL pathMatches = YES;\n    bool diagnosticKernelPath=false,diagnosticReportedPath=false;\n    NSString *runningPath = @\"\";"
 ],
 [
  "            pathMatches = expectedPath.length > 0 && [actualPath isEqualToString:expectedPath];\n        } else {",
  "            pathMatches = expectedPath.length > 0 && [actualPath isEqualToString:expectedPath];\n            diagnosticKernelPath=runningPath.length>0;\n        } else {"
 ],
 [
  "            pathMatches = expectedPath.length > 0 && actualPath.length > 0 && [actualPath isEqualToString:expectedPath];\n            if (runningPath.length == 0)",
  "            pathMatches = expectedPath.length > 0 && actualPath.length > 0 && [actualPath isEqualToString:expectedPath];\n            diagnosticReportedPath=runningPath.length>0;\n            if (runningPath.length == 0)"
 ],
 [
  "    if (!versionMatches || !pathMatches) {\n",
  "    SCServiceDiagnosticProbe(self->_serviceDiagnostics,hello,status,pid,versionMatches,pathMatches,diagnosticKernelPath,diagnosticReportedPath,kSCRequiredStreamdServiceMarker,kSCRequiredVPNServiceMarker);\n    if (!versionMatches || !pathMatches) {\n"
 ],
 [
  "    if (shouldReplace) self->_directChildIdentity = nil;\n",
  "    if (shouldReplace) self->_directChildIdentity = nil;\n    if (shouldReplace) self->_serviceDiagnostics.forgetDirect();\n"
 ],
 [
  "    if ([self helperBusyLocked:@\"spawn\"]) return;\n    [self cancelPendingRespawnLocked];",
  "    if ([self helperBusyLocked:@\"spawn\"]) return;\n    self->_serviceDiagnostics.forgetDirect();\n    [self cancelPendingRespawnLocked];"
 ],
 [
  "        [self emitLog:[NSString stringWithFormat:@\"supervisor: streamd not found at %@\", path]];",
  "        self->_serviceDiagnostics.failure(TLinkManagedServiceDiagnostics::Cause::MissingBinary,SCServiceDiagnosticNow());\n        [self emitLog:[NSString stringWithFormat:@\"supervisor: streamd not found at %@\", path]];"
 ],
 [
  "        [self emitLog:@\"supervisor: refusing to spawn because tcp/6000 is still occupied\"];\n",
  "        self->_serviceDiagnostics.failure(TLinkManagedServiceDiagnostics::Cause::OccupiedPort,SCServiceDiagnosticNow());\n        [self emitLog:@\"supervisor: refusing to spawn because tcp/6000 is still occupied\"];\n"
 ],
 [
  "        [self emitLog:@\"supervisor: child identity unavailable; explicit ensure required\"];\n",
  "        self->_serviceDiagnostics.failure(TLinkManagedServiceDiagnostics::Cause::ChildIdentityUnavailable,SCServiceDiagnosticNow());\n        [self emitLog:@\"supervisor: child identity unavailable; explicit ensure required\"];\n"
 ],
 [
  "        [self emitLog:[NSString stringWithFormat:@\"supervisor: posix_spawn failed rc=%d\", rc]];",
  "        self->_serviceDiagnostics.failure(TLinkManagedServiceDiagnostics::Cause::SpawnFailed,SCServiceDiagnosticNow());\n        [self emitLog:[NSString stringWithFormat:@\"supervisor: posix_spawn failed rc=%d\", rc]];"
 ],
 [
  "    self->_directChildIdentity = childIdentity;\n    self->_pid = pid;\n    self->_running = YES;",
  "    self->_directChildIdentity = childIdentity;\n    self->_pid = pid;\n    self->_running = YES;\n    self->_serviceDiagnostics.directSpawn(pid,SCServiceDiagnosticNow());"
 ],
 [
  "    [self cancelPendingRespawnLocked];\n    self->_running = NO;\n    self->_pid = -1;\n    [self emitRunning:NO pid:-1];",
  "    self->_serviceDiagnostics.directExit(w==expectedPid&&WIFEXITED(status)?TLinkManagedServiceDiagnostics::Cause::ChildExited:\n        (w==expectedPid&&WIFSIGNALED(status)?TLinkManagedServiceDiagnostics::Cause::ChildSignalled:TLinkManagedServiceDiagnostics::Cause::WaitFailed),SCServiceDiagnosticNow());\n    [self cancelPendingRespawnLocked];\n    self->_running = NO;\n    self->_pid = -1;\n    [self emitRunning:NO pid:-1];"
 ],
 [
  "    [self scheduleRespawnLockedWithDelay:delay];\n",
  "    self->_serviceDiagnostics.action(TLinkManagedServiceDiagnostics::Action::Respawn,SCServiceDiagnosticNow());\n    [self scheduleRespawnLockedWithDelay:delay];\n"
 ]
];
const headerEdits=[
 [
  "// Absolute path to the streamd binary inside the app bundle.\n",
  "// Read-only local snapshot of past supervisor observations and this app's\n// fixed package metadata. Never probes, starts, stops or enumerates services.\n// Returns nil on busy, cancelled, oversized or unavailable snapshot.\n- (NSDictionary *)localManagedServiceDiagnostics;\n\n// Absolute path to the streamd binary inside the app bundle.\n"
 ]
];
function reverse(source,edits,expected){
 if(hash(source)===expected)return source;
 for(const [before,after] of [...edits].reverse()){
  assert.equal(source.split(after).length,2,'one exact M1 insertion: '+after.slice(0,100));
  source=source.replace(after,before);
 }
 assert.equal(hash(source),expected,'complete pre-M1 source retained');
 return source;
}
export function restoreManagedServiceDiagnostics(source){return reverse(source,sourceEdits,'bbed4b4343466cadc7ba2efbf33b1fbfa74d1a80c2b4646241f9f369832e24db');}
export function restoreManagedServiceDiagnosticsHeader(source){return reverse(source,headerEdits,'ad2669e452f8fdfccd959ca432b4f247bf131ae4c4836ab661c55f11fb927b04');}
