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

#ifndef _web_public
#define _web_public

// The connection to the page that the web version runs in.
// Everywhere else, all of this does nothing.

#ifdef __EMSCRIPTEN__

#include "rt_def.h"

// A browser only shows a picture, reports input and plays sound while the game
// waits. So the game has to do that in all of its loops.

// Waits until the browser wants the next picture.
void WEB_WaitForFrame(void);
// The same, but only if the last time is too long ago.
void WEB_WaitIfDue(void);
void WEB_Sleep(int ms);

// Copies files that have changed to the browser's storage, and back.
void WEB_StoreFiles(const char *dir);
void WEB_RestoreFiles(const char *dir);

boolean WEB_IsTouch(void);
// Turns touches into key presses.
void WEB_UpdateTouch(void);
// Sets buttonpoll[] for the touch buttons that are held.
void WEB_PollButtons(void);
// Adds the mouse movement, or that of a finger on the picture.
void WEB_AddMouseDelta(float *x, float *y);
// The map has touch buttons of its own.
void WEB_ShowMap(boolean shown);
// Lets the player type with the keyboard of a phone. Returns false if he
// changed his mind.
boolean WEB_AskText(char *text, int maxchars);

void WEB_ToggleFullScreen(void);
// The game has ended, normally or with an error message. Does not return.
void WEB_End(const char *error);

#else

#define WEB_WaitForFrame() ((void)0)
#define WEB_WaitIfDue() ((void)0)
#define WEB_StoreFiles(dir) ((void)0)
#define WEB_RestoreFiles(dir) ((void)0)
#define WEB_IsTouch() false
#define WEB_UpdateTouch() ((void)0)
#define WEB_PollButtons() ((void)0)
#define WEB_ShowMap(shown) ((void)0)

#endif

#endif
