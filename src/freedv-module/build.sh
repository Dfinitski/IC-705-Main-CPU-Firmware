#!/bin/bash
# Build host harness (ho/) and ARM Thumb objects (ot/) + link FDVRX at two bases.
set -e
cd /home/claude/fdv/arm
D="$(cat modedefs)"
H="$(cat hflags) $D"
F="$(cat cflags_t)"
mkdir -p ho ot
for f in $(cat srclist) ; do
  gcc $H -c c2/$f.c -o ho/$f.o
  clang $F -c c2/$f.c -o ot/$f.o
done
gcc $H -c stubs.c -o ho/stubs.o
gcc $H -c fdvrx.c -o ho/fdvrx.o
gcc $H -DFDV_ARENA=${HOST_ARENA:-262144} -fno-builtin -c fdvlibc.c -o ho/fdvlibc.o
gcc -O2 -w -c hosttest.c -o ho/hosttest.o
gcc -Wl,--gc-sections ho/*.o -o fdvtest
clang $F -c stubs.c -o ot/stubs.o
clang $F -fno-vectorize -fno-slp-vectorize -c fdvrx.c -o ot/fdvrx.o   # interrupt handlers live here: no NEON
clang $F -fno-builtin -c fdvlibc.c -o ot/fdvlibc.o
clang --target=armv7a-none-eabi -c entry.S -o ot/entry.o
for b in 0x20700000 0x20710000; do
  ld.lld -T link.ld --defsym=BASE=$b --gc-sections ot/*.o -o fdv_$b.elf
  llvm-objcopy -O binary --only-section=.head --only-section='.e*' --only-section=.text --only-section=.rodata --only-section=.data fdv_$b.elf fdv_$b.bin
done
llvm-readelf -S fdv_0x20700000.elf | grep -E ' \.(text|rodata|data|bss|v_)'
ls -l fdv_0x20700000.bin
# --- safety checks on the ARM image ---
E=fdv_0x20700000.elf
# 1. nothing called from interrupt context may touch VFP/NEON registers
if llvm-objdump -d --triple=thumbv7a $E --disassemble-symbols=fdv_input,fdv_pull6,fdv_tx_mod_block,fdv_tx_source,fdv_unload,fifo_push,memcpy 2>/dev/null | grep -E '^\s*[0-9a-f]+:' | grep -E '\sv[a-z0-9.]+\s' ; then echo "ERROR: FP/NEON in interrupt-context code"; exit 1; fi
# 2. no runtime function may call itself (the sqrt()->sqrt() trap)
if llvm-objdump -dr ot/fdvlibc.o | awk '/^[0-9a-f]+ <[^>]+>:/{name=$2; gsub(/[<>:]/,"",name); next} /R_ARM_(THM_CALL|THM_JUMP24|CALL|JUMP24)/{ if ($NF==name) {print "SELF-CALL in", name; bad=1}} END{exit !bad}'; then echo "ERROR: self-calling runtime function"; exit 1; fi
llvm-nm $E | grep -E ' __heap0$| __image_end$'
# 3. the interrupt handlers may call nothing but fifo_push and the firmware
if llvm-objdump -d --triple=thumbv7a $E --disassemble-symbols=fdv_input,fdv_pull6,fdv_tx_mod_block,fifo_push | grep -E '\sbl\s|\sb\.w\s' | grep -v '<fifo_push>' ; then echo "ERROR: interrupt handler calls into the module"; exit 1; fi
echo "image checks passed"
