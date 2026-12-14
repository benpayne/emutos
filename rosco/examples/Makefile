CC = m68k-atari-mint-gcc
CFLAGS = -m68000 -Os -Wall -fomit-frame-pointer
LDFLAGS = -s

all: hello.ttp

%.ttp: %.c
	$(CC) $(CFLAGS) $(LDFLAGS) $< -o $@

clean:
	rm -f *.ttp
