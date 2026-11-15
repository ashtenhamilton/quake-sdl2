// The sound device on SDL2.
//
// id's mixer writes ahead into a ring of samples and asks how far the device
// has played. SDL calls back on its own thread for more; the callback copies
// the next stretch of the ring and moves the play position on.

#include <stdlib.h>

#include <SDL.h>

#include "quakedef.h"

static dma_t		the_shm;
static qboolean		snd_inited;
static int			ring_bytes;		// size of the ring
static volatile int	play_byte;		// where the device has read to

static void FillDevice (void *userdata, Uint8 *stream, int len)
{
	int		pos, chunk;

	if (!snd_inited)
	{
		memset (stream, 0, len);
		return;
	}
	pos = play_byte;
	while (len > 0)
	{
		chunk = ring_bytes - pos;
		if (chunk > len)
			chunk = len;
		memcpy (stream, the_shm.buffer + pos, chunk);
		stream += chunk;
		len -= chunk;
		pos += chunk;
		if (pos >= ring_bytes)
			pos = 0;
	}
	play_byte = pos;
}

qboolean SNDDMA_Init (void)
{
	SDL_AudioSpec	want;
	int				i, speed;

	snd_inited = false;
	if (SDL_InitSubSystem (SDL_INIT_AUDIO) < 0)
	{
		Con_Printf ("Could not start SDL audio: %s\n", SDL_GetError());
		return false;
	}

	speed = 11025;	// the rate Quake's own sounds were recorded at
	if ((i = COM_CheckParm("-sndspeed")) != 0)
		speed = atoi(com_argv[i+1]);

	memset (&want, 0, sizeof(want));
	want.freq = speed;
	want.format = AUDIO_S16SYS;
	want.channels = 2;
	want.samples = speed <= 11025 ? 256 : (speed <= 22050 ? 512 : 1024);
	want.callback = FillDevice;
	// With no second argument SDL converts to whatever the device really wants.
	if (SDL_OpenAudio (&want, NULL) < 0)
	{
		Con_Printf ("Could not open the sound device: %s\n", SDL_GetError());
		SDL_QuitSubSystem (SDL_INIT_AUDIO);
		return false;
	}

	shm = &the_shm;
	shm->splitbuffer = 0;
	shm->samplebits = 16;
	shm->speed = speed;
	shm->channels = 2;
	shm->samples = 32768;	// counted singly, left and right; must be a power of two
	shm->samplepos = 0;
	shm->submission_chunk = 1;
	ring_bytes = shm->samples * (shm->samplebits / 8);
	shm->buffer = calloc (1, ring_bytes);
	if (!shm->buffer)
	{
		SDL_CloseAudio ();
		SDL_QuitSubSystem (SDL_INIT_AUDIO);
		shm = NULL;
		return false;
	}
	play_byte = 0;

	snd_inited = true;
	SDL_PauseAudio (0);
	Con_Printf ("Sound: %d Hz, 16 bit, stereo\n", speed);
	return true;
}

// The play position, in single samples from the start of the ring.
int SNDDMA_GetDMAPos (void)
{
	if (!snd_inited)
		return 0;
	the_shm.samplepos = play_byte / (the_shm.samplebits / 8);
	return the_shm.samplepos;
}

// The mixer has already let go of shm by the time this is called.
void SNDDMA_Shutdown (void)
{
	if (!snd_inited)
		return;
	snd_inited = false;
	SDL_CloseAudio ();
	SDL_QuitSubSystem (SDL_INIT_AUDIO);
	free (the_shm.buffer);
	the_shm.buffer = NULL;
}

// The mixer writes straight into the ring, so there is nothing to hand over.
void SNDDMA_Submit (void)
{
}
