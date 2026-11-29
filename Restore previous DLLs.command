#!/bin/sh
set -eu
cd "$(dirname "$0")"
result=0
python3 scripts/manage.py restore "$@" || result=$?
printf '\nPress Return to close.\n'
read -r answer || true
exit "$result"
