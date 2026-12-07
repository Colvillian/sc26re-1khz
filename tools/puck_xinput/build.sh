#!/bin/sh
# builds blob.bin and runs the emulator test
set -e
cd "$(dirname "$0")"
B=/home/claude/fw/sc26re/sdk/zephyr-sdk-1.0.1/gnu/arm-zephyr-eabi/bin/arm-zephyr-eabi
CC=$(cat cc_base.txt)
eval "$CC -I. -c xi_puck.c -o xi_puck.o"
eval "$CC -c libmini.c -o libmini.o"
$B-gcc -mcpu=cortex-m4 -mthumb -c xi_tramp.S -o xi_tramp.o
$B-ld -T blob.ld -o blob.elf xi_puck.o xi_tramp.o libmini.o --gc-sections -e xi_boot_init
$B-objcopy -O binary -j .text blob.elf blob.bin
$B-size -A blob.elf | sed -n 3,4p
cd test
eval "$CC -O1 -c harness.c -o harness.o"
eval "$CC -c mini.c -o mini.o"
$B-gcc -mcpu=cortex-m4 -mthumb -c tramp.S -o tramp.o
$B-ld -T link.ld -o harness.elf tramp.o harness.o mini.o
timeout 30 /home/claude/fw/sc26re/sdk/zephyr-sdk-1.0.1/hosttools/sysroots/x86_64-pokysdk-linux/usr/bin/qemu-system-arm -M mps2-an386 -nographic -semihosting -kernel harness.elf 2>&1 | tail -20
