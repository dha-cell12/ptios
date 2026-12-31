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
const input=(mode='',testhost=false,trollstore=false)=>({event:'workflow_dispatch',mode,testhost,trollstore});
for (const mode of ['', 'dev-fast','release-full']) for (const testhost of [false,true]) for (const trollstore of [false,true]) {
  const answer=rootBuildPlan(input(mode,testhost,trollstore)),full=mode==='release-full';
  assert.deepEqual(answer.root_matrix,full?fullMatrix:devMatrix);
  assert.equal(answer.mode,full?'release-full':'dev-fast');
  assert.equal(answer.testhost,testhost);
  assert.equal(answer.trollstore,full||trollstore);
  const t=answer.trollstore?trollstoreBuildPlan({event:'workflow_dispatch',mode:answer.mode}):null;
  assert.equal(t?.license_modes??null,full?'observe enforced':trollstore?'observe':null);
  const artifacts=answer.root_matrix.include.flatMap(({package_runtime,license_modes})=>
    license_modes.split(' ').map(m=>`TLinkauto-${package_runtime}-deb-${m}`));
  if(t)artifacts.push(...t.license_modes.split(' ').map(m=>'StreamControl-tipa-'+m));
  assert.equal(artifacts.length,full?8:trollstore?2:1);
  assert.equal(new Set(artifacts).size,artifacts.length);
}
for(const event of ['push','pull_request']) {
  assert.deepEqual(rootBuildPlan({event,mode:'dev-fast',testhost:true,trollstore:true}),
    {mode:'release-full',root_matrix:fullMatrix,testhost:false,trollstore:false});
  assert.equal(trollstoreBuildPlan({event,mode:'dev-fast'}).license_modes,'observe enforced');
}
assert.equal(trollstoreBuildPlan({event:'workflow_dispatch'}).license_modes,'observe enforced');
assert.equal(trollstoreBuildPlan({event:'workflow_call',mode:'dev-fast'}).license_modes,'observe');
assert.equal(trollstoreBuildPlan({event:'workflow_call',mode:'release-full'}).license_modes,'observe enforced');
for(const invalid of ['release','observe','dev-fast\nroot_matrix={}','\$()']) {
  assert.throws(()=>rootBuildPlan(input(invalid)),/Unknown CI mode/);
  assert.throws(()=>trollstoreBuildPlan({event:'workflow_dispatch',mode:invalid}),/Unknown CI mode/);
}
assert.throws(()=>rootBuildPlan(input('','yes')),/Invalid CI boolean input/);
assert.throws(()=>rootBuildPlan({event:'workflow_call'}),/Unsupported Root CI event/);
assert.throws(()=>trollstoreBuildPlan({event:'pull_request_target'}),/Unsupported TrollStore CI event/);
assert.equal(githubOutput(rootBuildPlan(input('', 'true','false'))),
  'mode=dev-fast\nroot_matrix='+JSON.stringify(devMatrix)+'\ntesthost=true\ntrollstore=false\n');

// Check workflow wiring as well as the pure plan, so a hard-coded matrix,
// dropped Apple gate, accidental full-mode trigger, or unvalidated artifact
// cannot pass solely because the planner itself is correct.
assert.match(root,/push:\n    branches: \["main", "newjs"\]\n  pull_request:\n    branches: \["main", "newjs"\]/);
assert.match(root,/options: \[dev-fast, release-full\]\n        default: dev-fast/);
assert.match(ts,/options: \[release-full, dev-fast\]\n        default: release-full/);
assert.match(ts,/push:\n    branches-ignore: \['codex\/consolidate-legacy-implementations'\]\n    paths:/);
assert.match(ts,/pull_request:\n    paths:/);
assert.match(ts,/workflow_call:\n    inputs:\n      mode:/);
const gate=root.slice(root.indexOf('  validate:\n'),root.indexOf('  build:\n'));
assert.match(root,/plan:\n[\s\S]*?runs-on: ubuntu-latest[\s\S]*?run: node scripts\/ci-build-plan\.mjs root/);
assert.match(root,/python3 scripts\/package_own_app_ui_sdk\.py --output "\$RUNNER_TEMP\/PTIOS-OwnAppUI-SDK\.zip" --expected-sha "\$GITHUB_SHA"/);
assert.doesNotMatch(root,/path:.*PTIOS-OwnAppUI-SDK\.zip/,'source-only SDK archive is local validation, not an upload');
assert.match(root,/testhost-portable:\n    needs: plan\n    if: \$\{\{ needs\.plan\.outputs\.testhost == 'true' \}\}\n    runs-on: ubuntu-latest/);
assert.match(gate,/needs: \[plan, testhost-portable\]\n    if: \$\{\{ !cancelled\(\) && needs\.plan\.result == 'success' \}\}/);
assert.match(gate,/outputs:\n      apple_validated: \$\{\{ steps\.apple_gate\.outputs\.passed \}\}/);
for(const required of ['node scripts/check-js-sdk-runtime.mjs --require-apple',
  'node scripts/check-native-budget-safety.mjs','node test/js-sdk-v2-examples-migration-test.mjs',
  'node test/root-script-log-reader-test.mjs','node scripts/check-clipboard-metadata-safety.mjs',
  'node scripts/check-ocr-safety.mjs','node scripts/check-rootless-build.mjs']) {
  assert.ok(gate.indexOf(required)>=0&&gate.indexOf(required)<gate.indexOf('id: apple_gate'),required);
}
assert.match(gate,/runs-on: macos-latest/);
assert.match(gate,/id: apple_gate\n        run: echo "passed=true" >> "\$GITHUB_OUTPUT"/);
assert.equal((gate.match(/needs\.testhost-portable\.result == 'success'/g)||[]).length,4);
assert.match(gate,/id: apple_gate[\s\S]*?build_tlink_testhost\.py --sdk iphoneos[\s\S]*?build_tlink_testhost\.py --sdk iphonesimulator[\s\S]*?review_tlink_testhost\.py[\s\S]*?name: TLinkTestHost-/);
assert.doesNotMatch(gate,/continue-on-error/);
assert.match(root,/build:\n    needs: \[plan, validate\]\n    if: \$\{\{ !cancelled\(\) && needs\.plan\.result == 'success' && needs\.validate\.outputs\.apple_validated == 'true' \}\}/);
assert.match(root,/matrix: \$\{\{ fromJSON\(needs\.plan\.outputs\.root_matrix\) \}\}/);
assert.match(root,/TLINK_CI_LICENSE_MODES: \$\{\{ matrix\.license_modes \}\}/);
assert.match(root,/trollstore-artifacts:\n    needs: plan\n    if: \$\{\{ needs\.plan\.outputs\.trollstore == 'true' \}\}[\s\S]*?uses: \.\/\.github\/workflows\/stream-app\.yml\n    with:\n      mode: \$\{\{ needs\.plan\.outputs\.mode \}\}/);
assert.match(ts,/id: select[\s\S]*?run: node scripts\/ci-build-plan\.mjs trollstore/);
assert.match(ts,/build:\n    needs: validate[\s\S]*?TLINK_CI_LICENSE_MODES: \$\{\{ needs\.validate\.outputs\.license_modes \}\}/);
assert.match(ts,/node scripts\/check-js-sdk-runtime\.mjs --require-apple/);
assert.doesNotMatch(ts.slice(ts.indexOf('  build:\n')),/strategy:|matrix\.license_mode/);
assert.match(root,/ui-broker-selection:\n    if: \$\{\{ github\.event_name == 'workflow_dispatch' && inputs\.ui_broker_only \}\}/);
assert.match(root,/ui-broker-validation:[\s\S]*?needs: ui-broker-selection\n    uses: \.\/\.github\/workflows\/test-host\.yml\n    with:\n      ui_broker_only: true\n      settings_candidate: false/);
assert.match(root,/  plan:\n    if: \$\{\{ github\.event_name != 'workflow_dispatch' \|\| !inputs\.ui_broker_only \}\}/);
for(const exclusive of ['test "$BUILD_MODE" = dev-fast','test "$BUILD_TESTHOST" = false','test "$BUILD_TROLLSTORE" = false'])assert.ok(root.includes(exclusive));
const standalone=read('.github/workflows/test-host.yml');
assert.equal((standalone.match(/ui_broker_only:\n/g)||[]).length,2);
const broker=standalone.slice(standalone.indexOf('  ui-broker-apple:\n'),standalone.indexOf('  package:\n'));
assert.match(broker,/if: \$\{\{ inputs\.ui_broker_only \}\}\n    needs: portable\n    runs-on: macos-latest/);
assert.match(broker,/clang\+\+[^\n]*-Werror[\s\S]*?-fsanitize=address,undefined[\s\S]*?js-sdk-v2-ui-broker-runtime-test\.mm/);
assert.match(broker,/grep -Fq "UI broker separate launched process \+ independent peer approval \+ one-shot Unix route PASS"/);
assert.match(broker,/--sdk iphoneos --syntax-only[\s\S]*?--sdk iphonesimulator --syntax-only/);
assert.doesNotMatch(broker,/upload-artifact|--output|continue-on-error/);
assert.match(standalone,/package:\n    if: \$\{\{ !inputs\.ui_broker_only \}\}/);
assert.match(standalone,/settings-candidate-package:\n    if: \$\{\{ inputs\.settings_candidate && !inputs\.ui_broker_only \}\}/);
assert.match(standalone,/if: \$\{\{ inputs\.ui_broker_only && inputs\.settings_candidate \}\}\n        run: exit 1/);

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
      for(const [modes,fail,expectedStatus,expectedTrace,expectedOutput] of [
        ['observe','',0,'observe:0:false\n','observe_ready=true\n'],
        ['observe enforced','',0,'observe:0:false\nenforced:1:true\n','observe_ready=true\nenforced_ready=true\n'],
        ['observe enforced','observe',1,'observe:0:false\nenforced:1:true\n','enforced_ready=true\n'],
        ['observe enforced','enforced',1,'observe:0:false\nenforced:1:true\n','observe_ready=true\n'],
        ['enforced','',1,'',''],
      ]) {
        writeFileSync(output,'');writeFileSync(trace,'');
        const r=run(bash,['-s'],{cwd:gitRepo,input:double,env:{...env,
          TLINK_CI_LICENSE_MODES:modes,GITHUB_SHA:sha,RUNNER_TEMP:envPath(runner),
          GITHUB_OUTPUT:envPath(output),MODE_TEST_TRACE:envPath(trace),MODE_TEST_FAIL:fail}});
        assert.equal(r.status,expectedStatus,r.stdout+'\n'+r.stderr);
        assert.equal(readFileSync(trace,'utf8'),expectedTrace);
        assert.equal(readFileSync(output,'utf8'),expectedOutput);
        assert.equal(git(['status','--porcelain']),'');
        assert.equal(git(['worktree','list','--porcelain']).split('\n').filter(x=>x.startsWith('worktree ')).length,1);
        assert.equal(readFileSync(join(gitRepo,'marker'),'utf8'),'pristine\n');
      }
    }
    console.log('CI mode loops: actual Bash syntax + 10 isolated worktree/control/failure cases PASS; package commands doubled, no Apple build.');
  } finally {
    assert.equal(dirname(temp),resolve(tmpdir()));assert.ok(basename(temp).startsWith('ptios-ci-mode-test-'));
    rmSync(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});
  }
}else console.log('CI mode Bash fixtures NOT RUN on Windows; Ubuntu/macOS run them by default.');
console.log('CI build plan PASS: default dev, release matrix, optional artifacts, automatic branch behavior, Apple gate and upload fencing.');
