"""Builds and runs a plug-in's engine tests (tests/compare_mpc.cc, tests/engine_test.cc) with MSVC on Windows: the
Windows counterpart of <Plugin>/tests/run_tests.sh. Run from the repository root, in a Visual Studio x64
developer environment:

    python tools/windows/run_engine_tests.py Halo

The engine sources are read from the plug-in's CMakeLists.txt (its add_library(<name>engine ...) list) and are
built with the same MSVC flags as the plug-in itself. The MPC reference copy (tests/reference/*_mpc.cc) is built
with its entry points renamed, as run_tests.sh does.
"""
import os
import re
import subprocess
import sys


def engine_sources(plugin):
    text = open(os.path.join(plugin, "CMakeLists.txt"), encoding="utf-8").read()
    variables = dict(re.findall(r"^set\((\w+) ([^\s)]+)\)", text, re.M))
    body = re.search(r"add_library\(\w+engine STATIC(.*?)\)", text, re.S).group(1)
    body = re.sub(r"\$\{(\w+)\}", lambda m: variables[m.group(1)], body)
    return [s for s in body.split() if s.endswith((".cc", ".cpp"))]


def run(cmd):
    print(" ".join(cmd), flush=True)
    return subprocess.call(cmd)


def main():
    plugin = sys.argv[1]
    name = plugin.lower()
    out = os.path.join("build-tests", plugin)
    os.makedirs(out, exist_ok=True)
    flags = ["/nologo", "/O2", "/fp:precise", "/EHsc", "/std:c++14", "/utf-8", "/w", "/MT", "/Zi",
             "/DTEST", "/D_USE_MATH_DEFINES", "/DNOMINMAX", "/D_CRT_SECURE_NO_WARNINGS",
             "/FI" + os.path.abspath(os.path.join(plugin, "engine", "msvc_compat.h")),
             "/I" + os.path.join(plugin, "engine"), "/I" + os.path.join(plugin, "engine", "mpc"),
             "/I" + os.path.join(plugin, "src")]
    objs = []
    for src in engine_sources(plugin):
        # file names repeat across folders (resources.cc), so each object is named after its path
        obj = os.path.join(out, src.replace("/", "_").replace("\\", "_") + ".obj")
        if run(["cl", *flags, "/c", os.path.join(plugin, src), "/Fo" + obj]):
            return 1
        objs.append(obj)
    ref_src = os.path.join(plugin, "tests", "reference", name + "_engine_mpc.cc")
    ref_obj = os.path.join(out, "reference.obj")
    if run(["cl", *flags, "/Dmpc_engine=mpc_engine_ref", "/Dmpc_engine_changed=mpc_engine_changed_ref",
            "/c", ref_src, "/Fo" + ref_obj]):
        return 1
    failed = []
    for test in ["compare_mpc", "engine_test"]:
        exe = os.path.join(out, test + ".exe")
        if run(["cl", *flags, os.path.join(plugin, "tests", test + ".cc"), *objs, ref_obj,
                "/Fe" + exe, "/Fo" + os.path.join(out, test + ".obj"), "/link", "/DEBUG"]):
            failed.append(test + " (compile)")
            continue
        code = run([exe])
        if code:
            print("%s: exit code 0x%08X" % (test, code & 0xFFFFFFFF), flush=True)
            failed.append(test)
    if failed:
        print("FAILED: " + ", ".join(failed))
        return 1
    print("all engine tests passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
