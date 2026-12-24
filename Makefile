CC := $(PS4_PAYLOAD_SDK)/bin/orbis-clang
CFLAGS := -Wall -O2
LIBS := -lSceNet -lSceSysmodule -lkernel
OUT := silent-ps4.elf

all: $(OUT)

$(OUT): main.c
	$(CC) $(CFLAGS) -o $(OUT) main.c $(LIBS)

clean:
	rm -f $(OUT)
