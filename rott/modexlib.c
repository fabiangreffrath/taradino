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

#include <SDL3/SDL.h>

#include "modexlib.h"
#include "rt_util.h"
#include "rt_vid.h"
#include "rt_net.h" // for GamePaused
#include "i_timer.h"
#include "bench.h"
#include "web.h"

static void StretchMemPicture(void);
// GLOBAL VARIABLES

boolean StretchScreen = false;
int uiscale = 1;
extern boolean sdl_fullscreen;

int linewidth;
int ylookup[MAXSCREENHEIGHT];
byte *SCREEN_BUFFER;
int screensize;
byte *bufferofs;
byte *displayofs;

SDL_Surface *sdl_surface = NULL;
SDL_Surface *unstretch_sdl_surface = NULL;

static SDL_Window *screen;
static SDL_Renderer *renderer;
static SDL_Surface *argbbuffer;
static SDL_Texture *texture;

SDL_Window *VL_GetVideoWindow(void)
{
	return screen;
}

SDL_Surface *VL_GetVideoSurface(void)
{
	return sdl_surface;
}

int VL_SaveBMP(const char *file)
{
	return SDL_SaveBMP(sdl_surface, file) ? 0 : -1;
}

void SetShowCursor(int show)
{
#ifndef __EMSCRIPTEN__ // the page does it
	SDL_SetWindowRelativeMouseMode(screen, !show);
	SDL_GetRelativeMouseState(NULL, NULL);
#endif
}

extern char *package_string;

/*
====================
=
= GraphicsMode
=
====================
*/
void GraphicsMode(void)
{
	SDL_WindowFlags flags =
		SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;

	if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
	{
		Error("Could not initialize SDL\n");
	}

#ifdef __EMSCRIPTEN__
	// Pages can only do that while the player clicks or presses a key.
	sdl_fullscreen = false;
	// WEB_WaitForFrame() does it
	SDL_SetHint(SDL_HINT_EMSCRIPTEN_ASYNCIFY, "0");
#endif

	if (sdl_fullscreen)
	{
		flags |= SDL_WINDOW_FULLSCREEN;
	}

	// The frame buffer has square pixels, the display does not.
	const int displayheight = iGLOBAL_SCREENWIDTH * 3 / 4;

	screen = SDL_CreateWindow(NULL, iGLOBAL_SCREENWIDTH, displayheight, flags);
	SDL_SetWindowMinimumSize(screen, iGLOBAL_SCREENWIDTH, displayheight);
	SDL_SetWindowTitle(screen, package_string);

	renderer = SDL_CreateRenderer(screen, NULL);
	if (renderer)
	{
		SDL_SetRenderVSync(renderer, benchmark ? 0 : 1);
	}
	else
	{
		renderer = SDL_CreateRenderer(screen, SDL_SOFTWARE_RENDERER);
	}
	SDL_SetRenderLogicalPresentation(renderer, iGLOBAL_SCREENWIDTH,
									 displayheight,
									 SDL_LOGICAL_PRESENTATION_LETTERBOX);

	SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
	SDL_RenderClear(renderer);
	SDL_RenderPresent(renderer);

	sdl_surface = SDL_CreateSurface(iGLOBAL_SCREENWIDTH, iGLOBAL_SCREENHEIGHT,
									SDL_PIXELFORMAT_INDEX8);
	SDL_CreateSurfacePalette(sdl_surface);
	SDL_FillSurfaceRect(sdl_surface, NULL, 0);

	argbbuffer =
		SDL_CreateSurfaceFrom(iGLOBAL_SCREENWIDTH, iGLOBAL_SCREENHEIGHT,
							  SDL_GetWindowPixelFormat(screen), NULL, 0);

	texture = SDL_CreateTexture(renderer, SDL_GetWindowPixelFormat(screen),
								SDL_TEXTUREACCESS_STREAMING,
								iGLOBAL_SCREENWIDTH, iGLOBAL_SCREENHEIGHT);
	SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);

	SetShowCursor(!sdl_fullscreen);
}

void ToggleFullScreen(void)
{
#ifdef __EMSCRIPTEN__
	WEB_ToggleFullScreen();
#else
	sdl_fullscreen = !sdl_fullscreen;

	SDL_SetWindowFullscreen(screen, sdl_fullscreen);
	SetShowCursor(!sdl_fullscreen);
#endif
}

/*
====================
=
= SetTextMode
=
====================
*/
void SetTextMode(void)
{
	if (SDL_WasInit(SDL_INIT_VIDEO) == SDL_INIT_VIDEO)
	{
		if (sdl_surface)
			SDL_DestroySurface(sdl_surface);
		if (unstretch_sdl_surface)
			SDL_DestroySurface(unstretch_sdl_surface);
		if (argbbuffer)
			SDL_DestroySurface(argbbuffer);
		if (texture)
			SDL_DestroyTexture(texture);
		if (renderer)
			SDL_DestroyRenderer(renderer);
		if (screen)
			SDL_DestroyWindow(screen);

		sdl_surface = NULL;
		unstretch_sdl_surface = NULL;
		argbbuffer = NULL;
		texture = NULL;
		renderer = NULL;
		screen = NULL;

		SDL_QuitSubSystem(SDL_INIT_VIDEO);
	}
}

/*
====================
=
= WaitVBL
=
====================
*/

static Uint64 next_time = 0;

static Uint64 time_left(void)
{
	Uint64 now = SDL_GetTicks();

	if (next_time <= now)
		return 0;
	else
		return next_time - now;
}

void WaitVBL(void)
{
	if (benchmark)
		return;

	if (next_time == 0)
		next_time = SDL_GetTicks() + VBLCOUNTER;

	I_Sleep(time_left());
	next_time += VBLCOUNTER;
}

/*
=======================
=
= VL_SetVGAPlaneMode
=
=======================
*/

void VL_SetVGAPlaneMode(void)
{
	int i, offset;

	GraphicsMode();

	//
	// set up lookup tables
	//
	linewidth = iGLOBAL_SCREENWIDTH;

	offset = 0;

	for (i = 0; i < iGLOBAL_SCREENHEIGHT; i++)
	{
		ylookup[i] = offset;
		offset += linewidth;
	}

	screensize = iGLOBAL_SCREENHEIGHT * iGLOBAL_SCREENWIDTH;

	SCREEN_BUFFER = displayofs = bufferofs = sdl_surface->pixels;

	uiscale = GetScreenScale();

	// start stretched
	EnableScreenStretch();
	VH_UpdateScreen();
}

/*
=======================
=
= VL_CopyPlanarPage
=
=======================
*/
void VL_CopyPlanarPage(byte *src, byte *dest)
{
	memcpy(dest, src, screensize);
}

/*
=================
=
= VL_ClearBuffer
=
= Fill the entire video buffer with a given color
=
=================
*/

void VL_ClearBuffer(byte *buf, byte color)
{
	memset(buf, color, screensize);
}

/*
=================
=
= VL_ClearVideo
=
= Fill the entire video buffer with a given color
=
=================
*/

void VL_ClearVideo(byte color)
{
	VL_ClearBuffer(sdl_surface->pixels, color);
}

#ifdef __EMSCRIPTEN__
// Converts the picture with a table of the palette, which is several times as
// fast as SDL_BlitSurface().
static void ConvertPicture(void)
{
	static Uint32 table[256];
	static Uint32 version;
	static SDL_PixelFormat format;
	static const SDL_Palette *last;

	const SDL_PixelFormatDetails *const details =
		SDL_GetPixelFormatDetails(argbbuffer->format);
	SDL_Palette *const palette = SDL_GetSurfacePalette(sdl_surface);

	if (details->bytes_per_pixel != 4)
	{
		SDL_BlitSurface(sdl_surface, NULL, argbbuffer, NULL);
		return;
	}

	if (palette != last || palette->version != version ||
		argbbuffer->format != format)
	{
		for (int i = 0; i < 256; i++)
		{
			const SDL_Color *const color = &palette->colors[i];
			table[i] = SDL_MapRGB(details, NULL, color->r, color->g, color->b);
		}

		last = palette;
		version = palette->version;
		format = argbbuffer->format;
	}

	for (int y = 0; y < sdl_surface->h; y++)
	{
		const byte *src = (byte *)sdl_surface->pixels + y * sdl_surface->pitch;
		Uint32 *dest =
			(Uint32 *)((byte *)argbbuffer->pixels + y * argbbuffer->pitch);
		const Uint32 *const end = dest + sdl_surface->w;

		while (dest < end)
			*dest++ = table[*src++];
	}
}
#endif

void VH_UpdateScreen(void)
{
	if (benchmark)
		BENCH_StartShow();

	if (StretchScreen)
	{ // bna++
		StretchMemPicture();
	}

	if (SDL_LockTexture(texture, NULL, &argbbuffer->pixels, &argbbuffer->pitch))
	{
#ifdef __EMSCRIPTEN__
		ConvertPicture();
#else
		SDL_BlitSurface(sdl_surface, NULL, argbbuffer, NULL);
#endif
		SDL_UnlockTexture(texture);
	}

	SDL_RenderClear(renderer);
	SDL_RenderTexture(renderer, texture, NULL, NULL);
	SDL_RenderPresent(renderer);

	if (benchmark)
		BENCH_EndShow(sdl_surface->pixels, screensize);

	WEB_WaitForFrame();
}

void EnableScreenStretch(void)
{
	if (GetScreenScale() == 1 || StretchScreen)
		return;

	if (unstretch_sdl_surface == NULL)
	{
		/* should really be just 320x200, but there is code all over the
		   places which crashes then */
		unstretch_sdl_surface = SDL_CreateSurface(
			iGLOBAL_SCREENWIDTH, iGLOBAL_SCREENHEIGHT, SDL_PIXELFORMAT_INDEX8);
		SDL_CreateSurfacePalette(unstretch_sdl_surface);
	}

	displayofs = (byte *)unstretch_sdl_surface->pixels +
				 (displayofs - (byte *)sdl_surface->pixels);
	SCREEN_BUFFER = bufferofs = unstretch_sdl_surface->pixels;
	StretchScreen = 1;
	uiscale = 1;
}

void DisableScreenStretch(void)
{
	if (GetScreenScale() == 1 || !StretchScreen)
		return;

	displayofs = (byte *)sdl_surface->pixels +
				 (displayofs - (byte *)unstretch_sdl_surface->pixels);
	SCREEN_BUFFER = bufferofs = sdl_surface->pixels;
	StretchScreen = 0;
	uiscale = GetScreenScale();
}

static void StretchMemPicture(void)
{
	SDL_Rect src;
	SDL_Rect dest;

	src.x = 0;
	src.y = 0;
	src.w = 320;
	src.h = 200;

	dest.x = 0;
	dest.y = 0;
	dest.w = iGLOBAL_SCREENWIDTH;
	dest.h = iGLOBAL_SCREENHEIGHT;
	SDL_StretchSurface(unstretch_sdl_surface, &src, sdl_surface, &dest,
					   SDL_SCALEMODE_NEAREST);
}
