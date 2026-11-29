#!/bin/sh
set -eu
cd "$(dirname "$0")"
if ! command -v python3 >/dev/null 2>&1; then
    printf 'Python 3.9 or newer is required. See docs/MANUAL_INSTALL.md for installation by hand.\n'
    exit 1
fi
result=0
python3 scripts/manage.py install --with-reshade "$@" || result=$?
printf '\nPress Return to close.\n'
read -r answer || true
exit "$result"
