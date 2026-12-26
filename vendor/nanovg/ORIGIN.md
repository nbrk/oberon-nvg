# NanoVG vendored files

Source: https://github.com/memononen/nanovg
Snapshot: 2023-08-26 (NanoVG 1.0, zlib/libpng license). The snapshot matches
the source files distributed in the local reference tree; network access was
unavailable while preparing this repository.

Only the files required to build NanoVG with the GL3 backend are vendored:
`nanovg.h`, `nanovg.c`, `nanovg_gl.h`, `nanovg_gl_utils.h`, `fontstash.h`,
`stb_truetype.h`, and `stb_image.h`. Examples, fonts, build files, and GLAD
are intentionally omitted. The original license header is preserved in every
vendored source file. The OpenGL procedure loader is implemented locally in
`src/nanovg_gl_load.h` using SDL3's `SDL3.GetGLProcAddress` + `SDL3RawFunction`.
