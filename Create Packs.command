#!/bin/zsh
set -eu
cd "$(dirname "$0")"
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
if ! command -v python3 >/dev/null || ! python3 -I -B -c 'import sys;sys.exit(sys.version_info<(3,11))'; then
    echo "Install Python 3.11 or later. See README.md."
    exit 1
fi
exec python3 -I -B stock.py "$@"
