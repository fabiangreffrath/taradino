/*
	Copyright (C) 1994-1995 Apogee Software, Ltd.
	Copyright (C) 2005-2014 Simon Howard
	Copyright (C) 2023 Fabian Greffrath

	This program is free software; you can redistribute it and/or
	modify it under the terms of the GNU General Public License
	as published by the Free Software Foundation; either version 2
	of the License, or (at your option) any later version.

	This program is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

	See the GNU General Public License for more details.
*/

#include <sys/stat.h>

#include <SDL3/SDL.h>

#include "m_misc.h"
#include "rt_util.h"

#ifndef _WIN32
#include <pwd.h>
#endif

/*
 * storefronts
 *
 * retrieve ROTT data directories from various digital storefronts
 *
 * supported:
 * - steam
 * - heroic
 * - gog
 */

#ifdef _WIN32

/* format strings for potential data paths relative to a drive */
/* TODO: use the registry to query some of these */
static const char *storefront_paths[] = {
	/* steam - classic rott */
	"\\Program Files (x86)\\Steam\\steamapps\\common\\Rise of the Triad Dark "
	"War\\Rise of the Triad - Dark War\\",
	/* steam - ludicrous edition */
	"\\Program Files (x86)\\Steam\\steamapps\\common\\Rise of the Triad - "
	"Ludicrous Edition\\",
	/* steam - ludicrous edition (assets) */
	"\\Program Files (x86)\\Steam\\steamapps\\common\\Rise of the Triad - "
	"Ludicrous Edition\\assets\\",
	/* gog - ludicrous edition */
	"\\GOG Games\\Rise of the Triad - Ludicrous Edition\\",
	"\\Program Files (x86)\\GOG Galaxy\\Games\\Rise of the Triad - Ludicrous Edition",
	/* gog - ludicrous edition (assets) */
	"\\GOG Games\\Rise of the Triad - Ludicrous Edition\\assets\\",
	"\\Program Files (x86)\\GOG Galaxy\\Games\\Rise of the Triad - Ludicrous Edition\\assets",
	/* gog - classic rott */
	"\\GOG Games\\Rise of the Triad\\",
	"\\Program Files (x86)\\GOG Galaxy\\Games\\Rise of the Triad",
	/* original ms-dos installers */
	"\\ROTT\\"
};

/* format strings for potential data paths relative to %USERPROFILE% */
static const char *storefront_paths_home[] = {
	/* steam - ludicrous edition (savegames) */
	"\\Saved Games\\Nightdive Studios\\Rise of the Triad - Ludicrous Edition\\",
	/* steam - ludicrous edition (user mapsets) */
	"\\Saved Games\\Nightdive Studios\\Rise of the Triad - Ludicrous "
	"Edition\\projects\\"
};

static const int num_storefront_paths_home =
	sizeof(storefront_paths_home) / sizeof(const char *);

#else

/* format strings for potential data paths relative to $HOME */
/* these are all the default or expected paths, if the user customized it, oh
 * well... */
static const char *storefront_paths[] = {
	/* steam - classic rott */
	"/.steam/steam/steamapps/common/Rise of the Triad Dark War/Rise of the "
	"Triad - Dark War/",
	/* steam - ludicrous edition */
	"/.steam/steam/steamapps/common/Rise of the Triad - Ludicrous Edition/",
	/* steam - ludicrous edition (assets) */
	"/.steam/steam/steamapps/common/Rise of the Triad - Ludicrous "
	"Edition/assets/",
	/* steam - ludicrous edition (savegames) */
	"/.steam/steam/steamapps/compatdata/1421490/pfx/drive_c/users/steamuser/"
	"Saved Games/Nightdive Studios/Rise of the Triad - Ludicrous Edition/",
	/* steam - ludicrous edition (user mapsets) */
	"/.steam/steam/steamapps/compatdata/1421490/pfx/drive_c/users/steamuser/"
	"Saved Games/Nightdive Studios/Rise of the Triad - Ludicrous "
	"Edition/projects/",
	/* heroic - classic rott */
	"/Games/Heroic/Rise of the Triad/data/",
	/* gog - ludicrous edition (wine) */
	"/.wine/drive_c/GOG Games/Rise of the Triad - Ludicrous Edition/",
	/* gog - ludicrous edition (wine) (assets) */
	"/.wine/drive_c/GOG Games/Rise of the Triad - Ludicrous Edition/assets/",
	/* gog - ludicrous edition (native) */
	"/GOG Games/Rise of the Triad - Ludicrous Edition/",
	/* gog - ludicrous edition (native) (assets) */
	"/GOG Games/Rise of the Triad - Ludicrous Edition/assets/",
	/* gog - classic rott (wine) */
	"/.wine/drive_c/GOG Games/Rise of the Triad/",
	/* gog - classic rott (native) */
	"/GOG Games/Rise of the Triad Dark War/"
};

#endif

static const int num_storefront_paths =
	sizeof(storefront_paths) / sizeof(const char *);

/*
 *
 * we now return to your regularly scheduled programming
 *
 */

static char *GetExeDir(void)
{
	static char *dir;

	if (dir == NULL)
	{
		const char *result;

		result = SDL_GetBasePath();
		if (result != NULL)
		{
			dir = M_StringDuplicate(result);
		}
		else
		{
			result = M_DirName(_argv[0]);
			dir = M_StringDuplicate(result);
		}
	}

	return dir;
}

char *GetPrefDir(void)
{
	static char *dir;

	if (dir == NULL)
	{
		char *result;

#ifndef _WIN32
		result = SDL_GetPrefPath("", PACKAGE_TARNAME);
		if (result != NULL)
		{
			dir = M_StringDuplicate(result);
			SDL_free(result);
		}
		else
#endif
		{
			result = GetExeDir();
			dir = M_StringDuplicate(result);
		}

		M_MakeDirectory(dir);

		result = dir;
		dir = M_StringJoin(result, rott_shareware ? "huntbgin" : "darkwar",
						   PATH_SEP_STR, NULL);
		free(result);

		M_MakeDirectory(dir);
	}

	return dir;
}

char *datadir = NULL;
int rott_shareware = 0;

#define MAX_DATADIRS 16
static char *datadirs[MAX_DATADIRS] = { 0 };
static int num_datadirs = 0;
static boolean datadir_forced = false;

const char **GetDataDirs(int *num)
{
	if (num)
		*num = num_datadirs;
	return (const char **)datadirs;
}

static void AddDataDir(char *dir)
{
	if (num_datadirs < MAX_DATADIRS)
	{
		datadirs[num_datadirs++] = dir;
	}
}

#ifndef _WIN32
static void AddDataPath(const char *path, const char *suffix)
{
	char *left, *p, *dup_path;

	dup_path = M_StringDuplicate(path);

	// Split into individual dirs within the list.
	left = dup_path;

	for (;;)
	{
		p = strchr(left, LIST_SEP_CHAR);
		if (p != NULL)
		{
			*p = '\0';

			AddDataDir(M_StringJoin(left, suffix, NULL));
			left = p + 1;
		}
		else
		{
			break;
		}
	}

	AddDataDir(M_StringJoin(left, suffix, NULL));

	free(dup_path);
}

static void AddXdgDirs(void)
{
	char *env, *tmp_env;

	env = getenv("XDG_DATA_HOME");
	tmp_env = NULL;

	if (env == NULL)
	{
		char *homedir = getenv("HOME");
		if (homedir == NULL)
		{
			homedir = "/";
		}

		tmp_env = M_StringJoin(homedir, "/.local/share", NULL);
		env = tmp_env;
	}

	AddDataDir(M_StringJoin(env, "/games/rott", NULL));
	free(tmp_env);

	env = getenv("XDG_DATA_DIRS");
	if (env == NULL)
	{
		env = "/usr/local/share:/usr/share";
	}

	AddDataPath(env, "/games/rott");
}
#endif

static void AddStorefrontDirs(void)
{
	struct stat st;
	char path[1024];

#ifndef _WIN32
	char *prefix = getenv("HOME");

	if (prefix == NULL)
	{
		struct passwd *pwd = getpwuid(getuid());

		if (pwd == NULL)
		{
			perror("getpwuid");
			return;
		}

		prefix = pwd->pw_dir;
	}
#else
	char *prefix = getenv("USERPROFILE");
	char *prefix1 = NULL;

	if (!prefix)
	{
		char *homedrive = getenv("HOMEDRIVE");
		char *homepath = getenv("HOMEPATH");

		if (homedrive && homepath)
		{
			prefix1 = M_StringJoin(homedrive, homepath, NULL);
			prefix = prefix1;
		}
	}

	if (prefix)
	{
		for (int i = 0; i < num_storefront_paths_home; i++)
		{
			M_snprintf(path, sizeof(path), "%s%s", prefix,
					   storefront_paths_home[i]);

			if (stat(path, &st) == 0 && S_ISDIR(st.st_mode))
				AddDataDir(M_StringDuplicate(path));
		}
	}

	if (prefix1)
		free(prefix1);

	/* set prefix to a drive letter for the following code */
	prefix = "C:";
#endif

	for (int i = 0; i < num_storefront_paths; i++)
	{
		M_snprintf(path, sizeof(path), "%s%s", prefix, storefront_paths[i]);

		if (stat(path, &st) == 0 && S_ISDIR(st.st_mode))
			AddDataDir(M_StringDuplicate(path));
	}
}

static void BuildDataDirList(void)
{
	if (datadirs[0])
	{
		return;
	}

	const int arg = CheckParm("datadir");
	if (arg > 0)
	{
		const char *const dir = _argv[arg + 1];
		struct stat st;

		if (dir == NULL)
			Error("Missing datadir directory");

		if (stat(dir, &st) != 0 || !S_ISDIR(st.st_mode))
			Error("%s is not a directory", dir);

		AddDataDir(M_StringDuplicate(dir));
		datadir_forced = true;
		return;
	}

	// current directory
	AddDataDir(".");

	// executable directory
	AddDataDir(GetExeDir());

#ifdef DATADIR
	// build-time data directory
	AddDataDir(DATADIR);
#endif

#ifndef _WIN32
	AddXdgDirs();
#endif

	AddStorefrontDirs();
}

char *FindFileByName(const char *name)
{
	char *path;
	char *probe;
	int i;

	BuildDataDirList();

	// Absolute path?

	if (!datadir_forced)
	{
		probe = M_FileCaseExists(name);
		if (probe != NULL)
		{
			return probe;
		}
	}

	for (i = 0; i < num_datadirs; i++)
	{
		path = M_StringJoin(datadirs[i], PATH_SEP_STR, name, NULL);

		probe = M_FileCaseExists(path);
		free(path);
		if (probe != NULL)
		{
			return probe;
		}
	}

	// File not found

	return NULL;
}

char *package_string = PACKAGE_STRING;

// Prefers the registered assets and falls back to the shareware ones.
void DetectGameData(void)
{
	char *const registered = FindFileByName("darkwar.wad");

	if (registered != NULL)
	{
		rott_shareware = 0;
		free(registered);
		return;
	}

	char *const shareware = FindFileByName("huntbgin.wad");

	if (shareware == NULL)
	{
		Error("Could not find darkwar.wad or huntbgin.wad.");
	}

	rott_shareware = 1;
	free(shareware);

	package_string = M_StringJoin(PACKAGE_STRING, " (Shareware)", NULL);
}
