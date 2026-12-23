.RECIPEPREFIX = >

payload.elf: main.c
> clang -O2 -Wall -fno-builtin -fPIC -target x86_64-pc-freebsd12-elf -Isdk/include -o payload.elf main.c
