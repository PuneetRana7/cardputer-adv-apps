#!/usr/bin/env python3
"""Writes installer manifests that skip NVS. Usage: split-manifests.py HERE id [id ...]
The merged firmware/<id>.bin has 0xFF over NVS (0x9000..0xE000): flashing it at offset 0 wipes NVS (signer key, app settings).
So manifest/<id>.json lists 4 parts: boot 0x0, table 0x8000, otadata 0xe000, app 0x10000. The full image stays for size/sha256 in the catalog.
Refuses if the partition table in the image has NVS anywhere but inside the gap 0x9000..0xE000, or if a part would cover NVS."""
import sys, json, struct
here, ids = sys.argv[1], sys.argv[2:]
for id in ids:
    mp = f"{here}/manifest/{id}.json"
    old = json.load(open(mp)); d = open(f"{here}/firmware/{id}.bin", "rb").read()
    nvs = None
    for i in range(0x8000, 0x8c00, 32):
        e = d[i:i+32]
        if e[:2] != b"\xaa\x50": break
        if e[12:16] == b"nvs\0": nvs = struct.unpack("<II", e[4:12])
    assert nvs and nvs[0] >= 0x9000 and nvs[0] + nvs[1] <= 0xe000, (id, nvs)
    out = []
    for n, a, b in [("boot", 0x0, 0x8000), ("table", 0x8000, 0x9000), ("otadata", 0xe000, 0x10000), ("app", 0x10000, len(d))]:
        assert b <= nvs[0] or a >= nvs[0] + nvs[1], (id, n)
        open(f"{here}/firmware/{id}-{n}.bin", "wb").write(d[a:b]); out.append({"path": f"../firmware/{id}-{n}.bin", "offset": a})
    json.dump({"name": old["name"], "version": old["version"], "new_install_prompt_erase": False,
               "builds": [{"chipFamily": "ESP32-S3", "parts": out}]}, open(mp, "w"), indent=2)
    open(mp, "a").write("\n")
