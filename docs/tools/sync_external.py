#!/usr/bin/env python3
"""Copy repository files that live outside docs/ into docs/_external/.

Zola's load_data only reads inside the site directory (symlinks are resolved
and rejected), so the build reads these copies instead. Run it before
`zola build` and `zola check`; docs/_external/ is generated and git-ignored.

  examples/**   -> docs/_external/examples/**   (the `example` component)
  ROADMAP.md    -> docs/_external/ROADMAP.md    (when present)
"""
import shutil
from pathlib import Path

DOCS = Path(__file__).resolve().parents[1]
ROOT = DOCS.parent
OUT = DOCS / "_external"


def main():
    if OUT.exists():
        shutil.rmtree(OUT)
    OUT.mkdir()
    shutil.copytree(ROOT / "examples", OUT / "examples")
    if (ROOT / "ROADMAP.md").is_file():
        shutil.copy2(ROOT / "ROADMAP.md", OUT / "ROADMAP.md")
    print(f"synced external files into {OUT.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
