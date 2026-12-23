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
//***************************************************************************
//
// Public header for RT_IN.C.
//
//***************************************************************************

#ifndef _rt_in_public
#define _rt_in_public

#include "develop.h"
#include "rottnet.h"

//***************************************************************************
//
// DEFINES
//
//***************************************************************************

#define MAXLETTERS 32

//***************************************************************************
//
// TYPEDEFS
//
//***************************************************************************

typedef enum
{
	motion_Left = -1,
	motion_Up = -1,
	motion_None = 0,
	motion_Right = 1,
	motion_Down = 1
} Motion;

typedef enum
{
	dir_North,
	dir_NorthEast,
	dir_East,
	dir_SouthEast,
	dir_South,
	dir_SouthWest,
	dir_West,
	dir_NorthWest,
	dir_None
} Direction;

typedef byte ScanCode;

#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_scancode.h>

// Either a key press (ch is 0) or a typed character, in which case scan is the
// key pressed last.
typedef struct
{
	int scan;
	SDL_Scancode physical;
	char ch;
} keyinput_t;

// Bindable gamepad inputs, in the order of buttongamepad[].
typedef enum
{
	gp_a,
	gp_b,
	gp_x,
	gp_y,
	gp_lb,
	gp_rb,
	gp_lt,
	gp_rt,
	gp_ls,
	gp_rs,
	gp_back,
	NUMGAMEPADINPUTS
} gamepadinput_t;

typedef struct
{
	boolean button0, button1, button2, button3;
	int x, y;
	Motion xaxis, yaxis;
	Direction dir;
} CursorInfo;

typedef CursorInfo ControlInfo;

typedef struct
{
	boolean messageon;
	boolean directed;
	boolean inmenu;
	int remoteridicule;
	int towho;
	int textnum;
	int length;
} ModemMessage;

//***************************************************************************
//
// GLOBALS
//
//***************************************************************************

extern boolean MousePresent;
extern int mouseadjustment, mouseadjustment_y, mouseadjustment_y2;
extern int threshold;

extern boolean Paused;

extern int LastLetter;
extern char LetterQueue[MAXLETTERS];
extern ModemMessage RTMSG;


//***************************************************************************
//
// PROTOTYPES
//
//***************************************************************************

void INL_GetMouseDelta(int *x, int *y);
unsigned short IN_GetMouseButtons(void);
void IN_IgnoreMouseButtons(void);
void IN_Startup(void);
void IN_Shutdown(void);
void IN_ClearKeysDown(void);
void IN_ReadControl(ControlInfo *info);
ScanCode IN_WaitForKey(void);
void IN_StartAck(void);
boolean IN_CheckAck(void);
void IN_Ack(void);
boolean IN_UserInput(long delay);
void IN_GetGamepadSticks(int *move, int *strafe, int *turn);
boolean IN_GamepadInput(gamepadinput_t input);
byte IN_GamepadButtons(void);
void IN_UpdateKeyboard(void);
void IN_StartTextInput(void);
void IN_StopTextInput(void);
int IN_LastKey(void);
void IN_SetLastKey(int scancode);
void IN_ClearLastKey(void);
boolean IN_KeyDown(int scancode);
boolean IN_KeyPressed(int scancode);
boolean IN_KeyHit(int scancode);
void IN_PressKey(int scancode);
void IN_ConsumeKey(int scancode);
char IN_GetKeyChar(int scancode);
SDL_Keycode IN_Keycode(int scancode);
boolean IN_KeycodePressed(SDL_Keycode key);
void IN_ConsumeTextKeys(void);
void IN_WaitKeyRelease(int scancode);
boolean IN_NextInput(keyinput_t *input);
void IN_PumpEvents(void);
void QueueLetterInput(void);

#endif
