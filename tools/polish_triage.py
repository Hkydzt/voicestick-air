#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""离线审核辅助：读取转写 CSV/JSONL，标注问题类型与候选处理档位。

这是人工审核工具，不会自动把候选档位应用到固件或客户端。
"""
from __future__ import annotations

import argparse
import csv
import json
import re
import sys
from pathlib import Path

FILLER_RE = re.compile(r"(?:嗯+|呃+|额+|啊+|唔+|诶+|那个|就是说|然后呢|这个这个)")
SELF_CORRECT_RE = re.compile(r"(?:不是.{0,10}是|我是说|我说的是|不对[，,。]?|重来|更正为|说错了|收回)")
REPEAT_RE = re.compile(r"([\u4e00-\u9fff]{1,3})\1+")
SENTENCE_RE = re.compile(r"[。！？!?]+")

TAG_ORDER = ["FILLER", "REPEAT", "SELF_CORRECT", "PUNCT", "GRAMMAR", "ASR_ERROR", "STRUCTURE", "STYLE"]
LIGHT_TAGS = {"FILLER", "REPEAT", "SELF_CORRECT", "PUNCT"}
DEEP_TAGS = {"STRUCTURE", "STYLE"}
STANDARD_TAGS = {"GRAMMAR", "ASR_ERROR"}


def analyze(text: str) -> dict:
    text = text.strip()
    chars = len(text)
    sentences = len(SENTENCE_RE.findall(text))
    terminal_ok = bool(text) and text[-1] in "。！？!?…"
    clauses = 1 + len(re.findall(r"[，,；;：:]", text)) if text else 0
    fillers = len(FILLER_RE.findall(text))
    repeat = bool(REPEAT_RE.search(text))
    self_correct = bool(SELF_CORRECT_RE.search(text))
    tags = []
    if fillers:
        tags.append("FILLER")
    if repeat:
        tags.append("REPEAT")
    if self_correct:
        tags.append("SELF_CORRECT")
    if text and not terminal_ok:
        tags.append("PUNCT")
    if tags:
        if set(tags) <= LIGHT_TAGS:
            level = "light"
        elif set(tags) & STANDARD_TAGS:
            level = "standard"
        elif set(tags) & DEEP_TAGS:
            level = "deep"
        else:
            level = "light"
    else:
        level = "none"
    return {
        "chars": chars,
        "sentences": sentences,
        "clauses": clauses,
        "fillers": fillers,
        "repeats": 1 if repeat else 0,
        "self_corrections": 1 if self_correct else 0,
        "issue_tags": ";".join(tags),
        "candidate_level": level,
        "review_note": " ".join(tags),
        "clean_preview": clean_preview(text),
    }


def clean_preview(text: str) -> str:
    """L1 mechanical cleanup only: remove filler words and adjacent repeats."""
    s = FILLER_RE.sub("", text)
    # collapse adjacent repeated syllable/word fragments (e.g. 我我我)
    prev = None
    while prev != s:
        prev = s
        s = REPEAT_RE.sub(r"\1", s)
    s = re.sub(r"\s+", " ", s).strip()
    s = re.sub(r"^[，,、；;：:。\s]+", "", s)
    return s


def read_rows(path: Path):
    suffix = path.suffix.lower()
    if suffix == ".jsonl":
        with path.open("r", encoding="utf-8-sig") as f:
            return [json.loads(line) for line in f if line.strip()]
    if suffix == ".json":
        with path.open("r", encoding="utf-8-sig") as f:
            data = json.load(f)
        return data.get("data", data) if isinstance(data, dict) else data
    delimiter = "\t" if suffix == ".tsv" else ","
    with path.open("r", encoding="utf-8-sig", newline="") as f:
        return list(csv.DictReader(f, delimiter=delimiter))


def write_rows(path: Path, rows):
    if path.suffix.lower() == ".jsonl":
        with path.open("w", encoding="utf-8") as f:
            for row in rows:
                f.write(json.dumps(row, ensure_ascii=False) + "\n")
    else:
        delimiter = "\t" if path.suffix.lower() == ".tsv" else ","
        with path.open("w", encoding="utf-8-sig", newline="") as f:
            w = csv.DictWriter(f, fieldnames=list(rows[0].keys()) if rows else [], delimiter=delimiter)
            w.writeheader()
            w.writerows(rows)


def self_test():
    cases = [
        ("嗯，好的。", "light"),
        ("我我我觉得这个这个方案可以。", "light"),
        ("这个方案我觉得还行。", "none"),
        ("我们下周三下午三点开会，然后讨论预算和排期。", "none"),
        ("不是，我是说我们周四开会。", "light"),
        ("请把这个文件发给我。", "none"),
    ]
    for text, expect in cases:
        got = analyze(text)["candidate_level"]
        assert got == expect, (text, got, expect)
    print("self-test ok")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("input", nargs="?", help="input CSV/JSONL")
    ap.add_argument("--text-column", default="text")
    ap.add_argument("--id-column", default=None)
    ap.add_argument("--out", help="output CSV/JSONL")
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args()
    if args.self_test:
        self_test()
        return
    if not args.input:
        ap.error("input is required unless --self-test")
    src = Path(args.input)
    rows = read_rows(src)
    out_rows = []
    summary = {}
    for i, row in enumerate(rows):
        text = str(row.get(args.text_column, ""))
        result = analyze(text)
        out = dict(row)
        if args.id_column and args.id_column not in out:
            out["id"] = row.get(args.id_column, "")
        out.update(result)
        out_rows.append(out)
        summary[result["candidate_level"]] = summary.get(result["candidate_level"], 0) + 1
    if args.out:
        write_rows(Path(args.out), out_rows)
    else:
        for row in out_rows:
            print(json.dumps(row, ensure_ascii=False))
    print("rows=%d summary=%s" % (len(out_rows), json.dumps(summary, ensure_ascii=False)), file=sys.stderr)


if __name__ == "__main__":
    main()
