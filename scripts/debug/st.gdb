info registers VBAR_EL1
set $b = $VBAR_EL1 - 0xfffff80000871000
set $h = (unsigned long *)(0xfffff800008c1d50 + $b)
set $e = (unsigned long *)$h[0]
set $n = 0
while $e != $h && $n < 40
  printf "MOD %lx %lx ", $e[6], $e[8] & 0xffffffff
  x/hs $e[12]
  set $e = (unsigned long *)$e[0]
  set $n = $n + 1
end
x/5gx 0xfffff800008c10c0 + $b
x/48gx *(unsigned long *)(0xfffff800008c10c0 + $b + 0x18)
