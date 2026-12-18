set $d = 0x6bee2000
set $b = (unsigned long *)(0xfffff800008c10c0 + $d)
printf "BUGCHECK %lx %lx %lx %lx %lx\n", $b[0], $b[1], $b[2], $b[3], $b[4]
set $h = (unsigned long *)(0xfffff800008c1d70 + $d)
set $e = (unsigned long *)$h[0]
set $n = 0
while $e != $h && $n < 140
  printf "MOD %lx %lx ", $e[6], $e[8] & 0xffffffff
  x/hs $e[12]
  set $e = (unsigned long *)$e[0]
  set $n = $n + 1
end
info registers pc sp x29 x30
x/1100gx $sp
