#include "config.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

TConfig g_Config;

static void copy (char *dst, size_t n, const char *src)
{
	strncpy (dst, src, n - 1);
	dst[n - 1] = 0;
}

void ConfigDefaults (void)
{
	memset (&g_Config, 0, sizeof g_Config);
	copy (g_Config.bios, sizeof g_Config.bios, "auto");
	copy (g_Config.audio, sizeof g_Config.audio, "hdmi");
	copy (g_Config.region, sizeof g_Config.region, "auto");
	copy (g_Config.frameskip, sizeof g_Config.frameskip, "disabled");
	g_Config.padType = 0;
	g_Config.showFps = 0;
	g_Config.vsync = 0;
	g_Config.hires = 0;
	g_Config.dither = 1;
	g_Config.bootLogo = 0;
	g_Config.interp = 1;
	copy (g_Config.lastDir, sizeof g_Config.lastDir, PSX_GAMES_DIR);
}

bool ConfigLoad (void)
{
	ConfigDefaults ();

	FILE *f = fopen (PSX_CFG_PATH, "r");
	if (!f)
		return false;

	char line[512];
	while (fgets (line, sizeof line, f))
	{
		char *nl = strpbrk (line, "\r\n");
		if (nl) *nl = 0;
		if (line[0] == '#' || line[0] == 0)
			continue;
		char *eq = strchr (line, '=');
		if (!eq)
			continue;
		*eq = 0;
		const char *k = line, *v = eq + 1;

		if      (!strcmp (k, "bios"))       copy (g_Config.bios, sizeof g_Config.bios, v);
		else if (!strcmp (k, "audio"))      copy (g_Config.audio, sizeof g_Config.audio, v);
		else if (!strcmp (k, "region"))     copy (g_Config.region, sizeof g_Config.region, v);
		else if (!strcmp (k, "frameskip"))  copy (g_Config.frameskip, sizeof g_Config.frameskip, v);
		else if (!strcmp (k, "pad_type"))   g_Config.padType = atoi (v);
		else if (!strcmp (k, "show_fps"))   g_Config.showFps = atoi (v);
		else if (!strcmp (k, "vsync"))      g_Config.vsync = atoi (v);
		else if (!strcmp (k, "hires"))      g_Config.hires = atoi (v);
		else if (!strcmp (k, "dither"))     g_Config.dither = atoi (v);
		else if (!strcmp (k, "boot_logo"))  g_Config.bootLogo = atoi (v);
		else if (!strcmp (k, "spu_interp")) g_Config.interp = atoi (v);
		else if (!strcmp (k, "last_dir"))   copy (g_Config.lastDir, sizeof g_Config.lastDir, v);
		else if (!strcmp (k, "pending"))    copy (g_Config.pendingGame, sizeof g_Config.pendingGame, v);
		else if (!strcmp (k, "pad_map"))    copy (g_Config.padMap, sizeof g_Config.padMap, v);
	}
	fclose (f);
	return true;
}

bool ConfigSave (void)
{
	FILE *f = fopen (PSX_CFG_PATH, "w");
	if (!f)
		return false;

	fprintf (f, "# PSXPi - file generato dal menu, modificabile a mano\n");
	fprintf (f, "bios=%s\n", g_Config.bios);
	fprintf (f, "audio=%s\n", g_Config.audio);
	fprintf (f, "region=%s\n", g_Config.region);
	fprintf (f, "frameskip=%s\n", g_Config.frameskip);
	fprintf (f, "pad_type=%d\n", g_Config.padType);
	fprintf (f, "show_fps=%d\n", g_Config.showFps);
	fprintf (f, "vsync=%d\n", g_Config.vsync);
	fprintf (f, "hires=%d\n", g_Config.hires);
	fprintf (f, "dither=%d\n", g_Config.dither);
	fprintf (f, "boot_logo=%d\n", g_Config.bootLogo);
	fprintf (f, "spu_interp=%d\n", g_Config.interp);
	fprintf (f, "last_dir=%s\n", g_Config.lastDir);
	fprintf (f, "pending=%s\n", g_Config.pendingGame);
	fprintf (f, "pad_map=%s\n", g_Config.padMap);
	fclose (f);
	return true;
}
