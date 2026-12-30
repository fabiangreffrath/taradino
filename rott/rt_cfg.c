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
//****************************************************************************
//
// RT_CFG.C
//
//****************************************************************************

#include <sys/types.h>
#include <sys/stat.h>
#include <errno.h>

#include <stdlib.h>
#include <fcntl.h>
#include <string.h>
#include <ctype.h>
#include <stddef.h>

#include "rt_def.h"

#include "rt_cfg.h"
#include "version.h"

#include "scriplib.h"
#include "rt_playr.h"
#include "rt_menu.h"
#include "rt_game.h"
#include "rt_in.h"
#include "z_zone.h"
#include "w_wad.h"
#include "rt_crc.h"
#include "rt_sound.h"
#include "rt_util.h"
#include "rt_main.h"
#include "rt_view.h"
#include "rt_msg.h"
#include "rt_battl.h"
#include "rt_net.h"
#include "i_timer.h"
#include "fx_man.h"
#include "develop.h"

//******************************************************************************
//
// GLOBALS
//
//******************************************************************************

extern boolean iG_aimCross;

boolean WriteSoundFile = true;

int FXMode = 0;
int MusicMode = 0;

int MUvolume = 196;
int FXvolume = 196;

boolean mouseenabled = 1;
boolean usemouselook = 0;
int inverse_mouse = 1; // set  to -1 to invert mouse
boolean sdl_fullscreen = 1;

boolean gamepadenabled = 0;
int mouseadjustment = 5;
int mouseadjustment_y = 5;
int mouseadjustment_y2 = 5;
int threshold = 1;
int NumVoices = 8;
int NumChannels = 1;
int NumBits = 8;
boolean AutoDetailOn = true;
int DoubleClickSpeed = 20;
boolean BobbinOn = true;
int Menuflipspeed = 15;
int DetailLevel = 2; // HI DETAIL
int fandc = 1;
int blanktime = (2 * 60 * VBLCOUNTER);
boolean ConfigLoaded = false;
boolean stereoreversed = false;
boolean audio3d = false;
boolean hrtf = false;
boolean PitchShift = false;

int DefaultDifficulty = 2;
int DefaultPlayerCharacter = 0;
int DefaultPlayerColor = 0;
byte passwordstring[20];

MacroList CommbatMacros[MAXMACROS];

char *ApogeePath;

//******************************************************************************
//
// LOCALS
//
//******************************************************************************

static char SoundName[13] = "sound.rot";

static char *ConfigName = "config.rot";
static char *ScoresName = "scores.rot";
static char *ROTT = "rott.rot";
static char *CONFIG = "setup.rot";
static char *BattleName = "battle.rot";

AlternateInformation RemoteSounds;
// AlternateInformation PlayerGraphics;
AlternateInformation GameLevels;
AlternateInformation BattleLevels;
char CodeName[MAXCODENAMELENGTH];

//******************************************************************************
//
// ReadScores ()
//
//******************************************************************************

void ReadScores(void)
{
	int file;
	char *filename;

	filename = M_StringJoin(ApogeePath, PATH_SEP_STR, ScoresName, NULL);
	if (access(filename, F_OK) == 0)
	{
		file = SafeOpenRead(filename);
		SafeRead(file, &Scores, sizeof(Scores));
		close(file);
	}
	else
		gamestate.violence = 0;
	free(filename);
}

//******************************************************************************
//
// ParseConfigEntries ()
//
//******************************************************************************

typedef struct
{
	const char *key;
	int *ival;
	boolean *bval;
} config_entry_t;

#define ENTRY_INT(key, var) { key, &(var), NULL }
#define ENTRY_BOOL(key, var) { key, NULL, &(var) }

static void RewindScript(void)
{
	script_p = scriptbuffer;
	scriptline = 1;
	endofscript = false;
}

static void SkipLine(void)
{
	while (script_p < scriptend_p && *script_p != '\n')
		script_p++;
}

static boolean ReadValue(int *val)
{
	if (!TokenAvailable())
		return false;

	GetToken(false);
	*val = ParseNum(token);
	return true;
}

static void ReadEntry(const config_entry_t *entry, int count)
{
	for (int i = 0; i < count; i++)
	{
		if (!stricmp(token, entry[i].key))
		{
			int val;

			if (ReadValue(&val))
			{
				if (entry[i].ival)
					*entry[i].ival = val;
				else
					*entry[i].bval = (boolean)val;
			}

			return;
		}
	}
}

// A file without a matching version is considered invalid.
static boolean CheckVersion(void)
{
	int version = 0;

	while (GetToken(true), !endofscript)
	{
		if (!stricmp(token, "Version"))
			ReadValue(&version);

		SkipLine();
	}

	RewindScript();
	return version == ROTTVERSION;
}

//******************************************************************************
//
// ParseSoundFile ()
//
//******************************************************************************

boolean ParseSoundFile(void)
{
	const config_entry_t entries[] = {
		ENTRY_INT("MusicMode", MusicMode),
		ENTRY_INT("FXMode", FXMode),
		ENTRY_INT("MusicVolume", MUvolume),
		ENTRY_INT("FXVolume", FXvolume),
		ENTRY_INT("NumVoices", NumVoices),
		ENTRY_INT("NumChannels", NumChannels),
		ENTRY_INT("NumBits", NumBits),
		ENTRY_BOOL("StereoReverse", stereoreversed),
		ENTRY_BOOL("PitchShift", PitchShift),
		ENTRY_BOOL("Audio3D", audio3d),
		ENTRY_BOOL("HRTF", hrtf),
	};

	if (!CheckVersion())
		return false;

	while (GetToken(true), !endofscript)
	{
		if (!stricmp(token, "Soundfont"))
		{
			if (TokenAvailable())
			{
				GetTokenEOL(false);
				soundfont_cfg = M_StringDuplicate(name);
			}
		}
		else
		{
			ReadEntry(entries, arrlen(entries));
		}

		SkipLine();
	}

	return true;
}

//******************************************************************************
//
// SetSoundDefaultValues ()
//
//******************************************************************************
void SetSoundDefaultValues(void)

{
	//
	//  no config file, so select default values
	//
	MusicMode = 1; // FluidSynth
	FXMode = 1;
	NumVoices = 8;
	NumChannels = 2;
	NumBits = 16;
	stereoreversed = false;
	PitchShift = false;
	audio3d = false;
	hrtf = false;
}

extern char pword[13];
//******************************************************************************
//
// ConvertStringToPasswordString ()
//
//******************************************************************************

#define PASSWORDENCRYPTER "7d7e4a2d3b6a0319554654231f6d2a"

void ConvertStringToPasswordString(char *string)
{
	int i;
	unsigned int j;
	char temp[3];

	memset(temp, 0, sizeof(temp));

	for (i = 0; i < 13; i++)
	{
		memcpy(&temp[0], &string[i << 1], 2);
		sscanf(&temp[0], "%x", &j);
		passwordstring[i + 0] = j & 0xff;
		j >>= 8;
		passwordstring[i + 1] = j & 0xff;
		j >>= 8;
		passwordstring[i + 2] = j & 0xff;
		j >>= 8;
		passwordstring[i + 3] = j & 0xff;
	}
}

//******************************************************************************
//
// ConvertPasswordStringToPassword ()
//
//******************************************************************************

void ConvertPasswordStringToPassword(void)
{
	int i;
	int x;
	char temp[3];
	char key[40];

	memset(temp, 0, sizeof(temp));
	strcpy(&key[0], PASSWORDENCRYPTER);

	for (i = 0; i < 12; i++)
	{
		memcpy(&temp[0], &key[i << 1], 2);
		sscanf(&temp[0], "%x", &x);
		pword[i] = passwordstring[i] ^ x;
	}
	memcpy(&temp[0], &key[i << 1], 2);
	sscanf(&temp[0], "%x", &x);
	gamestate.violence = passwordstring[i] ^ x;
	if ((gamestate.violence < 0) || (gamestate.violence > 3))
		gamestate.violence = 0;
}

//******************************************************************************
//
// ConvertPasswordStringToString ()
//
//******************************************************************************

void ConvertPasswordStringToString(char *string)
{
	int i;
	char temp[8];

	memset(temp, 0, sizeof(temp));

	for (i = 0; i < 13; i++)
	{
		itoa((passwordstring[i] >> 4), &temp[0], 16);
		string[(i << 1) + 0] = temp[0];
		itoa((passwordstring[i] & 0xf), &temp[0], 16);
		string[(i << 1) + 1] = temp[0];
	}
}

//******************************************************************************
//
// ConvertPasswordToPasswordString ()
//
//******************************************************************************

void ConvertPasswordToPasswordString(void)
{
	int i;
	int x;
	char temp[3];
	char key[40];

	memset(temp, 0, sizeof(temp));
	strcpy(&key[0], PASSWORDENCRYPTER);

	for (i = 0; i < 12; i++)
	{
		memcpy(&temp[0], &key[i << 1], 2);
		sscanf(&temp[0], "%x", &x);
		passwordstring[i] = pword[i] ^ x;
	}
	memcpy(&temp[0], &key[i << 1], 2);
	sscanf(&temp[0], "%x", &x);
	passwordstring[i] = gamestate.violence ^ x;
}

//******************************************************************************
//
// ParseConfigFile ()
//
//******************************************************************************

static void ReadKeyBinding(boolean *autorun_seen)
{
	static const char *const keys[] = {
		"Fire",		  "Strafe",		 "Run",			  "Use",
		"LookUp",	  "LookDn",		 "Swap",		  "Drop",
		"TargetUp",	  "TargetDn",	 "SelPistol",	  "SelDualPistol",
		"SelMP40",	  "SelMissile",	 "AutoRunKey",	  "LiveRemRid",
		"StrafeLeft", "StrafeRight", "VolteFace",	  "Aim",
		"Forward",	  "Right",		 "Backward",	  "Left",
		"Map",		  "SendMessage", "DirectMessage",
	};

	// Older files use "AutoRun" for both the setting and the key binding.
	if (!stricmp(token, "AutoRun"))
	{
		ReadValue(*autorun_seen ? &buttonscan[14] : &gamestate.autorun);
		*autorun_seen = true;
		return;
	}

	for (int i = 0; i < arrlen(keys); i++)
	{
		if (!stricmp(token, keys[i]))
		{
			ReadValue(&buttonscan[i]);
			return;
		}
	}
}

static void ReadGamepadButton(void)
{
	for (int i = 0; i < NUMGAMEPADINPUTS; i++)
	{
		char key[16];

		snprintf(key, sizeof(key), "JoyButton%d", i);

		if (!stricmp(token, key))
		{
			ReadValue(&buttongamepad[i]);
			return;
		}
	}
}

boolean ParseConfigFile(void)
{
	int blankminutes = blanktime / (60 * VBLCOUNTER);
	boolean autorun_seen = false;

	const config_entry_t entries[] = {
		ENTRY_BOOL("MouseEnabled", mouseenabled),
		ENTRY_BOOL("UseMouseLook", usemouselook),
		ENTRY_INT("InverseMouse", inverse_mouse),
		ENTRY_BOOL("CrossHair", iG_aimCross),
		ENTRY_BOOL("JoystickEnabled", gamepadenabled),
		ENTRY_BOOL("FullScreen", sdl_fullscreen),
		ENTRY_INT("ScreenWidth", iGLOBAL_SCREENWIDTH),
		ENTRY_INT("ScreenHeight", iGLOBAL_SCREENHEIGHT),
		ENTRY_INT("ViewSize", viewsize),
		ENTRY_INT("MouseAdjustment", mouseadjustment),
		ENTRY_INT("MouseAdjustmentY", mouseadjustment_y),
		ENTRY_INT("MouseAdjustmentY2", mouseadjustment_y2),
		ENTRY_INT("Threshold", threshold),
		ENTRY_BOOL("AutoDetail", AutoDetailOn),
		ENTRY_INT("LightDim", fulllight),
		ENTRY_BOOL("BobbingOn", BobbinOn),
		ENTRY_INT("DoubleClickSpeed", DoubleClickSpeed),
		ENTRY_INT("MenuFlipSpeed", Menuflipspeed),
		ENTRY_INT("DetailLevel", DetailLevel),
		ENTRY_INT("FloorCeiling", fandc),
		ENTRY_BOOL("Messages", MessagesEnabled),
		ENTRY_INT("GammaIndex", gammaindex),
		ENTRY_INT("BlankTime", blankminutes),
		ENTRY_INT("MouseButton0", buttonmouse[0]),
		ENTRY_INT("MouseButton1", buttonmouse[1]),
		ENTRY_INT("MouseButton2", buttonmouse[2]),
		ENTRY_INT("DblClickB0", buttonmouse[3]),
		ENTRY_INT("DblClickB1", buttonmouse[4]),
		ENTRY_INT("DblClickB2", buttonmouse[5]),
		ENTRY_INT("DefaultDifficulty", DefaultDifficulty),
		ENTRY_INT("DefaultPlayerCharacter", DefaultPlayerCharacter),
		ENTRY_INT("DefaultPlayerColor", DefaultPlayerColor),
		ENTRY_INT("Pause", buttonscan[bt_pause]),
	};

	if (!CheckVersion())
		return false;

	while (GetToken(true), !endofscript)
	{
		if (!stricmp(token, "SecretPassword"))
		{
			if (TokenAvailable())
			{
				GetTokenEOL(false);
				ConvertStringToPasswordString(&name[0]);
			}
		}
		else
		{
			ReadEntry(entries, arrlen(entries));
			ReadKeyBinding(&autorun_seen);
			ReadGamepadButton();
		}

		SkipLine();
	}

	blanktime = blankminutes * 60 * VBLCOUNTER;

	if ((iGLOBAL_SCREENWIDTH != 320 || iGLOBAL_SCREENHEIGHT != 200) &&
		(iGLOBAL_SCREENWIDTH != 640 || iGLOBAL_SCREENHEIGHT != 400))
	{
		printf("WARNING: Invalid screen resolution %dx%d. Reverting to "
			   "640x400.\n",
			   iGLOBAL_SCREENWIDTH, iGLOBAL_SCREENHEIGHT);
		iGLOBAL_SCREENWIDTH = 640;
		iGLOBAL_SCREENHEIGHT = 400;
	}

	return true;
}

//******************************************************************************
//
// ParseBattleFile ()
//
//******************************************************************************
#define MODE(mode) (1u << battle_##mode)
#define ALL_MODES ((1u << battle_NumBattleModes) - 1)
#define NOT_ELUDER (ALL_MODES & ~MODE(Eluder))
#define WEAPON_MODES (NOT_ELUDER & ~(MODE(Collector) | MODE(Tag)))

typedef struct
{
	const char *key;
	size_t offset;
	unsigned int modes;
} battle_entry_t;

#define OPTION(key, field, modes) { key, offsetof(battle_type, field), modes }

// The n-th occurrence of a key belongs to the n-th battle mode which has it.
static void ReadBattleOption(int *seen)
{
	static const battle_entry_t options[] = {
		OPTION("Gravity", Gravity, ALL_MODES),
		OPTION("Speed", Speed, ALL_MODES),
		OPTION("Ammo", Ammo, WEAPON_MODES),
		OPTION("Hitpoints", HitPoints, NOT_ELUDER),
		OPTION("SpawnDangers", SpawnDangers, ALL_MODES),
		OPTION("SpawnHealth", SpawnHealth, NOT_ELUDER),
		OPTION("SpawnMines", SpawnMines, NOT_ELUDER),
		OPTION("SpawnWeapons", SpawnWeapons, WEAPON_MODES),
		OPTION("RandomWeapons", RandomWeapons, WEAPON_MODES),
		OPTION("WeaponPersistence", WeaponPersistence, WEAPON_MODES),
		OPTION("FriendlyFire", FriendlyFire,
			   MODE(Normal) | MODE(ScoreMore) | MODE(Hunter) | MODE(Tag)),
		OPTION("RespawnItems", RespawnItems, NOT_ELUDER),
		OPTION("LightLevel", LightLevel, ALL_MODES),
		OPTION("PointGoal", Kills,
			   ALL_MODES & ~(MODE(Collector) | MODE(Scavenger))),
		OPTION("DangerDamage", DangerDamage, NOT_ELUDER),
		OPTION("TimeLimit", TimeLimit, ALL_MODES),
		OPTION("RespawnTime", RespawnTime, ALL_MODES),
	};

	for (int i = 0; i < arrlen(options); i++)
	{
		if (stricmp(token, options[i].key))
			continue;

		int n = seen[i]++;

		for (int mode = battle_Normal; mode < battle_NumBattleModes; mode++)
		{
			if ((options[i].modes & (1u << mode)) && n-- == 0)
			{
				byte *const base = (byte *)&BATTLE_Options[mode];
				int *const field = (int *)(base + options[i].offset);

				ReadValue(field);
				return;
			}
		}

		return;
	}
}

static void ValidateBattleOptions(void)
{
	for (int mode = battle_Normal; mode < battle_NumBattleModes; mode++)
	{
		battle_type *const options = &BATTLE_Options[mode];

		if (options->Speed > bo_fast_speed)
			options->Speed = bo_normal_speed;

		if (options->Ammo > bo_infinite_shots)
			options->Ammo = bo_normal_shots;

		if (options->LightLevel > bo_light_lightning)
			options->LightLevel = bo_light_normal;

		if (options->Kills < bo_kills_random)
			options->Kills = bo_kills_default;

		if (mode == battle_Hunter && options->TimeLimit == bo_time_infinite)
			options->TimeLimit = 99;
	}
}

boolean ParseBattleFile(void)
{
	extern specials BattleSpecialsTimes;
	int seen[32] = { 0 };

	const config_entry_t entries[] = {
		ENTRY_BOOL("ShowKillCount", BATTLE_ShowKillCount),
		ENTRY_INT("GodModeTime", BattleSpecialsTimes.GodModeTime),
		ENTRY_INT("DogModeTime", BattleSpecialsTimes.DogModeTime),
		ENTRY_INT("ShroomsModeTime", BattleSpecialsTimes.ShroomsModeTime),
		ENTRY_INT("ElastoModeTime", BattleSpecialsTimes.ElastoModeTime),
		ENTRY_INT("AsbestosVestTime", BattleSpecialsTimes.AsbestosVestTime),
		ENTRY_INT("BulletProofVestTime",
				  BattleSpecialsTimes.BulletProofVestTime),
		ENTRY_INT("GasMaskTime", BattleSpecialsTimes.GasMaskTime),
		ENTRY_INT("MercuryModeTime", BattleSpecialsTimes.MercuryModeTime),
		ENTRY_INT("GodModeRespawnTime", BattleSpecialsTimes.GodModeRespawnTime),
		ENTRY_INT("DogModeRespawnTime", BattleSpecialsTimes.DogModeRespawnTime),
		ENTRY_INT("ShroomsModeRespawnTime",
				  BattleSpecialsTimes.ShroomsModeRespawnTime),
		ENTRY_INT("ElastoModeRespawnTime",
				  BattleSpecialsTimes.ElastoModeRespawnTime),
		ENTRY_INT("AsbestosVestRespawnTime",
				  BattleSpecialsTimes.AsbestosVestRespawnTime),
		ENTRY_INT("BulletProofVestRespawnTime",
				  BattleSpecialsTimes.BulletProofVestRespawnTime),
		ENTRY_INT("GasMaskRespawnTime", BattleSpecialsTimes.GasMaskRespawnTime),
		ENTRY_INT("MercuryModeRespawnTime",
				  BattleSpecialsTimes.MercuryModeRespawnTime),
		ENTRY_BOOL("EKG", battlegibs),
	};

	if (!CheckVersion())
		return false;

	while (GetToken(true), !endofscript)
	{
		ReadEntry(entries, arrlen(entries));
		ReadBattleOption(seen);
		SkipLine();
	}

	ValidateBattleOptions();

	return true;
}

//******************************************************************************
//
// SetBattleDefaultValues ()
//
//******************************************************************************

void SetBattleDefaultValues(void)
{
	int index;

	//
	//  no config file, so select default values
	//
	for (index = battle_StandAloneGame; index < battle_NumBattleModes; index++)
	{
		BATTLE_Options[index].Gravity = NORMAL_GRAVITY;
		BATTLE_Options[index].Speed = bo_normal_speed;
		BATTLE_Options[index].Ammo = bo_normal_shots;
		BATTLE_Options[index].HitPoints = bo_default_hitpoints;
		BATTLE_Options[index].SpawnDangers = 1;
		BATTLE_Options[index].SpawnHealth = 1;
		BATTLE_Options[index].SpawnMines = 0;
		BATTLE_Options[index].SpawnWeapons = 1;
		BATTLE_Options[index].RespawnItems = 1;
		BATTLE_Options[index].RandomWeapons = 0;
		BATTLE_Options[index].WeaponPersistence = 0;
		BATTLE_Options[index].FriendlyFire = 1;
		BATTLE_Options[index].LightLevel = bo_light_normal;
		BATTLE_Options[index].Kills = bo_kills_default;
		BATTLE_Options[index].DangerDamage = bo_danger_normal;
		BATTLE_Options[index].TimeLimit = bo_time_infinite;
		BATTLE_Options[index].RespawnTime = bo_normal_respawn_time;
	}

	BATTLE_Options[battle_CaptureTheTriad].Kills = 1;
	BATTLE_Options[battle_Hunter].TimeLimit = 1;
	BATTLE_Options[battle_Eluder].SpawnHealth = 0;
	BATTLE_Options[battle_Eluder].RespawnItems = 0;
	BATTLE_Options[battle_Eluder].SpawnWeapons = 0;
	BATTLE_Options[battle_Eluder].FriendlyFire = 0;
	BATTLE_Options[battle_Collector].SpawnWeapons = 0;
	BATTLE_Options[battle_Collector].FriendlyFire = 0;
	BATTLE_Options[battle_Tag].SpawnWeapons = 0;
	battlegibs = false;
	BATTLE_ShowKillCount = true;
}

//******************************************************************************
//
// SetConfigDefaultValues ()
//
//******************************************************************************

void SetConfigDefaultValues(void)
{
	//
	//  no config file, so select default values
	//
	mouseenabled = true;

	gamepadenabled = true;
	viewsize = 7;
	mouseadjustment = 5;
	gammaindex = 0;
	gamestate.violence = 3;
	passwordstring[0] = 0x7d;
	passwordstring[1] = 0x7e;
	passwordstring[2] = 0x4a;
	passwordstring[3] = 0x2d;
	passwordstring[4] = 0x3b;
	passwordstring[5] = 0x6a;
	passwordstring[6] = 0x03;
	passwordstring[7] = 0x19;
	passwordstring[8] = 0x55;
	passwordstring[9] = 0x46;
	passwordstring[10] = 0x54;
	passwordstring[11] = 0x23;
	passwordstring[12] = 0x1c;
}

//******************************************************************************
//
// DeleteSoundFile ()
//
//******************************************************************************
void DeleteSoundFile(void)
{
	char *filename;

	filename = M_StringJoin(ApogeePath, PATH_SEP_STR, SoundName, NULL);
	unlink(filename); // Delete SOUND.ROT
	free(filename);
}

//******************************************************************************
//
// ReadConfig ()
//
//******************************************************************************

void ReadConfig(void)
{
	char *filename;

	filename = M_StringJoin(ApogeePath, PATH_SEP_STR, SoundName, NULL);
	SetSoundDefaultValues();

	if (access(filename, F_OK) == 0)
	{
		LoadScriptFile(filename);

		if (ParseSoundFile() == false)
		{
			DeleteSoundFile();
		}

		Z_Free(scriptbuffer);
	}

	ReadScores();
	free(filename);

	filename = M_StringJoin(ApogeePath, PATH_SEP_STR, ConfigName, NULL);
	SetConfigDefaultValues();
	if (access(filename, F_OK) == 0)
	{
		LoadScriptFile(filename);

		if (ParseConfigFile() == false)
		{
			unlink(filename); // Delete CONFIG.ROT
		}

		Z_Free(scriptbuffer);
	}
	free(filename);

	filename = M_StringJoin(ApogeePath, PATH_SEP_STR, BattleName, NULL);
	SetBattleDefaultValues();
	if (access(filename, F_OK) == 0)
	{
		LoadScriptFile(filename);

		if (ParseBattleFile() == false)
		{
			unlink(filename); // Delete BATTLE.ROT
		}

		Z_Free(scriptbuffer);
	}
	ConfigLoaded = true;
	free(filename);
}

//******************************************************************************
//
// CheckVendor ()
//
//******************************************************************************

#define VENDORDOC (rott_shareware ? "VENDOR.DOC" : "LICENSE.DOC")
#define VENDORLUMP (rott_shareware ? "VENDOR" : "LICENSE")

void CheckVendor(void)
{
	boolean saveout = false;
	int wadcrc;
	int filecrc;
	int size;
	int lump;
	byte *vendor;
	char *filename;

	filename = M_StringJoin(ApogeePath, PATH_SEP_STR, VENDORDOC, NULL);
	if (access(filename, F_OK) == 0)
	{
		size = LoadFile(filename, (void **)&vendor);
		filecrc = CalculateCRC(vendor, size);
		SafeFree(vendor);
		lump = W_GetNumForName(VENDORLUMP);
		vendor = W_CacheLumpNum(lump, PU_CACHE, CvtNull, 1);
		size = W_LumpLength(lump);
		wadcrc = CalculateCRC(vendor, size);
		if (wadcrc != filecrc)
			saveout = true;
	}
	else
		saveout = true;

	if (saveout == true)
	{
		lump = W_GetNumForName(VENDORLUMP);
		vendor = W_CacheLumpNum(lump, PU_CACHE, CvtNull, 1);
		size = W_LumpLength(lump);
		SaveFile(filename, vendor, size);
	}
	free(filename);
}

//******************************************************************************
//
// WriteParameter
//
//******************************************************************************

void WriteParameter(int file, const char *s1, int val)
{
	char s[50];

	// Write out Header
	SafeWriteString(file, (char *)s1);

	// Write out space character
	strcpy(&s[0], (const char *)"  ");
	SafeWriteString(file, &s[0]);

	// Write out value
	itoa(val, &s[0], 10);
	SafeWriteString(file, &s[0]);

	// Write out EOL character
	strcpy(&s[0], (const char *)"\n");
	SafeWriteString(file, &s[0]);
}

//******************************************************************************
//
// WriteParameterHex
//
//******************************************************************************

void WriteParameterHex(int file, const char *s1, int val)
{
	char s[50];

	// Write out Header
	SafeWriteString(file, (char *)s1);

	// Write out space character
	strcpy(&s[0], (const char *)"  $");
	SafeWriteString(file, &s[0]);

	// Write out value
	itoa(val, &s[0], 16);
	SafeWriteString(file, &s[0]);

	// Write out EOL character
	strcpy(&s[0], (const char *)"\n");
	SafeWriteString(file, &s[0]);
}

//******************************************************************************
//
// WriteScores ()
//
//******************************************************************************

void WriteScores(void)
{
	int file;
	char *filename;

	filename = M_StringJoin(ApogeePath, PATH_SEP_STR, ScoresName, NULL);
	file = SafeOpenWrite(filename);
	SafeWrite(file, &Scores, sizeof(Scores));
	close(file);
	free(filename);
}

//******************************************************************************
//
// WriteBattleConfig ()
//
//******************************************************************************

void WriteBattleConfig(void)

{
	int file;
	int index;
	char *filename;
	extern specials BattleSpecialsTimes;

	// Write Battle File
	filename = M_StringJoin(ApogeePath, PATH_SEP_STR, BattleName, NULL);
	file =
		open(filename, O_RDWR | O_TEXT | O_CREAT | O_TRUNC, S_IREAD | S_IWRITE);

	if (file == -1)
	{
		Error("Error opening %s: %s", filename, strerror(errno));
	}

	free(filename);

	// Write out BATTLECONFIG header
	SafeWriteString(
		file,
		";Rise of the Triad Battle Configuration File\n"
		";                  (c) 1995\n"
		";\n"
		";You may change these options at you own risk.  Using any values\n"
		";other than the ones documented may make the game unplayable.\n"
		";If this happens, you may delete this file (BATTLE.ROT) and ROTT\n"
		";will recreate it with the default values selected.\n"
		";\n"
		";With that in mind, have fun!\n"
		";\n"
		"\n");

	// Write out Version
	WriteParameter(file, "Version                        ", ROTTVERSION);

	// Write out BATTLE_ShowKillPics
	SafeWriteString(file, "\n;\n");
	WriteParameter(file, "; Yes                        - ", 1);
	WriteParameter(file, "; No                         - ", 0);
	WriteParameter(file, "ShowKillCount                  ",
				   BATTLE_ShowKillCount);

	// Write out specials' times
	SafeWriteString(
		file, "\n;\n"
			  "; These are the time in seconds of the various powerups.\n"
			  "; You could modify these to give you infinite Mercury mode,\n"
			  "; stronger vests, or to make them persistent.\n;\n");

	WriteParameter(file, "GodModeTime                ",
				   BattleSpecialsTimes.GodModeTime);
	WriteParameter(file, "DogModeTime                ",
				   BattleSpecialsTimes.DogModeTime);
	WriteParameter(file, "ShroomsModeTime            ",
				   BattleSpecialsTimes.ShroomsModeTime);
	WriteParameter(file, "ElastoModeTime             ",
				   BattleSpecialsTimes.ElastoModeTime);
	WriteParameter(file, "AsbestosVestTime           ",
				   BattleSpecialsTimes.AsbestosVestTime);
	WriteParameter(file, "BulletProofVestTime        ",
				   BattleSpecialsTimes.BulletProofVestTime);
	WriteParameter(file, "GasMaskTime                ",
				   BattleSpecialsTimes.GasMaskTime);
	WriteParameter(file, "MercuryModeTime            ",
				   BattleSpecialsTimes.MercuryModeTime);
	WriteParameter(file, "GodModeRespawnTime         ",
				   BattleSpecialsTimes.GodModeRespawnTime);
	WriteParameter(file, "DogModeRespawnTime         ",
				   BattleSpecialsTimes.DogModeRespawnTime);
	WriteParameter(file, "ShroomsModeRespawnTime     ",
				   BattleSpecialsTimes.ShroomsModeRespawnTime);
	WriteParameter(file, "ElastoModeRespawnTime      ",
				   BattleSpecialsTimes.ElastoModeRespawnTime);
	WriteParameter(file, "AsbestosVestRespawnTime    ",
				   BattleSpecialsTimes.AsbestosVestRespawnTime);
	WriteParameter(file, "BulletProofVestRespawnTime ",
				   BattleSpecialsTimes.BulletProofVestRespawnTime);
	WriteParameter(file, "GasMaskRespawnTime         ",
				   BattleSpecialsTimes.GasMaskRespawnTime);
	WriteParameter(file, "MercuryModeRespawnTime     ",
				   BattleSpecialsTimes.MercuryModeRespawnTime);

	// Write out battlegibs
	SafeWriteString(file, "\n;\n");
	WriteParameter(file, "; Yes                        - ", 1);
	WriteParameter(file, "; No                         - ", 0);
	WriteParameter(file, "EKG                            ", battlegibs);

	// Describe options

	// Write out Gravity
	SafeWriteString(file, "\n"
						  ";\n"
						  "; Here is a description of the possible values for"
						  " each option:\n"
						  ";\n"
						  "; Gravity options:\n");
	WriteParameter(file, ";    Low Gravity             - ", LOW_GRAVITY);
	WriteParameter(file, ";    Normal Gravity          - ", NORMAL_GRAVITY);
	WriteParameter(file, ";    High Gravity            - ", HIGH_GRAVITY);

	// Write out Speed
	SafeWriteString(file, ";\n"
						  "; Speed options:\n");
	WriteParameter(file, ";    Normal Speed            - ", bo_normal_speed);
	WriteParameter(file, ";    Fast Speed              - ", bo_fast_speed);

	// Write out Ammo
	SafeWriteString(file, ";\n"
						  "; Ammo options:\n");
	WriteParameter(file, ";    One Shot                - ", bo_one_shot);
	WriteParameter(file, ";    Normal Shots            - ", bo_normal_shots);
	WriteParameter(file, ";    Infinite Shots          - ", bo_infinite_shots);

	// Write out Hit Points
	SafeWriteString(file, ";\n"
						  "; Hitpoint options:\n");
	WriteParameter(file, ";    Character Hitpoints     - ",
				   bo_character_hitpoints);
	WriteParameter(file, ";       1 Hitpoint           - ", 1);
	WriteParameter(file, ";      25 Hitpoints          - ", 25);
	WriteParameter(file, ";     100 Hitpoints          - ", 100);
	WriteParameter(file, ";     500 Hitpoints          - ", 500);
	WriteParameter(file, ";     250 Hitpoints          - ", 250);
	WriteParameter(file, ";    4000 Hitpoints          - ", 4000);

	// Write out Danger Spawning
	SafeWriteString(file, ";\n"
						  "; SpawnDangers options:\n"
						  ";    Spawn Dangers           -   1\n"
						  ";    Don't Spawn Dangers     -   0\n");

	// Write out Health Spawning
	SafeWriteString(file, ";\n"
						  "; SpawnHealth options:\n"
						  ";    Spawn Health            -   1\n"
						  ";    Don't Spawn Health      -   0\n");

	// Write out Mine Spawning
	SafeWriteString(file, ";\n"
						  "; SpawnMines options:\n"
						  ";    Spawn Mines             -   1\n"
						  ";    Don't Spawn Mines       -   0\n");

	// Write out Weapon Spawning
	SafeWriteString(file, ";\n"
						  "; SpawnWeapons options:\n"
						  ";    Spawn Weapons           -   1\n"
						  ";    Don't Spawn Weapons     -   0\n");

	// Write out Random Weapons
	SafeWriteString(file, ";\n"
						  "; RandomWeapons options:\n"
						  ";    Randomize Weapons       -   1\n"
						  ";    Don't Randomize Weapons -   0\n");

	// Write out Weapon Persistence
	SafeWriteString(file, ";\n"
						  "; WeaponPersistence options:\n"
						  ";    Weapons Persist         -   1\n"
						  ";    Weapons don't Persist   -   0\n");

	// Write out Friendly Fire
	SafeWriteString(file, ";\n"
						  "; FriendlyFire options:\n"
						  ";    Penalize Friendly Fire  -   1\n"
						  ";    No penalty              -   0\n");

	// Write out Respawn Items
	SafeWriteString(file, ";\n"
						  "; RespawnItems options:\n"
						  ";    Respawn Items           -   1\n"
						  ";    Don't Respawn Items     -   0\n");

	// Write out Light Level
	SafeWriteString(file, ";\n"
						  "; LightLevel options:\n");
	WriteParameter(file, ";    Dark                    - ", bo_light_dark);
	WriteParameter(file, ";    Normal Light Levels     - ", bo_light_normal);
	WriteParameter(file, ";    Bright                  - ", bo_light_bright);
	WriteParameter(file, ";    Fog                     - ", bo_light_fog);
	WriteParameter(file, ";    Periodic light          - ", bo_light_periodic);
	WriteParameter(file, ";    Lightning               - ", bo_light_lightning);

	// Write out Point Goal
	SafeWriteString(file, ";\n"
						  "; PointGoal options:\n");
	WriteParameter(file, ";           1 Point          - ", 1);
	WriteParameter(file, ";           5 Points         - ", 5);
	WriteParameter(file, ";          11 Points         - ", 11);
	WriteParameter(file, ";          21 Points         - ", 21);
	WriteParameter(file, ";          50 Points         - ", 50);
	WriteParameter(file, ";         100 Points         - ", 100);
	WriteParameter(file, ";      Random Points         - ", bo_kills_random);
	WriteParameter(file, ";       Blind Points         - ", bo_kills_blind);
	WriteParameter(file, ";    Infinite Points         - ", bo_kills_infinite);

	// Write out Danger Damage
	SafeWriteString(file, ";\n"
						  "; DangerDamage options:\n");
	WriteParameter(file, ";    Normal Damage           - ", bo_danger_normal);
	WriteParameter(file, ";    Low Damage              - ", bo_danger_low);
	WriteParameter(file, ";    Kill                    - ", bo_danger_kill);

	// Write out TimeLimit
	SafeWriteString(file, ";\n"
						  "; TimeLimit options:\n");
	WriteParameter(file, ";     1 minute               - ", 1);
	WriteParameter(file, ";     2 minute               - ", 2);
	WriteParameter(file, ";     5 minutes              - ", 5);
	WriteParameter(file, ";    10 minutes              - ", 10);
	WriteParameter(file, ";    21 minutes              - ", 21);
	WriteParameter(file, ";    30 minutes              - ", 30);
	WriteParameter(file, ";    99 minutes              - ", 99);
	WriteParameter(file, ";    No limit                - ", bo_time_infinite);

	// Write out RespawnTime
	SafeWriteString(file, ";\n"
						  "; RespawnTime options:\n");
	WriteParameter(file, ";     1 second               - ", 1);
	WriteParameter(file, ";     1 minute               - ", 60);
	WriteParameter(file, ";     2 minutes              - ", 120);
	WriteParameter(file, ";       normal               - ",
				   bo_normal_respawn_time);

	for (index = battle_Normal; index < battle_NumBattleModes; index++)
	{
		SafeWriteString(file, "\n;\n");
		switch (index)
		{
			case battle_Normal:
				SafeWriteString(file, "; Standard battle options\n;\n");
				break;

			case battle_ScoreMore:
				SafeWriteString(file, "; Score More battle options\n;\n");
				break;

			case battle_Collector:
				SafeWriteString(file, "; Collector battle options\n;\n");
				break;

			case battle_Scavenger:
				SafeWriteString(file, "; Scavenger battle options\n;\n");
				break;

			case battle_Hunter:
				SafeWriteString(file, "; Hunter battle options\n;\n");
				break;

			case battle_Tag:
				SafeWriteString(file, "; Tag battle options\n;\n");
				break;

			case battle_Eluder:
				SafeWriteString(file, "; Eluder battle options\n;\n");
				break;

			case battle_Deluder:
				SafeWriteString(file, "; Deluder battle options\n;\n");
				break;

			case battle_CaptureTheTriad:
				SafeWriteString(file,
								"; Capture the Triad battle options\n;\n");
				break;
		}

		// Write out Gravity
		WriteParameter(file, "Gravity          ",
					   BATTLE_Options[index].Gravity);

		// Write out Speed
		WriteParameter(file, "Speed            ", BATTLE_Options[index].Speed);

		if ((index != battle_Collector) && (index != battle_Tag) &&
			(index != battle_Eluder))
		{
			// Write out Ammo
			WriteParameter(file, "Ammo             ",
						   BATTLE_Options[index].Ammo);
		}

		if (index != battle_Eluder)
		{
			// Write out Hit Points
			WriteParameter(file, "Hitpoints        ",
						   BATTLE_Options[index].HitPoints);
		}

		// Write out Danger Spawning
		WriteParameter(file, "SpawnDangers     ",
					   BATTLE_Options[index].SpawnDangers);

		if (index != battle_Eluder)
		{
			// Write out Health Spawning
			WriteParameter(file, "SpawnHealth      ",
						   BATTLE_Options[index].SpawnHealth);

			// Write out Mine Spawning
			WriteParameter(file, "SpawnMines       ",
						   BATTLE_Options[index].SpawnMines);
		}

		if ((index != battle_Collector) && (index != battle_Tag) &&
			(index != battle_Eluder))
		{
			// Write out Weapon Spawning
			WriteParameter(file, "SpawnWeapons     ",
						   BATTLE_Options[index].SpawnWeapons);

			// Write out Random Weapons
			WriteParameter(file, "RandomWeapons    ",
						   BATTLE_Options[index].RandomWeapons);

			// Write out Weapon Persistence
			WriteParameter(file, "WeaponPersistence",
						   BATTLE_Options[index].WeaponPersistence);
		}

		if ((index == battle_Normal) || (index == battle_ScoreMore) ||
			(index == battle_Hunter) || (index == battle_Tag))
		{
			// Write out Friendly Fire
			WriteParameter(file, "FriendlyFire     ",
						   BATTLE_Options[index].FriendlyFire);
		}

		if (index != battle_Eluder)
		{
			// Write out Respawn Items
			WriteParameter(file, "RespawnItems     ",
						   BATTLE_Options[index].RespawnItems);
		}

		// Write out Light Level
		WriteParameter(file, "LightLevel       ",
					   BATTLE_Options[index].LightLevel);

		if ((index != battle_Collector) && (index != battle_Scavenger))
		{
			// Write out Point Goal
			WriteParameter(file, "PointGoal        ",
						   BATTLE_Options[index].Kills);
		}

		if (index != battle_Eluder)
		{
			// Write out Danger Damage
			WriteParameter(file, "DangerDamage     ",
						   BATTLE_Options[index].DangerDamage);
		}

		// Write out TimeLimit
		WriteParameter(file, "TimeLimit        ",
					   BATTLE_Options[index].TimeLimit);

		// Write out RespawnTime
		WriteParameter(file, "RespawnTime      ",
					   BATTLE_Options[index].RespawnTime);
	}

	close(file);
}

//******************************************************************************
//
// WriteSoundConfig ()
//
//******************************************************************************

void WriteSoundConfig(void)

{
	int file;
	char *filename;

	if (!WriteSoundFile)
	{
		return;
	}

	filename = M_StringJoin(ApogeePath, PATH_SEP_STR, SoundName, NULL);
	file =
		open(filename, O_RDWR | O_TEXT | O_CREAT | O_TRUNC, S_IREAD | S_IWRITE);

	if (file == -1)
		Error("Error opening %s: %s", filename, strerror(errno));

	free(filename);

	// Write out ROTTSOUND header

	SafeWriteString(file, ";Rise of the Triad Sound File\n");
	SafeWriteString(file, ";                  (c) 1995\n\n");

	// Write out Version

	WriteParameter(file, "Version          ", ROTTVERSION);

	// Write out Music Mode

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; Music Modes\n");
	SafeWriteString(file, "; 0  -  Off\n");
	SafeWriteString(file, "; 1  -  FluidSynth\n");
	SafeWriteString(file, "; 2  -  libADLMIDI\n");
	WriteParameter(file, "MusicMode        ", MusicMode);

	// Write out FX Mode

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; FX Modes\n");
	SafeWriteString(file, "; 0  -  Off\n");
	SafeWriteString(file, "; 1  -  On\n");
	WriteParameter(file, "FXMode           ", FXMode);

	// Write in Music Volume

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; Music Volume\n");
	SafeWriteString(file, "; (low) 0 - 255 (high)\n");
	WriteParameter(file, "MusicVolume    ", MUvolume);

	// Write in FX Volume

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; FX Volume\n");
	SafeWriteString(file, "; (low) 0 - 255 (high)\n");
	WriteParameter(file, "FXVolume       ", FXvolume);

	// Write out numvoices

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; Number of Voices\n");
	SafeWriteString(file, "; 1 - 8\n");
	WriteParameter(file, "NumVoices        ", NumVoices);

	// Write out numchannels

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; Stereo or Mono\n");
	SafeWriteString(file, "; 1 - Mono\n");
	SafeWriteString(file, "; 2 - Stereo\n");
	WriteParameter(file, "NumChannels      ", NumChannels);

	// Write out numbits

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; Resolution\n");
	SafeWriteString(file, "; 8 bit\n");
	SafeWriteString(file, "; 16 bit\n");
	WriteParameter(file, "NumBits          ", NumBits);

	// Write out stereo reversal

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; ReverseStereo\n");
	SafeWriteString(file, "; 0 no reversal\n");
	SafeWriteString(file, "; 1 reverse stereo\n");
	WriteParameter(file, "StereoReverse      ", stereoreversed);

	// Write out PitchShift

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; 1 - Pitch Shifting on\n");
	SafeWriteString(file, "; 0 - Pitch Shifting off\n");
	WriteParameter(file, "PitchShift       ", PitchShift);
	WriteParameter(file, "Audio3D          ", audio3d);
	WriteParameter(file, "HRTF             ", hrtf);

	// Write out Soundfont path

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; Soundfont path\n");
	SafeWriteString(file, "Soundfont      ");
	SafeWriteString(file, soundfont_cfg);
	SafeWriteString(file, "\n");

	close(file);
}

//******************************************************************************
//
// WriteConfig ()
//
//******************************************************************************

void WriteConfig(void)
{
	int file;
	char *filename;
	char passwordtemp[50];
	static int inconfig = 0;

	if (inconfig > 0)
		return;

	inconfig++;

	if (!ConfigLoaded)
	{
		return;
	}

	// Write Sound File
	WriteSoundConfig();

	// Write Config, Battle and Score files
	WriteScores();
	WriteBattleConfig();

	filename = M_StringJoin(ApogeePath, PATH_SEP_STR, ConfigName, NULL);
	file =
		open(filename, O_RDWR | O_TEXT | O_CREAT | O_TRUNC, S_IREAD | S_IWRITE);

	if (file == -1)
		Error("Error opening %s: %s", filename, strerror(errno));

	free(filename);

	// Write out ROTTCONFIG header

	SafeWriteString(file, ";Rise of the Triad Configuration File\n");
	SafeWriteString(file, ";                  (c) 1995\n\n");

	// Write out Version

	WriteParameter(file, "Version          ", ROTTVERSION);

	// Write out MouseEnabled

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; 1 - Mouse Enabled\n");
	SafeWriteString(file, "; 0 - Mouse Disabled\n");
	WriteParameter(file, "MouseEnabled     ", mouseenabled);

	// Write out UseMouseLook
	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; 1 - UseMouseLook Enabled\n");
	SafeWriteString(file, "; 0 - UseMouseLook Disabled\n");
	WriteParameter(file, "UseMouseLook     ", usemouselook);

	// Write out InverseMouse
	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; 1 - Normal Mouse Enabled\n");
	SafeWriteString(file, "; -1 - Inverse Mouse Enabled\n");
	WriteParameter(file, "InverseMouse     ", inverse_mouse);

	// Write out CrossHair
	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; 1 - CrossHair Enabled\n");
	SafeWriteString(file, "; 0 - CrossHair Disabled\n");
	WriteParameter(file, "CrossHair        ", iG_aimCross);

	// Write out JoystickEnabled

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; 1 - Gamepad Enabled\n");
	SafeWriteString(file, "; 0 - Gamepad Disabled\n");
	WriteParameter(file, "JoystickEnabled  ", gamepadenabled);

	// Write out fullscreen
	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; 0 - Start in windowed mode\n");
	SafeWriteString(file, "; 1 - Start in fullscreen mode\n");
	WriteParameter(file, "FullScreen       ", sdl_fullscreen);

	// Write out resolution
	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; Screen Resolution, supported resolutions: \n");
	SafeWriteString(file, "; 320x200 and 640x400\n");
	WriteParameter(file, "ScreenWidth      ", iGLOBAL_SCREENWIDTH);
	WriteParameter(file, "ScreenHeight     ", iGLOBAL_SCREENHEIGHT);

	// Write out ViewSize

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; Size of View port.\n");
	SafeWriteString(file, "; (smallest) 0 - 10 (largest)\n");
	WriteParameter(file, "ViewSize         ", viewsize);

	// Write out MouseAdjustment

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; Sensitivity of Mouse\n");
	SafeWriteString(file, "; (lowest) 0 - 16 (highest)\n");
	WriteParameter(file, "MouseAdjustment  ", mouseadjustment);
	WriteParameter(file, "MouseAdjustmentY ", mouseadjustment_y);
	WriteParameter(file, "MouseAdjustmentY2 ", mouseadjustment_y2);

	// Write out threshold

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; Deadzone of the gamepad sticks\n");
	SafeWriteString(file, "; (smallest) 1 - 15 (largest)\n");
	WriteParameter(file, "Threshold        ", threshold);

	// Write in Auto Detail

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; 1 - Auto Detail on\n");
	SafeWriteString(file, "; 0 - Auto Detail off\n");
	WriteParameter(file, "AutoDetail       ", AutoDetailOn);

	// Write in Light Dim

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; 1 - Light Diminishing on\n");
	SafeWriteString(file, "; 0 - Light Diminishing off\n");
	WriteParameter(file, "LightDim         ", fulllight);

	// Write in Bobbin' On

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; 1 - Bobbing on\n");
	SafeWriteString(file, "; 0 - Bobbing off\n");
	WriteParameter(file, "BobbingOn        ", BobbinOn);

	// Write in Double Click Speed

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; (slowest) 50 - 5 (fastest)\n");
	WriteParameter(file, "DoubleClickSpeed ", DoubleClickSpeed);

	// Write in Menu Flip Speed

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; Menu Flip Speed\n");
	SafeWriteString(file, "; (slowest) 100 - 5 (fastest)\n");
	WriteParameter(file, "MenuFlipSpeed    ", Menuflipspeed);

	// Write in Detail Level

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; 0 - Detail Level Low\n");
	SafeWriteString(file, "; 1 - Detail Level Medium\n");
	SafeWriteString(file, "; 2 - Detail Level High\n");
	WriteParameter(file, "DetailLevel      ", DetailLevel);

	// Write in Floor and Ceiling

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; 1 - Floor and Ceiling on\n");
	SafeWriteString(file, "; 0 - Floor and Ceiling off\n");
	WriteParameter(file, "FloorCeiling     ", fandc);

	// Write in DisableMessages

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; 1 - Messages on\n");
	SafeWriteString(file, "; 0 - Messages off\n");
	WriteParameter(file, "Messages         ", MessagesEnabled);

	// Write in AutoRun

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; 1 - AutoRun on\n");
	SafeWriteString(file, "; 0 - AutoRun off\n");
	WriteParameter(file, "AutoRun          ", gamestate.autorun);

	// Write in GammaIndex

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; 0 - Gamma Correction level 1\n");
	SafeWriteString(file, "; 1 - Gamma Correction level 2\n");
	SafeWriteString(file, "; 2 - Gamma Correction level 3\n");
	SafeWriteString(file, "; 3 - Gamma Correction level 4\n");
	SafeWriteString(file, "; 4 - Gamma Correction level 5\n");
	WriteParameter(file, "GammaIndex       ", gammaindex);

	// Write out screen saver time
	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; Minutes before screen blanking\n");
	WriteParameter(file, "BlankTime        ", blanktime / (VBLCOUNTER * 60));

	// Write out keys

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; Scan codes for keyboard buttons\n");
	WriteParameter(file, "Fire             ", buttonscan[0]);
	WriteParameter(file, "Strafe           ", buttonscan[1]);
	WriteParameter(file, "Run              ", buttonscan[2]);
	WriteParameter(file, "Use              ", buttonscan[3]);
	WriteParameter(file, "LookUp           ", buttonscan[4]);
	WriteParameter(file, "LookDn           ", buttonscan[5]);
	WriteParameter(file, "Swap             ", buttonscan[6]);
	WriteParameter(file, "Drop             ", buttonscan[7]);
	WriteParameter(file, "TargetUp         ", buttonscan[8]);
	WriteParameter(file, "TargetDn         ", buttonscan[9]);
	WriteParameter(file, "SelPistol        ", buttonscan[10]);
	WriteParameter(file, "SelDualPistol    ", buttonscan[11]);
	WriteParameter(file, "SelMP40          ", buttonscan[12]);
	WriteParameter(file, "SelMissile       ", buttonscan[13]);
	WriteParameter(file, "AutoRunKey       ", buttonscan[14]);
	WriteParameter(file, "LiveRemRid       ", buttonscan[15]);
	WriteParameter(file, "StrafeLeft       ", buttonscan[16]);
	WriteParameter(file, "StrafeRight      ", buttonscan[17]);
	WriteParameter(file, "VolteFace        ", buttonscan[18]);
	WriteParameter(file, "Aim              ", buttonscan[19]);
	WriteParameter(file, "Forward          ", buttonscan[20]);
	WriteParameter(file, "Right            ", buttonscan[21]);
	WriteParameter(file, "Backward         ", buttonscan[22]);
	WriteParameter(file, "Left             ", buttonscan[23]);
	WriteParameter(file, "Map              ", buttonscan[24]);
	WriteParameter(file, "SendMessage      ", buttonscan[25]);
	WriteParameter(file, "DirectMessage    ", buttonscan[26]);

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; Mouse buttons\n");

	WriteParameter(file, "MouseButton0     ", buttonmouse[0]);
	WriteParameter(file, "MouseButton1     ", buttonmouse[1]);
	WriteParameter(file, "MouseButton2     ", buttonmouse[2]);
	WriteParameter(file, "DblClickB0       ", buttonmouse[3]);
	WriteParameter(file, "DblClickB1       ", buttonmouse[4]);
	WriteParameter(file, "DblClickB2       ", buttonmouse[5]);

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; Gamepad buttons\n");

	WriteParameter(file, "JoyButton0       ", buttongamepad[0]);
	WriteParameter(file, "JoyButton1       ", buttongamepad[1]);
	WriteParameter(file, "JoyButton2       ", buttongamepad[2]);
	WriteParameter(file, "JoyButton3       ", buttongamepad[3]);

	// Write out DefaultDifficulty
	SafeWriteString(file, "\n;\n");
	WriteParameter(file, "; Easy             - ", gd_baby);
	WriteParameter(file, "; Medium           - ", gd_easy);
	WriteParameter(file, "; Hard             - ", gd_medium);
	WriteParameter(file, "; Crezzy           - ", gd_hard);
	WriteParameter(file, "DefaultDifficulty    ", DefaultDifficulty);

	// Write out DefaultPlayerCharacter
	SafeWriteString(file, "\n;\n");
	WriteParameter(file, "; Taradino Cassatt   - ", 0);
	WriteParameter(file, "; Thi Barrett        - ", 1);
	WriteParameter(file, "; Doug Wendt         - ", 2);
	WriteParameter(file, "; Lorelei Ni         - ", 3);
	WriteParameter(file, "; Ian Paul Freeley   - ", 4);
	WriteParameter(file, "DefaultPlayerCharacter ", DefaultPlayerCharacter);

	// Write out DefaultPlayerColor
	SafeWriteString(file, "\n;\n");
	WriteParameter(file, "; Gray             - ", 0);
	WriteParameter(file, "; Brown            - ", 1);
	WriteParameter(file, "; Black            - ", 2);
	WriteParameter(file, "; Tan              - ", 3);
	WriteParameter(file, "; Red              - ", 4);
	WriteParameter(file, "; Olive            - ", 5);
	WriteParameter(file, "; Blue             - ", 6);
	WriteParameter(file, "; White            - ", 7);
	WriteParameter(file, "; Green            - ", 8);
	WriteParameter(file, "; Purple           - ", 9);
	WriteParameter(file, "; Orange           - ", 10);
	WriteParameter(file, "DefaultPlayerColor   ", DefaultPlayerColor);

	// Writeout password Password string
	SafeWriteString(file, "\n;\nSecretPassword         ");
	memset(passwordtemp, 0, sizeof(passwordtemp));
	ConvertPasswordStringToString(&passwordtemp[0]);
	SafeWriteString(file, &passwordtemp[0]);
	SafeWriteString(file, "\n");

	SafeWriteString(file, "\n;\n");
	SafeWriteString(file, "; Scan code for the pause key\n");
	WriteParameter(file, "Pause            ", buttonscan[bt_pause]);

	for (int i = gp_lb; i < NUMGAMEPADINPUTS; i++)
	{
		char key[24];

		snprintf(key, sizeof(key), "JoyButton%-8d", i);
		WriteParameter(file, key, buttongamepad[i]);
	}

	close(file);
	inconfig--;
}

//****************************************************************************
//
// GetAlternatePath ()
//
//****************************************************************************

void GetAlternatePath(char *tokenstr, AlternateInformation *info)
{
	info->path = ".";
	GetToken(true);
	if (!stricmp(token, tokenstr))
	{
		GetTokenEOL(false);
		info->path = M_StringDuplicate(name);
	}
}

//****************************************************************************
//
// GetAlternateFile ()
//
//****************************************************************************

void GetAlternateFile(char *tokenstr, AlternateInformation *info)
{
	// Read in remote sound file
	//
	info->file = "foo.foo";
	GetToken(true);
	if (!stricmp(token, tokenstr))
	{
		if (TokenAvailable() == true)
		{
			GetToken(false);
			if (stricmp(token, "~"))
			{
				if (rott_shareware)
				{
					printf("Alternate file %s ignored.\n", token);
					info->file = "";
				}
				else
				{
					info->avail = true;
					info->file = M_StringDuplicate(token);
				}
			}
		}
	}
}

//****************************************************************************
//
// ReadSETUPFiles ()
//
//****************************************************************************

void ReadSETUPFiles(void)
{
	char *filename;
	int i;

	RemoteSounds.avail = false;
	//   PlayerGraphics.avail = false;
	GameLevels.avail = false;
	BattleLevels.avail = false;

	filename = M_StringJoin(ApogeePath, PATH_SEP_STR, CONFIG, NULL);
	if (access(filename, F_OK) == 0)
	{
		LoadScriptFile(filename);

		GetTokenEOL(true); // MODEMNAME
		GetTokenEOL(true); // MODEMINITSTR
		GetTokenEOL(true); // MODEMHANGUP
		GetTokenEOL(true); // RATE
		GetTokenEOL(true); // COMPORT
		GetTokenEOL(true); // IRQ
		GetTokenEOL(true); // UART
		GetTokenEOL(true); // PULSE
		GetTokenEOL(true); // AUTOMATICDIALOUT

		GetAlternatePath("REMOTESOUNDPATH", &RemoteSounds);
		//      GetAlternatePath ("PLAYERGRAPHICSPATH", &PlayerGraphics);
		GetAlternatePath("GAMELEVELPATH", &GameLevels);
		GetAlternatePath("BATTLELEVELPATH", &BattleLevels);

		// Get CodeName
		GetToken(true);
		if (stricmp(token, "CODENAME"))
			Error("Can't find %s token.\n", "CODENAME");

		GetTokenEOL(false);
		memset(&CodeName[0], 0, sizeof(CodeName));
		if (stricmp(name, "~"))
		{

			// Get First (MAXCODENAMELENGTH-1) characters
			for (i = 0; i < MAXCODENAMELENGTH - 1; i++)
				CodeName[i] = name[i];
		}
		GetTokenEOL(true); // NUMPLAYERS
		GetTokenEOL(true); // NETWORKSOCKET
		GetTokenEOL(true); // DEFAULT
		for (i = 0; i < 14; i++)
			GetTokenEOL(true); // NUMBERLIST

		memset(CommbatMacros, 0, sizeof(CommbatMacros));

		for (i = 0; i < MAXMACROS; i++)
		{
			GetToken(true);

			GetTokenEOL(true);

			if (name[0] != '~')
			{
				memcpy(&CommbatMacros[i].macro[0], &name[0], strlen(name));
				CommbatMacros[i].avail = 1;
			}
		}

		Z_Free(scriptbuffer);
	}
	free(filename);

	filename = M_StringJoin(ApogeePath, PATH_SEP_STR, ROTT, NULL);
	if (access(filename, F_OK) == 0)
	{
		LoadScriptFile(filename);

		GetTokenEOL(true); // PHONENUMBER

		GetAlternateFile("REMOTESOUNDFILE", &RemoteSounds);
		//      GetAlternateFile ("PLAYERGRAPHICSFILE", &PlayerGraphics);
		GetAlternateFile("GAMELEVELFILE", &GameLevels);
		GetAlternateFile("COMMBATLEVELFILE", &BattleLevels);

		Z_Free(scriptbuffer);

		unlink(filename); // Delete ROTT.ROT
	}
	free(filename);
}
