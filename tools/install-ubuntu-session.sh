#!/bin/sh
# Dawna nazwa instalatora: Ubuntu obsługuje teraz wspólny instaluj.sh
exec "$(dirname "$(readlink -f "$0")")/../instaluj.sh" "$@"
