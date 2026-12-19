// ID_VL.C

#include <dos.h>
#include <mem.h>
#include <string.h>
#include <conio.h>
#include "wl_def.h"
#pragma hdrstop

//
// SC_INDEX is expected to stay at SC_MAPMASK for proper operation
//

byte vram_backbuf[64000];
byte latch_mem[131072];

byte *vbuf=vram_backbuf;
byte *vdisp=(byte *)0xa0000;

unsigned linewidth=320;

boolean		screenfaded;
boolean		vl_hud_dirty = true;
unsigned bordercolor;

byte		palette1[256][3], palette2[256][3];

//===========================================================================


/*
=======================
=
= VL_Shutdown
=
=======================
*/

void	VL_Shutdown (void)
{
	VL_SetTextMode ();
}


/*
=======================
=
= VL_SetVGAPlaneMode
=
=======================
*/

void	VL_SetVGAPlaneMode (void)
{
	_asm {
		mov eax,0013h
		int 10h
   }
	vbuf = vram_backbuf;
	vdisp = (byte *)0xa0000;
	linewidth = 320;
	vl_hud_dirty = true;
	memset(vram_backbuf, 0, sizeof(vram_backbuf));
}

void	VL_PresentScreen (void)
{
	vl_hud_dirty = false;
	_asm {
		lea esi, vram_backbuf
		mov edi, 0a0000h
		mov ecx, 16000
		cld
		rep movsd
	}
}

void	VL_PresentRect (int x, int y, int width, int height)
{
	int x1, y1, dwords, row;
	unsigned ofs;
	if (width <= 0 || height <= 0)
		return;
	if (x < 0) { width += x; x = 0; }
	if (y < 0) { height += y; y = 0; }
	x1 = x + width;
	y1 = y + height;
	if (x1 > 320) x1 = 320;
	if (y1 > 200) y1 = 200;
	x &= ~3;
	x1 = (x1 + 3) & ~3;
	if (x1 > 320) x1 = 320;
	width = x1 - x;
	height = y1 - y;
	if (width <= 0 || height <= 0)
		return;
	ofs = (unsigned)(y * 320 + x);
	if (width == 320)
	{
		dwords = height * 80;
		_asm {
			lea esi, vram_backbuf
			add esi, ofs
			mov edi, 0a0000h
			add edi, ofs
			mov ecx, dwords
			cld
			rep movsd
		}
		return;
	}
	dwords = width >> 2;
	for (row = 0; row < height; row++, ofs += 320)
	{
		_asm {
			lea esi, vram_backbuf
			add esi, ofs
			mov edi, 0a0000h
			add edi, ofs
			mov ecx, dwords
			cld
			rep movsd
		}
	}
}

void	VL_PresentView (unsigned ofs, int width, int height)
{
	if (vl_hud_dirty)
	{
		VL_PresentScreen ();
		return;
	}
	VL_PresentRect ((int)(ofs % 320), (int)(ofs / 320), width, height);
}

/*
=======================
=
= VL_SetTextMode
=
=======================
*/

void	VL_SetTextMode (void)
{
	_asm {
		mov	eax,3
		int	0x10
	}
}

/*
=============================================================================

						PALETTE OPS

		To avoid snow, do a WaitVBL BEFORE calling these

=============================================================================
*/


/*
=================
=
= VL_FillPalette
=
=================
*/

void VL_FillPalette (int red, int green, int blue)
{
	int	i;

	outportb (PEL_WRITE_ADR,0);
	for (i=0;i<256;i++)
	{
		outportb (PEL_DATA,red);
		outportb (PEL_DATA,green);
		outportb (PEL_DATA,blue);
	}
}

//===========================================================================

/*
=================
=
= VL_SetColor
=
=================
*/

void VL_SetColor	(int color, int red, int green, int blue)
{
	outportb (PEL_WRITE_ADR,color);
	outportb (PEL_DATA,red);
	outportb (PEL_DATA,green);
	outportb (PEL_DATA,blue);
}

//===========================================================================

/*
=================
=
= VL_GetColor
=
=================
*/

void VL_GetColor	(int color, int *red, int *green, int *blue)
{
	outportb (PEL_READ_ADR,color);
	*red = inportb (PEL_DATA);
	*green = inportb (PEL_DATA);
	*blue = inportb (PEL_DATA);
}

//===========================================================================

/*
=================
=
= VL_SetPalette
=
= If fast palette setting has been tested for, it is used
= (some cards don't like outsb palette setting)
=
=================
*/

void VL_SetPalette (byte *palette)
{
/*	int	i;

	outportb (PEL_WRITE_ADR,0);
	for (i=0;i<768;i++)
		outportb(PEL_DATA,*palette++);*/

	_asm {
		mov	edx,PEL_WRITE_ADR
		xor	al,al
		out	dx,al
		mov	edx,PEL_DATA
		mov	esi,dword ptr palette
		mov	ecx,768
		rep	outsb
	}
}


//===========================================================================

/*
=================
=
= VL_GetPalette
=
= This does not use the port string instructions,
= due to some incompatabilities
=
=================
*/

void VL_GetPalette (byte *palette)
{
	int	i;

	outportb (PEL_READ_ADR,0);
	for (i=0;i<768;i++)
		*palette++ = inportb(PEL_DATA);
}


//===========================================================================

/*
=================
=
= VL_FadeOut
=
= Fades the current palette to the given color in the given number of steps
=
=================
*/

void VL_FadeOut (int start, int end, int red, int green, int blue, int steps)
{
	int		i,j,orig,delta;
	byte	*origptr, *newptr;

	VL_WaitVBL(1);
	VL_GetPalette (&palette1[0][0]);
	memcpy (palette2,palette1,768);

//
// fade through intermediate frames
//
	for (i=0;i<steps;i++)
	{
		origptr = &palette1[start][0];
		newptr = &palette2[start][0];
		for (j=start;j<=end;j++)
		{
			orig = *origptr++;
			delta = red-orig;
			*newptr++ = orig + delta * i / steps;
			orig = *origptr++;
			delta = green-orig;
			*newptr++ = orig + delta * i / steps;
			orig = *origptr++;
			delta = blue-orig;
			*newptr++ = orig + delta * i / steps;
		}

		VL_WaitVBL(1);
		VL_SetPalette (&palette2[0][0]);
	}

//
// final color
//
	VL_FillPalette (red,green,blue);

	screenfaded = true;
}


/*
=================
=
= VL_FadeIn
=
=================
*/

void VL_FadeIn (int start, int end, byte *palette, int steps)
{
	int		i,j,delta;

	VL_WaitVBL(1);
	VL_GetPalette (&palette1[0][0]);
	memcpy (&palette2[0][0],&palette1[0][0],sizeof(palette1));

	start *= 3;
	end = end*3+2;

//
// fade through intermediate frames
//
	for (i=0;i<steps;i++)
	{
		for (j=start;j<=end;j++)
		{
			delta = palette[j]-palette1[0][j];
			palette2[0][j] = palette1[0][j] + delta * i / steps;
		}

		VL_WaitVBL(1);
		VL_SetPalette (&palette2[0][0]);
	}

//
// final color
//
	VL_SetPalette (palette);
	screenfaded = false;
}

/*
=============================================================================

							PIXEL OPS

=============================================================================
*/

byte	pixmasks[4] = {1,2,4,8};
byte	leftmasks[4] = {15,14,12,8};
byte	rightmasks[4] = {1,3,7,15};

/*
=================
=
= VL_Plot
=
=================
*/

void VL_Plot (int x, int y, int color)
{
	vl_hud_dirty = true;
	vbuf[y*linewidth+x]=(byte)color;
}


/*
=================
=
= VL_Hlin
=
=================
*/

void VL_Hlin (unsigned x, unsigned y, unsigned width, int color)
{
	vl_hud_dirty = true;
	if (width > 0)
		memset(vbuf+y*linewidth+x, color, width);
}


/*
=================
=
= VL_Vlin
=
=================
*/

void VL_Vlin (int x, int y, int height, int color)
{
	byte *dest;

	vl_hud_dirty = true;
	dest = vbuf+y*linewidth+x;

	while (height--)
	{
		*dest = (byte)color;
		dest += linewidth;
	}
}


/*
=================
=
= VL_Bar
=
=================
*/

void VL_Bar (int x, int y, int width, int height, int color)
{
	byte	*dest;

	if (width <= 0 || height <= 0)
		return;
	vl_hud_dirty = true;

	dest = vbuf+y*linewidth+x;
	if (width == (int)linewidth)
	{
		memset(dest, color, (unsigned)(width * height));
		return;
	}

	while (height--)
	{
		memset (dest,color,width);
		dest+=linewidth;
	}
}

/*
============================================================================

							MEMORY OPS

============================================================================
*/

/*
=================
=
= VL_MemToLatch
=
=================
*/

void VL_MemToLatch (byte *source, int width, int height, unsigned dest)
{
	int p, y, px;
	int pwidth = (width + 3) >> 2;
	int planesize = pwidth * height;
	byte *dstbase = latch_mem + dest;

	for (p = 0; p < 4; p++)
	{
		byte *src = source + p * planesize;
		for (y = 0; y < height; y++)
		{
			byte *dst = dstbase + y * width + p;
			for (px = 0; px < pwidth; px++)
			{
				dst[px << 2] = *src++;
			}
		}
	}
}


//===========================================================================


/*
=================
=
= VL_MemToScreen
=
= Draws a block of data to the screen.
=
=================
*/

void VL_MemToScreen (byte *source, int width, int height, int x, int y)
{
	int p, row, px;
	int pwidth = width >> 2;
	int planesize = pwidth * height;
	byte *dstbase = vbuf + y * linewidth + x;
	vl_hud_dirty = true;

	for (p = 0; p < 4; p++)
	{
		byte *src = source + p * planesize;
		for (row = 0; row < height; row++)
		{
			byte *dst = dstbase + row * linewidth + p;
			for (px = 0; px < pwidth; px++)
			{
				dst[px << 2] = *src++;
			}
		}
	}
}

//==========================================================================

/*
=================
=
= VL_LatchToScreen
=
=================
*/

void VL_LatchToScreen (unsigned source, int width, int height, int x, int y)
{
	byte *dest=vbuf+y*linewidth+x;
	byte *src=latch_mem+source;
	int row;
	vl_hud_dirty = true;

	for (row = 0; row < height; row++)
	{
		memcpy(dest, src, width);
		src += width;
		dest += linewidth;
	}
}

//===========================================================================

/*
=================
=
= VL_ScreenToScreen
=
=================
*/

void VL_ScreenToScreen (byte *source, byte *dest,int width, int height)
{
	int row;

	if (width <= 0 || height <= 0)
		return;
	vl_hud_dirty = true;
	if (width == (int)linewidth)
	{
		memcpy(dest, source, (unsigned)(width * height));
		return;
	}
	for (row = 0; row < height; row++)
	{
		memcpy(dest, source, width);
		source += linewidth;
		dest += linewidth;
	}
}
