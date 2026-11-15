// The window and its OpenGL context on SDL2, for id's OpenGL renderer.
// It takes the place of id's gl_vidlinuxglx.c and provides what that did.

#include <math.h>

#include <SDL.h>

#include "quakedef.h"

#define WARP_WIDTH		320
#define WARP_HEIGHT		200

static SDL_Window		*vid_window;
static SDL_GLContext	vid_context;
static int				scr_width, scr_height;
static float			vid_gamma = 1.0;

unsigned short	d_8to16table[256];
unsigned		d_8to24table[256];
unsigned char	d_15to8table[65536];	// only for 8-bit textures, which are not used

cvar_t	vid_mode = {"vid_mode","0",false};
// Off: the trick saved clearing the depth buffer on 1997 cards by never
// clearing it at all, which today's drivers need not honour.
cvar_t	gl_ztrick = {"gl_ztrick","0"};

int		texture_mode = GL_LINEAR;
int		texture_extension_number = 1;
float	gldepthmin, gldepthmax;

const char *gl_vendor;
const char *gl_renderer;
const char *gl_version;
const char *gl_extensions;

qboolean	isPermedia = false;
qboolean	gl_mtexable = false;	// the 1997 SGIS multitexture path is left off
lpMTexFUNC	qglMTexCoord2fSGIS;
lpSelTexFUNC qglSelectTextureSGIS;

void (*vid_menudrawfn)(void);
void (*vid_menukeyfn)(int key);

// The software renderer drew the loading disc straight to the screen.
void D_BeginDirectRect (int x, int y, byte *pbitmap, int width, int height) {}
void D_EndDirectRect (int x, int y, int width, int height) {}

void VID_HandlePause (qboolean pause) {}

qboolean VID_Is8bit (void)
{
	return false;
}

void VID_Shutdown (void)
{
	if (vid_context)
		SDL_GL_DeleteContext (vid_context);
	if (vid_window)
		SDL_DestroyWindow (vid_window);
	vid_context = NULL;
	vid_window = NULL;
	SDL_QuitSubSystem (SDL_INIT_VIDEO);
}

// OpenGL has no palette to shift; id's renderer tints the view with a blend.
void VID_ShiftPalette (unsigned char *p) {}

// Quake's pictures are 8-bit; this is the table that turns them to RGBA.
void VID_SetPalette (unsigned char *palette)
{
	byte		*pal;
	unsigned	r, g, b;
	int			i;

	pal = palette;
	for (i=0 ; i<256 ; i++)
	{
		r = pal[0];
		g = pal[1];
		b = pal[2];
		pal += 3;
		d_8to24table[i] = (255u<<24) + (r<<0) + (g<<8) + (b<<16);
	}
	d_8to24table[255] &= 0xffffff;	// colour 255 is see-through
}

static void Check_Gamma (unsigned char *pal)
{
	float			f, inf;
	unsigned char	palette[768];
	int				i;

	if ((i = COM_CheckParm("-gamma")) == 0)
		vid_gamma = 0.7;	// id's default for cards other than 3dfx
	else
		vid_gamma = Q_atof(com_argv[i+1]);

	for (i=0 ; i<768 ; i++)
	{
		f = pow ( (pal[i]+1)/256.0 , vid_gamma );
		inf = f*255 + 0.5;
		if (inf < 0)
			inf = 0;
		if (inf > 255)
			inf = 255;
		palette[i] = inf;
	}
	memcpy (pal, palette, sizeof(palette));
}

static void GL_Init (void)
{
	gl_vendor = (const char *)glGetString (GL_VENDOR);
	Con_Printf ("GL_VENDOR: %s\n", gl_vendor);
	gl_renderer = (const char *)glGetString (GL_RENDERER);
	Con_Printf ("GL_RENDERER: %s\n", gl_renderer);
	gl_version = (const char *)glGetString (GL_VERSION);
	Con_Printf ("GL_VERSION: %s\n", gl_version);
	gl_extensions = (const char *)glGetString (GL_EXTENSIONS);

	glClearColor (1,0,0,0);
	glCullFace (GL_FRONT);
	glEnable (GL_TEXTURE_2D);

	glEnable (GL_ALPHA_TEST);
	glAlphaFunc (GL_GREATER, 0.666);

	glPolygonMode (GL_FRONT_AND_BACK, GL_FILL);
	glShadeModel (GL_FLAT);

	glTexParameterf (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameterf (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameterf (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	glTexParameterf (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

	glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glTexEnvf (GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
}

void GL_BeginRendering (int *x, int *y, int *width, int *height)
{
	*x = *y = 0;
	*width = scr_width;
	*height = scr_height;
}

void GL_EndRendering (void)
{
	SDL_GL_SwapWindow (vid_window);
}

void VID_Init (unsigned char *palette)
{
	int		i;
	int		width = 1280, height = 720;
	Uint32	flags;
	char	gldir[MAX_OSPATH];

	Cvar_RegisterVariable (&vid_mode);
	Cvar_RegisterVariable (&gl_ztrick);

	vid.maxwarpwidth = WARP_WIDTH;
	vid.maxwarpheight = WARP_HEIGHT;
	vid.colormap = host_colormap;
	vid.fullbright = 256 - LittleLong (*((int *)vid.colormap + 2048));

	if ((i = COM_CheckParm("-width")) != 0)
		width = atoi(com_argv[i+1]);
	if ((i = COM_CheckParm("-height")) != 0)
		height = atoi(com_argv[i+1]);

	// The console and menus are laid out on a smaller grid and scaled up.
	if ((i = COM_CheckParm("-conwidth")) != 0)
		vid.conwidth = Q_atoi(com_argv[i+1]);
	else
		vid.conwidth = 640;
	vid.conwidth &= 0xfff8;
	if (vid.conwidth < 320)
		vid.conwidth = 320;
	vid.conheight = vid.conwidth * height / width;
	if ((i = COM_CheckParm("-conheight")) != 0)
		vid.conheight = Q_atoi(com_argv[i+1]);
	if (vid.conheight < 200)
		vid.conheight = 200;

	if (SDL_InitSubSystem (SDL_INIT_VIDEO) < 0)
		Sys_Error ("Could not start SDL video: %s", SDL_GetError());

	// id's renderer is written to OpenGL 1.1, so ask for a context that still
	// has all of it.
	SDL_GL_SetAttribute (SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
	SDL_GL_SetAttribute (SDL_GL_DOUBLEBUFFER, 1);
	SDL_GL_SetAttribute (SDL_GL_DEPTH_SIZE, 24);

	flags = SDL_WINDOW_OPENGL;
	if (COM_CheckParm("-fullscreen"))
		flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
	vid_window = SDL_CreateWindow ("Quake", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
		width, height, flags);
	if (!vid_window)
		Sys_Error ("Could not open a window: %s", SDL_GetError());
	vid_context = SDL_GL_CreateContext (vid_window);
	if (!vid_context)
		Sys_Error ("Could not make an OpenGL context: %s", SDL_GetError());
	SDL_GL_SetSwapInterval (COM_CheckParm("-novsync") ? 0 : 1);
	SDL_GL_GetDrawableSize (vid_window, &width, &height);

	scr_width = width;
	scr_height = height;
	if (vid.conheight > height)
		vid.conheight = height;
	if (vid.conwidth > width)
		vid.conwidth = width;
	vid.width = vid.conwidth;
	vid.height = vid.conheight;
	vid.aspect = ((float)vid.height / (float)vid.width) * (320.0 / 240.0);
	vid.numpages = 2;

	GL_Init ();

	// The renderer keeps its built model meshes here.
	snprintf (gldir, sizeof(gldir), "%s/glquake", com_gamedir);
	Sys_mkdir (gldir);

	Check_Gamma (palette);
	VID_SetPalette (palette);

	Con_SafePrintf ("Video mode %dx%d initialized.\n", width, height);
	vid.recalc_refdef = 1;
}
