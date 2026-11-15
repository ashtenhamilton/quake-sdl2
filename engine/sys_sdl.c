// The system layer on SDL2: files, the clock, errors, and main().

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#include <SDL.h>

#include "quakedef.h"

qboolean	isDedicated;

#define	MAX_HANDLES	32
static FILE	*sys_handles[MAX_HANDLES];

static int FreeHandle (void)
{
	int		i;

	for (i=1 ; i<MAX_HANDLES ; i++)
		if (!sys_handles[i])
			return i;
	Sys_Error ("out of file handles");
	return -1;
}

// Returns the length of the file, or -1 if it cannot be opened.
int Sys_FileOpenRead (char *path, int *hndl)
{
	FILE	*f;
	int		i, length;

	i = FreeHandle ();
	f = fopen (path, "rb");
	if (!f)
	{
		*hndl = -1;
		return -1;
	}
	sys_handles[i] = f;
	*hndl = i;
	fseek (f, 0, SEEK_END);
	length = (int)ftell (f);
	fseek (f, 0, SEEK_SET);
	return length;
}

int Sys_FileOpenWrite (char *path)
{
	FILE	*f;
	int		i;

	i = FreeHandle ();
	f = fopen (path, "wb");
	if (!f)
		Sys_Error ("Error opening %s: %s", path, strerror(errno));
	sys_handles[i] = f;
	return i;
}

void Sys_FileClose (int handle)
{
	if (handle <= 0 || handle >= MAX_HANDLES || !sys_handles[handle])
		return;
	fclose (sys_handles[handle]);
	sys_handles[handle] = NULL;
}

void Sys_FileSeek (int handle, int position)
{
	fseek (sys_handles[handle], position, SEEK_SET);
}

int Sys_FileRead (int handle, void *dest, int count)
{
	return (int)fread (dest, 1, count, sys_handles[handle]);
}

int Sys_FileWrite (int handle, void *data, int count)
{
	return (int)fwrite (data, 1, count, sys_handles[handle]);
}

// -1 if the file is not there.
int Sys_FileTime (char *path)
{
	struct stat	buf;

	if (stat (path, &buf) == -1)
		return -1;
	return (int)buf.st_mtime;
}

void Sys_mkdir (char *path)
{
	mkdir (path, 0777);
}

void Sys_DebugLog (char *file, char *fmt, ...)
{
	va_list	argptr;
	FILE	*f;

	f = fopen (file, "a");
	if (!f)
		return;
	va_start (argptr, fmt);
	vfprintf (f, fmt, argptr);
	va_end (argptr);
	fclose (f);
}

void Sys_Printf (char *fmt, ...)
{
	va_list	argptr;

	va_start (argptr, fmt);
	vprintf (fmt, argptr);
	va_end (argptr);
	fflush (stdout);
}

void Sys_Error (char *error, ...)
{
	va_list	argptr;
	char	text[1024];

	va_start (argptr, error);
	vsnprintf (text, sizeof(text), error, argptr);
	va_end (argptr);
	fprintf (stderr, "Error: %s\n", text);

	Host_Shutdown ();
	SDL_Quit ();
	exit (1);
}

void Sys_Quit (void)
{
	Host_Shutdown ();
	SDL_Quit ();
	exit (0);
}

double Sys_FloatTime (void)
{
	static Uint64	base;
	Uint64			now;

	now = SDL_GetPerformanceCounter ();
	if (!base)
		base = now;
	return (double)(now - base) / (double)SDL_GetPerformanceFrequency ();
}

char *Sys_ConsoleInput (void)
{
	return NULL;
}

void Sys_Sleep (void)
{
	SDL_Delay (1);
}

// These served the 1996 assembly code, which is not built.
void Sys_HighFPPrecision (void) {}
void Sys_LowFPPrecision (void) {}
void Sys_SetFPCW (void) {}
void Sys_MakeCodeWriteable (unsigned long startaddr, unsigned long length) {}

int main (int argc, char **argv)
{
	static quakeparms_t	parms;
	double				time, oldtime, newtime;
	int					megabytes, j;

	if (SDL_Init (SDL_INIT_TIMER) < 0)
	{
		fprintf (stderr, "SDL_Init failed: %s\n", SDL_GetError());
		return 1;
	}

	COM_InitArgv (argc, argv);
	parms.argc = com_argc;
	parms.argv = com_argv;
	parms.basedir = ".";

	megabytes = 128;
	j = COM_CheckParm ("-mem");
	if (j && j < com_argc-1)
		megabytes = atoi (com_argv[j+1]);
	parms.memsize = megabytes * 1024 * 1024;
	parms.membase = malloc (parms.memsize);
	if (!parms.membase)
	{
		fprintf (stderr, "could not allocate %d megabytes\n", megabytes);
		return 1;
	}

	Host_Init (&parms);

	oldtime = Sys_FloatTime ();
	while (1)
	{
		newtime = Sys_FloatTime ();
		time = newtime - oldtime;
		oldtime = newtime;
		Host_Frame (time);
	}
	return 0;
}
