CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Werror -O2 -Iinclude

CORE_SRCS = src/utils.c src/security.c src/ds.c src/calc.c src/storage.c src/pdf.c
APP_SRCS  = $(CORE_SRCS) src/ui.c src/main.c
TEST_SRCS = $(CORE_SRCS) tests/test_ims.c

all: ims.exe test_ims.exe

ims.exe: $(APP_SRCS)
	$(CC) $(CFLAGS) $(APP_SRCS) -o ims.exe

test_ims.exe: $(TEST_SRCS)
	$(CC) $(CFLAGS) $(TEST_SRCS) -o test_ims.exe

test: test_ims.exe
	./test_ims.exe

clean:
	rm -f ims.exe test_ims.exe

