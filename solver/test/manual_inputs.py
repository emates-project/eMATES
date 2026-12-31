"""Check the bilingual input tables against the solver's default paths."""

from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[2]


def input_defaults(root):
    solver = root / "solver"
    source = (solver / "GVInitializer.cpp").read_text(encoding="utf-8")
    app = (solver / "AppMates.cpp").read_text(encoding="utf-8")
    data = re.search(r'_dataPath\(\s*"([^"]+)"\s*\)', app)
    cache = re.search(r'string\s+cachePath\s*=\s*dataPath\s*\+\s*"([^"]+)"', source)
    if not data or not cache:
        raise AssertionError("Check the data and cache directory initializers")
    paths = {"dataPath": data.group(1), "cachePath": cache.group(1)}
    entries = re.findall(
        r'gv\.setNewString\(\s*"(\w+)"\s*,\s*([^;]*?)\s*\);', source
    )
    defaults = {}
    for key, expression in entries:
        # manual-settings checks these behavioral strings and their defaults.
        # They are not filenames, even though GVManager stores both as strings.
        settings = {"CS_SELECTION_RULE", "EV_EXTERNAL_CS_PURPOSE", "CS_DEFER_POINTS",
                    "MOTION_TRACE_VEHICLE"}
        if key in settings or key.startswith(("RESULT_", "LOG_", "CS_SEARCH_STRATEGY_")):
            continue
        # An empty path disables an optional file. Keep the literal visible in the table.
        if expression == '""':
            defaults[key] = expression
            continue
        if expression in paths:
            defaults[key] = paths[expression]
            continue
        value = re.fullmatch(r'(?:(dataPath|cachePath)\s*\+\s*)?"([^"]+)"', expression)
        if not value:
            raise AssertionError("Check input path expression for " + key)
        prefix, suffix = value.groups()
        # File paths are documented relative to the selected data directory.
        defaults[key] = (paths["cachePath"] if prefix == "cachePath" else "") + suffix
    if "MAP_NETWORK_FILE" not in defaults:
        raise AssertionError("Could not find solver input declarations")
    return defaults


def check(root=ROOT):
    expected = input_defaults(root)
    document = ROOT / "doc" / "manual" / "inputs.md"
    rows = re.findall(
        r"^\|\s*`([A-Z][A-Z0-9_]+)`\s*\|\s*`([^`]+)`\s*\|",
        document.read_text(encoding="utf-8"),
        re.MULTILINE,
    )
    actual = dict(rows)
    if len(rows) != len(actual):
        raise AssertionError("Duplicate input key in " + str(document))
    if actual != expected:
        errors = [
            "{}: solver={!r}, manual={!r}".format(key, expected.get(key), actual.get(key))
            for key in sorted(set(expected) | set(actual))
            if expected.get(key) != actual.get(key)
        ]
        raise AssertionError("\n".join(errors))
    print("Verified {} solver input keys and defaults.".format(len(expected)))


if __name__ == "__main__":
    check()
