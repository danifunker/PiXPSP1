#!/bin/bash
# keys.sh KEY...: QEMU sendkey for each argument
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
. "$(dirname "$0")/env.sh"
for k in "$@"; do mon "sendkey $k"; sleep 0.3; done
