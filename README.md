# NanoVG bindings for Oberon-07

Bindings to [NanoVG](https://github.com/memononen/nanovg) for OBNC (Oberon-07),
using SDL3 and OpenGL 3 Core. The project is a separate library layered on top
of the sibling [oberon-sdl3](https://github.com/nbrk/oberon-sdl3) repository.

![NvgDemo: NanoVG + OpenGL 3.3 Core + SDL3 rendered with Oberon-07 bindings](examples/NvgDemo.png)

## Modules

- `NanoVG` — low-level binding with explicit `Context`/`Framebuffer` handles,
  `VAR ok: BOOLEAN` on operations that can fail, byte-length string parameters,
  and integer resource IDs for images and fonts.
- `Nvg` — high-level binding with `ASSERT`-based failures and NUL-terminated
  `ARRAY OF CHAR` string parameters.

The two layers deliberately use the same types and procedure names. String
functions in `NanoVG` take the pointer/length form needed by OBNC's C bridge;
`Nvg` supplies lengths from Oberon strings. Text position and line-breaking
results use byte offsets into the supplied UTF-8 string. `Matrix` is an
`ARRAY 6 OF REAL` in the C order `a, b, c, d, e, f`.

## Build and test

Requirements: OBNC 0.17.x, a C compiler, SDL3 development files, and a built
`../oberon-sdl3` (override with `SDL3_DIR`).

```sh
make                 # build libnanovg.a
make test            # headless lifecycle/API tests
make test-gl         # offscreen OpenGL 3.3 render + text + pixel check
make examples        # build examples/NvgDemo
```

The build copies the generated SDL3 headers and OBNC symbol metadata from
`$(SDL3_DIR)/.obnc` into `.obnc`, then links `libnanovg.a` with
`$(SDL3_DIR)/libsdl3.a`. OpenGL procedures are loaded through
`SDL3.GetGLProcAddress` and `SDL3RawFunction`; no GLAD or system OpenGL link
dependency is needed.

To link an application:

```sh
cc -o app app.o libnanovg.a ../oberon-sdl3/libsdl3.a \
  /usr/local/lib/obnc/OBNC.o /usr/local/lib/obnc/Out.o \
  $(pkg-config --libs sdl3) -lgc -lm
```

## Ownership and GL rules

`Context` and `Framebuffer` are opaque Oberon pointers without GC finalizers.
Release them explicitly while the matching OpenGL context is current, in
reverse dependency order (`DestroyFramebuffer`, then `DestroyContext`). Image
and font IDs belong to a context and are released with `DeleteImage` or by
deleting their context. Destruction is idempotent for `NIL` or already
destroyed handles.

Only OpenGL 3 Core is supported. `CreateContext` fails when no GL context is
current or when a required GL procedure is unavailable. The binding separates
`NanoVG` from `Nvg`; use `NanoVG` when you need to inspect `ok`, and `Nvg` for
the ordinary application path.

## Vendored source

See `vendor/nanovg/ORIGIN.md`. Only the NanoVG runtime sources and their
`fontstash`/`stb` dependencies are vendored; the GL loader is local and uses
SDL3.
