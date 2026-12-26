/*
Copyright (C) 1994-1995 Apogee Software, Ltd.
Copyright (C) 2025 Fabian Greffrath

 This package is free software; you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation; either version 2 of the License, or
 (at your option) any later version.
 .
 This package is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.
 .
 You should have received a copy of the GNU General Public License
 along with this package. If not, see <https://www.gnu.org/licenses/>.
*/

#if defined(HAVE_ADLMIDI)

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>
#include <adlmidi.h>

#include "music.h"

static int is_playing = 0;
static int is_paused = 0;
static int fade_total, fade_left; // fade-out length and remainder in frames
static struct ADL_MIDIPlayer *midi_player = NULL;

/* Soft-clips samples above 75% of full scale using a cheap rational curve. */
static short soft_clip(const double sample)
{
	const double knee = 0.75 * SHRT_MAX;
	const double range = SHRT_MAX - knee;
	const double mag = fabs(sample);

	if (mag <= knee)
	{
		return (short)sample;
	}

	const double t = (mag - knee) / range;
	const double out = knee + range * t / (1.0 + t);
	return (short)(sample < 0.0 ? -out : out);
}

static void adlmidi_callback(short *stream16, int frames)
{
	if (!is_playing || is_paused)
	{
		return;
	}

	/* Total count of samples in all channels */
	const int total_samples = frames * 2;

	/* Take some samples from ADLMIDI */
	int samples_count = adl_play(midi_player, total_samples, stream16);
	if (samples_count < 0)
	{
		samples_count = 0;
	}

	/* Silence the unfilled tail so stale buffer data is never played. */
	memset(stream16 + samples_count, 0,
		   (total_samples - samples_count) * sizeof(short));

	float gain = float_music_volume;

	if (fade_total)
	{
		gain *= (float)fade_left / fade_total;
		fade_left -= frames;

		if (fade_left <= 0)
		{
			is_playing = 0;
			fade_total = 0;
		}
	}

	for (int i = 0; i < samples_count; i++)
	{
		stream16[i] = soft_clip((double)stream16[i] * gain);
	}

	if (samples_count <= 0)
	{
		if (music_loopflag == MUSIC_PlayOnce)
		{
			is_playing = 0;
			memset(stream16, 0, total_samples * sizeof(short));
		}
		else
		{
			adl_positionRewind(midi_player);
		}
	}
}

static int adl_inited = 0;

static int ADL_Init(int samplerate)
{
	if (adl_inited == 0)
	{
		midi_player = adl_init(samplerate);
		if (!midi_player)
		{
			fprintf(stderr, "Couldn't initialize ADLMIDI: %s\n",
					adl_errorString());
			return MUSIC_Error;
		}
		printf(" Using libADLMIDI %s\n", adl_linkedLibraryVersion());

		adl_switchEmulator(midi_player, ADLMIDI_EMU_DOSBOX);
		adl_setNumChips(midi_player, 2);
		adl_setBank(midi_player, 72); // DMXOPL
		adl_setVolumeRangeModel(midi_player, ADLMIDI_VolumeModel_AUTO);

		adl_inited = 1;
	}

	FX_SetMusicHook(adlmidi_callback);

	return MUSIC_Ok;
}

static int ADL_SongPlaying(void)
{
	return is_playing;
}

static void ADL_Pause(void)
{
	FX_LockAudio();
	is_paused = 1;
	FX_UnlockAudio();
}

static int ADL_StopSong(void)
{
	FX_LockAudio();
	is_playing = 0;
	is_paused = 0;
	fade_total = 0;
	FX_UnlockAudio();

	return MUSIC_Ok;
}

static int ADL_Shutdown(void)
{
	FX_SetMusicHook(NULL);

	return ADL_StopSong();
}

static int ADL_PlaySong(unsigned char *song, int size, int loopflag)
{
	FX_LockAudio();

	if (adl_openData(midi_player, song, size) < 0)
	{
		FX_UnlockAudio();
		fprintf(stderr, "Couldn't open music file: %s\n",
				adl_errorInfo(midi_player));
		return MUSIC_Error;
	}

	is_playing = 1;
	is_paused = 0;
	fade_total = 0;

	FX_UnlockAudio();

	return MUSIC_Ok;
}

static void ADL_Continue(void)
{
	if (is_paused)
	{
		FX_LockAudio();
		is_paused = 0;
		FX_UnlockAudio();
	}
	else if (music_songdata)
	{
		ADL_PlaySong(music_songdata, music_songdatasize, MUSIC_PlayOnce);
	}
}

static int ADL_FadeVolume(int tovolume, int milliseconds)
{
	(void)tovolume;

	if (ADL_SongPlaying() && milliseconds > 0)
	{
		FX_LockAudio();
		fade_total = fade_left =
			(int)((Sint64)milliseconds * FX_GetSampleRate() / 1000);
		FX_UnlockAudio();
	}

	return MUSIC_Ok;
}

static int ADL_FadeActive(void)
{
	// A fade only advances while the song is being rendered.
	return (fade_total > 0 && is_playing && !is_paused) ? __FX_TRUE
														: __FX_FALSE;
}

static void ADL_SetPosition(int position)
{
	FX_LockAudio();

	if (is_playing)
	{
		adl_positionSeek(midi_player, position / 1000.0);
	}

	FX_UnlockAudio();
}

static int ADL_GetPosition(void)
{
	int position = 0;

	FX_LockAudio();

	if (is_playing)
	{
		position = (int)(adl_positionTell(midi_player) * 1000);
	}

	FX_UnlockAudio();

	return position;
}

music_module_t adl_music_module = {
	ADL_Init,		ADL_Shutdown,	 ADL_SongPlaying, ADL_Continue,
	ADL_Pause,		ADL_StopSong,	 ADL_PlaySong,	  ADL_FadeVolume,
	ADL_FadeActive, ADL_SetPosition, ADL_GetPosition,
};

#endif
