"""Packages a Release build into the download that goes on the GitHub release.

    python tools/package.py [--build-dir build] [--config Release] [--out dist]

Makes dist/ZaagAtHome-<version>-<Windows|macOS|Linux>.zip (.tar.gz on Linux) containing the
plugin(s), the standalone app, an INSTALL.txt for that platform, README, CHANGELOG and LICENSE.
On macOS the bundles are ad-hoc signed first (needed to run on Apple Silicon); they are not
notarized, so INSTALL.txt explains how to get past Gatekeeper.
"""
import argparse
import hashlib
import os
import platform
import re
import shutil
import subprocess
import sys
import tarfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PRODUCT = "Zaag At Home"

INSTALL = {
    "Windows": """Zaag At Home {version} for Windows (64-bit)
==========================================

VST3 plugin
  Copy the folder  VST3\\Zaag At Home.vst3  into
      C:\\Program Files\\Common Files\\VST3
  (Windows will ask for admin permission), then rescan plugins in your DAW.
  If an older version is there, close your DAW first and replace it.

Standalone app
  Standalone\\Zaag At Home.exe runs on its own: no install needed.
  Pick your audio device under Options > Audio/MIDI Settings.

No extra runtimes are needed.
The files aren't code-signed (that costs money), so Windows SmartScreen may warn the first time
you run the standalone app: click "More info" > "Run anyway".
Presets you save go to Documents\\ZaagAtHome\\Presets.
""",
    "macOS": """Zaag At Home {version} for macOS (Apple Silicon + Intel, macOS 11 or newer)
==========================================

Plugins
  VST3:  copy  VST3/Zaag At Home.vst3       to  ~/Library/Audio/Plug-Ins/VST3/
  AU:    copy  AU/Zaag At Home.component    to  ~/Library/Audio/Plug-Ins/Components/
  (In Finder: Go > Go to Folder..., paste the path.) Then rescan in your DAW.

Standalone app
  Drag  Standalone/Zaag At Home.app  to your Applications folder.

IMPORTANT - these builds are not notarized by Apple (that needs a paid developer account),
so macOS blocks them at first ("damaged" or "unidentified developer"). After copying, run
these in Terminal once:

  xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"Zaag At Home.vst3"
  xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/"Zaag At Home.component"
  xattr -dr com.apple.quarantine /Applications/"Zaag At Home.app"

Logic / GarageBand: if the AU still doesn't show up, run  killall -9 AudioComponentRegistrar
and reopen Logic.
Presets you save go to ~/Documents/ZaagAtHome/Presets.
""",
    "Linux": """Zaag At Home {version} for Linux (x86-64)
==========================================

VST3 plugin
  Copy  VST3/Zaag At Home.vst3  to  ~/.vst3/   (create the folder if it doesn't exist),
  then rescan in your DAW (Bitwig, Reaper, Ardour, ...).

Standalone app
  Run  Standalone/Zaag At Home  (it uses ALSA).

Built on Ubuntu 24.04; needs ALSA, X11, FreeType and fontconfig, which desktop distros have.
Presets you save go to ~/Documents/ZaagAtHome/Presets.
""",
}


def project_version():
    with open(os.path.join(ROOT, "CMakeLists.txt"), encoding="utf-8") as f:
        m = re.search(r"project\(\s*\w+\s+VERSION\s+([0-9.]+)", f.read())
    if not m:
        sys.exit("couldn't find the project VERSION in CMakeLists.txt")
    return m.group(1)


def platform_name():
    return {"Windows": "Windows", "Darwin": "macOS", "Linux": "Linux"}[platform.system()]


def find_artefacts(build_dir, config):
    base = os.path.join(build_dir, "ZaagAtHome_artefacts")
    for cand in (os.path.join(base, config), base):
        if os.path.isdir(os.path.join(cand, "VST3")):
            return cand
    sys.exit(f"no VST3 build found under {base} - build the {config} config first")


def copy_item(src, dst_dir):
    os.makedirs(dst_dir, exist_ok=True)
    dst = os.path.join(dst_dir, os.path.basename(src))
    if os.path.isdir(src):
        shutil.copytree(src, dst, symlinks=True)
    else:
        shutil.copy2(src, dst)
    return dst


def adhoc_sign(path):
    subprocess.run(["codesign", "--force", "--deep", "--sign", "-", path], check=True)
    subprocess.run(["codesign", "--verify", "--deep", "--strict", path], check=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build-dir", default=os.path.join(ROOT, "build"))
    ap.add_argument("--config", default="Release")
    ap.add_argument("--out", default=os.path.join(ROOT, "dist"))
    args = ap.parse_args()

    version = project_version()
    plat = platform_name()
    art = find_artefacts(args.build_dir, args.config)
    name = f"ZaagAtHome-{version}-{plat}"
    stage = os.path.join(args.out, name)

    if os.path.exists(stage):
        shutil.rmtree(stage)
    os.makedirs(stage)

    items = []
    items.append(copy_item(os.path.join(art, "VST3", f"{PRODUCT}.vst3"), os.path.join(stage, "VST3")))

    if plat == "macOS":
        items.append(copy_item(os.path.join(art, "AU", f"{PRODUCT}.component"), os.path.join(stage, "AU")))
        items.append(copy_item(os.path.join(art, "Standalone", f"{PRODUCT}.app"), os.path.join(stage, "Standalone")))
        for it in items:
            adhoc_sign(it)
    else:
        exe = f"{PRODUCT}.exe" if plat == "Windows" else PRODUCT
        items.append(copy_item(os.path.join(art, "Standalone", exe), os.path.join(stage, "Standalone")))

    for doc in ("README.md", "CHANGELOG.md", "LICENSE"):
        shutil.copy2(os.path.join(ROOT, doc), stage)
    with open(os.path.join(stage, "INSTALL.txt"), "w", encoding="utf-8", newline="\r\n" if plat == "Windows" else "\n") as f:
        f.write(INSTALL[plat].format(version=version))

    if plat == "Linux":
        archive = os.path.join(args.out, name + ".tar.gz")
        with tarfile.open(archive, "w:gz") as tar:   # keeps the executable bit
            tar.add(stage, arcname=name)
    elif plat == "macOS":
        archive = os.path.join(args.out, name + ".zip")
        subprocess.run(["ditto", "-c", "-k", "--sequesterRsrc", "--keepParent", stage, archive], check=True)
    else:
        archive = shutil.make_archive(os.path.join(args.out, name), "zip", args.out, name)

    digest = hashlib.sha256(open(archive, "rb").read()).hexdigest()
    print(f"{archive}\n  {os.path.getsize(archive) / 1e6:.1f} MB  sha256 {digest}")


if __name__ == "__main__":
    main()
