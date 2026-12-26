OBNC ?= obnc
OBNC_COMPILE ?= obnc-compile
CC ?= cc
AR ?= ar
PKG_CONFIG ?= pkg-config
SDL3_DIR ?= ../oberon-sdl3

SDL_CFLAGS := $(shell $(PKG_CONFIG) --cflags sdl3)
SDL_LIBS := $(shell $(PKG_CONFIG) --libs sdl3)
CFLAGS ?= -O2 -Wall -Wextra
CPPFLAGS += -I. -I$(SDL3_DIR) -I$(SDL3_DIR)/.obnc -Ivendor/nanovg -Isrc $(SDL_CFLAGS)

OBNC_PATH := $(shell command -v $(OBNC))
OBNC_PREFIX := $(if $(OBNC_PATH),$(shell dirname "$$(dirname "$(OBNC_PATH)")"),/usr/local)
OBNC_LIBDIR := $(OBNC_PREFIX)/lib/obnc
OBNC_RUNTIME := $(OBNC_LIBDIR)/OBNC.o
OBNC_STDLIB := $(OBNC_LIBDIR)/Out.o

ARCHIVE := libnanovg.a
OBNC_OBJECTS := .obnc/Nvg.obn.o
C_OBJECTS := .obnc/nanovg.o .obnc/nanovg_gl_impl.o .obnc/nanovg_impl.o
SDL_STAMP := .obnc/sdl3-import.stamp
SDL_HEADERS := SDL.h SDL3.h
SDL_SYMS := SDL.sym SDL3.sym
SDL_IMPS := SDL.imp SDL3.imp

.PHONY: all test test-gl examples clean

.obnc-dir:
	mkdir -p .obnc tests/bin examples

all: $(ARCHIVE)

$(ARCHIVE): $(C_OBJECTS) $(OBNC_OBJECTS)
	$(AR) rcs $@ $^

.obnc/NanoVG.h .obnc/NanoVG.c &: NanoVG.obn | .obnc-dir
	$(OBNC_COMPILE) NanoVG.obn

.obnc/Nvg.h .obnc/Nvg.c &: Nvg.obn .obnc/NanoVG.h | .obnc-dir
	$(OBNC_COMPILE) Nvg.obn

$(SDL_STAMP): | .obnc-dir
	@test -f $(SDL3_DIR)/libsdl3.a || { echo "missing $(SDL3_DIR)/libsdl3.a"; exit 1; }
	@for f in $(SDL_HEADERS); do cp $(SDL3_DIR)/.obnc/$$f .obnc/$$f; done
	@for f in $(SDL_SYMS); do cp $(SDL3_DIR)/.obnc/$$f .obnc/$$f; done
	@for f in $(SDL_IMPS); do cp $(SDL3_DIR)/.obnc/$$f .obnc/$$f; done
	@touch $@

.obnc/PixelProbe.c: tests/PixelProbe.obn | .obnc-dir
	$(OBNC_COMPILE) $<

.obnc/PixelProbe.o: tests/PixelProbe.c .obnc/PixelProbe.h | .obnc-dir
	$(CC) -I. -I$(SDL3_DIR) -I$(SDL3_DIR)/.obnc $(SDL_CFLAGS) $(CFLAGS) -c -o $@ $<

.obnc/nanovg.o: vendor/nanovg/nanovg.c vendor/nanovg/nanovg.h vendor/nanovg/fontstash.h vendor/nanovg/stb_image.h vendor/nanovg/stb_truetype.h | .obnc-dir
	$(CC) -Ivendor/nanovg $(CFLAGS) -c -o $@ $<

.obnc/nanovg_gl_impl.o: src/nanovg_gl_impl.c src/nanovg_gl_load.h src/nanovg_gl_redirect.h vendor/nanovg/nanovg_gl.h vendor/nanovg/nanovg_gl_utils.h | .obnc-dir
	$(CC) -Ivendor/nanovg -Isrc $(SDL_CFLAGS) $(CFLAGS) -c -o $@ $<

.obnc/nanovg_impl.o: src/nanovg_impl.c .obnc/NanoVG.h vendor/nanovg/nanovg.h vendor/nanovg/nanovg_gl.h vendor/nanovg/nanovg_gl_utils.h | .obnc-dir
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

.obnc/Nvg.obn.o: .obnc/Nvg.c .obnc/Nvg.h .obnc/NanoVG.h | .obnc-dir
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

.obnc/PixelProbe.sym .obnc/PixelProbe.h: .obnc/PixelProbe.c

.obnc/RenderTest.c: .obnc/PixelProbe.sym | .obnc-dir

.obnc/%.c: tests/%.obn | .obnc-dir
	$(OBNC_COMPILE) -e $<

.obnc/%.c: examples/%.obn | .obnc-dir
	$(OBNC_COMPILE) -e $<

.obnc/%.o: .obnc/%.c .obnc/NanoVG.h $(SDL_STAMP) | .obnc-dir
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

tests/bin/RenderTest: .obnc/RenderTest.o .obnc/PixelProbe.o $(ARCHIVE) $(SDL3_DIR)/libsdl3.a $(SDL_STAMP) | .obnc-dir
	mkdir -p tests/bin
	$(CC) -o $@ $< .obnc/PixelProbe.o $(ARCHIVE) $(SDL3_DIR)/libsdl3.a $(OBNC_RUNTIME) $(OBNC_STDLIB) $(SDL_LIBS) -lgc -lm

tests/bin/%: .obnc/%.o $(ARCHIVE) $(SDL3_DIR)/libsdl3.a $(SDL_STAMP) | .obnc-dir
	mkdir -p tests/bin
	$(CC) -o $@ $< $(ARCHIVE) $(SDL3_DIR)/libsdl3.a $(OBNC_RUNTIME) $(OBNC_STDLIB) $(SDL_LIBS) -lgc -lm

examples/%: .obnc/%.o $(ARCHIVE) $(SDL3_DIR)/libsdl3.a $(SDL_STAMP) | .obnc-dir
	mkdir -p examples
	$(CC) -o $@ $< $(ARCHIVE) $(SDL3_DIR)/libsdl3.a $(OBNC_RUNTIME) $(OBNC_STDLIB) $(SDL_LIBS) -lgc -lm

test: tests/bin/LifecycleTest tests/bin/APITest
	./tests/bin/LifecycleTest
	./tests/bin/APITest

test-gl: tests/bin/RenderTest
	SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy ./tests/bin/RenderTest

examples: examples/NvgDemo

clean:
	rm -rf $(ARCHIVE) .obnc tests/bin examples/NvgDemo
