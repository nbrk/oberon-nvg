#include ".obnc/PixelProbe.h"

#include <SDL3/SDL.h>

typedef void (*ReadPixelsFn_)(int, int, int, int, unsigned, unsigned, void *);

void PixelProbe__Init(void)
{
}

void PixelProbe__ReadPixel_(OBNC_INTEGER x_, OBNC_INTEGER y_,
                            OBNC_INTEGER *r_, OBNC_INTEGER *g_,
                            OBNC_INTEGER *b_, OBNC_INTEGER *a_)
{
	unsigned char p_[4] = {0, 0, 0, 0};
	ReadPixelsFn_ read_;
	read_ = (ReadPixelsFn_) SDL_GL_GetProcAddress("glReadPixels");
	if (read_ != NULL) {
		read_((int) x_, (int) y_, 1, 1, 0x1908u, 0x1401u, p_);
	}
	if (r_ != NULL) *r_ = p_[0];
	if (g_ != NULL) *g_ = p_[1];
	if (b_ != NULL) *b_ = p_[2];
	if (a_ != NULL) *a_ = p_[3];
}
