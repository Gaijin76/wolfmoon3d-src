// ID_VL.C

#include <dos.h>
#include <i86.h>
#include <mem.h>
#include <string.h>
#include <conio.h>
#include "wl_def.h"
#pragma hdrstop

//
// SC_INDEX is expected to stay at SC_MAPMASK for proper operation
//

byte vram_backbuf[64000];
byte hres_buf[640 * 480];
byte latch_mem[131072];

byte *vbuf=vram_backbuf;
byte *vdisp=(byte *)0xa0000;

unsigned linewidth=320;
unsigned draw_stride=320;

boolean		screenfaded;
boolean		vl_hud_dirty = true;
unsigned bordercolor;

byte		palette1[256][3], palette2[256][3];

int		opt_vid_mode = VID_MODE13_320X200;
int		opt_vid_dbl  = 0;	/* 0 = normal 1x2 (ModeX) / 2x2 (VESA), 1 = 2x2 doubled-col write */
int		vl_active_mode = VID_MODE13_320X200;

static unsigned short vl_dup2_u16[256];
static boolean vl_dup2_ready = false;
static byte vl_row640[640];

/* Mode X 320x400 double-buffer state */
static int vl_mx_page = 0;

/* VESA state (LFB preferred, banked 0xA0000 fallback) */
static byte *vl_vesa_lfb = NULL;
static unsigned long vl_vesa_lfb_lin = 0;
static unsigned vl_vesa_pitch = 640;
static unsigned vl_vesa_yofs = 0;
static unsigned vl_vesa_gran_mul = 1;
static int vl_vesa_cur_bank = -1;
static byte vl_saved_pal[768];
static boolean vl_have_pal = false;

#pragma pack(push, 1)
typedef struct {
	unsigned short mode_attr;
	unsigned char  win_a_attr;
	unsigned char  win_b_attr;
	unsigned short win_gran;
	unsigned short win_size;
	unsigned short win_a_seg;
	unsigned short win_b_seg;
	unsigned long  win_func;
	unsigned short bytes_per_line;
	unsigned short x_res;
	unsigned short y_res;
	unsigned char  x_char_size;
	unsigned char  y_char_size;
	unsigned char  num_planes;
	unsigned char  bpp;
	unsigned char  num_banks;
	unsigned char  mem_model;
	unsigned char  bank_size;
	unsigned char  num_img_pages;
	unsigned char  reserved1;
	unsigned char  red_mask_size;
	unsigned char  red_field_pos;
	unsigned char  green_mask_size;
	unsigned char  green_field_pos;
	unsigned char  blue_mask_size;
	unsigned char  blue_field_pos;
	unsigned char  rsvd_mask_size;
	unsigned char  rsvd_field_pos;
	unsigned char  direct_color_info;
	unsigned long  phys_base_ptr;
	unsigned long  offscreen_mem_off;
	unsigned short offscreen_mem_size;
	unsigned char  reserved2[206];
} VbeModeInfo;

typedef struct {
	unsigned long edi, esi, ebp, reserved;
	unsigned long ebx, edx, ecx, eax;
	unsigned short flags, es, ds, fs, gs, ip, cs, sp, ss;
} DpmiRMRegs;
#pragma pack(pop)

static void VL_EnsureDup2LUT (void)
{
	int i;
	if (vl_dup2_ready)
		return;
	for (i = 0; i < 256; i++)
		vl_dup2_u16[i] = (unsigned short)(i | (i << 8));
	vl_dup2_ready = true;
}

static void VL_UnmapVesaLFB (void)
{
	if (vl_vesa_lfb_lin != 0)
	{
		union REGS r;
		memset(&r, 0, sizeof(r));
		r.w.ax = 0x0801;
		r.w.bx = (unsigned short)(vl_vesa_lfb_lin >> 16);
		r.w.cx = (unsigned short)(vl_vesa_lfb_lin & 0xFFFF);
		int386(0x31, &r, &r);
		vl_vesa_lfb_lin = 0;
	}
	vl_vesa_lfb = NULL;
	vl_vesa_cur_bank = -1;
}

static unsigned long VL_MapVesaLFB (unsigned long phys, unsigned long size)
{
	union REGS r;
	memset(&r, 0, sizeof(r));
	r.w.ax = 0x0800;
	r.w.bx = (unsigned short)(phys >> 16);
	r.w.cx = (unsigned short)(phys & 0xFFFF);
	r.w.si = (unsigned short)(size >> 16);
	r.w.di = (unsigned short)(size & 0xFFFF);
	int386(0x31, &r, &r);
	if (r.w.cflag)
		return 0;
	return ((unsigned long)r.w.bx << 16) | (unsigned long)r.w.cx;
}

static boolean VL_VbeGetModeInfo (unsigned short mode, VbeModeInfo *out)
{
	union REGS r;
	struct SREGS sr;
	DpmiRMRegs rm;
	unsigned short rm_seg, rm_sel;
	byte *rm_ptr;
	boolean ok = false;

	memset(&r, 0, sizeof(r));
	r.w.ax = 0x0100;
	r.w.bx = 32;	/* 512 bytes */
	int386(0x31, &r, &r);
	if (r.w.cflag)
		return false;
	rm_seg = r.w.ax;
	rm_sel = r.w.dx;
	rm_ptr = (byte *)((unsigned long)rm_seg << 4);
	memset(rm_ptr, 0, 512);

	memset(&rm, 0, sizeof(rm));
	rm.eax = 0x4F01;
	rm.ecx = (unsigned long)mode;
	rm.es  = rm_seg;
	rm.edi = 0;

	memset(&r, 0, sizeof(r));
	segread(&sr);
	r.w.ax = 0x0300;
	r.h.bl = 0x10;
	r.h.bh = 0;
	r.w.cx = 0;
	r.x.edi = (unsigned long)&rm;
	sr.es = sr.ds;
	int386x(0x31, &r, &r, &sr);

	if (!r.w.cflag && (rm.eax & 0xFFFF) == 0x004F)
	{
		memcpy(out, rm_ptr, sizeof(VbeModeInfo));
		ok = true;
	}

	memset(&r, 0, sizeof(r));
	r.w.ax = 0x0101;
	r.w.dx = rm_sel;
	int386(0x31, &r, &r);
	return ok;
}

static boolean VL_VbeSetMode (unsigned short mode)
{
	union REGS r;
	memset(&r, 0, sizeof(r));
	r.w.ax = 0x4F02;
	r.w.bx = mode;
	int386(0x10, &r, &r);
	return (r.w.ax == 0x004F);
}

static void VL_VbeSetBank (int bank)
{
	union REGS r;
	if (bank == vl_vesa_cur_bank)
		return;
	vl_vesa_cur_bank = bank;
	memset(&r, 0, sizeof(r));
	r.w.ax = 0x4F05;
	r.w.bx = 0;
	r.w.dx = (unsigned short)(bank * (int)vl_vesa_gran_mul);
	int386(0x10, &r, &r);
}

static void VL_ModeXSetStart (unsigned start_ofs)
{
	outp(CRTC_INDEX, CRTC_STARTHIGH);
	outp(CRTC_INDEX + 1, (int)((start_ofs >> 8) & 0xFF));
	outp(CRTC_INDEX, CRTC_STARTLOW);
	outp(CRTC_INDEX + 1, (int)(start_ofs & 0xFF));
}

static void VL_EnterModeX320x400 (void)
{
	int max_scan;
	_asm {
		mov eax, 0013h
		int 10h
	}
	/* Disable Chain-4 -> planar 4-plane Mode X */
	outp(SC_INDEX, SC_MEMMODE);
	outp(SC_INDEX + 1, 0x06);
	/* Clear all 4 planes (256 KB VGA VRAM) */
	outp(SC_INDEX, SC_MAPMASK);
	outp(SC_INDEX + 1, 0x0F);
	memset((byte *)0xA0000, 0, 0x10000);
	/* Disable dword mode, enable byte mode */
	outp(CRTC_INDEX, CRTC_UNDERLINE);
	outp(CRTC_INDEX + 1, 0x00);
	outp(CRTC_INDEX, CRTC_MODE);
	outp(CRTC_INDEX + 1, 0xE3);
	/* Set MaxScanLine bits 0..4 = 0 -> 400 unique vertical scanlines */
	outp(CRTC_INDEX, CRTC_MAXSCANLINE);
	max_scan = inp(CRTC_INDEX + 1);
	outp(CRTC_INDEX + 1, max_scan & 0xE0);
	/* Reset display start to page 0 */
	vl_mx_page = 0;
	VL_ModeXSetStart(0);
	vl_active_mode = VID_MODEX_320X400;
}

static boolean VL_EnterVesa (int mode)
{
	unsigned short vbe_mode = (mode == VID_VESA_640X480) ? 0x101 : 0x100;
	unsigned target_h = (mode == VID_VESA_640X480) ? 480 : 400;
	VbeModeInfo info;
	unsigned long bytes_total;

	VL_EnsureDup2LUT();
	if (!VL_VbeGetModeInfo(vbe_mode, &info))
		return false;
	if ((info.mode_attr & 0x0001) == 0 || info.bpp != 8 || info.x_res != 640 || info.y_res != target_h)
		return false;

	vl_vesa_pitch = info.bytes_per_line ? (unsigned)info.bytes_per_line : 640;
	vl_vesa_yofs = (target_h > 400) ? ((target_h - 400) >> 1) : 0;
	vl_vesa_gran_mul = (info.win_gran > 0 && info.win_gran < 64) ? (unsigned)(64 / info.win_gran) : 1;
	vl_vesa_cur_bank = -1;
	bytes_total = (unsigned long)vl_vesa_pitch * (unsigned long)target_h;

	/* Prefer VBE 2.0 Linear Frame Buffer (bit 7 of mode_attr = 0x0080) */
	if ((info.mode_attr & 0x0080) && info.phys_base_ptr != 0)
	{
		unsigned long lin = VL_MapVesaLFB(info.phys_base_ptr, bytes_total);
		if (lin != 0)
		{
			if (VL_VbeSetMode((unsigned short)(vbe_mode | 0x4000)))
			{
				vl_vesa_lfb_lin = lin;
				vl_vesa_lfb = (byte *)lin;
				memset(vl_vesa_lfb, 0, bytes_total);
				vl_active_mode = mode;
				return true;
			}
			vl_vesa_lfb_lin = lin;
			VL_UnmapVesaLFB();
		}
	}

	/* Fallback: VBE 1.2 banked window at 0xA0000 */
	if ((info.win_a_attr & 0x05) == 0x05 && VL_VbeSetMode(vbe_mode))
	{
		unsigned long clr_pos = 0;
		int bank = 0;
		while (clr_pos < bytes_total)
		{
			unsigned long chunk = bytes_total - clr_pos;
			if (chunk > 65536UL) chunk = 65536UL;
			VL_VbeSetBank(bank);
			memset((byte *)0xA0000, 0, (unsigned)chunk);
			clr_pos += chunk;
			bank++;
		}
		vl_vesa_lfb = NULL;
		vl_active_mode = mode;
		return true;
	}
	return false;
}

static void VL_VesaWriteRowBanked (unsigned long dst_ofs, const byte *src, unsigned len)
{
	int bank = (int)(dst_ofs >> 16);
	unsigned bofs = (unsigned)(dst_ofs & 0xFFFF);
	unsigned rem = 65536U - bofs;
	VL_VbeSetBank(bank);
	if (len <= rem)
	{
		memcpy((byte *)0xA0000 + bofs, src, len);
	}
	else
	{
		memcpy((byte *)0xA0000 + bofs, src, rem);
		VL_VbeSetBank(bank + 1);
		memcpy((byte *)0xA0000, src + rem, len - rem);
	}
}

static void VL_PresentModeX320x400 (void)
{
	unsigned page_ofs = vl_mx_page ? 0x8000U : 0x0000U;
	byte *vram = (byte *)0xA0000 + page_ofs;
	int y;

	if (opt_vid_dbl)
	{
		/* Fast 2x2 doubled-column Mode X writes: SC_MAPMASK pairs (0+1, 2+3)
		 * write 2 horizontal pixels in a single bus write (half the writes!). */
		int pair;
		static const byte pair_mask[2] = { 0x03, 0x0C };
		outp(SC_INDEX, SC_MAPMASK);
		for (pair = 0; pair < 2; pair++)
		{
			byte *dst = vram;
			int px0 = pair << 1;
			outp(SC_INDEX + 1, pair_mask[pair]);
			for (y = 0; y < 200; y++)
			{
				const byte *src = vram_backbuf + y * 320 + px0;
				byte *dst2 = dst + 80;
				int bx;
				for (bx = 0; bx < 80; bx++)
				{
					byte c = src[bx << 2];
					dst[bx] = c;
					dst2[bx] = c;
				}
				dst += 160;
			}
		}
	}
	else
	{
		/* Crisp 320x200 -> 320x400 scan-doubled planar copy */
		int plane;
		outp(SC_INDEX, SC_MAPMASK);
		for (plane = 0; plane < 4; plane++)
		{
			byte *dst = vram;
			outp(SC_INDEX + 1, 1 << plane);
			for (y = 0; y < 200; y++)
			{
				const byte *src = vram_backbuf + y * 320 + plane;
				byte *dst2 = dst + 80;
				int bx;
				for (bx = 0; bx < 80; bx++)
				{
					byte c = src[bx << 2];
					dst[bx] = c;
					dst2[bx] = c;
				}
				dst += 160;
			}
		}
	}
	VL_ModeXSetStart(page_ofs);
	vl_mx_page ^= 1;
}

static void VL_PresentVesaRange (int y0, int y1)
{
	int y, x;
	unsigned long base_ofs;

	if (y0 < 0) y0 = 0;
	if (y1 > 200) y1 = 200;
	if (y0 >= y1) return;

	if (vl_vesa_lfb != NULL)
	{
		base_ofs = (unsigned long)(vl_vesa_yofs + (unsigned)(y0 << 1)) * (unsigned long)vl_vesa_pitch;
		for (y = y0; y < y1; y++)
		{
			const byte *src = vram_backbuf + y * 320;
			unsigned short *roww = (unsigned short *)vl_row640;
			byte *dst = vl_vesa_lfb + base_ofs;
			for (x = 0; x < 320; x++)
				roww[x] = vl_dup2_u16[src[x]];
			memcpy(dst, vl_row640, 640);
			memcpy(dst + vl_vesa_pitch, vl_row640, 640);
			base_ofs += (unsigned long)(vl_vesa_pitch << 1);
		}
	}
	else
	{
		base_ofs = (unsigned long)(vl_vesa_yofs + (unsigned)(y0 << 1)) * (unsigned long)vl_vesa_pitch;
		for (y = y0; y < y1; y++)
		{
			const byte *src = vram_backbuf + y * 320;
			unsigned short *roww = (unsigned short *)vl_row640;
			for (x = 0; x < 320; x++)
				roww[x] = vl_dup2_u16[src[x]];
			VL_VesaWriteRowBanked(base_ofs, vl_row640, 640);
			VL_VesaWriteRowBanked(base_ofs + (unsigned long)vl_vesa_pitch, vl_row640, 640);
			base_ofs += (unsigned long)(vl_vesa_pitch << 1);
		}
	}
}

void VL_GetHResDims (int mode, int dbl, int *out_w, int *out_h, int *out_xdup, int *out_par_mul, int *out_hud_h)
{
	if (mode == VID_MODEX_320X400)
	{
		*out_w = dbl ? 160 : 320;
		*out_h = 320;
		*out_xdup = dbl ? 2 : 1;
		*out_par_mul = dbl ? 4 : 2;
		*out_hud_h = 80;
		return;
	}
	if (mode == VID_VESA_640X400)
	{
		*out_w = dbl ? 320 : 640;
		*out_h = 320;
		*out_xdup = dbl ? 2 : 1;
		*out_par_mul = dbl ? 2 : 1;
		*out_hud_h = 80;
		return;
	}
	if (mode == VID_VESA_640X480)
	{
		*out_w = dbl ? 320 : 640;
		*out_h = 400;
		*out_xdup = dbl ? 2 : 1;
		*out_par_mul = dbl ? 2 : 1;
		*out_hud_h = 80;
		return;
	}
	*out_w = 320;
	*out_h = 160;
	*out_xdup = 1;
	*out_par_mul = 1;
	*out_hud_h = 40;
}

void VL_PresentHRes (int src_w, int src_h, int xdup, int status_h_on_screen)
{
	int y, x;
	(void)status_h_on_screen;

	if (vl_active_mode == VID_MODEX_320X400)
	{
		unsigned page_ofs = vl_mx_page ? 0x8000U : 0x0000U;
		byte *vram = (byte *)0xA0000 + page_ofs;
		if (src_h > 320) src_h = 320;
		outp(SC_INDEX, SC_MAPMASK);
		if (xdup == 2 && src_w == 160)
		{
			/* Native 160x320 -> 320x320 via SC_MAPMASK doubled-column writes (2 pixels per byte!) */
			static const byte pair_mask[2] = { 0x03, 0x0C };
			int pair;
			for (pair = 0; pair < 2; pair++)
			{
				byte *dst = vram;
				outp(SC_INDEX + 1, pair_mask[pair]);
				for (y = 0; y < src_h; y++)
				{
					const byte *src = hres_buf + y * 160 + pair;
					int bx;
					for (bx = 0; bx < 80; bx++)
						dst[bx] = src[bx << 1];
					dst += 80;
				}
			}
		}
		else
		{
			/* Native 320x320 planar 4-plane copy */
			int plane;
			for (plane = 0; plane < 4; plane++)
			{
				byte *dst = vram;
				outp(SC_INDEX + 1, 1 << plane);
				for (y = 0; y < src_h; y++)
				{
					const byte *src = hres_buf + y * 320 + plane;
					int bx;
					for (bx = 0; bx < 80; bx++)
						dst[bx] = src[bx << 2];
					dst += 80;
				}
			}
		}
		/* Bottom 40-row status bar (scan-doubled 1x2 -> 80 rows at y = 320..399) */
		{
			int plane;
			for (plane = 0; plane < 4; plane++)
			{
				byte *dst = vram + 320 * 80;
				outp(SC_INDEX + 1, 1 << plane);
				for (y = 160; y < 200; y++)
				{
					const byte *src = vram_backbuf + y * 320 + plane;
					byte *dst2 = dst + 80;
					int bx;
					for (bx = 0; bx < 80; bx++)
					{
						byte c = src[bx << 2];
						dst[bx] = c;
						dst2[bx] = c;
					}
					dst += 160;
				}
			}
		}
		VL_ModeXSetStart(page_ofs);
		vl_mx_page ^= 1;
		vl_hud_dirty = false;
		return;
	}

	if (vl_active_mode == VID_VESA_640X400 || vl_active_mode == VID_VESA_640X480)
	{
		unsigned target_h = (vl_active_mode == VID_VESA_640X480) ? 480 : 400;
		unsigned long base_ofs = 0;
		if ((unsigned)src_h + 80 > target_h)
			src_h = (int)target_h - 80;

		VL_EnsureDup2LUT();

		/* 3D viewport: native 640 or 2x1 doubled columns from 320 */
		if (vl_vesa_lfb != NULL)
		{
			for (y = 0; y < src_h; y++)
			{
				byte *dst = vl_vesa_lfb + base_ofs;
				if (xdup == 2 && src_w == 320)
				{
					const byte *src = hres_buf + y * 320;
					unsigned short *roww = (unsigned short *)dst;
					for (x = 0; x < 320; x++)
						roww[x] = vl_dup2_u16[src[x]];
				}
				else
				{
					memcpy(dst, hres_buf + y * 640, 640);
				}
				base_ofs += (unsigned long)vl_vesa_pitch;
			}
			/* Status bar: 40 rows from vram_backbuf scaled 2x2 -> 640x80 */
			for (y = 160; y < 200; y++)
			{
				const byte *src = vram_backbuf + y * 320;
				unsigned short *roww = (unsigned short *)vl_row640;
				byte *dst = vl_vesa_lfb + base_ofs;
				for (x = 0; x < 320; x++)
					roww[x] = vl_dup2_u16[src[x]];
				memcpy(dst, vl_row640, 640);
				memcpy(dst + vl_vesa_pitch, vl_row640, 640);
				base_ofs += (unsigned long)(vl_vesa_pitch << 1);
			}
		}
		else
		{
			for (y = 0; y < src_h; y++)
			{
				if (xdup == 2 && src_w == 320)
				{
					const byte *src = hres_buf + y * 320;
					unsigned short *roww = (unsigned short *)vl_row640;
					for (x = 0; x < 320; x++)
						roww[x] = vl_dup2_u16[src[x]];
					VL_VesaWriteRowBanked(base_ofs, vl_row640, 640);
				}
				else
				{
					VL_VesaWriteRowBanked(base_ofs, hres_buf + y * 640, 640);
				}
				base_ofs += (unsigned long)vl_vesa_pitch;
			}
			for (y = 160; y < 200; y++)
			{
				const byte *src = vram_backbuf + y * 320;
				unsigned short *roww = (unsigned short *)vl_row640;
				for (x = 0; x < 320; x++)
					roww[x] = vl_dup2_u16[src[x]];
				VL_VesaWriteRowBanked(base_ofs, vl_row640, 640);
				VL_VesaWriteRowBanked(base_ofs + (unsigned long)vl_vesa_pitch, vl_row640, 640);
				base_ofs += (unsigned long)(vl_vesa_pitch << 1);
			}
		}
		vl_hud_dirty = false;
		return;
	}
	VL_PresentScreen();
}

const char *VL_VideoModeName (int mode)
{
	switch (mode)
	{
	case VID_MODEX_320X400: return "ModeX 320x400";
	case VID_VESA_640X400:  return "VESA 640x400";
	case VID_VESA_640X480:  return "VESA 640x480";
	default:                return "Mode13h 320x200";
	}
}

/*
=======================
=
= VL_Shutdown
=
=======================
*/

void	VL_Shutdown (void)
{
	VL_UnmapVesaLFB();
	VL_SetTextMode ();
}


/*
=======================
=
= VL_SetVGAPlaneMode
=
=======================
*/

boolean	VL_ApplyVideoMode (int mode)
{
	boolean ok = true;
	if (mode < 0 || mode >= VID_MODE_COUNT)
		mode = VID_MODE13_320X200;

	VL_UnmapVesaLFB();

	if (mode == VID_MODEX_320X400)
	{
		VL_EnterModeX320x400();
	}
	else if (mode == VID_VESA_640X400 || mode == VID_VESA_640X480)
	{
		if (!VL_EnterVesa(mode))
		{
			ok = false;
			mode = VID_MODE13_320X200;
			_asm {
				mov eax, 0013h
				int 10h
			}
			vl_active_mode = VID_MODE13_320X200;
		}
	}
	else
	{
		_asm {
			mov eax, 0013h
			int 10h
		}
		vl_active_mode = VID_MODE13_320X200;
	}

	vbuf = vram_backbuf;
	vdisp = (byte *)0xa0000;
	linewidth = 320;
	draw_stride = 320;
	vl_hud_dirty = true;
	if (vl_have_pal)
		VL_SetPalette(vl_saved_pal);
	return ok;
}

void	VL_SetVGAPlaneMode (void)
{
	memset(vram_backbuf, 0, sizeof(vram_backbuf));
	VL_ApplyVideoMode(opt_vid_mode);
}

void	VL_PresentScreen (void)
{
	vl_hud_dirty = false;
	if (vl_active_mode == VID_MODEX_320X400)
	{
		VL_PresentModeX320x400();
		return;
	}
	if (vl_active_mode == VID_VESA_640X400 || vl_active_mode == VID_VESA_640X480)
	{
		VL_PresentVesaRange(0, 200);
		return;
	}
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
	if (vl_active_mode == VID_MODEX_320X400)
	{
		/* Page-flipped Mode X always refreshes the full back page to avoid stale frames */
		VL_PresentScreen();
		return;
	}
	if (vl_active_mode == VID_VESA_640X400 || vl_active_mode == VID_VESA_640X480)
	{
		VL_PresentVesaRange(y, y + height);
		return;
	}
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
	memcpy(vl_saved_pal, palette, 768);
	vl_have_pal = true;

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
