/****************************************************************************
 * WiiMC
 * Tantric 2009-2012
 * modified by gave92
 *
 * WiiBrowser
 * video.cpp
 * Video routines
 ***************************************************************************/

#include <gccore.h>
#include <ogcsys.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wiiuse/wpad.h>

#include "input.h"
#include "menu.h"
#include "utils/pngu.h"
#include "utils/file_io.h"
#include "utils/safety.h"
#include "gui_lock.h"
#include <fcntl.h>

extern "C" {

#define SAVEBUFFERSIZE (1024 * 1024 * 2)
#define DEFAULT_FIFO_SIZE 384 * 1024

static unsigned char *gp_fifo; // must be in MEM1
static bool gxReady = false;
static Mtx GXmodelView2D;

unsigned int *xfb[2] = { NULL, NULL }; // Double buffered
u8 whichfb = 0; // Switch
bool need_wait=false;

GXRModeObj *vmode; // Menu video mode
u8 * videoScreenshot = NULL;
int screenheight = 480;
int screenwidth = 640;
u32 FrameTimer = 0;
bool drawGui = false;

/****************************************************************************
 * TakeScreenshot
 *
 * Copies the current screen into a GX texture
 ***************************************************************************/
u8* TakeScreenshot(bool global)
{
    if (!gxReady) return NULL;
    u8 *video = videoScreenshot;
    if(!global)
        video = (u8 *)memalign(32, vmode->fbWidth * vmode->efbHeight * 4);

    if(!video)
        return NULL;

    GX_SetTexCopySrc(0, 0, vmode->fbWidth, vmode->efbHeight);
    GX_SetTexCopyDst(vmode->fbWidth, vmode->efbHeight, GX_TF_RGBA8, GX_FALSE);
    DCInvalidateRange(video, vmode->fbWidth * vmode->efbHeight * 4);
    GX_CopyTex(video, GX_FALSE);
    GX_PixModeSync();
    GX_DrawDone();
    DCInvalidateRange(video, vmode->fbWidth * vmode->efbHeight * 4);

	// if(global)
        // EnableVideoImg();
	return video;
}

bool SaveScreenshot(char *path)
{
    if (!path || !wbl::storagePath(path)) return false;
    GuiScopedLock lock;
    u8 *texture = TakeScreenshot(false);
    if (!texture) return false;
    const std::string pending = std::string(path) + ".new";
    const int fd = open(pending.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (fd < 0) { free(texture); return false; }
    FILE *file = fdopen(fd, "wb");
    if (!file) { close(fd); remove(pending.c_str()); free(texture); return false; }
    bool ok = WritePNG(file, vmode->fbWidth, vmode->efbHeight, texture) != 0;
    if (fflush(file) != 0 || ferror(file)) ok = false;
    if (fclose(file) != 0) ok = false;
    free(texture);
    if (!ok) { remove(pending.c_str()); return false; }
    return wbl::commitStagedFile(path, pending.c_str(), true);
}

void ResetVideo_Menu()
{
	Mtx44 p;

	if(!vmode)
		return;

	GX_SetNumChans(1);
	GX_SetNumTevStages(1);
	GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
	GX_SetTevOp (GX_TEVSTAGE0, GX_PASSCLR);

	GX_SetNumTexGens(1);
	GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);

	// setup the vertex descriptor
	// tells the flipper to expect direct data
	GX_ClearVtxDesc();
	GX_InvVtxCache ();
	GX_InvalidateTexAll();

	GX_SetVtxDesc(GX_VA_TEX0, GX_NONE);
	GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
	GX_SetVtxDesc (GX_VA_CLR0, GX_DIRECT);

	GX_SetVtxAttrFmt (GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
	GX_SetVtxAttrFmt (GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
	GX_SetZMode (GX_FALSE, GX_LEQUAL, GX_TRUE);

	guMtxIdentity(GXmodelView2D);
	guMtxTransApply (GXmodelView2D, GXmodelView2D, 0.0F, 0.0F, -50.0F);
	GX_LoadPosMtxImm(GXmodelView2D,GX_PNMTX0);

	guOrtho(p,0,screenheight-1,0,screenwidth-1,0,300);
	GX_LoadProjectionMtx(p, GX_ORTHOGRAPHIC);

	// Re-apply viewport/scissor/copy pipeline: ResetVideo_Menu() is called
	// after mode-affecting changes and must not leave stale state.
	GX_SetViewport(0,0,vmode->fbWidth,vmode->efbHeight,0,1);
	GX_SetScissor(0,0,vmode->fbWidth,vmode->efbHeight);
	GX_SetDispCopySrc(0,0,vmode->fbWidth,vmode->efbHeight);
	{
		f32 yscale = GX_GetYScaleFactor(vmode->efbHeight,vmode->xfbHeight);
		u32 xfbHeight = GX_SetDispCopyYScale(yscale);
		GX_SetDispCopyDst(vmode->fbWidth,xfbHeight);
	}
}

/****************************************************************************
 * StopGX
 *
 * Stops GX (when exiting)
 ***************************************************************************/
void StopGX()
{
    if (gxReady) {
        GX_SetDrawDoneCallback(NULL);
        GX_DrawDone();
        GX_AbortFrame();
        GX_Flush();
        gxReady = false;
    }

	VIDEO_SetBlack(TRUE);
	VIDEO_Flush();
	VIDEO_WaitVSync();
	VIDEO_WaitVSync();

	free(videoScreenshot);
	videoScreenshot = NULL;
	free(gp_fifo);
	gp_fifo = NULL;
}

/****************************************************************************
 * Menu_Render
 *
 * Renders everything current sent to GX, and flushes video
 ***************************************************************************/
void Menu_Render()
{
	whichfb ^= 1; // flip framebuffer
	GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
	GX_SetColorUpdate(GX_TRUE);
	GX_CopyDisp(xfb[whichfb],GX_TRUE);
	GX_DrawDone();
	VIDEO_SetNextFramebuffer(xfb[whichfb]);
	VIDEO_Flush();
	VIDEO_WaitVSync();

	++FrameTimer;
}

/****************************************************************************
 * Menu_DrawImg
 *
 * Draws the specified image on screen using GX
 ***************************************************************************/
void Menu_DrawImg(f32 xpos, f32 ypos, u16 width, u16 height, u8 data[],
	f32 degrees, f32 scaleX, f32 scaleY, u8 alpha, u8 format)
{
	if(data == NULL || width == 0 || height == 0)
		return;

	// if width/height are not multiples of 4, assume that we correctly
	// padded the texture and also pad the dimensions
	if(width%4) width += (4-width%4);
	if(height%4) height += (4-height%4);

	GXTexObj texObj;

	GX_InitTexObj(&texObj, data, width, height, format, GX_CLAMP, GX_CLAMP, GX_FALSE);
	GX_LoadTexObj(&texObj, GX_TEXMAP0);
	GX_InvalidateTexAll();

	GX_SetTevOp (GX_TEVSTAGE0, GX_MODULATE);
	GX_SetVtxDesc (GX_VA_TEX0, GX_DIRECT);

	Mtx m,m1,m2, mv;
	width  >>= 1;
	height >>= 1;

	guMtxIdentity (m1);
	guMtxScaleApply(m1,m1,scaleX,scaleY,1.0);
	guVector axis = (guVector) {0 , 0, 1 };
	guMtxRotAxisDeg (m2, &axis, degrees);
	guMtxConcat(m2,m1,m);

	guMtxTransApply(m,m, xpos+width,ypos+height,0);
	guMtxConcat (GXmodelView2D, m, mv);
	GX_LoadPosMtxImm (mv, GX_PNMTX0);

	GX_Begin(GX_QUADS, GX_VTXFMT0,4);
	GX_Position3f32(-width, -height,  0);
	GX_Color4u8(0xFF,0xFF,0xFF,alpha);
	GX_TexCoord2f32(0, 0);

	GX_Position3f32(width, -height,  0);
	GX_Color4u8(0xFF,0xFF,0xFF,alpha);
	GX_TexCoord2f32(1, 0);

	GX_Position3f32(width, height,  0);
	GX_Color4u8(0xFF,0xFF,0xFF,alpha);
	GX_TexCoord2f32(1, 1);

	GX_Position3f32(-width, height,  0);
	GX_Color4u8(0xFF,0xFF,0xFF,alpha);
	GX_TexCoord2f32(0, 1);
	GX_End();
	GX_LoadPosMtxImm (GXmodelView2D, GX_PNMTX0);

	GX_SetTevOp (GX_TEVSTAGE0, GX_PASSCLR);
	GX_SetVtxDesc (GX_VA_TEX0, GX_NONE);
}

/****************************************************************************
 * Menu_DrawRectangle
 *
 * Draws a rectangle at the specified coordinates using GX
 ***************************************************************************/
void Menu_DrawRectangle(f32 x, f32 y, f32 width, f32 height, GXColor color, u8 filled)
{
	long n = 4;
	f32 x2 = x+width;
	f32 y2 = y+height;
	guVector v[] = {{x,y,0.0f}, {x2,y,0.0f}, {x2,y2,0.0f}, {x,y2,0.0f}, {x,y,0.0f}};
	u8 fmt = GX_TRIANGLEFAN;

	if(!filled)
	{
		fmt = GX_LINESTRIP;
		n = 5;
	}

	GX_Begin(fmt, GX_VTXFMT0, n);
	for(long i=0; i<n; ++i)
	{
		GX_Position3f32(v[i].x, v[i].y,  v[i].z);
		GX_Color4u8(color.r, color.g, color.b, color.a);
	}
	GX_End();
}

int DrawMPlayerGui()
{
	UpdatePads();
	MPlayerInput();

	if(0 /* !drawGui */)
		return 0; // always draw GUI

	ResetVideo_Menu(); // reconfigure GX for GUI
	DoMPlayerGuiDraw(); // draw GUI
	return 1;
}

void DrawForegroundGui()
{
	UpdatePads();
	ResetVideo_Menu(); // reconfigure GX for GUI
	UpdatePointer(); // draw GUI
}

/****************************************************************************
 * InitVideo
 *
 * This function MUST be called at startup.
 * - also sets up menu video mode
 ***************************************************************************/
void Draw_VIDEO()
{
	need_wait=false;
	VIDEO_Flush();
}

static bool g_forceProgressive = false;
static bool g_deflicker = true;

void Video_SetProgressive(bool enable) { g_forceProgressive = enable; }
bool Video_GetProgressive(void) { return g_forceProgressive; }
void Video_SetDeflicker(bool enable) { g_deflicker = enable; }
bool Video_GetDeflicker(void) { return g_deflicker; }

static GXRModeObj* ChooseVideoMode(void) {
	GXRModeObj* mode = VIDEO_GetPreferredMode(NULL);
	if(!mode) return mode;
	// If user requested progressive and TV supports it, patch viTVMode
	if(g_forceProgressive) {
	    // Prefer progressive variant if available (NTSC 480p)
	    if(mode == &TVNtsc480IntDf) mode = &TVNtsc480Prog;
	    else if(mode == &TVEurgb60Hz480IntDf) mode = &TVEurgb60Hz480Prog;
	    else if(mode == &TVPal576IntDfScale) mode = &TVPal576ProgScale;
	    // Force progressive bit if underlying mode supports it
	    // vmode->viTVMode already has VI_PROGRESSIVE flag in prog variants
	}
	return mode;
}

void
InitVideo ()
{
static GXRModeObj vmodeStorage;

	VIDEO_Init();
	GXRModeObj *preferred = ChooseVideoMode();
	if(!preferred)
	{
	    // VIDEO_GetPreferredMode should never fail, but never deref NULL (DSI guard).
	    preferred = &TVNtsc480IntDf;
	}
	// Work on a private copy: never mutate libogc's shared TV* tables.
	vmodeStorage = *preferred;
	vmode = &vmodeStorage;

	bool pal = false;

    if ((vmode->viTVMode >> 2) == VI_PAL)
		pal = true;

	if (CONF_GetAspectRatio() == CONF_ASPECT_16_9)
	{
		screenwidth = 768;
		vmode->viWidth = 720;
	}
	else
	{
		vmode->viWidth = 672;
	}

	if (pal)
	{
		vmode->viXOrigin = (VI_MAX_WIDTH_PAL - vmode->viWidth) / 2;
		vmode->viYOrigin = (VI_MAX_HEIGHT_PAL - vmode->viHeight) / 2;
	}
	else
	{
		vmode->viXOrigin = (VI_MAX_WIDTH_NTSC - vmode->viWidth) / 2;
		vmode->viYOrigin = (VI_MAX_HEIGHT_NTSC - vmode->viHeight) / 2;
	}

    // libogc applies the configured horizontal display offset itself.

	VIDEO_Configure (vmode);
}

bool
InitVideo2 ()
{
	if(!vmode)
	{
	    printf("InitVideo2: vmode is NULL\n");
	    return false;
	}
	// Allocate framebuffers from MEM1 arena (not malloc heap — never free() them).
	xfb[0] = (u32 *) SYS_AllocateFramebuffer (vmode);
	xfb[1] = (u32 *) SYS_AllocateFramebuffer (vmode);
	if(!xfb[0] || !xfb[1])
	{
	    printf("InitVideo2: SYS_AllocateFramebuffer failed (%p, %p)\n", xfb[0], xfb[1]);
        xfb[0] = xfb[1] = NULL;
	    return false;
	}
	DCFlushRange(xfb[0], VIDEO_GetFrameBufferSize(vmode));
	DCFlushRange(xfb[1], VIDEO_GetFrameBufferSize(vmode));
	xfb[0] = (u32 *) MEM_K0_TO_K1 (xfb[0]);
	xfb[1] = (u32 *) MEM_K0_TO_K1 (xfb[1]);

	// Clear framebuffers
	VIDEO_ClearFrameBuffer (vmode, xfb[0], COLOR_BLACK);
	VIDEO_ClearFrameBuffer (vmode, xfb[1], COLOR_BLACK);
	VIDEO_SetNextFramebuffer (xfb[0]);

	VIDEO_SetBlack (FALSE);
	VIDEO_Flush ();
	VIDEO_WaitVSync();
	if (vmode->viTVMode & VI_NON_INTERLACE)
		VIDEO_WaitVSync();
	else
		while (VIDEO_GetNextField())
			VIDEO_WaitVSync();

	// Initialize GX
	GXColor background = { 0, 0, 0, 0xff };
	gp_fifo=(unsigned char *)memalign(32,DEFAULT_FIFO_SIZE);
	if(!gp_fifo)
	{
	    printf("InitVideo2: gp_fifo memalign failed (%d bytes)\n", DEFAULT_FIFO_SIZE);
	    // Do not call GX_Init with NULL; leave GX uninitialized and return early
	    return false;
	}
	memset (gp_fifo, 0, DEFAULT_FIFO_SIZE);
	DCFlushRange(gp_fifo, DEFAULT_FIFO_SIZE);
	GX_Init (gp_fifo, DEFAULT_FIFO_SIZE);
    gxReady = true;
	GX_SetCopyClear (background, 0x00ffffff);
	GX_SetDispCopyGamma (GX_GM_1_0);
	GX_SetCullMode (GX_CULL_NONE);
	GX_SetViewport(0,0,vmode->fbWidth,vmode->efbHeight,0,1);
	GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
	GX_SetAlphaUpdate(GX_TRUE);
	f32 yscale = GX_GetYScaleFactor(vmode->efbHeight,vmode->xfbHeight);
	u32 xfbHeight = GX_SetDispCopyYScale(yscale);
	GX_SetScissor(0,0,vmode->fbWidth,vmode->efbHeight);
	GX_SetDispCopySrc(0,0,vmode->fbWidth,vmode->efbHeight);
	GX_SetDispCopyDst(vmode->fbWidth,xfbHeight);
	GX_SetCopyFilter(vmode->aa,vmode->sample_pattern,g_deflicker ? GX_TRUE : GX_FALSE,vmode->vfilter);
	GX_SetFieldMode(vmode->field_rendering,((vmode->viHeight==2*vmode->xfbHeight)?GX_ENABLE:GX_DISABLE));

	// Flush VI explicitly from thread context in Menu_Render() after GX_DrawDone(),
	// rather than calling VIDEO_Flush() inside the PE FINISH interrupt handler.
	GX_SetDrawDoneCallback(NULL);
	GX_Flush();

	videoScreenshot = (u8 *)memalign(32, vmode->fbWidth * vmode->efbHeight * 4);
	if(!videoScreenshot)
	{
	    printf("InitVideo2: videoScreenshot memalign failed (%d bytes)\n", vmode->fbWidth * vmode->efbHeight * 4);
	    // Non-fatal: screenshot feature will be disabled, but GX remains valid
	}
    return true;
}

}
