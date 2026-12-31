"""Compare the bilingual GV tables with solver registrations, including optional builds."""

from pathlib import Path
import re

SOLVER = Path(__file__).resolve().parents[1]
MANUAL = SOLVER.parent / "doc/manual/settings.md"
NEW = re.compile(
    r'\bsetNew(Flag|String|Numeric)\s*\(\s*"(\w+)"\s*,\s*(.*?)\s*\)\s*;', re.S
)


def source(path):
    # Ignore commented-out defaults. Keep quoted strings intact.
    return re.sub(
        r'("(?:\\.|[^"\\])*")|//[^\n]*|/\*.*?\*/',
        lambda match: match.group(1) or " ",
        path.read_text(encoding="utf-8"), flags=re.S,
    )


def display(value):
    """Keep units and expressions visible without executing C++."""
    value = " ".join(value.split())
    if value.startswith('"') and value.endswith('"'):
        return value[1:-1] or '""'
    for var, prefix in (("dataPath", "D/"), ("resultPath", "R/"),
                        ("logPath", "D/log/"), ("cachePath", "D/cache/"),
                        ('gv.getString("DATA_DIRECTORY")', "D/")):
        if value == var:
            return prefix
        start = var + ' + "'
        if value.startswith(start) and value.endswith('"'):
            return prefix + value[len(start):-1]
    return value


def settings(solver):
    defaults = {}
    gui = source(solver / "AppSim.cpp")
    common = source(solver / "AppMates.cpp")
    initial = source(solver / "GVInitializer.cpp")

    # Changes to these roots require reviewing the D/ and R/ legend too.
    paths = dict(re.findall(r'\bstring\s+(\w+Path)\s*=\s*dataPath\s*\+\s*"([^"]*)"', initial))
    for var, path in (("resultPath", "result"), ("logPath", "log/"), ("cachePath", "cache/")):
        if paths.get(var) != path:
            raise ValueError("Review directory abbreviation for " + var)

    # CLI attempts to set already registered flags have no effect.
    registrations = NEW.findall(initial) + NEW.findall(gui)
    registered = {key for _, key, _ in registrations}
    registrations.extend(row for row in NEW.findall(common) if row[1] not in registered)
    for kind, key, value in registrations:
        value = display(value)
        if key in defaults:
            if key not in ("VIS_VIEW_SIZE", "NUM_THREAD") or defaults[key][0] != kind:
                raise ValueError("Review duplicate default for " + key)
            separator = " or " if key == "VIS_VIEW_SIZE" else " / "
            value = defaults[key][1] + separator + value
        defaults[key] = kind, value

    # AppSim pre-sets some output flags before the common setNew calls.
    before_init = gui[:gui.index("AppMates::initialize(")]
    for key, value in re.findall(r'resetFlag\(\s*"(\w+)"\s*,\s*(true|false)\s*\)', before_init):
        if key not in defaults or defaults[key][0] != "Flag":
            raise ValueError("Unknown GUI flag before initialization " + key)
        defaults[key] = "Flag", defaults[key][1] + " / " + value

    times = []
    for header in ("AppCalc.hpp", "AppSim.hpp"):
        match = re.search(r'\bDEFAULT_MAX_TIME\s*=\s*(\d+)ul\s*\*\s*(\d+)ul\s*;',
                          source(solver / header))
        if not match:
            raise ValueError("Review DEFAULT_MAX_TIME in " + header)
        times.append(str(int(match[1]) * int(match[2])))
    defaults["MAX_TIME"] = "uint", " / ".join(times)

    # Display controls are populated by GUI actions, outside GVInitializer.
    for directory in ("vis", "ped"):
        for cpp in (solver / directory).glob("*.cpp"):
            for kind, key in re.findall(r'get(Flag|Numeric|String)\s*\(\s*"(VIS_\w+)"', source(cpp)):
                defaults.setdefault(key, (kind, "GUI"))
    return defaults


def check(solver, manual):
    expected = settings(solver)
    # A late GUI registration or a disabled feature must still have a known type.
    optional = dict(re.findall(r'\{"(\w+)", Type::(\w+)\}', source(solver / "io/GVReader.cpp")))
    conditional = {"PEDESTRIAN_INFLOW_MONITOR_FILE", "GENERATE_PEDESTRIAN_FILE",
                   "TRAM_LINE_FILE", "TRAM_SPEED_LIMIT"}
    if optional != {k: t for k, (t, _) in expected.items()
                    if k.startswith("VIS_") or k in conditional}:
        raise SystemExit("Check delayed and build-specific setting types in GVReader.cpp")
    seen = set()
    problems = []
    for number, line in enumerate(manual.read_text(encoding="utf-8").splitlines(), 1):
        if not line.startswith("| `"):
            continue
        columns = [cell.strip() for cell in line.strip("|").split("|")]
        if len(columns) != 5:
            problems.append("Malformed settings row at line " + str(number))
            continue
        name, kind, value, ja, en = columns
        key = name.strip("`")
        if key in seen:
            problems.append("Duplicate key " + key)
        seen.add(key)
        if key not in expected:
            problems.append("Unknown setting " + key)
        elif (kind, value) != (expected[key][0], "`" + expected[key][1] + "`"):
            problems.append("{} expected {}, found {}".format(key, expected[key], (kind, value)))
        if not re.search(r'[\u3040-\u30ff\u3400-\u9fff]', ja) or not re.search('[a-zA-Z]', en):
            problems.append("Missing bilingual description for " + key)
    for key in sorted(expected.keys() - seen):
        problems.append("Missing setting " + key)
    if problems:
        raise SystemExit("\n".join(problems))
    print("Checked {} documented settings and GUI controls.".format(len(seen)))


if __name__ == "__main__":
    check(SOLVER, MANUAL)
