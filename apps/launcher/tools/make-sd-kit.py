#!/usr/bin/env python3
"""Builds the "copy to the SD card" kit: every app of the device catalog in the layout the launcher reads.

    python3 apps/launcher/tools/make-sd-kit.py [--catalog URL|FILE] [--out DIR] [--only id,id]

The launcher keeps installed apps on the card as three files per app (src/main.cpp scanApps/launchApp, doDownload):
    /apps/<id>.bin   the firmware image
    /apps/<id>.sig   Ed25519 signature, 64 raw bytes (checked at EVERY launch against the key built into the launcher)
    /apps/<id>.json  manifest {id,name,desc,version,size,sha256}, written exactly as the launcher's manifestJson() does
There is nothing else to produce by hand: files copied like this are accepted as "installed" and show the right version
in the updater. The kit is made only from the already signed files of the published catalog (no signing key needed): every .bin is
checked against the catalog's size and SHA-256, the signature is copied unchanged. A file that does not match is not packed.
Output: <out>/cardputer-sd-kit-<launcher>-<date>.zip containing apps/ and README-SD-KIT.txt (unzip into the card root).
"""
import argparse, datetime, hashlib, json, os, sys, urllib.request, zipfile
from concurrent.futures import ThreadPoolExecutor

DEFAULT_CATALOG = "https://glintparty.com/cardputer/launcher/catalog.json"
BASE = "https://glintparty.com/cardputer/launcher/apps/"

def fetch(src):
    if os.path.exists(src):
        return open(src, "rb").read()
    req = urllib.request.Request(src, headers={"User-Agent": "cardputer-sd-kit/1"})
    with urllib.request.urlopen(req, timeout=60) as r:
        return r.read()

def manifest(a):   # same field order and escaping as lc::manifestJson (catalog.h); no "cat", "sig" or "url"
    def e(s):
        return "".join("\\" + c if c in '"\\' else (" " if ord(c) < 32 else c) for c in s)
    n, d = a.get("name", {}), a.get("desc", {})
    return ('{"id":"%s","name":{"ru":"%s","en":"%s"},"desc":{"ru":"%s","en":"%s"},"version":"%s","size":%d,"sha256":"%s"}\n'
            % (e(a["id"]), e(n.get("ru", "")), e(n.get("en", "")), e(d.get("ru", "")), e(d.get("en", "")), e(a["version"]), a["size"], e(a["sha256"])))

README = """CARDPUTER: SET OF APPS FOR THE SD CARD / НАБОР ПРИЛОЖЕНИЙ НА SD-КАРТУ
Made {date}. Launcher in the catalog: {lver}. Apps: {n}, {mb:.1f} MB.

RU
1. Выключите карту из Cardputer и вставьте в компьютер (FAT32).
2. Распакуйте этот архив в КОРЕНЬ карты, чтобы получилась папка /apps с файлами <имя>.bin, <имя>.sig, <имя>.json.
   Файлы с теми же именами можно заменить. Другие ваши файлы в /apps не трогайте.
3. Верните карту в Cardputer. На главном экране лаунчера приложения уже в списке. Wi-Fi не нужен.
Подпись проверяется при каждом запуске ключом, который зашит в лаунчер: файлы нельзя править руками, но их можно копировать.
Лаунчер на плату этим набором не ставится (он прошивается веб-установщиком). Позже обновление через "u" увидит,
что приложения уже стоят в нужной версии, и не будет качать их заново.
Не хватает места: набор занимает около {mb:.0f} MB, на карте нужно чуть больше (кластеры FAT 32 KB).

EN
1. Take the card out of the Cardputer and put it into a computer (FAT32).
2. Unzip this archive into the ROOT of the card so that /apps holds <name>.bin, <name>.sig and <name>.json for every app.
   Files with the same names may be replaced. Leave your other files in /apps alone.
3. Put the card back. The apps are already in the launcher list. No Wi-Fi needed.
The signature is checked on every launch with the key built into the launcher: the files cannot be edited by hand, but they can be copied.
This kit does not install the launcher itself (flash it with the web installer). Later the updater ("u") sees the apps are already
current and does not download them again.
Space: the kit is about {mb:.0f} MB; the card needs a little more (FAT clusters are 32 KB).

Apps / Приложения:
{rows}
"""

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--catalog", default=DEFAULT_CATALOG)
    ap.add_argument("--out", default=".")
    ap.add_argument("--only", default="")
    ap.add_argument("--jobs", type=int, default=4)
    a = ap.parse_args()
    cat = json.loads(fetch(a.catalog))
    apps = cat["apps"]
    if a.only:
        want = set(a.only.split(","))
        apps = [x for x in apps if x["id"] in want]
    if not apps:
        sys.exit("no apps")
    for x in apps:
        if len(bytes.fromhex(x["sig"])) != 64:
            sys.exit("%s: bad signature length" % x["id"])

    def get(x):
        data = fetch(x.get("url") or BASE + x["id"] + ".bin")
        if len(data) != x["size"]:
            raise SystemExit("%s: size %d, catalog says %d" % (x["id"], len(data), x["size"]))
        if hashlib.sha256(data).hexdigest() != x["sha256"]:
            raise SystemExit("%s: SHA-256 does not match the catalog" % x["id"])
        return data

    with ThreadPoolExecutor(a.jobs) as ex:
        blobs = list(ex.map(get, apps))
    lver = (cat.get("launcher") or {}).get("version", "?")
    total = sum(x["size"] for x in apps)
    rows = "\n".join("  %-14s %-8s %6d KB  %s / %s" % (x["id"], x["version"], (x["size"] + 1023) // 1024, x["name"].get("ru", ""), x["name"].get("en", "")) for x in apps)
    today = datetime.date.today().isoformat()
    os.makedirs(a.out, exist_ok=True)
    path = os.path.join(a.out, "cardputer-sd-kit-%s-%s.zip" % (lver, today))
    fixed = (2020, 1, 1, 0, 0, 0)
    with zipfile.ZipFile(path, "w", zipfile.ZIP_STORED) as z:   # .bin are already dense; stored = fast unzip, no surprises
        def put(name, data):
            zi = zipfile.ZipInfo(name, fixed); zi.external_attr = 0o644 << 16; z.writestr(zi, data)
        put("README-SD-KIT.txt", README.format(date=today, lver=lver, n=len(apps), mb=total / 1048576, rows=rows))
        for x, b in zip(apps, blobs):
            put("apps/%s.bin" % x["id"], b)
            put("apps/%s.sig" % x["id"], bytes.fromhex(x["sig"]))
            put("apps/%s.json" % x["id"], manifest(x))
    print("%s: %d apps, %.1f MB" % (path, len(apps), total / 1048576))

if __name__ == "__main__":
    main()
