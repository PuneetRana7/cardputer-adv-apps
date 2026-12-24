#!/usr/bin/env bash
# Claude Code hook -> pager. Usage in settings.json: "command": "/path/to/claude-hook.sh <priority> <title>"
# Reads the hook JSON from stdin and uses its "message" (Notification) as the body. Always exits 0 so it never blocks Claude.
here="$(cd "$(dirname "$0")" && pwd)"
prio="${1:-normal}"; title="${2:-Claude}"
body="$(python3 -c 'import sys,json
try: print(json.load(sys.stdin).get("message",""))
except Exception: pass' 2>/dev/null)"
"$here/pager-send" --from claude --priority "$prio" --title "$title" --body "$body" --quiet >/dev/null 2>&1 || true
exit 0
