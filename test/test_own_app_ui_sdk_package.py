"""Exercise the exported sources, not checkout include paths. Apple execution is separate."""
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
sys.dont_write_bytecode = True
import zipfile
import io

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('own_app_kit', ROOT/'scripts/package_own_app_ui_sdk.py')
kit = importlib.util.module_from_spec(spec)
spec.loader.exec_module(kit)

class PackageTests(unittest.TestCase):
    def test_content_and_reproducibility(self):
        items = kit.collect(ROOT,None)
        a = kit.archive(items,None)
        self.assertEqual(a,kit.archive(items,None))
        with zipfile.ZipFile(io.BytesIO(a)) as z:
            manifest = json.loads(z.read('manifest.json'))
            self.assertIsNone(manifest['commit'])
            self.assertFalse(manifest['crossProcess'])
            self.assertEqual(sorted(z.namelist()),sorted((*kit.FILES,'manifest.json')))
            self.assertEqual(set(kit.FILES),{r['path'] for r in manifest['files']})
            for r in manifest['files']:
                b=z.read(r['path'])
                self.assertEqual((len(b),kit.digest(b)),(r['bytes'],r['sha256']))
            self.assertFalse(any(x.endswith(('.deb','.ipa','.dylib')) for x in z.namelist()))
        with tempfile.TemporaryDirectory() as t:
            dst = Path(t)/'kit.zip'
            args = [sys.executable,'-B',str(ROOT/'scripts/package_own_app_ui_sdk.py'),'--working-tree','--output',str(dst)]
            subprocess.run(args,check=True,stdout=subprocess.PIPE)
            self.assertEqual(dst.read_bytes(),a)
            self.assertNotEqual(subprocess.run(args,stderr=subprocess.PIPE).returncode,0)
            self.assertEqual(dst.read_bytes(),a)

    def test_exact_committed_blobs(self):
        # In CI Git is already required by qualification/preflight.
        with tempfile.TemporaryDirectory() as t:
            repo = Path(t)
            def git(*args):
                result = subprocess.run(['git','-C',str(repo),*args],capture_output=True,text=True)
                self.assertEqual(result.returncode,0,f'git {args}: {result.stderr}')
                return result.stdout.strip()
            git('init','-q')
            git('config','core.autocrlf','false')
            for rel in kit.FILES:
                target=repo/rel
                target.parent.mkdir(parents=True,exist_ok=True)
                target.write_bytes(rel.encode()+b'\n')
            git('-c','core.autocrlf=false','add','.')
            git('-c','user.name=Fixture','-c','user.email=fixture@example.invalid',
                '-c','commit.gpgSign=false','-c','core.hooksPath=','commit','-qm','fixture')
            sha=git('rev-parse','HEAD')
            expected=kit.collect(repo,sha)
            (repo/'LICENSE').write_bytes(b'working copy must not leak')
            self.assertEqual(kit.collect(repo,sha),expected)
            self.assertNotEqual(kit.collect(repo,None),expected)
            with self.assertRaises(ValueError):
                kit.collect(repo,'0'*40)
            # End the dirty-content case before testing an independent mode change.
            git('restore','--source=HEAD','--worktree','--','LICENSE')
            self.assertEqual(git('status','--porcelain'),'')
            self.assertEqual((repo/'LICENSE').read_bytes(),expected['LICENSE'])
            git('update-index','--chmod=+x','LICENSE')
            git('-c','user.name=Fixture','-c','user.email=fixture@example.invalid',
                '-c','commit.gpgSign=false','-c','core.hooksPath=','commit','-qm','wrong SDK file mode')
            replacement=git('rev-parse','HEAD')
            self.assertTrue(git('ls-tree',replacement,'--','LICENSE').startswith('100755 blob '))
            with self.assertRaises(ValueError):
                kit.collect(repo,replacement)
            # update-index changes the index mode, not the actual executable bit.
            # Synchronize the disposable fixture before checkout on filemode-aware Git.
            git('restore','--source=HEAD','--worktree','--','LICENSE')
            self.assertEqual(git('status','--porcelain'),'')
            # A local replace ref must not relabel alternate content as the original SHA.
            git('checkout','-q','--detach',sha)
            self.assertEqual(git('status','--porcelain'),'')
            git('replace',sha,replacement)
            self.assertEqual(kit.collect(repo,sha),expected)

    @unittest.skipUnless(sys.platform=='darwin','Apple SDK not installed')
    def test_accessibility_layout_with_controlled_getters(self):
        with tempfile.TemporaryDirectory() as t:
            dest=Path(t)
            with zipfile.ZipFile(io.BytesIO(kit.archive(kit.collect(ROOT,None),None))) as z:
                z.extractall(dest)
            header=(dest/'shared/jsruntime/TLinkJSOwnAppUIKit.h').read_text(encoding='utf-8')
            def section(start,end):
                at=header.index(start)
                return header[at:header.index(end,at)]
            declarations=(
                section('enum class ControlSource', 'inline uint64_t monotonicMs'),
                section('struct ViewLayout', 'struct Layout'),
                section('inline U::Role approvedRole(', 'inline bool activeControllerChain('),
                section('inline bool layoutForPublicView(', '// In-process only.'),
            )
            (dest/'PackagedControlLayout.inc').write_text('\n'.join(declarations),encoding='utf-8')
            binary=dest/'layout-test'
            subprocess.run(['xcrun','--sdk','macosx','clang++','-std=c++14','-fobjc-arc',
                            '-Wall','-Wextra','-Werror','-framework','Foundation','-framework','CoreGraphics',
                            '-I',str(dest),str(ROOT/'test/own-app-accessibility-layout-test.mm'),'-o',str(binary)],
                           cwd=dest,check=True,timeout=120)
            subprocess.run([str(binary)],cwd=dest,check=True,timeout=20)

    @unittest.skipUnless(sys.platform=='darwin','Apple SDK not installed')
    def test_standalone_ios_consumer_syntax(self):
        with tempfile.TemporaryDirectory() as t:
            dest=Path(t)
            # Only a generated and exact-allowlisted local archive reaches this extraction.
            with zipfile.ZipFile(io.BytesIO(kit.archive(kit.collect(ROOT,None),None))) as z:
                z.extractall(dest)
            consumer=dest/'Consumer.mm'
            consumer.write_text('''#include "shared/jsruntime/TLinkJSOwnAppUIKit.h"
#include "shared/jsruntime/TLinkJSUIBrokerUIKit.h"
#include "shared/jsruntime/TLinkJSUIBrokerDarwin.h"
#include "shared/jsruntime/TLinkJSUIBrokerIO.h"
bool readOwnButton(UIViewController *vc, UIButton *button, BOOL (^consent)(void)){
  using namespace TLinkJSSDK::OwnAppUIKit;
  return withPublicControls(@"com.example.Participating",vc,@[button],true,consent,
    ^BOOL(UIView *v){return v==button;},monotonicMs()+1000,
    [](JSContext *js,JSValue *api){
      JSValue *fn=[js evaluateScript:@"(function(a){return a.ui.snapshot().ok;})"];
      return [[fn callWithArguments:@[api]] toBool]&&!js.exception;
    });
}
bool readOwnAXButton(UIViewController *vc, UIButton *button, BOOL (^consent)(void)){
  using namespace TLinkJSSDK::OwnAppUIKit;
  return withPublicControls(@"com.example.Participating",vc,@[button],true,consent,
    ^BOOL(UIView *v){return v==button;},monotonicMs()+1000,
    [](JSContext *js,JSValue *api){
      JSValue *fn=[js evaluateScript:@"(function(a){return a.ui.find('button').ok;})"];
      return [[fn callWithArguments:@[api]] toBool]&&!js.exception;
    },nil,ControlSource::Accessibility);
}
TLinkJSSDK::UIBroker::Reply brokerOwnAXButton(UIViewController *vc, UIButton *button,
    BOOL (^consent)(void), const TLinkJSSDK::UIBroker::Request &request){
  using namespace TLinkJSSDK::OwnAppUIKit;
  return TLinkJSSDK::UIBroker::respondPublicControls(@"com.example.Participating",vc,
    @[button],true,consent,^BOOL(UIView *v){return v==button;},monotonicMs()+1000,
    request,nil,ControlSource::Accessibility);
}
''',encoding='utf-8')
            for sdk,triple in [('iphoneos','arm64-apple-ios13.0'),('iphonesimulator','arm64-apple-ios14.0-simulator')]:
                sdkpath=subprocess.check_output(['xcrun','--sdk',sdk,'--show-sdk-path'],text=True).strip()
                subprocess.run(['xcrun','--sdk',sdk,'clang++','-target',triple,'-isysroot',sdkpath,
                                '-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
                                '-Wno-nullability-completeness','-Wno-deprecated-declarations','-fsyntax-only',
                                str(consumer)],cwd=dest,check=True)

if __name__=='__main__':
    unittest.main(verbosity=2)
