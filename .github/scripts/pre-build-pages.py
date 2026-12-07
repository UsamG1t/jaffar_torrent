#!/usr/bin/env python3
"""Stage the Markdown and attachments for a Zensical build."""

import argparse
import os
import re
import shutil
import subprocess
from pathlib import Path
from urllib.parse import quote


REPOSITORY = Path(__file__).resolve().parents[2]
CONFIG = REPOSITORY / ".github" / "pages"
FENCE = re.compile(r"^[ \t]*(`{3,}|~{3,})(.*)$")
DISPLAY_MATH = re.compile(r"( {0,3})\$\$.+\$\$[ \t]*")
ORDERED_ITEM = re.compile(r"\d+\.[ \t]")
HEADING = re.compile(r"^(#{1,6})[ \t]+")
PAGE_LISTS = {
    "[:articles_pages:]": Path("Articles"),
    "[:tasks_pages:]": Path("Tasks"),
    "[:selfwork_pages:]": Path("Tasks/SpeedSelfWork"),
}
# These sources still use paths from before the articles and images were reorganized.
LEGACY_LINKS = {
    Path("Articles/01_Multiprocess_Programming"): {
        "<0. Антология языка C (начало).md>": Path(
            "Articles/00_C_bases/Основы продвинутой работы с ЯП Си.md"
        ),
    },
    Path("Articles/02_Multithreading_Programming"): {
        "<1. Антология языка C (Многопроцессное программирование).md>": Path(
            "Articles/01_Multiprocess_Programming/Процессы и многопроцессное программирование.md"
        ),
    },
    Path("Articles/04_RAID"): {
        f"Attached_materials/RAID{level}.png": Path(f"Articles/04_RAID/RAID{level}.png")
        for level in range(7)
    },
    Path("Articles/06_FileSystems"): {
        f"Attached_materials/FS_Tables{number}.png": Path(
            f"Articles/Attached_materials(НУЖНО ДОПЕРЕТЯНУТЬ И УДАЛИТЬ)/FS_Tables{number}.png"
        )
        for number in range(1, 4)
    },
}


def relative_url(source: Path, destination: Path) -> str:
    return quote(os.path.relpath(destination, source.parent))


def prepare_markdown(markdown: str, source: Path, pages: list[Path]) -> str:
    lines = markdown.splitlines()
    link_updates = LEGACY_LINKS.get(source.parent, {})
    prepared = []
    headings = []
    fence = ""
    for index, line in enumerate(lines):
        marker = FENCE.match(line)
        if marker:
            delimiter, suffix = marker.groups()
            if not fence:
                fence = delimiter
            elif delimiter.startswith(fence) and not suffix.strip():
                fence = ""
        elif not fence:
            label = line.rstrip()
            if label == "[:contents:]":
                continue
            if label in PAGE_LISTS:
                directory = PAGE_LISTS[label]
                for page in pages:
                    if page != source and page.is_relative_to(directory):
                        prepared.append(f"- [{page.stem}]({relative_url(source, page)})")
                continue

            for old_url, destination in link_updates.items():
                line = line.replace(f"]({old_url})", f"]({relative_url(source, destination)})")

            if heading := HEADING.match(line):
                headings.append((len(prepared), len(heading[1])))

            formula = DISPLAY_MATH.fullmatch(line)
            if formula:
                previous = next((item for item in reversed(prepared) if item.strip()), "")
                # Python Markdown requires four spaces for a continuation in a list.
                if len(formula[1]) == 3 and ORDERED_ITEM.match(previous):
                    line = " " + line
                if prepared and prepared[-1].strip():
                    prepared.append("")
                if index + 1 < len(lines) and lines[index + 1].strip():
                    line += "\n"
        prepared.append(line)

    # Zensical uses the first H1 as a page title. Treat multiple H1s as sections.
    if sum(level == 1 for _, level in headings) > 1:
        for index, level in headings:
            if level < 6:
                prepared[index] = "#" + prepared[index]

    return "\n".join(prepared) + ("\n" if markdown.endswith("\n") else "")


def stage_site(project: Path) -> None:
    docs = project / "docs"
    docs.mkdir(parents=True)
    tracked = subprocess.check_output(["git", "ls-files", "-z"], cwd=REPOSITORY)
    paths = [Path(name) for name in tracked.decode("utf-8").split("\0") if name]
    paths = [
        path for path in paths
        if path != Path("_config.yml") and not any(part.startswith(".") for part in path.parts)
    ]
    pages = sorted(path for path in paths if path.suffix.lower() == ".md")
    for path in paths:
        source = REPOSITORY / path
        target = docs / path
        target.parent.mkdir(parents=True, exist_ok=True)
        if path.suffix.lower() == ".md":
            markdown = prepare_markdown(source.read_text(encoding="utf-8"), path, pages)
            target.write_text(markdown, encoding="utf-8")
        else:
            shutil.copy2(source, target)

    scripts = docs / "javascripts"
    scripts.mkdir(exist_ok=True)
    shutil.copy2(CONFIG / "mathjax.js", scripts / "mathjax-config.js")
    shutil.copy2(CONFIG / "zensical.toml", project / "zensical.toml")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("project", type=Path, help="temporary Zensical project directory")
    stage_site(parser.parse_args().project)


if __name__ == "__main__":
    main()
