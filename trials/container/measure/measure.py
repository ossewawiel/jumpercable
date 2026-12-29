"""Cost of the list: the same components wired by hand and through the registry, spread over 10 module files.

Build time is without optimisation, best of three, one compiler at a time. Linux gives processor time, which other programs disturb less.
Windows gives clock time and no memory. Size and start are from an optimised build.

Linux:    scripts/lane.sh gcc-14 python3 trials/container/measure/measure.py
Windows:  python trials/container/measure/measure.py     in a Visual Studio prompt
"""
import concurrent.futures
import os
import pathlib
import subprocess
import sys
import tempfile
import time

HERE = pathlib.Path(__file__).resolve().parent.parent
WINDOWS = sys.platform == "win32"
FILES = 10
OBJECT = "obj" if WINDOWS else "o"
CXX = "cl" if WINDOWS else os.environ.get("CXX", "g++")


def needs(n):  # Every component but the first takes one or two others, often from another file.
    return [] if n == 0 else sorted({n - 1, n // 2})


def write(folder, count):
    each = count // FILES
    for m in range(FILES):
        mine = range(m * each, (m + 1) * each)
        outside = sorted({d for n in mine for d in needs(n) if d not in mine})
        text = "#pragma once\n#include <string>\n" + "".join(f"struct C{d};\n" for d in outside)
        for n in mine:
            takes = needs(n)
            text += (f"struct C{n} {{ " + " ".join(f"C{d}& d{d};" for d in takes) + f' std::string name = "component {n}"; '
                     + (f"explicit C{n}({', '.join(f'C{d}& p{d}' for d in takes)}) : {', '.join(f'd{d}(p{d})' for d in takes)} {{}} " if takes else "") + "};\n")
        (folder / f"m{m}.hpp").write_text(text)
        text = f'#include "m{m}.hpp"\n#include <jumper/registry.hpp>\nvoid module{m}(jumper::Registry& app) {{\n'
        text += "".join(f"  app.add<C{n}>(jumper::deps<{', '.join(f'C{d}' for d in needs(n))}>{{}});\n" for n in mine) + "}\n"
        (folder / f"list{m}.cpp").write_text(text)
        text = f'#include "m{m}.hpp"\nvoid build{m}(void** all) {{\n'
        text += "".join(f"  all[{n}] = new C{n}{'(' if needs(n) else ''}{', '.join(f'*static_cast<C{d}*>(all[{d}])' for d in needs(n))}{')' if needs(n) else ''};\n" for n in mine)
        text += f"}}\nvoid destroy{m}(void** all) {{\n" + "".join(f"  delete static_cast<C{n}*>(all[{n}]);\n" for n in reversed(mine)) + "}\n"
        (folder / f"hand{m}.cpp").write_text(text)
    every = range(FILES)
    names = ", ".join(f"module{m}" for m in every)
    (folder / "list_main.cpp").write_text(
        "#include <jumper/application.hpp>\n#include <chrono>\n#include <cstdio>\n" + "".join(f"void module{m}(jumper::Registry&);\n" for m in every)
        + "int main(int argc, char** argv) {\n  if (argc < 2) return jumper::run(argc, argv, " + names + ");\n"
        "  using clock = std::chrono::steady_clock; double best[3] = {1e9, 1e9, 1e9};\n"
        "  for (int round = 0; round < 20; ++round) {\n    auto t0 = clock::now(); jumper::Application app({" + names + "}); auto t1 = clock::now(); app.start(); auto t2 = clock::now(); app.stop(); auto t3 = clock::now();\n"
        "    if (!app.faults().empty()) return 1;\n"
        "    const double took[] = {std::chrono::duration<double, std::micro>(t1 - t0).count(), std::chrono::duration<double, std::micro>(t2 - t1).count(), std::chrono::duration<double, std::micro>(t3 - t2).count()};\n"
        "    for (int i = 0; i < 3; ++i) if (took[i] < best[i]) best[i] = took[i];\n  }\n"
        '  std::printf("read and check the list %.0f us, build %.0f us, destroy %.0f us\\n", best[0], best[1], best[2]);\n}\n')
    (folder / "hand_main.cpp").write_text(
        "#include <vector>\n" + "".join(f"void build{m}(void**); void destroy{m}(void**);\n" for m in every)
        + f"int main() {{ std::vector<void*> all({count}); " + " ".join(f"build{m}(all.data());" for m in every)
        + " " + " ".join(f"destroy{m}(all.data());" for m in reversed(every)) + " }\n")


def compile_one(source, out, optimise=False, standard="20"):
    if WINDOWS:
        start = time.monotonic()
        subprocess.run([CXX, "-nologo", "-std:c++20" if standard == "20" else "-std:c++latest", "-O2" if optimise else "-Od", "-EHsc", "-permissive-", "-Zc:preprocessor", "-utf-8",
                        *(["-DNDEBUG", "-Gy"] if optimise else []), f"-I{HERE / 'include'}", "-c", str(source), f"-Fo{out}"], check=True, stdout=subprocess.DEVNULL)
        return time.monotonic() - start, 0
    child = subprocess.Popen([CXX, f"-std=c++{standard}", *(["-O2", "-DNDEBUG"] if optimise else ["-O0"]), f"-I{HERE}/include", "-c", str(source), "-o", str(out)])
    _, status, usage = os.wait4(child.pid, 0)
    if status:
        sys.exit(f"{source} does not compile")
    return usage.ru_utime + usage.ru_stime, usage.ru_maxrss / 1024


def best(source, folder):
    return min(compile_one(source, folder / f"one.{OBJECT}") for _ in range(3))


def size_of(folder, name, sources):
    objects = [folder / f"{s.stem}.{OBJECT}" for s in sources]
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        list(pool.map(lambda p: compile_one(p[0], p[1], True, "23" if p[0].parent == HERE / "src" else "20"), zip(sources, objects)))
    program = folder / f"{name}.exe"
    if WINDOWS:
        subprocess.run([CXX, "-nologo", *map(str, objects), f"-Fe{program}", "-link", "-OPT:REF", "-OPT:ICF"], check=True, stdout=subprocess.DEVNULL)
    else:
        subprocess.run([CXX, "-s", "-Wl,--gc-sections", *map(str, objects), "-o", str(program)], check=True)
    return program, program.stat().st_size / 1024


library = sorted((HERE / "src").glob("*.cpp"))
with tempfile.TemporaryDirectory() as temporary:
    root = pathlib.Path(temporary)
    (root / "string.cpp").write_text("#include <string>\n")
    (root / "header.cpp").write_text("#include <string>\n#include <jumper/registry.hpp>\n")
    (root / "empty.cpp").write_text("#include <jumper/application.hpp>\nint main(int argc, char** argv) { return jumper::run(argc, argv); }\n")
    for name in ("string", "header"):
        print(f"{'<string> alone' if name == 'string' else '<string> and our header':44}{best(root / f'{name}.cpp', root)[0]:7.2f} s", flush=True)
    empty = size_of(root, "empty", [*library, root / "empty.cpp"])[1]
    print(f"{'a program with no components':44}{'':9}{empty:28.0f} KB program", flush=True)
    for count in (200, 1000):
        folder = root / str(count)
        folder.mkdir()
        write(folder, count)
        for form, label in (("hand", "by hand"), ("list", "registry")):
            files = [folder / f"{form}{m}.cpp" for m in range(FILES)]
            timed = [best(f, folder) for f in (files if count == 200 else files[4:5])]
            program, size = size_of(folder, form, files + [folder / f"{form}_main.cpp"] + (library if form == "list" else []))
            total = f"{sum(t for t, _ in timed):6.1f} s in all" if count == 200 else " " * 15
            print(f"{f'{count} in {FILES} files, {label}':44}{max(t for t, _ in timed):7.2f} s slowest file {total} {max(m for _, m in timed):5.0f} MB {size:6.0f} KB program", flush=True)
            if form == "list":
                subprocess.run([str(program)], check=True)
                print("   " + subprocess.run([str(program), "time"], check=True, capture_output=True, text=True).stdout.strip(), flush=True)
