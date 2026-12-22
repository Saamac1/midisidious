# midisidious – MIDI-kappaleet chiptune-äänillä (C99, vain libm)
#
#   make                 kirjasto build/libmidisidious.a ja työkalu build/mdswav
#   make test            yksikkötestit (C ja Python)
#   make kuuntele        kappale WAV-tiedostoksi ja soitto (KAPPALE=merimies)
#   make renderoi MIDI=polku.mid [ULOS=ulos.mp3]   mikä tahansa MIDI WAV/MP3-tiedostoksi
#   make modaali         modaalisynteesin ääninäytteet (kokeilu) WAV-tiedostoiksi
#   make clean
#
# Kappaleet: songs/*.mid (+ KAPPALE.mid.himmeli.cfg) -> build/gen/music_data.c (tools/mid2c.py)

CC      ?= cc
CFLAGS  ?= -std=c99 -O2 -Wall -Wextra -Wpedantic
CFLAGS  += -Isrc
GEN     := build/gen
SONGS   := $(wildcard songs/*.mid)
SONGCFG := $(wildcard songs/*.mid.himmeli.cfg)
LIBSRC  := src/midisidious.c src/music.c
HDRS    := src/midisidious.h src/music.h

all: build/libmidisidious.a build/mdswav

$(GEN)/music_data.c: tools/mid2c.py tools/lz.py $(SONGS) $(SONGCFG)
	@mkdir -p $(GEN)
	python3 tools/mid2c.py -o $@ $(SONGS)

build/%.o: src/%.c $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@

build/libmidisidious.a: build/midisidious.o build/music.o
	ar rcs $@ $^

build/mdswav: tools/mdswav.c build/libmidisidious.a $(GEN)/music_data.c
	$(CC) $(CFLAGS) tools/mdswav.c $(GEN)/music_data.c build/libmidisidious.a -lm -o $@

build/test_mds: tests/test_mds.c $(LIBSRC) $(HDRS) $(GEN)/music_data.c
	$(CC) $(CFLAGS) -Werror -g tests/test_mds.c $(LIBSRC) $(GEN)/music_data.c -lm -o $@

REFSRC  := tests/fastmath_ref.c $(LIBSRC) $(GEN)/music_data.c

# sama vertailuääni taulukoilla ja ilman (tests/test_fastmath.py vertaa)
build/fastmath_ref: $(REFSRC) $(HDRS)
	$(CC) $(CFLAGS) -Werror $(REFSRC) -lm -o $@

build/fastmath_ref_exact: $(REFSRC) $(HDRS)
	$(CC) $(CFLAGS) -Werror -DMDS_FAST_MATH=0 $(REFSRC) -lm -o $@

test: build/test_mds build/fastmath_ref build/fastmath_ref_exact
	./build/test_mds
	python3 -m unittest discover -s tests -p "test_*.py"

KAPPALE ?= merimies
kuuntele: build/mdswav
	./build/mdswav $(KAPPALE) build/$(KAPPALE).wav
	@command -v afplay >/dev/null && afplay build/$(KAPPALE).wav || true

renderoi:
	@test -n "$(MIDI)" || { echo "käyttö: make renderoi MIDI=polku.mid [ULOS=ulos.wav|ulos.mp3]"; exit 2; }
	python3 tools/render.py "$(MIDI)" $(if $(ULOS),-o "$(ULOS)")

# modaalisynteesin ja kielten (KOKEILU) ääninäytteet: build/modaali/*.wav
modaali: tools/modaalidemo.c build/libmidisidious.a
	@mkdir -p build/modaali
	$(CC) $(CFLAGS) tools/modaalidemo.c build/libmidisidious.a -lm -o build/modaalidemo
	./build/modaalidemo build/modaali

clean:
	rm -rf build

.PHONY: all test kuuntele renderoi modaali clean
