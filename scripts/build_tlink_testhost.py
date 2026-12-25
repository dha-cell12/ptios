#!/usr/bin/env python3
"""Build only the unprivileged qualification app; never install or launch it."""
import argparse
import json
from pathlib import Path
import platform
import plistlib
import subprocess
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]


def run(*command):
    return subprocess.check_output(command, cwd=ROOT, text=True).strip()


def build(sdk, output, identity="-"):
    if platform.system() != "Darwin":
        raise RuntimeError("Apple build NOT RUN: macOS/Xcode is required")
    output = output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    sdk_path = run("xcrun", "--sdk", sdk, "--show-sdk-path")
    compiler = run("xcrun", "--sdk", sdk, "--find", "clang++")
    sha = run("git", "rev-parse", "HEAD")
    dirty = bool(run("git", "status", "--porcelain", "--untracked-files=normal"))
    arch = ("arm64" if platform.machine() == "arm64" else "x86_64") if sdk == "iphonesimulator" else "arm64"
    with tempfile.TemporaryDirectory(prefix="testhost-", dir=output) as temporary:
        temporary = Path(temporary).resolve()
        if temporary.parent != output:
            raise RuntimeError("Build temporary directory escaped output root")
        app = temporary / "Payload" / "TLinkTestHost.app"
        app.mkdir(parents=True)
        with (ROOT / "test-host/Info.plist").open("rb") as stream:
            plist = plistlib.load(stream)
        plist["CFBundleSupportedPlatforms"] = ["iPhoneSimulator" if sdk == "iphonesimulator" else "iPhoneOS"]
        plist["DTPlatformName"] = sdk
        with (app / "Info.plist").open("wb") as stream:
            plistlib.dump(plist, stream)
        info = {"schema": "tlink_testhost_build_v1", "source_sha": sha, "source_dirty": dirty,
                "sdk": sdk, "sdk_version": run("xcrun", "--sdk", sdk, "--show-sdk-version"),
                "architecture": arch, "minimum_ios": "14.0", "signing_identity": "ad_hoc" if identity == "-" else "specified_identity",
                "entitlements": [], "installed": False, "device_verified": False}
        with (app / "TestHostBuildInfo.plist").open("wb") as stream:
            plistlib.dump(info, stream)
        minimum = "-mios-simulator-version-min=14.0" if sdk == "iphonesimulator" else "-miphoneos-version-min=14.0"
        subprocess.run([compiler, "-std=c++14", "-fobjc-arc", "-fobjc-arc-exceptions", "-Wall", "-Wextra", "-Werror",
                        "-Wno-deprecated-declarations", "-arch", arch, "-isysroot", sdk_path, minimum,
                        "-framework", "UIKit", "-framework", "Foundation", "-framework", "CoreGraphics",
                        str(ROOT / "test-host/main.mm"), "-o", str(app / "TLinkTestHost")], check=True, cwd=ROOT)
        subprocess.run(["codesign", "--force", "--sign", identity, "--timestamp=none", str(app)], check=True)
        subprocess.run(["codesign", "--verify", "--strict", str(app)], check=True)
        # Make packaging explicit; do not run recursive delete/copy over an
        # existing app. The archive can be extracted for simulator installation.
        artifact = output / ("TLinkTestHost-simulator.zip" if sdk == "iphonesimulator" else "TLinkTestHost.ipa")
        with zipfile.ZipFile(artifact, "w", compression=zipfile.ZIP_DEFLATED) as archive:
            for path in sorted(app.rglob("*")):
                if path.is_file():
                    member = zipfile.ZipInfo(path.relative_to(temporary).as_posix())
                    member.external_attr = (0o100755 if path.name == "TLinkTestHost" else 0o100644) << 16
                    archive.writestr(member, path.read_bytes(), compress_type=zipfile.ZIP_DEFLATED)
        (output / "TestHostBuildInfo.json").write_text(json.dumps(info, indent=2) + "\n", encoding="utf-8")
    return artifact


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", choices=["iphoneos", "iphonesimulator"], default="iphoneos")
    parser.add_argument("--output", type=Path)
    parser.add_argument("--sign-identity", default="-", help="Default ad-hoc; no provisioning/entitlement is added")
    args = parser.parse_args()
    print(build(args.sdk, args.output or ROOT / "test-host/build" / args.sdk, args.sign_identity))


if __name__ == "__main__":
    main()
