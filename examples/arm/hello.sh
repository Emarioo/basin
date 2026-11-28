#!/usr/bin/env bash


SCRIPT_DIR=$( cd -- "$( dirname -- "${BASH_SOURCE[0]}" )" &> /dev/null && pwd )


set -e

make -f $SCRIPT_DIR/../../Makefile || return 1

basin --march arm $SCRIPT_DIR/dev.bsn -o $SCRIPT_DIR/dev.o

arm-linux-gnueabihf-gcc $SCRIPT_DIR/dev.o -o dev_arm.elf

set +e

qemu-arm -L /usr/arm-linux-gnueabihf dev_arm.elf

# qemu-arm -g 1550 -L /usr/arm-linux-gnueabihf dev_arm.elf &

# gdb-multiarch dev_arm.elf -ex "target remote :1550"
