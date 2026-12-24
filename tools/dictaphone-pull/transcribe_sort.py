#!/usr/bin/env python3
"""Example: transcribe dictaphone WAVs with whisper.cpp and sort them into task / idea / trash.

For every *.wav in the input folder:
  1. run whisper.cpp (whisper-cli) on it, producing <name>.txt
  2. classify the text by simple keyword rules (rules.example.json; first match wins: task, then idea)
  3. copy the WAV and the text into <out>/<task|idea|trash>/ and append a row to <out>/index.csv

It is an example, not a product: edit the rules to fit how you talk. Standard library only.
"""
import argparse
import csv
import json
import os
import shutil
import subprocess
import sys


def classify(text, rules):
    t = " ".join(text.lower().split())
    for p in rules.get("ignore_patterns", []):
        t = t.replace(p.lower(), " ")
    t = " ".join(t.split())
    if len(t.split()) < rules.get("min_words", 3):
        return "trash"
    for label in ("task", "idea"):
        if any(k.lower() in t for k in rules.get(label, [])):
            return label
    return "trash"


def transcribe(wav, model, binary, lang):
    base = os.path.splitext(wav)[0]
    cmd = [binary, "-m", model, "-f", wav, "-l", lang, "-nt", "-otxt", "-of", base]
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    with open(base + ".txt", encoding="utf-8") as f:
        return f.read().strip()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("input", help="folder with WAV files (e.g. recordings/)")
    ap.add_argument("--out", default="sorted", help="output folder (default ./sorted)")
    ap.add_argument("--model", required=True, help="whisper.cpp model, e.g. models/ggml-base.en.bin")
    ap.add_argument("--whisper", default="whisper-cli", help="whisper.cpp binary (default whisper-cli)")
    ap.add_argument("--lang", default="auto", help="language code or auto")
    ap.add_argument("--rules", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "rules.example.json"))
    a = ap.parse_args()
    with open(a.rules, encoding="utf-8") as f:
        rules = json.load(f)
    os.makedirs(a.out, exist_ok=True)
    idx = os.path.join(a.out, "index.csv")
    new = not os.path.exists(idx)
    with open(idx, "a", newline="", encoding="utf-8") as fi:
        w = csv.writer(fi)
        if new:
            w.writerow(["file", "label", "text"])
        for name in sorted(os.listdir(a.input)):
            if not name.lower().endswith(".wav"):
                continue
            wav = os.path.join(a.input, name)
            try:
                text = transcribe(wav, a.model, a.whisper, a.lang)
            except (OSError, subprocess.CalledProcessError) as e:
                print(f"{name}: transcription failed ({e})", file=sys.stderr)
                continue
            label = classify(text, rules)
            d = os.path.join(a.out, label)
            os.makedirs(d, exist_ok=True)
            shutil.copy2(wav, d)
            with open(os.path.join(d, os.path.splitext(name)[0] + ".txt"), "w", encoding="utf-8") as f:
                f.write(text + "\n")
            w.writerow([name, label, text.replace("\n", " ")])
            print(f"{name}: {label}")


if __name__ == "__main__":
    main()
