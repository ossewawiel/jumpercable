"""Each file here must fail to compile, in the user's line, with the words of its first line (AG-06).

The first line of a file is `// expect: <words>`. The line with the mistake ends with `// wrong`.

    check.py compile <compiler> <flags...> -- <files...>             GCC and Clang: one compiler run for each file
    check.py build <cmake> <build folder> <target> <config> <files...>   Visual Studio: one build, read file by file
"""
import concurrent.futures
import os
import pathlib
import re
import subprocess
import sys


def expected(file):
    lines = pathlib.Path(file).read_text(encoding="utf-8").splitlines()
    words = lines[0].removeprefix("// expect:").strip()
    if not lines[0].startswith("// expect:") or not words:
        return None, None
    wrong = [number for number, line in enumerate(lines, 1) if line.rstrip().endswith("// wrong")]
    return words, wrong[0] if len(wrong) == 1 else None


def judge(file, compiled, output):
    """Why this file does not pass, or nothing."""
    name = pathlib.Path(file).name
    words, line = expected(file)
    if words is None:
        return "its first line must be `// expect: <words>`"
    if line is None:
        return "exactly one line must end with `// wrong`"
    if compiled:
        return "it compiled"
    if words not in output:
        return f"the compiler did not say: {words}"
    if not re.search(re.escape(name) + r"[:(]" + str(line) + r"\b", output):
        return f"the compiler did not name line {line}, where the mistake is"
    return None


def compile_each(compiler, flags, files):
    def one(file):
        run = subprocess.run([compiler, *flags, file], capture_output=True, text=True, errors="replace")
        return file, run.returncode == 0, run.stdout + run.stderr

    with concurrent.futures.ThreadPoolExecutor(max_workers=min(8, os.cpu_count() or 2)) as pool:
        return list(pool.map(one, files))


def build_once(cmake, folder, target, config, files):
    run = subprocess.run([cmake, "--build", folder, "--target", target, "--config", config],
                         capture_output=True, text=True, errors="replace")
    # One block for each error or warning: a line that starts at the margin, and the indented lines below it. The block names its file
    # as "(compiling source file ...)". Without that line, the error is in the file itself, or in the file that the
    # compiler named last.
    names = {pathlib.Path(file).name: file for file in files}
    parts, block, owner, last = {file: [] for file in files}, [], None, None

    def close():
        if block and owner:
            parts[owner].extend(block)

    for line in (run.stdout + run.stderr).splitlines():
        if line.strip() in names:
            last = names[line.strip()]
        elif line[:1].strip() and re.search(r": (fatal error|error|warning) ", line):
            close()
            start = re.match(r"(.*?)\(\d+(,\d+)?\)", line)
            block, owner = [line], names.get(pathlib.PureWindowsPath(start.group(1)).name if start else "", last)
        elif block and not line[:1].strip():
            block.append(line)
            named = re.search(r"\(compiling source file '([^']+)'\)", line)
            if named:
                owner = names.get(pathlib.PurePosixPath(named.group(1).replace("\\", "/")).name, owner)
        else:
            close()
            block, owner = [], None
    close()
    return [(file, not re.search(r": (fatal error|error) ", "\n".join(parts[file])), "\n".join(parts[file])) for file in files]


def main(arguments):
    if arguments[:1] == ["compile"]:
        split = arguments.index("--")
        results = compile_each(arguments[1], arguments[2:split], arguments[split + 1:])
    elif arguments[:1] == ["build"]:
        results = build_once(arguments[1], arguments[2], arguments[3], arguments[4], arguments[5:])
    else:
        print(__doc__)
        return 2
    failed = 0
    for file, compiled, output in sorted(results):
        reason = judge(file, compiled, output)
        print(f"{'WRONG  ' if reason else 'refused'} {pathlib.Path(file).name}{': ' + reason if reason else ''}")
        if reason:
            failed += 1
            print("\n".join("    " + line for line in output.splitlines()[:30]))
    print(f"wrong uses: {len(results)} checked, {failed} not refused as they should be")
    return 1 if failed or not results else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
