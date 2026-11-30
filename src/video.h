// PSXPi - video: framebuffer HDMI RGB565 doppio buffer, area di gioco 4:3 al centro
#ifndef PSXPI_VIDEO_H
#define PSXPI_VIDEO_H

#include <circle/bcmframebuffer.h>
#include <circle/chargenerator.h>
#include <circle/types.h>

#define RGB565(r, g, b) ((u16) ((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

#define VIDEO_H		480	// altezza logica del framebuffer
#define AREA_W		640	// area 4:3 dove vengono disegnati gioco e menu
#define AREA_H		480

class CVideo
{
public:
	CVideo (void);
	~CVideo (void);

	bool Initialize (void);

	// Disegno nel buffer ombra (memoria cacheata), poi Present() copia su HDMI
	void Clear (u16 nColor);
	void FillRect (int x, int y, int w, int h, u16 nColor);	// coordinate nell'area 640x480
	void DrawText (int x, int y, const char *pText, u16 nColor, int nScale = 1);
	int  TextWidth (const char *pText, int nScale = 1) const;
	int  CharHeight (void) const { return m_Font.GetCharHeight (); }
	void DimArea (void);		// scurisce l'area (sfondo del menu in gioco)

	// Fotogramma del gioco (RGB565) scalato a 640x480
	void BlitGame (const void *pData, unsigned nWidth, unsigned nHeight, size_t nPitch);

	void Present (bool bVSync);

private:
	u16 *AreaPixel (int x, int y) { return m_pShadow + y * m_nWidth + m_nAreaX + x; }

private:
	CBcmFrameBuffer *m_pFB;
	CCharGenerator   m_Font;
	unsigned m_nWidth;		// larghezza framebuffer (proporzionata al display)
	unsigned m_nAreaX;		// offset orizzontale dell'area 4:3
	unsigned m_nBack;		// indice buffer posteriore (0/1)
	u16     *m_pShadow;

	unsigned m_nMapW;		// cache della tabella di scalatura orizzontale
	u16      m_XMap[AREA_W];
};

#endif
