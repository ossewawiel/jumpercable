"""Public headers may include only the C++ standard library and other jumper headers (P-08, TL-25)."""
import pathlib
import re
import sys

root = pathlib.Path(__file__).resolve().parent.parent
faults = []
count = 0
for header in sorted(root.glob("libs/*/include/**/*")):
    if not header.is_file():
        continue
    count += 1
    name = header.relative_to(root).as_posix()
    if header.suffix != ".hpp":
        faults.append(f"{name}: a public header ends in .hpp")
        continue
    for number, line in enumerate(header.read_text(encoding="utf-8").splitlines(), 1):
        found = re.match(r'\s*#\s*include\s*([<"])([^>"]+)[>"]', line)
        if not found:
            continue
        bracket, target = found.groups()
        ours = bracket == "<" and target.startswith("jumper/")
        standard = bracket == "<" and re.fullmatch(r"[a-z_0-9]+", target)
        if not (ours or standard):
            faults.append(f"{name}:{number}: includes {target}. Keep other libraries and C headers in src/")

for fault in faults:
    print(fault)
print(f"public headers: {count} checked, {len(faults)} faults")
sys.exit(1 if faults or count == 0 else 0)
