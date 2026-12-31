r"""Builds ccscoop.dll with Zig's bundled clang (no Visual Studio needed).

  python build.py [output.dll]      ZIG=path\to\zig.exe can override the compiler
"""
import os, sys, glob, subprocess, time
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
DEV = os.environ.get("CCS_DEV", r"H:\CashCleanerCoopDev")
ZIG = os.environ.get("ZIG", DEV + r"\downloads\zig\unpacked\zig-x86_64-windows-0.17.1\zig.exe")
OBJ = os.environ.get("CCS_OBJ", DEV + r"\build")
FLAGS = ["-O2", "-target", "x86_64-windows-gnu", "-std=c++20", "-fno-exceptions", "-fno-rtti", "-fms-extensions",
         "-fno-strict-aliasing", "-fno-sanitize=all", "-DUNICODE", "-D_UNICODE", "-DNDEBUG", "-g0",
         "-Wall", "-Wno-unused-function", "-Wno-invalid-offsetof", "-Wno-dangling-else", "-Wno-parentheses"]


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "mod", "CashCleanerCoop", "native", "ccscoop.dll")
    os.makedirs(OBJ, exist_ok=True)
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    env = dict(os.environ, ZIG_GLOBAL_CACHE_DIR=os.path.join(DEV, "build", "zig-global"), ZIG_LOCAL_CACHE_DIR=os.path.join(OBJ, "zig-local"))
    hdr = max([os.path.getmtime(p) for p in glob.glob(os.path.join(HERE, "src", "*.h"))] + [os.path.getmtime(__file__)])
    jobs, objs = [], []
    for c in sorted(glob.glob(os.path.join(HERE, "src", "*.cpp"))):
        o = os.path.join(OBJ, os.path.basename(c)[:-4] + ".o")
        objs.append(o)
        if not os.path.exists(o) or os.path.getmtime(o) < max(hdr, os.path.getmtime(c)):
            jobs.append((c, o))
    t = time.time()

    def comp(j):
        r = subprocess.run([ZIG, "c++", "-c", j[0], "-o", j[1], *FLAGS], env=env, capture_output=True, text=True)
        return j[0], r.returncode, r.stdout + r.stderr
    bad = False
    with ThreadPoolExecutor(8) as ex:
        for c, rc, txt in ex.map(comp, jobs):
            if txt.strip():
                print(txt)
            if rc:
                bad = True
                print("FAILED", os.path.basename(c))
    if bad:
        sys.exit(1)
    r = subprocess.run([ZIG, "c++", "-shared", "-s", "-target", "x86_64-windows-gnu", *objs, "-o", out, "-lws2_32"],
                       env=env, capture_output=True, text=True)
    if (r.stdout + r.stderr).strip():
        print(r.stdout + r.stderr)
    if r.returncode:
        sys.exit("LINK FAILED")
    for x in (os.path.splitext(out)[0] + e for e in (".lib", ".pdb")):
        if os.path.exists(x):
            os.remove(x)
    print(f"built {os.path.abspath(out)} ({os.path.getsize(out)//1024} KB, {len(jobs)} compiled, {time.time()-t:.1f}s)")


main()
