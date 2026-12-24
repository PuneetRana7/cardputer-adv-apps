# site

The catalog and web installer behind https://glintparty.com/cardputer/. Plain HTML, CSS and JS, no framework.

- `index.html`, `app.js`, `style.css`: the catalog page. It reads `catalog.json` (generated) and `taxonomy.json`.
- `apps.tsv`: the list of apps, names and descriptions in Russian, English and Spanish, categories, tags.
- `screens/`: one picture per app. `deadhand/`: a hand-made page.
- `build.sh [app ...]`: builds firmware with PlatformIO and writes everything into `dist/`.
- `split-manifests.py`: installer manifests in 4 parts that skip the settings area of the flash. Publish the `firmware/<id>-*.bin` parts together with `manifest/`.
- `gen-pages.py`: a page per app.

The browser versions go to `dist/play`: `OUT=site/dist web/build.sh all`. Run it before `site/build.sh` so the Play buttons appear.

## Your own address

`BASE=https://example.com/cardputer/ SITE="Example" site/build.sh` changes the app pages. These places still name glintparty.com and need an edit by hand:

- `index.html` and `deadhand/index.html`: canonical link and preview tags
- both pages and `gen-pages.py`: `/header/header.js` and `/footer/footer.js`, the shared header of the site. Not included here, the pages work without them
- the launcher, which reads its catalog from a fixed address: `CATALOG_URL` in `apps/launcher/src/main.cpp`, the defaults in `catalog.h` and `selfupdate.h`, and `tools/build-catalog.sh`

The installer button is [ESP Web Tools](https://github.com/esphome/esp-web-tools) 10.4.0 (Apache-2.0), loaded from unpkg.com. To host it yourself, copy the whole `dist/web` folder of the npm package next to the page and keep its LICENSE.
