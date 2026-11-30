#include "video.h"
#include <circle/logger.h>
#include <string.h>
#include <stdlib.h>

static const char From[] = "video";

CVideo::CVideo (void)
:	m_pFB (0),
	m_nWidth (AREA_W),
	m_nAreaX (0),
	m_nBack (1),
	m_pShadow (0),
	m_nMapW (0)
{
}

CVideo::~CVideo (void)
{
	delete m_pFB;
	free (m_pShadow);
}

bool CVideo::Initialize (void)
{
	// 1) chiede al firmware le dimensioni del display collegato
	unsigned nDispW = 1920, nDispH = 1080;
	{
		CBcmFrameBuffer Probe (0, 0, 16);	// il costruttore legge le dimensioni del display
		nDispW = Probe.GetWidth ();
		nDispH = Probe.GetHeight ();
	}
	if (nDispW == 0 || nDispH == 0)
	{
		nDispW = 640; nDispH = 480;
	}

	// 2) framebuffer alto 480 righe con lo stesso rapporto del display:
	//    il GPU lo scala in modo uniforme, l'area 640x480 resta 4:3
	m_nWidth = (VIDEO_H * nDispW / nDispH + 15) & ~15u;
	if (m_nWidth < AREA_W)
		m_nWidth = AREA_W;
	m_nAreaX = (m_nWidth - AREA_W) / 2;

	m_pFB = new CBcmFrameBuffer (m_nWidth, VIDEO_H, 16, m_nWidth, VIDEO_H * 2);
	if (!m_pFB->Initialize ())
	{
		CLogger::Get ()->Write (From, LogError, "Framebuffer non disponibile");
		return false;
	}

	m_pShadow = (u16 *) aligned_alloc (64, m_nWidth * VIDEO_H * 2);
	if (!m_pShadow)
		return false;
	Clear (0);

	CLogger::Get ()->Write (From, LogNotice, "Display %ux%u, framebuffer %ux%u",
				nDispW, nDispH, m_nWidth, VIDEO_H);
	return true;
}

void CVideo::Clear (u16 nColor)
{
	u32 c = nColor | ((u32) nColor << 16);
	u32 *p = (u32 *) m_pShadow;
	for (unsigned i = 0; i < m_nWidth * VIDEO_H / 2; i++)
		p[i] = c;
}

void CVideo::FillRect (int x, int y, int w, int h, u16 nColor)
{
	if (x < 0) { w += x; x = 0; }
	if (y < 0) { h += y; y = 0; }
	if (x + w > AREA_W) w = AREA_W - x;
	if (y + h > AREA_H) h = AREA_H - y;
	for (int j = 0; j < h; j++)
	{
		u16 *p = AreaPixel (x, y + j);
		for (int i = 0; i < w; i++)
			p[i] = nColor;
	}
}

void CVideo::DimArea (void)
{
	for (int y = 0; y < AREA_H; y++)
	{
		u16 *p = AreaPixel (0, y);
		for (int x = 0; x < AREA_W; x++)
			p[x] = (p[x] >> 2) & 0x39E7;	// circa 25% di luminosita'
	}
}

int CVideo::TextWidth (const char *pText, int nScale) const
{
	return (int) strlen (pText) * (int) m_Font.GetCharWidth () * nScale;
}

void CVideo::DrawText (int x, int y, const char *pText, u16 nColor, int nScale)
{
	const int cw = m_Font.GetCharWidth (), ch = m_Font.GetCharHeight ();
	for (; *pText; pText++, x += cw * nScale)
	{
		if (x + cw * nScale > AREA_W)
			break;
		for (int py = 0; py < ch; py++)
		{
			CCharGenerator::TPixelLine Line = m_Font.GetPixelLine (*pText, py);
			for (int px = 0; px < cw; px++)
			{
				if (!m_Font.GetPixel (px, Line))
					continue;
				for (int sy = 0; sy < nScale; sy++)
				{
					int yy = y + py * nScale + sy;
					if (yy < 0 || yy >= AREA_H)
						continue;
					u16 *p = AreaPixel (x + px * nScale, yy);
					for (int sx = 0; sx < nScale; sx++)
						p[sx] = nColor;
				}
			}
		}
	}
}

void CVideo::BlitGame (const void *pData, unsigned nWidth, unsigned nHeight, size_t nPitch)
{
	if (!pData || nWidth == 0 || nHeight == 0)
		return;

	if (nWidth != m_nMapW)
	{
		for (unsigned x = 0; x < AREA_W; x++)
			m_XMap[x] = (u16) (x * nWidth / AREA_W);
		m_nMapW = nWidth;
	}

	const u8 *pSrc = (const u8 *) pData;
	for (unsigned y = 0; y < AREA_H; y++)
	{
		const u16 *s = (const u16 *) (pSrc + (y * nHeight / AREA_H) * nPitch);
		u16 *d = AreaPixel (0, y);
		for (unsigned x = 0; x < AREA_W; x += 4)
		{
			d[x]     = s[m_XMap[x]];
			d[x + 1] = s[m_XMap[x + 1]];
			d[x + 2] = s[m_XMap[x + 2]];
			d[x + 3] = s[m_XMap[x + 3]];
		}
	}
}

void CVideo::Present (bool bVSync)
{
	// La memoria del framebuffer e' "device" (non cacheata): copia a blocchi
	// allineati da 16 byte, molto piu' veloce delle scritture a 16 bit.
	const unsigned nPitch = m_pFB->GetPitch ();
	uintptr nBase = m_pFB->GetBuffer () + m_nBack * VIDEO_H * nPitch;
	const unsigned nWords = m_nWidth * 2 / 16;

	for (unsigned y = 0; y < VIDEO_H; y++)
	{
		const __uint128_t *s = (const __uint128_t *) (m_pShadow + y * m_nWidth);
		volatile __uint128_t *d = (volatile __uint128_t *) (nBase + y * nPitch);
		for (unsigned i = 0; i < nWords; i++)
			d[i] = s[i];
	}
	__asm__ volatile ("dsb sy" ::: "memory");

	m_pFB->SetVirtualOffset (0, m_nBack * VIDEO_H);
	if (bVSync)
		m_pFB->WaitForVerticalSync ();
	m_nBack ^= 1;
}
