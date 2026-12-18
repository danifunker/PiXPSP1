#!/bin/bash
# shot.sh NAME: the screen as shots/NAME.png
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
. "$(dirname "$0")/env.sh"
mon "screendump $SHOTS/$1.ppm" 0.6; sleep 0.4
pnmtopng $SHOTS/$1.ppm > $SHOTS/$1.png 2>/dev/null && rm -f $SHOTS/$1.ppm && echo $SHOTS/$1.png
