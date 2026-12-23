TARGET  = payload.bin
SRC     = main.c

PS4SDK ?= $(CURDIR)/sdk

CC      = clang
CFLAGS  = -O2 -Wall -ffreestanding -fno-builtin -fno-stack-protector -fPIC \
          -nostdlibinc \
          -target x86_64-pc-freebsd12-elf \
          -I$(PS4SDK)/include

LDFLAGS = -nostdlib -fuse-ld=lld -Wl,-e,main

all: $(TARGET)

payload.elf: $(SRC)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(SRC)

payload.bin: payload.elf
	llvm-objcopy -O binary $< $@

clean:
	rm -f *.elf *.bin
