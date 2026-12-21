#!/usr/bin/env python3
"""Generate update.json notes from the current version section of HISTORY.md.

Run from anywhere (paths derive from this file):
    python build/gen_update_json.py
    python build/gen_update_json.py --check

`notes` is the HISTORY section verbatim (local paths / emails scrubbed). The
closed Markdown subset is the one parsed by core/MarkdownLite.cpp; unsupported
syntax fails here instead of reaching a user's update window as raw markup.
"""
import argparse
import datetime
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HISTORY = ROOT / "docs/maintainer/HISTORY.md"
UPDATE = ROOT / "update.json"
CMAKE = ROOT / "CMakeLists.txt"

# Same closed subset as core/MarkdownLite.cpp and ui/MarkdownView.cpp.
_FORBIDDEN = [
    ("链接", re.compile(r"\[[^\]]*\]\([^)]*\)")),
    ("图片", re.compile(r"!\[[^\]]*\]\(")),
    ("表格", re.compile(r"^\s*\|")),
    ("围栏代码", re.compile(r"^\s*```")),
    ("有序列表", re.compile(r"^\s*\d+\.\s")),
]
_ITALIC_STAR = re.compile(r"\*(?!\*)")
_ITALIC_UNDER = re.compile(r"(?<![A-Za-z0-9_])_[^_\s][^_]*_(?![A-Za-z0-9_])")


def fail(message: str) -> None:
    print(f"[x] {message}", file=sys.stderr)
    raise SystemExit(1)


def scrub(text: str) -> str:
    text = re.sub(r'(?i)[A-Za-z]:\\Users\\[^\s)"]+', "(local path omitted)", text)
    text = re.sub(r'(?i)[A-Za-z]:[\\/][^\s)"]+', "(local path omitted)", text)
    text = re.sub(r"[\w.+-]+@[\w.-]+\.[A-Za-z]{2,}", "(email omitted)", text)
    return text


def lint_notes(notes: str) -> None:
    for number, line in enumerate(notes.splitlines(), 1):
        if re.match(r"^\s*```", line):
            fail(f"HISTORY 小节第 {number} 行用了子集外语法（围栏代码）：{line.strip()[:80]}")
        # Inline code is literal; bold markers are paired by the renderer.
        stripped = re.sub(r"`+[^`]*`+", "", line).replace("**", "")
        for name, pattern in _FORBIDDEN:
            if pattern.search(stripped):
                fail(f"HISTORY 小节第 {number} 行用了子集外语法（{name}）：{line.strip()[:80]}")
        if _ITALIC_STAR.search(stripped) or _ITALIC_UNDER.search(stripped):
            fail(f"HISTORY 小节第 {number} 行用了斜体（子集外）：{line.strip()[:80]}")


def history_notes(version: str) -> str:
    text = HISTORY.read_text(encoding="utf-8-sig")
    pattern = re.compile(
        rf"(?ms)^##[ \t]+{re.escape(version)}(?:[ \t]*（[^）]*）)?[ \t]*\n"
        r"(.*?)(?=^##[ \t]|^---[ \t]*$|\Z)"
    )
    match = pattern.search(text)
    if not match:
        fail(f"HISTORY.md 缺少 `## {version}` 小节")
    notes = scrub(match.group(1).strip())
    if not notes:
        fail(f"HISTORY.md 的 `## {version}` 小节是空的")
    lint_notes(notes)
    return notes


def retarget(url: str, fallback: str, version: str, present: bool) -> str:
    # An explicitly empty URL disables that mirror; only a missing key gets
    # the default, otherwise regenerating a single-mirror manifest would
    # silently re-enable the other source.
    if present and not url:
        return ""
    prefix = None
    match = re.match(r"^(.*/releases/download/)[^/]+/[^/]+$", url)
    if match:
        prefix = match.group(1)
    elif url and "/releases/download/" not in url:
        prefix = url.rstrip("/") + "/releases/download/"
    if not prefix:
        prefix = fallback
    return f"{prefix}{version}/AHKDeck_{version}.zip"


def build_manifest(existing: dict, version: str, published: str) -> dict:
    notes = history_notes(version)
    url_gitee = retarget(
        str(existing.get("url_gitee", "")),
        "https://gitee.com/qiuzongman/AHKDeck/releases/download/",
        version,
        "url_gitee" in existing,
    )
    url_github = retarget(
        str(existing.get("url_github", "")),
        "https://github.com/zongmanqiu/AHKDeck/releases/download/",
        version,
        "url_github" in existing,
    )
    if not url_gitee and not url_github:
        fail("update.json 没有可用的下载地址（url_gitee/url_github 不能同时为空）")
    return {
        "version": version,
        "published": published,
        "notes": notes,
        "url_gitee": url_gitee,
        "url_github": url_github,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--published", default="", help="YYYY-MM-DD; defaults to existing date for the same version, else today")
    parser.add_argument("--check", action="store_true", help="verify update.json is already in sync; do not write")
    parser.add_argument("--notes-out", default="", help="write the scrubbed notes to this file and exit")
    args = parser.parse_args()


    cmake_version = re.search(
        r"project\s*\(\s*AHKDeck\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)",
        CMAKE.read_text(encoding="utf-8-sig"),
    )
    if not cmake_version:
        fail("CMakeLists.txt 找不到 AHKDeck VERSION")
    version = cmake_version.group(1)

    if args.notes_out:
        notes = history_notes(version)
        Path(args.notes_out).write_text(notes + "\n", encoding="utf-8", newline="\n")
        return 0

    existing = {}
    if UPDATE.exists():
        try:
            existing = json.loads(UPDATE.read_text(encoding="utf-8-sig"))
        except json.JSONDecodeError as error:
            fail(f"update.json 不是合法 JSON：{error}")
    same_version = existing.get("version") == version
    published = args.published or (str(existing.get("published", "")) if same_version else "") or datetime.date.today().isoformat()
    if not re.fullmatch(r"\d{4}-\d{2}-\d{2}", published):
        fail(f"--published 需要 YYYY-MM-DD，收到 {published!r}")

    manifest = build_manifest(existing, version, published)
    if args.check:
        problems = []
        for key, value in manifest.items():
            if existing.get(key) != value:
                problems.append(key)
        if "notes_en" in existing:
            problems.append("notes_en (legacy field must be removed)")
        if problems:
            fail("update.json 与 HISTORY.md 不同步（" + ", ".join(problems) + "）；请运行 python build/gen_update_json.py")
        print(f"update.json 与 HISTORY.md {version} 同步（{len(manifest['notes'])} chars）")
        return 0

    UPDATE.write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(f"已生成 update.json：version={version} published={published} notes={len(manifest['notes'])} chars ({UPDATE})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
