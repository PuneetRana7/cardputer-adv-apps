#!/usr/bin/env python3
"""Copy WAV recordings from the Cardputer dictaphone to a local folder.

Two sources:
  --card /Volumes/SDCARD     read the microSD card mounted on this computer (looks in <card>/rec)
  --wifi [http://192.168.4.1]  device in "send" mode (key w): join its Wi-Fi first, then run this

Files that already exist locally with the same size are skipped. Nothing is deleted anywhere.
Standard library only.
"""
import argparse
import os
import shutil
import sys
import urllib.parse
import urllib.request


def from_card(card, dest):
    src = os.path.join(card, "rec")
    if not os.path.isdir(src):
        sys.exit(f"no 'rec' folder in {card}")
    n = 0
    for name in sorted(os.listdir(src)):
        if not name.lower().endswith(".wav"):
            continue
        s, d = os.path.join(src, name), os.path.join(dest, name)
        if os.path.exists(d) and os.path.getsize(d) == os.path.getsize(s):
            continue
        shutil.copy2(s, d)
        print("copied", name)
        n += 1
    return n


def from_wifi(base, dest):
    base = base.rstrip("/")
    with urllib.request.urlopen(base + "/files", timeout=10) as r:
        lines = r.read().decode().splitlines()
    n = 0
    for line in lines:
        if not line.strip():
            continue
        name, size = line.rsplit(" ", 1)
        d = os.path.join(dest, name)
        if os.path.exists(d) and os.path.getsize(d) == int(size):
            continue
        url = base + "/f?n=" + urllib.parse.quote(name)
        tmp = d + ".part"
        with urllib.request.urlopen(url, timeout=30) as r, open(tmp, "wb") as f:
            shutil.copyfileobj(r, f)
        if os.path.getsize(tmp) != int(size):
            os.remove(tmp)
            print("size mismatch, skipped", name, file=sys.stderr)
            continue
        os.replace(tmp, d)
        print("downloaded", name)
        n += 1
    return n


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--card", help="mount point of the microSD card")
    g.add_argument("--wifi", nargs="?", const="http://192.168.4.1", help="device URL (default http://192.168.4.1)")
    ap.add_argument("--dest", default="recordings", help="local folder (default ./recordings)")
    a = ap.parse_args()
    os.makedirs(a.dest, exist_ok=True)
    n = from_card(a.card, a.dest) if a.card else from_wifi(a.wifi, a.dest)
    print(f"{n} new file(s) in {a.dest}")


if __name__ == "__main__":
    main()
