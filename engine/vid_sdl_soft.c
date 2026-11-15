// The window on SDL2 for id's software renderer.
//
// The renderer draws 8-bit pictures into a buffer of ours. Each frame that
// buffer is turned to 32-bit colour through Quake's palette and handed to SDL,
// which stretches it to the window.

#include <stdlib.h>

#include <SDL.h>

#include "quakedef.h"
#include "d_local.h"

static SDL_Window	*vid_window;
static SDL_Renderer	*vid_renderer;
static SDL_Texture	*vid_texture;

static byte			*vid_buffer;	// width x height, one byte a pixel
static short		*vid_zbuffer;
static byte			*vid_surfcache;
static Uint32		*vid_rgb;		// the same picture in 32-bit colour
static Uint32		vid_palette[256];

unsigned short	d_8to16table[256];
unsigned		d_8to24table[256];

void (*vid_menudrawfn)(void);
void (*vid_menukeyfn)(int key);

// id drew the loading disc straight to the screen; here it is left out.
void D_BeginDirectRect (int x, int y, byte *pbitmap, int width, int height) {}
void D_EndDirectRect (int x, int y, int width, int height) {}

void VID_HandlePause (qboolean pause) {}

void VID_SetPalette (unsigned char *palette)
{
	int		i;

	for (i=0 ; i<256 ; i++)
	{
		vid_palette[i] = 0xff000000u | ((Uint32)palette[i*3] << 16)
			| ((Uint32)palette[i*3+1] << 8) | (Uint32)palette[i*3+2];
		d_8to24table[i] = vid_palette[i];
	}
}

// The software renderer flashes the screen by changing the palette.
void VID_ShiftPalette (unsigned char *palette)
{
	VID_SetPalette (palette);
}

void VID_Shutdown (void)
{
	if (vid_texture)
		SDL_DestroyTexture (vid_texture);
	if (vid_renderer)
		SDL_DestroyRenderer (vid_renderer);
	if (vid_window)
		SDL_DestroyWindow (vid_window);
	vid_texture = NULL;
	vid_renderer = NULL;
	vid_window = NULL;
	SDL_QuitSubSystem (SDL_INIT_VIDEO);
}

void VID_Init (unsigned char *palette)
{
	int		i, width = 640, height = 480, scale = 2;
	int		cachesize;
	Uint32	flags;

	if ((i = COM_CheckParm("-width")) != 0)
		width = atoi(com_argv[i+1]);
	if ((i = COM_CheckParm("-height")) != 0)
		height = atoi(com_argv[i+1]);
	if ((i = COM_CheckParm("-scale")) != 0)
		scale = atoi(com_argv[i+1]);
	// The renderer's own tables stop at these sizes.
	if (width > MAXWIDTH)
		width = MAXWIDTH;
	if (height > MAXHEIGHT)
		height = MAXHEIGHT;
	if (width < 320)
		width = 320;
	if (height < 200)
		height = 200;
	width &= ~7;
	if (scale < 1)
		scale = 1;

	if (SDL_InitSubSystem (SDL_INIT_VIDEO) < 0)
		Sys_Error ("Could not start SDL video: %s", SDL_GetError());

	flags = 0;
	if (COM_CheckParm("-fullscreen"))
		flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
	vid_window = SDL_CreateWindow ("Quake (software)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
		width * scale, height * scale, flags);
	if (!vid_window)
		Sys_Error ("Could not open a window: %s", SDL_GetError());
	vid_renderer = SDL_CreateRenderer (vid_window, -1,
		COM_CheckParm("-novsync") ? 0 : SDL_RENDERER_PRESENTVSYNC);
	if (!vid_renderer)
		Sys_Error ("Could not make an SDL renderer: %s", SDL_GetError());
	SDL_SetHint (SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
	SDL_RenderSetLogicalSize (vid_renderer, width, height);
	vid_texture = SDL_CreateTexture (vid_renderer, SDL_PIXELFORMAT_ARGB8888,
		SDL_TEXTUREACCESS_STREAMING, width, height);
	if (!vid_texture)
		Sys_Error ("Could not make the screen texture: %s", SDL_GetError());

	vid_buffer = calloc (width * height, 1);
	vid_zbuffer = calloc (width * height, sizeof(short));
	vid_rgb = calloc (width * height, sizeof(Uint32));
	cachesize = D_SurfaceCacheForRes (width, height);
	vid_surfcache = calloc (cachesize, 1);
	if (!vid_buffer || !vid_zbuffer || !vid_rgb || !vid_surfcache)
		Sys_Error ("Not enough memory for a %dx%d screen", width, height);

	vid.width = vid.conwidth = width;
	vid.height = vid.conheight = height;
	vid.maxwarpwidth = WARP_WIDTH;
	vid.maxwarpheight = WARP_HEIGHT;
	vid.aspect = ((float)vid.height / (float)vid.width) * (320.0 / 240.0);
	vid.numpages = 1;
	vid.colormap = host_colormap;
	vid.fullbright = 256 - LittleLong (*((int *)vid.colormap + 2048));
	vid.buffer = vid.conbuffer = vid_buffer;
	vid.rowbytes = vid.conrowbytes = width;
	vid.direct = NULL;

	d_pzbuffer = vid_zbuffer;
	D_InitCaches (vid_surfcache, cachesize);

	VID_SetPalette (palette);
	Con_SafePrintf ("Video mode %dx%d initialized.\n", width, height);
	vid.recalc_refdef = 1;
}

// Called by the renderer when a frame is finished.
void VID_Update (vrect_t *rects)
{
	int		i, count;

	count = vid.width * vid.height;
	for (i=0 ; i<count ; i++)
		vid_rgb[i] = vid_palette[vid_buffer[i]];

	SDL_UpdateTexture (vid_texture, NULL, vid_rgb, vid.width * (int)sizeof(Uint32));
	SDL_RenderClear (vid_renderer);
	SDL_RenderCopy (vid_renderer, vid_texture, NULL, NULL);
	SDL_RenderPresent (vid_renderer);
}
