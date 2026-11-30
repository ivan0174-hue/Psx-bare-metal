#include "menu.h"
#include "config.h"
#include <circle/timer.h>
#include <fatfs/ff.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define PSXPI_VERSION "1.0"

#define COL_BG		RGB565 (12, 16, 40)
#define COL_BAR		RGB565 (30, 40, 100)
#define COL_TEXT	RGB565 (230, 230, 240)
#define COL_DIM		RGB565 (140, 150, 180)
#define COL_SEL_BG	RGB565 (70, 90, 200)
#define COL_TITLE	RGB565 (255, 210, 80)
#define COL_DIR		RGB565 (120, 220, 255)

#define LINE_H		20
#define LIST_Y		64
#define LIST_ROWS	18

#define K(b)		(1u << (b))
#define K_OK		(K (PB_CROSS) | K (PB_START))
#define K_BACK		(K (PB_CIRCLE) | K (PB_MENU))

static const char *const s_GameExt[] =
	{ ".cue", ".bin", ".img", ".iso", ".chd", ".pbp", ".m3u", ".mdf", ".ccd", ".exe", ".psx", 0 };

static bool HasExt (const char *pName, const char *const *ppExt)
{
	const char *pDot = strrchr (pName, '.');
	if (!pDot)
		return false;
	for (; *ppExt; ppExt++)
		if (!strcasecmp (pDot, *ppExt))
			return true;
	return false;
}

CMenu::CMenu (CVideo *pVideo, CInput *pInput, CFrontend *pFrontend, TPollFunc *pPoll, void *pParam)
:	m_pVideo (pVideo),
	m_pInput (pInput),
	m_pFrontend (pFrontend),
	m_pPoll (pPoll),
	m_pPollParam (pParam),
	m_bInGame (false),
	m_nSlot (0),
	m_nRepeatMask (0),
	m_nRepeatCount (0)
{
	m_SelectedPath[0] = 0;
}

// ---- infrastruttura ---------------------------------------------------------

u32 CMenu::Frame (void)
{
	static unsigned s_nFrame = 0;
	if ((++s_nFrame & 31) == 0 && m_pPoll)
		(*m_pPoll) (m_pPollParam);	// collegamento a caldo di pad/tastiera

	u64 nStart = CTimer::GetClockTicks64 ();
	m_pVideo->Present (true);
	u64 nElapsed = CTimer::GetClockTicks64 () - nStart;
	if (nElapsed < 15000)
		CTimer::SimpleusDelay (16000 - (unsigned) nElapsed);

	m_pInput->Update ();
	u32 nPressed = m_pInput->Pressed ();

	// ripetizione automatica per le direzioni
	const u32 nDirs = K (PB_UP) | K (PB_DOWN) | K (PB_LEFT) | K (PB_RIGHT) | K (PB_L1) | K (PB_R1);
	u32 nHeld = m_pInput->Held () & nDirs;
	if (nHeld && nHeld == m_nRepeatMask)
	{
		if (++m_nRepeatCount > 24 && (m_nRepeatCount & 3) == 0)
			nPressed |= nHeld;
	}
	else
	{
		m_nRepeatMask = nHeld;
		m_nRepeatCount = 0;
	}
	return nPressed;
}

void CMenu::WaitRelease (void)
{
	for (unsigned i = 0; i < 120; i++)
	{
		m_pInput->Update ();
		if (!m_pInput->Held ())
			break;
		m_pVideo->Present (true);
		CTimer::SimpleMsDelay (10);
	}
	m_pInput->Update ();
}

void CMenu::DrawFrame (const char *pTitle, const char *pFooter)
{
	m_pVideo->Clear (COL_BG);
	m_pVideo->FillRect (0, 0, AREA_W, 48, COL_BAR);
	m_pVideo->DrawText (16, 8, "PSXPi", COL_TITLE, 2);
	if (pTitle)
		m_pVideo->DrawText (120, 16, pTitle, COL_TEXT);
	m_pVideo->FillRect (0, AREA_H - 28, AREA_W, 28, COL_BAR);
	if (pFooter)
		m_pVideo->DrawText (12, AREA_H - 22, pFooter, COL_DIM);
}

void CMenu::Splash (const char *pText)
{
	DrawFrame (0, 0);
	int w = m_pVideo->TextWidth (pText);
	m_pVideo->DrawText ((AREA_W - w) / 2, AREA_H / 2 - 8, pText, COL_TEXT);
	m_pVideo->Present (false);
}

void CMenu::ShowMessage (const char *pTitle, const char *pText)
{
	WaitRelease ();
	while (1)
	{
		DrawFrame (pTitle, "X/Invio: continua");
		// testo su piu' righe, separate da '\n'
		int y = LIST_Y;
		const char *p = pText;
		while (*p && y < AREA_H - 40)
		{
			char Line[80];
			size_t n = strcspn (p, "\n");
			if (n >= sizeof Line) n = sizeof Line - 1;
			memcpy (Line, p, n); Line[n] = 0;
			m_pVideo->DrawText (24, y, Line, COL_TEXT);
			y += LINE_H;
			p += n;
			if (*p == '\n') p++;
		}
		if (Frame () & (K_OK | K_BACK))
			break;
	}
	WaitRelease ();
}

int CMenu::ListMenu (const char *pTitle, const char *const *ppItems, unsigned nItems,
		     int nSel, const char *pFooter, int *pLeftRight)
{
	if (nItems == 0)
		return -1;
	if (nSel < 0 || nSel >= (int) nItems)
		nSel = 0;
	int nTop = 0;

	WaitRelease ();
	while (1)
	{
		if (nSel < nTop) nTop = nSel;
		if (nSel >= nTop + LIST_ROWS) nTop = nSel - LIST_ROWS + 1;

		DrawFrame (pTitle, pFooter);
		for (int r = 0; r < LIST_ROWS && nTop + r < (int) nItems; r++)
		{
			int i = nTop + r;
			int y = LIST_Y + r * LINE_H;
			if (i == nSel)
				m_pVideo->FillRect (8, y - 2, AREA_W - 16, LINE_H, COL_SEL_BG);
			const char *pText = ppItems[i];
			u16 nCol = COL_TEXT;
			if (pText[0] == '/')		// cartella
			{
				nCol = COL_DIR;
			}
			m_pVideo->DrawText (20, y, pText, nCol);
		}
		if (nItems > LIST_ROWS)
		{
			char Pos[24];
			snprintf (Pos, sizeof Pos, "%d/%u", nSel + 1, nItems);
			m_pVideo->DrawText (AREA_W - 12 - m_pVideo->TextWidth (Pos), 16, Pos, COL_DIM);
		}

		u32 k = Frame ();
		if (k & K (PB_UP))    nSel = nSel > 0 ? nSel - 1 : (int) nItems - 1;
		if (k & K (PB_DOWN))  nSel = nSel < (int) nItems - 1 ? nSel + 1 : 0;
		if (k & K (PB_L1))    nSel = nSel > LIST_ROWS ? nSel - LIST_ROWS : 0;
		if (k & K (PB_R1))    nSel = nSel + LIST_ROWS < (int) nItems ? nSel + LIST_ROWS : (int) nItems - 1;
		if (pLeftRight && (k & (K (PB_LEFT) | K (PB_RIGHT))))
		{
			*pLeftRight = (k & K (PB_LEFT)) ? -1 : 1;
			return nSel;
		}
		if (!pLeftRight)
		{
			if (k & K (PB_LEFT))  nSel = nSel > LIST_ROWS ? nSel - LIST_ROWS : 0;
			if (k & K (PB_RIGHT)) nSel = nSel + LIST_ROWS < (int) nItems ? nSel + LIST_ROWS : (int) nItems - 1;
		}
		if (k & K_OK)
		{
			if (pLeftRight) *pLeftRight = 0;
			return nSel;
		}
		if (k & K_BACK)
			return -1;
	}
}

// ---- menu principale --------------------------------------------------------

TMenuResult CMenu::Run (bool bInGame)
{
	m_bInGame = bInGame;
	int nSel = 0;

	while (1)
	{
		char Items[12][96];
		const char *pItems[12];
		int nAction[12];
		unsigned n = 0;
		enum { A_RESUME, A_GAME, A_BIOS, A_SAVE, A_LOAD, A_SLOT, A_DISC, A_RESET,
		       A_OPTIONS, A_PAD, A_INFO, A_REBOOT };

#define ADD(act, ...) do { snprintf (Items[n], sizeof Items[n], __VA_ARGS__); \
			   nAction[n] = act; pItems[n] = Items[n]; n++; } while (0)

		if (bInGame)
		{
			ADD (A_RESUME, "Riprendi il gioco");
			ADD (A_SAVE,   "Salva stato     (slot %u)", m_nSlot);
			ADD (A_LOAD,   "Carica stato    (slot %u)%s", m_nSlot,
			     m_pFrontend->StateExists (m_nSlot) ? "" : "  - vuoto");
			ADD (A_SLOT,   "Slot salvataggio: < %u >", m_nSlot);
			if (m_pFrontend->NumDiscs () > 1)
				ADD (A_DISC, "Disco: < %u di %u >", m_pFrontend->CurrentDisc () + 1,
				     m_pFrontend->NumDiscs ());
			ADD (A_RESET,  "Reset della console");
			ADD (A_GAME,   "Cambia gioco...");
		}
		else
			ADD (A_GAME,   "Avvia un gioco...");

		const char *pBios = g_Config.bios;
		if (!strcmp (pBios, "auto")) pBios = "automatico";
		else if (!strcmp (pBios, "HLE")) pBios = "HLE (integrato)";
		ADD (A_BIOS,    "BIOS: %s", pBios);
		ADD (A_OPTIONS, "Opzioni video/audio...");
		ADD (A_PAD,     "Configura controller...");
		ADD (A_INFO,    "Informazioni");
		ADD (A_REBOOT,  bInGame ? "Esci dal gioco (riavvia)" : "Riavvia il Raspberry Pi");
#undef ADD

		int nLR = 0;
		nSel = ListMenu (bInGame ? "Menu di gioco" : "Menu principale", pItems, n, nSel,
				 "X/Invio: scegli   O/Esc: indietro   Sx/Dx: cambia valore", &nLR);
		if (nSel < 0)
		{
			if (bInGame)
				return MenuResume;
			nSel = 0;
			continue;
		}

		switch (nAction[nSel])
		{
		case A_RESUME:
			if (nLR == 0)
				return MenuResume;
			break;

		case A_SLOT:
			m_nSlot = (m_nSlot + (nLR < 0 ? 9 : 1)) % 10;
			break;

		case A_DISC:
			if (nLR != 0)
			{
				unsigned nNum = m_pFrontend->NumDiscs ();
				unsigned nCur = (m_pFrontend->CurrentDisc () + (nLR < 0 ? nNum - 1 : 1)) % nNum;
				m_pFrontend->SetDisc (nCur);
			}
			break;

		case A_SAVE:
			if (nLR != 0) { m_nSlot = (m_nSlot + (nLR < 0 ? 9 : 1)) % 10; break; }
			Splash ("Salvataggio in corso...");
			if (m_pFrontend->SaveState (m_nSlot))
				return MenuResume;
			ShowMessage ("Errore", "Impossibile salvare lo stato.\nControlla che esista la cartella psx/states sulla SD.");
			break;

		case A_LOAD:
			if (nLR != 0) { m_nSlot = (m_nSlot + (nLR < 0 ? 9 : 1)) % 10; break; }
			if (m_pFrontend->LoadState (m_nSlot))
				return MenuResume;
			ShowMessage ("Errore", "Nessuno stato valido in questo slot.");
			break;

		case A_RESET:
			if (nLR == 0)
			{
				m_pFrontend->Reset ();
				return MenuResume;
			}
			break;

		case A_GAME:
			if (nLR != 0)
				break;
			if (BrowseFile (g_Config.lastDir, false, m_SelectedPath, sizeof m_SelectedPath))
			{
				// ricorda la cartella
				strncpy (g_Config.lastDir, m_SelectedPath, sizeof g_Config.lastDir - 1);
				char *p = strrchr (g_Config.lastDir, '/');
				if (p) *p = 0;
				if (bInGame)
				{
					// il core viene avviato "pulito" dopo un riavvio veloce
					strncpy (g_Config.pendingGame, m_SelectedPath, sizeof g_Config.pendingGame - 1);
					ConfigSave ();
					return MenuReboot;
				}
				ConfigSave ();
				return MenuStartGame;
			}
			break;

		case A_BIOS:
		{
			if (nLR != 0)
				break;
			char Name[128];
			if (BrowseFile (PSX_BIOS_DIR, true, Name, sizeof Name))
			{
				strncpy (g_Config.bios, Name, sizeof g_Config.bios - 1);
				g_Config.bios[sizeof g_Config.bios - 1] = 0;
				ConfigSave ();
				if (bInGame)
					ShowMessage ("BIOS", "Il nuovo BIOS verra' usato al prossimo\navvio di un gioco.");
			}
			break;
		}

		case A_OPTIONS:
			if (nLR == 0) OptionsScreen ();
			break;

		case A_PAD:
			if (nLR == 0) PadWizard ();
			break;

		case A_INFO:
			if (nLR == 0) InfoScreen ();
			break;

		case A_REBOOT:
			if (nLR == 0)
				return MenuReboot;
			break;
		}
	}
}

// ---- selezione file -----------------------------------------------------------

struct TEntry
{
	char Name[128];
	bool Dir;
};

static int CompareEntries (const void *a, const void *b)
{
	const TEntry *x = (const TEntry *) a, *y = (const TEntry *) b;
	if (x->Dir != y->Dir)
		return x->Dir ? -1 : 1;
	return strcasecmp (x->Name, y->Name);
}

bool CMenu::BrowseFile (const char *pStartDir, bool bBios, char *pResult, unsigned nSize)
{
	char Dir[256];
	strncpy (Dir, pStartDir, sizeof Dir - 1);
	Dir[sizeof Dir - 1] = 0;

	const unsigned MAX_ENTRIES = 1024;
	TEntry *pEntries = (TEntry *) malloc (sizeof (TEntry) * MAX_ENTRIES);
	const char **ppItems = (const char **) malloc (sizeof (char *) * (MAX_ENTRIES + 2));
	char (*pLabels)[136] = (char (*)[136]) malloc (136 * (MAX_ENTRIES + 2));
	if (!pEntries || !ppItems || !pLabels)
	{
		free (pEntries); free (ppItems); free (pLabels);
		return false;
	}

	bool bResult = false;
	while (1)
	{
		unsigned n = 0;
		DIR d;
		bool bOpen = f_opendir (&d, Dir) == FR_OK;
		if (!bOpen && !bBios)
		{
			// cartella mancante: riparti dalla radice dei giochi
			strcpy (Dir, PSX_GAMES_DIR);
			bOpen = f_opendir (&d, Dir) == FR_OK;
		}
		if (bOpen)
		{
			FILINFO fi;
			while (n < MAX_ENTRIES && f_readdir (&d, &fi) == FR_OK && fi.fname[0])
			{
				if (fi.fname[0] == '.' || (fi.fattrib & (AM_HID | AM_SYS)))
					continue;
				bool bDir = !!(fi.fattrib & AM_DIR);
				if (bBios && bDir)
					continue;
				if (!bBios && !bDir && !HasExt (fi.fname, s_GameExt))
					continue;
				strncpy (pEntries[n].Name, fi.fname, sizeof pEntries[n].Name - 1);
				pEntries[n].Name[sizeof pEntries[n].Name - 1] = 0;
				pEntries[n].Dir = bDir;
				n++;
			}
			f_closedir (&d);
		}
		qsort (pEntries, n, sizeof (TEntry), CompareEntries);

		// voci speciali in cima
		unsigned nSpecial = 0;
		if (bBios)
		{
			strcpy (pLabels[0], "[ Automatico: sceglie il BIOS adatto alla regione ]");
			strcpy (pLabels[1], "[ HLE: BIOS integrato, nessun file necessario ]");
			nSpecial = 2;
		}
		else if (strcmp (Dir, "SD:") && strcmp (Dir, "SD:/"))
		{
			strcpy (pLabels[0], "/..  (cartella superiore)");
			nSpecial = 1;
		}
		for (unsigned i = 0; i < nSpecial; i++)
			ppItems[i] = pLabels[i];
		for (unsigned i = 0; i < n; i++)
		{
			snprintf (pLabels[nSpecial + i], 136, "%s%.120s", pEntries[i].Dir ? "/" : "  ",
				  pEntries[i].Name);
			ppItems[nSpecial + i] = pLabels[nSpecial + i];
		}

		unsigned nTotal = nSpecial + n;
		if (nTotal == 0)
		{
			char Msg[400];
			snprintf (Msg, sizeof Msg,
				  "Nessun gioco trovato in:\n%s\n\nCopia i giochi (.cue/.bin, .chd, .pbp, .m3u, .iso)\n"
				  "nella cartella psx/games della scheda SD.", Dir);
			ShowMessage ("Giochi", Msg);
			break;
		}

		char Title[80];
		snprintf (Title, sizeof Title, "%s", bBios ? "Scegli il BIOS (cartella psx/bios)" : Dir);
		int nSel = ListMenu (Title, ppItems, nTotal, 0,
				     bBios ? "X: usa questo BIOS   O: annulla"
					   : "X: apri/avvia   O: indietro   Sx/Dx: pagina");
		if (nSel < 0)
		{
			if (bBios || !strcmp (Dir, PSX_GAMES_DIR))
				break;
			// O = cartella superiore
			char *p = strrchr (Dir, '/');
			if (p && p > Dir + 3) *p = 0; else break;
			continue;
		}

		if (bBios)
		{
			if (nSel == 0)      strncpy (pResult, "auto", nSize);
			else if (nSel == 1) strncpy (pResult, "HLE", nSize);
			else                strncpy (pResult, pEntries[nSel - 2].Name, nSize);
			pResult[nSize - 1] = 0;
			bResult = true;
			break;
		}

		if (nSpecial && nSel == 0)
		{
			char *p = strrchr (Dir, '/');
			if (p && p > Dir + 3) *p = 0; else strcpy (Dir, "SD:");
			continue;
		}

		TEntry &rE = pEntries[nSel - nSpecial];
		if (rE.Dir)
		{
			size_t l = strlen (Dir);
			if (l + 1 + strlen (rE.Name) < sizeof Dir)
				snprintf (Dir + l, sizeof Dir - l, "%s%s", Dir[l - 1] == '/' ? "" : "/", rE.Name);
			continue;
		}

		snprintf (pResult, nSize, "%s%s%s", Dir, Dir[strlen (Dir) - 1] == '/' ? "" : "/", rE.Name);
		bResult = true;
		break;
	}

	free (pEntries); free (ppItems); free (pLabels);
	return bResult;
}

// ---- opzioni ----------------------------------------------------------------------

void CMenu::OptionsScreen (void)
{
	static const char *const Audio[]  = { "hdmi", "jack", "off" };
	static const char *const AudioL[] = { "HDMI", "Jack 3.5mm", "Disattivato" };
	static const char *const Region[] = { "auto", "NTSC", "PAL" };
	static const char *const Skip[]   = { "disabled", "auto" };
	static const char *const Interp[] = { "nessuna", "semplice", "gaussiana", "cubica" };

	int nSel = 0;
	bool bAudioChanged = false;
	while (1)
	{
		char L[10][96];
		const char *p[10];
		int ia = 0, ir = 0, is = 0;
		for (int i = 0; i < 3; i++) if (!strcmp (g_Config.audio, Audio[i])) ia = i;
		for (int i = 0; i < 3; i++) if (!strcmp (g_Config.region, Region[i])) ir = i;
		for (int i = 0; i < 2; i++) if (!strcmp (g_Config.frameskip, Skip[i])) is = i;

		snprintf (L[0], 96, "Uscita audio:          < %s >%s", AudioL[ia], bAudioChanged ? " (al riavvio)" : "");
		snprintf (L[1], 96, "Regione:               < %s >", ir == 0 ? "Automatica" : Region[ir]);
		snprintf (L[2], 96, "Controller:            < %s >", g_Config.padType ? "DualShock (analogico)" : "Digitale");
		snprintf (L[3], 96, "Salto fotogrammi:      < %s >", is ? "Automatico" : "No");
		snprintf (L[4], 96, "Sincronia verticale:   < %s >", g_Config.vsync ? "Si" : "No");
		snprintf (L[5], 96, "Mostra FPS:            < %s >", g_Config.showFps ? "Si" : "No");
		snprintf (L[6], 96, "Rendering alta ris.:   < %s >", g_Config.hires ? "Si (piu' pesante)" : "No");
		snprintf (L[7], 96, "Dithering:             < %s >", g_Config.dither ? "Si" : "No");
		snprintf (L[8], 96, "Logo BIOS all'avvio:   < %s >", g_Config.bootLogo ? "Si" : "No");
		snprintf (L[9], 96, "Interpolazione audio:  < %s >", Interp[g_Config.interp & 3]);
		for (int i = 0; i < 10; i++) p[i] = L[i];

		int nLR = 0;
		nSel = ListMenu ("Opzioni", p, 10, nSel, "Sx/Dx o X: cambia   O: salva ed esci", &nLR);
		if (nSel < 0)
			break;
		int d = nLR < 0 ? -1 : 1;
		switch (nSel)
		{
		case 0: strcpy (g_Config.audio, Audio[(ia + 3 + d) % 3]); bAudioChanged = true; break;
		case 1: strcpy (g_Config.region, Region[(ir + 3 + d) % 3]); break;
		case 2: g_Config.padType ^= 1; break;
		case 3: strcpy (g_Config.frameskip, Skip[is ^ 1]); break;
		case 4: g_Config.vsync ^= 1; break;
		case 5: g_Config.showFps ^= 1; break;
		case 6: g_Config.hires ^= 1; break;
		case 7: g_Config.dither ^= 1; break;
		case 8: g_Config.bootLogo ^= 1; break;
		case 9: g_Config.interp = (g_Config.interp + 4 + d) & 3; break;
		}
	}
	ConfigSave ();
	m_pFrontend->ApplyOptions ();
}

// ---- configurazione guidata del controller ------------------------------------------

void CMenu::PadWizard (void)
{
	static const char *const Names[PB_MAPPABLE] =
	{
		"SU", "GIU'", "SINISTRA", "DESTRA",
		"CROCE (X)", "CERCHIO (O)", "QUADRATO", "TRIANGOLO",
		"L1", "R1", "L2", "R2",
		"SELECT", "START", "L3 (levetta sx)", "R3 (levetta dx)"
	};

	const char *Items[3] = { "Configura il controller 1 (tasto per tasto)",
				 "Ripristina la mappatura predefinita",
				 "Indietro" };
	int nSel = ListMenu ("Controller", Items, 3, 0, "X: scegli   O: indietro");
	if (nSel == 1)
	{
		m_pInput->ResetMapping ();
		g_Config.padMap[0] = 0;
		ConfigSave ();
		ShowMessage ("Controller", "Mappatura predefinita ripristinata.");
		return;
	}
	if (nSel != 0)
		return;

	if (!m_pInput->HasPad (0))
	{
		ShowMessage ("Controller", "Collega un controller USB e riprova.\n\nLa tastiera usa sempre:\nfrecce, Z=X, X=O, A=Quadrato, S=Triangolo,\nQ/W=L1/R1, E/R=L2/R2, Invio=Start,\nSpazio=Select, Esc=menu");
		return;
	}

	m_pInput->EnableCustom (false);
	WaitRelease ();
	CTimer::SimpleMsDelay (300);

	TBinding Map[PB_MAPPABLE];
	memset (Map, 0, sizeof Map);
	for (unsigned b = 0; b < PB_MAPPABLE; b++)
	{
		m_pInput->CaptureBegin (0);
		unsigned nFrames = 0;
		bool bGot = false;
		while (nFrames < 60 * 8)	// 8 secondi per tasto, poi viene saltato
		{
			char Text[96];
			DrawFrame ("Configura controller", "Esc sulla tastiera: annulla   attendi: salta il tasto");
			snprintf (Text, sizeof Text, "Premi:  %s", Names[b]);
			m_pVideo->DrawText ((AREA_W - m_pVideo->TextWidth (Text, 2)) / 2, 180, Text, COL_TITLE, 2);
			snprintf (Text, sizeof Text, "tasto %u di %u  -  salto tra %u s", b + 1, PB_MAPPABLE,
				  8 - nFrames / 60);
			m_pVideo->DrawText ((AREA_W - m_pVideo->TextWidth (Text)) / 2, 240, Text, COL_DIM);
			Frame ();
			nFrames++;
			if (m_pInput->KeyboardEscape ())
			{
				m_pInput->LoadMapping (g_Config.padMap);
				WaitRelease ();
				return;
			}
			if (m_pInput->CaptureStep (&Map[b]))
			{
				bGot = true;
				break;
			}
		}
		// attendi il rilascio prima del tasto successivo
		for (unsigned i = 0; bGot && i < 300 && m_pInput->BindingHeld (0, Map[b]); i++)
			CTimer::SimpleMsDelay (10);
		CTimer::SimpleMsDelay (250);
	}

	for (unsigned b = 0; b < PB_MAPPABLE; b++)
		m_pInput->SetCustomBinding (b, Map[b]);
	m_pInput->EnableCustom (true);
	m_pInput->SaveMapping (g_Config.padMap, sizeof g_Config.padMap);
	ConfigSave ();
	ShowMessage ("Controller", "Mappatura salvata.\nSelect+Start insieme apre il menu durante il gioco.");
}

void CMenu::InfoScreen (void)
{
	char Text[900];
	snprintf (Text, sizeof Text,
		  "PSXPi %s - emulatore PlayStation bare metal per Raspberry Pi 4\n"
		  "Core: PCSX-ReARMed (dynarec ARM64, GPU NEON)  -  Circle\n"
		  "\n"
		  "Controller 1: %s\n"
		  "Controller 2: %s\n"
		  "Tastiera: %s\n"
		  "\n"
		  "Cartelle sulla SD:\n"
		  "  psx/games   giochi (.cue/.bin .chd .pbp .m3u .iso)\n"
		  "  psx/bios    BIOS (es. scph1001.bin, scph5501.bin)\n"
		  "  psx/saves   memory card     psx/states  salvataggi\n"
		  "\n"
		  "In gioco: Select+Start, tasto PS/Home o Esc = menu\n"
		  "Senza BIOS si usa l'HLE: va bene per molti giochi,\n"
		  "ma un BIOS originale e' piu' compatibile.",
		  PSXPI_VERSION, m_pInput->PadName (0), m_pInput->PadName (1),
		  m_pInput->HasKeyboard () ? "collegata" : "non collegata");
	ShowMessage ("Informazioni", Text);
}
