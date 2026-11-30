// PSXPi - frontend libretro minimale che pilota il core PCSX-ReARMed linkato staticamente
#ifndef PSXPI_FRONTEND_H
#define PSXPI_FRONTEND_H

#include "video.h"
#include "input.h"
#include <circle/sound/soundbasedevice.h>
#include <circle/timer.h>

class CFrontend
{
public:
	CFrontend (CVideo *pVideo, CInput *pInput, CSoundBaseDevice *pSound, CTimer *pTimer);

	bool LoadGame (const char *pPath);	// avvia il core e carica il gioco
	void RunFrame (void);			// esegue un fotogramma (con sincronizzazione)
	void Shutdown (void);			// scarica il gioco (salva le memory card)

	bool IsRunning (void) const { return m_bRunning; }
	const char *GamePath (void) const { return m_Path; }
	const char *LastError (void) const { return m_Error; }

	void Reset (void);
	bool SaveState (unsigned nSlot);
	bool LoadState (unsigned nSlot);
	bool StateExists (unsigned nSlot);

	// cambio disco (giochi multi-disco tramite .m3u o .pbp)
	unsigned NumDiscs (void);
	unsigned CurrentDisc (void);
	bool SetDisc (unsigned nIndex);

	void ApplyOptions (void);		// ricarica le opzioni dalla configurazione
	void ClearAudio (void);

	// callback libretro
	bool Environment (unsigned nCmd, void *pData);
	void VideoRefresh (const void *pData, unsigned nWidth, unsigned nHeight, size_t nPitch);
	size_t AudioBatch (const s16 *pData, size_t nFrames);
	s16 InputState (unsigned nPort, unsigned nDevice, unsigned nIndex, unsigned nId);

private:
	void StatePath (unsigned nSlot, char *pBuf, unsigned nSize);
	void SetOverride (const char *pKey, const char *pValue);

private:
	CVideo *m_pVideo;
	CInput *m_pInput;
	CSoundBaseDevice *m_pSound;
	CTimer *m_pTimer;

	bool m_bCoreInit;
	bool m_bRunning;
	char m_Path[256];
	char m_Error[160];

	double m_fFPS;
	double m_fSampleRate;
	u64    m_nNextFrameUs;

	char m_Message[96];
	unsigned m_nMessageFrames;
};

extern CFrontend *g_pFrontend;

#endif
