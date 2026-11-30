// PSXPi - menu grafico: giochi, BIOS, opzioni, controller, salvataggi
#ifndef PSXPI_MENU_H
#define PSXPI_MENU_H

#include "video.h"
#include "input.h"
#include "frontend.h"

enum TMenuResult
{
	MenuResume,		// torna al gioco
	MenuStartGame,		// avvia il gioco in m_SelectedPath
	MenuReboot		// riavvia (per cambiare gioco con il core "pulito")
};

typedef void TPollFunc (void *pParam);

class CMenu
{
public:
	CMenu (CVideo *pVideo, CInput *pInput, CFrontend *pFrontend, TPollFunc *pPoll, void *pParam);

	TMenuResult Run (bool bInGame);
	const char *SelectedPath (void) const { return m_SelectedPath; }

	void ShowMessage (const char *pTitle, const char *pText);	// finestra bloccante
	void Splash (const char *pText);				// schermata non bloccante

private:
	bool BrowseFile (const char *pStartDir, bool bBios, char *pResult, unsigned nSize);
	void OptionsScreen (void);
	void PadWizard (void);
	void InfoScreen (void);

	int  ListMenu (const char *pTitle, const char *const *ppItems, unsigned nItems,
		       int nSel, const char *pFooter, int *pLeftRight = 0);
	u32  Frame (void);		// aggiorna input + schermo, restituisce i tasti premuti (con ripetizione)
	void DrawFrame (const char *pTitle, const char *pFooter);
	void WaitRelease (void);

private:
	CVideo    *m_pVideo;
	CInput    *m_pInput;
	CFrontend *m_pFrontend;
	TPollFunc *m_pPoll;
	void      *m_pPollParam;

	bool m_bInGame;
	unsigned m_nSlot;
	char m_SelectedPath[256];

	u32 m_nRepeatMask;
	unsigned m_nRepeatCount;
};

#endif
