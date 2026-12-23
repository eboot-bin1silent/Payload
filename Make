# اسم الملف الناتج النهائي (يجب أن يطابق خطوة upload-artifact في workflow)
TARGET = payload.bin
SRC    = main.c

# مسار الـ SDK (يُضبط من workflow عبر env)
PS4SDK ?= $(CURDIR)/sdk

CC     = clang
CFLAGS = -O2 -Wall -fno-builtin -fPIC \
         -target x86_64-pc-freebsd12-elf \
         -I$(PS4SDK)/include

all: $(TARGET)

payload.elf: $(SRC)
	$(CC) $(CFLAGS) -o $@ $(SRC)

payload.bin: payload.elf
	llvm-objcopy -O binary $< $@

clean:
	rm -f *.elf *.bin
