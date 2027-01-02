/*
 * A reimplementation of Jim Dose's FX_MAN routines, using SDL.
 *   Whee. FX_MAN is also known as the "Apogee Sound System", or "ASS" for
 *   short. How strangely appropriate that seems.
 *
 * Written by Ryan C. Gordon. (icculus@clutteredmind.org)
 */

#include "rt_cfg.h"
#include "rt_util.h"
#include "music.h"

static music_module_t *music_modules[] = { NULL,
#if defined(HAVE_FLUIDSYNTH)
										   &fluid_music_module,
#endif
#if defined(HAVE_ADLMIDI)
										   &adl_music_module
#endif
};

static music_module_t *music_module;
const int num_music_modules = arrlen(music_modules);

unsigned char *music_songdata = NULL;
size_t music_songdatasize = 0;
int music_loopflag = MUSIC_PlayOnce;
int music_volume = 255;
double float_music_volume;

int MUSIC_Init(int mode)
{
	const int snd_samplerate = FX_GetSampleRate();
	if (snd_samplerate == 0)
	{
		Error("The audio device needs to be initialized first!\n");
	}

	if (music_module)
	{
		music_module->Shutdown();
	}

	music_module = music_modules[mode];

	if (!music_module)
	{
		return MUSIC_Ok;
	}

	const int status = music_module->Init(snd_samplerate);

#if defined(HAVE_ADLMIDI) && defined(HAVE_FLUIDSYNTH)
	// Fall back to libADLMIDI if FluidSynth has no soundfont to work with.
	if (status != MUSIC_Ok && music_module == &fluid_music_module)
	{
		printf(" Falling back to libADLMIDI.\n");
		MusicMode = 2;
		music_module = &adl_music_module;

		return music_module->Init(snd_samplerate);
	}
#endif

	return status;
}

int MUSIC_Shutdown(void)
{
	music_loopflag = MUSIC_PlayOnce;

	return music_module ? music_module->Shutdown() : MUSIC_Ok;
}

/* Pre-gain matching the ADLMIDI level to the FluidSynth backend. */
#define ADL_GAIN_SCALE 5.0

void MUSIC_SetVolume(int volume)
{
	FX_LockAudio();
	music_volume = volume;
	float_music_volume = ADL_GAIN_SCALE * (volume / 255.0);
	FX_UnlockAudio();
}

int MUSIC_SongPlaying(void)
{
	return music_module ? music_module->SongPlaying() : __FX_FALSE;
}

void MUSIC_Continue(void)
{
	if (music_module)
	{
		music_module->Continue();
	}
}

void MUSIC_Pause(void)
{
	if (music_module)
	{
		music_module->Pause();
	}
}

int MUSIC_StopSong(void)
{
	music_songdata = NULL;
	music_songdatasize = 0;

	return music_module ? music_module->StopSong() : MUSIC_Ok;
}

int MUSIC_PlaySong(unsigned char *song, int size, int loopflag)
{
	MUSIC_StopSong();

	if (size < 1)
	{
		return MUSIC_Error;
	}

	music_songdata = song;
	music_songdatasize = size;
	music_loopflag = loopflag;

	return music_module ? music_module->PlaySong(song, size, loopflag)
						: MUSIC_Ok;
}

void MUSIC_SetSongTime(unsigned long milliseconds)
{
	if (music_module)
	{
		music_module->SetPosition((int)milliseconds);
	}
}

void MUSIC_GetSongPosition(songposition *pos)
{
	if (music_module)
	{
		pos->milliseconds = music_module->GetPosition();
	}
}

int MUSIC_FadeVolume(int tovolume, int milliseconds)
{
	return music_module ? music_module->FadeVolume(tovolume, milliseconds)
						: MUSIC_Ok;
}

int MUSIC_FadeActive(void)
{
	return music_module ? music_module->FadeActive() : __FX_FALSE;
}
