set -eu
aarch64-linux-gnu-as fast.S -o f.o
aarch64-linux-gnu-ld -Ttext=0x7bd400 --defsym=fallback7=0x46676c --defsym=done7=0x465788 --defsym=fallback8=0x4668cc --defsym=done8=0x465d7c --defsym=store7=0x466050 --defsym=store8=0x466334 --defsym=encode7=0x7476ec --defsym=encode8=0x74798c -e plain7 f.o -o f
aarch64-linux-gnu-objcopy -O binary -j .text f fast.bin
aarch64-linux-gnu-nm f | grep ' plain'
