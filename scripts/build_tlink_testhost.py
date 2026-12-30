#!/usr/bin/env python3
"""Build only the unprivileged qualification app; never install or launch it."""
import argparse
import hashlib
import json
from pathlib import Path
import platform
import plistlib
import subprocess
import tempfile
import zipfile
from settings_candidate_source import generate as generate_settings_candidate

ROOT = Path(__file__).resolve().parents[1]
TESTHOST_SOURCES = (ROOT / "test-host/main.mm", ROOT / "test-host/THUIReadinessPanel.mm")


def native_compiler_args(compiler, sdk, sdk_path, arch, sources, candidate_flags=()):
    minimum = "-mios-simulator-version-min=14.0" if sdk == "iphonesimulator" else "-miphoneos-version-min=14.0"
    return [compiler, "-std=c++14", "-fobjc-arc", "-fobjc-arc-exceptions", "-Wall", "-Wextra", "-Werror",
            "-Wno-deprecated-declarations", "-arch", arch, "-isysroot", sdk_path, minimum,
            "-framework", "UIKit", "-framework", "Foundation", "-framework", "CoreGraphics",
            *(["-framework", "JavaScriptCore"] if not candidate_flags else []),
            *candidate_flags, *(str(source) for source in sources)]


def run(*command):
    return subprocess.check_output(command, cwd=ROOT, text=True).strip()


def syntax_check(sdk):
    """Compile the same standalone TestHost sources without linking, packaging or launch."""
    if platform.system() != "Darwin":
        raise RuntimeError("Apple syntax check NOT RUN: macOS/Xcode is required")
    sdk_path = run("xcrun", "--sdk", sdk, "--show-sdk-path")
    compiler = run("xcrun", "--sdk", sdk, "--find", "clang++")
    arch = ("arm64" if platform.machine() == "arm64" else "x86_64") if sdk == "iphonesimulator" else "arm64"
    # Framework linker arguments are not needed in syntax-only mode, and can
    # be rejected as unused under -Werror. Keep every compiler/target flag.
    command = native_compiler_args(compiler, sdk, sdk_path, arch, TESTHOST_SOURCES)
    frameworks = command.index("-framework")
    while command[frameworks:frameworks + 1] == ["-framework"]:
        del command[frameworks:frameworks + 2]
    command.insert(frameworks, "-fsyntax-only")
    subprocess.run(command, check=True, cwd=ROOT)
    print(f"TestHost {sdk} UIKit sources syntax PASS; no linked package, installation or device test.")


def build(sdk, output, identity="-", settings_candidate=False):
    if platform.system() != "Darwin":
        raise RuntimeError("Apple build NOT RUN: macOS/Xcode is required")
    output = output.resolve()
    metadata = output / "TestHostBuildInfo.json"
    if metadata.exists():
        try:
            if metadata.is_symlink() or not metadata.is_file():
                raise ValueError("regular build metadata required")
            with metadata.open("rb") as stream:
                existing = stream.read(16385)
            previous = json.loads(existing) if len(existing) <= 16384 else None
            if not isinstance(previous, dict) or previous.get("schema") != "tlink_testhost_build_v1":
                raise ValueError("unknown build metadata")
            if previous.get("variant") not in (None, "settings_candidate"):
                raise ValueError("unknown build variant")
            previous_candidate = previous.get("variant") == "settings_candidate"
            if previous_candidate != settings_candidate:
                raise ValueError("different build variant")
        except (ValueError, OSError) as error:
            raise RuntimeError("Refusing to overwrite another/unknown TestHost variant; choose a separate output directory") from error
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
        executable = "TLinkSettingsCandidate" if settings_candidate else "TLinkTestHost"
        app = temporary / "Payload" / (executable + ".app")
        app.mkdir(parents=True)
        with (ROOT / "test-host/Info.plist").open("rb") as stream:
            plist = plistlib.load(stream)
        plist["CFBundleSupportedPlatforms"] = ["iPhoneSimulator" if sdk == "iphonesimulator" else "iPhoneOS"]
        plist["DTPlatformName"] = sdk
        if settings_candidate:
            plist.update(CFBundleIdentifier="com.tlinkauto.testhost.settingscandidate",
                         CFBundleExecutable=executable, CFBundleName=executable,
                         CFBundleDisplayName="Settings LAB CANDIDATE")
        with (app / "Info.plist").open("wb") as stream:
            plistlib.dump(plist, stream)
        info = {"schema": "tlink_testhost_build_v1", "source_sha": sha, "source_dirty": dirty,
                "sdk": sdk, "sdk_version": run("xcrun", "--sdk", sdk, "--show-sdk-version"),
                "architecture": arch, "minimum_ios": "14.0", "signing_identity": "ad_hoc" if identity == "-" else "specified_identity",
                "entitlements": [], "installed": False, "device_verified": False}
        sources = list(TESTHOST_SOURCES)
        candidate_flags = []
        if settings_candidate:
            production = ROOT / "shared/TLinkSettingMutationNative.mm"
            candidate, provenance = generate_settings_candidate(production.read_text(encoding="utf-8"))
            generated = temporary / "THSettingMutationCandidate.mm"
            generated.write_text(candidate, encoding="utf-8")
            sources = [str(ROOT / "test-host/settings-candidate/main.mm"), str(generated), str(production)]
            target = f"{arch}-apple-ios14.0-simulator" if sdk == "iphonesimulator" else "arm64-apple-ios14.0"
            candidate_flags = ["-target", target, "-DTH_SETTINGS_CANDIDATE_APP=1", "-I", str(ROOT / "shared"),
                               "-I", str(ROOT / "test-host/settings-candidate")]
            info.update(provenance, variant="settings_candidate", mutating_test_target=True,
                        bundle_identifier=plist["CFBundleIdentifier"], production_write_supported=False,
                        qualification_scope="foreground_testhost_candidate_only", simulator=sdk == "iphonesimulator")
        with (app / "TestHostBuildInfo.plist").open("wb") as stream:
            plistlib.dump(info, stream)
        subprocess.run(native_compiler_args(compiler, sdk, sdk_path, arch, sources, candidate_flags) +
                       ["-o", str(app / executable)], check=True, cwd=ROOT)
        subprocess.run(["codesign", "--force", "--sign", identity, "--timestamp=none", str(app)], check=True)
        subprocess.run(["codesign", "--verify", "--strict", str(app)], check=True)
        # Make packaging explicit; do not run recursive delete/copy over an
        # existing app. The archive can be extracted for simulator installation.
        artifact = output / (executable + ("-simulator.zip" if sdk == "iphonesimulator" else ".ipa"))
        with zipfile.ZipFile(artifact, "w", compression=zipfile.ZIP_DEFLATED) as archive:
            for path in sorted(app.rglob("*")):
                if path.is_file():
                    member = zipfile.ZipInfo(path.relative_to(temporary).as_posix())
                    member.external_attr = (0o100755 if path.name == executable else 0o100644) << 16
                    archive.writestr(member, path.read_bytes(), compress_type=zipfile.ZIP_DEFLATED)
        # The digest binds the external sidecar to the final archive. Keep it
        # outside the embedded plist (putting the ZIP hash inside it is circular).
        digest = hashlib.sha256()
        artifact_bytes = 0
        with artifact.open("rb") as stream:
            for chunk in iter(lambda: stream.read(1024 * 1024), b""):
                digest.update(chunk)
                artifact_bytes += len(chunk)
        external = dict(info, artifact_filename=artifact.name, artifact_bytes=artifact_bytes,
                        artifact_sha256=digest.hexdigest())
        (output / "TestHostBuildInfo.json").write_text(json.dumps(external, indent=2) + "\n", encoding="utf-8")
    return artifact


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", choices=["iphoneos", "iphonesimulator"], default="iphoneos")
    parser.add_argument("--output", type=Path)
    parser.add_argument("--sign-identity", default="-", help="Default ad-hoc; no provisioning/entitlement is added")
    parser.add_argument("--settings-candidate", action="store_true", help="Separate manually confirmed brightness lab target; never enables production setters")
    parser.add_argument("--syntax-only", action="store_true", help="Check UIKit sources on Apple without linking, signing, packaging or running")
    args = parser.parse_args()
    if args.syntax_only:
        if args.settings_candidate or args.output is not None or args.sign_identity != "-":
            parser.error("--syntax-only is standalone; no package output, signing or settings variant")
        syntax_check(args.sdk)
        return
    destination = ROOT / "test-host/build"
    if args.settings_candidate:
        destination = destination / "settings-candidate"
    destination = destination / args.sdk
    print(build(args.sdk, args.output or destination, args.sign_identity, args.settings_candidate))


if __name__ == "__main__":
    main()
