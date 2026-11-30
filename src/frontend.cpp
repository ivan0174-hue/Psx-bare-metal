#include "frontend.h"
#include "config.h"
#include <libretro.h>
#include <circle/logger.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

static const char From[] = "core";

CFrontend *g_pFrontend = 0;

// ---- archivio delle opzioni del core ------------------------------------

#define MAX_OPTIONS 256

struct TOption
{
	const char *Key;
	const char *Default;
	char Override[96];
	bool HasOverride;
};

static TOption s_Opt[MAX_OPTIONS];
static unsigned s_nOpt = 0;
static bool s_bVarsDirty = true;

static TOption *FindOption (const char *pKey, bool bCreate)
{
	for (unsigned i = 0; i < s_nOpt; i++)
		if (!strcmp (s_Opt[i].Key, pKey))
			return &s_Opt[i];
	if (!bCreate || s_nOpt >= MAX_OPTIONS)
		return 0;
	TOption *p = &s_Opt[s_nOpt++];
	memset (p, 0, sizeof *p);
	p->Key = strdup (pKey);
	return p;
}

static void RegisterDefault (const char *pKey, const char *pDefault)
{
	TOption *p = FindOption (pKey, true);
	if (p)
		p->Default = pDefault ? strdup (pDefault) : 0;
}

static void RegisterOptionsV2 (const struct retro_core_options_v2 *pOpts)
{
	if (!pOpts || !pOpts->definitions)
		return;
	for (const struct retro_core_option_v2_definition *d = pOpts->definitions; d->key; d++)
		RegisterDefault (d->key, d->default_value ? d->default_value : d->values[0].value);
}

// ---- callback C verso il core -------------------------------------------

static void LogPrintf (enum retro_log_level Level, const char *pFormat, ...)
{
	char Buf[256];
	va_list va;
	va_start (va, pFormat);
	vsnprintf (Buf, sizeof Buf, pFormat, va);
	va_end (va);
	size_t n = strlen (Buf);
	while (n && (Buf[n - 1] == '\n' || Buf[n - 1] == '\r'))
		Buf[--n] = 0;
	TLogSeverity Sev = Level >= RETRO_LOG_ERROR ? LogError
			 : Level == RETRO_LOG_WARN ? LogWarning : LogNotice;
	CLogger::Get ()->Write (From, Sev, "%s", Buf);
}

static bool  EnvCB (unsigned nCmd, void *pData)
	{ return g_pFrontend->Environment (nCmd, pData); }
static void  VideoCB (const void *pData, unsigned w, unsigned h, size_t nPitch)
	{ g_pFrontend->VideoRefresh (pData, w, h, nPitch); }
static size_t AudioBatchCB (const int16_t *pData, size_t nFrames)
	{ return g_pFrontend->AudioBatch (pData, nFrames); }
static void  AudioCB (int16_t l, int16_t r)
	{ int16_t s[2] = { l, r }; g_pFrontend->AudioBatch (s, 1); }
static void  InputPollCB (void) { }
static int16_t InputStateCB (unsigned nPort, unsigned nDevice, unsigned nIndex, unsigned nId)
	{ return g_pFrontend->InputState (nPort, nDevice, nIndex, nId); }

static retro_audio_buffer_status_callback_t s_AudioStatusCB = 0;
static struct retro_disk_control_callback s_Disk;
static bool s_bHaveDisk = false;

// RETRO_DEVICE_ID_JOYPAD_* -> TPsxButton
static const int s_RetroToPsx[16] =
{
	PB_CROSS, PB_SQUARE, PB_SELECT, PB_START,
	PB_UP, PB_DOWN, PB_LEFT, PB_RIGHT,
	PB_CIRCLE, PB_TRIANGLE, PB_L1, PB_R1,
	PB_L2, PB_R2, PB_L3, PB_R3
};

// ---- CFrontend ------------------------------------------------------------

CFrontend::CFrontend (CVideo *pVideo, CInput *pInput, CSoundBaseDevice *pSound, CTimer *pTimer)
:	m_pVideo (pVideo),
	m_pInput (pInput),
	m_pSound (pSound),
	m_pTimer (pTimer),
	m_bCoreInit (false),
	m_bRunning (false),
	m_fFPS (60.0),
	m_fSampleRate (44100.0),
	m_nNextFrameUs (0),
	m_nMessageFrames (0)
{
	m_Path[0] = 0;
	m_Error[0] = 0;
	m_Message[0] = 0;
	g_pFrontend = this;
}

void CFrontend::SetOverride (const char *pKey, const char *pValue)
{
	TOption *p = FindOption (pKey, true);
	if (!p)
		return;
	strncpy (p->Override, pValue, sizeof p->Override - 1);
	p->Override[sizeof p->Override - 1] = 0;
	p->HasOverride = true;
	s_bVarsDirty = true;
}

void CFrontend::ApplyOptions (void)
{
	static const char *const Interp[] = { "off", "simple", "gaussian", "cubic" };

	SetOverride ("pcsx_rearmed_bios", g_Config.bios);
	SetOverride ("pcsx_rearmed_region", g_Config.region);
	SetOverride ("pcsx_rearmed_memcard1", "serial");	// una memory card per gioco
	SetOverride ("pcsx_rearmed_memcard2", "shared");
	SetOverride ("pcsx_rearmed_frameskip_type", g_Config.frameskip);
	SetOverride ("pcsx_rearmed_display_fps_v2", g_Config.showFps ? "enabled" : "disabled");
	SetOverride ("pcsx_rearmed_neon_enhancement_enable", g_Config.hires ? "enabled" : "disabled");
	SetOverride ("pcsx_rearmed_dithering", g_Config.dither ? "enabled" : "disabled");
	SetOverride ("pcsx_rearmed_show_bios_bootlogo", g_Config.bootLogo ? "enabled" : "disabled");
	SetOverride ("pcsx_rearmed_spu_interpolation", Interp[g_Config.interp & 3]);
	SetOverride ("pcsx_rearmed_drc", "enabled");
	SetOverride ("pcsx_rearmed_drc_thread", "disabled");
	SetOverride ("pcsx_rearmed_gpu_thread_rendering", "disabled");
	SetOverride ("pcsx_rearmed_spu_thread", "disabled");
	SetOverride ("pcsx_rearmed_rgb32_output", "disabled");

	if (m_bRunning)
	{
		unsigned Dev = g_Config.padType ? RETRO_DEVICE_SUBCLASS (RETRO_DEVICE_ANALOG, 1)
						: RETRO_DEVICE_SUBCLASS (RETRO_DEVICE_JOYPAD, 0);
		retro_set_controller_port_device (0, Dev);
		retro_set_controller_port_device (1, Dev);
	}
}

bool CFrontend::Environment (unsigned nCmd, void *pData)
{
	switch (nCmd)
	{
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
		*(const char **) pData = PSX_BIOS_DIR;
		return true;

	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
		*(const char **) pData = PSX_SAVES_DIR;
		return true;

	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
		return *(const enum retro_pixel_format *) pData == RETRO_PIXEL_FORMAT_RGB565;

	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
		((struct retro_log_callback *) pData)->log = LogPrintf;
		return true;

	case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
		*(unsigned *) pData = 2;
		return true;

	case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:
		RegisterOptionsV2 ((const struct retro_core_options_v2 *) pData);
		return true;

	case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL:
		RegisterOptionsV2 (((const struct retro_core_options_v2_intl *) pData)->us);
		return true;

	case RETRO_ENVIRONMENT_SET_VARIABLES:
		for (const struct retro_variable *v = (const struct retro_variable *) pData; v->key; v++)
		{
			// formato "Descrizione; val1|val2|..."
			char Def[96] = "";
			const char *p = strstr (v->value, "; ");
			if (p)
			{
				p += 2;
				size_t n = strcspn (p, "|");
				if (n >= sizeof Def) n = sizeof Def - 1;
				memcpy (Def, p, n); Def[n] = 0;
			}
			RegisterDefault (v->key, Def);
		}
		return true;

	case RETRO_ENVIRONMENT_GET_VARIABLE:
	{
		struct retro_variable *v = (struct retro_variable *) pData;
		TOption *p = FindOption (v->key, false);
		v->value = 0;
		if (!p)
			return false;
		v->value = p->HasOverride ? p->Override : p->Default;
		return v->value != 0;
	}

	case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
		*(bool *) pData = s_bVarsDirty;
		s_bVarsDirty = false;
		return true;

	case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
		return true;

	case RETRO_ENVIRONMENT_GET_CAN_DUPE:
		*(bool *) pData = true;
		return true;

	case RETRO_ENVIRONMENT_GET_LANGUAGE:
		*(unsigned *) pData = RETRO_LANGUAGE_ENGLISH;
		return true;

	case RETRO_ENVIRONMENT_SET_AUDIO_BUFFER_STATUS_CALLBACK:
	{
		const struct retro_audio_buffer_status_callback *p =
			(const struct retro_audio_buffer_status_callback *) pData;
		s_AudioStatusCB = p ? p->callback : 0;
		return true;
	}

	case RETRO_ENVIRONMENT_SET_DISK_CONTROL_INTERFACE:
		memcpy (&s_Disk, pData, sizeof s_Disk);
		s_bHaveDisk = true;
		return true;

	case RETRO_ENVIRONMENT_SET_MESSAGE:
	{
		const struct retro_message *m = (const struct retro_message *) pData;
		snprintf (m_Message, sizeof m_Message, "%s", m->msg);
		m_nMessageFrames = m->frames;
		return true;
	}

	case RETRO_ENVIRONMENT_SET_MESSAGE_EXT:
	{
		const struct retro_message_ext *m = (const struct retro_message_ext *) pData;
		if (m->target != RETRO_MESSAGE_TARGET_LOG)
		{
			snprintf (m_Message, sizeof m_Message, "%s", m->msg);
			m_nMessageFrames = m->duration * 60 / 1000;
		}
		LogPrintf (RETRO_LOG_INFO, "%s", m->msg);
		return true;
	}

	case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
	{
		const struct retro_system_av_info *av = (const struct retro_system_av_info *) pData;
		m_fFPS = av->timing.fps > 1.0 ? av->timing.fps : 60.0;
		m_fSampleRate = av->timing.sample_rate;
		return true;
	}

	case RETRO_ENVIRONMENT_SET_GEOMETRY:
	case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL:
	case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
	case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
	case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY:
	case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:
	case RETRO_ENVIRONMENT_SET_MINIMUM_AUDIO_LATENCY:
		return true;

	default:
		return false;	// rumble, VFS, framebuffer diretto, ecc.: non supportati
	}
}

void CFrontend::VideoRefresh (const void *pData, unsigned nWidth, unsigned nHeight, size_t nPitch)
{
	if (pData)
		m_pVideo->BlitGame (pData, nWidth, nHeight, nPitch);
}

size_t CFrontend::AudioBatch (const s16 *pData, size_t nFrames)
{
	if (!m_pSound)
		return nFrames;

	const u8 *p = (const u8 *) pData;
	size_t nBytes = nFrames * 4;
	unsigned nWaitUs = 0;
	while (nBytes > 0)
	{
		int n = m_pSound->Write (p, nBytes);
		if (n > 0)
		{
			p += n; nBytes -= n;
			continue;
		}
		// coda piena: aspetta (e' questo che sincronizza l'emulazione al suono)
		CTimer::SimpleusDelay (250);
		nWaitUs += 250;
		if (nWaitUs > 100000)	// sicurezza: audio bloccato
			break;
	}
	return nFrames;
}

s16 CFrontend::InputState (unsigned nPort, unsigned nDevice, unsigned nIndex, unsigned nId)
{
	if (nPort >= MAX_PADS)
		return 0;

	switch (nDevice & RETRO_DEVICE_MASK)
	{
	case RETRO_DEVICE_JOYPAD:
	{
		u32 b = m_pInput->Buttons (nPort);
		if (nId == RETRO_DEVICE_ID_JOYPAD_MASK)
		{
			s16 r = 0;
			for (unsigned i = 0; i < 16; i++)
				if (b & (1u << s_RetroToPsx[i]))
					r |= 1 << i;
			return r;
		}
		return nId < 16 ? !!(b & (1u << s_RetroToPsx[nId])) : 0;
	}

	case RETRO_DEVICE_ANALOG:
		if (nIndex <= RETRO_DEVICE_INDEX_ANALOG_RIGHT && nId <= RETRO_DEVICE_ID_ANALOG_Y)
			return m_pInput->Analog (nPort, nIndex, nId);
		return 0;

	default:
		return 0;
	}
}

bool CFrontend::LoadGame (const char *pPath)
{
	m_Error[0] = 0;
	strncpy (m_Path, pPath, sizeof m_Path - 1);
	m_Path[sizeof m_Path - 1] = 0;

	if (!m_bCoreInit)
	{
		retro_set_environment (EnvCB);
		retro_set_video_refresh (VideoCB);
		retro_set_audio_sample (AudioCB);
		retro_set_audio_sample_batch (AudioBatchCB);
		retro_set_input_poll (InputPollCB);
		retro_set_input_state (InputStateCB);
		ApplyOptions ();
		retro_init ();
		m_bCoreInit = true;
	}
	ApplyOptions ();

	CLogger::Get ()->Write (From, LogNotice, "Carico %s (BIOS: %s)", pPath, g_Config.bios);

	struct retro_game_info Info;
	memset (&Info, 0, sizeof Info);
	Info.path = m_Path;
	if (!retro_load_game (&Info))
	{
		snprintf (m_Error, sizeof m_Error, "Il core non riesce ad aprire il gioco");
		return false;
	}

	struct retro_system_av_info av;
	memset (&av, 0, sizeof av);
	retro_get_system_av_info (&av);
	m_fFPS = av.timing.fps > 1.0 ? av.timing.fps : 60.0;
	m_fSampleRate = av.timing.sample_rate;
	CLogger::Get ()->Write (From, LogNotice, "Video %ux%u @ %u.%02u fps, audio %u Hz",
				av.geometry.base_width, av.geometry.base_height,
				(unsigned) m_fFPS, (unsigned) (m_fFPS * 100) % 100,
				(unsigned) m_fSampleRate);

	m_bRunning = true;
	ApplyOptions ();	// tipo di controller
	m_nNextFrameUs = CTimer::GetClockTicks64 ();
	return true;
}

void CFrontend::RunFrame (void)
{
	if (!m_bRunning)
		return;

	if (s_AudioStatusCB && m_pSound)
	{
		unsigned nSize = m_pSound->GetQueueSizeFrames ();
		unsigned nAvail = m_pSound->GetQueueFramesAvail ();
		unsigned nOcc = nSize ? 100 - nAvail * 100 / nSize : 0;
		s_AudioStatusCB (true, nOcc, nOcc < 20);
	}

	m_pInput->Update ();
	retro_run ();

	if (m_nMessageFrames)
	{
		m_nMessageFrames--;
		int y = AREA_H - m_pVideo->CharHeight () - 8;
		m_pVideo->FillRect (0, y - 4, AREA_W, m_pVideo->CharHeight () + 8, 0);
		m_pVideo->DrawText (8, y, m_Message, RGB565 (255, 255, 0));
	}

	m_pVideo->Present (g_Config.vsync != 0);

	// senza audio la velocita' e' regolata dal timer
	if (!m_pSound)
	{
		m_nNextFrameUs += (u64) (1000000.0 / m_fFPS);
		u64 nNow = CTimer::GetClockTicks64 ();
		if (m_nNextFrameUs > nNow)
		{
			while (CTimer::GetClockTicks64 () < m_nNextFrameUs)
				;
		}
		else if (nNow - m_nNextFrameUs > 100000)
			m_nNextFrameUs = nNow;	// troppo indietro: risincronizza
	}
}

void CFrontend::ClearAudio (void)
{
	m_nNextFrameUs = CTimer::GetClockTicks64 ();
}

void CFrontend::Shutdown (void)
{
	if (m_bRunning)
	{
		retro_unload_game ();
		m_bRunning = false;
	}
}

void CFrontend::Reset (void)
{
	if (m_bRunning)
		retro_reset ();
}

void CFrontend::StatePath (unsigned nSlot, char *pBuf, unsigned nSize)
{
	const char *pName = strrchr (m_Path, '/');
	pName = pName ? pName + 1 : m_Path;
	char Base[128];
	snprintf (Base, sizeof Base, "%s", pName);
	char *pDot = strrchr (Base, '.');
	if (pDot) *pDot = 0;
	snprintf (pBuf, nSize, "%s/%s.state%u", PSX_STATE_DIR, Base, nSlot);
}

bool CFrontend::StateExists (unsigned nSlot)
{
	char Path[300];
	StatePath (nSlot, Path, sizeof Path);
	FILE *f = fopen (Path, "rb");
	if (!f)
		return false;
	fclose (f);
	return true;
}

bool CFrontend::SaveState (unsigned nSlot)
{
	if (!m_bRunning)
		return false;
	size_t nSize = retro_serialize_size ();
	void *pBuf = malloc (nSize);
	if (!pBuf)
		return false;
	bool bOK = retro_serialize (pBuf, nSize);
	if (bOK)
	{
		char Path[300];
		StatePath (nSlot, Path, sizeof Path);
		FILE *f = fopen (Path, "wb");
		bOK = f && fwrite (pBuf, 1, nSize, f) == nSize;
		if (f) fclose (f);
	}
	free (pBuf);
	return bOK;
}

bool CFrontend::LoadState (unsigned nSlot)
{
	if (!m_bRunning)
		return false;
	char Path[300];
	StatePath (nSlot, Path, sizeof Path);
	FILE *f = fopen (Path, "rb");
	if (!f)
		return false;
	fseek (f, 0, SEEK_END);
	long nSize = ftell (f);
	fseek (f, 0, SEEK_SET);
	bool bOK = false;
	void *pBuf = nSize > 0 ? malloc (nSize) : 0;
	if (pBuf && fread (pBuf, 1, nSize, f) == (size_t) nSize)
		bOK = retro_unserialize (pBuf, nSize);
	fclose (f);
	free (pBuf);
	return bOK;
}

unsigned CFrontend::NumDiscs (void)
{
	return (m_bRunning && s_bHaveDisk && s_Disk.get_num_images) ? s_Disk.get_num_images () : 0;
}

unsigned CFrontend::CurrentDisc (void)
{
	return (m_bRunning && s_bHaveDisk && s_Disk.get_image_index) ? s_Disk.get_image_index () : 0;
}

bool CFrontend::SetDisc (unsigned nIndex)
{
	if (!NumDiscs () || nIndex >= NumDiscs ())
		return false;
	s_Disk.set_eject_state (true);
	bool bOK = s_Disk.set_image_index (nIndex);
	s_Disk.set_eject_state (false);
	return bOK;
}
