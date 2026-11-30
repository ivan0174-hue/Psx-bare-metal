// PSXPi - configurazione persistente (SD:/psx/psxpi.cfg)
#ifndef PSXPI_CONFIG_H
#define PSXPI_CONFIG_H

#define PSX_ROOT      "SD:/psx"
#define PSX_BIOS_DIR  "SD:/psx/bios"
#define PSX_GAMES_DIR "SD:/psx/games"
#define PSX_SAVES_DIR "SD:/psx/saves"
#define PSX_STATE_DIR "SD:/psx/states"
#define PSX_CFG_PATH  "SD:/psx/psxpi.cfg"

#define CFG_PATH_MAX 256

struct TConfig
{
	char bios[128];		// "auto", "HLE" oppure nome file in SD:/psx/bios
	char audio[8];		// "hdmi", "jack", "off"
	char region[8];		// "auto", "NTSC", "PAL"
	char frameskip[16];	// "disabled", "auto"
	int  padType;		// 0 = digitale, 1 = DualShock
	int  showFps;
	int  vsync;
	int  hires;		// rendering 2x (gpu neon enhancement)
	int  dither;
	int  bootLogo;
	int  interp;		// interpolazione SPU 0=off 1=simple 2=gaussian 3=cubic
	char lastDir[CFG_PATH_MAX];
	char pendingGame[CFG_PATH_MAX];	// gioco da avviare dopo il riavvio
	char padMap[256];	// mappatura personalizzata del controller (vuota = default)
};

extern TConfig g_Config;

void ConfigDefaults (void);
bool ConfigLoad (void);
bool ConfigSave (void);

#endif
