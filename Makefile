# استعمل نفس هذا الملف دون تغيير؛ الإعدادات تأتي من GitHub Actions
CC := $(PS4_PAYLOAD_SDK)/bin/orbis-clang
CFLAGS := -Wall
LIBS := -lSceNet -lSceSsl -lSceHttp
OUT := silent-ps4.elf

all: $(OUT)

$(OUT): main.c certs.h
	$(CC) $(CFLAGS) -o $(OUT) main.c $(LIBS)

clean:
	rm -f $(OUT)
