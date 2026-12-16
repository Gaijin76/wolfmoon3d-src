// WL_MAP.CPP - Automap (Modes 1: HUD Radar, 2: Red Overlay, 3: Full View + Pins/Notes + Sidecar Save)

#include "WL_DEF.H"
#pragma hdrstop

#define AM_SC_MINUS     0x0c
#define AM_SC_EQUALS    0x0d
#define AM_SC_LBRACKET  0x1a
#define AM_SC_RBRACKET  0x1b
#define AM_SC_COMMA     0x33
#define AM_SC_PERIOD    0x34
#define AM_SC_KPMINUS   0x4a
#define AM_SC_KPPLUS    0x4e

#define AM_ZOOM_MIN     16L
#define AM_ZOOM_MAX     768L
#define AM_ZOOM2_MIN    64L
#define AM_ZOOM2_MAX    512L

#define AM_BTN_COUNT    10
#define AM_PIN_COLORS   8
#define MAX_MAP_PINS    64
#define MAX_PIN_NOTE    48
#define AM_MAX_LEVELS   60
#define AM_MASK_BYTES   512

extern unsigned char gamepal[768];

byte explored[MAPSIZE][MAPSIZE];
byte automap_mode = 0; // 0=Off, 1=HUD Radar, 2=Red Overlay, 3=Full View

typedef struct
{
        byte    active;
        byte    level;
        byte    color_idx;
        long    wx256;
        long    wy256;
        char    note[MAX_PIN_NOTE];
} map_pin_t;

typedef struct
{
        int x, y, w, h;
} am_rect_t;

// Full-view (Mode 3) & Overlay (Mode 2) camera state
static long am_cx256 = (32L << 8);
static long am_cy256 = (32L << 8);
static long am_zoom3 = 96L;         // Full-view zoom (16 = 1 px/tile)
static int  am_angle = 90;          // 90 = North UP
static long am_zoom2 = 192L;        // Red overlay zoom (192 = 12 px/tile)

static boolean am_auto_fit = true;
static boolean am_manual_pan = false;
static long am_fit_last_px = -1L;
static long am_fit_last_py = -1L;

static int  am_cur_x = 160;
static int  am_cur_y = 80;
static int  am_cur_fx = 0;
static int  am_cur_fy = 0;
static int  am_prev_cur_x = 160;
static int  am_prev_cur_y = 80;
static int  am_active_btn = -1;
static boolean am_dragging = false;
static boolean am_prev_lbtn = false;

static boolean am_recess_ready = false;
static byte col_m1_recess = 151;
static byte am_cur_plane = 0xff;

// Multi-level bitmask cache & Google-Maps style pins
static byte am_level_mask[AM_MAX_LEVELS][AM_MASK_BYTES];
static byte am_secret_mask[AM_MAX_LEVELS][AM_MASK_BYTES];
static byte am_secret_disc[MAPSIZE][MAPSIZE];
static int  am_active_level = -1;
static map_pin_t map_pins[MAX_MAP_PINS];
static boolean am_pin_tool = false;
static int  am_pin_color = 0;
static int  am_edit_pin = -1;
static char am_edit_buf[MAX_PIN_NOTE];
static int  am_edit_len = 0;

// Palette colors
static boolean am_pal_ready = false;
static byte col_m1_border, col_m1_bg, col_m1_floor, col_m1_wall, col_m1_door, col_m1_player;
static byte col_m3_bg, col_m3_floor, col_m3_wall, col_m3_special, col_m3_player, col_m3_tele;
static byte col_door_norm, col_door_gold, col_door_silv, col_door_other, col_door_other2, col_door_elev, col_secret_disc;
static byte col_ui_bg, col_ui_hover, col_ui_active, col_ui_hi, col_ui_text, col_cur_dark, col_cur_light;
static byte col_m2_wall, col_m2_door, col_m2_player;
static byte col_pin_pal[AM_PIN_COLORS];

// Compact 5x7 ASCII font (characters 32..95, lowercase a-z mapped to A-Z or drawn directly; let's include 32..126!)
// Each glyph is 5 columns (LSB = top row, bit 6 = bottom row)
static const byte am_font5x7[95][5] = {
        {0x00,0x00,0x00,0x00,0x00}, // ' ' 32
        {0x00,0x00,0x5f,0x00,0x00}, // '!' 33
        {0x00,0x07,0x00,0x07,0x00}, // '"' 34
        {0x14,0x7f,0x14,0x7f,0x14}, // '#' 35
        {0x24,0x2a,0x7f,0x2a,0x12}, // '$' 36
        {0x23,0x13,0x08,0x64,0x62}, // '%' 37
        {0x36,0x49,0x55,0x22,0x50}, // '&' 38
        {0x00,0x05,0x03,0x00,0x00}, // ''' 39
        {0x00,0x1c,0x22,0x41,0x00}, // '(' 40
        {0x00,0x41,0x22,0x1c,0x00}, // ')' 41
        {0x14,0x08,0x3e,0x08,0x14}, // '*' 42
        {0x08,0x08,0x3e,0x08,0x08}, // '+' 43
        {0x00,0x50,0x30,0x00,0x00}, // ',' 44
        {0x08,0x08,0x08,0x08,0x08}, // '-' 45
        {0x00,0x60,0x60,0x00,0x00}, // '.' 46
        {0x20,0x10,0x08,0x04,0x02}, // '/' 47
        {0x3e,0x51,0x49,0x45,0x3e}, // '0' 48
        {0x00,0x42,0x7f,0x40,0x00}, // '1' 49
        {0x42,0x61,0x51,0x49,0x46}, // '2' 50
        {0x21,0x41,0x45,0x4b,0x31}, // '3' 51
        {0x18,0x14,0x12,0x7f,0x10}, // '4' 52
        {0x27,0x45,0x45,0x45,0x39}, // '5' 53
        {0x3c,0x4a,0x49,0x49,0x30}, // '6' 54
        {0x01,0x71,0x09,0x05,0x03}, // '7' 55
        {0x36,0x49,0x49,0x49,0x36}, // '8' 56
        {0x06,0x49,0x49,0x29,0x1e}, // '9' 57
        {0x00,0x36,0x36,0x00,0x00}, // ':' 58
        {0x00,0x56,0x36,0x00,0x00}, // ';' 59
        {0x08,0x14,0x22,0x41,0x00}, // '<' 60
        {0x14,0x14,0x14,0x14,0x14}, // '=' 61
        {0x00,0x41,0x22,0x14,0x08}, // '>' 62
        {0x02,0x01,0x51,0x09,0x06}, // '?' 63
        {0x32,0x49,0x79,0x41,0x3e}, // '@' 64
        {0x7e,0x11,0x11,0x11,0x7e}, // 'A' 65
        {0x7f,0x49,0x49,0x49,0x36}, // 'B' 66
        {0x3e,0x41,0x41,0x41,0x22}, // 'C' 67
        {0x7f,0x41,0x41,0x22,0x1c}, // 'D' 68
        {0x7f,0x49,0x49,0x49,0x41}, // 'E' 69
        {0x7f,0x09,0x09,0x09,0x01}, // 'F' 70
        {0x3e,0x41,0x49,0x49,0x7a}, // 'G' 71
        {0x7f,0x08,0x08,0x08,0x7f}, // 'H' 72
        {0x00,0x41,0x7f,0x41,0x00}, // 'I' 73
        {0x20,0x40,0x41,0x3f,0x01}, // 'J' 74
        {0x7f,0x08,0x14,0x22,0x41}, // 'K' 75
        {0x7f,0x40,0x40,0x40,0x40}, // 'L' 76
        {0x7f,0x02,0x0c,0x02,0x7f}, // 'M' 77
        {0x7f,0x04,0x08,0x10,0x7f}, // 'N' 78
        {0x3e,0x41,0x41,0x41,0x3e}, // 'O' 79
        {0x7f,0x09,0x09,0x09,0x06}, // 'P' 80
        {0x3e,0x41,0x51,0x21,0x5e}, // 'Q' 81
        {0x7f,0x09,0x19,0x29,0x46}, // 'R' 82
        {0x46,0x49,0x49,0x49,0x31}, // 'S' 83
        {0x01,0x01,0x7f,0x01,0x01}, // 'T' 84
        {0x3f,0x40,0x40,0x40,0x3f}, // 'U' 85
        {0x1f,0x20,0x40,0x20,0x1f}, // 'V' 86
        {0x3f,0x40,0x38,0x40,0x3f}, // 'W' 87
        {0x63,0x14,0x08,0x14,0x63}, // 'X' 88
        {0x07,0x08,0x70,0x08,0x07}, // 'Y' 89
        {0x61,0x51,0x49,0x45,0x43}, // 'Z' 90
        {0x00,0x7f,0x41,0x41,0x00}, // '[' 91
        {0x02,0x04,0x08,0x10,0x20}, // '\' 92
        {0x00,0x41,0x41,0x7f,0x00}, // ']' 93
        {0x04,0x02,0x01,0x02,0x04}, // '^' 94
        {0x40,0x40,0x40,0x40,0x40}, // '_' 95
        {0x00,0x01,0x02,0x04,0x00}, // '`' 96
        {0x20,0x54,0x54,0x54,0x78}, // 'a' 97
        {0x7f,0x48,0x44,0x44,0x38}, // 'b' 98
        {0x38,0x44,0x44,0x44,0x20}, // 'c' 99
        {0x38,0x44,0x44,0x48,0x7f}, // 'd' 100
        {0x38,0x54,0x54,0x54,0x18}, // 'e' 101
        {0x08,0x7e,0x09,0x01,0x02}, // 'f' 102
        {0x0c,0x52,0x52,0x52,0x3e}, // 'g' 103
        {0x7f,0x08,0x04,0x04,0x78}, // 'h' 104
        {0x00,0x44,0x7d,0x40,0x00}, // 'i' 105
        {0x20,0x40,0x44,0x3d,0x00}, // 'j' 106
        {0x7f,0x10,0x28,0x44,0x00}, // 'k' 107
        {0x00,0x41,0x7f,0x40,0x00}, // 'l' 108
        {0x7c,0x04,0x18,0x04,0x78}, // 'm' 109
        {0x7c,0x08,0x04,0x04,0x78}, // 'n' 110
        {0x38,0x44,0x44,0x44,0x38}, // 'o' 111
        {0x7c,0x14,0x14,0x14,0x08}, // 'p' 112
        {0x08,0x14,0x14,0x18,0x7c}, // 'q' 113
        {0x7c,0x08,0x04,0x04,0x08}, // 'r' 114
        {0x48,0x54,0x54,0x54,0x20}, // 's' 115
        {0x04,0x3f,0x44,0x40,0x20}, // 't' 116
        {0x3c,0x40,0x40,0x20,0x7c}, // 'u' 117
        {0x1c,0x20,0x40,0x20,0x1c}, // 'v' 118
        {0x3c,0x40,0x30,0x40,0x3c}, // 'w' 119
        {0x44,0x28,0x10,0x28,0x44}, // 'x' 120
        {0x0c,0x50,0x50,0x50,0x3c}, // 'y' 121
        {0x44,0x64,0x54,0x4c,0x44}, // 'z' 122
        {0x00,0x08,0x36,0x41,0x00}, // '{' 123
        {0x00,0x00,0x7f,0x00,0x00}, // '|' 124
        {0x00,0x41,0x36,0x08,0x00}, // '}' 125
        {0x10,0x08,0x08,0x10,0x08}  // '~' 126
};

static int AM_CurLevelId(void)
{
        int lvl = (int)gamestate.episode * 10 + (int)gamestate.mapon;
        if (lvl < 0) lvl = 0;
        if (lvl >= AM_MAX_LEVELS) lvl = AM_MAX_LEVELS - 1;
        return lvl;
}

static void AM_PackPlaneToMask(const byte grid[MAPSIZE][MAPSIZE], byte *mask)
{
        int x, y;
        memset(mask, 0, AM_MASK_BYTES);
        for (y = 0; y < MAPSIZE; y++)
        {
                for (x = 0; x < MAPSIZE; x++)
                {
                        if (grid[x][y])
                        {
                                int bit_idx = (y << 6) | x;
                                mask[bit_idx >> 3] |= (byte)(1 << (bit_idx & 7));
                        }
                }
        }
}

static void AM_UnpackMaskToPlane(const byte *mask, byte grid[MAPSIZE][MAPSIZE])
{
        int x, y;
        memset(grid, 0, MAPSIZE * MAPSIZE);
        for (y = 0; y < MAPSIZE; y++)
        {
                for (x = 0; x < MAPSIZE; x++)
                {
                        int bit_idx = (y << 6) | x;
                        if (mask[bit_idx >> 3] & (1 << (bit_idx & 7)))
                                grid[x][y] = 1;
                }
        }
}

static void AM_PackExploredToLevel(int lvl)
{
        if (lvl < 0 || lvl >= AM_MAX_LEVELS)
                return;
        AM_PackPlaneToMask(explored, am_level_mask[lvl]);
        AM_PackPlaneToMask(am_secret_disc, am_secret_mask[lvl]);
}

static void AM_UnpackLevelToExplored(int lvl)
{
        memset(explored, 0, sizeof(explored));
        memset(am_secret_disc, 0, sizeof(am_secret_disc));
        if (lvl < 0 || lvl >= AM_MAX_LEVELS)
                return;
        AM_UnpackMaskToPlane(am_level_mask[lvl], explored);
        AM_UnpackMaskToPlane(am_secret_mask[lvl], am_secret_disc);
}

static int AM_CompressRLE(const byte *src, int src_len, byte *dst)
{
        int i = 0, out = 0;
        while (i < src_len)
        {
                int run = 1;
                while (i + run < src_len && run < 128 && src[i + run] == src[i])
                        run++;
                if (run >= 3)
                {
                        dst[out++] = (byte)(0x80 | (run - 1));
                        dst[out++] = src[i];
                        i += run;
                }
                else
                {
                        int lit_start = i;
                        int lit_len = 0;
                        while (i < src_len && lit_len < 128)
                        {
                                int same = 1;
                                while (i + same < src_len && same < 3 && src[i + same] == src[i])
                                        same++;
                                if (same >= 3)
                                        break;
                                i++;
                                lit_len++;
                        }
                        dst[out++] = (byte)(lit_len - 1);
                        memcpy(dst + out, src + lit_start, lit_len);
                        out += lit_len;
                }
        }
        return out;
}

static void AM_DecompressRLE(const byte *src, int comp_len, byte *dst, int dst_len)
{
        int si = 0, di = 0;
        memset(dst, 0, dst_len);
        while (si < comp_len && di < dst_len)
        {
                byte ctrl = src[si++];
                if (ctrl & 0x80)
                {
                        int cnt = (ctrl & 0x7f) + 1;
                        byte val = (si < comp_len) ? src[si++] : 0;
                        while (cnt-- > 0 && di < dst_len)
                                dst[di++] = val;
                }
                else
                {
                        int cnt = (ctrl & 0x7f) + 1;
                        while (cnt-- > 0 && si < comp_len && di < dst_len)
                                dst[di++] = src[si++];
                }
        }
}

static byte AM_FindColor(int r, int g, int b, int min_luma)
{
        int i, dr, dg, db, dist, luma;
        int best_dist = 0x7fffffff;
        byte best = 0;

        for (i = 0; i < 256; i++)
        {
                int pr = (int)gamepal[i * 3];
                int pg = (int)gamepal[i * 3 + 1];
                int pb = (int)gamepal[i * 3 + 2];
                luma = pr + pg + pb;
                if (luma < min_luma)
                        continue;
                dr = r - pr;
                dg = g - pg;
                db = b - pb;
                dist = dr * dr + dg * dg + db * db;
                if (dist < best_dist)
                {
                        best_dist = dist;
                        best = (byte)i;
                }
        }
        return best;
}

static void AM_EnsureColors(void)
{
        if (am_pal_ready)
                return;

        col_m1_border  = AM_FindColor(22, 28, 32, 12);
        col_m1_bg      = AM_FindColor(2, 6, 8, 0);
        col_m1_floor   = AM_FindColor(6, 17, 15, 10);
        col_m1_wall    = AM_FindColor(14, 50, 28, 24);
        col_m1_door    = AM_FindColor(60, 48, 12, 24);
        col_m1_player  = AM_FindColor(63, 63, 52, 60);

        col_m2_wall    = AM_FindColor(60, 4, 4, 24);
        col_m2_door    = AM_FindColor(63, 24, 10, 30);
        col_m2_player  = AM_FindColor(63, 46, 46, 60);

        // Non-black neutral background for Doom-style Mode 3
        col_m3_bg      = AM_FindColor(14, 15, 17, 24);
        col_m3_floor   = AM_FindColor(22, 23, 25, 36);
        col_m3_wall    = AM_FindColor(56, 52, 44, 60);
        col_m3_special = AM_FindColor(38, 34, 26, 40);
        col_m3_player  = AM_FindColor(14, 60, 18, 40);
        col_m3_tele    = AM_FindColor(54, 18, 54, 40);

        col_door_norm  = col_m1_door;                      // Yellow: unlocked doors
        col_door_gold  = AM_FindColor(62, 16, 62, 40);     // Bright violet: Key 1
        col_door_silv  = AM_FindColor(34, 4, 52, 24);      // Deep purple: Key 2
        col_door_other = AM_FindColor(52, 30, 62, 42);     // Light lilac: Key 3
        col_door_other2= AM_FindColor(24, 0, 40, 16);      // Dark indigo-purple: Key 4
        col_door_elev  = col_m1_door;                      // Yellow: elevator (no key)
        col_cur_dark   = AM_FindColor(0, 0, 0, 0);
        col_secret_disc= col_cur_dark;                     // Black: discovered secret passages

        col_ui_bg      = AM_FindColor(8, 9, 11, 8);
        col_ui_hover   = AM_FindColor(26, 30, 36, 30);
        col_ui_active  = AM_FindColor(40, 38, 18, 30);
        col_ui_hi      = AM_FindColor(46, 48, 52, 50);
        col_ui_text    = AM_FindColor(60, 60, 58, 70);
        col_cur_light  = AM_FindColor(63, 63, 63, 90);

        // 8 distinct pin colors
        col_pin_pal[0] = AM_FindColor(60, 8, 8, 30);   // Red
        col_pin_pal[1] = AM_FindColor(12, 24, 62, 30);  // Blue
        col_pin_pal[2] = AM_FindColor(12, 56, 18, 30);  // Green
        col_pin_pal[3] = AM_FindColor(62, 54, 10, 50);  // Yellow
        col_pin_pal[4] = AM_FindColor(12, 56, 62, 40);  // Cyan
        col_pin_pal[5] = AM_FindColor(56, 16, 58, 40);  // Magenta
        col_pin_pal[6] = AM_FindColor(62, 32, 8, 40);   // Orange
        col_pin_pal[7] = AM_FindColor(62, 62, 62, 80);  // White

        am_pal_ready = true;
}

static void AM_PlotFast(int x, int y, byte color)
{
        byte p = (byte)(x & 3);
        if (p != am_cur_plane)
        {
                VGAMAPMASK((byte)(1 << p));
                am_cur_plane = p;
        }
        vbuf[y * 80 + (x >> 2)] = color;
}

static void AM_ResetPlaneCache(void)
{
        if (am_cur_plane != 0xff)
        {
                VGAMAPMASK(15);
                am_cur_plane = 0xff;
        }
}

static void AM_DrawChar5x7(int x, int y, char ch, byte color, int maxw, int maxh)
{
        int col, row;
        const byte *glyph;
        if (ch < 32 || ch > 126)
                ch = '?';
        glyph = am_font5x7[ch - 32];
        for (col = 0; col < 5; col++)
        {
                int px = x + col;
                byte bits;
                if ((unsigned)px >= (unsigned)maxw)
                        continue;
                bits = glyph[col];
                for (row = 0; row < 7; row++)
                {
                        int py = y + row;
                        if ((bits & (1 << row)) && (unsigned)py < (unsigned)maxh)
                                AM_PlotFast(px, py, color);
                }
        }
}

static void AM_DrawText5x7(int x, int y, const char *s, byte color, int maxw, int maxh)
{
        int cx = x;
        while (*s)
        {
                if (cx >= maxw)
                        break;
                if (cx + 5 > 0)
                        AM_DrawChar5x7(cx, y, *s, color, maxw, maxh);
                cx += 6;
                s++;
        }
}

static boolean AM_SolidAtPoint(int tx, int ty, long rx64, long ry64)
{
        byte sp;
        byte tile;

        if (tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
                return false;
        tile = tilemap[tx][ty];
        if (tile == 0 || (tile & 0x80))
                return false;

        sp = tileheight[tx][ty].special;
        if (sp == CELL_DIAG45)
        {
                byte df = tilefillet[tx][ty];
                if (df == FILLET_NW)      return (rx64 + ry64 <= 63L);
                if (df == FILLET_NE)      return ((63L - rx64) + ry64 <= 63L);
                if (df == FILLET_SW)      return (rx64 + (63L - ry64) <= 63L);
                if (df == FILLET_SE)      return ((63L - rx64) + (63L - ry64) <= 63L);
        }
        else if (sp == CELL_PILLAR || sp == CELL_OPEN_PILLAR)
        {
                long dx = rx64 - 32L;
                long dy = ry64 - 32L;
                return (dx * dx + dy * dy <= 18L * 18L);
        }
        return true;
}

static boolean AM_IsOpenOrDoor(int tx, int ty)
{
        byte tile;
        if (tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
                return false;
        tile = tilemap[tx][ty];
        if (tile == 0 || (tile & 0x80))
                return true;
        if (tileheight[tx][ty].special == CELL_DIAG45 ||
            tileheight[tx][ty].special == CELL_PILLAR ||
            tileheight[tx][ty].special == CELL_OPEN_PILLAR)
                return true;
        return false;
}

static int AM_DoorColor(int doornum, boolean mode2_ov)
{
        byte lock;
        (void)mode2_ov;
        if (doornum < 0 || doornum >= MAXDOORS)
                return col_door_norm;
        lock = doorobjlist[doornum].lock;
        if (lock == dr_lock1) return col_door_gold;
        if (lock == dr_lock2) return col_door_silv;
        if (lock == dr_lock3) return col_door_other;
        if (lock == dr_lock4) return col_door_other2;
        if (lock == dr_elevator) return col_door_elev;
        return col_door_norm;
}

static void AM_BarClipped(int x, int y, int w, int h, int color, int maxw, int maxh)
{
        int x2 = x + w;
        int y2 = y + h;
        if (x < 0) x = 0;
        if (y < 0) y = 0;
        if (x2 > maxw) x2 = maxw;
        if (y2 > maxh) y2 = maxh;
        if (x2 > x && y2 > y)
        {
                AM_ResetPlaneCache();
                VL_Bar(x, y, x2 - x, y2 - y, color);
        }
}

static void AM_LineClipped(int x0, int y0, int x1, int y1, int color, int maxw, int maxh)
{
        int dx, dy, sx, sy, err, step;
        int code0, code1, code_out, clip_iter;
        int xmin = 0, ymin = 0, xmax = maxw - 1, ymax = maxh - 1;
        long nx, ny;

        if (xmax < 0 || ymax < 0)
                return;

        for (clip_iter = 0; clip_iter < 8; clip_iter++)
        {
                code0 = (x0 < xmin ? 1 : (x0 > xmax ? 2 : 0)) | (y0 < ymin ? 4 : (y0 > ymax ? 8 : 0));
                code1 = (x1 < xmin ? 1 : (x1 > xmax ? 2 : 0)) | (y1 < ymin ? 4 : (y1 > ymax ? 8 : 0));
                if (!(code0 | code1))
                        break;
                if (code0 & code1)
                        return;

                code_out = code0 ? code0 : code1;
                dx = x1 - x0;
                dy = y1 - y0;
                if (code_out & 8)
                {
                        nx = x0 + (dy ? ((long)dx * (long)(ymax - y0)) / (long)dy : 0L);
                        ny = ymax;
                }
                else if (code_out & 4)
                {
                        nx = x0 + (dy ? ((long)dx * (long)(ymin - y0)) / (long)dy : 0L);
                        ny = ymin;
                }
                else if (code_out & 2)
                {
                        ny = y0 + (dx ? ((long)dy * (long)(xmax - x0)) / (long)dx : 0L);
                        nx = xmax;
                }
                else
                {
                        ny = y0 + (dx ? ((long)dy * (long)(xmin - x0)) / (long)dx : 0L);
                        nx = xmin;
                }

                if (code_out == code0)
                {
                        x0 = (int)nx;
                        y0 = (int)ny;
                }
                else
                {
                        x1 = (int)nx;
                        y1 = (int)ny;
                }
        }

        if ((unsigned)x0 >= (unsigned)maxw || (unsigned)y0 >= (unsigned)maxh ||
            (unsigned)x1 >= (unsigned)maxw || (unsigned)y1 >= (unsigned)maxh)
                return;

        dx = (x1 >= x0) ? (x1 - x0) : (x0 - x1);
        sx = (x0 < x1) ? 1 : -1;
        dy = (y1 >= y0) ? (y1 - y0) : (y0 - y1);
        sy = (y0 < y1) ? 1 : -1;

        if (dx >= dy)
        {
                err = dx >> 1;
                for (step = 0; step <= dx; step++)
                {
                        AM_PlotFast(x0, y0, (byte)color);
                        x0 += sx;
                        err -= dy;
                        if (err < 0)
                        {
                                y0 += sy;
                                err += dx;
                        }
                }
        }
        else
        {
                err = dy >> 1;
                for (step = 0; step <= dy; step++)
                {
                        AM_PlotFast(x0, y0, (byte)color);
                        y0 += sy;
                        err -= dx;
                        if (err < 0)
                        {
                                x0 += sx;
                                err += dy;
                        }
                }
        }
}

static void AM_Project(long wx256, long wy256, long cx256, long cy256,
                       long sin12, long cos12, long zoom16,
                       int half_w, int half_h, int *sx, int *sy)
{
        long dx = wx256 - cx256;
        long dy = wy256 - cy256;
        long rx = (dx * sin12 + dy * cos12) >> 12;
        long ry = (dy * sin12 - dx * cos12) >> 12;

        *sx = half_w + (int)((rx * zoom16) >> 12);
        *sy = half_h + (int)((ry * zoom16) >> 12);
}

static void AM_Unproject(int sx, int sy, long cx256, long cy256, int ang, long zoom16,
                         int half_w, int half_h, long *wx256, long *wy256)
{
        long s12, c12, rx, ry, dx, dy;
        while (ang < 0) ang += 360;
        while (ang >= 360) ang -= 360;
        s12 = sintable[ang] >> 4;
        c12 = costable[ang] >> 4;

        if (zoom16 < 16L) zoom16 = 16L;
        rx = ((long)(sx - half_w) << 12) / zoom16;
        ry = ((long)(sy - half_h) << 12) / zoom16;
        dx = (rx * s12 - ry * c12) >> 12;
        dy = (rx * c12 + ry * s12) >> 12;
        *wx256 = cx256 + dx;
        *wy256 = cy256 + dy;
}

static void AM_DrawCircleOctagon(long cx_w, long cy_w, long radius_w,
                                 long cam_x, long cam_y, long sin12, long cos12, long zoom16,
                                 int half_w, int half_h, int col, int vw, int vh)
{
        // Octagon approximation of circle with radius_w (7/10 ~= cos(45))
        long d = (radius_w * 7L) / 10L;
        static const int ox[8] = {1, 0, -1, 0, 1, -1, -1, 1};
        static const int oy[8] = {0, 1, 0, -1, 1, 1, -1, -1};
        int px[8], py[8];
        // Ordered around perimeter: E, SE, S, SW, W, NW, N, NE
        static const int order[8] = {0, 4, 1, 5, 2, 6, 3, 7};
        int i;

        for (i = 0; i < 8; i++)
        {
                int k = order[i];
                long vx = cx_w + ((ox[k] && oy[k]) ? ox[k] * d : ox[k] * radius_w);
                long vy = cy_w + ((ox[k] && oy[k]) ? oy[k] * d : oy[k] * radius_w);
                AM_Project(vx, vy, cam_x, cam_y, sin12, cos12, zoom16, half_w, half_h, &px[i], &py[i]);
        }
        for (i = 0; i < 8; i++)
        {
                int n = (i + 1) & 7;
                AM_LineClipped(px[i], py[i], px[n], py[n], col, vw, vh);
        }
}

static void AM_GetMode3Buttons(am_rect_t *btns, int vw, int vh)
{
        int by = vh - 16;
        int rx = vw - 4;
        if (by < 2) by = 2;

        // Bottom-left bar: +  -  RotL  RotR  FIT  PIN
        btns[0].x = 4;   btns[0].y = by; btns[0].w = 14; btns[0].h = 13; // +
        btns[1].x = 20;  btns[1].y = by; btns[1].w = 14; btns[1].h = 13; // -
        btns[2].x = 37;  btns[2].y = by; btns[2].w = 14; btns[2].h = 13; // Rot CCW
        btns[3].x = 53;  btns[3].y = by; btns[3].w = 14; btns[3].h = 13; // Rot CW
        btns[4].x = 70;  btns[4].y = by; btns[4].w = 20; btns[4].h = 13; // FIT
        btns[5].x = 93;  btns[5].y = by; btns[5].w = 21; btns[5].h = 13; // PIN toggle

        // Bottom-right pan bar: <  ^  v  >
        btns[6].x = rx - 66; btns[6].y = by; btns[6].w = 15; btns[6].h = 13; // Pan L
        btns[7].x = rx - 49; btns[7].y = by; btns[7].w = 15; btns[7].h = 13; // Pan U
        btns[8].x = rx - 32; btns[8].y = by; btns[8].w = 15; btns[8].h = 13; // Pan D
        btns[9].x = rx - 15; btns[9].y = by; btns[9].w = 15; btns[9].h = 13; // Pan R
}

static void AM_GetSwatchRects(am_rect_t *sw, int x0, int y0)
{
        int i;
        for (i = 0; i < AM_PIN_COLORS; i++)
        {
                sw[i].x = x0 + i * 11;
                sw[i].y = y0;
                sw[i].w = 10;
                sw[i].h = 10;
        }
}

static void AM_GetModalRects(int vw, int vh, am_rect_t *box, am_rect_t *sw, am_rect_t *ok_btn, am_rect_t *del_btn)
{
        int bw = (vw >= 236) ? 220 : (vw - 16);
        int bh = 62;
        if (bw < 140) bw = 140;
        box->x = (vw - bw) >> 1;
        box->y = (vh - bh) >> 1;
        box->w = bw;
        box->h = bh;

        AM_GetSwatchRects(sw, box->x + bw - (AM_PIN_COLORS * 11) - 6, box->y + 5);

        ok_btn->x = box->x + 8;
        ok_btn->y = box->y + bh - 17;
        ok_btn->w = 28;
        ok_btn->h = 12;

        del_btn->x = box->x + bw - 36;
        del_btn->y = box->y + bh - 17;
        del_btn->w = 28;
        del_btn->h = 12;
}

static int AM_HitRect(const am_rect_t *rects, int count, int mx, int my)
{
        int i;
        for (i = 0; i < count; i++)
        {
                if (mx >= rects[i].x && mx < rects[i].x + rects[i].w &&
                    my >= rects[i].y && my < rects[i].y + rects[i].h)
                        return i;
        }
        return -1;
}

static int AM_HitPin(int mx, int my, int vw, int vh)
{
        int i;
        int cur_lvl = AM_CurLevelId();
        int half_w = vw >> 1;
        int half_h = (vh - 14) >> 1;
        int ang = am_angle;
        long sin12, cos12;

        while (ang < 0) ang += 360;
        while (ang >= 360) ang -= 360;
        sin12 = sintable[ang] >> 4;
        cos12 = costable[ang] >> 4;

        for (i = 0; i < MAX_MAP_PINS; i++)
        {
                int px, py;
                if (!map_pins[i].active || map_pins[i].level != (byte)cur_lvl)
                        continue;
                AM_Project(map_pins[i].wx256, map_pins[i].wy256, am_cx256, am_cy256,
                           sin12, cos12, am_zoom3, half_w, half_h, &px, &py);
                if (mx >= px - 5 && mx <= px + 5 && my >= py - 11 && my <= py + 2)
                        return i;
        }
        return -1;
}

static void AM_ApplyPan(int sdx, int sdy)
{
        int ang = am_angle;
        long s12, c12;
        long rx256, ry256;
        long wx_step, wy_step;

        while (ang < 0) ang += 360;
        while (ang >= 360) ang -= 360;
        s12 = sintable[ang] >> 4;
        c12 = costable[ang] >> 4;

        if (am_zoom3 < 16L) am_zoom3 = 16L;
        rx256 = ((long)sdx * 4096L) / am_zoom3;
        ry256 = ((long)sdy * 4096L) / am_zoom3;
        wx_step = (rx256 * s12 - ry256 * c12) >> 12;
        wy_step = (rx256 * c12 + ry256 * s12) >> 12;

        am_cx256 += wx_step;
        am_cy256 += wy_step;

        if (am_cx256 < 0L) am_cx256 = 0L;
        if (am_cy256 < 0L) am_cy256 = 0L;
        if (am_cx256 > ((long)mapwidth << 8)) am_cx256 = ((long)mapwidth << 8);
        if (am_cy256 > ((long)mapheight << 8)) am_cy256 = ((long)mapheight << 8);
}

static void AM_DrawVectorWorld(long cx256, long cy256, int ang, long zoom16,
                               int vw, int vh, boolean mode2_ov)
{
        int x, y;
        int half_w = vw >> 1;
        int half_h = mode2_ov ? (vh >> 1) : ((vh - 14) >> 1);
        long sin12, cos12;
        int wall_col = mode2_ov ? col_m2_wall : col_m3_wall;
        int spec_col = mode2_ov ? col_m2_wall : col_m3_special;
        int sx0, sy0, sx1, sy1;
        int sx2, sy2, sx3, sy3;

        while (ang < 0) ang += 360;
        while (ang >= 360) ang -= 360;
        sin12 = sintable[ang] >> 4;
        cos12 = costable[ang] >> 4;

        // Mode 3 floor fill when axis-aligned (North UP), culled cleanly to visible tile range
        if (!mode2_ov && ang == 90)
        {
                int min_tx, max_tx, min_ty, max_ty;
                long w_left, w_top, w_right, w_bot;
                AM_Unproject(0, 0, cx256, cy256, ang, zoom16, half_w, half_h, &w_left, &w_top);
                AM_Unproject(vw - 1, vh - 1, cx256, cy256, ang, zoom16, half_w, half_h, &w_right, &w_bot);
                min_tx = (int)(w_left >> 8) - 1;
                max_tx = (int)(w_right >> 8) + 1;
                min_ty = (int)(w_top >> 8) - 1;
                max_ty = (int)(w_bot >> 8) + 1;
                if (min_tx < 0) min_tx = 0;
                if (min_ty < 0) min_ty = 0;
                if (max_tx >= mapwidth) max_tx = mapwidth - 1;
                if (max_ty >= mapheight) max_ty = mapheight - 1;

                for (x = min_tx; x <= max_tx; x++)
                {
                        for (y = min_ty; y <= max_ty; y++)
                        {
                                byte tile = tilemap[x][y];
                                boolean is_sec = (am_secret_disc[x][y] != 0);
                                if (!explored[x][y])
                                        continue;
                                if ((tile & 0x80) && tileheight[x][y].special == CELL_DOOR_PIVOT)
                                {
                                        int pd = tile & 0x7f;
                                        if (pd < MAXDOORS && (doorposition[pd] > 0 || doorobjlist[pd].action != dr_closed))
                                                is_sec = true;
                                        if (!is_sec)
                                                continue;
                                }
                                if (tile != 0 && !(tile & 0x80) && tileheight[x][y].special != CELL_DIAG45 && !is_sec)
                                        continue;

                                if (tile & 0x80)
                                {
                                        int dnum_f = tile & 0x7f;
                                        if (dnum_f < MAXDOORS && doorobjlist[dnum_f].action == dr_closed && doorposition[dnum_f] == 0)
                                        {
                                                long ox_f = (long)x << 8;
                                                long oy_f = (long)y << 8;
                                                if (doorobjlist[dnum_f].vertical)
                                                {
                                                        if (x > 0 && explored[x - 1][y] && AM_IsOpenOrDoor(x - 1, y))
                                                        {
                                                                AM_Project(ox_f, oy_f, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                                                AM_Project(ox_f + 128L, oy_f + 256L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                                                if (sx1 <= sx0) sx1 = sx0 + 1;
                                                                if (sy1 <= sy0) sy1 = sy0 + 1;
                                                                AM_BarClipped(sx0, sy0, sx1 - sx0, sy1 - sy0, col_m3_floor, vw, vh);
                                                        }
                                                        if (x + 1 < mapwidth && explored[x + 1][y] && AM_IsOpenOrDoor(x + 1, y))
                                                        {
                                                                AM_Project(ox_f + 128L, oy_f, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                                                AM_Project(ox_f + 256L, oy_f + 256L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                                                if (sx1 <= sx0) sx1 = sx0 + 1;
                                                                if (sy1 <= sy0) sy1 = sy0 + 1;
                                                                AM_BarClipped(sx0, sy0, sx1 - sx0, sy1 - sy0, col_m3_floor, vw, vh);
                                                        }
                                                }
                                                else
                                                {
                                                        if (y > 0 && explored[x][y - 1] && AM_IsOpenOrDoor(x, y - 1))
                                                        {
                                                                AM_Project(ox_f, oy_f, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                                                AM_Project(ox_f + 256L, oy_f + 128L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                                                if (sx1 <= sx0) sx1 = sx0 + 1;
                                                                if (sy1 <= sy0) sy1 = sy0 + 1;
                                                                AM_BarClipped(sx0, sy0, sx1 - sx0, sy1 - sy0, col_m3_floor, vw, vh);
                                                        }
                                                        if (y + 1 < mapheight && explored[x][y + 1] && AM_IsOpenOrDoor(x, y + 1))
                                                        {
                                                                AM_Project(ox_f, oy_f + 128L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                                                AM_Project(ox_f + 256L, oy_f + 256L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                                                if (sx1 <= sx0) sx1 = sx0 + 1;
                                                                if (sy1 <= sy0) sy1 = sy0 + 1;
                                                                AM_BarClipped(sx0, sy0, sx1 - sx0, sy1 - sy0, col_m3_floor, vw, vh);
                                                        }
                                                }
                                                continue;
                                        }
                                }

                                AM_Project((long)x << 8, (long)y << 8, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                AM_Project((long)(x + 1) << 8, (long)(y + 1) << 8, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                if (sx1 <= sx0) sx1 = sx0 + 1;
                                if (sy1 <= sy0) sy1 = sy0 + 1;
                                AM_BarClipped(sx0, sy0, sx1 - sx0, sy1 - sy0,
                                              is_sec ? col_secret_disc
                                                     : ((tileheight[x][y].special == CELL_TELEPORT) ? col_m3_tele : col_m3_floor),
                                              vw, vh);
                        }
                }
        }

        // Wall, Diagonal45, Special 2D shapes, Door vectors
        for (x = 0; x < mapwidth; x++)
        {
                for (y = 0; y < mapheight; y++)
                {
                        byte tile;
                        byte sp;
                        if (!explored[x][y])
                                continue;

                        tile = tilemap[x][y];
                        sp = tileheight[x][y].special;

                        if (tile & 0x80)
                        {
                                int dnum = tile & ~0x80;
                                int dcol;
                                long ox = (long)x << 8;
                                long oy = (long)y << 8;
                                if (sp == CELL_DOOR_PIVOT)
                                {
                                        if (dnum >= 0 && dnum < MAXDOORS &&
                                            (doorposition[dnum] > 0 || doorobjlist[dnum].action != dr_closed))
                                                am_secret_disc[x][y] = 1;
                                        if (am_secret_disc[x][y])
                                        {
                                                if (mode2_ov || ang != 90)
                                                {
                                                        AM_Project(ox + 32L, oy + 32L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                                        AM_Project(ox + 224L, oy + 224L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                                        AM_LineClipped(sx0, sy0, sx1, sy1, col_secret_disc, vw, vh);
                                                }
                                                continue;
                                        }
                                        // Undiscovered pivot secret: draw like normal wall edges
                                        if (y > 0 && explored[x][y - 1] && AM_IsOpenOrDoor(x, y - 1))
                                        {
                                                AM_Project(ox, oy, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                                AM_Project(ox + 256L, oy, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                                AM_LineClipped(sx0, sy0, sx1, sy1, wall_col, vw, vh);
                                        }
                                        if (y + 1 < mapheight && explored[x][y + 1] && AM_IsOpenOrDoor(x, y + 1))
                                        {
                                                AM_Project(ox, oy + 256L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                                AM_Project(ox + 256L, oy + 256L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                                AM_LineClipped(sx0, sy0, sx1, sy1, wall_col, vw, vh);
                                        }
                                        if (x > 0 && explored[x - 1][y] && AM_IsOpenOrDoor(x - 1, y))
                                        {
                                                AM_Project(ox, oy, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                                AM_Project(ox, oy + 256L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                                AM_LineClipped(sx0, sy0, sx1, sy1, wall_col, vw, vh);
                                        }
                                        if (x + 1 < mapwidth && explored[x + 1][y] && AM_IsOpenOrDoor(x + 1, y))
                                        {
                                                AM_Project(ox + 256L, oy, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                                AM_Project(ox + 256L, oy + 256L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                                AM_LineClipped(sx0, sy0, sx1, sy1, wall_col, vw, vh);
                                        }
                                        continue;
                                }
                                dcol = AM_DoorColor(dnum, mode2_ov);
                                if (dnum >= 0 && dnum < MAXDOORS && doorobjlist[dnum].vertical)
                                {
                                        AM_Project(ox + 128L, oy, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                        AM_Project(ox + 128L, oy + 256L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                }
                                else
                                {
                                        AM_Project(ox, oy + 128L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                        AM_Project(ox + 256L, oy + 128L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                }
                                AM_LineClipped(sx0, sy0, sx1, sy1, dcol, vw, vh);
                                continue;
                        }

                        if (!mode2_ov && am_secret_disc[x][y] && ang != 90)
                        {
                                long ox = (long)x << 8;
                                long oy = (long)y << 8;
                                AM_Project(ox + 32L, oy + 32L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                AM_Project(ox + 224L, oy + 224L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                AM_Project(ox + 224L, oy + 32L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx2, &sy2);
                                AM_Project(ox + 32L, oy + 224L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx3, &sy3);
                                AM_LineClipped(sx0, sy0, sx1, sy1, col_secret_disc, vw, vh);
                                AM_LineClipped(sx2, sy2, sx3, sy3, col_secret_disc, vw, vh);
                        }

                        if (!mode2_ov && tile == 0)
                        {
                                long ox = (long)x << 8;
                                long oy = (long)y << 8;
                                if (sp == CELL_TELEPORT)
                                {
                                        AM_Project(ox + 64L, oy + 64L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                        AM_Project(ox + 192L, oy + 192L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                        AM_Project(ox + 192L, oy + 64L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx2, &sy2);
                                        AM_Project(ox + 64L, oy + 192L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx3, &sy3);
                                        AM_LineClipped(sx0, sy0, sx1, sy1, col_m3_tele, vw, vh);
                                        AM_LineClipped(sx2, sy2, sx3, sy3, col_m3_tele, vw, vh);
                                }
                                else if (sp == CELL_OPEN_PILLAR)
                                {
                                        AM_DrawCircleOctagon(ox + 128L, oy + 128L, 76L,
                                                             cx256, cy256, sin12, cos12, zoom16, half_w, half_h,
                                                             spec_col, vw, vh);
                                }
                                else if ((sp == CELL_STAIR1_4 || sp == CELL_STAIR_STEEP32 || sp == CELL_STAIR_8 ||
                                          sp == CELL_STAIR_CURVE || sp == CELL_STAIR_SQ_CURVE) && zoom16 >= 64L)
                                {
                                        byte sdir = (tileheight[x][y].flags & TH_DIR_MASK) >> 1;
                                        int t;
                                        for (t = 1; t <= 3; t++)
                                        {
                                                long u = (long)(t * 64);
                                                if (sdir == 0 || sdir == 2)
                                                {
                                                        AM_Project(ox + 32L, oy + u, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                                        AM_Project(ox + 224L, oy + u, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                                }
                                                else
                                                {
                                                        AM_Project(ox + u, oy + 32L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                                        AM_Project(ox + u, oy + 224L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                                }
                                                AM_LineClipped(sx0, sy0, sx1, sy1, spec_col, vw, vh);
                                        }
                                }
                                else if (sp == CELL_TRAPDOOR && zoom16 >= 64L)
                                {
                                        AM_Project(ox + 48L, oy + 48L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                        AM_Project(ox + 208L, oy + 48L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                        AM_Project(ox + 208L, oy + 208L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx2, &sy2);
                                        AM_Project(ox + 48L, oy + 208L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx3, &sy3);
                                        AM_LineClipped(sx0, sy0, sx1, sy1, spec_col, vw, vh);
                                        AM_LineClipped(sx1, sy1, sx2, sy2, spec_col, vw, vh);
                                        AM_LineClipped(sx2, sy2, sx3, sy3, spec_col, vw, vh);
                                        AM_LineClipped(sx3, sy3, sx0, sy0, spec_col, vw, vh);
                                }
                                continue;
                        }

                        if (tile == 0)
                                continue;

                        if (sp == CELL_DIAG45)
                        {
                                byte df = tilefillet[x][y];
                                long ox = (long)x << 8;
                                long oy = (long)y << 8;
                                if (df == FILLET_NW || df == FILLET_SE)
                                {
                                        AM_Project(ox + 256L, oy, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                        AM_Project(ox, oy + 256L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                        AM_LineClipped(sx0, sy0, sx1, sy1, wall_col, vw, vh);
                                }
                                else
                                {
                                        AM_Project(ox, oy, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                        AM_Project(ox + 256L, oy + 256L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                        AM_LineClipped(sx0, sy0, sx1, sy1, wall_col, vw, vh);
                                }
                                if ((df == FILLET_NW || df == FILLET_NE) && y > 0 && explored[x][y - 1] && AM_IsOpenOrDoor(x, y - 1))
                                {
                                        AM_Project(ox, oy, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                        AM_Project(ox + 256L, oy, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                        AM_LineClipped(sx0, sy0, sx1, sy1, wall_col, vw, vh);
                                }
                                if ((df == FILLET_SW || df == FILLET_SE) && y + 1 < mapheight && explored[x][y + 1] && AM_IsOpenOrDoor(x, y + 1))
                                {
                                        AM_Project(ox, oy + 256L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                        AM_Project(ox + 256L, oy + 256L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                        AM_LineClipped(sx0, sy0, sx1, sy1, wall_col, vw, vh);
                                }
                                if ((df == FILLET_NW || df == FILLET_SW) && x > 0 && explored[x - 1][y] && AM_IsOpenOrDoor(x - 1, y))
                                {
                                        AM_Project(ox, oy, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                        AM_Project(ox, oy + 256L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                        AM_LineClipped(sx0, sy0, sx1, sy1, wall_col, vw, vh);
                                }
                                if ((df == FILLET_NE || df == FILLET_SE) && x + 1 < mapwidth && explored[x + 1][y] && AM_IsOpenOrDoor(x + 1, y))
                                {
                                        AM_Project(ox + 256L, oy, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                        AM_Project(ox + 256L, oy + 256L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                        AM_LineClipped(sx0, sy0, sx1, sy1, wall_col, vw, vh);
                                }
                                continue;
                        }

                        if (sp == CELL_PILLAR || sp == CELL_OPEN_PILLAR)
                        {
                                long ox = (long)x << 8;
                                long oy = (long)y << 8;
                                AM_DrawCircleOctagon(ox + 128L, oy + 128L, 72L,
                                                     cx256, cy256, sin12, cos12, zoom16, half_w, half_h,
                                                     spec_col, vw, vh);
                                continue;
                        }

                        // Standard solid wall (with 2D bevel corner chamfer simplification if special corner)
                        {
                                long ox = (long)x << 8;
                                long oy = (long)y << 8;
                                if (!mode2_ov && (sp == CELL_BEVEL_CURVE || sp == CELL_BEVEL90 || sp == CELL_BEVEL50 ||
                                                  sp == CELL_FILL90 || sp == CELL_FULL90))
                                {
                                        byte bf = tilefillet[x][y];
                                        if (bf & FILLET_NW)
                                        {
                                                AM_Project(ox + 112L, oy, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                                AM_Project(ox, oy + 112L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                                AM_LineClipped(sx0, sy0, sx1, sy1, spec_col, vw, vh);
                                        }
                                        if (bf & FILLET_NE)
                                        {
                                                AM_Project(ox + 144L, oy, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                                AM_Project(ox + 256L, oy + 112L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                                AM_LineClipped(sx0, sy0, sx1, sy1, spec_col, vw, vh);
                                        }
                                        if (bf & FILLET_SW)
                                        {
                                                AM_Project(ox, oy + 144L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                                AM_Project(ox + 112L, oy + 256L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                                AM_LineClipped(sx0, sy0, sx1, sy1, spec_col, vw, vh);
                                        }
                                        if (bf & FILLET_SE)
                                        {
                                                AM_Project(ox + 256L, oy + 144L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                                AM_Project(ox + 144L, oy + 256L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                                AM_LineClipped(sx0, sy0, sx1, sy1, spec_col, vw, vh);
                                        }
                                }

                                if (y > 0 && explored[x][y - 1] && AM_IsOpenOrDoor(x, y - 1))
                                {
                                        long x0e = ox, x1e = ox + 256L;
                                        byte adj = tilemap[x][y - 1];
                                        if (adj & 0x80)
                                        {
                                                int dn = adj & 0x7f;
                                                if (dn < MAXDOORS && doorobjlist[dn].vertical &&
                                                    doorobjlist[dn].action == dr_closed && doorposition[dn] == 0)
                                                {
                                                        boolean eL = (boolean)(x > 0 && explored[x - 1][y - 1]);
                                                        boolean eR = (boolean)(x + 1 < mapwidth && explored[x + 1][y - 1]);
                                                        if (!eL && eR) x0e = ox + 128L;
                                                        else if (eL && !eR) x1e = ox + 128L;
                                                        else if (!eL && !eR) x1e = x0e;
                                                }
                                        }
                                        if (x1e > x0e)
                                        {
                                                AM_Project(x0e, oy, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                                AM_Project(x1e, oy, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                                AM_LineClipped(sx0, sy0, sx1, sy1, wall_col, vw, vh);
                                        }
                                }
                                if (y + 1 < mapheight && explored[x][y + 1] && AM_IsOpenOrDoor(x, y + 1))
                                {
                                        long x0e = ox, x1e = ox + 256L;
                                        byte adj = tilemap[x][y + 1];
                                        if (adj & 0x80)
                                        {
                                                int dn = adj & 0x7f;
                                                if (dn < MAXDOORS && doorobjlist[dn].vertical &&
                                                    doorobjlist[dn].action == dr_closed && doorposition[dn] == 0)
                                                {
                                                        boolean eL = (boolean)(x > 0 && explored[x - 1][y + 1]);
                                                        boolean eR = (boolean)(x + 1 < mapwidth && explored[x + 1][y + 1]);
                                                        if (!eL && eR) x0e = ox + 128L;
                                                        else if (eL && !eR) x1e = ox + 128L;
                                                        else if (!eL && !eR) x1e = x0e;
                                                }
                                        }
                                        if (x1e > x0e)
                                        {
                                                AM_Project(x0e, oy + 256L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                                AM_Project(x1e, oy + 256L, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                                AM_LineClipped(sx0, sy0, sx1, sy1, wall_col, vw, vh);
                                        }
                                }
                                if (x > 0 && explored[x - 1][y] && AM_IsOpenOrDoor(x - 1, y))
                                {
                                        long y0e = oy, y1e = oy + 256L;
                                        byte adj = tilemap[x - 1][y];
                                        if (adj & 0x80)
                                        {
                                                int dn = adj & 0x7f;
                                                if (dn < MAXDOORS && !doorobjlist[dn].vertical &&
                                                    doorobjlist[dn].action == dr_closed && doorposition[dn] == 0)
                                                {
                                                        boolean eT = (boolean)(y > 0 && explored[x - 1][y - 1]);
                                                        boolean eB = (boolean)(y + 1 < mapheight && explored[x - 1][y + 1]);
                                                        if (!eT && eB) y0e = oy + 128L;
                                                        else if (eT && !eB) y1e = oy + 128L;
                                                        else if (!eT && !eB) y1e = y0e;
                                                }
                                        }
                                        if (y1e > y0e)
                                        {
                                                AM_Project(ox, y0e, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                                AM_Project(ox, y1e, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                                AM_LineClipped(sx0, sy0, sx1, sy1, wall_col, vw, vh);
                                        }
                                }
                                if (x + 1 < mapwidth && explored[x + 1][y] && AM_IsOpenOrDoor(x + 1, y))
                                {
                                        long y0e = oy, y1e = oy + 256L;
                                        byte adj = tilemap[x + 1][y];
                                        if (adj & 0x80)
                                        {
                                                int dn = adj & 0x7f;
                                                if (dn < MAXDOORS && !doorobjlist[dn].vertical &&
                                                    doorobjlist[dn].action == dr_closed && doorposition[dn] == 0)
                                                {
                                                        boolean eT = (boolean)(y > 0 && explored[x + 1][y - 1]);
                                                        boolean eB = (boolean)(y + 1 < mapheight && explored[x + 1][y + 1]);
                                                        if (!eT && eB) y0e = oy + 128L;
                                                        else if (eT && !eB) y1e = oy + 128L;
                                                        else if (!eT && !eB) y1e = y0e;
                                                }
                                        }
                                        if (y1e > y0e)
                                        {
                                                AM_Project(ox + 256L, y0e, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                                                AM_Project(ox + 256L, y1e, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                                                AM_LineClipped(sx0, sy0, sx1, sy1, wall_col, vw, vh);
                                        }
                                }
                        }
                }
        }

        // Player arrow
        {
                int pang = player->angle;
                long ps12, pc12;
                long px256 = player->x >> 8;
                long py256 = player->y >> 8;
                long arrow_len = 160L;
                int pcol = mode2_ov ? col_m2_player : col_m3_player;

                while (pang < 0) pang += 360;
                while (pang >= 360) pang -= 360;
                ps12 = sintable[pang] >> 4;
                pc12 = costable[pang] >> 4;

                {
                        long fx = (pc12 * arrow_len) >> 12;
                        long fy = -(ps12 * arrow_len) >> 12;
                        long rx = (ps12 * (arrow_len >> 1)) >> 12;
                        long ry = (pc12 * (arrow_len >> 1)) >> 12;

                        AM_Project(px256 + fx, py256 + fy, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx0, &sy0);
                        AM_Project(px256 - (fx >> 1) - rx, py256 - (fy >> 1) - ry, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx1, &sy1);
                        AM_Project(px256 - (fx >> 1) + rx, py256 - (fy >> 1) + ry, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx2, &sy2);
                        AM_Project(px256, py256, cx256, cy256, sin12, cos12, zoom16, half_w, half_h, &sx3, &sy3);

                        AM_LineClipped(sx0, sy0, sx1, sy1, pcol, vw, vh);
                        AM_LineClipped(sx0, sy0, sx2, sy2, pcol, vw, vh);
                        AM_LineClipped(sx1, sy1, sx3, sy3, pcol, vw, vh);
                        AM_LineClipped(sx2, sy2, sx3, sy3, pcol, vw, vh);
                }
        }
}

static void AM_DrawPins(int vw, int vh)
{
        int i, hover_pin = -1;
        int cur_lvl = AM_CurLevelId();
        int half_w = vw >> 1;
        int half_h = (vh - 14) >> 1;
        int ang = am_angle;
        long sin12, cos12;

        while (ang < 0) ang += 360;
        while (ang >= 360) ang -= 360;
        sin12 = sintable[ang] >> 4;
        cos12 = costable[ang] >> 4;

        for (i = 0; i < MAX_MAP_PINS; i++)
        {
                int px, py;
                byte pcol;
                if (!map_pins[i].active || map_pins[i].level != (byte)cur_lvl)
                        continue;
                AM_Project(map_pins[i].wx256, map_pins[i].wy256, am_cx256, am_cy256,
                           sin12, cos12, am_zoom3, half_w, half_h, &px, &py);
                if (px < -6 || px >= vw + 6 || py < -4 || py >= vh + 12)
                        continue;

                pcol = col_pin_pal[map_pins[i].color_idx & (AM_PIN_COLORS - 1)];

                // Google-Maps teardrop pin pointing to (px, py)
                AM_BarClipped(px - 2, py - 8, 5, 4, pcol, vw, vh);
                AM_LineClipped(px - 1, py - 9, px + 1, py - 9, col_cur_dark, vw, vh);
                AM_LineClipped(px - 3, py - 8, px - 3, py - 5, col_cur_dark, vw, vh);
                AM_LineClipped(px + 3, py - 8, px + 3, py - 5, col_cur_dark, vw, vh);
                AM_LineClipped(px - 2, py - 4, px, py, col_cur_dark, vw, vh);
                AM_LineClipped(px + 2, py - 4, px, py, col_cur_dark, vw, vh);
                AM_LineClipped(px - 1, py - 4, px, py - 1, pcol, vw, vh);
                AM_LineClipped(px + 1, py - 4, px, py - 1, pcol, vw, vh);
                AM_LineClipped(px, py - 4, px, py, pcol, vw, vh);
                if (map_pins[i].note[0] != '\0')
                {
                        if ((unsigned)px < (unsigned)vw && (unsigned)(py - 6) < (unsigned)vh)
                                AM_PlotFast(px, py - 6, col_cur_dark);
                }

                if (MousePresent && am_edit_pin < 0 &&
                    am_cur_x >= px - 5 && am_cur_x <= px + 5 &&
                    am_cur_y >= py - 11 && am_cur_y <= py + 2)
                        hover_pin = i;
        }

        if (hover_pin >= 0)
        {
                int px, py;
                const char *txt = map_pins[hover_pin].note[0] ? map_pins[hover_pin].note : "(nota vuota)";
                int tlen = (int)strlen(txt);
                int tw = tlen * 6 + 6;
                int tx, ty;
                AM_Project(map_pins[hover_pin].wx256, map_pins[hover_pin].wy256, am_cx256, am_cy256,
                           sin12, cos12, am_zoom3, half_w, half_h, &px, &py);
                if (tw > vw - 8) tw = vw - 8;
                tx = px + 6;
                if (tx + tw > vw - 2) tx = px - tw - 4;
                if (tx < 2) tx = 2;
                ty = py - 18;
                if (ty < 18) ty = py + 4;
                if (ty + 11 > vh - 18) ty = vh - 29;
                AM_BarClipped(tx, ty, tw, 11, col_ui_bg, vw, vh);
                AM_LineClipped(tx, ty, tx + tw - 1, ty, col_ui_hi, vw, vh);
                AM_LineClipped(tx, ty + 10, tx + tw - 1, ty + 10, col_ui_hi, vw, vh);
                AM_LineClipped(tx, ty, tx, ty + 10, col_ui_hi, vw, vh);
                AM_LineClipped(tx + tw - 1, ty, tx + tw - 1, ty + 10, col_ui_hi, vw, vh);
                AM_DrawText5x7(tx + 3, ty + 2, txt, col_ui_text, tx + tw - 2, vh);
        }
}

static void AM_DrawButtonIcon(int idx, const am_rect_t *r, int col, int vw, int vh)
{
        int cx = r->x + (r->w >> 1);
        int cy = r->y + (r->h >> 1);

        switch (idx)
        {
                case 0: // '+'
                        AM_LineClipped(cx - 3, cy, cx + 3, cy, col, vw, vh);
                        AM_LineClipped(cx, cy - 3, cx, cy + 3, col, vw, vh);
                        break;
                case 1: // '-'
                        AM_LineClipped(cx - 3, cy, cx + 3, cy, col, vw, vh);
                        break;
                case 2: // Rotate CCW
                        AM_LineClipped(cx - 3, cy - 2, cx + 2, cy - 2, col, vw, vh);
                        AM_LineClipped(cx + 2, cy - 2, cx + 2, cy + 3, col, vw, vh);
                        AM_LineClipped(cx - 3, cy - 2, cx - 1, cy - 4, col, vw, vh);
                        AM_LineClipped(cx - 3, cy - 2, cx - 1, cy, col, vw, vh);
                        break;
                case 3: // Rotate CW
                        AM_LineClipped(cx - 2, cy - 2, cx + 3, cy - 2, col, vw, vh);
                        AM_LineClipped(cx - 2, cy - 2, cx - 2, cy + 3, col, vw, vh);
                        AM_LineClipped(cx + 3, cy - 2, cx + 1, cy - 4, col, vw, vh);
                        AM_LineClipped(cx + 3, cy - 2, cx + 1, cy, col, vw, vh);
                        break;
                case 4: // FIT
                        AM_DrawText5x7(r->x + 2, r->y + 3, "FIT", (byte)col, vw, vh);
                        break;
                case 5: // PIN
                        AM_DrawText5x7(r->x + 2, r->y + 3, "PIN", (byte)col, vw, vh);
                        break;
                case 6: // '<'
                        AM_LineClipped(cx - 3, cy, cx + 2, cy - 3, col, vw, vh);
                        AM_LineClipped(cx - 3, cy, cx + 2, cy + 3, col, vw, vh);
                        AM_LineClipped(cx + 2, cy - 3, cx + 2, cy + 3, col, vw, vh);
                        break;
                case 7: // '^'
                        AM_LineClipped(cx, cy - 3, cx - 3, cy + 2, col, vw, vh);
                        AM_LineClipped(cx, cy - 3, cx + 3, cy + 2, col, vw, vh);
                        AM_LineClipped(cx - 3, cy + 2, cx + 3, cy + 2, col, vw, vh);
                        break;
                case 8: // 'v'
                        AM_LineClipped(cx, cy + 3, cx - 3, cy - 2, col, vw, vh);
                        AM_LineClipped(cx, cy + 3, cx + 3, cy - 2, col, vw, vh);
                        AM_LineClipped(cx - 3, cy - 2, cx + 3, cy - 2, col, vw, vh);
                        break;
                case 9: // '>'
                        AM_LineClipped(cx + 3, cy, cx - 2, cy - 3, col, vw, vh);
                        AM_LineClipped(cx + 3, cy, cx - 2, cy + 3, col, vw, vh);
                        AM_LineClipped(cx - 2, cy - 3, cx - 2, cy + 3, col, vw, vh);
                        break;
        }
}

static void AM_DrawCursor(int mx, int my, int vw, int vh)
{
        static const char *shape[9] = {
                "X.......",
                "XX......",
                "XWX.....",
                "XWWX....",
                "XWWWX...",
                "XWWWWX..",
                "XWWXXX..",
                "XWX.....",
                "XX......"
        };
        int row, col;

        for (row = 0; row < 9; row++)
        {
                int py = my + row;
                if (py < 0 || py >= vh)
                        continue;
                for (col = 0; col < 8; col++)
                {
                        char ch = shape[row][col];
                        int px = mx + col;
                        if (ch == '.' || px < 0 || px >= vw)
                                continue;
                        AM_PlotFast(px, py, (ch == 'W') ? col_cur_light : col_cur_dark);
                }
        }
}

static void AM_ComputeRotatedFit(int ang, int vw, int vh, long *out_cx, long *out_cy, long *out_zoom)
{
        int x, y;
        int half_w = vw >> 1;
        int half_h = (vh - 14) >> 1;
        int pad_x = (vw >= 120) ? 24 : (vw / 6);
        int pad_top = 20;
        int pad_bot = 32;
        int avail_w, avail_h, max_hy_top, max_hy_bot, safe_hy;
        long sin12, cos12;
        long rmin_x = 0x7fffffffL, rmax_x = -0x7fffffffL;
        long rmin_y = 0x7fffffffL, rmax_y = -0x7fffffffL;
        boolean any = false;
        long rcx, rcy, span_rx, span_ry, zx, zy, z;

        while (ang < 0) ang += 360;
        while (ang >= 360) ang -= 360;
        sin12 = sintable[ang] >> 4;
        cos12 = costable[ang] >> 4;

        for (x = 0; x < mapwidth; x++)
        {
                for (y = 0; y < mapheight; y++)
                {
                        long tx256, ty256, rx, ry;
                        if (!explored[x][y])
                                continue;
                        tx256 = ((long)x << 8) + 128L;
                        ty256 = ((long)y << 8) + 128L;
                        rx = (tx256 * sin12 + ty256 * cos12) >> 12;
                        ry = (ty256 * sin12 - tx256 * cos12) >> 12;
                        if (rx < rmin_x) rmin_x = rx;
                        if (rx > rmax_x) rmax_x = rx;
                        if (ry < rmin_y) rmin_y = ry;
                        if (ry > rmax_y) rmax_y = ry;
                        any = true;
                }
        }

        if (player)
        {
                long px256 = player->x >> 8;
                long py256 = player->y >> 8;
                long rx = (px256 * sin12 + py256 * cos12) >> 12;
                long ry = (py256 * sin12 - px256 * cos12) >> 12;
                if (rx < rmin_x) rmin_x = rx;
                if (rx > rmax_x) rmax_x = rx;
                if (ry < rmin_y) rmin_y = ry;
                if (ry > rmax_y) rmax_y = ry;
                any = true;
        }

        if (!any)
        {
                *out_cx = (long)mapwidth << 7;
                *out_cy = (long)mapheight << 7;
                *out_zoom = 96L;
                return;
        }

        rcx = (rmin_x + rmax_x) >> 1;
        rcy = (rmin_y + rmax_y) >> 1;
        *out_cx = (rcx * sin12 - rcy * cos12) >> 12;
        *out_cy = (rcx * cos12 + rcy * sin12) >> 12;

        avail_w = (half_w - pad_x) * 2;
        max_hy_top = half_h - pad_top;
        max_hy_bot = (vh - pad_bot) - half_h;
        safe_hy = (max_hy_top < max_hy_bot) ? max_hy_top : max_hy_bot;
        avail_h = safe_hy * 2;
        if (avail_w < 32) avail_w = 32;
        if (avail_h < 32) avail_h = 32;

        span_rx = (rmax_x - rmin_x) + 384L;
        span_ry = (rmax_y - rmin_y) + 384L;
        if (span_rx < 1024L) span_rx = 1024L;
        if (span_ry < 1024L) span_ry = 1024L;

        zx = ((long)avail_w << 12) / span_rx;
        zy = ((long)avail_h << 12) / span_ry;
        z = (zx < zy) ? zx : zy;
        if (z < AM_ZOOM_MIN) z = AM_ZOOM_MIN;
        if (z > 512L) z = 512L;
        *out_zoom = z;
}

static void AM_UpdateMode3AutoFit(int vw, int vh)
{
        long fit_cx, fit_cy, fit_z;
        int pad_x = (vw >= 120) ? 24 : (vw / 6);
        int pad_top = 20;
        int pad_bot = 32;

        if (!player)
                return;

        if (am_auto_fit)
        {
                AM_ComputeRotatedFit(am_angle, vw, vh, &fit_cx, &fit_cy, &fit_z);
                am_cx256 = fit_cx;
                am_cy256 = fit_cy;
                am_zoom3 = fit_z;
                am_fit_last_px = player->x;
                am_fit_last_py = player->y;
                return;
        }

        // If user zoomed in without panning away, stay centered on the player!
        if (!am_manual_pan)
        {
                am_cx256 = player->x >> 8;
                am_cy256 = player->y >> 8;
                am_fit_last_px = player->x;
                am_fit_last_py = player->y;
                return;
        }

        // If manually panned and player walks near screen limits, zoom out / re-fit
        if (player->x != am_fit_last_px || player->y != am_fit_last_py)
        {
                int ang = am_angle;
                long s12, c12;
                int half_w = vw >> 1;
                int half_h = (vh - 14) >> 1;
                int psx, psy;

                while (ang < 0) ang += 360;
                while (ang >= 360) ang -= 360;
                s12 = sintable[ang] >> 4;
                c12 = costable[ang] >> 4;

                AM_Project(player->x >> 8, player->y >> 8, am_cx256, am_cy256,
                           s12, c12, am_zoom3, half_w, half_h, &psx, &psy);

                if (psx < pad_x || psx > vw - pad_x || psy < pad_top || psy > vh - pad_bot)
                {
                        AM_ComputeRotatedFit(am_angle, vw, vh, &fit_cx, &fit_cy, &fit_z);
                        while (am_zoom3 > fit_z)
                        {
                                am_zoom3 -= (am_zoom3 >> 4) + 1L;
                                if (am_zoom3 < fit_z) am_zoom3 = fit_z;
                                AM_Project(player->x >> 8, player->y >> 8, am_cx256, am_cy256,
                                           s12, c12, am_zoom3, half_w, half_h, &psx, &psy);
                                if (psx >= pad_x && psx <= vw - pad_x && psy >= pad_top && psy <= vh - pad_bot)
                                        break;
                        }
                        if (psx < pad_x || psx > vw - pad_x || psy < pad_top || psy > vh - pad_bot)
                        {
                                am_cx256 = fit_cx;
                                am_cy256 = fit_cy;
                                am_zoom3 = fit_z;
                                am_auto_fit = true;
                                am_manual_pan = false;
                        }
                }
                am_fit_last_px = player->x;
                am_fit_last_py = player->y;
        }
}

void Automap_ResetGame(void)
{
        memset(am_level_mask, 0, sizeof(am_level_mask));
        memset(am_secret_mask, 0, sizeof(am_secret_mask));
        memset(am_secret_disc, 0, sizeof(am_secret_disc));
        memset(map_pins, 0, sizeof(map_pins));
        memset(explored, 0, sizeof(explored));
        am_active_level = -1;
        automap_mode = 0;
        am_edit_pin = -1;
        am_pin_tool = false;
        am_pin_color = 0;
        am_auto_fit = true;
        am_manual_pan = false;
}

void Automap_InitLevel(void)
{
        int new_lvl = AM_CurLevelId();
        if (am_active_level >= 0 && am_active_level != new_lvl)
                AM_PackExploredToLevel(am_active_level);

        am_active_level = new_lvl;
        AM_UnpackLevelToExplored(new_lvl);

        automap_mode = 0;
        am_pal_ready = false;
        am_zoom2 = 192L;
        am_angle = 90;
        am_active_btn = -1;
        am_dragging = false;
        am_prev_lbtn = false;
        am_recess_ready = false;
        am_auto_fit = true;
        am_manual_pan = false;
        am_fit_last_px = -1L;
        am_fit_last_py = -1L;
        am_edit_pin = -1;
}

void Automap_MarkSecret(int x, int y)
{
        if ((unsigned)x < (unsigned)mapwidth && (unsigned)y < (unsigned)mapheight)
        {
                am_secret_disc[x][y] = 1;
                explored[x][y] = 1;
        }
}

void Automap_UpdateExplored(void)
{
        if (!player)
                return;

        if (player->tilex < (word)mapwidth &&
            player->tiley < (word)mapheight)
        {
                explored[player->tilex][player->tiley] = 1;
                spotvis[player->tilex][player->tiley] = 1;
        }
}

boolean Automap_IsEditingPin(void)
{
        return (boolean)(automap_mode == 3 && am_edit_pin >= 0);
}

void Automap_SaveSidecar(int slot)
{
        char fname[16];
        FILE *fp;
        int i, lvl, non_zero_cnt = 0;
        byte comp_buf[520];

        if (slot < 0 || slot > 9)
                return;

        AM_PackExploredToLevel(AM_CurLevelId());

        // 1. Save external plain-text pin notes file (SAVEPIN<N>.TXT)
        sprintf(fname, "SAVEPIN%d.TXT", slot);
        fp = fopen(fname, "wt");
        if (fp)
        {
                fprintf(fp, "# Wolfmoon3D Automap Pins (Slot %d)\n", slot);
                for (i = 0; i < MAX_MAP_PINS; i++)
                {
                        if (!map_pins[i].active)
                                continue;
                        fprintf(fp, "PIN level=%d x=%ld y=%ld color=%d note=%s\n",
                                (int)map_pins[i].level,
                                map_pins[i].wx256,
                                map_pins[i].wy256,
                                (int)map_pins[i].color_idx,
                                map_pins[i].note);
                }
                fclose(fp);
        }

        // 2. Save RLE-compressed explored & secret bitmasks (SAVEEXP<N>.BIN v2)
        sprintf(fname, "SAVEEXP%d.BIN", slot);
        fp = fopen(fname, "wb");
        if (fp)
        {
                word ver = 2;
                word cnt_w;
                for (lvl = 0; lvl < AM_MAX_LEVELS; lvl++)
                {
                        int b;
                        for (b = 0; b < AM_MASK_BYTES; b++)
                        {
                                if (am_level_mask[lvl][b] != 0 || am_secret_mask[lvl][b] != 0)
                                {
                                        non_zero_cnt++;
                                        break;
                                }
                        }
                }
                cnt_w = (word)non_zero_cnt;
                fwrite("WMEX", 1, 4, fp);
                fwrite(&ver, sizeof(word), 1, fp);
                fwrite(&cnt_w, sizeof(word), 1, fp);
                for (lvl = 0; lvl < AM_MAX_LEVELS; lvl++)
                {
                        int b;
                        boolean any = false;
                        for (b = 0; b < AM_MASK_BYTES; b++)
                        {
                                if (am_level_mask[lvl][b] != 0 || am_secret_mask[lvl][b] != 0)
                                {
                                        any = true;
                                        break;
                                }
                        }
                        if (any)
                        {
                                byte lid = (byte)lvl;
                                int clen = AM_CompressRLE(am_level_mask[lvl], AM_MASK_BYTES, comp_buf);
                                word cw = (word)clen;
                                int slen;
                                word sw;
                                fwrite(&lid, 1, 1, fp);
                                fwrite(&cw, sizeof(word), 1, fp);
                                fwrite(comp_buf, 1, clen, fp);
                                slen = AM_CompressRLE(am_secret_mask[lvl], AM_MASK_BYTES, comp_buf);
                                sw = (word)slen;
                                fwrite(&sw, sizeof(word), 1, fp);
                                fwrite(comp_buf, 1, slen, fp);
                        }
                }
                fclose(fp);
        }
}

void Automap_LoadSidecar(int slot)
{
        char fname[16];
        FILE *fp;
        byte comp_buf[520];
        int cur_lvl = AM_CurLevelId();

        if (slot < 0 || slot > 9)
                return;

        memset(am_level_mask, 0, sizeof(am_level_mask));
        memset(am_secret_mask, 0, sizeof(am_secret_mask));
        memset(am_secret_disc, 0, sizeof(am_secret_disc));
        memset(map_pins, 0, sizeof(map_pins));
        am_edit_pin = -1;

        // 1. Load RLE-compressed explored & secret bitmasks (SAVEEXP<N>.BIN)
        sprintf(fname, "SAVEEXP%d.BIN", slot);
        fp = fopen(fname, "rb");
        if (fp)
        {
                char magic[4];
                word ver = 0, cnt_w = 0;
                if (fread(magic, 1, 4, fp) == 4 && memcmp(magic, "WMEX", 4) == 0 &&
                    fread(&ver, sizeof(word), 1, fp) == 1 && (ver == 1 || ver == 2) &&
                    fread(&cnt_w, sizeof(word), 1, fp) == 1)
                {
                        int i;
                        for (i = 0; i < (int)cnt_w; i++)
                        {
                                byte lid = 0;
                                word cw = 0;
                                if (fread(&lid, 1, 1, fp) != 1 || fread(&cw, sizeof(word), 1, fp) != 1)
                                        break;
                                if (cw > sizeof(comp_buf))
                                        break;
                                if (fread(comp_buf, 1, cw, fp) != cw)
                                        break;
                                if ((int)lid < AM_MAX_LEVELS)
                                        AM_DecompressRLE(comp_buf, (int)cw, am_level_mask[lid], AM_MASK_BYTES);
                                if (ver >= 2)
                                {
                                        word sw = 0;
                                        if (fread(&sw, sizeof(word), 1, fp) != 1 || sw > sizeof(comp_buf))
                                                break;
                                        if (fread(comp_buf, 1, sw, fp) != sw)
                                                break;
                                        if ((int)lid < AM_MAX_LEVELS)
                                                AM_DecompressRLE(comp_buf, (int)sw, am_secret_mask[lid], AM_MASK_BYTES);
                                }
                        }
                }
                fclose(fp);
        }

        am_active_level = cur_lvl;
        AM_UnpackLevelToExplored(cur_lvl);
        if (player && player->tilex < (word)mapwidth && player->tiley < (word)mapheight)
                explored[player->tilex][player->tiley] = 1;

        // 2. Load plain-text pins (SAVEPIN<N>.TXT)
        sprintf(fname, "SAVEPIN%d.TXT", slot);
        fp = fopen(fname, "rt");
        if (fp)
        {
                char line[160];
                int idx = 0;
                while (fgets(line, sizeof(line), fp) && idx < MAX_MAP_PINS)
                {
                        int lvl = 0, col = 0;
                        long wx = 0, wy = 0;
                        const char *np;
                        if (strncmp(line, "PIN ", 4) != 0)
                                continue;
                        if (sscanf(line + 4, "level=%d x=%ld y=%ld color=%d", &lvl, &wx, &wy, &col) != 4)
                                continue;
                        map_pins[idx].active = 1;
                        map_pins[idx].level = (byte)lvl;
                        map_pins[idx].wx256 = wx;
                        map_pins[idx].wy256 = wy;
                        map_pins[idx].color_idx = (byte)(col & (AM_PIN_COLORS - 1));
                        map_pins[idx].note[0] = '\0';
                        np = strstr(line, "note=");
                        if (np)
                        {
                                int k = 0;
                                np += 5;
                                while (np[k] && np[k] != '\r' && np[k] != '\n' && k < MAX_PIN_NOTE - 1)
                                {
                                        map_pins[idx].note[k] = np[k];
                                        k++;
                                }
                                map_pins[idx].note[k] = '\0';
                        }
                        idx++;
                }
                fclose(fp);
        }
}

void Automap_EnterFullView(void)
{
        am_angle = 90;
        am_auto_fit = true;
        am_manual_pan = false;
        am_edit_pin = -1;
        AM_ComputeRotatedFit(am_angle, viewwidth, viewheight, &am_cx256, &am_cy256, &am_zoom3);
        if (player)
        {
                am_fit_last_px = player->x;
                am_fit_last_py = player->y;
        }

        am_cur_x = viewwidth >> 1;
        am_cur_y = viewheight >> 1;
        am_cur_fx = 0;
        am_cur_fy = 0;
        am_prev_cur_x = am_cur_x;
        am_prev_cur_y = am_cur_y;
        am_active_btn = -1;
        am_dragging = false;
        am_prev_lbtn = false;
        am_recess_ready = false;
}

static void AM_ZoomFullView(long delta)
{
        am_zoom3 += delta;
        if (am_zoom3 > AM_ZOOM_MAX) am_zoom3 = AM_ZOOM_MAX;
        if (am_zoom3 < AM_ZOOM_MIN) am_zoom3 = AM_ZOOM_MIN;
        am_auto_fit = false;
        am_manual_pan = false;
        if (player)
        {
                am_cx256 = player->x >> 8;
                am_cy256 = player->y >> 8;
        }
}

void Automap_HandleInput(void)
{
        boolean zoom_in_key = (boolean)(Keyboard[AM_SC_EQUALS] || Keyboard[AM_SC_KPPLUS] || Keyboard[AM_SC_RBRACKET]);
        boolean zoom_out_key = (boolean)(Keyboard[AM_SC_MINUS] || Keyboard[AM_SC_KPMINUS] || Keyboard[AM_SC_LBRACKET]);
        long dt = (tics > 0 && tics < 10) ? (long)tics : 1L;

        // Mode 2: Red Overlay (zoom-only)
        if (automap_mode == 2)
        {
                if (zoom_in_key)
                {
                        long step = (am_zoom2 * dt) >> 5;
                        if (step < 2L) step = 2L;
                        am_zoom2 += step;
                        if (am_zoom2 > AM_ZOOM2_MAX) am_zoom2 = AM_ZOOM2_MAX;
                }
                if (zoom_out_key)
                {
                        long step = (am_zoom2 * dt) >> 5;
                        if (step < 2L) step = 2L;
                        am_zoom2 -= step;
                        if (am_zoom2 < AM_ZOOM2_MIN) am_zoom2 = AM_ZOOM2_MIN;
                }
                return;
        }

        if (automap_mode != 3)
                return;

        // Pin note keyboard text input when modal is open
        if (am_edit_pin >= 0)
        {
                ScanCode sc = LastScan;
                char ch = LastASCII;
                LastScan = sc_None;
                LastASCII = 0;

                if (sc == sc_Escape)
                {
                        am_edit_pin = -1;
                        IN_ClearKeysDown();
                }
                else if (sc == sc_Return)
                {
                        strcpy(map_pins[am_edit_pin].note, am_edit_buf);
                        am_edit_pin = -1;
                        IN_ClearKeysDown();
                }
                else if (sc == sc_BackSpace)
                {
                        if (am_edit_len > 0)
                                am_edit_buf[--am_edit_len] = '\0';
                }
                else if (sc == sc_Delete)
                {
                        if (am_edit_len > 0)
                        {
                                am_edit_len = 0;
                                am_edit_buf[0] = '\0';
                        }
                }
                else if (ch >= 32 && ch <= 126 && am_edit_len < MAX_PIN_NOTE - 1)
                {
                        am_edit_buf[am_edit_len++] = ch;
                        am_edit_buf[am_edit_len] = '\0';
                }
        }
        else
        {
                // Mode 3 keyboard zoom (centers on player!) & rotation
                if (zoom_in_key)
                {
                        long step = (am_zoom3 * dt) >> 5;
                        if (step < 2L) step = 2L;
                        AM_ZoomFullView(step);
                }
                if (zoom_out_key)
                {
                        long step = (am_zoom3 * dt) >> 5;
                        if (step < 2L) step = 2L;
                        AM_ZoomFullView(-step);
                }
                if (Keyboard[AM_SC_COMMA])
                        am_angle = (am_angle + (int)(dt * 2L)) % 360;
                if (Keyboard[AM_SC_PERIOD])
                        am_angle = (am_angle - (int)(dt * 2L) + 360) % 360;
        }

        // Mode 3 mouse controls
        if (MousePresent)
        {
                int mdx = 0, mdy = 0;
                int btns;
                am_rect_t ui_btns[AM_BTN_COUNT];
                am_rect_t swatches[AM_PIN_COLORS];
                boolean lbtn, rbtn;
                int dcx, dcy;

                Mouse(MDelta);
                mdx = (short)_CX;
                mdy = (short)_DX;

                am_cur_fx += mdx * 3;
                am_cur_fy += mdy * 3;
                am_prev_cur_x = am_cur_x;
                am_prev_cur_y = am_cur_y;
                am_cur_x += am_cur_fx / 4;
                am_cur_y += am_cur_fy / 4;
                am_cur_fx %= 4;
                am_cur_fy %= 4;

                if (am_cur_x < 0) am_cur_x = 0;
                if (am_cur_x >= viewwidth) am_cur_x = viewwidth - 1;
                if (am_cur_y < 0) am_cur_y = 0;
                if (am_cur_y >= viewheight) am_cur_y = viewheight - 1;

                dcx = am_cur_x - am_prev_cur_x;
                dcy = am_cur_y - am_prev_cur_y;

                btns = IN_MouseButtons();
                lbtn = (boolean)((btns & 1) != 0);
                rbtn = (boolean)((btns & 2) != 0);

                if (am_edit_pin >= 0)
                {
                        if (lbtn && !am_prev_lbtn)
                        {
                                am_rect_t box, msw[AM_PIN_COLORS], ok_b, del_b;
                                int sw_hit;
                                AM_GetModalRects(viewwidth, viewheight, &box, msw, &ok_b, &del_b);
                                sw_hit = AM_HitRect(msw, AM_PIN_COLORS, am_cur_x, am_cur_y);
                                if (sw_hit >= 0)
                                {
                                        map_pins[am_edit_pin].color_idx = (byte)sw_hit;
                                        am_pin_color = sw_hit;
                                }
                                else if (AM_HitRect(&ok_b, 1, am_cur_x, am_cur_y) == 0)
                                {
                                        strcpy(map_pins[am_edit_pin].note, am_edit_buf);
                                        am_edit_pin = -1;
                                }
                                else if (AM_HitRect(&del_b, 1, am_cur_x, am_cur_y) == 0)
                                {
                                        map_pins[am_edit_pin].active = 0;
                                        am_edit_pin = -1;
                                }
                        }
                        am_prev_lbtn = lbtn;
                        return;
                }

                AM_GetMode3Buttons(ui_btns, viewwidth, viewheight);
                AM_GetSwatchRects(swatches, 4, 4);

                if (lbtn)
                {
                        if (!am_prev_lbtn)
                        {
                                int hit_sw = AM_HitRect(swatches, AM_PIN_COLORS, am_cur_x, am_cur_y);
                                int hit_btn = AM_HitRect(ui_btns, AM_BTN_COUNT, am_cur_x, am_cur_y);
                                int hit_pin = (hit_sw < 0 && hit_btn < 0) ? AM_HitPin(am_cur_x, am_cur_y, viewwidth, viewheight) : -1;

                                if (hit_sw >= 0)
                                {
                                        am_pin_color = hit_sw;
                                        am_pin_tool = true;
                                        am_active_btn = -1;
                                        am_dragging = false;
                                }
                                else if (hit_btn >= 0)
                                {
                                        am_active_btn = hit_btn;
                                        am_dragging = false;
                                        if (hit_btn == 4)
                                                Automap_EnterFullView();
                                        else if (hit_btn == 5)
                                                am_pin_tool = (boolean)!am_pin_tool;
                                }
                                else if (hit_pin >= 0)
                                {
                                        am_edit_pin = hit_pin;
                                        strcpy(am_edit_buf, map_pins[hit_pin].note);
                                        am_edit_len = (int)strlen(am_edit_buf);
                                        LastScan = sc_None;
                                        LastASCII = 0;
                                        am_active_btn = -1;
                                        am_dragging = false;
                                }
                                else if (am_pin_tool)
                                {
                                        int free_i = -1, k;
                                        for (k = 0; k < MAX_MAP_PINS; k++)
                                        {
                                                if (!map_pins[k].active) { free_i = k; break; }
                                        }
                                        if (free_i >= 0)
                                        {
                                                long wx, wy;
                                                AM_Unproject(am_cur_x, am_cur_y, am_cx256, am_cy256,
                                                             am_angle, am_zoom3, viewwidth >> 1, (viewheight - 14) >> 1,
                                                             &wx, &wy);
                                                if (wx >= 0L && wx < ((long)mapwidth << 8) &&
                                                    wy >= 0L && wy < ((long)mapheight << 8))
                                                {
                                                        map_pins[free_i].active = 1;
                                                        map_pins[free_i].level = (byte)AM_CurLevelId();
                                                        map_pins[free_i].color_idx = (byte)am_pin_color;
                                                        map_pins[free_i].wx256 = wx;
                                                        map_pins[free_i].wy256 = wy;
                                                        map_pins[free_i].note[0] = '\0';
                                                        am_edit_pin = free_i;
                                                        am_edit_buf[0] = '\0';
                                                        am_edit_len = 0;
                                                        LastScan = sc_None;
                                                        LastASCII = 0;
                                                }
                                        }
                                        am_active_btn = -1;
                                        am_dragging = false;
                                }
                                else
                                {
                                        am_active_btn = -1;
                                        am_dragging = true;
                                }
                        }

                        if (am_active_btn >= 0)
                        {
                                int cur_hit = AM_HitRect(ui_btns, AM_BTN_COUNT, am_cur_x, am_cur_y);
                                if (cur_hit == am_active_btn)
                                {
                                        int pan_px = (int)(dt * 3L);
                                        if (pan_px < 2) pan_px = 2;
                                        switch (am_active_btn)
                                        {
                                                case 0:
                                                {
                                                        long step = (am_zoom3 * dt) >> 5;
                                                        if (step < 2L) step = 2L;
                                                        AM_ZoomFullView(step);
                                                        break;
                                                }
                                                case 1:
                                                {
                                                        long step = (am_zoom3 * dt) >> 5;
                                                        if (step < 2L) step = 2L;
                                                        AM_ZoomFullView(-step);
                                                        break;
                                                }
                                                case 2:
                                                        am_angle = (am_angle + (int)(dt * 2L)) % 360;
                                                        break;
                                                case 3:
                                                        am_angle = (am_angle - (int)(dt * 2L) + 360) % 360;
                                                        break;
                                                case 6:
                                                        AM_ApplyPan(-pan_px, 0);
                                                        am_auto_fit = false;
                                                        am_manual_pan = true;
                                                        break;
                                                case 7:
                                                        AM_ApplyPan(0, -pan_px);
                                                        am_auto_fit = false;
                                                        am_manual_pan = true;
                                                        break;
                                                case 8:
                                                        AM_ApplyPan(0, pan_px);
                                                        am_auto_fit = false;
                                                        am_manual_pan = true;
                                                        break;
                                                case 9:
                                                        AM_ApplyPan(pan_px, 0);
                                                        am_auto_fit = false;
                                                        am_manual_pan = true;
                                                        break;
                                        }
                                }
                        }
                        else if (am_dragging && (dcx != 0 || dcy != 0))
                        {
                                AM_ApplyPan(-dcx, -dcy);
                                am_auto_fit = false;
                                am_manual_pan = true;
                        }
                }
                else
                {
                        am_active_btn = -1;
                        am_dragging = false;
                        if (rbtn && mdx != 0)
                        {
                                am_angle -= mdx;
                                while (am_angle < 0) am_angle += 360;
                                am_angle %= 360;
                        }
                }

                am_prev_lbtn = lbtn;
        }
}

void Automap_RestoreHUD(void)
{
        byte *temp = vbuf;
        int i;
        AM_ResetPlaneCache();
        for (i = 0; i < 3; i++)
        {
                vbuf = (byte *)(0xa0000 + screenloc[i]);
                VL_Bar(249, 165, 61, 30, col_m1_recess);
        }
        vbuf = temp;
        DrawWeapon();
}

void Automap_DrawHUD(void)
{
        int hud_x = 249;
        int hud_y = 165;
        int hud_w = 61;
        int hud_h = 30;
        int ix0, iy0, ix1, iy1, cx, cy, px, py;
        int pang;
        long sin16, cos16;
        long step_fp = 24000L; // ~2.73 px/tile
        byte plane;

        AM_EnsureColors();
        AM_ResetPlaneCache();

        if (!am_recess_ready)
        {
                VGAREADMAP((byte)(hud_x & 3));
                col_m1_recess = vbuf[hud_y * 80 + (hud_x >> 2)];
                am_recess_ready = true;
        }

        VL_Hlin(hud_x, hud_y, hud_w, col_m1_border);
        VL_Hlin(hud_x, hud_y + hud_h - 1, hud_w, col_m1_border);
        VL_Vlin(hud_x, hud_y, hud_h, col_m1_border);
        VL_Vlin(hud_x + hud_w - 1, hud_y, hud_h, col_m1_border);

        ix0 = hud_x + 1;
        iy0 = hud_y + 1;
        ix1 = hud_x + hud_w - 1;
        iy1 = hud_y + hud_h - 1;
        cx = (ix0 + ix1) >> 1;
        cy = (iy0 + iy1) >> 1;

        pang = player->angle;
        while (pang < 0) pang += 360;
        while (pang >= 360) pang -= 360;
        sin16 = sintable[pang];
        cos16 = costable[pang];

        for (plane = 0; plane < 4; plane++)
        {
                VGAMAPMASK((byte)(1 << plane));
                for (py = iy0; py < iy1; py++)
                {
                        long dy = (long)(py - cy);
                        long row_wx = player->x - FixedMul(dy * step_fp, cos16);
                        long row_wy = player->y + FixedMul(dy * step_fp, sin16);
                        byte *dst = vbuf + py * 80;

                        for (px = ix0; px < ix1; px++)
                        {
                                long dx, wx, wy;
                                int tx, ty;
                                byte col;

                                if ((px & 3) != plane)
                                        continue;

                                dx = (long)(px - cx);
                                wx = row_wx + FixedMul(dx * step_fp, sin16);
                                wy = row_wy + FixedMul(dx * step_fp, cos16);

                                tx = (int)(wx >> TILESHIFT);
                                ty = (int)(wy >> TILESHIFT);

                                if (tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight || !explored[tx][ty])
                                {
                                        col = col_m1_bg;
                                }
                                else if (tilemap[tx][ty] & 0x80)
                                {
                                        int dnum = tilemap[tx][ty] & ~0x80;
                                        byte dcol = (byte)AM_DoorColor(dnum, false);
                                        if (tileheight[tx][ty].special == CELL_DOOR_PIVOT)
                                        {
                                                if (dnum >= 0 && dnum < MAXDOORS &&
                                                    (doorposition[dnum] > 0 || doorobjlist[dnum].action != dr_closed))
                                                        am_secret_disc[tx][ty] = 1;
                                                col = am_secret_disc[tx][ty] ? col_secret_disc : col_m1_wall;
                                        }
                                        else if (dnum >= 0 && dnum < MAXDOORS && doorposition[dnum] >= 0x8000)
                                                col = col_m1_floor;
                                        else if (dnum >= 0 && dnum < MAXDOORS &&
                                                 doorobjlist[dnum].action == dr_closed && doorposition[dnum] == 0)
                                        {
                                                if (doorobjlist[dnum].vertical)
                                                {
                                                        long rx_d = (wx >> 10) & 63L;
                                                        if (rx_d >= 24L && rx_d <= 39L)
                                                                col = dcol;
                                                        else if (rx_d < 24L)
                                                                col = (tx > 0 && explored[tx - 1][ty]) ? col_m1_floor : col_m1_bg;
                                                        else
                                                                col = (tx + 1 < mapwidth && explored[tx + 1][ty]) ? col_m1_floor : col_m1_bg;
                                                }
                                                else
                                                {
                                                        long ry_d = (wy >> 10) & 63L;
                                                        if (ry_d >= 24L && ry_d <= 39L)
                                                                col = dcol;
                                                        else if (ry_d < 24L)
                                                                col = (ty > 0 && explored[tx][ty - 1]) ? col_m1_floor : col_m1_bg;
                                                        else
                                                                col = (ty + 1 < mapheight && explored[tx][ty + 1]) ? col_m1_floor : col_m1_bg;
                                                }
                                        }
                                        else
                                                col = dcol;
                                }
                                else if (am_secret_disc[tx][ty])
                                {
                                        col = col_secret_disc;
                                }
                                else if (AM_SolidAtPoint(tx, ty, (wx >> 10) & 63L, (wy >> 10) & 63L))
                                {
                                        col = col_m1_wall;
                                }
                                else
                                {
                                        col = col_m1_floor;
                                }

                                dst[px >> 2] = col;
                        }
                }
        }

        am_cur_plane = 0xff;
        AM_PlotFast(cx, cy - 1, col_m1_player);
        AM_PlotFast(cx, cy, col_m1_player);
        AM_PlotFast(cx - 1, cy + 1, col_m1_player);
        AM_PlotFast(cx + 1, cy + 1, col_m1_player);
        AM_ResetPlaneCache();
}

void Automap_DrawOverlay(void)
{
        if (!player)
                return;

        AM_EnsureColors();
        AM_ResetPlaneCache();
        AM_DrawVectorWorld(player->x >> 8, player->y >> 8, player->angle,
                           am_zoom2, viewwidth, viewheight, true);
        AM_ResetPlaneCache();
}

void Automap_DrawFullView(void)
{
        am_rect_t ui_btns[AM_BTN_COUNT];
        am_rect_t swatches[AM_PIN_COLORS];
        int i, hover_btn = -1, hover_sw = -1;

        AM_EnsureColors();
        AM_UpdateMode3AutoFit(viewwidth, viewheight);
        AM_ResetPlaneCache();

        // Neutral non-black background covering entire 3D viewport
        VL_Bar(0, 0, viewwidth, viewheight, col_m3_bg);

        AM_DrawVectorWorld(am_cx256, am_cy256, am_angle, am_zoom3, viewwidth, viewheight, false);
        AM_DrawPins(viewwidth, viewheight);

        // Top-left 8-color swatches
        AM_GetSwatchRects(swatches, 4, 4);
        if (MousePresent && am_edit_pin < 0)
                hover_sw = AM_HitRect(swatches, AM_PIN_COLORS, am_cur_x, am_cur_y);

        for (i = 0; i < AM_PIN_COLORS; i++)
        {
                am_rect_t *r = &swatches[i];
                byte bcol = (i == am_pin_color) ? col_cur_light : ((hover_sw == i) ? col_ui_hi : col_cur_dark);
                AM_BarClipped(r->x, r->y, r->w, r->h, col_pin_pal[i], viewwidth, viewheight);
                AM_LineClipped(r->x, r->y, r->x + r->w - 1, r->y, bcol, viewwidth, viewheight);
                AM_LineClipped(r->x, r->y + r->h - 1, r->x + r->w - 1, r->y + r->h - 1, bcol, viewwidth, viewheight);
                AM_LineClipped(r->x, r->y, r->x, r->y + r->h - 1, bcol, viewwidth, viewheight);
                AM_LineClipped(r->x + r->w - 1, r->y, r->x + r->w - 1, r->y + r->h - 1, bcol, viewwidth, viewheight);
        }

        // Bottom toolbar buttons
        AM_GetMode3Buttons(ui_btns, viewwidth, viewheight);
        if (MousePresent && am_edit_pin < 0)
                hover_btn = AM_HitRect(ui_btns, AM_BTN_COUNT, am_cur_x, am_cur_y);

        for (i = 0; i < AM_BTN_COUNT; i++)
        {
                am_rect_t *r = &ui_btns[i];
                int fill = col_ui_bg;
                boolean pressed = (boolean)((am_active_btn == i && hover_btn == i) || (i == 5 && am_pin_tool));
                if (pressed)
                        fill = col_ui_active;
                else if (hover_btn == i)
                        fill = col_ui_hover;

                AM_BarClipped(r->x, r->y, r->w, r->h, fill, viewwidth, viewheight);
                AM_LineClipped(r->x, r->y, r->x + r->w - 1, r->y, pressed ? col_cur_dark : col_ui_hi, viewwidth, viewheight);
                AM_LineClipped(r->x, r->y, r->x, r->y + r->h - 1, pressed ? col_cur_dark : col_ui_hi, viewwidth, viewheight);
                AM_LineClipped(r->x, r->y + r->h - 1, r->x + r->w - 1, r->y + r->h - 1, pressed ? col_ui_hi : col_cur_dark, viewwidth, viewheight);
                AM_LineClipped(r->x + r->w - 1, r->y, r->x + r->w - 1, r->y + r->h - 1, pressed ? col_ui_hi : col_cur_dark, viewwidth, viewheight);
                AM_DrawButtonIcon(i, r, col_ui_text, viewwidth, viewheight);
        }

        // Pin note modal editor
        if (am_edit_pin >= 0)
        {
                am_rect_t box, msw[AM_PIN_COLORS], ok_b, del_b;
                int max_vis, start_ch;
                char disp[40];
                int k;

                AM_GetModalRects(viewwidth, viewheight, &box, msw, &ok_b, &del_b);
                AM_BarClipped(box.x, box.y, box.w, box.h, col_ui_bg, viewwidth, viewheight);
                AM_LineClipped(box.x, box.y, box.x + box.w - 1, box.y, col_ui_hi, viewwidth, viewheight);
                AM_LineClipped(box.x, box.y + box.h - 1, box.x + box.w - 1, box.y + box.h - 1, col_ui_hi, viewwidth, viewheight);
                AM_LineClipped(box.x, box.y, box.x, box.y + box.h - 1, col_ui_hi, viewwidth, viewheight);
                AM_LineClipped(box.x + box.w - 1, box.y, box.x + box.w - 1, box.y + box.h - 1, col_ui_hi, viewwidth, viewheight);

                AM_DrawText5x7(box.x + 6, box.y + 6, "NOTA PIN", col_ui_text, box.x + box.w - 4, viewheight);

                for (i = 0; i < AM_PIN_COLORS; i++)
                {
                        byte bcol = ((byte)i == map_pins[am_edit_pin].color_idx) ? col_cur_light : col_cur_dark;
                        AM_BarClipped(msw[i].x, msw[i].y, msw[i].w, msw[i].h, col_pin_pal[i], viewwidth, viewheight);
                        AM_LineClipped(msw[i].x, msw[i].y, msw[i].x + msw[i].w - 1, msw[i].y, bcol, viewwidth, viewheight);
                        AM_LineClipped(msw[i].x, msw[i].y + msw[i].h - 1, msw[i].x + msw[i].w - 1, msw[i].y + msw[i].h - 1, bcol, viewwidth, viewheight);
                        AM_LineClipped(msw[i].x, msw[i].y, msw[i].x, msw[i].y + msw[i].h - 1, bcol, viewwidth, viewheight);
                        AM_LineClipped(msw[i].x + msw[i].w - 1, msw[i].y, msw[i].x + msw[i].w - 1, msw[i].y + msw[i].h - 1, bcol, viewwidth, viewheight);
                }

                // Text box
                AM_BarClipped(box.x + 6, box.y + 22, box.w - 12, 13, col_cur_dark, viewwidth, viewheight);
                AM_LineClipped(box.x + 6, box.y + 22, box.x + box.w - 7, box.y + 22, col_ui_hi, viewwidth, viewheight);
                AM_LineClipped(box.x + 6, box.y + 34, box.x + box.w - 7, box.y + 34, col_ui_hi, viewwidth, viewheight);
                AM_LineClipped(box.x + 6, box.y + 22, box.x + 6, box.y + 34, col_ui_hi, viewwidth, viewheight);
                AM_LineClipped(box.x + box.w - 7, box.y + 22, box.x + box.w - 7, box.y + 34, col_ui_hi, viewwidth, viewheight);

                max_vis = (box.w - 24) / 6;
                if (max_vis < 10) max_vis = 10;
                if (max_vis > 36) max_vis = 36;
                start_ch = (am_edit_len > max_vis) ? (am_edit_len - max_vis) : 0;
                k = 0;
                while (am_edit_buf[start_ch + k] && k < max_vis)
                {
                        disp[k] = am_edit_buf[start_ch + k];
                        k++;
                }
                disp[k++] = '_';
                disp[k] = '\0';
                AM_DrawText5x7(box.x + 9, box.y + 25, disp, col_cur_light, box.x + box.w - 8, viewheight);

                // OK / DEL buttons
                AM_BarClipped(ok_b.x, ok_b.y, ok_b.w, ok_b.h,
                              (MousePresent && AM_HitRect(&ok_b, 1, am_cur_x, am_cur_y) == 0) ? col_ui_hover : col_ui_active,
                              viewwidth, viewheight);
                AM_LineClipped(ok_b.x, ok_b.y, ok_b.x + ok_b.w - 1, ok_b.y, col_ui_hi, viewwidth, viewheight);
                AM_LineClipped(ok_b.x, ok_b.y + ok_b.h - 1, ok_b.x + ok_b.w - 1, ok_b.y + ok_b.h - 1, col_ui_hi, viewwidth, viewheight);
                AM_DrawText5x7(ok_b.x + 8, ok_b.y + 3, "OK", col_ui_text, viewwidth, viewheight);

                AM_BarClipped(del_b.x, del_b.y, del_b.w, del_b.h,
                              (MousePresent && AM_HitRect(&del_b, 1, am_cur_x, am_cur_y) == 0) ? col_pin_pal[0] : col_ui_hover,
                              viewwidth, viewheight);
                AM_LineClipped(del_b.x, del_b.y, del_b.x + del_b.w - 1, del_b.y, col_ui_hi, viewwidth, viewheight);
                AM_LineClipped(del_b.x, del_b.y + del_b.h - 1, del_b.x + del_b.w - 1, del_b.y + del_b.h - 1, col_ui_hi, viewwidth, viewheight);
                AM_DrawText5x7(del_b.x + 5, del_b.y + 3, "DEL", col_ui_text, viewwidth, viewheight);
        }

        if (MousePresent)
                AM_DrawCursor(am_cur_x, am_cur_y, viewwidth, viewheight);

        AM_ResetPlaneCache();
}
