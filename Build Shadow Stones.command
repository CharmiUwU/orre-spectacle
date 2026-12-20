#!/bin/bash
cd "$(dirname "$0")" || exit 1
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
echo "ORRE    /    SHADOW STONES"
if ! command -v node >/dev/null || ! command -v git >/dev/null; then
  echo "Install Node.js 22.12 or newer and Git, then try again. See README.md."
  exit 1
fi
exec node build.cjs
