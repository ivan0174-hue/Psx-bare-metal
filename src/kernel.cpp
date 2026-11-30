#include "kernel.h"
#include "config.h"
#include "frontend.h"
#include "menu.h"
#include <circle/usb/usbgamepad.h>
#include <circle/usb/usbkeyboard.h>
#include <circle/sound/hdmisoundbasedevice.h>
#include <circle/sound/pwmsoundbasedevice.h>
#include <circle_glue.h>
#include <string.h>
#include <stdio.h>

static const char From[] = "psxpi";

CKernel::CKernel (void)
:	m_CPUThrottle (CPUSpeedMaximum),	// la CPU parte al minimo: serve la massima frequenza
	m_Timer (&m_Interrupt),
	m_Logger (m_Options.GetLogLevel (), &m_Timer),
	m_EMMC (&m_Interrupt, &m_Timer, &m_ActLED),
	m_USBHCI (&m_Interrupt, &m_Timer, TRUE),	// plug and play
	m_Console (&m_Serial, &m_Serial),
	m_bKeyboardAttached (false)
{
	m_ActLED.Blink (3);
}

CKernel::~CKernel (void)
{
}

bool CKernel::Initialize (void)
{
	bool bOK = m_Serial.Initialize (115200);
	if (bOK) bOK = m_Logger.Initialize (&m_Serial);
	if (bOK) bOK = m_Interrupt.Initialize ();
	if (bOK) bOK = m_Timer.Initialize ();
	if (bOK) bOK = m_Video.Initialize ();
	if (bOK) bOK = m_EMMC.Initialize ();
	if (bOK)
	{
		if (f_mount (&m_FileSystem, "SD:", 1) != FR_OK)
		{
			m_Logger.Write (From, LogError, "Impossibile montare la scheda SD");
			bOK = false;
		}
	}
	if (bOK) bOK = m_Console.Initialize ();
	if (bOK)
	{
		CGlueStdioInit (m_Console);	// stdio di newlib -> FatFs
		bOK = m_USBHCI.Initialize ();
	}
	return bOK;
}

void CKernel::PollUSB (void *pParam)
{
	CKernel *pThis = (CKernel *) pParam;
	pThis->m_CPUThrottle.Update ();		// controllo temperatura
	if (pThis->m_USBHCI.UpdatePlugAndPlay ())
		pThis->ScanDevices ();
}

void CKernel::ScanDevices (void)
{
	for (unsigned n = 1; n <= MAX_PADS; n++)
	{
		if (m_Input.HasPad (n - 1))
			continue;
		CUSBGamePadDevice *pPad = (CUSBGamePadDevice *) m_DeviceNameService.GetDevice ("upad", n, FALSE);
		if (pPad)
			m_Input.Attach (n - 1, pPad);
	}
	if (!m_bKeyboardAttached)
	{
		CUSBKeyboardDevice *pKbd = (CUSBKeyboardDevice *) m_DeviceNameService.GetDevice ("ukbd1", FALSE);
		if (pKbd)
		{
			m_Input.AttachKeyboard (pKbd);
			m_bKeyboardAttached = true;
		}
	}
}

CSoundBaseDevice *CKernel::CreateSound (void)
{
	CSoundBaseDevice *pSound = 0;
	if (!strcmp (g_Config.audio, "hdmi"))
		pSound = new CHDMISoundBaseDevice (&m_Interrupt, 44100);
	else if (!strcmp (g_Config.audio, "jack"))
		pSound = new CPWMSoundBaseDevice (&m_Interrupt, 44100, 2048);
	if (!pSound)
		return 0;

	if (!pSound->AllocateQueue (100))
	{
		delete pSound;
		return 0;
	}
	pSound->SetWriteFormat (SoundFormatSigned16, 2);
	if (!pSound->Start ())
	{
		m_Logger.Write (From, LogWarning, "Audio %s non disponibile", g_Config.audio);
		delete pSound;
		return 0;
	}
	return pSound;
}

void CKernel::WaitMenuRelease (void)
{
	for (unsigned i = 0; i < 200; i++)
	{
		m_Input.Update ();
		if (!(m_Input.Held () & (1u << PB_MENU)) && !(m_Input.Held () & (1u << PB_START)))
			break;
		m_Timer.MsDelay (10);
	}
}

TShutdownMode CKernel::Run (void)
{
	m_Logger.Write (From, LogNotice, "PSXPi avviato - " __DATE__ " " __TIME__);

	ConfigLoad ();
	f_mkdir ("SD:/psx");
	f_mkdir (PSX_BIOS_DIR);
	f_mkdir (PSX_GAMES_DIR);
	f_mkdir (PSX_SAVES_DIR);
	f_mkdir (PSX_STATE_DIR);
	m_Input.LoadMapping (g_Config.padMap);

	CSoundBaseDevice *pSound = CreateSound ();
	CFrontend Frontend (&m_Video, &m_Input, pSound, &m_Timer);
	CMenu Menu (&m_Video, &m_Input, &Frontend, PollUSB, this);

	// lascia il tempo ai dispositivi USB di presentarsi
	Menu.Splash ("PSXPi - ricerca controller USB...");
	for (unsigned i = 0; i < 20; i++)
	{
		PollUSB (this);
		m_Timer.MsDelay (75);
	}

	char Path[256] = "";
	bool bStart = false;
	if (g_Config.pendingGame[0])
	{
		strncpy (Path, g_Config.pendingGame, sizeof Path - 1);
		g_Config.pendingGame[0] = 0;
		ConfigSave ();
		bStart = true;
	}

	while (1)
	{
		if (!bStart)
		{
			if (Menu.Run (false) == MenuReboot)
				return ShutdownReboot;
			strncpy (Path, Menu.SelectedPath (), sizeof Path - 1);
		}
		bStart = false;

		Menu.Splash ("Caricamento del gioco...");
		if (!Frontend.LoadGame (Path))
		{
			char Msg[400];
			snprintf (Msg, sizeof Msg, "%s\n\n%s\n\nControlla che il file .cue punti ai .bin corretti\n"
				  "e che il formato sia supportato.", Frontend.LastError (), Path);
			Menu.ShowMessage ("Errore di caricamento", Msg);
			continue;
		}

		unsigned nFrame = 0;
		while (1)
		{
			Frontend.RunFrame ();

			if ((++nFrame & 63) == 0)
				PollUSB (this);

			if (m_Input.Held () & (1u << PB_MENU))
			{
				TMenuResult r = Menu.Run (true);
				if (r == MenuReboot)
				{
					Menu.Splash ("Chiusura del gioco...");
					Frontend.Shutdown ();
					return ShutdownReboot;
				}
				WaitMenuRelease ();
				Frontend.ClearAudio ();
			}
		}
	}
}
