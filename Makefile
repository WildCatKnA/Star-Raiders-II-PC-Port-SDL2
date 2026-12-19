CC=gcc
CFLAGS=-O2 -Wall -Wextra -std=c11 -Isrc
LDFLAGS=-lSDL2 -lm

MINGW ?= x86_64-w64-mingw32

# Main executable: instruction-for-instruction native C conversion of the
# original Z80 program. The old exact Z80-core port stays as "classic".
all: star_raiders2_exact star_raiders2

ZC_GEN=src/zc_generated_small.c
ZC_DATA=dist/extracted_ii/STAR3.C dist/extracted_ii/STAR2.C
EXACT_SRCS=src/zc_main.c src/zc_rt.c $(ZC_GEN)
EXACT_HDRS=src/zc_rt.h src/icon_data.h
CLASSIC_SRCS=src/main.c src/spectrum.c
CLASSIC_HDRS=src/spectrum.h src/z80.h src/game_data.h src/rom48.h src/icon_data.h

$(ZC_GEN): FORCE
	python3 tools/z80_to_c.py --range 0x7530-0xFE00 --patch 0xFDFD=C3657F -o $@ \
		dist/extracted_ii/STAR3.C@0x7530 dist/extracted_ii/STAR2.C@0xF100

src/zc_main.o: src/zc_main.c $(EXACT_HDRS)
	$(CC) $(CFLAGS) -c -o $@ src/zc_main.c

src/zc_rt.o: src/zc_rt.c $(EXACT_HDRS)
	$(CC) $(CFLAGS) -c -o $@ src/zc_rt.c

# 65k computed-goto labels compile very slowly with optimisation; -O0 is fast
# and the generated C is already one statement per original instruction.
src/zc_generated_small.o: $(ZC_GEN) src/zc_rt.h
	$(CC) -O0 -std=gnu11 -Isrc -c -o $@ $(ZC_GEN)

star_raiders2_exact: src/zc_main.o src/zc_rt.o src/zc_generated_small.o
	$(CC) -o $@ src/zc_main.o src/zc_rt.o src/zc_generated_small.o $(LDFLAGS)

star_raiders2: $(CLASSIC_SRCS) $(CLASSIC_HDRS)
	$(CC) $(CFLAGS) -o $@ $(CLASSIC_SRCS) $(LDFLAGS)

classic: star_raiders2
	./star_raiders2

icon:
	python3 tools/make_icon.py

src/srii_icon.res.o: src/srii_icon.rc assets/srii.ico
	$(MINGW)-windres src/srii_icon.rc -O coff -o $@

windows-exact: $(EXACT_SRCS) $(EXACT_HDRS) src/srii_icon.res.o
	$(MINGW)-gcc $(CFLAGS) -o star_raiders2_exact.exe src/zc_main.c src/zc_rt.c -O0 src/zc_generated_small.c src/srii_icon.res.o -lmingw32 -lSDL2main -lSDL2 -mwindows

windows-classic: $(CLASSIC_SRCS) $(CLASSIC_HDRS) src/srii_icon.res.o
	$(MINGW)-gcc $(CFLAGS) -o star_raiders2.exe $(CLASSIC_SRCS) src/srii_icon.res.o -lmingw32 -lSDL2main -lSDL2 -mwindows

windows: windows-exact windows-classic

# Optional gameplay patch: keep the right-fleeing object catchable (original behavior is preserved by default).
CATCH_TMP=/tmp/srii_catchable

$(CATCH_TMP):
	mkdir -p $@

$(CATCH_TMP)/STAR3.C: dist/extracted_ii/STAR3.C tools/make_catchable_patch.py | $(CATCH_TMP)
	python3 tools/make_catchable_patch.py --in $< --out $@

$(CATCH_TMP)/game_data.h: $(CATCH_TMP)/STAR3.C dist/extracted_ii/STAR2.C tools/make_game_data.py | $(CATCH_TMP)
	python3 tools/make_game_data.py --star3 $(CATCH_TMP)/STAR3.C --star2 dist/extracted_ii/STAR2.C --out $@

$(CATCH_TMP)/zc_generated_small.c: $(CATCH_TMP)/STAR3.C dist/extracted_ii/STAR2.C tools/z80_to_c.py | $(CATCH_TMP)
	python3 tools/z80_to_c.py --range 0x7530-0xFE00 --patch 0xFDFD=C3657F -o $@ $(CATCH_TMP)/STAR3.C@0x7530 dist/extracted_ii/STAR2.C@0xF100

# Quoted includes ("game_data.h") are resolved relative to the including file
# before -I paths, so the patched copy must sit next to the copied sources.
$(CATCH_TMP)/%.c: src/%.c | $(CATCH_TMP)
	cp $< $@

CATCH_CFLAGS=-O2 -Wall -Wextra -std=c11 -I$(CATCH_TMP) -Isrc

$(CATCH_TMP)/zc_main.o: $(CATCH_TMP)/zc_main.c $(CATCH_TMP)/game_data.h src/zc_rt.h src/icon_data.h
	$(CC) $(CATCH_CFLAGS) -c -o $@ $<

$(CATCH_TMP)/zc_rt.o: $(CATCH_TMP)/zc_rt.c $(CATCH_TMP)/game_data.h src/zc_rt.h
	$(CC) $(CATCH_CFLAGS) -c -o $@ $<

$(CATCH_TMP)/zc_generated_small.o: $(CATCH_TMP)/zc_generated_small.c src/zc_rt.h
	$(CC) -O0 -std=gnu11 -I$(CATCH_TMP) -Isrc -c -o $@ $<

star_raiders2_exact_catchable: $(CATCH_TMP)/zc_main.o $(CATCH_TMP)/zc_rt.o $(CATCH_TMP)/zc_generated_small.o
	$(CC) -o $@ $^ $(LDFLAGS)

$(CATCH_TMP)/main.o: $(CATCH_TMP)/main.c $(CATCH_TMP)/game_data.h src/spectrum.h src/z80.h src/rom48.h src/icon_data.h
	$(CC) $(CATCH_CFLAGS) -c -o $@ $<

$(CATCH_TMP)/spectrum.o: $(CATCH_TMP)/spectrum.c $(CATCH_TMP)/game_data.h src/spectrum.h src/z80.h src/rom48.h src/icon_data.h
	$(CC) $(CATCH_CFLAGS) -c -o $@ $<

star_raiders2_catchable: $(CATCH_TMP)/main.o $(CATCH_TMP)/spectrum.o
	$(CC) -o $@ $^ $(LDFLAGS)

catchable: star_raiders2_exact_catchable star_raiders2_catchable

clean:
	rm -f star_raiders2_exact star_raiders2 star_raiders2_exact_catchable star_raiders2_catchable \
	      star_raiders2_exact.exe star_raiders2.exe \
	      src/srii_icon.res.o src/zc_main.o src/zc_rt.o src/zc_generated_small.o \
	      frame.ppm dist/frame*.ppm
	rm -rf $(CATCH_TMP)

FORCE:

.PHONY: all classic icon windows windows-exact windows-classic catchable clean FORCE
