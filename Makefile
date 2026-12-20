# Atarinside Midi Player : programme (.PRG) et accessoire (.ACC)
# Chaine : m68k-atari-mint-gcc (Vincent Riviere) + gemlib
CC      = m68k-atari-mint-gcc
STRIP   = m68k-atari-mint-strip
FLAGS   = m68k-atari-mint-flags
CFLAGS  = -m68000 -Os -fomit-frame-pointer -Wall -Wno-multichar -Wno-pointer-sign
LDLIBS  = -lgem
# le moteur (interruptions) est optimise pour la vitesse
ENGINE  = build/smf.o build/player.o build/irq.o build/mem.o
COMMON  = $(ENGINE) build/synth.o build/playlist.o build/lang.o build/charset.o build/title.o

all: build/AMPLAY.PRG build/AMPLAY.ACC

build:
	mkdir -p build

build/smf.o: src/smf.c src/*.h | build
	$(CC) -m68000 -O2 -fomit-frame-pointer -Wall -c $< -o $@

build/player.o: src/player.c src/*.h | build
	$(CC) -m68000 -O2 -fomit-frame-pointer -Wall -c $< -o $@

build/notes.o: src/notes.c src/*.h | build
	$(CC) -m68000 -O2 -fomit-frame-pointer -Wall -c $< -o $@

build/kara.o: src/kara.c src/*.h | build
	$(CC) -m68000 -O2 -fomit-frame-pointer -Wall -c $< -o $@

build/%.o: src/%.c src/*.h | build
	$(CC) $(CFLAGS) -c $< -o $@

build/main_acc.o: src/main.c src/*.h | build
	$(CC) $(CFLAGS) -DAMP_ACC -c $< -o $@

build/irq.o: src/irq.S | build
	$(CC) -m68000 -c $< -o $@

build/AMPLAY.PRG: build/main.o build/notes.o build/kara.o build/kfont.o $(COMMON)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)
	$(STRIP) $@
	$(FLAGS) --mfastload --mfastram --mfastalloc $@

build/AMPLAY.ACC: build/main_acc.o build/notes.o build/kara.o build/kfont.o $(COMMON)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)
	$(STRIP) $@
	$(FLAGS) --mfastload --mfastram --mfastalloc $@

clean:
	rm -rf build
