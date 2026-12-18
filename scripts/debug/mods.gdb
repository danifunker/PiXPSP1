# the loaded modules: base, size, name (PsLoadedModuleList of the UP kernel's map)
set $h = (unsigned long *)0xfffff800008c1d50
set $e = (unsigned long *)$h[0]
set $n = 0
while $e != $h && $n < 40
  printf "%lx %lx ", $e[6], $e[8] & 0xffffffff
  x/hs $e[12]
  set $e = (unsigned long *)$e[0]
  set $n = $n + 1
end
x/12i $pc
