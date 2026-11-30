#include "input.h"
#include "config.h"
#include <circle/logger.h>
#include <circle/synchronize.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

CInput *CInput::s_pThis = 0;

// Codici HID della tastiera
enum
{
	KEY_A = 0x04, KEY_E = 0x08, KEY_Q = 0x14, KEY_R = 0x15, KEY_S = 0x16,
	KEY_W = 0x1A, KEY_X = 0x1B, KEY_Z = 0x1D, KEY_ENTER = 0x28, KEY_ESC = 0x29,
	KEY_BACKSPACE = 0x2A, KEY_SPACE = 0x2C, KEY_F1 = 0x3A,
	KEY_RIGHT = 0x4F, KEY_LEFT = 0x50, KEY_DOWN = 0x51, KEY_UP = 0x52
};

// Pad con mappatura nota (PS3/PS4/PS5, Xbox, Switch Pro, 8BitDo...)
static const u32 s_KnownMap[PB_MAPPABLE] =
{
	GamePadButtonUp, GamePadButtonDown, GamePadButtonLeft, GamePadButtonRight,
	GamePadButtonCross, GamePadButtonCircle, GamePadButtonSquare, GamePadButtonTriangle,
	GamePadButtonL1, GamePadButtonR1, GamePadButtonL2, GamePadButtonR2,
	GamePadButtonSelect, GamePadButtonStart, GamePadButtonL3, GamePadButtonR3
};

// Pad HID generici: indice del pulsante grezzo (-1 = non mappato).
// Disposizione tipica dei pad USB economici; si puo' rifare dal menu.
static const int s_GenericMap[PB_MAPPABLE] =
{
	-1, -1, -1, -1,
	2, 1, 3, 0,
	4, 5, 6, 7,
	8, 9, 10, 11
};

CInput::CInput (void)
:	m_bKeyboard (false),
	m_Modifiers (0),
	m_bCustom (false),
	m_Prev (0),
	m_Pressed (0),
	m_nCapturePad (0)
{
	memset (m_Pad, 0, sizeof m_Pad);
	memset ((void *) m_Keys, 0, sizeof m_Keys);
	memset (m_Custom, 0, sizeof m_Custom);
	memset (m_Buttons, 0, sizeof m_Buttons);
	s_pThis = this;
}

void CInput::Attach (unsigned nPad, CUSBGamePadDevice *pDevice)
{
	if (nPad >= MAX_PADS)
		return;
	TPad &p = m_Pad[nPad];
	p.Device = pDevice;
	p.Known = !!(pDevice->GetProperties () & GamePadPropertyIsKnown);
	memcpy (&p.State, pDevice->GetInitialState (), sizeof p.State);
	p.Present = true;
	pDevice->RegisterRemovedHandler (PadRemoved, (void *) (uintptr) nPad);
	pDevice->RegisterStatusHandler (PadHandler);
	CLogger::Get ()->Write ("input", LogNotice, "Controller %u collegato (%s, %d pulsanti)",
				nPad + 1, p.Known ? "riconosciuto" : "generico", p.State.nbuttons);
}

void CInput::AttachKeyboard (CUSBKeyboardDevice *pKeyboard)
{
	pKeyboard->RegisterKeyStatusHandlerRaw (KeyHandler);
	m_bKeyboard = true;
}

const char *CInput::PadName (unsigned nPad) const
{
	if (!m_Pad[nPad].Present)
		return "non collegato";
	return m_Pad[nPad].Known ? "collegato (mappatura nota)" : "collegato (generico)";
}

void CInput::PadHandler (unsigned nDevice, const TGamePadState *pState)
{
	if (s_pThis && nDevice < MAX_PADS && pState)
		memcpy (&s_pThis->m_Pad[nDevice].State, pState, sizeof (TGamePadState));
}

void CInput::PadRemoved (CDevice *pDevice, void *pContext)
{
	unsigned n = (unsigned) (uintptr) pContext;
	if (s_pThis && n < MAX_PADS)
	{
		s_pThis->m_Pad[n].Present = false;
		s_pThis->m_Pad[n].Device = 0;
	}
}

void CInput::KeyHandler (unsigned char ucModifiers, const unsigned char RawKeys[6])
{
	if (!s_pThis)
		return;
	s_pThis->m_Modifiers = ucModifiers;
	for (unsigned i = 0; i < 6; i++)
		s_pThis->m_Keys[i] = RawKeys[i];
}

static bool HatHas (int nHat, int nDir)	// nDir: 0 su, 2 destra, 4 giu', 6 sinistra
{
	if (nHat < 0 || nHat > 7)
		return false;
	int d = (nHat - nDir + 8) % 8;
	return d == 0 || d == 1 || d == 7;
}

static int AxisNorm (const TGamePadState &s, unsigned i)	// -32768..32767
{
	if ((int) i >= s.naxes)
		return 0;
	int lo = s.axes[i].minimum, hi = s.axes[i].maximum;
	if (hi <= lo)
		return 0;
	int v = (int) ((s64) (s.axes[i].value - lo) * 65535 / (hi - lo)) - 32768;
	return v < -32768 ? -32768 : (v > 32767 ? 32767 : v);
}

bool CInput::BindingActive (const TGamePadState &s, const TBinding &b) const
{
	switch (b.Type)
	{
	case 1: return b.Index < 32 && (s.buttons & (1u << b.Index));
	case 2: return AxisNorm (s, b.Index) >  16000;
	case 3: return AxisNorm (s, b.Index) < -16000;
	case 4: return b.Index < (unsigned) s.nhats && HatHas (s.hats[b.Index], b.Value);
	default: return false;
	}
}

u32 CInput::ReadPad (unsigned n)
{
	TPad &p = m_Pad[n];
	if (!p.Present)
		return 0;

	TGamePadState s;
	EnterCritical ();
	memcpy (&s, &p.State, sizeof s);
	LeaveCritical ();

	u32 r = 0;
	if (m_bCustom)
	{
		for (unsigned b = 0; b < PB_MAPPABLE; b++)
			if (BindingActive (s, m_Custom[b]))
				r |= 1u << b;
	}
	else if (p.Known)
	{
		for (unsigned b = 0; b < PB_MAPPABLE; b++)
			if (s.buttons & s_KnownMap[b])
				r |= 1u << b;
	}
	else
	{
		for (unsigned b = 0; b < PB_MAPPABLE; b++)
			if (s_GenericMap[b] >= 0 && (s.buttons & (1u << s_GenericMap[b])))
				r |= 1u << b;
	}

	if (!m_bCustom && !p.Known)
	{
		// croce direzionale da hat o dagli assi 0/1
		if (s.nhats > 0)
		{
			if (HatHas (s.hats[0], 0)) r |= 1u << PB_UP;
			if (HatHas (s.hats[0], 2)) r |= 1u << PB_RIGHT;
			if (HatHas (s.hats[0], 4)) r |= 1u << PB_DOWN;
			if (HatHas (s.hats[0], 6)) r |= 1u << PB_LEFT;
		}
		int ax = AxisNorm (s, 0), ay = AxisNorm (s, 1);
		if (ax < -16000) r |= 1u << PB_LEFT;
		if (ax >  16000) r |= 1u << PB_RIGHT;
		if (ay < -16000) r |= 1u << PB_UP;
		if (ay >  16000) r |= 1u << PB_DOWN;
	}
	else if (p.Known && g_Config.padType == 0)
	{
		// pad digitale: la levetta sinistra funziona come croce direzionale
		int ax = AxisNorm (s, GamePadAxisLeftX), ay = AxisNorm (s, GamePadAxisLeftY);
		if (ax < -20000) r |= 1u << PB_LEFT;
		if (ax >  20000) r |= 1u << PB_RIGHT;
		if (ay < -20000) r |= 1u << PB_UP;
		if (ay >  20000) r |= 1u << PB_DOWN;
	}

	if (p.Known && (s.buttons & GamePadButtonGuide))
		r |= 1u << PB_MENU;
	return r;
}

u32 CInput::ReadKeyboard (void) const
{
	u32 r = 0;
	for (unsigned i = 0; i < 6; i++)
	{
		switch (m_Keys[i])
		{
		case KEY_UP:		r |= 1u << PB_UP; break;
		case KEY_DOWN:		r |= 1u << PB_DOWN; break;
		case KEY_LEFT:		r |= 1u << PB_LEFT; break;
		case KEY_RIGHT:		r |= 1u << PB_RIGHT; break;
		case KEY_Z:		r |= 1u << PB_CROSS; break;
		case KEY_X:		r |= 1u << PB_CIRCLE; break;
		case KEY_A:		r |= 1u << PB_SQUARE; break;
		case KEY_S:		r |= 1u << PB_TRIANGLE; break;
		case KEY_Q:		r |= 1u << PB_L1; break;
		case KEY_W:		r |= 1u << PB_R1; break;
		case KEY_E:		r |= 1u << PB_L2; break;
		case KEY_R:		r |= 1u << PB_R2; break;
		case KEY_ENTER:		r |= 1u << PB_START; break;
		case KEY_SPACE:		r |= 1u << PB_SELECT; break;
		case KEY_ESC:
		case KEY_F1:		r |= 1u << PB_MENU; break;
		case KEY_BACKSPACE:	r |= 1u << PB_CIRCLE; break;
		}
	}
	if (m_Modifiers & 0x20)		// Shift destro = Select
		r |= 1u << PB_SELECT;
	return r;
}

bool CInput::KeyboardEscape (void) const
{
	return !!(ReadKeyboard () & (1u << PB_MENU));
}

void CInput::Update (void)
{
	for (unsigned n = 0; n < MAX_PADS; n++)
		m_Buttons[n] = ReadPad (n);
	m_Buttons[0] |= ReadKeyboard ();

	for (unsigned n = 0; n < MAX_PADS; n++)
	{
		const u32 combo = (1u << PB_SELECT) | (1u << PB_START);
		if ((m_Buttons[n] & combo) == combo)
			m_Buttons[n] |= 1u << PB_MENU;
	}

	u32 all = m_Buttons[0] | m_Buttons[1];
	m_Pressed = all & ~m_Prev;
	m_Prev = all;
}

s16 CInput::Analog (unsigned nPad, unsigned nStick, unsigned nAxis) const
{
	const TPad &p = m_Pad[nPad];
	if (!p.Present)
		return 0;
	unsigned i;
	if (p.Known)
		i = nStick == 0 ? (nAxis == 0 ? GamePadAxisLeftX : GamePadAxisLeftY)
				: (nAxis == 0 ? GamePadAxisRightX : GamePadAxisRightY);
	else
		i = nStick * 2 + nAxis;
	int v = AxisNorm (p.State, i);
	if (v > -3000 && v < 3000)	// zona morta
		v = 0;
	return (s16) v;
}

// ---- mappatura personalizzata ------------------------------------------

void CInput::LoadMapping (const char *pMap)
{
	m_bCustom = false;
	if (!pMap || !*pMap)
		return;
	memset (m_Custom, 0, sizeof m_Custom);
	const char *p = pMap;
	for (unsigned b = 0; b < PB_MAPPABLE && *p; b++)
	{
		unsigned t = 0, i = 0, v = 0;
		if (sscanf (p, "%u.%u.%u", &t, &i, &v) == 3)
		{
			m_Custom[b].Type = t; m_Custom[b].Index = i; m_Custom[b].Value = v;
		}
		p = strchr (p, ',');
		if (!p) break;
		p++;
	}
	m_bCustom = true;
}

void CInput::SaveMapping (char *pBuf, unsigned nSize) const
{
	pBuf[0] = 0;
	unsigned n = 0;
	for (unsigned b = 0; b < PB_MAPPABLE && n < nSize; b++)
		n += snprintf (pBuf + n, nSize - n, "%s%u.%u.%u", b ? "," : "",
			       m_Custom[b].Type, m_Custom[b].Index, m_Custom[b].Value);
}

void CInput::SetCustomBinding (unsigned nButton, const TBinding &rBinding)
{
	if (nButton < PB_MAPPABLE)
		m_Custom[nButton] = rBinding;
}

void CInput::CaptureBegin (unsigned nPad)
{
	m_nCapturePad = nPad;
	EnterCritical ();
	memcpy (&m_CaptureBase, &m_Pad[nPad].State, sizeof m_CaptureBase);
	LeaveCritical ();
}

bool CInput::CaptureStep (TBinding *pOut)
{
	TPad &p = m_Pad[m_nCapturePad];
	if (!p.Present)
		return false;
	TGamePadState s;
	EnterCritical ();
	memcpy (&s, &p.State, sizeof s);
	LeaveCritical ();
	const TGamePadState &b = m_CaptureBase;

	u32 nNew = s.buttons & ~b.buttons;
	if (nNew)
	{
		pOut->Type = 1; pOut->Index = __builtin_ctz (nNew); pOut->Value = 0;
		return true;
	}
	for (int h = 0; h < s.nhats && h < MAX_HATS; h++)
		if (s.hats[h] != b.hats[h] && s.hats[h] >= 0 && s.hats[h] <= 7 && !(s.hats[h] & 1))
		{
			pOut->Type = 4; pOut->Index = h; pOut->Value = s.hats[h];
			return true;
		}
	for (int a = 0; a < s.naxes && a < MAX_AXIS; a++)
	{
		int d = AxisNorm (s, a) - AxisNorm (b, a);
		if (d > 30000 || d < -30000)
		{
			pOut->Type = AxisNorm (s, a) > AxisNorm (b, a) ? 2 : 3;
			// asse che parte da un estremo (grilletti): basta superare il centro
			if (pOut->Type == 2 && AxisNorm (b, a) < -16000 && AxisNorm (s, a) < 16000)
				continue;
			pOut->Index = a; pOut->Value = 0;
			return true;
		}
	}
	return false;
}

bool CInput::BindingHeld (unsigned nPad, const TBinding &rBinding)
{
	if (nPad >= MAX_PADS || !m_Pad[nPad].Present)
		return false;
	TGamePadState s;
	EnterCritical ();
	memcpy (&s, &m_Pad[nPad].State, sizeof s);
	LeaveCritical ();
	return BindingActive (s, rBinding);
}
