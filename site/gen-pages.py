#!/usr/bin/env python3
"""Generates <dir>/<id>/index.html for every app of <dir>/catalog.json. Apps without a screenshot get a page without a picture.
Usage: gen-pages.py [--dir dist] [--base https://glintparty.com/cardputer/] [--site "Glint Party"]
--base is the public address of the catalog: canonical links, previews and absolute paths follow it.
apps with their own hand-made page (deadhand) are left alone."""
import argparse, glob, html, json, os
from urllib.parse import urlparse
HERE = os.path.dirname(os.path.abspath(__file__))
ap = argparse.ArgumentParser()
ap.add_argument('--dir', default=f'{HERE}/dist')
ap.add_argument('--base', default='https://glintparty.com/cardputer/')
ap.add_argument('--site', default='Glint Party')
o = ap.parse_args()
C, BASE, SITE = o.dir, o.base.rstrip('/') + '/', o.site
ROOT = urlparse(BASE).path
SKIP = {'deadhand'}
e = lambda s: html.escape(str(s if s is not None else ''), quote=True)
cat = json.load(open(f'{C}/catalog.json')); tax = json.load(open(f'{HERE}/taxonomy.json'))
cats = {c['id']: c['en'] for c in tax['categories']}
tags = {k: v['en'] for k, v in tax['tags'].items()}
byc = {}
for a in cat:
    if a['id'] not in SKIP and a.get('category'): byc.setdefault(a['category'], []).append(a)

def page(a):
    i = a['id']; n = a.get('name_en') or a['name']; d = a.get('description_en') or a['description']
    cid = a.get('category'); cn = cats.get(cid, '')
    others = [x for x in byc.get(cid, []) if x['id'] != i]
    if others:  # next neighbours in catalog order, wrapping, max 6
        idx = [x['id'] for x in byc[cid]].index(i)
        order = byc[cid][idx+1:] + byc[cid][:idx]
        others = order[:6]
    url = f'{BASE}{i}/'
    t = f'{n} - Cardputer app | {SITE}'
    og = f'{BASE}{a["screen"]}' if a.get('screen') else f'{BASE}og.png'
    play = f'<a class="btn btn-play" href="{ROOT}{e(a["play"])}">Play in browser</a>' if a.get('play') else ''
    tg = ''.join(f'<a class="tg" href="{ROOT}?tag={e(x)}">{e(tags.get(x, x))}</a>' for x in a.get('tags', []))
    shot = f'<div class="shot"><img src="{ROOT}{e(a["screen"])}" alt="{e(n)} screen on Cardputer ADV"></div>' if a.get('screen') else ''
    img = lambda x: f'<img src="{ROOT}{e(x["screen"])}" alt="{e(x.get("name_en") or x["name"])}" loading="lazy">' if x.get('screen') else ''
    kit = ''
    if i == 'launcher':
        z = sorted(glob.glob(f'{C}/launcher/cardputer-sd-kit-*.zip'))
        if z: kit = f'<a class="btn btn-play" href="{ROOT}launcher/{e(os.path.basename(z[-1]))}" download>Download the app set for the SD card</a>'
    size = round((a.get('size') or 0)/1024)
    more = ''
    if others:
        cards = ''.join(f'<a class="mini" href="{ROOT}{e(x["id"])}/">{img(x)}<b>{e(x.get("name_en") or x["name"])}</b></a>' for x in others)
        more = f'<section class="more"><h2>More in {e(cn)}</h2><div class="grid">{cards}</div><a class="all" href="{ROOT}?cat={e(cid)}">All in {e(cn)} ({len(byc[cid])}) &rarr;</a></section>'
    return f'''<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>{e(t)}</title>
<meta name="description" content="{e(d)}">
<link rel="canonical" href="{url}">
<meta property="og:type" content="website"><meta property="og:url" content="{url}">
<meta property="og:title" content="{e(t)}"><meta property="og:description" content="{e(d)}">
<meta property="og:image" content="{e(og)}"><meta name="twitter:card" content="summary_large_image">
<link rel="stylesheet" href="{ROOT}style.css">
<script type="module" src="https://unpkg.com/esp-web-tools@10.4.0/dist/web/install-button.js?module"></script>
</head><body>
<div class="w">
<nav class="crumbs" aria-label="Breadcrumb"><a href="/">{e(SITE)}</a><span>/</span><a href="{ROOT}">Cardputer firmware</a>{f'<span>/</span><a href="{ROOT}?cat={e(cid)}">{e(cn)}</a>' if cn else ''}<span>/</span>{e(n)}</nav>
<main class="app">
{shot}
<div>
<h1>{e(n)}</h1>
{f'<a class="catlink" href="{ROOT}?cat={e(cid)}">{e(cn)}</a>' if cn else ''}
<p class="desc">{e(d)}</p>
{f'<div class="tags">{tg}</div>' if tg else ''}
<div class="meta"><span>{e(a["version"])}</span><span>{e(a["date"])}</span><span>{size} KB</span></div>
<div class="actions">
<esp-web-install-button manifest="{ROOT}{e(a["manifest"])}"><button slot="activate" class="btn">Install</button>
<div slot="unsupported" class="warn">Open in Chrome on a computer to flash.</div><div slot="not-allowed" class="warn">Open in Chrome on a computer to flash.</div></esp-web-install-button>
{play}{kit}
</div>
<div class="note" style="margin-top:20px">Flashing a single app replaces the launcher. To get all apps back, install the launcher again.</div>
<a class="back" href="{ROOT}#{e(i)}">&larr; Back to all Cardputer apps</a>
</div>
</main>
{more}
</div>
<script src="/header/header.js" defer></script>
<script src="/footer/footer.js" defer></script>
</body></html>
'''

n = 0
for a in cat:
    if a['id'] in SKIP: continue
    os.makedirs(f'{C}/{a["id"]}', exist_ok=True)
    open(f'{C}/{a["id"]}/index.html', 'w').write(page(a)); n += 1
print('pages', n)
