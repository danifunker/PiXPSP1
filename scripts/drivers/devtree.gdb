# the device tree at the stop: level, state, flags, problem, instance path, service (DEVICE_NODE of the 64-bit XP kernel)
set $n = *(unsigned long **)(0xfffff800008bf7c8 + $b)
set $lvl = 0
set $cnt = 0
while $n != 0 && $cnt < 200
  set $cnt = $cnt + 1
  printf "NODE L%d state %x flags %x problem %x status %x ", $lvl, *(unsigned int *)((char *)$n + 0x30), *(unsigned int *)((char *)$n + 0x98), *(unsigned int *)((char *)$n + 0xa0), *(unsigned int *)((char *)$n + 0x8c)
  if $n[0x19] != 0
    x/hs $n[0x19]
  else
    printf "(no path)\n"
  end
  if $n[0x1b] != 0
    x/hs $n[0x1b]
  end
  if $n[1] != 0
    set $n = (unsigned long *)$n[1]
    set $lvl = $lvl + 1
  else
    while $n != 0 && $n[0] == 0
      set $n = (unsigned long *)$n[2]
      set $lvl = $lvl - 1
    end
    if $n != 0
      set $n = (unsigned long *)$n[0]
    end
  end
end
