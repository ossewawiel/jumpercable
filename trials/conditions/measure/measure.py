"""Cost of conditions: time to decide, size, and build time of a starter file.

Linux:    scripts/lane.sh gcc-14 python3 trials/conditions/measure/measure.py
Windows:  python trials/conditions/measure/measure.py     in a Visual Studio prompt
"""
import os
import pathlib
import subprocess
import sys
import tempfile
import time

HERE = pathlib.Path(__file__).resolve().parent.parent
WINDOWS = sys.platform == "win32"
CXX = "cl" if WINDOWS else os.environ.get("CXX", "g++")
EXE = ".exe" if WINDOWS else ""

# S starters with four components each: a default, one that asks a property, and two that ask about the starter before.
MAIN = """
#include <jumper/application.hpp>
#include <chrono>
#include <cstdio>
#include <utility>
template <int> struct Base {}; template <int N> struct Default : Base<N> {}; template <int> struct Extra {}; template <int> struct Check {}; template <int> struct Link {};
template <int N> void parts(jumper::Parts& it) {
    it.when(jumper::property("on").or_unset());
    it.add_default<Base<N>, Default<N>>();
    it.add<Extra<N>>().when(jumper::property("extra"));
    it.add<Check<N>>().when(jumper::present<Base<N>>());
    if constexpr (N == 0) it.add<Link<N>>(); else it.add<Link<N>>().when(jumper::present<Link<N - 1>>());
}
template <int... N> std::vector<jumper::Listed> all(std::integer_sequence<int, N...>) { return {jumper::Starter{names[N], parts<N>}...}; }
int main() {
    const auto list = all(std::make_integer_sequence<int, COUNT>{});
    double best = 1e9;
    for (int round = 0; round < 20; ++round) {
        const auto start = std::chrono::steady_clock::now();
        const jumper::Application app(list, {});
        const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        if (!app.faults().empty()) return 1;
        if (took < best) best = took;
    }
    std::printf("%.2f ms", best);
}
"""
PLAIN = "struct A {}; struct B : A {}; void* a() { return new B; }\n"
STARTER = """#include <jumper/starter.hpp>
template <int> struct A {}; template <int N> struct B : A<N> {};
void parts(jumper::Parts& it) {
""" + "".join(f'    it.add_default<A<{n}>, B<{n}>>().when(jumper::property("key{n}"), jumper::present<A<{n + 1}>>());\n' for n in range(10)) + "}\n"
EMPTY = '#include <jumper/application.hpp>\nint main(int argc, char** argv) { return jumper::run(argc, argv); }\n'
NOTHING = "int main() {}\n"


def compile_one(source, out, optimise, standard):
    if WINDOWS:
        command = [CXX, "-nologo", "-std:c++20" if standard == 20 else "-std:c++latest", *(["-O2", "-DNDEBUG", "-Gy"] if optimise else ["-Od"]), "-EHsc", "-permissive-", "-Zc:preprocessor", "-utf-8", f"-I{HERE / 'include'}", "-c", str(source), f"-Fo{out}"]
    else:
        command = [CXX, f"-std=c++{standard}", *(["-O2", "-DNDEBUG", "-ffunction-sections"] if optimise else ["-O0"]), f"-I{HERE}/include", "-c", str(source), "-o", str(out)]
    start = time.monotonic()
    subprocess.run(command, check=True, stdout=subprocess.DEVNULL)
    return time.monotonic() - start


def link(objects, out):
    command = [CXX, "-nologo", *map(str, objects), f"-Fe{out}", "-link", "-OPT:REF"] if WINDOWS else [CXX, *map(str, objects), "-Wl,--gc-sections", "-s", "-o", str(out)]
    subprocess.run(command, check=True, stdout=subprocess.DEVNULL)
    return out.stat().st_size


with tempfile.TemporaryDirectory() as name:
    at = pathlib.Path(name)
    library = []
    for source in sorted((HERE / "src").glob("*.cpp")):
        library.append(at / f"{source.stem}.obj")
        compile_one(source, library[-1], True, 23)

    def program(name, text, extra):
        (at / f"{name}.cpp").write_text(text)
        compile_one(at / f"{name}.cpp", at / f"{name}.obj", True, 20)
        return link([at / f"{name}.obj", *extra], at / f"{name}{EXE}")

    nothing, empty = program("nothing", NOTHING, []), program("empty", EMPTY, library)
    print(f"library: {(empty - nothing) / 1024:.0f} KB on top of an empty program")
    sizes = []
    for count in (10, 30, 100):
        text = MAIN.replace("COUNT", str(count)).replace("template <int> struct Base", "static const char* const names[] = {" + ", ".join(f'"s{n:03}"' for n in range(count)) + "};\ntemplate <int> struct Base", 1)
        sizes.append(program(f"many{count}", text, library))
        took = subprocess.run([at / f"many{count}{EXE}"], check=True, capture_output=True, text=True).stdout
        print(f"{count} starters, {count * 4} components: decided in {took}")
    print(f"each component adds {(sizes[2] - sizes[0]) / 360:.0f} bytes")
    for label, text in (("two classes, no framework", PLAIN), ("a starter with ten defaults and twenty conditions", STARTER)):
        (at / "file.cpp").write_text(text)
        print(f"{label}: {min(compile_one(at / 'file.cpp', at / 'file.obj', False, 20) for _ in range(5)):.2f} s to compile")
