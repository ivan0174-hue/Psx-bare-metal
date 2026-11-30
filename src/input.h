// PSXPi - input: gamepad USB (fino a 2) + tastiera USB (giocatore 1)
#ifndef PSXPI_INPUT_H
#define PSXPI_INPUT_H

#include <circle/usb/usbgamepad.h>
#include <circle/usb/usbkeyboard.h>
#include <circle/types.h>

enum TPsxButton
{
	PB_UP, PB_DOWN, PB_LEFT, PB_RIGHT,
	PB_CROSS, PB_CIRCLE, PB_SQUARE, PB_TRIANGLE,
	PB_L1, PB_R1, PB_L2, PB_R2,
	PB_SELECT, PB_START, PB_L3, PB_R3,
	PB_MAPPABLE,			// i tasti sopra sono configurabili
	PB_MENU = PB_MAPPABLE,		// tasto Home/PS/Guide oppure Select+Start, Esc/F1
	PB_COUNT
};

#define MAX_PADS 2

struct TBinding
{
	u8 Type;	// 0 nessuno, 1 pulsante, 2 asse +, 3 asse -, 4 hat
	u8 Index;
	u8 Value;	// direzione hat 0..7
};

class CInput
{
public:
	CInput (void);

	void Attach (unsigned nPad, CUSBGamePadDevice *pDevice);	// chiamato al plug
	void AttachKeyboard (CUSBKeyboardDevice *pKeyboard);
	bool HasPad (unsigned nPad) const { return m_Pad[nPad].Present; }
	bool HasKeyboard (void) const { return m_bKeyboard; }
	const char *PadName (unsigned nPad) const;

	void Update (void);			// campiona lo stato (una volta per fotogramma)

	u32  Buttons (unsigned nPad) const { return m_Buttons[nPad]; }	// bit = TPsxButton
	s16  Analog (unsigned nPad, unsigned nStick, unsigned nAxis) const;
	u32  Pressed (void) const { return m_Pressed; }	// nuovi tasti (pad 1 + tastiera)
	u32  Held (void) const { return m_Buttons[0]; }

	// mappatura personalizzata (stringa salvata in config)
	void LoadMapping (const char *pMap);
	void SaveMapping (char *pBuf, unsigned nSize) const;
	void ResetMapping (void) { m_bCustom = false; }

	// cattura per la configurazione guidata: restituisce true se un nuovo
	// controllo del pad nPad si e' attivato rispetto allo stato di riposo
	void CaptureBegin (unsigned nPad);
	bool CaptureStep (TBinding *pOut);
	void SetCustomBinding (unsigned nButton, const TBinding &rBinding);
	void EnableCustom (bool bOn) { m_bCustom = bOn; }
	bool KeyboardEscape (void) const;
	bool BindingHeld (unsigned nPad, const TBinding &rBinding);

private:
	static void PadHandler (unsigned nDevice, const TGamePadState *pState);
	static void PadRemoved (CDevice *pDevice, void *pContext);
	static void KeyHandler (unsigned char ucModifiers, const unsigned char RawKeys[6]);

	bool BindingActive (const TGamePadState &s, const TBinding &b) const;
	u32  ReadPad (unsigned nPad);
	u32  ReadKeyboard (void) const;

private:
	struct TPad
	{
		CUSBGamePadDevice *Device;
		volatile bool Present;
		bool Known;
		TGamePadState State;
	};
	TPad m_Pad[MAX_PADS];

	bool m_bKeyboard;
	volatile u8 m_Keys[6];
	volatile u8 m_Modifiers;

	TBinding m_Custom[PB_MAPPABLE];
	bool m_bCustom;

	u32 m_Buttons[MAX_PADS];
	u32 m_Prev;
	u32 m_Pressed;

	unsigned m_nCapturePad;
	TGamePadState m_CaptureBase;

	static CInput *s_pThis;
};

#endif
