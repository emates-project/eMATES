"""Check local destinations and keep published shell examples under test."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]
MANUAL = ROOT / "doc" / "manual"


def check():
    documents = [ROOT / "README.md", ROOT / "examples" / "README.md"]
    documents.extend(sorted(MANUAL.glob("*.md")))
    links = 0
    for path in documents:
        page = path.read_text(encoding="utf-8")
        for target in re.findall(r"\]\(([^)\s]+)\)", page):
            dest = target.split("#", 1)[0]
            if not dest or dest.startswith(("https://", "http://")):
                continue
            relative = (path.parent / dest).resolve().relative_to(ROOT)
            if not (ROOT / relative).exists():
                raise AssertionError(f"{path}: missing {target}")
            links += 1
        # Only the README build steps and the tested examples may use shell fences.
        blocks = re.findall(r"^```(?:bash|sh|shell)\s*$", page, re.M)
        expected = {"README.md": 1, "doc/manual/quickstart.md": 2,
                    "doc/manual/outputs.md": 2, "doc/manual/cli.md": 1}
        if len(blocks) != expected.get(path.relative_to(ROOT).as_posix(), 0):
            raise AssertionError(f"{path}: register or update the example test")
    print(f"Verified {links} local links across {len(documents)} pages.")


if __name__ == "__main__":
    check()
