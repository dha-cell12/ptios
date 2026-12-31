"""Package only the embeddable own-app UI read SDK. No installation or network calls."""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import re
import stat
import subprocess
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
GUIDE = 'docs/js-sdk-v2-s4g3-own-app-provider.md'
FILES = tuple(sorted([
    'LICENSE', GUIDE, 'shared/TLinkNativeBudget.h', 'shared/TLinkScopedSlot.h',
    'shared/TLinkAXSelectorPlan.h', 'shared/TLinkAXSelectorMode.h', 'shared/TLinkAXSelectorPolicy.h', 'shared/TLinkUTF8TailWindow.h',
    'shared/TLinkHelperSocketIO.h', 'shared/TLinkSaturatedTime.h',
    *('shared/jsruntime/' + name for name in (
        'TLinkJSOwnAppReadBindings.h', 'TLinkJSOwnAppReadSession.h', 'TLinkJSOwnAppUI.js',
        'TLinkJSOwnAppUIKit.h', 'TLinkJSOwnAppUISource.h', 'TLinkJSUILocalHostCore.h',
        'TLinkJSUIReadinessBindings.h', 'TLinkJSUIReadinessCore.h', 'TLinkJSUISelectorCompatBindings.h', 'TLinkJSUISelectorCompatCore.h',
        'TLinkJSUIBrokerCore.h', 'TLinkJSUIBrokerIO.h', 'TLinkJSUIBrokerDarwin.h', 'TLinkJSUIBrokerApp.h', 'TLinkJSUIBrokerUIKit.h')),
]))
SCHEMA = 'ptios-own-app-ui-source-v1'

def git(root, *args):
    # Explicit checkout, no inherited alternate repository or local replacement refs.
    env={k:v for k,v in os.environ.items() if not k.upper().startswith('GIT_')}
    env['GIT_TERMINAL_PROMPT']='0'
    return subprocess.check_output(['git','--no-replace-objects','-C',str(root),*args],
                                   stderr=subprocess.PIPE,env=env)

def digest(blob):
    return hashlib.sha256(blob).hexdigest()

def collect(root, commit):
    items = {}
    if commit is not None:
        if not re.fullmatch('[0-9a-f]{40}', commit) or git(root, 'rev-parse', 'HEAD').decode().strip() != commit:
            raise ValueError('expected exact full HEAD commit')
        for path in FILES:
            entry = git(root, 'ls-tree', '-z', commit, '--', path)
            if not re.fullmatch(b'100644 blob [a-f0-9]{40}\t'+re.escape(path.encode())+b'\x00', entry):
                raise ValueError('missing or non-regular committed SDK source: '+path)
            items[path] = git(root, 'cat-file', 'blob', commit+':'+path)
    else:
        for path in FILES:
            file = root/path
            if not stat.S_ISREG(file.lstat().st_mode) or file.resolve() != root.resolve()/path:
                raise ValueError('missing or linked local SDK source: '+path)
            items[path] = file.read_bytes()
    return items

def archive(items, commit):
    manifest = {'schema':SCHEMA, 'commit':commit, 'source':'exact_git_blobs' if commit else 'uncommitted_worktree',
                'entrypoint':'shared/jsruntime/TLinkJSOwnAppUIKit.h', 'guide':GUIDE,
                'crossProcess':False, 'deviceQualified':False,
                'files':[{'path':p,'bytes':len(items[p]),'sha256':digest(items[p])} for p in FILES]}
    data = dict(items)
    data['manifest.json'] = (json.dumps(manifest,indent=2,sort_keys=True)+'\n').encode()
    output = io.BytesIO()
    # STORED avoids differing compressed bytes across zlib versions; kit is small.
    with zipfile.ZipFile(output,'w') as zipout:
        for path in sorted(data):
            entry = zipfile.ZipInfo(path, (1980,1,1,0,0,0))
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            zipout.writestr(entry, data[path])
    serialized = output.getvalue()
    with zipfile.ZipFile(io.BytesIO(serialized),'r') as check:
        if check.namelist()!=sorted(data) or any(check.read(p)!=data[p] for p in data):
            raise ValueError('SDK archive inventory or content mismatch')
    return serialized

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--expected-sha', help='full candidate HEAD; package committed blobs (not working files)')
    mode.add_argument('--working-tree', action='store_true', help='explicit local preview without commit provenance')
    args = parser.parse_args()
    try:
        result = archive(collect(ROOT,args.expected_sha), args.expected_sha)
        with args.output.open('xb') as out:
            out.write(result)
        print('Own-app UI source SDK: %d files + manifest; SHA-256 %s; commit=%s; device not run.' %
              (len(FILES), digest(result), args.expected_sha or 'WORKTREE'))
        return 0
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        print('Own-app UI SDK packaging failed: '+str(error),file=sys.stderr)
        return 1

if __name__=='__main__':
    sys.exit(main())
