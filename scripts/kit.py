#!/usr/bin/env python3
"""Writes apps/mootstone/kit.blood: what a model on one of your own machines gets to make a small app with, since it
works without a network. Run it after a change to docs/apps.md, packages/small_app, packages/ext_wire or an example.
With --check it only says whether that file is as it should be."""
import pathlib, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
INTO = ROOT / "apps/mootstone/kit.blood"


def between(text, start, end):
    """The text without what lies between these two, which both have to be there once."""
    assert text.count(start) == 1 and text.count(end) == 1, (start, end)
    return text[: text.index(start)] + text[text.index(end):]


def raw(text):
    assert '"#' not in text
    return 'r#"' + text + '"#'


# Where Blood is written about and how packages are fetched is of no use without a network.
guide = between((ROOT / "docs/apps.md").read_text(), "## Before you write", "`my_app.blood` has the state")
start = guide[guide.index("```blood\nnamespace my_app") + len("```blood\n"):]
start = start[: start.index("```")]

parts = []
for name in ("small_app", "ext_wire"):
    for f in sorted((ROOT / "packages" / name).glob("*.blood")):
        if not f.name.endswith("_tests.blood"):
            parts.append((f"{name}/{f.name}", f.read_text()))
examples = [(f"{f.parent.name}.blood", f.read_text()) for f in sorted((ROOT / "examples").glob("*/*.blood")) if f.name != "package.blood"]


def table(name, about, rows):
    lines = "".join(f"    ({raw(a)}, {raw(b)})\n" for a, b in rows)
    return f"/// {about}\npub const {name}: [(str, str); {len(rows)}] = [\n{lines}]\n"


text = "\n".join([
    "/// What a model on one of your own machines gets to make a small app with. `scripts/kit.py` writes this file.\nnamespace mootstone.kit\n",
    f"/// How such an app is made.\npub const GUIDE: str = {raw(guide)}\n",
    f"/// The app that it begins with.\npub const START: str = {raw(start)}\n",
    table("PARTS", "The packages that every such app uses.", parts),
    table("EXAMPLES", "Whole apps to learn from.", examples),
])
if "--check" in sys.argv:
    if not INTO.exists() or INTO.read_text() != text:
        sys.exit("apps/mootstone/kit.blood is not up to date. Run scripts/kit.py.")
else:
    INTO.write_text(text)
