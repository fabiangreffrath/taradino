/*
Copyright (C) 1994-1995 Apogee Software, Ltd.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/
#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>
#include "modexlib.h"

#include "rt_main.h"
#include "rt_def.h"
#include "rt_in.h"
#include "isr.h"
#include "rt_util.h"
#include "rt_cfg.h"
#include "rt_msg.h"
#include "rt_playr.h"
#include "rt_net.h"
#include "rt_com.h"
#include "rt_cfg.h"
#include "keyb.h"

#define MAXMESSAGELENGTH (COM_MAXTEXTSTRINGLENGTH - 1)

//****************************************************************************
//
// DEFINES
//
//****************************************************************************

//****************************************************************************
//
// GLOBALS
//
//****************************************************************************]

//
// Used by menu routines that need to wait for a button release.
// Sometimes the mouse driver misses an interrupt, so you can't wait for
// a button to be released.  Instead, you must ignore any buttons that
// are pressed.
//
int IgnoreMouse = 0;

// configuration variables
//
boolean MousePresent;

//    Global variables
//
boolean Paused;
static int lastscan;

int LastLetter = 0;
char LetterQueue[MAXLETTERS];
ModemMessage RTMSG;

// A key is down while it is held, and pressed until the game consumes it.
static boolean keypressed[MAXKEYBOARDSCAN];
static boolean keydown[MAXKEYBOARDSCAN];
static boolean keyhit[MAXKEYBOARDSCAN];
static SDL_Keycode keycodes[MAXKEYBOARDSCAN];

// Key presses and typed characters which have not been read yet.
static keyinput_t keyqueue[KEYQMAX];
static int keyhead, keytail;

// The key which types the next character, sc_None if it has no DOS scan code.
static int typingkey;

static SDL_Gamepad *gamepad = NULL;
static unsigned short sdl_mouse_button_mask = 0;
static int sdl_mouse_grabbed = 0;
extern boolean sdl_fullscreen;

//****************************************************************************
//
// LOCALS
//
//****************************************************************************]

// DOS scan codes by SDL scan code, keys without an entry are ignored.
static const int scancode_translate_table[] = {
	[SDL_SCANCODE_A] = sc_A,
	[SDL_SCANCODE_B] = sc_B,
	[SDL_SCANCODE_C] = sc_C,
	[SDL_SCANCODE_D] = sc_D,
	[SDL_SCANCODE_E] = sc_E,
	[SDL_SCANCODE_F] = sc_F,
	[SDL_SCANCODE_G] = sc_G,
	[SDL_SCANCODE_H] = sc_H,
	[SDL_SCANCODE_I] = sc_I,
	[SDL_SCANCODE_J] = sc_J,
	[SDL_SCANCODE_K] = sc_K,
	[SDL_SCANCODE_L] = sc_L,
	[SDL_SCANCODE_M] = sc_M,
	[SDL_SCANCODE_N] = sc_N,
	[SDL_SCANCODE_O] = sc_O,
	[SDL_SCANCODE_P] = sc_P,
	[SDL_SCANCODE_Q] = sc_Q,
	[SDL_SCANCODE_R] = sc_R,
	[SDL_SCANCODE_S] = sc_S,
	[SDL_SCANCODE_T] = sc_T,
	[SDL_SCANCODE_U] = sc_U,
	[SDL_SCANCODE_V] = sc_V,
	[SDL_SCANCODE_W] = sc_W,
	[SDL_SCANCODE_X] = sc_X,
	[SDL_SCANCODE_Y] = sc_Y,
	[SDL_SCANCODE_Z] = sc_Z,
	[SDL_SCANCODE_1] = sc_1,
	[SDL_SCANCODE_2] = sc_2,
	[SDL_SCANCODE_3] = sc_3,
	[SDL_SCANCODE_4] = sc_4,
	[SDL_SCANCODE_5] = sc_5,
	[SDL_SCANCODE_6] = sc_6,
	[SDL_SCANCODE_7] = sc_7,
	[SDL_SCANCODE_8] = sc_8,
	[SDL_SCANCODE_9] = sc_9,
	[SDL_SCANCODE_0] = sc_0,
	[SDL_SCANCODE_RETURN] = sc_Return,
	[SDL_SCANCODE_ESCAPE] = sc_Escape,
	[SDL_SCANCODE_BACKSPACE] = sc_BackSpace,
	[SDL_SCANCODE_TAB] = sc_Tab,
	[SDL_SCANCODE_SPACE] = sc_Space,
	[SDL_SCANCODE_MINUS] = sc_Minus,
	[SDL_SCANCODE_EQUALS] = sc_Equals,
	[SDL_SCANCODE_LEFTBRACKET] = sc_OpenBracket,
	[SDL_SCANCODE_RIGHTBRACKET] = sc_CloseBracket,
	[SDL_SCANCODE_BACKSLASH] = 0x2B,
	[SDL_SCANCODE_SEMICOLON] = 0x27,
	[SDL_SCANCODE_APOSTROPHE] = 0x28,
	[SDL_SCANCODE_GRAVE] = 0x29,
	[SDL_SCANCODE_COMMA] = sc_Comma,
	[SDL_SCANCODE_PERIOD] = sc_Period,
	[SDL_SCANCODE_SLASH] = 0x35,
	[SDL_SCANCODE_CAPSLOCK] = sc_CapsLock,
	[SDL_SCANCODE_F1] = sc_F1,
	[SDL_SCANCODE_F2] = sc_F2,
	[SDL_SCANCODE_F3] = sc_F3,
	[SDL_SCANCODE_F4] = sc_F4,
	[SDL_SCANCODE_F5] = sc_F5,
	[SDL_SCANCODE_F6] = sc_F6,
	[SDL_SCANCODE_F7] = sc_F7,
	[SDL_SCANCODE_F8] = sc_F8,
	[SDL_SCANCODE_F9] = sc_F9,
	[SDL_SCANCODE_F10] = sc_F10,
	[SDL_SCANCODE_F11] = sc_F11,
	[SDL_SCANCODE_F12] = sc_F12,
	[SDL_SCANCODE_PRINTSCREEN] = sc_PrintScreen,
	[SDL_SCANCODE_SCROLLLOCK] = 0x46,
	[SDL_SCANCODE_PAUSE] = sc_Pause,
	[SDL_SCANCODE_INSERT] = sc_Insert,
	[SDL_SCANCODE_HOME] = sc_Home,
	[SDL_SCANCODE_PAGEUP] = sc_PgUp,
	[SDL_SCANCODE_DELETE] = sc_Delete,
	[SDL_SCANCODE_END] = sc_End,
	[SDL_SCANCODE_PAGEDOWN] = sc_PgDn,
	[SDL_SCANCODE_RIGHT] = sc_RightArrow,
	[SDL_SCANCODE_LEFT] = sc_LeftArrow,
	[SDL_SCANCODE_DOWN] = sc_DownArrow,
	[SDL_SCANCODE_UP] = sc_UpArrow,
	[SDL_SCANCODE_NUMLOCKCLEAR] = 0x45,
	[SDL_SCANCODE_KP_DIVIDE] = 0x35,
	[SDL_SCANCODE_KP_MULTIPLY] = 0x37,
	[SDL_SCANCODE_KP_MINUS] = sc_Minus,
	[SDL_SCANCODE_KP_PLUS] = sc_Plus,
	[SDL_SCANCODE_KP_ENTER] = sc_Return,
	[SDL_SCANCODE_KP_1] = sc_End,
	[SDL_SCANCODE_KP_2] = sc_DownArrow,
	[SDL_SCANCODE_KP_3] = sc_PgDn,
	[SDL_SCANCODE_KP_4] = sc_LeftArrow,
	[SDL_SCANCODE_KP_5] = 0x4c,
	[SDL_SCANCODE_KP_6] = sc_RightArrow,
	[SDL_SCANCODE_KP_7] = sc_Home,
	[SDL_SCANCODE_KP_8] = sc_UpArrow,
	[SDL_SCANCODE_KP_9] = sc_PgUp,
	[SDL_SCANCODE_KP_0] = sc_Insert,
	[SDL_SCANCODE_KP_PERIOD] = sc_Period,
	[SDL_SCANCODE_NONUSBACKSLASH] = sc_LessGreater,
	[SDL_SCANCODE_KP_EQUALS] = sc_Equals,
	[SDL_SCANCODE_F13] = sc_F13,
	[SDL_SCANCODE_F14] = sc_F14,
	[SDL_SCANCODE_LCTRL] = sc_Control,
	[SDL_SCANCODE_RCTRL] = sc_Control,
	[SDL_SCANCODE_LSHIFT] = sc_LShift,
	[SDL_SCANCODE_RSHIFT] = sc_RShift,
	[SDL_SCANCODE_LALT] = sc_Alt,
	[SDL_SCANCODE_RALT] = sc_Alt,
};

static int GetScancode(const int scancode)
{
	if (scancode >= 0 && scancode < arrlen(scancode_translate_table))
		return scancode_translate_table[scancode];

	return 0;
}

// Return the character on a key in the current keyboard layout, or 0 if it has
// no printable ASCII character.
char IN_GetKeyChar(int scancode)
{
	for (int i = 0; i < arrlen(scancode_translate_table); i++)
	{
		if (scancode_translate_table[i] == scancode)
		{
			const SDL_Keycode key =
				SDL_GetKeyFromScancode(i, SDL_KMOD_NONE, false);

			return (key > ' ' && key <= '~') ? toupper(key) : 0;
		}
	}

	return 0;
}

// Return the layout dependent keycode of the last press of a key.
SDL_Keycode IN_Keycode(int scancode)
{
	return keycodes[scancode];
}

boolean IN_KeycodePressed(SDL_Keycode key)
{
	for (int i = 0; i < MAXKEYBOARDSCAN; i++)
	{
		if (keypressed[i] && keycodes[i] == key)
			return true;
	}

	return false;
}

// Text input is only enabled while the typed text is visible.
void IN_StartTextInput(void)
{
	SDL_StartTextInput(VL_GetVideoWindow());
}

void IN_StopTextInput(void)
{
	SDL_StopTextInput(VL_GetVideoWindow());
}

static boolean IN_Started;

static Direction DirTable[] = // Quick lookup for total direction
	{ dir_NorthWest, dir_North,		dir_NorthEast, dir_West,	 dir_None,
	  dir_East,		 dir_SouthWest, dir_South,	   dir_SouthEast };

static char *ParmStrings[] = { "nojoys", "nomouse", NULL };

static int sdl_mouse_button_filter(SDL_Event const *event)
{
	/*
	 * What DOS games expect:
	 *  0	left button pressed if 1
	 *  1	right button pressed if 1
	 *  2	middle button pressed if 1
	 *
	 *   (That is, this is what Int 33h (AX=0x05) returns...)
	 */

	const SDL_MouseButtonFlags bmask = SDL_GetMouseState(NULL, NULL);
	sdl_mouse_button_mask = 0; /* this is a static var. */
	if (bmask & SDL_BUTTON_LMASK)
		sdl_mouse_button_mask |= 1;
	if (bmask & SDL_BUTTON_RMASK)
		sdl_mouse_button_mask |= 2;
	if (bmask & SDL_BUTTON_MMASK)
		sdl_mouse_button_mask |= 4;
	return (0);
} /* sdl_mouse_up_filter */

// Append to the input queue, dropping the oldest entry if it is full.
static void PushInput(const int scan, const SDL_Scancode physical,
					  const char ch)
{
	keyqueue[keytail] = (keyinput_t){ scan, physical, ch };
	keytail = (keytail + 1) & (KEYQMAX - 1);

	if (keytail == keyhead)
		keyhead = (keyhead + 1) & (KEYQMAX - 1);
}

// Queue the printable ASCII characters of a text event, as the fonts have no
// others.
static void PushText(const char *text)
{
	for (; *text; text++)
	{
		if (*text >= ' ' && *text <= '~')
			PushInput(typingkey, SDL_SCANCODE_UNKNOWN, *text);
	}
}

// Hide a key from the game after the message input has used it.
static void SwallowKey(const int scancode)
{
	keypressed[scancode] = 0;
	keydown[scancode] = 0;
	keyhit[scancode] = false;
}

static int sdl_key_filter(const SDL_Event *event)
{
	int grab_mode = 0;

	if ((event->key.key == SDLK_G) && event->key.down &&
		(event->key.mod & SDL_KMOD_CTRL))
	{
		if (!sdl_fullscreen)
		{
			sdl_mouse_grabbed = ((sdl_mouse_grabbed) ? 0 : 1);
			if (sdl_mouse_grabbed)
				grab_mode = 1;
			SetShowCursor(!grab_mode);
		}
		return (0);
	} /* if */

	else if (((event->key.key == SDLK_RETURN) ||
			  (event->key.key == SDLK_KP_ENTER)) &&
			 event->key.down && (event->key.mod & SDL_KMOD_ALT))
	{
		ToggleFullScreen();
		return (0);
	} /* if */

	const int k = GetScancode(event->key.scancode);

	if (event->key.down)
		typingkey = k;

	if (!k) /* No DOS equivalent defined. */
		return (0);

	if (event->key.key == SDLK_SCROLLLOCK)
	{
		PanicPressed = true;
		return (0);
	}

	keypressed[k] = keydown[k] = event->key.down;

	if (!event->key.down)
		keyhit[k] = false;
	else if (!event->key.repeat)
		keyhit[k] = true;

	if (event->key.down)
	{
		lastscan = k;
		keycodes[k] = event->key.key;
		PushInput(k, event->key.scancode, 0);
	}

	return (0);
} /* sdl_key_filter */

static void OpenGamepad(void)
{
	int count = 0;
	SDL_JoystickID *const ids = SDL_GetGamepads(&count);

	for (int i = 0; !gamepad && i < count; i++)
		gamepad = SDL_OpenGamepad(ids[i]);

	SDL_free(ids);
}

// Start and the d-pad act like keys, so they also work in the menus.
static void GamepadKey(const SDL_GamepadButtonEvent *button)
{
	SDL_Event event;

	// releases still pass, so no key gets stuck when disabling in the menu
	if (!gamepadenabled && button->down)
		return;

	SDL_zero(event);

	switch (button->button)
	{
		case SDL_GAMEPAD_BUTTON_START:
			event.key.scancode = SDL_SCANCODE_ESCAPE;
			break;
		case SDL_GAMEPAD_BUTTON_DPAD_UP:
			event.key.scancode = SDL_SCANCODE_UP;
			break;
		case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
			event.key.scancode = SDL_SCANCODE_DOWN;
			break;
		case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
			event.key.scancode = SDL_SCANCODE_LEFT;
			break;
		case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
			event.key.scancode = SDL_SCANCODE_RIGHT;
			break;
		default:
			return;
	}

	event.type = button->down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	event.key.down = button->down;
	sdl_key_filter(&event);
}

// map mouse wheel to key presses
static unsigned int mwheelsym = 0;
static inline void mwheelkey(int type)
{
	SDL_Event event;

	SDL_zero(event);
	event.type = type;
	event.key.scancode = mwheelsym;
	SDL_PushEvent(&event);

	mwheelsym = 0;
}

static int root_sdl_event_filter(SDL_Event *event)
{
	switch (event->type)
	{
		// map mouse wheel to fake F13/F14 key presses
		case SDL_EVENT_MOUSE_WHEEL: {
			SDL_Event keyevent;

			if (event->wheel.y == 0) // horizontal scrolling
				return 0;

			const SDL_Scancode sym =
				event->wheel.y > 0 ? SDL_SCANCODE_F13 : SDL_SCANCODE_F14;

			SDL_zero(keyevent);

			// release the other direction before it is forgotten
			if (mwheelsym && mwheelsym != sym)
			{
				keyevent.type = SDL_EVENT_KEY_UP;
				keyevent.key.scancode = mwheelsym;
				sdl_key_filter(&keyevent);
			}

			mwheelsym = sym;

			// fake key press event
			keyevent.type = SDL_EVENT_KEY_DOWN;
			keyevent.key.scancode = mwheelsym;
			keyevent.key.down = true;
			return (sdl_key_filter(&keyevent));
		}
		case SDL_EVENT_TEXT_INPUT:
			PushText(event->text.text);
			return 0;
		case SDL_EVENT_KEY_UP:
		case SDL_EVENT_KEY_DOWN:
			return (sdl_key_filter(event));
		case SDL_EVENT_MOUSE_BUTTON_UP:
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
			return (sdl_mouse_button_filter(event));
		case SDL_EVENT_GAMEPAD_BUTTON_UP:
		case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
			GamepadKey(&event->gbutton);
			return 0;
		case SDL_EVENT_GAMEPAD_ADDED:
			OpenGamepad();
			return 0;
		case SDL_EVENT_GAMEPAD_REMOVED:
			if (gamepad && SDL_GetGamepadID(gamepad) == event->gdevice.which)
			{
				SDL_CloseGamepad(gamepad);
				gamepad = NULL;
				OpenGamepad();
			}
			return 0;
		case SDL_EVENT_QUIT:
			/* !!! rcg TEMP */
			fprintf(stderr, "\n\n\nSDL_QUIT!\n\n\n");
			SDL_Quit();
			exit(42);
	} /* switch */

	return (1);
} /* root_sdl_event_filter */

static void sdl_handle_events(void)
{
	SDL_Event event;
	while (SDL_PollEvent(&event))
		root_sdl_event_filter(&event);

	// fake key release event
	if (mwheelsym)
	{
		mwheelkey(SDL_EVENT_KEY_UP);
	}

} /* sdl_handle_events */

//******************************************************************************
//
// IN_PumpEvents () - Let platform process an event queue.
//
//******************************************************************************
void IN_PumpEvents(void)
{
	sdl_handle_events();
}

//******************************************************************************
//
// INL_GetMouseDelta () - Gets the amount that the mouse has moved from the
//                        mouse driver
//
//******************************************************************************

void INL_GetMouseDelta(int *x, int *y)
{
	// carry over the fractional part of the relative motion
	static float remainder_x, remainder_y;
	float dx, dy;

	IN_PumpEvents();

	SDL_GetRelativeMouseState(&dx, &dy);

	dx += remainder_x;
	dy += remainder_y;
	*x = (int)dx;
	*y = (int)dy;
	remainder_x = dx - *x;
	remainder_y = dy - *y;
}

//******************************************************************************
//
// IN_GetMouseButtons () - Gets the status of the mouse buttons from the
//                         mouse driver
//
//******************************************************************************

unsigned short IN_GetMouseButtons(void)

{
	unsigned short buttons = 0;

	IN_PumpEvents();

	buttons = sdl_mouse_button_mask;

	// Used by menu routines that need to wait for a button release.
	// Sometimes the mouse driver misses an interrupt, so you can't wait for
	// a button to be released.  Instead, you must ignore any buttons that
	// are pressed.

	IgnoreMouse &= buttons;
	buttons &= ~IgnoreMouse;

	return (buttons);
}

//******************************************************************************
//
// IN_IgnoreMouseButtons () -
//    Tells the mouse to ignore the currently pressed buttons.
//
//******************************************************************************

void IN_IgnoreMouseButtons(void)

{
	IgnoreMouse |= IN_GetMouseButtons();
}

// Returns the axis position in -127..127 with the dead zone removed.
static int ReadAxis(SDL_GamepadAxis axis)
{
	const int value = SDL_GetGamepadAxis(gamepad, axis);
	const int deadzone = (threshold + 3) * 1000;
	const int magnitude = SDL_min(abs(value), SDL_JOYSTICK_AXIS_MAX);

	if (magnitude <= deadzone)
		return 0;

	const int scaled =
		(magnitude - deadzone) * 127 / (SDL_JOYSTICK_AXIS_MAX - deadzone);

	return value < 0 ? -scaled : scaled;
}

//******************************************************************************
//
// IN_GetGamepadSticks () - Returns the stick positions (from +/-127)
//
//******************************************************************************

void IN_GetGamepadSticks(int *move, int *strafe, int *turn)
{
	*move = *strafe = *turn = 0;

	if (gamepad && gamepadenabled)
	{
		*move = ReadAxis(SDL_GAMEPAD_AXIS_LEFTY);
		*strafe = ReadAxis(SDL_GAMEPAD_AXIS_LEFTX);
		*turn = ReadAxis(SDL_GAMEPAD_AXIS_RIGHTX);
	}
}

//******************************************************************************
//
// IN_GamepadInput () - Returns whether a bindable gamepad input is held down
//
//******************************************************************************

boolean IN_GamepadInput(gamepadinput_t input)
{
	static const SDL_GamepadButton buttons[NUMGAMEPADINPUTS] = {
		[gp_a] = SDL_GAMEPAD_BUTTON_SOUTH,
		[gp_b] = SDL_GAMEPAD_BUTTON_EAST,
		[gp_x] = SDL_GAMEPAD_BUTTON_WEST,
		[gp_y] = SDL_GAMEPAD_BUTTON_NORTH,
		[gp_lb] = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
		[gp_rb] = SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
		[gp_ls] = SDL_GAMEPAD_BUTTON_LEFT_STICK,
		[gp_rs] = SDL_GAMEPAD_BUTTON_RIGHT_STICK,
		[gp_back] = SDL_GAMEPAD_BUTTON_BACK,
	};

	if (!gamepad || !gamepadenabled)
		return false;

	if (input == gp_lt || input == gp_rt)
	{
		const SDL_GamepadAxis axis = input == gp_lt
										 ? SDL_GAMEPAD_AXIS_LEFT_TRIGGER
										 : SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;

		return SDL_GetGamepadAxis(gamepad, axis) > SDL_JOYSTICK_AXIS_MAX / 4;
	}

	return SDL_GetGamepadButton(gamepad, buttons[input]);
}

//******************************************************************************
//
// IN_Startup() - Starts up the Input Mgr
//
//******************************************************************************

void IN_Startup(void)
{
	boolean checkgamepad, checkmouse;

	if (IN_Started == true)
		return;

#ifdef _WIN32
	// fixme: remove this.
	sdl_mouse_grabbed = 1;
#endif

	checkgamepad = true;
	checkmouse = true;

	for (int i = 1; i < _argc; i++)
	{
		switch (US_CheckParm(_argv[i], ParmStrings))
		{
			case 0:
				checkgamepad = false;
				break;

			case 1:
				checkmouse = false;
				break;
		}
	}

	MousePresent = checkmouse;

	if (!MousePresent)
		mouseenabled = false;
	else
	{
		if (!quiet)
			printf("IN_Startup: Mouse Present\n");
	}

	// SDL reports already connected gamepads with "added" events.
	if (checkgamepad && !SDL_InitSubSystem(SDL_INIT_GAMEPAD))
		printf("IN_Startup: %s\n", SDL_GetError());

	IN_Started = true;
}

//******************************************************************************
//
// IN_Shutdown() - Shuts down the Input Mgr
//
//******************************************************************************

void IN_Shutdown(void)
{
	if (IN_Started == false)
		return;

	if (gamepad)
	{
		SDL_CloseGamepad(gamepad);
		gamepad = NULL;
	}
	SDL_QuitSubSystem(SDL_INIT_GAMEPAD);

	IN_Started = false;
}

//******************************************************************************
//
// IN_ClearKeysDown() - Clears the keyboard array
//
//******************************************************************************

void IN_ClearKeysDown(void)
{
	lastscan = sc_None;
	memset(keypressed, 0, sizeof(keypressed));
	memset(keyhit, 0, sizeof(keyhit));
	keyhead = keytail;
}

//******************************************************************************
//
// IN_ReadControl() - Fills in the control info struct from the keyboard
//
//******************************************************************************

void IN_ReadControl(ControlInfo *info)
{
	Motion mx = motion_None;
	Motion my = motion_None;

	if (keypressed[sc_UpArrow])
		my = motion_Up;
	else if (keypressed[sc_DownArrow])
		my = motion_Down;

	if (keypressed[sc_LeftArrow])
		mx = motion_Left;
	else if (keypressed[sc_RightArrow])
		mx = motion_Right;

	info->x = mx * 127;
	info->xaxis = mx;
	info->y = my * 127;
	info->yaxis = my;
	info->button0 = keypressed[sc_Control];
	info->button1 = keypressed[sc_Alt];
	info->button2 = false;
	info->button3 = false;
	info->dir = DirTable[((my + 1) * 3) + (mx + 1)];
}

//******************************************************************************
//
// IN_WaitForKey() - Waits for a scan code, then clears lastscan and
//    returns the scan code
//
//******************************************************************************

ScanCode IN_WaitForKey(void)
{
	ScanCode result;

	while (!(result = lastscan))
		IN_PumpEvents();
	lastscan = 0;
	return (result);
}

//******************************************************************************
//
// IN_Ack() - waits for a button or key press.  If a button is down, upon
// calling, it must be released for it to be recognized
//
//******************************************************************************

boolean btnstate[8];

void IN_StartAck(void)
{
	unsigned int i, buttons = 0;

	//
	// get initial state of everything
	//
	lastscan = 0;

	IN_ClearKeysDown();
	memset(btnstate, 0, sizeof(btnstate));

	IN_PumpEvents();

	buttons = IN_GamepadButtons() << 4;

	buttons |= IN_GetMouseButtons();

	for (i = 0; i < 8; i++, buttons >>= 1)
		if (buttons & 1)
			btnstate[i] = true;
}

//******************************************************************************
//
// IN_CheckAck ()
//
//******************************************************************************

boolean IN_CheckAck(void)
{
	unsigned int i, buttons = 0;

	//
	// see if something has been pressed
	//
	if (lastscan)
		return true;

	IN_PumpEvents();

	buttons = IN_GamepadButtons() << 4;

	buttons |= IN_GetMouseButtons();

	for (i = 0; i < 8; i++, buttons >>= 1)
		if (buttons & 1)
		{
			if (!btnstate[i])
				return true;
		}
		else
			btnstate[i] = false;

	return false;
}

//******************************************************************************
//
// IN_Ack ()
//
//******************************************************************************

void IN_Ack(void)
{
	IN_StartAck();

	while (!IN_CheckAck())
		;
}

//******************************************************************************
//
// IN_UserInput() - Waits for the specified delay time (in ticks) or the
//    user pressing a key or a mouse button. If the clear flag is set, it
//    then either clears the key or waits for the user to let the mouse
//    button up.
//
//******************************************************************************

boolean IN_UserInput(long delay)
{
	long lasttime;

	lasttime = GetTicCount();

	IN_StartAck();
	do
	{
		if (IN_CheckAck())
			return true;
	} while ((GetTicCount() - lasttime) < delay);

	return (false);
}

//===========================================================================

/*
===================
=
= IN_GamepadButtons
=
===================
*/

byte IN_GamepadButtons(void)
{
	byte buttons = 0;

	// only the face buttons confirm or cancel in menus and prompts
	for (int i = gp_a; i <= gp_y; i++)
	{
		if (IN_GamepadInput(i))
			buttons |= 1 << i;
	}

	return buttons;
}

//******************************************************************************
//
// Keyboard state
//
//******************************************************************************

// Return the key pressed last, or sc_None if it has been cleared.
int IN_LastKey(void)
{
	return lastscan;
}

void IN_SetLastKey(int scancode)
{
	lastscan = scancode;
}

void IN_ClearLastKey(void)
{
	lastscan = sc_None;
}

boolean IN_KeyDown(int scancode)
{
	return keydown[scancode];
}

boolean IN_KeyPressed(int scancode)
{
	return keypressed[scancode];
}

// Return true only once for each press of a key, ignoring key repeat.
boolean IN_KeyHit(int scancode)
{
	if (!keyhit[scancode])
		return false;

	IN_ConsumeKey(scancode);

	return true;
}

void IN_PressKey(int scancode)
{
	keypressed[scancode] = true;
}

void IN_ConsumeKey(int scancode)
{
	keypressed[scancode] = false;
	keyhit[scancode] = false;
}

// Consume all keys but Shift, after a character has been typed.
void IN_ConsumeTextKeys(void)
{
	const boolean lshift = keypressed[sc_LShift];
	const boolean rshift = keypressed[sc_RShift];

	memset(keypressed, 0, sizeof(keypressed));
	keypressed[sc_LShift] = lshift;
	keypressed[sc_RShift] = rshift;
}

void IN_WaitKeyRelease(int scancode)
{
	while (keypressed[scancode])
		IN_UpdateKeyboard();
}

//******************************************************************************
//
// IN_UpdateKeyboard () - Process events and discard unread key presses
//
//******************************************************************************

void IN_UpdateKeyboard(void)
{
	IN_PumpEvents();
	keyhead = keytail;
}

//******************************************************************************
//
// IN_NextInput () - Return the oldest unread input, if there is any
//
//******************************************************************************

boolean IN_NextInput(keyinput_t *input)
{
	if (keyhead == keytail)
		return false;

	*input = keyqueue[keyhead];
	keyhead = (keyhead + 1) & (KEYQMAX - 1);

	return true;
}

//******************************************************************************
//
// QueueLetterInput ()
//
//******************************************************************************

void QueueLetterInput(void)
{
	keyinput_t input;
	boolean send = false;

	IN_PumpEvents();

	while (IN_NextInput(&input))
	{
		const int scancode = input.scan;
		const char c = input.ch;

		// If "is printable char", queue the character
		if (c)
		{
			// If typing a message, update the text with 'c'

			if (RTMSG.messageon)
			{
				SwallowKey(scancode);
				if (RTMSG.inmenu)
				{
					if ((c == 'A') || (c == 'a'))
					{
						RTMSG.towho = MSG_DIRECTED_TO_ALL;
						send = true;
					}

					if ((gamestate.teamplay) && ((c == 'T') || (c == 't')))
					{
						RTMSG.towho = MSG_DIRECTED_TO_TEAM;
						send = true;
					}

					if ((c >= '0') && (c <= '9'))
					{
						int who;

						if (c == '0')
						{
							who = 10;
						}
						else
						{
							who = c - '1';
						}

						// Skip over local player
						if (who >= consoleplayer)
						{
							who++;
						}

						if (who < numplayers)
						{
							RTMSG.towho = who;
							send = true;
						}
					}

					if (send)
					{
						RTMSG.messageon = false;
						lastscan = 0;
						FinishModemMessage(RTMSG.textnum, true);
					}
				}
				else if (RTMSG.length < MAXMESSAGELENGTH)
				{
					UpdateModemMessage(RTMSG.textnum, c);
				}
			}
		}
		else
		{
			// cheat codes are typed by key position, named as on a US keyboard
			const char *name = SDL_GetScancodeName(input.physical);

			if (name[0] && !name[1])
			{
				LetterQueue[LastLetter] = name[0];
				LastLetter = (LastLetter + 1) & (MAXLETTERS - 1);
			}

			// If typing a message, check for special characters

			if (RTMSG.messageon && RTMSG.inmenu)
			{
				if (scancode == sc_Escape)
				{
					RTMSG.messageon = false;
					RTMSG.directed = false;
					FinishModemMessage(RTMSG.textnum, false);
					SwallowKey(scancode);
					keypressed[sc_Enter] = 0;
					keypressed[sc_Escape] = 0;
					lastscan = 0;
				}
			}
			else if (RTMSG.messageon && !RTMSG.inmenu)
			{
				if ((scancode >= sc_1) && (scancode <= sc_0) &&
					(keypressed[sc_Alt]))
				{
					int msg;

					msg = scancode - sc_1;

					if (CommbatMacros[msg].avail)
					{
						RTMSG.length = strlen(CommbatMacros[msg].macro) + 1;
						strcpy(Messages[RTMSG.textnum].text,
							   CommbatMacros[msg].macro);

						RTMSG.messageon = false;
						FinishModemMessage(RTMSG.textnum, true);
						SwallowKey(scancode);
						keypressed[sc_Enter] = 0;
						keypressed[sc_Escape] = 0;
						lastscan = 0;
					}
					else
					{
						RTMSG.messageon = false;
						RTMSG.directed = false;

						FinishModemMessage(RTMSG.textnum, false);
						AddMessage("No macro.", MSG_MACRO);
						SwallowKey(scancode);
						keypressed[sc_Enter] = 0;
						keypressed[sc_Escape] = 0;
						lastscan = 0;
					}
				}
				if ((scancode >= sc_F1) && (scancode <= sc_F10))
				{
					RTMSG.remoteridicule = scancode - sc_F1;
					RTMSG.messageon = false;
					FinishModemMessage(RTMSG.textnum, true);
					SwallowKey(scancode);
					keypressed[sc_Enter] = 0;
					keypressed[sc_Escape] = 0;
					lastscan = 0;
				}

				switch (scancode)
				{
					case sc_BackSpace:
						SwallowKey(scancode);
						if (RTMSG.length > 1)
						{
							ModemMessageDeleteChar(RTMSG.textnum);
						}
						break;

					case sc_Enter:
						RTMSG.messageon = false;
						FinishModemMessage(RTMSG.textnum, true);
						SwallowKey(scancode);
						keypressed[sc_Enter] = 0;
						keypressed[sc_Escape] = 0;
						lastscan = 0;
						break;

					case sc_Escape:
						RTMSG.messageon = false;
						RTMSG.directed = false;
						FinishModemMessage(RTMSG.textnum, false);
						SwallowKey(scancode);
						keypressed[sc_Enter] = 0;
						keypressed[sc_Escape] = 0;
						lastscan = 0;
						break;
				}
			}
		}
	} // while

	// the message may have been sent or cancelled
	if (!RTMSG.messageon)
		IN_StopTextInput();
}
