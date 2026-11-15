// Keyboard and mouse on SDL2.

#include <SDL.h>

#include "quakedef.h"

static cvar_t	in_mouse = {"in_mouse", "1", false};
static cvar_t	m_filter = {"m_filter", "0"};

static qboolean	mouse_grabbed;
static int		mx, my;
static int		old_mouse_x, old_mouse_y;

static int TranslateKey (SDL_Keycode sym)
{
	switch (sym)
	{
	case SDLK_TAB:			return K_TAB;
	case SDLK_RETURN:
	case SDLK_KP_ENTER:		return K_ENTER;
	case SDLK_ESCAPE:		return K_ESCAPE;
	case SDLK_SPACE:		return K_SPACE;
	case SDLK_BACKSPACE:	return K_BACKSPACE;
	case SDLK_UP:			return K_UPARROW;
	case SDLK_DOWN:			return K_DOWNARROW;
	case SDLK_LEFT:			return K_LEFTARROW;
	case SDLK_RIGHT:		return K_RIGHTARROW;
	case SDLK_LALT:
	case SDLK_RALT:			return K_ALT;
	case SDLK_LCTRL:
	case SDLK_RCTRL:		return K_CTRL;
	case SDLK_LSHIFT:
	case SDLK_RSHIFT:		return K_SHIFT;
	case SDLK_F1:			return K_F1;
	case SDLK_F2:			return K_F2;
	case SDLK_F3:			return K_F3;
	case SDLK_F4:			return K_F4;
	case SDLK_F5:			return K_F5;
	case SDLK_F6:			return K_F6;
	case SDLK_F7:			return K_F7;
	case SDLK_F8:			return K_F8;
	case SDLK_F9:			return K_F9;
	case SDLK_F10:			return K_F10;
	case SDLK_F11:			return K_F11;
	case SDLK_F12:			return K_F12;
	case SDLK_INSERT:		return K_INS;
	case SDLK_DELETE:		return K_DEL;
	case SDLK_PAGEDOWN:		return K_PGDN;
	case SDLK_PAGEUP:		return K_PGUP;
	case SDLK_HOME:			return K_HOME;
	case SDLK_END:			return K_END;
	case SDLK_PAUSE:		return K_PAUSE;
	default:
		break;
	}
	// Quake's keys are lower-case ASCII; shifting is done by its own tables.
	if (sym >= 32 && sym < 127)
		return (int)sym;
	return 0;
}

// The mouse is ours only while the game itself has the keyboard: with the
// console or a menu up it goes back to the desktop.
static void UpdateGrab (void)
{
	qboolean	want;

	want = in_mouse.value && key_dest == key_game && SDL_GetKeyboardFocus () != NULL;
	if (want == mouse_grabbed)
		return;
	SDL_SetRelativeMouseMode (want ? SDL_TRUE : SDL_FALSE);
	mouse_grabbed = want;
	mx = my = 0;
}

void Sys_SendKeyEvents (void)
{
	SDL_Event	event;
	int			key;

	while (SDL_PollEvent (&event))
	{
		switch (event.type)
		{
		case SDL_QUIT:
			CL_Disconnect ();
			Host_ShutdownServer (false);
			Sys_Quit ();
			break;

		case SDL_KEYDOWN:
		case SDL_KEYUP:
			key = TranslateKey (event.key.keysym.sym);
			if (key)
				Key_Event (key, event.type == SDL_KEYDOWN);
			break;

		case SDL_MOUSEBUTTONDOWN:
		case SDL_MOUSEBUTTONUP:
			key = 0;
			if (event.button.button == SDL_BUTTON_LEFT)
				key = K_MOUSE1;
			else if (event.button.button == SDL_BUTTON_RIGHT)
				key = K_MOUSE2;
			else if (event.button.button == SDL_BUTTON_MIDDLE)
				key = K_MOUSE3;
			if (key && mouse_grabbed)
				Key_Event (key, event.type == SDL_MOUSEBUTTONDOWN);
			break;

		case SDL_MOUSEWHEEL:
			if (event.wheel.y)
			{
				key = event.wheel.y > 0 ? K_MWHEELUP : K_MWHEELDOWN;
				Key_Event (key, true);
				Key_Event (key, false);
			}
			break;

		case SDL_MOUSEMOTION:
			if (mouse_grabbed)
			{
				mx += event.motion.xrel;
				my += event.motion.yrel;
			}
			break;

		default:
			break;
		}
	}
	UpdateGrab ();
}

void IN_Init (void)
{
	Cvar_RegisterVariable (&in_mouse);
	Cvar_RegisterVariable (&m_filter);
	if (COM_CheckParm ("-nomouse"))
		Cvar_SetValue ("in_mouse", 0);
}

void IN_Shutdown (void)
{
	if (mouse_grabbed)
		SDL_SetRelativeMouseMode (SDL_FALSE);
	mouse_grabbed = false;
}

void IN_Commands (void)
{
}

// Turns this frame's mouse travel into looking and moving, as id's drivers do.
void IN_Move (usercmd_t *cmd)
{
	float	x, y;

	if (!mouse_grabbed)
		return;

	x = mx;
	y = my;
	if (m_filter.value)
	{
		x = (mx + old_mouse_x) * 0.5;
		y = (my + old_mouse_y) * 0.5;
	}
	old_mouse_x = mx;
	old_mouse_y = my;
	mx = my = 0;

	x *= sensitivity.value;
	y *= sensitivity.value;

	if ( (in_strafe.state & 1) || (lookstrafe.value && (in_mlook.state & 1) ))
		cmd->sidemove += m_side.value * x;
	else
		cl.viewangles[YAW] -= m_yaw.value * x;

	if (in_mlook.state & 1)
		V_StopPitchDrift ();

	if ( (in_mlook.state & 1) && !(in_strafe.state & 1))
	{
		cl.viewangles[PITCH] += m_pitch.value * y;
		if (cl.viewangles[PITCH] > 80)
			cl.viewangles[PITCH] = 80;
		if (cl.viewangles[PITCH] < -70)
			cl.viewangles[PITCH] = -70;
	}
	else
	{
		if ((in_strafe.state & 1) && noclip_anglehack)
			cmd->upmove -= m_forward.value * y;
		else
			cmd->forwardmove -= m_forward.value * y;
	}
}
