"""Compile time and memory of one user file with many types of eight fields. Best of three, one compiler at a time.
Linux gives processor time, which other programs disturb less. Windows gives clock time and no memory.

Linux:    scripts/lane.sh gcc-14 bash trials/descriptions/measure/run.sh
Windows:  python trials/descriptions/measure/build_time.py build/descriptions/_deps/glaze-src     in a Visual Studio prompt
"""
import os
import pathlib
import subprocess
import sys
import tempfile
import time

HERE = pathlib.Path(__file__).resolve().parent.parent
WINDOWS = sys.platform == "win32"
glaze, types = pathlib.Path(sys.argv[1]).resolve(), int(sys.argv[2]) if len(sys.argv) > 2 else 50
FIELDS = [("long long", "id"), ("std::string", "name"), ("int", "amount"), ("double", "price"), ("bool", "active"),
          ("std::optional<int>", "discount"), ("std::vector<std::string>", "tags"), ("std::vector<int>", "sizes")]
PLAIN = "#include <chrono>\n#include <optional>\n#include <string>\n#include <vector>\n"
OURS, DIRECT = "#include <jumper/readers.hpp>\n", "#include <glaze/json.hpp>\n"


def struct(n):
    return f"struct T{n} {{ " + " ".join(f"{kind} {name}{n}{{}};" for kind, name in FIELDS) + " };\n"


def described(n):
    return (f"constexpr auto describe(jumper::type<T{n}>) {{ using namespace jumper; return fields("
            + ", ".join(f"field<&T{n}::{name}{n}>()" for _, name in FIELDS) + "); }\n")


def ours(n):
    return f"std::string use(T{n}& t, const std::string& s) {{ jumper::read_json(t, s); return jumper::write_json(t); }}\n"


def direct(n):
    return f"std::string use(T{n}& t, const std::string& s) {{ (void)glz::read_json(t, s); return glz::write_json(t).value_or(\"\"); }}\n"


def program(head, *parts, count=types):
    return head + "".join(part(n) for n in range(count) for part in parts)


CASES = {
    "standard headers alone": ("20", program(PLAIN)),
    "our header alone": ("20", program(OURS)),
    f"{types} plain structs": ("20", program(PLAIN, struct)),
    f"{types} described, read and written": ("20", program(OURS, struct, described, ours)),
    f"{types * 4} described, read and written": ("20", program(OURS, struct, described, ours, count=types * 4)),
    "Glaze header alone": ("23", program(DIRECT)),
    f"{types} read and written by Glaze itself": ("23", program(DIRECT, struct, direct)),
}


def compile_one(source, standard, folder):
    if WINDOWS:
        start = time.monotonic()
        subprocess.run(["cl", "-nologo", "-std:c++20" if standard == "20" else "-std:c++latest", "-Od", "-EHsc", "-permissive-", "-Zc:preprocessor", "-bigobj",
                        f"-I{HERE / 'include'}", f"-I{glaze / 'include'}", "-c", str(source), f"-Fo{folder}/one.o"], check=True, stdout=subprocess.DEVNULL)
        return time.monotonic() - start, 0
    child = subprocess.Popen([os.environ.get("CXX", "g++"), f"-std=c++{standard}", "-O0", f"-I{HERE}/include", "-isystem", f"{glaze}/include",
                              "-c", source, "-o", f"{folder}/one.o"])
    _, status, usage = os.wait4(child.pid, 0)
    if status:
        sys.exit(f"{source} does not compile")
    return usage.ru_utime + usage.ru_stime, usage.ru_maxrss / 1024


with tempfile.TemporaryDirectory() as folder:
    print(f"{'':45}{'seconds':>8}{'MB':>7}{'object KB':>11}")
    for name, (standard, text) in CASES.items():
        source = pathlib.Path(folder, "one.cpp")
        source.write_text(text)
        best = None
        for _ in range(3):
            took, megabytes = compile_one(source, standard, folder)
            if best is None or took < best[0]:
                best = took, megabytes
            if took > 12:
                break  # Long enough to be steady.
        print(f"{name:45}{best[0]:8.2f}{best[1]:7.0f}{os.path.getsize(folder + '/one.o') / 1024:11.0f}", flush=True)
