#!/bin/bash
# type.sh TEXT: type TEXT (US layout)
. "$(dirname "$0")/env.sh"
s="$1"; k=()
for ((i=0; i<${#s}; i++)); do c="${s:$i:1}"; case "$c" in
  [a-z0-9]) k+=("$c") ;; [A-Z]) k+=("shift-$(echo $c | tr A-Z a-z)") ;; ' ') k+=(spc) ;; '\') k+=(backslash) ;; ':') k+=(shift-semicolon) ;;
  '[') k+=(bracket_left) ;; ']') k+=(bracket_right) ;; ';') k+=(semicolon) ;; '<') k+=(shift-comma) ;; '!') k+=(shift-1) ;; '?') k+=(shift-slash) ;; '@') k+=(shift-2) ;; '#') k+=(shift-3) ;; '$') k+=(shift-4) ;; '^') k+=(shift-6) ;;
  '.') k+=(dot) ;; ',') k+=(comma) ;; '-') k+=(minus) ;; '_') k+=(shift-minus) ;; '/') k+=(slash) ;; '+') k+=(shift-equal) ;; '>') k+=(shift-dot) ;; '%') k+=(shift-5) ;; '&') k+=(shift-7) ;; '=') k+=(equal) ;; '|') k+=(shift-backslash) ;; '"') k+=(shift-apostrophe) ;; '*') k+=(shift-8) ;; '(') k+=(shift-9) ;; ')') k+=(shift-0) ;; "'") k+=(apostrophe) ;; *) echo "no key for $c" >&2 ;; esac; done
bash $VMD/keys.sh "${k[@]}"
