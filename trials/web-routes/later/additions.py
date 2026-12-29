"""Shows that two things left out of 0.1 can be added later without breaking a user (D-66).

It copies the web headers, adds a time limit for one route and a member of the user's own to a problem, and
type-checks every example, every sketch and one file with the new forms against the copy.

    python trials/web-routes/later/additions.py <compiler>        from the root
"""
import glob
import pathlib
import shutil
import subprocess
import sys
import tempfile

root = pathlib.Path(__file__).resolve().parents[3]
compiler = sys.argv[1] if len(sys.argv) > 1 else "c++"


def change(text, old, new):
    assert text.count(old) == 1, old
    return text.replace(old, new)


with tempfile.TemporaryDirectory() as folder:
    copy = pathlib.Path(folder) / "include"
    shutil.copytree(root / "libs/web/include", copy)
    header = copy / "jumper/web/web.hpp"
    text = header.read_text(encoding="utf-8")
    # 1. `route` returns a handle in place of nothing. A line that drops the result compiles as before.
    text = change(text, "    void route(F handler, typename detail::handler_marks<F>::list marks",
                  "    detail::added_route route(F handler, typename detail::handler_marks<F>::list marks")
    text = change(text, "        detail::add_route<C, Line, F>(component_, routes_, handler, marks, at);\n",
                  "        detail::add_route<C, Line, F>(component_, routes_, handler, marks, at);\n        return detail::added_route{};\n")
    text = change(text, "/// What the function that you give to `jumper::routes` receives",
                  "namespace detail {\nstruct added_route {\n    added_route time_limit(std::chrono::nanoseconds) const { return *this; }\n};\n}\n"
                  "/// What the function that you give to `jumper::routes` receives")
    # 2. One more function on `Problem`, whose state is behind a pointer.
    text = change(text, "    Problem with_error(std::string field, std::string rule) const;\n",
                  "    Problem with_error(std::string field, std::string rule) const;\n    Problem with_member(std::string name, std::string value) const;\n")
    header.write_text(text, encoding="utf-8", newline="\n")
    flags = ["-std=c++20", "-fsyntax-only", "-Wall", "-Wextra", "-Werror", f"-I{copy}", f"-I{root / 'examples'}"]
    flags += [f"-I{root / 'libs' / module / 'include'}" for module in "base json http async container config app log".split()]
    files = sorted(glob.glob(str(root / "examples/*.cpp")) + glob.glob(str(root / "examples/sketches/*.cpp")))
    files.append(str(root / "trials/web-routes/later/uses.cpp"))
    failed = [file for file in files if subprocess.run([compiler, *flags, file]).returncode != 0]
    print(f"{len(files)} files checked against the headers with the two additions, {len(failed)} failed")
    sys.exit(1 if failed else 0)
