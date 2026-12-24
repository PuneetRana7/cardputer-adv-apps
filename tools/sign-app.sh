#!/bin/sh
# Signs an app for the launcher. The implementation lives next to the launcher sources: see apps/launcher/tools/sign-app.sh
exec "$(cd "$(dirname "$0")/.." && pwd)/apps/launcher/tools/sign-app.sh" "$@"
