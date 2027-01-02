/*
MIT License

Copyright (c) 2024 erysdren (it/its)

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
of the Software, and to permit persons to whom the Software is furnished to do
so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

#include <stdlib.h>

#include <SDL3/SDL.h>

#include "vgafont.h"
#include "web.h"

#define BLINK_HZ ((1000 / 70) * 16)

#define SCREEN_W (80 * FONT_W)
#define SCREEN_H (25 * FONT_H)

// ega 16-color palette
static const Uint8 palette[16][3] = {
	{ 0x00, 0x00, 0x00 }, { 0x00, 0x00, 0xab }, { 0x00, 0xab, 0x00 },
	{ 0x00, 0xab, 0xab }, { 0xab, 0x00, 0x00 }, { 0xab, 0x00, 0xab },
	{ 0xab, 0x57, 0x00 }, { 0xab, 0xab, 0xab }, { 0x57, 0x57, 0x57 },
	{ 0x57, 0x57, 0xff }, { 0x57, 0xff, 0x57 }, { 0x57, 0xff, 0xff },
	{ 0xff, 0x57, 0x57 }, { 0xff, 0x57, 0xff }, { 0xff, 0xff, 0x57 },
	{ 0xff, 0xff, 0xff }
};

static void render_cell(Uint8 *image, int pitch, Uint16 cell, bool noblink)
{
	// get components
	Uint8 code = (Uint8)(cell & 0xFF);
	Uint8 attr = (Uint8)(cell >> 8);

	// break out attributes
	Uint8 blink = (attr >> 7) & 0x01;
	Uint8 bgcolor = (attr >> 4) & 0x07;
	Uint8 fgcolor = attr & 0x0F;

	for (int y = 0; y < FONT_H; y++)
	{
		for (int x = 0; x < FONT_W; x++)
		{
			// write bgcolor
			image[y * pitch + x] = bgcolor;

			if (blink && noblink)
				continue;

			// write fgcolor
			const Uint8 *const bitmap = &VGA_FONT_CP437[code * FONT_H];

			if (bitmap[y] & 1 << x)
				image[y * pitch + x] = fgcolor;
		}
	}
}

// Use integer scaling if the resulting borders are small, else letterbox.
static void UpdateLogicalPresentation(SDL_Window *window,
									  SDL_Renderer *renderer)
{
	int w, h;
	SDL_GetWindowSizeInPixels(window, &w, &h);

	const bool width_limited = w * SCREEN_H < h * SCREEN_W;
	const int size = width_limited ? w : h;
	const int border = size % (width_limited ? SCREEN_W : SCREEN_H);

	SDL_SetRenderLogicalPresentation(
		renderer, SCREEN_W, SCREEN_H,
		border <= size / 6 ? SDL_LOGICAL_PRESENTATION_INTEGER_SCALE
						   : SDL_LOGICAL_PRESENTATION_LETTERBOX);
}

int vgatext_main(SDL_Window *window, Uint16 *screen)
{
	Uint8 image0[SCREEN_H][SCREEN_W];
	Uint8 image1[SCREEN_H][SCREEN_W];
	SDL_PixelFormat format;
	SDL_Renderer *renderer;
	SDL_Texture *texture;
	SDL_Surface *surface8;
	SDL_Surface **windowsurface;
	SDL_Surface *windowsurface0;
	SDL_Surface *windowsurface1;
	SDL_Color colors[16];
	SDL_Rect rect;

	if (!window || !screen)
		return -1;

	// setup renderer
	renderer = SDL_GetRenderer(window);
	if (!renderer)
		return -1;

	SDL_SetWindowMinimumSize(window, SCREEN_W, SCREEN_H);
	UpdateLogicalPresentation(window, renderer);
	SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
	SDL_RenderClear(renderer);
	SDL_RenderPresent(renderer);

	// setup render surface
	surface8 = SDL_CreateSurface(SCREEN_W, SCREEN_H, SDL_PIXELFORMAT_INDEX8);
	if (!surface8)
		return -1;
	SDL_CreateSurfacePalette(surface8);

	for (int i = 0; i < 16; i++)
	{
		colors[i].r = palette[i][0];
		colors[i].g = palette[i][1];
		colors[i].b = palette[i][2];
		colors[i].a = 255;
	}

	SDL_SetPaletteColors(SDL_GetSurfacePalette(surface8), colors, 0, 16);
	SDL_FillSurfaceRect(surface8, NULL, 0);

	// setup display surfaces
	format = SDL_GetWindowPixelFormat(window);
	windowsurface0 = SDL_CreateSurface(SCREEN_W, SCREEN_H, format);
	windowsurface1 = SDL_CreateSurface(SCREEN_W, SCREEN_H, format);
	if (!windowsurface0 || !windowsurface1)
		return -1;

	// setup render texture
	texture = SDL_CreateTexture(renderer, format, SDL_TEXTUREACCESS_STREAMING,
								SCREEN_W, SCREEN_H);
	if (!texture)
		return -1;
	SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_PIXELART);

	// setup blit rect
	rect.x = 0;
	rect.y = 0;
	rect.w = SCREEN_W;
	rect.h = SCREEN_H;

	// render vgatext
	for (int y = 0; y < 25; y++)
	{
		for (int x = 0; x < 80; x++)
		{
			uint16_t cell = screen[y * 80 + x];
			uint8_t *imgpos0 = &image0[y * FONT_H][x * FONT_W];
			uint8_t *imgpos1 = &image1[y * FONT_H][x * FONT_W];

			render_cell(imgpos0, SCREEN_W, cell, false);
			render_cell(imgpos1, SCREEN_W, cell, true);
		}
	}

	// create rgb image0
	for (int y = 0; y < SCREEN_H; y++)
		SDL_memcpy(&((Uint8 *)surface8->pixels)[y * surface8->pitch],
				   &image0[y][0], SCREEN_W);
	SDL_BlitSurface(surface8, &rect, windowsurface0, &rect);

	// create rgb image1
	for (int y = 0; y < SCREEN_H; y++)
		SDL_memcpy(&((Uint8 *)surface8->pixels)[y * surface8->pitch],
				   &image1[y][0], SCREEN_W);
	SDL_BlitSurface(surface8, &rect, windowsurface1, &rect);

	// save windowsurface ptr
	windowsurface = &windowsurface0;

	// start counting time
	Uint64 next = SDL_GetTicks() + BLINK_HZ;

	// main loop
	while (!(SDL_PumpEvents(), SDL_HasEvent(SDL_EVENT_QUIT)))
	{
		SDL_Event event;
		while (SDL_PollEvent(&event))
		{
			if (event.type == SDL_EVENT_KEY_DOWN ||
				event.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
				goto done;

			if (event.type == SDL_EVENT_WINDOW_RESIZED)
				UpdateLogicalPresentation(window, renderer);
		}

		Uint64 now = SDL_GetTicks();
		if (next <= now)
		{
			if (windowsurface == &windowsurface0)
				windowsurface = &windowsurface1;
			else
				windowsurface = &windowsurface0;

			next += BLINK_HZ;
		}

		SDL_UpdateTexture(texture, NULL, (*windowsurface)->pixels,
						  (*windowsurface)->pitch);
		SDL_RenderClear(renderer);
		SDL_RenderTexture(renderer, texture, NULL, NULL);
		SDL_RenderPresent(renderer);
		WEB_WaitForFrame();
	}

done:

	SDL_DestroySurface(surface8);
	SDL_DestroySurface(windowsurface0);
	SDL_DestroySurface(windowsurface1);
	SDL_DestroyTexture(texture);

	return 0;
}
