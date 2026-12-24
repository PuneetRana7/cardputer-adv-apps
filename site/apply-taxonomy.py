#!/usr/bin/env python3
"""Refresh category/tags in catalog.json from apps.tsv (the last two columns) without rebuilding firmware (build.sh does the same on a rebuild).
Usage: apply-taxonomy.py [DIR]   (DIR holds catalog.json, default dist/). Fails on unknown category/tag ids (checked against taxonomy.json)."""
import sys, json, os
src = os.path.dirname(os.path.abspath(__file__)); here = sys.argv[1] if len(sys.argv) > 1 else f"{src}/dist"
tax = json.load(open(f"{src}/taxonomy.json"))
cats = {c["id"] for c in tax["categories"]}; tags = set(tax["tags"])
meta = {}
for l in open(f"{src}/apps.tsv", encoding="utf-8"):
    if not l.strip() or l.startswith("#"): continue
    f = l.rstrip("\n").split("\t")
    meta[f[0]] = (f[8] if len(f) > 8 else "", [t for t in (f[9] if len(f) > 9 else "").split(",") if t])
cat = json.load(open(f"{here}/catalog.json"))
for a in cat:
    c, t = meta.get(a["id"], ("", []))
    assert not c or c in cats, (a["id"], c)
    assert all(x in tags for x in t), (a["id"], t)
    a["category"] = c or None; a["tags"] = t
with open(f"{here}/catalog.json", "w") as f:
    json.dump(cat, f, ensure_ascii=False, indent=2); f.write("\n")
for a in cat: print(a["id"], a["category"], ",".join(a["tags"]))
