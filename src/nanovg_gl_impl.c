#define NANOVG_GL3_IMPLEMENTATION
#include <SDL3/SDL.h>

#include "nanovg_gl_load.h"
#include "nanovg_gl_redirect.h"
#include "nanovg.h"
#include "nanovg_gl.h"
#include "nanovg_gl_utils.h"

int nvglLoadGL_(SDL_FunctionPointer (*getProc_)(const char *), const char **missing_)
{
	return nvgl_load_(getProc_, missing_);
}
