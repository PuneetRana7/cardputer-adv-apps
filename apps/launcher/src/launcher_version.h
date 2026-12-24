// Version of the launcher itself. tools/build-catalog.sh reads it for the "launcher" entry of catalog.json, and the
// launcher offers an update only when the catalog has a strictly newer one. Bump it for every launcher release.
#pragma once
#define LAUNCHER_VERSION "1.2.2"
