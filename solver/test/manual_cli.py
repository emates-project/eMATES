"""Check option coverage, argument requirements, aliases and handlers for advmates-calc."""

from pathlib import Path
import re

SOLVER = Path(__file__).resolve().parents[1]
MANUAL = SOLVER.parent / "doc/manual/cli.md"
CASE = r"\bcase\s+('[a-zA-Z]'|\d+)\s*:\s*"


def code(path):
    return re.sub(r'//[^\n]*|/\*.*?\*/', " ", path.read_text(encoding="utf-8"), flags=re.S)


def handlers(text):
    """Map adjacent case labels to their shared branch, ignoring empty fall-throughs."""
    branches = {}
    for block in re.finditer(r"((?:" + CASE + r")+)(.*?)\bbreak\s*;", text, re.S):
        labels, body = block[1], block[3]
        if re.fullmatch(r'\s*(?:default\s*:)?\s*', body):
            continue
        for name in re.findall(CASE, labels):
            branches[name] = body
    return branches


def options(solver):
    common = code(solver / "AppMates.cpp")
    batch = handlers(common)
    batch.update(handlers(code(solver / "AppCalc.cpp")))
    gui = handlers(code(solver / "AppSim.cpp"))
    result = {}

    def add(name, takes_value, label):
        if name in result:
            raise ValueError("Duplicate option in source " + name)
        owner = "calc" if label in batch else "sim" if label in gui else "unused"
        result[name] = (takes_value, owner, batch.get(label) or gui.get(label))

    short = re.search(r'AppMates::shortOptions\s*=\s*"([^"]+)"', common)[1]
    for name, suffix in re.findall(r'([a-zA-Z])(:?)', short):
        add("-" + name, bool(suffix), "'" + name + "'")
    if len(short.replace(":", "")) != len(result) or "::" in short:
        raise ValueError("Review short option syntax")

    table = re.search(r'AppMates::longOptions\[\]\s*=\s*\{(.*?)\};', common, re.S)[1]
    rows = re.findall(r"""\{\s*"([^"]+)"\s*,\s*([01])\s*,\s*0\s*,\s*('[a-zA-Z]'|\d+)\s*\}""", table)
    if not rows or table.count("{") != len(rows) + 1:  # plus the terminator
        raise ValueError("Review long option syntax")
    for name, required, label in rows:
        add("--" + name, required == "1", label)
    return result


def check(solver, manual):
    expected = options(solver)
    seen = set()
    problems = []
    for number, line in enumerate(manual.read_text(encoding="utf-8").splitlines(), 1):
        if not line.startswith("| `-"):
            continue
        columns = [cell.strip() for cell in line.strip("|").split("|")]
        if len(columns) != 5:
            problems.append("Malformed option row at line " + str(number))
            continue
        names, arg, owner, ja, en = columns
        aliases = re.findall(r'`(-[^`]+)`', names)
        if not aliases or not re.search(r'[\u3040-\u30ff\u3400-\u9fff]', ja) or not re.search('[a-zA-Z]', en):
            problems.append("Missing option or bilingual description at line " + str(number))
        branches = set()
        for name in aliases:
            if name in seen:
                problems.append("Duplicate option " + name)
            seen.add(name)
            if name not in expected:
                problems.append("Unknown option " + name)
                continue
            required, actual, branch = expected[name]
            if required != (arg != "—" and bool(arg)):
                problems.append("Wrong argument requirement for " + name)
            if owner != actual:
                problems.append("{} handled by {}, found {}".format(name, actual, owner))
            branches.add(branch)
        if len(branches) > 1:
            problems.append("Mismatched aliases " + names)
    for name in sorted(expected.keys() - seen):
        problems.append("Undocumented option " + name)
    if problems:
        raise SystemExit("\n".join(problems))
    print("Checked {} short and long option spellings.".format(len(seen)))


if __name__ == "__main__":
    check(SOLVER, MANUAL)
