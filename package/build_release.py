r"""Builds the zip for players: release\JointLaundering-<version>.zip

  python -I build_release.py [ccscoop.dll]      without a DLL the mod is compiled from native\src

Needs the unpacked normal release of UE4SS 4.0.0 (environment variable UE4SS, see below), for compiling Zig (native\build.py) and for
the figure of the other players (art\crew or the folder in the environment variable CREW, turned into files for the game by
figure\pack.py) numpy and Pillow.
The version comes from CCS_VERSION in native\src\session.h.
"""
import hashlib, os, re, shutil, subprocess, sys, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
UE4SS = os.environ.get("UE4SS", r"H:\CashCleanerCoopDev\downloads\ue4ss-rel")
STAGE = os.environ.get("STAGE", r"H:\CashCleanerCoopDev\release")
CREW = os.environ.get("CREW", os.path.join(ROOT, "art", "crew"))

version = re.search(r'#define CCS_VERSION "([^"]+)"', open(os.path.join(ROOT, "native", "src", "session.h"), encoding="utf-8").read())[1]
name = "JointLaundering-" + version
top = os.path.join(STAGE, name)
if os.path.exists(top):
    shutil.rmtree(top)
files = os.path.join(top, "files")
mod = os.path.join(files, "ue4ss", "Mods", "CashCleanerCoop")

# The mod loader as its makers ship it, only with its own extra tools switched off.
shutil.copytree(UE4SS, files)
lines = open(os.path.join(files, "ue4ss", "Mods", "mods.txt"), encoding="utf-8").read().splitlines()
off = [re.sub(r"^(\w+)\s*:\s*\d+\s*$", r"\1 : 0", l) for l in lines]
open(os.path.join(files, "ue4ss", "Mods", "mods.txt"), "w", encoding="utf-8", newline="\r\n").write("\n".join(off) + "\n")

# The mod. The empty enabled.txt switches it on.
os.makedirs(os.path.join(mod, "Scripts"))
os.makedirs(os.path.join(mod, "native"))
shutil.copyfile(os.path.join(ROOT, "mod", "CashCleanerCoop", "Scripts", "main.lua"), os.path.join(mod, "Scripts", "main.lua"))
open(os.path.join(mod, "enabled.txt"), "w").close()
dll = os.path.join(mod, "native", "ccscoop.dll")
if len(sys.argv) > 1:
    shutil.copyfile(sys.argv[1], dll)
elif subprocess.run([sys.executable, "-I", os.path.join(ROOT, "native", "build.py"), dll]).returncode:
    sys.exit(1)
if version.encode() not in open(dll, "rb").read():
    sys.exit("the DLL is not version " + version)

# The figure that shows the other players.
if subprocess.run([sys.executable, "-I", os.path.join(ROOT, "figure", "pack.py"), CREW, os.path.join(mod, "crew")]).returncode:
    sys.exit(1)

for f in ("Install.bat", "Uninstall.bat", "install.ps1"):
    shutil.copyfile(os.path.join(HERE, f), os.path.join(top, f))
text = open(os.path.join(HERE, "README.txt"), encoding="ascii").read().replace("@VERSION@", version)
open(os.path.join(top, "README.txt"), "w", encoding="ascii", newline="\r\n").write(text)

out = os.path.join(ROOT, "release")
os.makedirs(out, exist_ok=True)
path = os.path.join(out, name + ".zip")
with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for d, ds, fs in os.walk(top):
        ds.sort()
        for f in sorted(fs):
            p = os.path.join(d, f)
            z.write(p, os.path.relpath(p, STAGE))
print(f"{path}  {os.path.getsize(path) / 1048576:.1f} MB  sha256 {hashlib.sha256(open(path, 'rb').read()).hexdigest()}")
print("unpacked:", top)
