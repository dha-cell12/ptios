import assert from 'node:assert/strict';
import {readFileSync,mkdtempSync,mkdirSync,writeFileSync,rmSync} from 'node:fs';
import {join,resolve,dirname,basename} from 'node:path';
import {tmpdir} from 'node:os';
import {spawnSync} from 'node:child_process';
import {fileURLToPath} from 'node:url';
import {rootBuildPlan,trollstoreBuildPlan,githubOutput} from '../scripts/ci-build-plan.mjs';

const repo=resolve(dirname(fileURLToPath(import.meta.url)),'..');
const read=path=>readFileSync(join(repo,path),'utf8').replaceAll('\r\n','\n');
const root=read('.github/workflows/build.yml'),ts=read('.github/workflows/stream-app.yml');
const fullMatrix={include:['rootfull','roothide','rootless'].map(package_runtime=>({package_runtime,license_modes:'observe enforced'}))};
const devMatrix={include:[{package_runtime:'roothide',license_modes:'observe'}]};
const input=(mode='')=>({event:'workflow_dispatch',mode});
for (const mode of ['', 'dev-fast','rootfull','rootless','trollstore','release-full']) {
  const answer=rootBuildPlan(input(mode)),full=mode==='release-full';
  const target=mode==='rootfull'||mode==='rootless'?mode:'roothide';
  const matrix=full?fullMatrix:mode==='trollstore'?{include:[]}:{include:[{package_runtime:target,license_modes:'observe'}]};
  assert.deepEqual(answer.root_matrix,matrix);
  assert.equal(answer.mode,mode||'dev-fast');
  assert.equal(answer.release_full,full);
  assert.equal(answer.root_enabled,mode!=='trollstore');
  assert.equal(answer.trollstore,full||mode==='trollstore');
  const t=answer.trollstore?trollstoreBuildPlan({event:'workflow_dispatch',mode:answer.trollstore_mode}):null;
  assert.equal(t?.license_modes??null,full?'observe enforced':mode==='trollstore'?'observe':null);
  const artifacts=answer.root_matrix.include.flatMap(({package_runtime,license_modes})=>
    license_modes.split(' ').map(m=>`TLinkauto-${package_runtime}-deb-${m}`));
  if(t)artifacts.push(...t.license_modes.split(' ').map(m=>'StreamControl-tipa-'+m));
  assert.equal(artifacts.length,full?8:1);
  assert.equal(new Set(artifacts).size,artifacts.length);
}
for(const event of ['push','pull_request']) for(const mode of ['dev-fast','rootfull','rootless','trollstore','release-full']) {
  assert.deepEqual(rootBuildPlan({event,mode}),{mode:'release-full',release_full:true,root_enabled:true,root_matrix:fullMatrix,trollstore:false,trollstore_mode:'release-full'});
  assert.deepEqual(trollstoreBuildPlan({event,mode}),{mode:'release-full',release_full:true,license_modes:'observe enforced'});
}
assert.equal(trollstoreBuildPlan({event:'workflow_dispatch'}).license_modes,'observe enforced');
assert.equal(trollstoreBuildPlan({event:'workflow_call',mode:'dev-fast'}).license_modes,'observe');
assert.equal(trollstoreBuildPlan({event:'workflow_call',mode:'release-full'}).license_modes,'observe enforced');
for(const invalid of ['release','observe','dev-fast\nroot_matrix={}','\$()']) {
  assert.throws(()=>rootBuildPlan(input(invalid)),/Unknown CI mode/);
  assert.throws(()=>trollstoreBuildPlan({event:'workflow_dispatch',mode:invalid}),/Unknown CI mode/);
}
assert.throws(()=>rootBuildPlan({event:'workflow_call'}),/Unsupported Root CI event/);
assert.throws(()=>trollstoreBuildPlan({event:'pull_request_target'}),/Unsupported TrollStore CI event/);
assert.equal(githubOutput(rootBuildPlan(input())),
  'mode=dev-fast\nrelease_full=false\nroot_enabled=true\nroot_matrix='+JSON.stringify(devMatrix)+'\ntrollstore=false\ntrollstore_mode=dev-fast\n');

// One selector, one Mac per dev binary. Full release still requires the
// independently complete Root/TrollStore gate; developer artifacts are Observe only.
assert.match(root,/push:\n    branches: \["main", "newjs"\]\n  pull_request:\n    branches: \["main", "newjs"\]/);
assert.match(root,/options: \[dev-fast, rootfull, rootless, trollstore, release-full\]\n        default: dev-fast/);
assert.match(ts,/options: \[release-full, dev-fast\]\n        default: release-full/);
assert.match(ts,/push:\n    branches-ignore: \['codex\/consolidate-legacy-implementations'\]\n    paths:/);
assert.match(ts,/pull_request:\n    paths:/);
assert.match(ts,/workflow_call:\n    inputs:\n      mode:/);
assert.doesNotMatch(root,/testhost_artifact|trollstore_artifact|ui_broker_only|testhost-portable|TLinkTestHost\.ipa/);
const gate=root.slice(root.indexOf('  validate:\n'),root.indexOf('  build:\n'));
const tsGate=ts.slice(ts.indexOf('  validate:\n'),ts.indexOf('  build:\n'));
assert.match(root,/plan:\n[\s\S]*?runs-on: ubuntu-latest[\s\S]*?run: node scripts\/ci-build-plan\.mjs root/);
assert.match(root,/python3 scripts\/package_own_app_ui_sdk\.py --output "\$RUNNER_TEMP\/PTIOS-OwnAppUI-SDK\.zip" --expected-sha "\$GITHUB_SHA"/);
assert.doesNotMatch(root,/path:.*PTIOS-OwnAppUI-SDK\.zip/,'source-only SDK archive is local validation, not an upload');
assert.match(root,/name: Upload SDK v2 qualification matrix\n        if: \$\{\{ steps\.select\.outputs\.release_full == 'true' \}\}/);
for(const fullGate of [gate,tsGate]) {
  assert.match(fullGate,/needs: plan\n    if: \$\{\{ needs\.plan\.outputs\.release_full == 'true' \}\}/);
  assert.match(fullGate,/runs-on: macos-latest/);
  assert.match(fullGate,/node scripts\/check-js-sdk-runtime\.mjs --require-apple/);
  assert.match(fullGate,/node scripts\/check-native-budget-safety\.mjs/);
  assert.doesNotMatch(fullGate,/continue-on-error/);
}
assert.match(gate,/outputs:\n      apple_validated: \$\{\{ steps\.apple_gate\.outputs\.passed \}\}/);
for(const required of ['node scripts/check-js-sdk-runtime.mjs --require-apple',
  'node scripts/check-native-budget-safety.mjs','node test/js-sdk-v2-examples-migration-test.mjs',
  'node test/root-script-log-reader-test.mjs','node scripts/check-clipboard-metadata-safety.mjs',
  'node scripts/check-ocr-safety.mjs','node scripts/check-rootless-build.mjs']) {
  assert.ok(gate.indexOf(required)>=0&&gate.indexOf(required)<gate.indexOf('id: apple_gate'),required);
}
assert.match(gate,/id: apple_gate\n        run: echo "passed=true" >> "\$GITHUB_OUTPUT"/);
assert.match(root,/needs: \[plan, validate\]\n    if: \$\{\{ !cancelled\(\) && needs\.plan\.result == 'success' && needs\.plan\.outputs\.root_enabled == 'true' && \(\(needs\.plan\.outputs\.release_full == 'true' && needs\.validate\.result == 'success' && needs\.validate\.outputs\.apple_validated == 'true'\) \|\| \(needs\.plan\.outputs\.release_full == 'false' && needs\.validate\.result == 'skipped'\)\) \}\}/);
assert.match(root,/matrix: \$\{\{ fromJSON\(needs\.plan\.outputs\.root_matrix\) \}\}/);
assert.match(root,/TLINK_CI_LICENSE_MODES: \$\{\{ matrix\.license_modes \}\}/);
assert.match(root,/trollstore-artifacts:\n    needs: plan\n    if: \$\{\{ needs\.plan\.outputs\.trollstore == 'true' \}\}[\s\S]*?uses: \.\/\.github\/workflows\/stream-app\.yml\n    with:\n      mode: \$\{\{ needs\.plan\.outputs\.trollstore_mode \}\}/);
assert.match(ts,/plan:\n[\s\S]*?runs-on: ubuntu-latest[\s\S]*?run: node scripts\/ci-build-plan\.mjs trollstore/);
assert.match(ts,/needs: \[plan, validate\]\n    if: \$\{\{ !cancelled\(\) && needs\.plan\.result == 'success' && \(\(needs\.plan\.outputs\.release_full == 'true' && needs\.validate\.result == 'success'\) \|\| \(needs\.plan\.outputs\.release_full == 'false' && needs\.validate\.result == 'skipped'\)\) \}\}/);
assert.match(ts,/TLINK_CI_LICENSE_MODES: \$\{\{ needs\.plan\.outputs\.license_modes \}\}/);
assert.doesNotMatch(ts.slice(ts.indexOf('  build:\n')),/strategy:|matrix\.license_mode/);
for(const workflow of [root,ts]) {
  const build=workflow.slice(workflow.indexOf('  build:\n'));
  const dev=build.slice(build.indexOf('name: Validate developer runtime on this same macOS runner'),build.indexOf('name: Validate public license build inputs'));
  assert.match(dev,/if: \$\{\{ needs\.plan\.outputs\.release_full == 'false' \}\}/);
  assert.match(dev,/test "\$TLINK_CI_LICENSE_MODES" = observe/);
  assert.match(dev,/node scripts\/check-native-budget-safety\.mjs/);
  assert.match(dev,/node scripts\/check-js-sdk-runtime\.mjs --require-apple/);
  assert.match(build,/if \[ "\$PTIOS_BUILD_TIER" = dev-fast \]; then test "\$TLINK_CI_LICENSE_MODES" = observe; fi/);
  assert.match(build,/ci-build-tier\.txt/);
  assert.ok(build.indexOf('name: Validate developer runtime')<build.indexOf('name: Build and verify each isolated license mode'));
}
const standalone=read('.github/workflows/test-host.yml');
assert.match(standalone,/ui-broker-apple:\n    needs: portable\n    runs-on: macos-latest/);
assert.match(standalone,/clang\+\+[^\n]*-Werror[\s\S]*?-fsanitize=address,undefined[\s\S]*?js-sdk-v2-ui-broker-runtime-test\.mm/);
assert.match(standalone,/grep -Fq "UI broker separate launched process \+ independent peer approval \+ one-shot Unix route PASS"/);
assert.match(standalone,/--sdk iphoneos --syntax-only[\s\S]*?--sdk iphonesimulator --syntax-only/);
assert.doesNotMatch(standalone,/upload-artifact|--output|continue-on-error|\.ipa|settings-candidate-package/);

for(const [workflow,validator,prefix] of [[root,'validate-rootfull-license-phase6-artifact.mjs','TLinkauto-'],[ts,'validate-license-artifact.mjs','StreamControl-tipa-']]) {
  const build=workflow.slice(workflow.indexOf('  build:\n'));
  assert.match(build,/git worktree add --detach "\$SOURCE" "\$GITHUB_SHA"/);
  assert.match(build,/test "\$\(git rev-parse HEAD\)" = "\$GITHUB_SHA"\n\s+test -z "\$\(git status --porcelain\)"/);
  assert.match(build,/observe\) export TLINK_LICENSE_FORCE_ENFORCEMENT=0 TLINK_LICENSE_ENFORCEMENT=false/);
  assert.match(build,/enforced\) export TLINK_LICENSE_FORCE_ENFORCEMENT=1 TLINK_LICENSE_ENFORCEMENT=true/);
  assert.match(build,/bash -euo pipefail -s <<'BUILD_MODE'/);
  assert.ok(build.indexOf(validator)<build.indexOf('cp "$'+(prefix==='TLinkauto-'?'DEB_PATH':'TIPA_PATH')+'"'));
  assert.match(build,/if \[ "\$mode_result" -eq 0 \]; then\n\s+echo "\$\{mode\}_ready=true" >> "\$GITHUB_OUTPUT"/);
  assert.match(build,/git worktree remove --force "\$SOURCE"/);
  assert.match(build,/done\n\s+exit "\$status"/);
  for(const mode of ['observe','enforced']) {
    const expected=prefix==='TLinkauto-'?prefix+'${{ matrix.package_runtime }}-deb-'+mode:prefix+mode;
    assert.ok(build.includes('name: '+expected));
    assert.ok(build.includes("if: ${{ !cancelled() && steps.packages.outputs."+mode+"_ready == 'true' }}"));
  }
  assert.doesNotMatch(build,/continue-on-error/);
}
assert.match(root,/dpkg-deb -x "\$DEB_PATH" "\$ROOTFS"\n\s+node scripts\/stage-js-sdk-v2-examples\.mjs --verify "\$TLINK_PACKAGE_RUNTIME"/);
assert.match(root,/stage-tesseract-model-package\.mjs --verify "\$TLINK_PACKAGE_RUNTIME"/);
assert.match(ts,/stage-js-sdk-v2-examples\.mjs --verify trollstore/);
assert.match(ts,/stage-tesseract-model-package\.mjs --verify trollstore/);

// Exercise the actual checked-in Bash mode loop with a harmless isolated
// source/build double on Ubuntu/macOS (or opt-in Git Bash on Windows).
// The real package child body is syntax-checked before substitution; no
// Theos, Xcode, Apple runtime or device is required by this CI-plan fixture.
const bash=process.env.PTIOS_CI_TEST_BASH||(process.platform==='win32'?null:'bash');
if(bash) {
  const temp=mkdtempSync(join(tmpdir(),'ptios-ci-mode-test-'));
  const envPath=p=>p.replaceAll('\\','/');
  const env={...process.env,PATH:process.env.PTIOS_CI_TEST_BASH?dirname(bash)+(process.platform==='win32'?';':':')+process.env.PATH:process.env.PATH};
  const run=(cmd,args,opts={})=>spawnSync(cmd,args,{env,...opts,encoding:'utf8',timeout:30000});
  const ok=(r,msg)=>{assert.equal(r.status,0,msg+'\n'+r.stdout+'\n'+r.stderr+' '+(r.error||''));return r.stdout.trim();};
  try {
    const gitRepo=join(temp,'checkout'),runner=join(temp,'runner'),output=join(temp,'outputs'),trace=join(temp,'trace');
    mkdirSync(gitRepo);mkdirSync(runner);
    const git=args=>ok(run('git',args,{cwd:gitRepo}),'git fixture');
    git(['init','-q']);writeFileSync(join(gitRepo,'marker'),'pristine\n');
    git(['add','marker']);git(['-c','user.name=CI fixture','-c','user.email=ci-fixture@example.invalid','commit','-qm','test']);
    const sha=git(['rev-parse','HEAD']);
    for(const workflow of [root,ts]) {
      const start=workflow.indexOf("      - name: Build and verify each isolated license mode\n");
      const end=workflow.indexOf('\n      - name: Upload validated Observe',start);
      assert.ok(start>=0&&end>start);
      const script=workflow.slice(start,end).split('        run: |\n')[1].split('\n').map(line=>line.replace(/^          /,'')).join('\n');
      ok(run(bash,['-n'],{input:script}),'real Bash mode loop syntax');
      // Preserve the actual entry checks and mode flag derivation; replace
      // only the package-producing commands inside the child here-document.
      const childStart=script.indexOf('\nset -euo pipefail',script.indexOf("<<'BUILD_MODE'"));
      const childEnd=script.indexOf('\nBUILD_MODE\n',childStart);
      assert.ok(childStart>=0&&childEnd>childStart);
      const double=script.slice(0,childStart)+`
test "$(cat marker)" = pristine
test ! -e .theos
mkdir .theos
printf '%s' "$TLINK_LICENSE_MODE" > marker
printf '%s:%s:%s\\n' "$TLINK_LICENSE_MODE" "$TLINK_LICENSE_FORCE_ENFORCEMENT" "$TLINK_LICENSE_ENFORCEMENT" >> "$MODE_TEST_TRACE"
test "$TLINK_LICENSE_MODE" != "$MODE_TEST_FAIL"
`+script.slice(childEnd);
      for(const [tier,modes,fail,expectedStatus,expectedTrace,expectedOutput] of [
        ['dev-fast','observe','',0,'observe:0:false\n','observe_ready=true\n'],
        ['release-full','observe enforced','',0,'observe:0:false\nenforced:1:true\n','observe_ready=true\nenforced_ready=true\n'],
        ['release-full','observe enforced','observe',1,'observe:0:false\nenforced:1:true\n','enforced_ready=true\n'],
        ['release-full','observe enforced','enforced',1,'observe:0:false\nenforced:1:true\n','observe_ready=true\n'],
        ['release-full','enforced','',1,'',''],
        ['dev-fast','observe enforced','',1,'',''],
      ]) {
        writeFileSync(output,'');writeFileSync(trace,'');
        const r=run(bash,['-s'],{cwd:gitRepo,input:double,env:{...env,
          PTIOS_BUILD_TIER:tier,TLINK_CI_LICENSE_MODES:modes,GITHUB_SHA:sha,RUNNER_TEMP:envPath(runner),
          GITHUB_OUTPUT:envPath(output),MODE_TEST_TRACE:envPath(trace),MODE_TEST_FAIL:fail}});
        assert.equal(r.status,expectedStatus,r.stdout+'\n'+r.stderr);
        assert.equal(readFileSync(trace,'utf8'),expectedTrace);
        assert.equal(readFileSync(output,'utf8'),expectedOutput);
        assert.equal(git(['status','--porcelain']),'');
        assert.equal(git(['worktree','list','--porcelain']).split('\n').filter(x=>x.startsWith('worktree ')).length,1);
        assert.equal(readFileSync(join(gitRepo,'marker'),'utf8'),'pristine\n');
      }
    }
    console.log('CI mode loops: actual Bash syntax + 12 isolated worktree/control/failure cases PASS; package commands doubled, no Apple build.');
  } finally {
    assert.equal(dirname(temp),resolve(tmpdir()));assert.ok(basename(temp).startsWith('ptios-ci-mode-test-'));
    rmSync(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});
  }
}else console.log('CI mode Bash fixtures NOT RUN on Windows; Ubuntu/macOS run them by default.');
console.log('CI build plan PASS: one target, one Mac dev, full release matrix, automatic branch behavior, Apple gate and upload fencing.');
