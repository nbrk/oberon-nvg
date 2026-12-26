#define _GNU_SOURCE
#include ".obnc/NanoVG.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <GL/glcorearb.h>
#include <gc.h>
#include <obnc/OBNC.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "SDL3Interop.h"

#include "nanovg.h"
#define NANOVG_GL3 1
#include "nanovg_gl.h"
#include "nanovg_gl_utils.h"

typedef struct ContextHeap_ {
	const OBNC_Td *td;
	struct NanoVG__ContextDesc_ fields;
	NVGcontext *ctx;
	SDL_GLContext gl;
} ContextHeap_;

typedef struct FramebufferHeap_ {
	const OBNC_Td *td;
	struct NanoVG__FramebufferDesc_ fields;
	NVGLUframebuffer *fb;
} FramebufferHeap_;

extern int nvglLoadGL_(SDL_FunctionPointer (*getProc_)(const char *), const char **missing_);

static NVGcontext *getCtx_(NanoVG__Context_ c_)
{
	return c_ == NULL ? NULL : ((ContextHeap_ *) ((char *) c_ - offsetof(ContextHeap_, fields)))->ctx;
}

static NVGLUframebuffer *getFb_(NanoVG__Framebuffer_ f_)
{
	return f_ == NULL ? NULL : ((FramebufferHeap_ *) ((char *) f_ - offsetof(FramebufferHeap_, fields)))->fb;
}

static NVGcolor nvgColor_(const NanoVG__Color_ *c_)
{
	NVGcolor r_;
	if (c_ == NULL) { r_.r = r_.g = r_.b = 0.0f; r_.a = 1.0f; }
	else { r_.r = (float) c_->r_; r_.g = (float) c_->g_; r_.b = (float) c_->b_; r_.a = (float) c_->a_; }
	return r_;
}

static NVGpaint nvgPaint_(const NanoVG__Paint_ *p_)
{
	NVGpaint r_; int i_;
	memset(&r_, 0, sizeof r_);
	if (p_ != NULL) {
		for (i_=0;i_<6;i_++) r_.xform[i_] = (float) p_->xform_[i_];
		for (i_=0;i_<2;i_++) r_.extent[i_] = (float) p_->extent_[i_];
		r_.radius = (float) p_->radius_; r_.feather = (float) p_->feather_;
		r_.innerColor = nvgColor_(&p_->innerColor_); r_.outerColor = nvgColor_(&p_->outerColor_);
		r_.image = (int) p_->image_;
	}
	return r_;
}

static void matrixToFloat_(const NanoVG__Matrix_ m_, float out_[6])
{
	int i_;
	for (i_ = 0; i_ < 6; i_++) out_[i_] = (float) m_[i_];
}

static void floatToMatrix_(NanoVG__Matrix_ m_, const float in_[6])
{
	int i_;
	for (i_ = 0; i_ < 6; i_++) m_[i_] = in_[i_];
}

static void setOk_(int *ok_, int v_) { if (ok_ != NULL) *ok_ = v_ ? 1 : 0; }
static void setColor_(NanoVG__Color_ *o_, NVGcolor c_) { if (o_!=NULL){o_->r_=c_.r;o_->g_=c_.g;o_->b_=c_.b;o_->a_=c_.a;} }
static void setPaint_(NanoVG__Paint_ *o_, NVGpaint p_)
{
	int i_; if (o_==NULL) return; memset(o_,0,sizeof *o_);
	for (i_=0;i_<6;i_++) o_->xform_[i_]=p_.xform[i_];
	for (i_=0;i_<2;i_++) o_->extent_[i_]=p_.extent[i_];
	o_->radius_=p_.radius; o_->feather_=p_.feather;
	setColor_(&o_->innerColor_,p_.innerColor); setColor_(&o_->outerColor_,p_.outerColor);
	o_->image_=p_.image;
}

static char *cstr_(const char s_[], OBNC_INTEGER len_, OBNC_INTEGER given_)
{
	size_t n_=0, lim_; char *p_;
	if (s_==NULL || len_ < 0) return NULL;
	lim_=(size_t) len_;
	if (given_ >= 0) {
		lim_ = (size_t) given_ < lim_ ? (size_t) given_ : lim_;
	}
	while (n_<lim_ && s_[n_]!='\0') n_++;
	p_=(char*)malloc(n_+1); if (p_==NULL) return NULL;
	memcpy(p_,s_,n_); p_[n_]='\0'; return p_;
}

static char *path_(const char s_[], OBNC_INTEGER len_, OBNC_INTEGER given_)
{
	OBNC_INTEGER n_=given_; if (n_<0) n_=len_; if (n_>len_) n_=len_;
	return cstr_(s_, len_, n_);
}

static int hasCurrentGL_(void)
{
	return SDL_GL_GetCurrentContext() != NULL;
}

static int glLoadedAnon_ = 0;

static NanoVG__Context_ wrapContext_(NVGcontext *native_, int *ok_)
{
	ContextHeap_ *heap_;
	if (native_ == NULL) { setOk_(ok_, 0); return NULL; }
	heap_=(ContextHeap_*) OBNC_Allocate(sizeof *heap_, OBNC_REGULAR_ALLOC);
	if (heap_==NULL) { nvgDeleteGL3(native_); setOk_(ok_, 0); return NULL; }
	memset(heap_,0,sizeof *heap_); heap_->td=&NanoVG__ContextDesc_td; heap_->ctx=native_;
	heap_->gl=SDL_GL_GetCurrentContext();
	setOk_(ok_,1); return &heap_->fields;
}

static void destroyContext_(NanoVG__Context_ c_)
{
	ContextHeap_ *heap_;
	if (c_==NULL) return;
	heap_=(ContextHeap_*)((char*)c_-offsetof(ContextHeap_,fields));
	if (heap_->ctx!=NULL) { if (hasCurrentGL_()) nvgDeleteGL3(heap_->ctx); heap_->ctx=NULL; }
}

static NanoVG__Framebuffer_ wrapFramebuffer_(NanoVG__Context_ c_, OBNC_INTEGER w_, OBNC_INTEGER h_, OBNC_INTEGER flags_, int *ok_)
{
	FramebufferHeap_ *heap_; NVGLUframebuffer *nativeFb_;
	if (getCtx_(c_)==NULL || w_<=0 || h_<=0 || !hasCurrentGL_()) { setOk_(ok_,0); return NULL; }
	nativeFb_=nvgluCreateFramebuffer(getCtx_(c_), (int)w_, (int)h_, (int)flags_);
	if (nativeFb_==NULL) { setOk_(ok_,0); return NULL; }
	heap_=(FramebufferHeap_*) OBNC_Allocate(sizeof *heap_, OBNC_REGULAR_ALLOC);
	if (heap_==NULL) { nvgluDeleteFramebuffer(nativeFb_); setOk_(ok_,0); return NULL; }
	memset(heap_,0,sizeof *heap_); heap_->td=&NanoVG__FramebufferDesc_td; heap_->fb=nativeFb_;
	setOk_(ok_,1); return &heap_->fields;
}

static void destroyFramebuffer_(NanoVG__Framebuffer_ f_)
{
	FramebufferHeap_ *heap_; if (f_==NULL) return;
	heap_=(FramebufferHeap_*)((char*)f_-offsetof(FramebufferHeap_,fields));
	if (heap_->fb!=NULL) { nvgluDeleteFramebuffer(heap_->fb); heap_->fb=NULL; }
}

static OBNC_INTEGER textGlyphPositions_(NVGcontext *c_, OBNC_REAL x_, OBNC_REAL y_, const char t_[], OBNC_INTEGER t_len, OBNC_INTEGER t_given, NanoVG__GlyphPosition_ p_[], OBNC_INTEGER p_len, OBNC_INTEGER max_)
{
	NVGglyphPosition *tmp_; char *s_; int n_, i_, lim_;
	(void)t_len;
	if (c_==NULL || max_<0 || (max_>0 && (p_==NULL || p_len<max_))) return 0;
	s_=cstr_(t_,t_len,t_given); if (s_==NULL && t_!=NULL) return 0;
	lim_=(int)max_; tmp_=lim_>0?(NVGglyphPosition*)calloc((size_t)lim_,sizeof *tmp_):NULL;
	if (lim_>0 && tmp_==NULL) { free(s_); return 0; }
	n_=nvgTextGlyphPositions(c_,(float)x_,(float)y_,s_==NULL?"":s_,NULL,tmp_,lim_);
	for (i_=0;i_<n_;i_++) {
		p_[i_].offset_=tmp_[i_].str==NULL?0:(OBNC_INTEGER)(tmp_[i_].str-s_);
		p_[i_].x_=tmp_[i_].x; p_[i_].minX_=tmp_[i_].minx; p_[i_].maxX_=tmp_[i_].maxx;
	}
	free(tmp_); free(s_); return n_;
}

static void textMetrics_(NVGcontext *c_, OBNC_REAL *a_, OBNC_REAL *d_, OBNC_REAL *h_)
{
	float aa_=0,dd_=0,hh_=0;
	if (c_!=NULL) nvgTextMetrics(c_,&aa_,&dd_,&hh_);
	if (a_!=NULL) {
		*a_=aa_;
	}
	if (d_!=NULL) {
		*d_=dd_;
	}
	if (h_!=NULL) {
		*h_=hh_;
	}
}

static OBNC_INTEGER textBreakLines_(NVGcontext *c_, const char t_[], OBNC_INTEGER t_len, OBNC_INTEGER t_given, OBNC_REAL width_, NanoVG__TextRow_ r_[], OBNC_INTEGER r_len, OBNC_INTEGER max_)
{
	NVGtextRow *tmp_; char *s_; int n_, i_, lim_;
	if (c_==NULL || max_<0 || (max_>0 && (r_==NULL || r_len<max_))) return 0;
	s_=cstr_(t_,t_len,t_given); if (s_==NULL && t_!=NULL) return 0;
	lim_=(int)max_; tmp_=lim_>0?(NVGtextRow*)calloc((size_t)lim_,sizeof *tmp_):NULL;
	if (lim_>0 && tmp_==NULL) { free(s_); return 0; }
	n_=nvgTextBreakLines(c_,s_==NULL?"":s_,NULL,(float)width_,tmp_,lim_);
	for (i_=0;i_<n_;i_++) {
		r_[i_].start_=tmp_[i_].start==NULL?0:(OBNC_INTEGER)(tmp_[i_].start-s_);
		r_[i_].end_=tmp_[i_].end==NULL?0:(OBNC_INTEGER)(tmp_[i_].end-s_);
		r_[i_].next_=tmp_[i_].next==NULL?0:(OBNC_INTEGER)(tmp_[i_].next-s_);
		r_[i_].width_=tmp_[i_].width; r_[i_].minX_=tmp_[i_].minx; r_[i_].maxX_=tmp_[i_].maxx;
	}
	free(tmp_); free(s_); return n_;
}

static SDL_FunctionPointer getGLProcViaSDL3_(const char *name_)
{
	SDL3__Handle_ handle_;
	int ok_ = 0;
	size_t len_ = strlen(name_);

	handle_ = SDL3__GetGLProcAddress_(name_, (OBNC_INTEGER) len_, &ok_);
	return ok_ ? SDL3RawFunction(handle_) : NULL;
}

static int loadGL_(const char **missing_)
{
	return nvglLoadGL_(getGLProcViaSDL3_, missing_);
}

void NanoVG__Init(void)
{
}

NanoVG__Context_ NanoVG__CreateContext_(OBNC_INTEGER flags_, int *ok_)
{
	const char *missing_ = NULL;
	if (!hasCurrentGL_()) { setOk_(ok_, 0); return NULL; }
	if (!glLoadedAnon_ && !loadGL_(&missing_)) { setOk_(ok_, 0); return NULL; }
	glLoadedAnon_ = 1;
	return wrapContext_((NVGcontext *) nvgCreateGL3((int) flags_), ok_);
}

void NanoVG__DestroyContext_(NanoVG__Context_ ctx_)
{
	destroyContext_(ctx_);
}

NanoVG__Framebuffer_ NanoVG__CreateFramebuffer_(NanoVG__Context_ ctx_, OBNC_INTEGER w_, OBNC_INTEGER h_, OBNC_INTEGER imageFlags_, int *ok_)
{
	return wrapFramebuffer_(ctx_, w_, h_, imageFlags_, ok_);
}

void NanoVG__BindFramebuffer_(NanoVG__Framebuffer_ fb_)
{
	nvgluBindFramebuffer(getFb_(fb_));
}

void NanoVG__DestroyFramebuffer_(NanoVG__Framebuffer_ fb_)
{
	destroyFramebuffer_(fb_);
}

void NanoVG__BeginFrame_(NanoVG__Context_ ctx_, OBNC_REAL windowWidth_, OBNC_REAL windowHeight_, OBNC_REAL devicePixelRatio_)
{
	if(getCtx_(ctx_)!=NULL) nvgBeginFrame(getCtx_(ctx_), (float) windowWidth_, (float) windowHeight_, (float) devicePixelRatio_);
}

void NanoVG__CancelFrame_(NanoVG__Context_ ctx_)
{
	if(getCtx_(ctx_)!=NULL) nvgCancelFrame(getCtx_(ctx_));
}

void NanoVG__EndFrame_(NanoVG__Context_ ctx_)
{
	if(getCtx_(ctx_)!=NULL) nvgEndFrame(getCtx_(ctx_));
}

void NanoVG__GlobalCompositeOperation_(NanoVG__Context_ ctx_, OBNC_INTEGER op_)
{
	if(getCtx_(ctx_)!=NULL) nvgGlobalCompositeOperation(getCtx_(ctx_), (int)op_);
}

void NanoVG__GlobalCompositeBlendFunc_(NanoVG__Context_ ctx_, OBNC_INTEGER sfactor_, OBNC_INTEGER dfactor_)
{
	if(getCtx_(ctx_)!=NULL) nvgGlobalCompositeBlendFunc(getCtx_(ctx_), (int)sfactor_, (int)dfactor_);
}

void NanoVG__GlobalCompositeBlendFuncSeparate_(NanoVG__Context_ ctx_, OBNC_INTEGER srcRGB_, OBNC_INTEGER dstRGB_, OBNC_INTEGER srcAlpha_, OBNC_INTEGER dstAlpha_)
{
	if(getCtx_(ctx_)!=NULL) nvgGlobalCompositeBlendFuncSeparate(getCtx_(ctx_), (int)srcRGB_, (int)dstRGB_, (int)srcAlpha_, (int)dstAlpha_);
}

void NanoVG__RGB_(OBNC_INTEGER r_, OBNC_INTEGER g_, OBNC_INTEGER b_, NanoVG__Color_ *color_, const OBNC_Td *color_td)
{
	(void) color_td;
	(void) color_td;
	setColor_(color_, nvgRGB((unsigned char)r_,(unsigned char)g_,(unsigned char)b_));
}

void NanoVG__RGBf_(OBNC_REAL r_, OBNC_REAL g_, OBNC_REAL b_, NanoVG__Color_ *color_, const OBNC_Td *color_td)
{
	(void) color_td;
	(void) color_td;
	setColor_(color_, nvgRGBf((float)r_,(float)g_,(float)b_));
}

void NanoVG__RGBA_(OBNC_INTEGER r_, OBNC_INTEGER g_, OBNC_INTEGER b_, OBNC_INTEGER a_, NanoVG__Color_ *color_, const OBNC_Td *color_td)
{
	(void) color_td;
	(void) color_td;
	setColor_(color_, nvgRGBA((unsigned char)r_,(unsigned char)g_,(unsigned char)b_,(unsigned char)a_));
}

void NanoVG__RGBAf_(OBNC_REAL r_, OBNC_REAL g_, OBNC_REAL b_, OBNC_REAL a_, NanoVG__Color_ *color_, const OBNC_Td *color_td)
{
	(void) color_td;
	(void) color_td;
	setColor_(color_, nvgRGBAf((float)r_,(float)g_,(float)b_,(float)a_));
}

void NanoVG__LerpRGBA_(const struct NanoVG__Color_ *c0_, const struct NanoVG__Color_ *c1_, OBNC_REAL u_, NanoVG__Color_ *color_, const OBNC_Td *color_td)
{
	(void) color_td;
	(void) color_td;
	setColor_(color_, nvgLerpRGBA(nvgColor_(c0_),nvgColor_(c1_),(float)u_));
}

void NanoVG__TransRGBA_(const struct NanoVG__Color_ *c0_, OBNC_INTEGER a_, NanoVG__Color_ *color_, const OBNC_Td *color_td)
{
	(void) color_td;
	(void) color_td;
	setColor_(color_, nvgTransRGBA(nvgColor_(c0_),(unsigned char)a_));
}

void NanoVG__TransRGBAf_(const struct NanoVG__Color_ *c0_, OBNC_REAL a_, NanoVG__Color_ *color_, const OBNC_Td *color_td)
{
	(void) color_td;
	(void) color_td;
	setColor_(color_, nvgTransRGBAf(nvgColor_(c0_),(float)a_));
}

void NanoVG__HSL_(OBNC_REAL h_, OBNC_REAL s_, OBNC_REAL l_, NanoVG__Color_ *color_, const OBNC_Td *color_td)
{
	(void) color_td;
	(void) color_td;
	setColor_(color_, nvgHSL((float)h_,(float)s_,(float)l_));
}

void NanoVG__HSLA_(OBNC_REAL h_, OBNC_REAL s_, OBNC_REAL l_, OBNC_INTEGER a_, NanoVG__Color_ *color_, const OBNC_Td *color_td)
{
	(void) color_td;
	(void) color_td;
	setColor_(color_, nvgHSLA((float)h_,(float)s_,(float)l_,(unsigned char)a_));
}

void NanoVG__Save_(NanoVG__Context_ ctx_)
{
	if(getCtx_(ctx_)!=NULL) nvgSave(getCtx_(ctx_));
}

void NanoVG__Restore_(NanoVG__Context_ ctx_)
{
	if(getCtx_(ctx_)!=NULL) nvgRestore(getCtx_(ctx_));
}

void NanoVG__Reset_(NanoVG__Context_ ctx_)
{
	if(getCtx_(ctx_)!=NULL) nvgReset(getCtx_(ctx_));
}

void NanoVG__ShapeAntiAlias_(NanoVG__Context_ ctx_, int enabled_)
{
	if(getCtx_(ctx_)!=NULL)nvgShapeAntiAlias(getCtx_(ctx_),(int)enabled_);
}

void NanoVG__StrokeColor_(NanoVG__Context_ ctx_, const struct NanoVG__Color_ *color_)
{
	nvgStrokeColor(getCtx_(ctx_),nvgColor_(color_));
}

void NanoVG__StrokePaint_(NanoVG__Context_ ctx_, const struct NanoVG__Paint_ *paint_)
{
	nvgStrokePaint(getCtx_(ctx_),nvgPaint_(paint_));
}

void NanoVG__FillColor_(NanoVG__Context_ ctx_, const struct NanoVG__Color_ *color_)
{
	nvgFillColor(getCtx_(ctx_),nvgColor_(color_));
}

void NanoVG__FillPaint_(NanoVG__Context_ ctx_, const struct NanoVG__Paint_ *paint_)
{
	nvgFillPaint(getCtx_(ctx_),nvgPaint_(paint_));
}

void NanoVG__MiterLimit_(NanoVG__Context_ ctx_, OBNC_REAL limit_)
{
	if(getCtx_(ctx_)!=NULL) nvgMiterLimit(getCtx_(ctx_), (float) limit_);
}

void NanoVG__StrokeWidth_(NanoVG__Context_ ctx_, OBNC_REAL size_)
{
	if(getCtx_(ctx_)!=NULL) nvgStrokeWidth(getCtx_(ctx_), (float) size_);
}

void NanoVG__LineCap_(NanoVG__Context_ ctx_, OBNC_INTEGER cap_)
{
	if(getCtx_(ctx_)!=NULL) nvgLineCap(getCtx_(ctx_), (int)cap_);
}

void NanoVG__LineJoin_(NanoVG__Context_ ctx_, OBNC_INTEGER join_)
{
	if(getCtx_(ctx_)!=NULL) nvgLineJoin(getCtx_(ctx_), (int)join_);
}

void NanoVG__GlobalAlpha_(NanoVG__Context_ ctx_, OBNC_REAL alpha_)
{
	if(getCtx_(ctx_)!=NULL)nvgGlobalAlpha(getCtx_(ctx_),(float)alpha_);
}

void NanoVG__ResetTransform_(NanoVG__Context_ ctx_)
{
	if(getCtx_(ctx_)!=NULL) nvgResetTransform(getCtx_(ctx_));
}

void NanoVG__Transform_(NanoVG__Context_ ctx_, OBNC_REAL a_, OBNC_REAL b_, OBNC_REAL c_, OBNC_REAL d_, OBNC_REAL e_, OBNC_REAL f_)
{
	if(getCtx_(ctx_)!=NULL) nvgTransform(getCtx_(ctx_), (float)a_, (float)b_, (float)c_, (float)d_, (float)e_, (float)f_);
}

void NanoVG__Translate_(NanoVG__Context_ ctx_, OBNC_REAL x_, OBNC_REAL y_)
{
	if(getCtx_(ctx_)!=NULL) nvgTranslate(getCtx_(ctx_), (float)x_, (float)y_);
}

void NanoVG__Rotate_(NanoVG__Context_ ctx_, OBNC_REAL angle_)
{
	if(getCtx_(ctx_)!=NULL) nvgRotate(getCtx_(ctx_), (float)angle_);
}

void NanoVG__SkewX_(NanoVG__Context_ ctx_, OBNC_REAL angle_)
{
	if(getCtx_(ctx_)!=NULL) nvgSkewX(getCtx_(ctx_), (float)angle_);
}

void NanoVG__SkewY_(NanoVG__Context_ ctx_, OBNC_REAL angle_)
{
	if(getCtx_(ctx_)!=NULL) nvgSkewY(getCtx_(ctx_), (float)angle_);
}

void NanoVG__Scale_(NanoVG__Context_ ctx_, OBNC_REAL x_, OBNC_REAL y_)
{
	if(getCtx_(ctx_)!=NULL) nvgScale(getCtx_(ctx_), (float)x_, (float)y_);
}

void NanoVG__CurrentTransform_(NanoVG__Context_ ctx_, NanoVG__Matrix_ xform_)
{
	if (getCtx_(ctx_)!=NULL) { float t_[6]; nvgCurrentTransform(getCtx_(ctx_), t_); floatToMatrix_(xform_, t_); }
}

void NanoVG__TransformIdentity_(NanoVG__Matrix_ dst_)
{
	float t_[6]; nvgTransformIdentity(t_); floatToMatrix_(dst_, t_);
}

void NanoVG__TransformTranslate_(NanoVG__Matrix_ dst_, OBNC_REAL tx_, OBNC_REAL ty_)
{
	float t_[6]; matrixToFloat_(dst_, t_); nvgTransformTranslate(t_, (float) tx_, (float) ty_); floatToMatrix_(dst_, t_);
}

void NanoVG__TransformScale_(NanoVG__Matrix_ dst_, OBNC_REAL sx_, OBNC_REAL sy_)
{
	float t_[6]; matrixToFloat_(dst_, t_); nvgTransformScale(t_, (float) sx_, (float) sy_); floatToMatrix_(dst_, t_);
}

void NanoVG__TransformRotate_(NanoVG__Matrix_ dst_, OBNC_REAL a_)
{
	float t_[6]; matrixToFloat_(dst_, t_); nvgTransformRotate(t_, (float) a_); floatToMatrix_(dst_, t_);
}

void NanoVG__TransformSkewX_(NanoVG__Matrix_ dst_, OBNC_REAL a_)
{
	float t_[6]; matrixToFloat_(dst_, t_); nvgTransformSkewX(t_, (float) a_); floatToMatrix_(dst_, t_);
}

void NanoVG__TransformSkewY_(NanoVG__Matrix_ dst_, OBNC_REAL a_)
{
	float t_[6]; matrixToFloat_(dst_, t_); nvgTransformSkewY(t_, (float) a_); floatToMatrix_(dst_, t_);
}

void NanoVG__TransformMultiply_(NanoVG__Matrix_ dst_, const NanoVG__Matrix_ src_)
{
	float d_[6], s_[6]; matrixToFloat_(dst_, d_); matrixToFloat_(src_, s_); nvgTransformMultiply(d_, s_); floatToMatrix_(dst_, d_);
}

void NanoVG__TransformPremultiply_(NanoVG__Matrix_ dst_, const NanoVG__Matrix_ src_)
{
	float d_[6], s_[6]; matrixToFloat_(dst_, d_); matrixToFloat_(src_, s_); nvgTransformPremultiply(d_, s_); floatToMatrix_(dst_, d_);
}

int NanoVG__TransformInverse_(NanoVG__Matrix_ dst_, const NanoVG__Matrix_ src_)
{
	float d_[6], s_[6]; int r_; matrixToFloat_(src_, s_); r_=nvgTransformInverse(d_, s_); floatToMatrix_(dst_, d_); return r_;
}

void NanoVG__TransformPoint_(const NanoVG__Matrix_ xform_, OBNC_REAL srcX_, OBNC_REAL srcY_, OBNC_REAL *dstX_, OBNC_REAL *dstY_)
{
	float m_[6], dx_=0, dy_=0; matrixToFloat_(xform_, m_); nvgTransformPoint(&dx_, &dy_, m_, (float) srcX_, (float) srcY_); if (dstX_!=NULL) *dstX_=dx_; if (dstY_!=NULL) *dstY_=dy_;
}

OBNC_REAL NanoVG__DegToRad_(OBNC_REAL deg_)
{
	return (OBNC_REAL) nvgDegToRad((float)deg_);
}

OBNC_REAL NanoVG__RadToDeg_(OBNC_REAL rad_)
{
	return (OBNC_REAL) nvgRadToDeg((float)rad_);
}

NanoVG__Image_ NanoVG__CreateImage_(NanoVG__Context_ ctx_, const char filename_[], OBNC_INTEGER filename_len, OBNC_INTEGER filenameLen_, OBNC_INTEGER imageFlags_, int *ok_)
{
	setOk_(ok_, 0); if (getCtx_(ctx_)==NULL || !hasCurrentGL_()) return 0; { char *p_=path_(filename_,filename_len,filenameLen_); int r_ = p_==NULL?0:nvgCreateImage(getCtx_(ctx_),p_,(int)imageFlags_); free(p_); setOk_(ok_, r_>0); return r_; }
}

NanoVG__Image_ NanoVG__CreateImageMem_(NanoVG__Context_ ctx_, OBNC_INTEGER imageFlags_, const char data_[], OBNC_INTEGER data_len, OBNC_INTEGER dataLen_, int *ok_)
{
	(void) data_len;
	setOk_(ok_, 0); if (getCtx_(ctx_)==NULL || !hasCurrentGL_() || dataLen_ < 0 || dataLen_ > data_len) return 0; { int r_=nvgCreateImageMem(getCtx_(ctx_),(int)imageFlags_,(unsigned char*)data_,(int)dataLen_); setOk_(ok_, r_>0); return r_; }
}

NanoVG__Image_ NanoVG__CreateImageRGBA_(NanoVG__Context_ ctx_, OBNC_INTEGER w_, OBNC_INTEGER h_, OBNC_INTEGER imageFlags_, const char data_[], OBNC_INTEGER data_len, OBNC_INTEGER dataLen_, int *ok_)
{
	(void) data_len;
	setOk_(ok_, 0); if (getCtx_(ctx_)==NULL || !hasCurrentGL_() || w_ <= 0 || h_ <= 0 || dataLen_ < 0 || (dataLen_ > 0 && (dataLen_ != w_ * h_ * 4 || dataLen_ > data_len)) || (dataLen_ == 0 && data_ != NULL && w_ * h_ * 4 > data_len)) return 0; { int r_=nvgCreateImageRGBA(getCtx_(ctx_),(int)w_,(int)h_,(int)imageFlags_,(const unsigned char*)data_); setOk_(ok_, r_>0); return r_; }
}

void NanoVG__UpdateImage_(NanoVG__Context_ ctx_, NanoVG__Image_ image_, const char data_[], OBNC_INTEGER data_len, OBNC_INTEGER dataLen_)
{
	if (getCtx_(ctx_)!=NULL && hasCurrentGL_() && dataLen_ > 0 && dataLen_ <= data_len) nvgUpdateImage(getCtx_(ctx_),(int)image_,(const unsigned char*)data_);
}

void NanoVG__ImageSize_(NanoVG__Context_ ctx_, NanoVG__Image_ image_, OBNC_INTEGER *w_, OBNC_INTEGER *h_)
{
	{ int ww_=0,hh_=0; if (getCtx_(ctx_)!=NULL && hasCurrentGL_()) nvgImageSize(getCtx_(ctx_),(int)image_,&ww_,&hh_); if (w_!=NULL)*w_=ww_; if (h_!=NULL)*h_=hh_; }
}

void NanoVG__DeleteImage_(NanoVG__Context_ ctx_, NanoVG__Image_ image_)
{
	if (getCtx_(ctx_)!=NULL && hasCurrentGL_()) nvgDeleteImage(getCtx_(ctx_),(int)image_);
}

NanoVG__Image_ NanoVG__CreateImageFromHandle_(NanoVG__Context_ ctx_, OBNC_INTEGER textureId_, OBNC_INTEGER w_, OBNC_INTEGER h_, OBNC_INTEGER imageFlags_, int *ok_)
{
	setOk_(ok_,0); if (getCtx_(ctx_)!=NULL && hasCurrentGL_()) { int r_=nvglCreateImageFromHandleGL3(getCtx_(ctx_),(GLuint)textureId_,(int)w_,(int)h_,(int)imageFlags_); setOk_(ok_,r_>0); return r_; } return 0;
}

OBNC_INTEGER NanoVG__ImageHandle_(NanoVG__Context_ ctx_, NanoVG__Image_ image_)
{
	return (getCtx_(ctx_)==NULL || !hasCurrentGL_()) ? 0 : (OBNC_INTEGER) nvglImageHandleGL3(getCtx_(ctx_),(int)image_);
}

void NanoVG__LinearGradient_(NanoVG__Context_ ctx_, OBNC_REAL sx_, OBNC_REAL sy_, OBNC_REAL ex_, OBNC_REAL ey_, const struct NanoVG__Color_ *inner_, const struct NanoVG__Color_ *outer_, NanoVG__Paint_ *paint_, const OBNC_Td *paint_td)
{
	(void) paint_td;
	NVGpaint p_=getCtx_(ctx_)==NULL?nvgPaint_(NULL):nvgLinearGradient(getCtx_(ctx_),(float)sx_,(float)sy_,(float)ex_,(float)ey_,nvgColor_(inner_),nvgColor_(outer_)); setPaint_(paint_,p_);
}

void NanoVG__BoxGradient_(NanoVG__Context_ ctx_, OBNC_REAL x_, OBNC_REAL y_, OBNC_REAL w_, OBNC_REAL h_, OBNC_REAL r_, OBNC_REAL f_, const struct NanoVG__Color_ *inner_, const struct NanoVG__Color_ *outer_, NanoVG__Paint_ *paint_, const OBNC_Td *paint_td)
{
	(void) paint_td;
	NVGpaint p_=getCtx_(ctx_)==NULL?nvgPaint_(NULL):nvgBoxGradient(getCtx_(ctx_),(float)x_,(float)y_,(float)w_,(float)h_,(float)r_,(float)f_,nvgColor_(inner_),nvgColor_(outer_)); setPaint_(paint_,p_);
}

void NanoVG__RadialGradient_(NanoVG__Context_ ctx_, OBNC_REAL cx_, OBNC_REAL cy_, OBNC_REAL inr_, OBNC_REAL outr_, const struct NanoVG__Color_ *inner_, const struct NanoVG__Color_ *outer_, NanoVG__Paint_ *paint_, const OBNC_Td *paint_td)
{
	(void) paint_td;
	NVGpaint p_=getCtx_(ctx_)==NULL?nvgPaint_(NULL):nvgRadialGradient(getCtx_(ctx_),(float)cx_,(float)cy_,(float)inr_,(float)outr_,nvgColor_(inner_),nvgColor_(outer_)); setPaint_(paint_,p_);
}

void NanoVG__ImagePattern_(NanoVG__Context_ ctx_, OBNC_REAL ox_, OBNC_REAL oy_, OBNC_REAL ex_, OBNC_REAL ey_, OBNC_REAL angle_, NanoVG__Image_ image_, OBNC_REAL alpha_, NanoVG__Paint_ *paint_, const OBNC_Td *paint_td)
{
	(void) paint_td;
	NVGpaint p_=getCtx_(ctx_)==NULL?nvgPaint_(NULL):nvgImagePattern(getCtx_(ctx_),(float)ox_,(float)oy_,(float)ex_,(float)ey_,(float)angle_,(int)image_,(float)alpha_); setPaint_(paint_,p_);
}

void NanoVG__Scissor_(NanoVG__Context_ ctx_, OBNC_REAL x_, OBNC_REAL y_, OBNC_REAL w_, OBNC_REAL h_)
{
	if(getCtx_(ctx_)!=NULL) nvgScissor(getCtx_(ctx_), (float)x_, (float)y_, (float)w_, (float)h_);
}

void NanoVG__IntersectScissor_(NanoVG__Context_ ctx_, OBNC_REAL x_, OBNC_REAL y_, OBNC_REAL w_, OBNC_REAL h_)
{
	if(getCtx_(ctx_)!=NULL) nvgIntersectScissor(getCtx_(ctx_), (float)x_, (float)y_, (float)w_, (float)h_);
}

void NanoVG__ResetScissor_(NanoVG__Context_ ctx_)
{
	if(getCtx_(ctx_)!=NULL) nvgResetScissor(getCtx_(ctx_));
}

void NanoVG__BeginPath_(NanoVG__Context_ ctx_)
{
	if(getCtx_(ctx_)!=NULL) nvgBeginPath(getCtx_(ctx_));
}

void NanoVG__MoveTo_(NanoVG__Context_ ctx_, OBNC_REAL x_, OBNC_REAL y_)
{
	if(getCtx_(ctx_)!=NULL) nvgMoveTo(getCtx_(ctx_), (float)x_, (float)y_);
}

void NanoVG__LineTo_(NanoVG__Context_ ctx_, OBNC_REAL x_, OBNC_REAL y_)
{
	if(getCtx_(ctx_)!=NULL) nvgLineTo(getCtx_(ctx_), (float)x_, (float)y_);
}

void NanoVG__BezierTo_(NanoVG__Context_ ctx_, OBNC_REAL c1x_, OBNC_REAL c1y_, OBNC_REAL c2x_, OBNC_REAL c2y_, OBNC_REAL x_, OBNC_REAL y_)
{
	if(getCtx_(ctx_)!=NULL) nvgBezierTo(getCtx_(ctx_), (float)c1x_, (float)c1y_, (float)c2x_, (float)c2y_, (float)x_, (float)y_);
}

void NanoVG__QuadTo_(NanoVG__Context_ ctx_, OBNC_REAL cx_, OBNC_REAL cy_, OBNC_REAL x_, OBNC_REAL y_)
{
	if(getCtx_(ctx_)!=NULL) nvgQuadTo(getCtx_(ctx_), (float)cx_, (float)cy_, (float)x_, (float)y_);
}

void NanoVG__ArcTo_(NanoVG__Context_ ctx_, OBNC_REAL x1_, OBNC_REAL y1_, OBNC_REAL x2_, OBNC_REAL y2_, OBNC_REAL radius_)
{
	if(getCtx_(ctx_)!=NULL) nvgArcTo(getCtx_(ctx_), (float)x1_, (float)y1_, (float)x2_, (float)y2_, (float)radius_);
}

void NanoVG__ClosePath_(NanoVG__Context_ ctx_)
{
	if(getCtx_(ctx_)!=NULL) nvgClosePath(getCtx_(ctx_));
}

void NanoVG__PathWinding_(NanoVG__Context_ ctx_, OBNC_INTEGER dir_)
{
	if(getCtx_(ctx_)!=NULL) nvgPathWinding(getCtx_(ctx_), (int)dir_);
}

void NanoVG__Arc_(NanoVG__Context_ ctx_, OBNC_REAL cx_, OBNC_REAL cy_, OBNC_REAL r_, OBNC_REAL a0_, OBNC_REAL a1_, OBNC_INTEGER dir_)
{
	if(getCtx_(ctx_)!=NULL) nvgArc(getCtx_(ctx_), (float)cx_, (float)cy_, (float)r_, (float)a0_, (float)a1_, (int)dir_);
}

void NanoVG__Rect_(NanoVG__Context_ ctx_, OBNC_REAL x_, OBNC_REAL y_, OBNC_REAL w_, OBNC_REAL h_)
{
	if(getCtx_(ctx_)!=NULL) nvgRect(getCtx_(ctx_), (float)x_, (float)y_, (float)w_, (float)h_);
}

void NanoVG__RoundedRect_(NanoVG__Context_ ctx_, OBNC_REAL x_, OBNC_REAL y_, OBNC_REAL w_, OBNC_REAL h_, OBNC_REAL r_)
{
	if(getCtx_(ctx_)!=NULL) nvgRoundedRect(getCtx_(ctx_), (float)x_, (float)y_, (float)w_, (float)h_, (float)r_);
}

void NanoVG__RoundedRectVarying_(NanoVG__Context_ ctx_, OBNC_REAL x_, OBNC_REAL y_, OBNC_REAL w_, OBNC_REAL h_, OBNC_REAL radTopLeft_, OBNC_REAL radTopRight_, OBNC_REAL radBottomRight_, OBNC_REAL radBottomLeft_)
{
	if(getCtx_(ctx_)!=NULL) nvgRoundedRectVarying(getCtx_(ctx_), (float)x_, (float)y_, (float)w_, (float)h_, (float)radTopLeft_, (float)radTopRight_, (float)radBottomRight_, (float)radBottomLeft_);
}

void NanoVG__Ellipse_(NanoVG__Context_ ctx_, OBNC_REAL cx_, OBNC_REAL cy_, OBNC_REAL rx_, OBNC_REAL ry_)
{
	if(getCtx_(ctx_)!=NULL) nvgEllipse(getCtx_(ctx_), (float)cx_, (float)cy_, (float)rx_, (float)ry_);
}

void NanoVG__Circle_(NanoVG__Context_ ctx_, OBNC_REAL cx_, OBNC_REAL cy_, OBNC_REAL r_)
{
	if(getCtx_(ctx_)!=NULL) nvgCircle(getCtx_(ctx_), (float)cx_, (float)cy_, (float)r_);
}

void NanoVG__Fill_(NanoVG__Context_ ctx_)
{
	if(getCtx_(ctx_)!=NULL) nvgFill(getCtx_(ctx_));
}

void NanoVG__Stroke_(NanoVG__Context_ ctx_)
{
	if(getCtx_(ctx_)!=NULL) nvgStroke(getCtx_(ctx_));
}

NanoVG__Font_ NanoVG__CreateFont_(NanoVG__Context_ ctx_, const char name_[], OBNC_INTEGER name_len, OBNC_INTEGER nameLen_, const char filename_[], OBNC_INTEGER filename_len, OBNC_INTEGER filenameLen_, int *ok_)
{
	setOk_(ok_,0); if (getCtx_(ctx_)==NULL || !hasCurrentGL_()) return 0; { char *n_=cstr_(name_,name_len,nameLen_),*f_=cstr_(filename_,filename_len,filenameLen_); int r_=(n_!=NULL&&f_!=NULL)?nvgCreateFont(getCtx_(ctx_),n_,f_):0; free(n_);free(f_); setOk_(ok_,r_>=0); return r_; }
}

NanoVG__Font_ NanoVG__CreateFontAtIndex_(NanoVG__Context_ ctx_, const char name_[], OBNC_INTEGER name_len, OBNC_INTEGER nameLen_, const char filename_[], OBNC_INTEGER filename_len, OBNC_INTEGER filenameLen_, OBNC_INTEGER fontIndex_, int *ok_)
{
	setOk_(ok_,0); if (getCtx_(ctx_)==NULL || !hasCurrentGL_()) return 0; { char *n_=cstr_(name_,name_len,nameLen_),*f_=cstr_(filename_,filename_len,filenameLen_); int r_=(n_!=NULL&&f_!=NULL)?nvgCreateFontAtIndex(getCtx_(ctx_),n_,f_,(int)fontIndex_):0; free(n_);free(f_); setOk_(ok_,r_>=0); return r_; }
}

NanoVG__Font_ NanoVG__CreateFontMem_(NanoVG__Context_ ctx_, const char name_[], OBNC_INTEGER name_len, OBNC_INTEGER nameLen_, const char data_[], OBNC_INTEGER data_len, OBNC_INTEGER dataLen_, int *ok_)
{
	setOk_(ok_,0); if (getCtx_(ctx_)==NULL || !hasCurrentGL_() || dataLen_ <= 0 || dataLen_ > data_len) return 0; { char *n_=(nameLen_ < 0 || nameLen_ > name_len) ? NULL : cstr_(name_,name_len,nameLen_); unsigned char *d_=(unsigned char*)malloc((size_t)dataLen_); int r_=0; if(n_!=NULL&&d_!=NULL){memcpy(d_,data_,(size_t)dataLen_);r_=nvgCreateFontMem(getCtx_(ctx_),n_,d_,(int)dataLen_,1); if(r_<=0)free(d_);} else free(d_); free(n_); setOk_(ok_,r_>=0); return r_; }
}

NanoVG__Font_ NanoVG__CreateFontMemAtIndex_(NanoVG__Context_ ctx_, const char name_[], OBNC_INTEGER name_len, OBNC_INTEGER nameLen_, const char data_[], OBNC_INTEGER data_len, OBNC_INTEGER dataLen_, OBNC_INTEGER fontIndex_, int *ok_)
{
	setOk_(ok_,0); if (getCtx_(ctx_)==NULL || !hasCurrentGL_() || dataLen_ <= 0 || dataLen_ > data_len) return 0; { char *n_=(nameLen_ < 0 || nameLen_ > name_len) ? NULL : cstr_(name_,name_len,nameLen_); unsigned char *d_=(unsigned char*)malloc((size_t)dataLen_); int r_=0; if(n_!=NULL&&d_!=NULL){memcpy(d_,data_,(size_t)dataLen_);r_=nvgCreateFontMemAtIndex(getCtx_(ctx_),n_,d_,(int)dataLen_,1,(int)fontIndex_); if(r_<=0)free(d_);} else free(d_); free(n_); setOk_(ok_,r_>=0); return r_; }
}

NanoVG__Font_ NanoVG__FindFont_(NanoVG__Context_ ctx_, const char name_[], OBNC_INTEGER name_len, OBNC_INTEGER nameLen_)
{
	if (getCtx_(ctx_) == NULL || !hasCurrentGL_()) {
		return 0;
	}
	{
		char *n_ = cstr_(name_, name_len, nameLen_);
		int r_ = n_ == NULL ? 0 : nvgFindFont(getCtx_(ctx_), n_);
		free(n_);
		return r_;
	}
}

int NanoVG__AddFallbackFontId_(NanoVG__Context_ ctx_, NanoVG__Font_ baseFont_, NanoVG__Font_ fallbackFont_)
{
	return (getCtx_(ctx_)!=NULL&&hasCurrentGL_())?nvgAddFallbackFontId(getCtx_(ctx_),(int)baseFont_,(int)fallbackFont_):0;
}

int NanoVG__AddFallbackFont_(NanoVG__Context_ ctx_, const char baseFont_[], OBNC_INTEGER baseFont_len, OBNC_INTEGER baseLen_, const char fallbackFont_[], OBNC_INTEGER fallbackFont_len, OBNC_INTEGER fallbackLen_)
{
	if (getCtx_(ctx_) == NULL || !hasCurrentGL_()) {
		return 0;
	}
	{
		char *a_ = cstr_(baseFont_, baseFont_len, baseLen_);
		char *b_ = cstr_(fallbackFont_, fallbackFont_len, fallbackLen_);
		int r_ = (a_ != NULL && b_ != NULL) ? nvgAddFallbackFont(getCtx_(ctx_), a_, b_) : 0;
		free(a_);
		free(b_);
		return r_;
	}
}

void NanoVG__ResetFallbackFontsId_(NanoVG__Context_ ctx_, NanoVG__Font_ baseFont_)
{
	if(getCtx_(ctx_)!=NULL&&hasCurrentGL_())nvgResetFallbackFontsId(getCtx_(ctx_),(int)baseFont_);
}

void NanoVG__ResetFallbackFonts_(NanoVG__Context_ ctx_, const char baseFont_[], OBNC_INTEGER baseFont_len, OBNC_INTEGER baseLen_)
{
	if(getCtx_(ctx_)!=NULL&&hasCurrentGL_()){char *a_=cstr_(baseFont_,baseFont_len,baseLen_); if(a_!=NULL){nvgResetFallbackFonts(getCtx_(ctx_),a_);free(a_);}}
}

void NanoVG__FontSize_(NanoVG__Context_ ctx_, OBNC_REAL size_)
{
	if(getCtx_(ctx_)!=NULL) nvgFontSize(getCtx_(ctx_), (float) size_);
}

void NanoVG__FontBlur_(NanoVG__Context_ ctx_, OBNC_REAL blur_)
{
	if(getCtx_(ctx_)!=NULL) nvgFontBlur(getCtx_(ctx_), (float)blur_);
}

void NanoVG__TextLetterSpacing_(NanoVG__Context_ ctx_, OBNC_REAL spacing_)
{
	if(getCtx_(ctx_)!=NULL) nvgTextLetterSpacing(getCtx_(ctx_), (float)spacing_);
}

void NanoVG__TextLineHeight_(NanoVG__Context_ ctx_, OBNC_REAL lineHeight_)
{
	if(getCtx_(ctx_)!=NULL) nvgTextLineHeight(getCtx_(ctx_), (float)lineHeight_);
}

void NanoVG__TextAlign_(NanoVG__Context_ ctx_, OBNC_INTEGER align_)
{
	if(getCtx_(ctx_)!=NULL) nvgTextAlign(getCtx_(ctx_), align_);
}

void NanoVG__FontFaceId_(NanoVG__Context_ ctx_, NanoVG__Font_ font_)
{
	if(getCtx_(ctx_)!=NULL) nvgFontFaceId(getCtx_(ctx_), (int)font_);
}

void NanoVG__FontFace_(NanoVG__Context_ ctx_, const char font_[], OBNC_INTEGER font_len, OBNC_INTEGER fontLen_)
{
	if(getCtx_(ctx_)!=NULL&&hasCurrentGL_()){char *s_=cstr_(font_,font_len,fontLen_); if(s_!=NULL){nvgFontFace(getCtx_(ctx_),s_);free(s_);}}
}

OBNC_REAL NanoVG__Text_(NanoVG__Context_ ctx_, OBNC_REAL x_, OBNC_REAL y_, const char text_[], OBNC_INTEGER text_len, OBNC_INTEGER textLen_)
{
	if (getCtx_(ctx_) == NULL || !hasCurrentGL_()) {
		return 0;
	}
	{
		char *t_ = cstr_(text_, text_len, textLen_);
		float r_ = nvgText(getCtx_(ctx_), (float) x_, (float) y_, t_ == NULL ? "" : t_, NULL);
		free(t_);
		return r_;
	}
}

void NanoVG__TextBox_(NanoVG__Context_ ctx_, OBNC_REAL x_, OBNC_REAL y_, OBNC_REAL breakRowWidth_, const char text_[], OBNC_INTEGER text_len, OBNC_INTEGER textLen_)
{
	if(getCtx_(ctx_)!=NULL&&hasCurrentGL_()){char *t_=cstr_(text_,text_len,textLen_); if(t_!=NULL){nvgTextBox(getCtx_(ctx_),(float)x_,(float)y_,(float)breakRowWidth_,t_,NULL);free(t_);}}
}

OBNC_REAL NanoVG__TextBounds_(NanoVG__Context_ ctx_, OBNC_REAL x_, OBNC_REAL y_, const char text_[], OBNC_INTEGER text_len, OBNC_INTEGER textLen_, NanoVG__Bounds_ *bounds_, const OBNC_Td *bounds_td)
{
	(void) bounds_td;
	{ float b_[4]={0,0,0,0}; float r_=0; if(getCtx_(ctx_)!=NULL&&hasCurrentGL_()){char *t_=cstr_(text_,text_len,textLen_); if(t_!=NULL){r_=nvgTextBounds(getCtx_(ctx_),(float)x_,(float)y_,t_,NULL,b_);free(t_);}} if(bounds_!=NULL){bounds_->minX_=b_[0];bounds_->minY_=b_[1];bounds_->maxX_=b_[2];bounds_->maxY_=b_[3];} return r_; }
}

void NanoVG__TextBoxBounds_(NanoVG__Context_ ctx_, OBNC_REAL x_, OBNC_REAL y_, OBNC_REAL breakRowWidth_, const char text_[], OBNC_INTEGER text_len, OBNC_INTEGER textLen_, NanoVG__Bounds_ *bounds_, const OBNC_Td *bounds_td)
{
	(void) bounds_td;
	{ float b_[4]={0,0,0,0}; if(getCtx_(ctx_)!=NULL&&hasCurrentGL_()){char *t_=cstr_(text_,text_len,textLen_); if(t_!=NULL){nvgTextBoxBounds(getCtx_(ctx_),(float)x_,(float)y_,(float)breakRowWidth_,t_,NULL,b_);free(t_);}} if(bounds_!=NULL){bounds_->minX_=b_[0];bounds_->minY_=b_[1];bounds_->maxX_=b_[2];bounds_->maxY_=b_[3];} }
}

OBNC_INTEGER NanoVG__TextGlyphPositions_(NanoVG__Context_ ctx_, OBNC_REAL x_, OBNC_REAL y_, const char text_[], OBNC_INTEGER text_len, OBNC_INTEGER textLen_, NanoVG__GlyphPosition_ positions_[], OBNC_INTEGER positions_len, OBNC_INTEGER maxPositions_)
{
	return textGlyphPositions_(getCtx_(ctx_),x_,y_,text_,text_len,textLen_,positions_,positions_len,maxPositions_);
}

void NanoVG__TextMetrics_(NanoVG__Context_ ctx_, OBNC_REAL *ascender_, OBNC_REAL *descender_, OBNC_REAL *lineHeight_)
{
	textMetrics_(getCtx_(ctx_),ascender_,descender_,lineHeight_);
}

OBNC_INTEGER NanoVG__TextBreakLines_(NanoVG__Context_ ctx_, const char text_[], OBNC_INTEGER text_len, OBNC_INTEGER textLen_, OBNC_REAL breakRowWidth_, NanoVG__TextRow_ rows_[], OBNC_INTEGER rows_len, OBNC_INTEGER maxRows_)
{
	return textBreakLines_(getCtx_(ctx_),text_,text_len,textLen_,breakRowWidth_,rows_,rows_len,maxRows_);
}

void NanoVG__DebugDumpPathCache_(NanoVG__Context_ ctx_)
{
	if(getCtx_(ctx_)!=NULL)nvgDebugDumpPathCache(getCtx_(ctx_));
}


/* Type descriptors normally emitted by the OBNC-generated NanoVG.c. */
const int NanoVG__Color_id;
const int *const NanoVG__Color_ids[1] = {&NanoVG__Color_id};
const OBNC_Td NanoVG__Color_td = {NanoVG__Color_ids, 1};

const int NanoVG__Paint_id;
const int *const NanoVG__Paint_ids[1] = {&NanoVG__Paint_id};
const OBNC_Td NanoVG__Paint_td = {NanoVG__Paint_ids, 1};

const int NanoVG__Bounds_id;
const int *const NanoVG__Bounds_ids[1] = {&NanoVG__Bounds_id};
const OBNC_Td NanoVG__Bounds_td = {NanoVG__Bounds_ids, 1};

const int NanoVG__GlyphPosition_id;
const int *const NanoVG__GlyphPosition_ids[1] = {&NanoVG__GlyphPosition_id};
const OBNC_Td NanoVG__GlyphPosition_td = {NanoVG__GlyphPosition_ids, 1};

const int NanoVG__TextRow_id;
const int *const NanoVG__TextRow_ids[1] = {&NanoVG__TextRow_id};
const OBNC_Td NanoVG__TextRow_td = {NanoVG__TextRow_ids, 1};

const int NanoVG__ContextDesc_id;
const int *const NanoVG__ContextDesc_ids[1] = {&NanoVG__ContextDesc_id};
const OBNC_Td NanoVG__ContextDesc_td = {NanoVG__ContextDesc_ids, 1};

const int NanoVG__FramebufferDesc_id;
const int *const NanoVG__FramebufferDesc_ids[1] = {&NanoVG__FramebufferDesc_id};
const OBNC_Td NanoVG__FramebufferDesc_td = {NanoVG__FramebufferDesc_ids, 1};
