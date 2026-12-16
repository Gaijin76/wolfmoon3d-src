// WL_GAME.C

#include <math.h>
#include "WL_DEF.H"
#pragma hdrstop

#ifdef MYPROFILE
#include <time.h>
#endif


/*
=============================================================================

                                                 LOCAL CONSTANTS

=============================================================================
*/


/*
=============================================================================

                                                 GLOBAL VARIABLES

=============================================================================
*/

boolean         ingame,fizzlein;
unsigned latchpics[NUMLATCHPICS];
gametype        gamestate;
byte            bordercol=VIEWCOLOR;        // color of the Change View/Ingame border

#ifdef SPEAR
long            spearx,speary;
unsigned spearangle;
boolean         spearflag;
#endif

//
// ELEVATOR BACK MAPS - REMEMBER (-1)!!
//
int ElevatorBackTo[]={1,1,7,3,5,3};

void ScanInfoPlane (void);
void SetupGameLevel (void);
void DrawPlayScreen (void);
void LoadLatchMem (void);
void GameLoop (void);

tileheight_t tileheight[MAPSIZE][MAPSIZE];
byte vault_slate_map[MAPSIZE][MAPSIZE];
word bridge_posts[MAPSIZE][MAPSIZE];
word walltex_map[MAPSIZE][MAPSIZE];
word floor_tex_map[MAPSIZE][MAPSIZE];
word ceil_tex_map[MAPSIZE][MAPSIZE];
word upper_wall_tex[MAXWALLTILES];
byte wall_tex_cat[MAXWALLTILES];
word panel_sprite_map[MAPSIZE][MAPSIZE];
byte panel_hazard_map[MAPSIZE][MAPSIZE];
byte panel_hazard_dmg[MAPSIZE][MAPSIZE];
byte any_floor_sprites = 0;
trap_switch_t trap_switches[MAX_TRAP_SWITCHES];
int trap_switch_cnt = 0;
byte trap_switch_map[MAPSIZE][MAPSIZE];
#define MAX_EXT_PANEL_SPR 256
static struct {
        byte tx, ty, flags, param;
        word spr_id;
} ext_panel_spr[MAX_EXT_PANEL_SPR];
static int ext_panel_spr_cnt = 0;
pointlight_t point_lights[MAX_POINT_LIGHTS];
int point_light_cnt = 0;
byte light_tile_mask[MAPSIZE][MAPSIZE];
byte tile_light_cnt[MAPSIZE][MAPSIZE];
byte tile_light_ids[MAPSIZE][MAPSIZE][MAX_TILE_LIGHTS];
byte tile_light_rval2[MAPSIZE][MAPSIZE];
cell_light_t cell_light_map[MAPSIZE][MAPSIZE];
ext_light_t ext_lights[MAX_POINT_LIGHTS];
int ext_light_cnt = 0;
ext_sprite_t ext_sprites[MAX_EXT_SPRITES];
int ext_sprite_cnt = 0;
teleport_t teleport_map[MAPSIZE][MAPSIZE];
int teleport_lock_tx = -1;
int teleport_lock_ty = -1;
static struct {
        byte tx, ty, dest_x, dest_y, fizzle;
} ext_door_teles[MAXDOORS];
static int ext_door_tele_cnt = 0;
trapdoorobj_t trapdoorlist[MAXTRAPDOORS];
short trapdoornum = 0;
byte trapdoor_map[MAPSIZE][MAPSIZE];
byte tilefillet[MAPSIZE][MAPSIZE];
byte corr_side_tex[MAPSIZE][MAPSIZE];

static word EffectiveCorridorWallIdx (int wx, int wy)
{
        word w;
        if (wx < 0 || wx >= mapwidth || wy < 0 || wy >= mapheight)
                return 1;
        w = (walltex_map[wx][wy] > 0) ? walltex_map[wx][wy] : (word)(tilemap[wx][wy] & 63);
        w = (word)PlainWallTile(w);
        return (w > 0 && w < MAXWALLTILES) ? w : 1;
}

static boolean IsInOpen2x2Quad (int cx, int cy)
{
        int ox, oy;
        for (oy = -1; oy <= 0; oy++)
        {
                for (ox = -1; ox <= 0; ox++)
                {
                        int x0 = cx + ox, y0 = cy + oy;
                        if (x0 >= 0 && x0 + 1 < mapwidth && y0 >= 0 && y0 + 1 < mapheight &&
                            tilemap[x0][y0] == 0 && tilemap[x0 + 1][y0] == 0 &&
                            tilemap[x0][y0 + 1] == 0 && tilemap[x0 + 1][y0 + 1] == 0)
                                return true;
                }
        }
        return false;
}

static boolean IsAutoCorridorCellForTex (int cx, int cy)
{
        word p2;
        if (cx <= 0 || cx >= mapwidth - 1 || cy <= 0 || cy >= mapheight - 1)
                return false;
        if (tilemap[cx][cy] != 0 || (tileheight[cx][cy].flags & TH_SKY))
                return false;
        if (MAPSPOT(cx, cy, 1) & 0x8000)
                return false;
        if (((tileheight[cx][cy].flags & TH_ARCH_CUTOUT) ||
             tileheight[cx][cy].special == CELL_FULL90 ||
             tileheight[cx][cy].special == CELL_GROIN_VAULT) &&
            tileheight[cx][cy].ceilz <= TILE_UNIT_HEIGHT + (TILE_UNIT_HEIGHT / 2))
                return true;
        p2 = MAPSPOT(cx, cy, 2);
        if (p2 != 0 && ((p2 >> 6) & 3) == 0 && ((p2 >> 14) & 3) == 0 && !IsInOpen2x2Quad(cx, cy))
                return true;
        return false;
}

static boolean WallBordersTallRoom (int wx, int wy)
{
        static const int dx[4] = {-1, 1, 0, 0};
        static const int dy[4] = {0, 0, -1, 1};
        int d;
        for (d = 0; d < 4; d++)
        {
                int nx = wx + dx[d], ny = wy + dy[d];
                if (nx >= 0 && nx < mapwidth && ny >= 0 && ny < mapheight &&
                    tilemap[nx][ny] == 0 &&
                    !IsAutoCorridorCellForTex(nx, ny) &&
                    !(tileheight[nx][ny].flags & TH_ARCH_CUTOUT) &&
                    tileheight[nx][ny].special != CELL_FULL90 &&
                    tileheight[nx][ny].special != CELL_GROIN_VAULT &&
                    tileheight[nx][ny].ceilz >= TILE_UNIT_HEIGHT * 2)
                        return true;
        }
        return false;
}

static boolean IsTileSolidForLightAt(int cx, int cy, long sx, long sy, long lx64, long ly64, long px64, long py64)
{
        byte tm;
        byte sp;
        if ((unsigned)cx >= (unsigned)mapwidth || (unsigned)cy >= (unsigned)mapheight)
                return true;
        tm = tilemap[cx][cy];
        if (tm == 0 || (tm & 0x80))
                return false;
        sp = tileheight[cx][cy].special;
        if (sp == CELL_WALL_NICHE)
        {
                int ndir = (tileheight[cx][cy].flags & TH_DIR_MASK) >> 1;
                long rx = sx & 63L;
                long ry = sy & 63L;
                int ltx = (int)(lx64 >> 6), lty = (int)(ly64 >> 6);
                if (ndir == 0)
                {
                        if (ry > 33L || rx < 1L || rx > 62L) return true;
                }
                else if (ndir == 1)
                {
                        if (rx < 31L || ry < 1L || ry > 62L) return true;
                }
                else if (ndir == 2)
                {
                        if (ry < 31L || rx < 1L || rx > 62L) return true;
                }
                else
                {
                        if (rx > 33L || ry < 1L || ry > 62L) return true;
                }
                if (ltx != cx || lty != cy)
                {
                        double dx = (double)(px64 - lx64);
                        double dy = (double)(py64 - ly64);
                        double x0 = (double)((long)cx << 6), y0 = (double)((long)cy << 6);
                        double t, c;
                        if (ndir == 0)
                        {
                                if ((double)ly64 > y0 || dy <= 0.5) return true;
                                t = (y0 - (double)ly64) / dy;
                                c = (double)lx64 + t * dx;
                                if (c < x0 + 1.5 || c > x0 + 62.5) return true;
                        }
                        else if (ndir == 1)
                        {
                                if ((double)lx64 < x0 + 64.0 || dx >= -0.5) return true;
                                t = ((x0 + 64.0) - (double)lx64) / dx;
                                c = (double)ly64 + t * dy;
                                if (c < y0 + 1.5 || c > y0 + 62.5) return true;
                        }
                        else if (ndir == 2)
                        {
                                if ((double)ly64 < y0 + 64.0 || dy >= -0.5) return true;
                                t = ((y0 + 64.0) - (double)ly64) / dy;
                                c = (double)lx64 + t * dx;
                                if (c < x0 + 1.5 || c > x0 + 62.5) return true;
                        }
                        else
                        {
                                if ((double)lx64 > x0 || dx <= 0.5) return true;
                                t = (x0 - (double)lx64) / dx;
                                c = (double)ly64 + t * dy;
                                if (c < y0 + 1.5 || c > y0 + 62.5) return true;
                        }
                }
                return false;
        }
        if (sp == CELL_DIAG45)
        {
                byte df = tilefillet[cx][cy];
                long rx = sx & 63L, ry = sy & 63L;
                if (df == FILLET_NW)      return (rx + ry <= 63L);
                else if (df == FILLET_NE) return ((63L - rx) + ry <= 63L);
                else if (df == FILLET_SW) return (rx + (63L - ry) <= 63L);
                else if (df == FILLET_SE) return ((63L - rx) + (63L - ry) <= 63L);
        }
        if (sp == CELL_BEVEL_CURVE)
        {
                long rx = sx & 63L, ry = sy & 63L;
                byte cbit = (rx < 32L) ? (ry < 32L ? FILLET_NW : FILLET_SW)
                                       : (ry < 32L ? FILLET_NE : FILLET_SE);
                if (tilefillet[cx][cy] & cbit)
                {
                        long dx = 2L * rx - 63L, dy = 2L * ry - 63L;
                        return (dx * dx + dy * dy <= 63L * 63L);
                }
        }
        return true;
}

boolean IsPointLightVisible2D (int ltx, int lty, long lx64, long ly64, long px64, long py64)
{
        int ttx = (int)(px64 >> 6), tty = (int)(py64 >> 6);
        long dx = px64 - lx64, dy = py64 - ly64;
        long adx = (dx < 0L) ? -dx : dx, ady = (dy < 0L) ? -dy : dy;
        long dmax = (adx > ady) ? adx : ady;
        int steps = (dmax > 0L) ? ((int)(dmax >> 2) + 4) : 1;
        int s;
        if (ltx == ttx && lty == tty &&
            tileheight[ltx][lty].special != CELL_WALL_NICHE &&
            tileheight[ltx][lty].special != CELL_DIAG45)
                return true;
        if (steps < 6) steps = 6;
        if (steps > 24) steps = 24;
        for (s = 1; s <= steps; s++)
        {
                double f = (double)s / (double)steps;
                long sx = (long)((double)lx64 + (double)dx * f + ((dx >= 0L) ? 0.5 : -0.5));
                long sy = (long)((double)ly64 + (double)dy * f + ((dy >= 0L) ? 0.5 : -0.5));
                int cx = (int)(sx >> 6), cy = (int)(sy >> 6);
                if (IsTileSolidForLightAt(cx, cy, sx, sy, lx64, ly64, px64, py64))
                {
                        boolean edge_open = false;
                        if ((sx & 63L) == 0L && cx > 0 &&
                            !IsTileSolidForLightAt(cx - 1, cy, sx - 1L, sy, lx64, ly64, px64, py64))
                                edge_open = true;
                        else if ((sy & 63L) == 0L && cy > 0 &&
                                 !IsTileSolidForLightAt(cx, cy - 1, sx, sy - 1L, lx64, ly64, px64, py64))
                                edge_open = true;
                        if (!edge_open)
                                return false;
                }
        }
        return true;
}

static long TrapIntervalClipMin (long a0, long a1, long b0, long b1, long *out0, long *out1)
{
        *out0 = (a0 > b0) ? a0 : b0;
        *out1 = (a1 < b1) ? a1 : b1;
        return (*out1 - *out0);
}

int GetTrapdoorTileBoxes (int tx, int ty, long *bx0, long *bx1, long *by0, long *by1)
{
        long x0 = (long)tx << TILESHIFT;
        long y0 = (long)ty << TILESHIFT;
        byte id;
        const trapdoorobj_t *td;
        if (tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
                return 0;
        id = trapdoor_map[tx][ty];
        if (id == 0 || id > (byte)trapdoornum)
        {
                bx0[0] = x0; bx1[0] = x0 + 65536L;
                by0[0] = y0; by1[0] = y0 + 65536L;
                return 1;
        }
        td = &trapdoorlist[id - 1];
        if (td->frac >= 65535)
                return 0;
        if (td->is_split)
        {
                long half = (long)(td->frac >> 1);
                if (half >= 32768L)
                        return 0;
                if (td->split_ns)
                {
                        bx0[0] = x0; bx1[0] = x0 + 65536L;
                        by0[0] = y0; by1[0] = y0 + 32768L - half;
                        bx0[1] = x0; bx1[1] = x0 + 65536L;
                        by0[1] = y0 + 32768L + half; by1[1] = y0 + 65536L;
                }
                else
                {
                        bx0[0] = x0; bx1[0] = x0 + 32768L - half;
                        by0[0] = y0; by1[0] = y0 + 65536L;
                        bx0[1] = x0 + 32768L + half; bx1[1] = x0 + 65536L;
                        by0[1] = y0; by1[1] = y0 + 65536L;
                }
                return 2;
        }
        {
                int span = (td->dir == 1 || td->dir == 3) ? ((int)td->x1 - (int)td->x0 + 1)
                                                          : ((int)td->y1 - (int)td->y0 + 1);
                long delta = (long)(((double)td->frac / 65535.0) * (double)span * 65536.0 + 0.5);
                long c0, c1;
                if (td->dir == 1 || td->dir == 3)
                {
                        long g0 = ((long)td->x0 << TILESHIFT) + ((td->dir == 1) ? delta : -delta);
                        long g1 = (((long)td->x1 + 1L) << TILESHIFT) + ((td->dir == 1) ? delta : -delta);
                        if (TrapIntervalClipMin(x0, x0 + 65536L, g0, g1, &c0, &c1) <= 0L)
                                return 0;
                        bx0[0] = c0; bx1[0] = c1;
                        by0[0] = y0; by1[0] = y0 + 65536L;
                }
                else
                {
                        long g0 = ((long)td->y0 << TILESHIFT) + ((td->dir == 2) ? delta : -delta);
                        long g1 = (((long)td->y1 + 1L) << TILESHIFT) + ((td->dir == 2) ? delta : -delta);
                        if (TrapIntervalClipMin(y0, y0 + 65536L, g0, g1, &c0, &c1) <= 0L)
                                return 0;
                        bx0[0] = x0; bx1[0] = x0 + 65536L;
                        by0[0] = c0; by1[0] = c1;
                }
                return 1;
        }
}

void GetTrapdoorTileUVOffset (int tx, int ty, long wx, long wy, long *out_dx, long *out_dy)
{
        byte id;
        const trapdoorobj_t *td;
        *out_dx = 0;
        *out_dy = 0;
        if (tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
                return;
        id = trapdoor_map[tx][ty];
        if (id == 0 || id > (byte)trapdoornum)
                return;
        td = &trapdoorlist[id - 1];
        if (td->frac == 0 || td->frac >= 65535)
                return;
        if (td->is_split)
        {
                long half = (long)(td->frac >> 1);
                if (td->split_ns)
                {
                        long cy = ((long)ty << TILESHIFT) + 32768L;
                        *out_dy = (wy < cy) ? half : -half;
                }
                else
                {
                        long cx = ((long)tx << TILESHIFT) + 32768L;
                        *out_dx = (wx < cx) ? half : -half;
                }
        }
        else
        {
                int span = (td->dir == 1 || td->dir == 3) ? ((int)td->x1 - (int)td->x0 + 1)
                                                          : ((int)td->y1 - (int)td->y0 + 1);
                long delta = (long)(((double)td->frac / 65535.0) * (double)span * 65536.0 + 0.5);
                switch (td->dir)
                {
                case 0: *out_dy = delta; break;
                case 1: *out_dx = -delta; break;
                case 2: *out_dy = -delta; break;
                case 3: *out_dx = delta; break;
                }
        }
}

void InitTrapdoors (void)
{
        static word bfs_q[MAPSIZE * MAPSIZE];
        static const int bdx[4] = { 0, 1, 0, -1 };
        static const int bdy[4] = { -1, 0, 1, 0 };
        int x, y;

        memset(trapdoorlist, 0, sizeof(trapdoorlist));
        memset(trapdoor_map, 0, sizeof(trapdoor_map));
        trapdoornum = 0;

        for (y = 0; y < mapheight; y++)
        {
                for (x = 0; x < mapwidth; x++)
                {
                        trapdoorobj_t *td;
                        byte dir, split;
                        short topz, best_topz;
                        int qh, qt, d;
                        boolean any_adj_up = false;
                        short best_adj_fz = 30000;

                        if (tilemap[x][y] != 0 || tileheight[x][y].special != CELL_TRAPDOOR || trapdoor_map[x][y] != 0)
                                continue;
                        if (trapdoornum >= MAXTRAPDOORS)
                                continue;

                        td = &trapdoorlist[trapdoornum];
                        dir = (byte)((tileheight[x][y].flags & TH_DIR_MASK) >> 1);
                        split = (byte)((tilefillet[x][y] & 0x10) ? 1 : 0);
                        topz = tileheight[x][y].sp_topz;
                        best_topz = topz;

                        td->x0 = (byte)x; td->y0 = (byte)y;
                        td->x1 = (byte)x; td->y1 = (byte)y;
                        td->dir = dir;
                        td->is_split = split;
                        td->split_ns = 0;
                        td->action = td_closed;
                        td->frac = 0;
                        td->ticcount = 0;
                        td->trigcount = 0;

                        if (split)
                        {
                                boolean w_x = (x > 0 && tilemap[x - 1][y] != 0 && !(tilemap[x - 1][y] & 0x80)) ||
                                              (x < mapwidth - 1 && tilemap[x + 1][y] != 0 && !(tilemap[x + 1][y] & 0x80));
                                boolean w_y = (y > 0 && tilemap[x][y - 1] != 0 && !(tilemap[x][y - 1] & 0x80)) ||
                                              (y < mapheight - 1 && tilemap[x][y + 1] != 0 && !(tilemap[x][y + 1] & 0x80));
                                if (w_y && !w_x)
                                        td->split_ns = 1;
                                td->topz = topz;
                                trapdoor_map[x][y] = (byte)(trapdoornum + 1);
                                trapdoornum++;
                                continue;
                        }

                        qh = 0; qt = 0;
                        bfs_q[qt++] = (word)((y << mapshift) + x);
                        trapdoor_map[x][y] = (byte)(trapdoornum + 1);
                        while (qh < qt)
                        {
                                int cur = (int)bfs_q[qh++];
                                int cx = cur & (mapwidth - 1);
                                int cy = cur >> mapshift;
                                word p2c = MAPSPOT(cx, cy, 2);
                                int sp_hc = ((p2c >> 6) & 3) | (((p2c >> 14) & 3) << 2);
                                if (tileheight[cx][cy].sp_topz > best_topz)
                                        best_topz = tileheight[cx][cy].sp_topz;
                                if ((byte)cx < td->x0) td->x0 = (byte)cx;
                                if ((byte)cx > td->x1) td->x1 = (byte)cx;
                                if ((byte)cy < td->y0) td->y0 = (byte)cy;
                                if ((byte)cy > td->y1) td->y1 = (byte)cy;
                                for (d = 0; d < 4; d++)
                                {
                                        int nx = cx + bdx[d], ny = cy + bdy[d];
                                        if (nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
                                                continue;
                                        if (tilemap[nx][ny] == 0 && tileheight[nx][ny].special == CELL_TRAPDOOR &&
                                            !(tilefillet[nx][ny] & 0x10) &&
                                            ((tileheight[nx][ny].flags & TH_DIR_MASK) >> 1) == dir &&
                                            trapdoor_map[nx][ny] == 0)
                                        {
                                                trapdoor_map[nx][ny] = (byte)(trapdoornum + 1);
                                                bfs_q[qt++] = (word)((ny << mapshift) + nx);
                                        }
                                        else if (sp_hc == 0 && tilemap[nx][ny] == 0 &&
                                                 tileheight[nx][ny].special != CELL_TRAPDOOR)
                                        {
                                                short nfz = tileheight[nx][ny].floorz;
                                                if (nfz > tileheight[cx][cy].floorz && (!any_adj_up || nfz < best_adj_fz))
                                                {
                                                        best_adj_fz = nfz;
                                                        any_adj_up = true;
                                                }
                                        }
                                }
                        }
                        if (any_adj_up && best_adj_fz > best_topz)
                                best_topz = best_adj_fz;
                        for (qh = 0; qh < qt; qh++)
                        {
                                int cur = (int)bfs_q[qh];
                                int cx = cur & (mapwidth - 1);
                                int cy = cur >> mapshift;
                                tileheight[cx][cy].sp_topz = best_topz;
                                if (tileheight[cx][cy].ceilz < best_topz + TILE_UNIT_HEIGHT &&
                                    !(tileheight[cx][cy].flags & TH_SKY))
                                        tileheight[cx][cy].ceilz = (short)(best_topz + TILE_UNIT_HEIGHT);
                        }
                        td->topz = best_topz;
                        trapdoornum++;
                }
        }
}
byte plat_fillet[MAPSIZE][MAPSIZE];
byte plat_bevel[MAPSIZE][MAPSIZE];
boolean area_has_lamp[NUMAREAS];
int area_floor_tex[NUMAREAS];
int area_dom_wall[NUMAREAS];
word tile_floor_pic[maparea];
word tile_ceil_pic[maparea];

static boolean IsWallSolidForHeight (int x, int y)
{
        byte t;
        if (x < 0 || x >= mapwidth || y < 0 || y >= mapheight)
                return true;
        t = tilemap[x][y];
        return (t != 0 && !(t & 0x80));
}

static boolean IsWallFaceSolidToward (int wx, int wy, int from_x, int from_y)
{
        byte t, sp, f;
        int dx, dy;
        if (wx < 0 || wx >= mapwidth || wy < 0 || wy >= mapheight)
                return true;
        t = tilemap[wx][wy];
        if (t == 0 || (t & 0x80))
                return false;
        sp = tileheight[wx][wy].special;
        if (sp == CELL_DIAG45)
        {
                f = tilefillet[wx][wy];
                dx = from_x - wx;
                dy = from_y - wy;
                if (dx == -1 && dy == 0) return ((f & (FILLET_NW | FILLET_SW)) != 0);
                if (dx ==  1 && dy == 0) return ((f & (FILLET_NE | FILLET_SE)) != 0);
                if (dx ==  0 && dy == -1) return ((f & (FILLET_NW | FILLET_NE)) != 0);
                if (dx ==  0 && dy ==  1) return ((f & (FILLET_SW | FILLET_SE)) != 0);
                return false;
        }
        return true;
}

static boolean IsTileOpenForSwing (int tx, int ty)
{
        if (tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
                return false;
        return (tilemap[tx][ty] == 0);
}

static boolean IsSwingOpenSideSafe (int ox, int oy, int perp_dx, int perp_dy, int fwd_dx, int fwd_dy, int hinge_dx, int hinge_dy)
{
        int fx = ox + fwd_dx, fy = oy + fwd_dy;
        int hx = ox + hinge_dx, hy = oy + hinge_dy;
        int ux = ox - hinge_dx, uy = oy - hinge_dy;
        (void)perp_dx;
        (void)perp_dy;
        if (!IsTileOpenForSwing(ox, oy))
                return false;
        /* Never swing into a 1-tile-wide corridor/pinch (opposite tile or free swing side blocked) */
        if (!IsTileOpenForSwing(fx, fy))
                return false;
        if (!IsTileOpenForSwing(ux, uy))
                return false;
        if (!IsTileOpenForSwing(fx - hinge_dx, fy - hinge_dy))
                return false;
        /* Hinge edge must not hit another door, nor block an open 1-tile corridor mouth behind the blade */
        if (hx < 0 || hx >= mapwidth || hy < 0 || hy >= mapheight || (tilemap[hx][hy] & 0x80))
                return false;
        if (tilemap[hx][hy] == 0 && !IsTileOpenForSwing(hx + fwd_dx, hy + fwd_dy))
                return false;
        return true;
}

static boolean DoorCanSwingAt (int x, int y, boolean vertical)
{
        if (vertical)
        {
                if (!(IsWallSolidForHeight(x, y - 1) && IsWallSolidForHeight(x, y + 1)))
                        return false;
                return IsSwingOpenSideSafe(x - 1, y, 0, -1, -1, 0, 0, 1) ||
                       IsSwingOpenSideSafe(x + 1, y, 0, -1,  1, 0, 0, 1);
        }
        if (!(IsWallSolidForHeight(x - 1, y) && IsWallSolidForHeight(x + 1, y)))
                return false;
        return IsSwingOpenSideSafe(x, y - 1, -1, 0, 0, -1, 1, 0) ||
               IsSwingOpenSideSafe(x, y + 1, -1, 0, 0,  1, 1, 0);
}

static word GetAreaAtTile (int x, int y)
{
        word a;
        if (x < 0 || x >= mapwidth || y < 0 || y >= mapheight)
                return 0;
        a = MAPSPOT(x, y, 0);
        return (a >= AREATILE && a < AREATILE + NUMAREAS) ? a : 0;
}

static void UnifyWallLineDoors (boolean vertical)
{
        int line_max = vertical ? mapwidth : mapheight;
        int pos_max = vertical ? mapheight : mapwidth;
        int line;

        for (line = 0; line < line_max; line++)
        {
                int pos = 0;
                while (pos < pos_max)
                {
                        int dx[64], dy[64];
                        word a1[64], a2[64];
                        byte used[64];
                        int cnt = 0;
                        int i, j;

                        while (pos < pos_max)
                        {
                                int tx = vertical ? line : pos;
                                int ty = vertical ? pos : line;
                                byte t = tilemap[tx][ty];
                                if (t != 0)
                                        break;
                                pos++;
                        }
                        while (pos < pos_max)
                        {
                                int tx = vertical ? line : pos;
                                int ty = vertical ? pos : line;
                                byte t = tilemap[tx][ty];
                                if (t == 0)
                                        break;
                                if ((t & 0x80) && cnt < 64)
                                {
                                        int dnum = t & 0x7f;
                                        if (doorobjlist[dnum].vertical == vertical &&
                                            doorobjlist[dnum].lock != dr_elevator)
                                        {
                                                dx[cnt] = tx;
                                                dy[cnt] = ty;
                                                a1[cnt] = vertical ? GetAreaAtTile(tx - 1, ty) : GetAreaAtTile(tx, ty - 1);
                                                a2[cnt] = vertical ? GetAreaAtTile(tx + 1, ty) : GetAreaAtTile(tx, ty + 1);
                                                used[cnt] = 0;
                                                cnt++;
                                        }
                                }
                                pos++;
                        }
                        for (i = 0; i < cnt; i++)
                        {
                                byte chosen;
                                boolean can_swing;
                                if (used[i])
                                        continue;
                                chosen = tileheight[dx[i]][dy[i]].special;
                                can_swing = DoorCanSwingAt(dx[i], dy[i], vertical);
                                used[i] = 1;
                                for (j = i + 1; j < cnt; j++)
                                {
                                        boolean share_area;
                                        if (used[j])
                                                continue;
                                        share_area =
                                                (a1[i] && (a1[j] == a1[i] || a2[j] == a1[i])) ||
                                                (a2[i] && (a1[j] == a2[i] || a2[j] == a2[i]));
                                        if (share_area)
                                        {
                                                used[j] = 1;
                                                if (!DoorCanSwingAt(dx[j], dy[j], vertical))
                                                        can_swing = false;
                                        }
                                }
                                if (chosen == CELL_DOOR_SWING && !can_swing)
                                        chosen = CELL_DOOR_SPLIT;
                                tileheight[dx[i]][dy[i]].special = chosen;
                                for (j = i + 1; j < cnt; j++)
                                {
                                        boolean share_area =
                                                (a1[i] && (a1[j] == a1[i] || a2[j] == a1[i])) ||
                                                (a2[i] && (a1[j] == a2[i] || a2[j] == a2[i]));
                                        if (share_area)
                                                tileheight[dx[j]][dy[j]].special = chosen;
                                }
                        }
                }
        }
}

word PlainWallTile (word wt)
{
        if (wt >= MAXWALLTILES)
                return 1;
        if (wt >= 64)
                return wt;
        switch (wt & 63)
        {
        case 3:  case 6:           return 1;
        case 4:                    return 2;
        case 7:                    return 5;
        case 9:  case 41:          return 8;
        case 10: case 11: case 23: return 12;
        case 14:                   return 15;
        case 18: case 38:          return 17;
        case 25:                   return 19;
        case 24: case 26: case 28: return 27;
        case 30: case 31: case 32: return 29;
        case 36: case 40:          return 34;
        case 37: case 39: case 43: return 35;
        case 47:                   return 42;
        case 52:                   return 13;
        default:                   return (wt & 63);
        }
}

static boolean IsFlatOpenPlat (int x, int y)
{
        byte sp;
        if (x < 0 || x >= mapwidth || y < 0 || y >= mapheight)
                return false;
        if (tilemap[x][y] != 0)
                return false;
        sp = tileheight[x][y].special;
        return (sp != CELL_STAIR1_4 && sp != CELL_STAIR_STEEP32 &&
                sp != CELL_STAIR_8 && sp != CELL_STAIR_CURVE &&
                sp != CELL_STAIR_SQ_CURVE && sp != CELL_SLOPE &&
                sp != CELL_BRIDGE && sp != CELL_TRAPDOOR);
}

static boolean IsPlatAnchor (int x, int y, short ref_fz)
{
        byte sp;
        short top_z;
        if (x < 0 || x >= mapwidth || y < 0 || y >= mapheight)
                return true;
        if (tilemap[x][y] != 0 && !(tilemap[x][y] & 0x80))
                return true;
        if (tilemap[x][y] != 0)
                return false;
        sp = tileheight[x][y].special;
        if (sp == CELL_STAIR1_4 || sp == CELL_STAIR_CURVE || sp == CELL_STAIR_SQ_CURVE)
                top_z = tileheight[x][y].floorz + (TILE_UNIT_HEIGHT / 2);
        else if (sp == CELL_STAIR_STEEP32 || sp == CELL_STAIR_8)
                top_z = tileheight[x][y].floorz + TILE_UNIT_HEIGHT;
        else if (sp == CELL_SLOPE)
                top_z = tileheight[x][y].floorz + ((tileheight[x][y].flags & (TH_SLOPE_UPPER | TH_SLOPE_FULL)) ? TILE_UNIT_HEIGHT : (TILE_UNIT_HEIGHT / 2));
        else
                top_z = tileheight[x][y].floorz;
        return (top_z >= ref_fz && tileheight[x][y].floorz <= ref_fz);
}

static void InitPlatformEdges (void)
{
        static const int cdx[4] = {-1, 1, -1, 1};
        static const int cdy[4] = {-1, -1, 1, 1};
        static const byte cbit[4] = {FILLET_NW, FILLET_NE, FILLET_SW, FILLET_SE};
        int x, y, c;

        for (x = 1; x < mapwidth - 1; x++)
        {
                for (y = 1; y < mapheight - 1; y++)
                {
                        short fz;
                        if (!IsFlatOpenPlat(x, y))
                                continue;
                        fz = tileheight[x][y].floorz;
                        for (c = 0; c < 4; c++)
                        {
                                int hx = x + cdx[c], vy = y + cdy[c];
                                int ox = x - cdx[c], oy = y - cdy[c];
                                // Concave platform corner: two exposed edges and diagonal share a higher flat floor
                                if (IsFlatOpenPlat(hx, y) && IsFlatOpenPlat(x, vy) && IsFlatOpenPlat(hx, vy) &&
                                    tileheight[hx][y].floorz > fz &&
                                    tileheight[x][vy].floorz == tileheight[hx][y].floorz &&
                                    tileheight[hx][vy].floorz == tileheight[hx][y].floorz &&
                                    IsFlatOpenPlat(ox, y) && IsFlatOpenPlat(x, oy) &&
                                    tileheight[ox][y].floorz <= fz && tileheight[x][oy].floorz <= fz)
                                {
                                        plat_fillet[x][y] |= cbit[c];
                                }
                                // Convex platform corner: two exposed edges and diagonal are lower flat floors,
                                // anchored on the opposite two sides
                                if (IsFlatOpenPlat(hx, y) && IsFlatOpenPlat(x, vy) && IsFlatOpenPlat(hx, vy) &&
                                    tileheight[hx][y].floorz < fz &&
                                    tileheight[x][vy].floorz < fz &&
                                    tileheight[hx][vy].floorz < fz &&
                                    IsPlatAnchor(ox, y, fz) && IsPlatAnchor(x, oy, fz))
                                {
                                        plat_bevel[x][y] |= cbit[c];
                                }
                        }
                }
        }
}

static byte base_tilemap[MAPSIZE][MAPSIZE];
static word base_bridge_posts[MAPSIZE][MAPSIZE];
static word base_walltex_map[MAPSIZE][MAPSIZE];
static word base_floor_tex_map[MAPSIZE][MAPSIZE];
static word base_ceil_tex_map[MAPSIZE][MAPSIZE];
static byte strip_plat_ceil[MAPSIZE][MAPSIZE];
static boolean base_has_snapshot = false;

static void SnapshotLevelForFloorMode (void)
{
        memcpy (base_tilemap, tilemap, sizeof(base_tilemap));
        memcpy (base_bridge_posts, bridge_posts, sizeof(base_bridge_posts));
        memcpy (base_walltex_map, walltex_map, sizeof(base_walltex_map));
        memcpy (base_floor_tex_map, floor_tex_map, sizeof(base_floor_tex_map));
        memcpy (base_ceil_tex_map, ceil_tex_map, sizeof(base_ceil_tex_map));
        base_has_snapshot = true;
}

static boolean IsStairOrSlopeSpecial (byte sp)
{
        return (sp == CELL_STAIR1_4 || sp == CELL_STAIR_STEEP32 ||
                sp == CELL_STAIR_8 || sp == CELL_STAIR_CURVE ||
                sp == CELL_STAIR_SQ_CURVE || sp == CELL_SLOPE);
}

static void GetStairSlopeZRange (int x, int y, short *out_minz, short *out_maxz)
{
        byte sp = tileheight[x][y].special;
        short fz = tileheight[x][y].floorz;
        short mn = fz, mx = fz;
        if (sp == CELL_STAIR1_4 || sp == CELL_STAIR_CURVE || sp == CELL_STAIR_SQ_CURVE)
                mx = (short)(fz + (TILE_UNIT_HEIGHT / 2));
        else if (sp == CELL_STAIR_STEEP32 || sp == CELL_STAIR_8)
                mx = (short)(fz + TILE_UNIT_HEIGHT);
        else if (sp == CELL_SLOPE)
        {
                if (tileheight[x][y].flags & TH_SLOPE_UPPER)
                {
                        mn = (short)(fz + (TILE_UNIT_HEIGHT / 2));
                        mx = (short)(fz + TILE_UNIT_HEIGHT);
                }
                else if (tileheight[x][y].flags & TH_SLOPE_FULL)
                        mx = (short)(fz + TILE_UNIT_HEIGHT);
                else
                        mx = (short)(fz + (TILE_UNIT_HEIGHT / 2));
        }
        *out_minz = mn;
        *out_maxz = mx;
}

static void ApplyFlatFloorModePass (void)
{
        static byte reach_elev[MAPSIZE][MAPSIZE];
        static byte vis_bfs[MAPSIZE][MAPSIZE];
        static byte sealed_mask[MAPSIZE][MAPSIZE];
        static byte orig_sp[MAPSIZE][MAPSIZE];
        static byte orig_f2[MAPSIZE][MAPSIZE];
        static byte orig_fillet[MAPSIZE][MAPSIZE];
        static short orig_fz[MAPSIZE][MAPSIZE];
        static short orig_cz[MAPSIZE][MAPSIZE];
        static short orig_topz[MAPSIZE][MAPSIZE];
        static short qx[MAPSIZE * MAPSIZE];
        static short qy[MAPSIZE * MAPSIZE];
        static short qmin[MAPSIZE * MAPSIZE];
        static short qmax[MAPSIZE * MAPSIZE];
        static const int cdx[4] = {-1, 1, 0, 0};
        static const int cdy[4] = {0, 0, -1, 1};
        int x, y, d;
        int qhead = 0, qtail = 0;
        int ptx = (player != NULL) ? (int)(player->x >> TILESHIFT) : -1;
        int pty = (player != NULL) ? (int)(player->y >> TILESHIFT) : -1;

        memset (reach_elev, 0, sizeof(reach_elev));
        memset (vis_bfs, 0, sizeof(vis_bfs));
        memset (sealed_mask, 0, sizeof(sealed_mask));
        memset (strip_plat_ceil, 0, sizeof(strip_plat_ceil));

        for (y = 0; y < mapheight; y++)
        {
                for (x = 0; x < mapwidth; x++)
                {
                        orig_sp[x][y] = tileheight[x][y].special;
                        orig_f2[x][y] = tileheight[x][y].flags2;
                        orig_fillet[x][y] = tilefillet[x][y];
                        orig_fz[x][y] = tileheight[x][y].floorz;
                        orig_cz[x][y] = tileheight[x][y].ceilz;
                        orig_topz[x][y] = tileheight[x][y].sp_topz;
                }
        }

        // 1. Seed BFS from all stairs and slopes to find attached elevated tunnels/paths
        for (y = 0; y < mapheight; y++)
        {
                for (x = 0; x < mapwidth; x++)
                {
                        byte sp = tileheight[x][y].special;
                        if (tilemap[x][y] == 0 && IsStairOrSlopeSpecial (sp))
                        {
                                short mn, mx;
                                GetStairSlopeZRange (x, y, &mn, &mx);
                                reach_elev[x][y] = 1;
                                vis_bfs[x][y] = 1;
                                if (qtail < MAPSIZE * MAPSIZE)
                                {
                                        qx[qtail] = (short)x;
                                        qy[qtail] = (short)y;
                                        qmin[qtail] = mn;
                                        qmax[qtail] = mx;
                                        qtail++;
                                }
                        }
                }
        }

        while (qhead < qtail)
        {
                int cx = qx[qhead];
                int cy = qy[qhead];
                short cmin = qmin[qhead];
                short cmax = qmax[qhead];
                qhead++;

                for (d = 0; d < 4; d++)
                {
                        int nx = cx + cdx[d];
                        int ny = cy + cdy[d];
                        byte nsp;
                        if (nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
                                continue;
                        if (vis_bfs[nx][ny])
                                continue;
                        if (tilemap[nx][ny] != 0 && !(tilemap[nx][ny] & 0x80))
                                continue;

                        nsp = tileheight[nx][ny].special;
                        if (tilemap[nx][ny] == 0 && IsStairOrSlopeSpecial (nsp))
                        {
                                short nmn, nmx;
                                GetStairSlopeZRange (nx, ny, &nmn, &nmx);
                                if (nmx >= cmin - MAX_STEP_UP && nmn <= cmax + MAX_STEP_UP)
                                {
                                        vis_bfs[nx][ny] = 1;
                                        reach_elev[nx][ny] = 1;
                                        if (qtail < MAPSIZE * MAPSIZE)
                                        {
                                                qx[qtail] = (short)nx;
                                                qy[qtail] = (short)ny;
                                                qmin[qtail] = nmn;
                                                qmax[qtail] = nmx;
                                                qtail++;
                                        }
                                }
                        }
                        else if (tilemap[nx][ny] == 0 && (nsp == CELL_BRIDGE || nsp == CELL_TRAPDOOR))
                        {
                                short btz = tileheight[nx][ny].sp_topz;
                                if (btz > 0 && btz >= cmin - MAX_STEP_UP && btz <= cmax + MAX_STEP_UP)
                                {
                                        vis_bfs[nx][ny] = 1;
                                        reach_elev[nx][ny] = 1;
                                        if (qtail < MAPSIZE * MAPSIZE)
                                        {
                                                qx[qtail] = (short)nx;
                                                qy[qtail] = (short)ny;
                                                qmin[qtail] = btz;
                                                qmax[qtail] = btz;
                                                qtail++;
                                        }
                                }
                        }
                        else
                        {
                                short nfz = tileheight[nx][ny].floorz;
                                if (nfz > 0 && nfz >= cmin - MAX_STEP_UP && nfz <= cmax + MAX_STEP_UP)
                                {
                                        vis_bfs[nx][ny] = 1;
                                        reach_elev[nx][ny] = 1;
                                        if (qtail < MAPSIZE * MAPSIZE)
                                        {
                                                qx[qtail] = (short)nx;
                                                qy[qtail] = (short)ny;
                                                qmin[qtail] = nfz;
                                                qmax[qtail] = nfz;
                                                qtail++;
                                        }
                                }
                        }
                }
        }

        // 2. Identify isolated upper windows/openings (+1/+2/+0.5 without stairs attached) and seal them
        memset (vis_bfs, 0, sizeof(vis_bfs));
        for (y = 0; y < mapheight; y++)
        {
                for (x = 0; x < mapwidth; x++)
                {
                        int comp_cnt = 0, ch = 0;
                        boolean touch_w = false, touch_e = false, touch_n = false, touch_s = false;
                        boolean has_player = false, has_door = false;
                        boolean wall_has_special = false, open_has_door_or_niche = false;
                        int open_side_mask = 0;
                        int wall_adj_total = 0;
                        if (vis_bfs[x][y] || reach_elev[x][y])
                                continue;
                        if (tilemap[x][y] != 0 && !(tilemap[x][y] & 0x80))
                                continue;
                        if (tileheight[x][y].floorz <= 0)
                                continue;

                        vis_bfs[x][y] = 1;
                        qx[comp_cnt] = (short)x;
                        qy[comp_cnt] = (short)y;
                        comp_cnt++;

                        while (ch < comp_cnt)
                        {
                                int cx = qx[ch], cy = qy[ch];
                                ch++;
                                if (cx == ptx && cy == pty)
                                        has_player = true;
                                if (tilemap[cx][cy] & 0x80)
                                        has_door = true;
                                for (d = 0; d < 4; d++)
                                {
                                        int nx = cx + cdx[d], ny = cy + cdy[d];
                                        boolean is_sol;
                                        if (nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
                                        {
                                                is_sol = true;
                                        }
                                        else
                                        {
                                                is_sol = (tilemap[nx][ny] != 0 && !(tilemap[nx][ny] & 0x80));
                                        }
                                        if (is_sol)
                                        {
                                                wall_adj_total++;
                                                if (d == 0) touch_w = true;
                                                else if (d == 1) touch_e = true;
                                                else if (d == 2) touch_n = true;
                                                else touch_s = true;
                                                if (nx >= 0 && nx < mapwidth && ny >= 0 && ny < mapheight &&
                                                    tileheight[nx][ny].special == CELL_WALL_NICHE)
                                                        wall_has_special = true;
                                        }
                                        else if (!vis_bfs[nx][ny] && !reach_elev[nx][ny] &&
                                                 tileheight[nx][ny].floorz > 0)
                                        {
                                                vis_bfs[nx][ny] = 1;
                                                if (comp_cnt < MAPSIZE * MAPSIZE)
                                                {
                                                        qx[comp_cnt] = (short)nx;
                                                        qy[comp_cnt] = (short)ny;
                                                        comp_cnt++;
                                                }
                                        }
                                        else if (nx >= 0 && nx < mapwidth && ny >= 0 && ny < mapheight)
                                        {
                                                open_side_mask |= (1 << d);
                                                if ((tilemap[nx][ny] & 0x80) || tileheight[nx][ny].floorz > 0)
                                                        open_has_door_or_niche = true;
                                        }
                                }
                        }

                        {
                                boolean is_one_side_niche =
                                        (!has_door && !wall_has_special && !open_has_door_or_niche &&
                                         (open_side_mask == 1 || open_side_mask == 2 ||
                                          open_side_mask == 4 || open_side_mask == 8));
                                if (!has_player && !is_one_side_niche &&
                                    ((touch_w && touch_e) || (touch_n && touch_s) ||
                                     has_door || (comp_cnt == 1 && wall_adj_total >= 2)))
                                {
                                        int k;
                                        for (k = 0; k < comp_cnt; k++)
                                                sealed_mask[qx[k]][qy[k]] = 1;
                                }
                        }
                }
        }

        // Propagate neighboring wall texture into sealed upper windows
        {
                int pass;
                for (pass = 0; pass < 4; pass++)
                {
                        boolean any_left = false;
                        for (y = 0; y < mapheight; y++)
                        {
                                for (x = 0; x < mapwidth; x++)
                                {
                                        byte w_tile = 0;
                                        word w_tex = 0;
                                        if (!sealed_mask[x][y] || (tilemap[x][y] != 0 && !(tilemap[x][y] & 0x80)))
                                                continue;
                                        for (d = 0; d < 4; d++)
                                        {
                                                int nx = x + cdx[d], ny = y + cdy[d];
                                                if (nx >= 0 && nx < mapwidth && ny >= 0 && ny < mapheight &&
                                                    tilemap[nx][ny] != 0 && !(tilemap[nx][ny] & 0x80) && tilemap[nx][ny] != 64)
                                                {
                                                        w_tile = tilemap[nx][ny];
                                                        w_tex = walltex_map[nx][ny];
                                                        break;
                                                }
                                        }
                                        if (w_tile == 0 && pass == 3)
                                        {
                                                word atile = MAPSPOT(x, y, 0);
                                                int dw = (atile >= AREATILE && atile < AREATILE + NUMAREAS)
                                                         ? area_dom_wall[atile - AREATILE] : 1;
                                                w_tile = (byte)(dw > 0 ? dw : 1);
                                        }
                                        if (w_tile != 0)
                                        {
                                                tilemap[x][y] = w_tile;
                                                walltex_map[x][y] = w_tex;
                                                actorat[x][y] = (objtype *)(unsigned long)w_tile;
                                                tileheight[x][y].special = CELL_NORMAL;
                                                tileheight[x][y].flags = 0;
                                                tileheight[x][y].flags2 = 0;
                                                tileheight[x][y].floorz = 0;
                                                tileheight[x][y].sp_topz = TILE_UNIT_HEIGHT * 4;
                                                tilefillet[x][y] = 0;
                                                plat_fillet[x][y] = 0;
                                                plat_bevel[x][y] = 0;
                                        }
                                        else
                                                any_left = true;
                                }
                        }
                        if (!any_left)
                                break;
                }
        }

        // 3. Remove stairs, slopes, bridges, trapdoors, and flatten all remaining floor heights to level 0
        for (y = 0; y < mapheight; y++)
        {
                for (x = 0; x < mapwidth; x++)
                {
                        byte sp = tileheight[x][y].special;
                        if (sp == CELL_BRIDGE || sp == CELL_TRAPDOOR ||
                            (sp == CELL_QUARTERBOX && (orig_fillet[x][y] & 0x60) && !(orig_f2[x][y] & TH2_HANGING)))
                                strip_plat_ceil[x][y] = 1;
                        if (IsStairOrSlopeSpecial (sp) || sp == CELL_BRIDGE || sp == CELL_TRAPDOOR)
                        {
                                tileheight[x][y].special = CELL_NORMAL;
                                tileheight[x][y].flags &= ~(TH_SLOPE_UPPER | TH_SLOPE_CEIL | TH_SLOPE_FULL);
                                tilefillet[x][y] = 0;
                                bridge_posts[x][y] = 0;
                                trapdoor_map[x][y] = 0;
                                if (tilemap[x][y] == 0 && (unsigned long)actorat[x][y] < 256UL)
                                        actorat[x][y] = NULL;
                        }
                        tileheight[x][y].floorz = 0;
                        tileheight[x][y].flags &= ~TH_SLOPE_CEIL;
                        tileheight[x][y].flags2 &= ~(TH2_HANGING | TH2_OFFSET32 | TH2_OFFSET64 |
                                                     TH2_BRIDGE_COL32 | TH2_BRIDGE_COL16 |
                                                     TH2_BRIDGE_SQ16 | TH2_BRIDGE_SQ32);
                        plat_fillet[x][y] = 0;
                        plat_bevel[x][y] = 0;

                        if (tilemap[x][y] != 0 && !(tilemap[x][y] & 0x80))
                        {
                                if (tileheight[x][y].special == CELL_WALL_NICHE)
                                {
                                        static const int ndx[4] = {0, 1, 0, -1};
                                        static const int ndy[4] = {-1, 0, 1, 0};
                                        int ndir = (tileheight[x][y].flags & TH_DIR_MASK) >> 1;
                                        int fx = x + ndx[ndir], fy = y + ndy[ndir];
                                        boolean front_ok = (fx >= 0 && fx < mapwidth && fy >= 0 && fy < mapheight &&
                                                            tilemap[fx][fy] == 0 && !sealed_mask[fx][fy]);
                                        if (!front_ok)
                                        {
                                                tileheight[x][y].special = CELL_NORMAL;
                                                tileheight[x][y].ceilz = (opt_floor_mode == 0) ? TILE_UNIT_HEIGHT : FLOORHIGH_CEILZ;
                                                tileheight[x][y].flags &= ~(TH_ARCH_CUTOUT | TH_SKY | TH_SLOPE_CEIL);
                                                tileheight[x][y].sp_topz = TILE_UNIT_HEIGHT * 4;
                                        }
                                        else
                                        {
                                                short rel_cz = (short)(orig_cz[x][y] - orig_fz[x][y]);
                                                if (rel_cz <= 0 || rel_cz > TILE_UNIT_HEIGHT)
                                                        rel_cz = TILE_UNIT_HEIGHT;
                                                if (opt_floor_mode == 0)
                                                {
                                                        tileheight[x][y].ceilz = (rel_cz < TILE_UNIT_HEIGHT) ? rel_cz : TILE_UNIT_HEIGHT;
                                                        tileheight[x][y].flags &= ~(TH_ARCH_CUTOUT | TH_SKY | TH_SLOPE_CEIL);
                                                        tileheight[x][y].sp_topz = TILE_UNIT_HEIGHT * 4;
                                                }
                                                else
                                                {
                                                        tileheight[x][y].ceilz = rel_cz;
                                                        if (tileheight[x][y].sp_topz > FLOORHIGH_CEILZ)
                                                                tileheight[x][y].sp_topz = FLOORHIGH_CEILZ;
                                                }
                                        }
                                }
                                else if (opt_floor_mode == 0)
                                {
                                        tileheight[x][y].ceilz = TILE_UNIT_HEIGHT;
                                        tileheight[x][y].flags &= ~(TH_ARCH_CUTOUT | TH_SKY | TH_SLOPE_CEIL);
                                        tileheight[x][y].sp_topz = TILE_UNIT_HEIGHT * 4;
                                }
                                else
                                {
                                        tileheight[x][y].ceilz = FLOORHIGH_CEILZ;
                                        tileheight[x][y].sp_topz = TILE_UNIT_HEIGHT * 4;
                                }
                        }
                        else if (opt_floor_mode == 0)
                        {
                                tileheight[x][y].ceilz = TILE_UNIT_HEIGHT;
                                tileheight[x][y].flags &= ~(TH_ARCH_CUTOUT | TH_SKY | TH_SLOPE_CEIL);
                                tileheight[x][y].sp_topz = TILE_UNIT_HEIGHT;
                        }
                }
        }

        // 4. In FloorHigh mode (opt_floor_mode == 1), set level-0 open rooms to 1.5x (96)
        // and keep 1-tile corridors / archways / doors at 64 + TH_ARCH_CUTOUT so arches peak at 96.
        if (opt_floor_mode == 1)
        {
                for (y = 0; y < mapheight; y++)
                {
                        for (x = 0; x < mapwidth; x++)
                        {
                                boolean w_sol, e_sol, n_sol, s_sol, is_corr;
                                byte sp = tileheight[x][y].special;
                                if (tilemap[x][y] != 0 && !(tilemap[x][y] & 0x80))
                                        continue;
                                if (tilemap[x][y] & 0x80)
                                {
                                        tileheight[x][y].ceilz = TILE_UNIT_HEIGHT;
                                        tileheight[x][y].flags = (byte)((tileheight[x][y].flags & ~TH_SKY) | TH_ARCH_CUTOUT | TH_NO_VAULT);
                                        tileheight[x][y].sp_topz = TILE_UNIT_HEIGHT;
                                        continue;
                                }
                                w_sol = IsWallSolidForHeight (x - 1, y);
                                e_sol = IsWallSolidForHeight (x + 1, y);
                                n_sol = IsWallSolidForHeight (x, y - 1);
                                s_sol = IsWallSolidForHeight (x, y + 1);
                                is_corr = ((w_sol && e_sol) || (n_sol && s_sol));
                                if (!(tileheight[x][y].flags & TH_SKY) &&
                                    (is_corr || (tileheight[x][y].flags & TH_ARCH_CUTOUT) ||
                                     sp == CELL_ARCHWAY || sp == CELL_NICCHIA || sp == CELL_FILL180 ||
                                     sp == CELL_GROIN_VAULT))
                                {
                                        tileheight[x][y].ceilz = TILE_UNIT_HEIGHT;
                                        tileheight[x][y].flags |= TH_ARCH_CUTOUT;
                                        tileheight[x][y].sp_topz = (sp == CELL_GROIN_VAULT) ? FLOORHIGH_CEILZ : TILE_UNIT_HEIGHT;
                                }
                                else
                                {
                                        tileheight[x][y].ceilz = FLOORHIGH_CEILZ;
                                        tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        tileheight[x][y].sp_topz = FLOORHIGH_CEILZ;
                                }
                        }
                }

                // Auto-detect "+" cross intersections of two 1-tile arched corridors -> CELL_GROIN_VAULT
                for (y = 1; y < mapheight - 1; y++)
                {
                        for (x = 1; x < mapwidth - 1; x++)
                        {
                                word p1 = MAPSPOT(x, y, 1);
                                int oid = (p1 & 0x8000) ? (p1 & 0x01FF) : 0;
                                boolean has_ew_arch, has_ns_arch;
                                if (tilemap[x][y] != 0 || tileheight[x][y].special != CELL_NORMAL ||
                                    (tileheight[x][y].flags & TH_SKY) || oid == 320)
                                        continue;
                                if (IsWallSolidForHeight (x - 1, y) || IsWallSolidForHeight (x + 1, y) ||
                                    IsWallSolidForHeight (x, y - 1) || IsWallSolidForHeight (x, y + 1))
                                        continue;
                                if (!IsWallSolidForHeight (x - 1, y - 1) || !IsWallSolidForHeight (x + 1, y - 1) ||
                                    !IsWallSolidForHeight (x - 1, y + 1) || !IsWallSolidForHeight (x + 1, y + 1))
                                        continue;
                                has_ew_arch = ((tileheight[x - 1][y].flags & TH_ARCH_CUTOUT) != 0) ||
                                              ((tileheight[x + 1][y].flags & TH_ARCH_CUTOUT) != 0);
                                has_ns_arch = ((tileheight[x][y - 1].flags & TH_ARCH_CUTOUT) != 0) ||
                                              ((tileheight[x][y + 1].flags & TH_ARCH_CUTOUT) != 0);
                                if (has_ew_arch && has_ns_arch)
                                {
                                        tileheight[x][y].special = CELL_GROIN_VAULT;
                                        tileheight[x][y].ceilz = TILE_UNIT_HEIGHT;
                                        tileheight[x][y].sp_topz = FLOORHIGH_CEILZ;
                                        tileheight[x][y].flags |= TH_ARCH_CUTOUT;
                                }
                        }
                }

                // Disable Volta / Slate on lowered ceiling cells directly fronting/underneath an arched door
                for (y = 0; y < mapheight; y++)
                {
                        for (x = 0; x < mapwidth; x++)
                        {
                                if ((tilemap[x][y] & 0x80) && (tileheight[x][y].flags & TH_ARCH_CUTOUT))
                                {
                                        tileheight[x][y].flags |= TH_NO_VAULT;
                                        for (d = 0; d < 4; d++)
                                        {
                                                int nx = x + cdx[d], ny = y + cdy[d];
                                                if (nx >= 0 && nx < mapwidth && ny >= 0 && ny < mapheight &&
                                                    tilemap[nx][ny] == 0 &&
                                                    tileheight[nx][ny].ceilz <= tileheight[x][y].ceilz + (TILE_UNIT_HEIGHT / 2))
                                                {
                                                        tileheight[nx][ny].flags |= TH_NO_VAULT;
                                                }
                                        }
                                }
                        }
                }
        }

        // 5. Preserve ceiling-attached elements (beams/trims, including < half-height) with headroom >= MIN_HEADROOM,
        // and lower grounded low pedestals/quarter-columns (<= 32) to 16 units so player can walk under high beams & over low bases.
        for (y = 0; y < mapheight; y++)
        {
                for (x = 0; x < mapwidth; x++)
                {
                        byte sp = tileheight[x][y].special;
                        byte osp = orig_sp[x][y];
                        byte of2 = orig_f2[x][y];
                        short ofz = orig_fz[x][y];
                        short ocz = orig_cz[x][y];
                        short otop = orig_topz[x][y];
                        short new_cz = tileheight[x][y].ceilz;
                        boolean is_arch_shape;

                        if (tilemap[x][y] != 0 || sealed_mask[x][y])
                                continue;

                        if (osp == CELL_GROIN_VAULT)
                        {
                                if (of2 & TH2_HANGING)
                                {
                                        short orig_span = (otop > ocz) ? (short)(otop - ocz) : (short)(TILE_UNIT_HEIGHT / 2);
                                        short room_cz = (opt_floor_mode == 1) ? FLOORHIGH_CEILZ : TILE_UNIT_HEIGHT;
                                        short spr_z = (short)(room_cz - orig_span);
                                        if (spr_z < MIN_HEADROOM)
                                                spr_z = MIN_HEADROOM;
                                        if (spr_z > room_cz)
                                                spr_z = room_cz;
                                        tileheight[x][y].special = CELL_GROIN_VAULT;
                                        tileheight[x][y].flags |= TH_ARCH_CUTOUT;
                                        tileheight[x][y].flags2 |= TH2_HANGING;
                                        tileheight[x][y].ceilz = spr_z;
                                        tileheight[x][y].sp_topz = room_cz;
                                }
                                else if (opt_floor_mode == 0)
                                {
                                        tileheight[x][y].special = CELL_NORMAL;
                                        tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        tileheight[x][y].ceilz = TILE_UNIT_HEIGHT;
                                        tileheight[x][y].sp_topz = TILE_UNIT_HEIGHT;
                                }
                                else
                                {
                                        tileheight[x][y].special = CELL_GROIN_VAULT;
                                        tileheight[x][y].flags |= TH_ARCH_CUTOUT;
                                        tileheight[x][y].ceilz = TILE_UNIT_HEIGHT;
                                        tileheight[x][y].sp_topz = FLOORHIGH_CEILZ;
                                }
                                continue;
                        }

                        is_arch_shape = (sp == CELL_QUARTERCOL || sp == CELL_QUARTERBOX ||
                                         sp == CELL_SMALLBOX  || sp == CELL_OPEN_PILLAR ||
                                         sp == CELL_CONCAVE32 || sp == CELL_PANEL ||
                                         sp == CELL_FLOOR_SPRITE || sp == CELL_FILL90 ||
                                         sp == CELL_FULL90 || sp == CELL_FILL180);
                        if (!is_arch_shape)
                                continue;

                        if (of2 & TH2_HANGING)
                        {
                                if (osp == CELL_FLOOR_SPRITE)
                                {
                                        short thick = (of2 & TH2_FSPR_THICK) ? 4 : 0;
                                        tileheight[x][y].flags2 |= TH2_HANGING;
                                        tileheight[x][y].sp_topz = (short)(new_cz - thick);
                                }
                                else
                                {
                                        short orig_thick = (ocz > otop) ? (short)(ocz - otop) : (TILE_UNIT_HEIGHT / 2);
                                        short bot = (short)(new_cz - orig_thick);
                                        if (bot < MIN_HEADROOM)
                                                bot = MIN_HEADROOM;
                                        if (bot > new_cz)
                                                bot = new_cz;
                                        tileheight[x][y].flags2 |= TH2_HANGING;
                                        tileheight[x][y].sp_topz = bot;
                                }
                        }
                        else if ((of2 & (TH2_OFFSET32 | TH2_OFFSET64)) ||
                                 (osp == CELL_QUARTERBOX && (orig_fillet[x][y] & 0x60) && otop > ofz + (TILE_UNIT_HEIGHT / 2)))
                        {
                                short off_z = (of2 & TH2_OFFSET64)
                                              ? TILE_UNIT_HEIGHT
                                              : ((of2 & TH2_OFFSET32)
                                                 ? (TILE_UNIT_HEIGHT / 2)
                                                 : ((osp == CELL_QUARTERBOX && (orig_fillet[x][y] & 0x60))
                                                    ? (short)(otop - (TILE_UNIT_HEIGHT / 2) - ofz) : 0));
                                short obot = (short)(ofz + off_z);
                                short othick = (otop > obot) ? (short)(otop - obot) : (TILE_UNIT_HEIGHT / 2);
                                if (obot >= ofz + (TILE_UNIT_HEIGHT / 2))
                                {
                                        short bot = (short)(new_cz - othick);
                                        if (bot < MIN_HEADROOM)
                                                bot = MIN_HEADROOM;
                                        if (bot > new_cz)
                                                bot = new_cz;
                                        tileheight[x][y].flags2 |= TH2_HANGING;
                                        tileheight[x][y].sp_topz = bot;
                                        strip_plat_ceil[x][y] = 0;
                                }
                                else if (sp == CELL_QUARTERCOL || sp == CELL_QUARTERBOX ||
                                         sp == CELL_SMALLBOX || sp == CELL_OPEN_PILLAR || sp == CELL_CONCAVE32)
                                {
                                        tileheight[x][y].sp_topz = MAX_STEP_UP;
                                }
                        }
                        else if (otop > ofz && otop <= ofz + (TILE_UNIT_HEIGHT / 2))
                        {
                                if (sp == CELL_QUARTERCOL || sp == CELL_QUARTERBOX ||
                                    sp == CELL_SMALLBOX || sp == CELL_OPEN_PILLAR || sp == CELL_CONCAVE32)
                                {
                                        short low_h = (short)(otop - ofz);
                                        if (low_h > MAX_STEP_UP)
                                                low_h = MAX_STEP_UP;
                                        tileheight[x][y].sp_topz = low_h;
                                }
                                else if (sp == CELL_FLOOR_SPRITE)
                                {
                                        short thick = (of2 & TH2_FSPR_THICK) ? 4 : 0;
                                        tileheight[x][y].sp_topz = thick;
                                }
                        }
                }
        }

        // Keep partial-height architectural rendering/collision active in both OFF and FloorHigh
        opt_high_ceil = true;
}

void RebuildLevelForFloorMode (void)
{
        int x, y;
        if (!base_has_snapshot)
                return;

        for (y = 0; y < mapheight; y++)
        {
                for (x = 0; x < mapwidth; x++)
                {
                        byte t = base_tilemap[x][y];
                        tilemap[x][y] = t;
                        bridge_posts[x][y] = base_bridge_posts[x][y];
                        walltex_map[x][y] = base_walltex_map[x][y];
                        floor_tex_map[x][y] = base_floor_tex_map[x][y];
                        ceil_tex_map[x][y] = base_ceil_tex_map[x][y];
                        if ((unsigned long)actorat[x][y] < 256UL)
                                actorat[x][y] = (t != 0) ? (objtype *)(unsigned long)t : NULL;
                }
        }

        InitTileHeights ();
        if (player != NULL)
        {
                player->z = opt_high_ceil
                            ? GetPointTileFloorZ (player->tilex, player->tiley, player->x, player->y)
                            : 0;
                player->vz = 0;
        }
}

static boolean IsToroidalArmOk (int x, int y, int dx, int dy, int side_dx, int side_dy)
{
        int x1 = x + dx, y1 = y + dy;
        int x2, y2;
        if (x1 < 0 || x1 >= mapwidth || y1 < 0 || y1 >= mapheight)
                return false;
        if (IsWallSolidForHeight(x1, y1))
                return false;
        if (!IsWallSolidForHeight(x1 + side_dx, y1 + side_dy))
                return false;
        /* Allow toroidal elbow vault when the arm ends at a door, or enters a corridor/turn cell (ceilz == 64) */
        if ((tilemap[x1][y1] & 0x80) || tileheight[x1][y1].ceilz == TILE_UNIT_HEIGHT)
                return true;
        x2 = x1 + dx;
        y2 = y1 + dy;
        if (x2 < 0 || x2 >= mapwidth || y2 < 0 || y2 >= mapheight)
                return false;
        if (IsWallSolidForHeight(x2, y2))
                return false;
        return IsWallSolidForHeight(x2 + side_dx, y2 + side_dy);
}

static void RegisterCompiledPointLight (int ref_tx, int ref_ty, long lx, long ly, byte eff_anc, short wz)
{
        pointlight_t *pl;
        int ow_l = 0, ow_r = 0, oh_u = 0, oh_d = 0, k, dx, dy;
        long x64 = lx >> 10;
        long y64 = ly >> 10;

        if (point_light_cnt >= MAX_POINT_LIGHTS)
                return;
        if ((unsigned)ref_tx >= (unsigned)mapwidth || (unsigned)ref_ty >= (unsigned)mapheight)
                return;

        for (k = 0; k < point_light_cnt; k++)
        {
                long adx = point_lights[k].x64 - x64;
                long ady = point_lights[k].y64 - y64;
                if (adx < 0) adx = -adx;
                if (ady < 0) ady = -ady;
                if (adx <= 24L && ady <= 24L)
                        return;
        }

        pl = &point_lights[point_light_cnt++];
        pl->wx = lx;
        pl->wy = ly;
        pl->x64 = x64;
        pl->y64 = y64;
        pl->wz = wz;
        pl->tx = (byte)ref_tx;
        pl->ty = (byte)ref_ty;
        pl->anchor = eff_anc;

        for (k = 1; k <= 5 && ref_tx - k >= 0 && (tilemap[ref_tx - k][ref_ty] == 0 || (tilemap[ref_tx - k][ref_ty] & 0x80)); k++) ow_l++;
        for (k = 1; k <= 5 && ref_tx + k < mapwidth && (tilemap[ref_tx + k][ref_ty] == 0 || (tilemap[ref_tx + k][ref_ty] & 0x80)); k++) ow_r++;
        for (k = 1; k <= 5 && ref_ty - k >= 0 && (tilemap[ref_tx][ref_ty - k] == 0 || (tilemap[ref_tx][ref_ty - k] & 0x80)); k++) oh_u++;
        for (k = 1; k <= 5 && ref_ty + k < mapheight && (tilemap[ref_tx][ref_ty + k] == 0 || (tilemap[ref_tx][ref_ty + k] & 0x80)); k++) oh_d++;
        pl->is_enclosed = ((1 + ow_l + ow_r) <= 3 || (1 + oh_u + oh_d) <= 3) ? 1 : 0;
        memset(pl->reach, 0, sizeof(pl->reach));

        for (dy = -2; dy <= 2; dy++)
        {
                for (dx = -2; dx <= 2; dx++)
                {
                        int nx = ref_tx + dx, ny = ref_ty + dy;
                        long tx0, tx1, ty0, ty1, px, py;
                        long dx_min, dy_min;
                        boolean reach_ok = false;
                        if (nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
                                continue;
                        dx_min = (pl->x64 < ((long)nx << 6)) ? (((long)nx << 6) - pl->x64)
                                 : ((pl->x64 > ((long)(nx + 1) << 6) - 1L) ? (pl->x64 - ((long)(nx + 1) << 6) + 1L) : 0L);
                        dy_min = (pl->y64 < ((long)ny << 6)) ? (((long)ny << 6) - pl->y64)
                                 : ((pl->y64 > ((long)(ny + 1) << 6) - 1L) ? (pl->y64 - ((long)(ny + 1) << 6) + 1L) : 0L);
                        if (dx_min * dx_min + dy_min * dy_min > 9216L)
                                continue;
                        tx0 = ((long)nx << 6) + 2L;
                        tx1 = ((long)(nx + 1) << 6) - 2L;
                        ty0 = ((long)ny << 6) + 2L;
                        ty1 = ((long)(ny + 1) << 6) - 2L;
                        if (tileheight[nx][ny].special == CELL_WALL_NICHE)
                        {
                                int nd = (tileheight[nx][ny].flags & TH_DIR_MASK) >> 1;
                                px = ((long)nx << 6) + ((nd == 1) ? 48L : ((nd == 3) ? 16L : 32L));
                                py = ((long)ny << 6) + ((nd == 2) ? 48L : ((nd == 0) ? 16L : 32L));
                                reach_ok = IsPointLightVisible2D(ref_tx, ref_ty, pl->x64, pl->y64, px, py);
                        }
                        else
                        {
                                px = (pl->x64 < tx0) ? tx0 : ((pl->x64 > tx1) ? tx1 : pl->x64);
                                py = (pl->y64 < ty0) ? ty0 : ((pl->y64 > ty1) ? ty1 : pl->y64);
                                if (nx == ref_tx && ny == ref_ty)
                                        reach_ok = true;
                                else
                                {
                                        long cx64 = ((long)nx << 6) + 32L;
                                        long cy64 = ((long)ny << 6) + 32L;
                                        reach_ok = IsPointLightVisible2D(ref_tx, ref_ty, pl->x64, pl->y64, px, py) ||
                                                   IsPointLightVisible2D(ref_tx, ref_ty, pl->x64, pl->y64, cx64, cy64);
                                }
                        }
                        if (reach_ok)
                        {
                                boolean clear_rect = true;
                                int xlo = (ref_tx < nx) ? ref_tx : nx;
                                int xhi = (ref_tx > nx) ? ref_tx : nx;
                                int ylo = (ref_ty < ny) ? ref_ty : ny;
                                int yhi = (ref_ty > ny) ? ref_ty : ny;
                                int rx, ry;
                                for (ry = ylo; ry <= yhi && clear_rect; ry++)
                                {
                                        for (rx = xlo; rx <= xhi; rx++)
                                        {
                                                byte rtm = tilemap[rx][ry];
                                                if (rtm != 0 && !(rtm & 0x80))
                                                {
                                                        clear_rect = false;
                                                        break;
                                                }
                                        }
                                }
                                {
                                        byte rval = clear_rect ? 1 : 2;
                                        byte cnt = tile_light_cnt[nx][ny];
                                        byte lidx = (byte)(point_light_cnt - 1);
                                        pl->reach[dy + 2][dx + 2] = rval;
                                        light_tile_mask[nx][ny] = 1;
                                        if (rval == 2 &&
                                            (nx != (int)pl->tx || ny != (int)pl->ty ||
                                             tileheight[nx][ny].special == CELL_WALL_NICHE ||
                                             tileheight[nx][ny].special == CELL_DIAG45))
                                        {
                                                tile_light_rval2[nx][ny] = 1;
                                        }
                                        if (cnt < MAX_TILE_LIGHTS)
                                        {
                                                tile_light_ids[nx][ny][cnt] = lidx;
                                                tile_light_cnt[nx][ny] = (byte)(cnt + 1);
                                        }
                                        else
                                        {
                                                tile_light_cnt[nx][ny] = 255;
                                                tile_light_rval2[nx][ny] = 1;
                                        }
                                }
                        }
                }
        }
}

void InitTileHeights (void)
{
        int x, y;
        int niche_idx = 0;
        boolean is_corridor;
        statobj_t *stat;
        struct {
                word area;
                byte back_tex;
                byte smin;
                byte smax;
                byte special;
        } niche_groups[128];
        int num_niche_groups = 0;

        Draw_InvalidateLevelCache ();

        {
                boolean any_lamp = false;
                for (x = 0; x < NUMAREAS; x++)
                        area_has_lamp[x] = false;

                for (stat = &statobjlist[0]; stat < laststatobj; stat++)
                {
                        if (stat->shapenum == SPR_STAT_3 ||
                            stat->shapenum == SPR_STAT_4 ||
                            stat->shapenum == SPR_STAT_14
#ifdef SPEAR
                            || stat->shapenum == SPR_STAT_40
#endif
                           )
                        {
                                word atile = MAPSPOT(stat->tilex, stat->tiley, 0);
                                if (atile >= AREATILE && atile < AREATILE + NUMAREAS)
                                {
                                        area_has_lamp[atile - AREATILE] = true;
                                        any_lamp = true;
                                }
                        }
                }
                if (!any_lamp)
                {
                        for (x = 0; x < NUMAREAS; x++)
                                area_has_lamp[x] = true;
                }
        }

        any_floor_sprites = 0;
        point_light_cnt = 0;
        memset(strip_plat_ceil, 0, sizeof(strip_plat_ceil));
        memset(light_tile_mask, 0, sizeof(light_tile_mask));
        memset(tile_light_cnt, 0, sizeof(tile_light_cnt));
        memset(tile_light_rval2, 0, sizeof(tile_light_rval2));
        memset(corr_side_tex, 0, sizeof(corr_side_tex));
        memset (door_unopenable, 0, sizeof(door_unopenable));
        memset (door_hazard, 0, sizeof(door_hazard));
        memset (door_hazard_dmg, 0, sizeof(door_hazard_dmg));
        memset (door_trap_hold, 0, sizeof(door_trap_hold));
        memset (door_hazard_disarmed, 0, sizeof(door_hazard_disarmed));
        for (x = 0; x < mapwidth; x++)
        {
                for (y = 0; y < mapheight; y++)
                {
                        tileheight[x][y].floorz = 0;
                        tileheight[x][y].flags = 0;
                        tileheight[x][y].flags2 = 0;
                        tileheight[x][y].archtex = 0;
                        tileheight[x][y].special = CELL_NORMAL;
                        tilefillet[x][y] = 0;
                        plat_fillet[x][y] = 0;
                        plat_bevel[x][y] = 0;
                        panel_sprite_map[x][y] = 0;
                        panel_hazard_map[x][y] = 0;
                        panel_hazard_dmg[x][y] = 0;
                        memset(&teleport_map[x][y], 0, sizeof(teleport_t));

                        if (tilemap[x][y] & 0x80)
                        {
                                int dnum = tilemap[x][y] & 0x7f;
                                tileheight[x][y].ceilz = TILE_UNIT_HEIGHT;
                                if (doorobjlist[dnum].lock == dr_elevator)
                                {
                                        tileheight[x][y].flags = TH_ARCH_CUTOUT;
                                        tileheight[x][y].special = CELL_ARCHWAY;
                                }
                                else
                                {
                                        switch (dnum & 3)
                                        {
                                        case 0:
                                                tileheight[x][y].flags = TH_ARCH_CUTOUT;
                                                tileheight[x][y].special = CELL_DOOR_TOP;
                                                break;
                                        case 1:
                                                tileheight[x][y].flags = TH_ARCH_CUTOUT;
                                                tileheight[x][y].special = CELL_DOOR_SPLIT;
                                                break;
                                        case 2:
                                                tileheight[x][y].flags = TH_ARCH_CUTOUT;
                                                tileheight[x][y].special = DoorCanSwingAt(x, y, doorobjlist[dnum].vertical)
                                                                           ? CELL_DOOR_SWING : CELL_DOOR_SPLIT;
                                                break;
                                        default:
                                                tileheight[x][y].flags = TH_ARCH_CUTOUT;
                                                tileheight[x][y].special = CELL_ARCHWAY;
                                                break;
                                        }
                                }
                        }
                        else if (tilemap[x][y] == 0)
                        {
                                boolean w_sol = IsWallSolidForHeight(x - 1, y);
                                boolean e_sol = IsWallSolidForHeight(x + 1, y);
                                boolean n_sol = IsWallSolidForHeight(x, y - 1);
                                boolean s_sol = IsWallSolidForHeight(x, y + 1);
                                int n_solid = (w_sol ? 1 : 0) + (e_sol ? 1 : 0) + (n_sol ? 1 : 0) + (s_sol ? 1 : 0);
                                boolean is_elbow = false;

                                // 1-tile-wide straight corridor and 90-degree tunnel elbows -> 1 tile tall;
                                // intersections and wider rooms -> 2 tiles tall.
                                is_corridor = ((w_sol && e_sol) || (n_sol && s_sol));
                                if (!is_corridor && n_solid == 2)
                                {
                                        if (w_sol && n_sol && IsWallSolidForHeight(x + 1, y + 1) &&
                                            IsWallSolidForHeight(x + 1, y - 1) && IsWallSolidForHeight(x - 1, y + 1))
                                                is_elbow = true;
                                        else if (e_sol && n_sol && IsWallSolidForHeight(x - 1, y + 1) &&
                                                 IsWallSolidForHeight(x - 1, y - 1) && IsWallSolidForHeight(x + 1, y + 1))
                                                is_elbow = true;
                                        else if (w_sol && s_sol && IsWallSolidForHeight(x + 1, y - 1) &&
                                                 IsWallSolidForHeight(x + 1, y + 1) && IsWallSolidForHeight(x - 1, y - 1))
                                                is_elbow = true;
                                        else if (e_sol && s_sol && IsWallSolidForHeight(x - 1, y - 1) &&
                                                 IsWallSolidForHeight(x - 1, y + 1) && IsWallSolidForHeight(x + 1, y - 1))
                                                is_elbow = true;
                                }

                                tileheight[x][y].ceilz = (is_corridor || is_elbow) ? TILE_UNIT_HEIGHT : (TILE_UNIT_HEIGHT * 2);
                                if (is_corridor)
                                {
                                        tileheight[x][y].flags = TH_ARCH_CUTOUT;
                                        if (n_solid == 3)
                                        {
                                                word area = MAPSPOT(x, y, 0);
                                                byte back_tex = 0, s1 = 0, s2 = 0, smin, smax;
                                                byte ntype = 0;
                                                int g;

                                                if (!s_sol)
                                                {
                                                        if (y > 0) back_tex = tilemap[x][y - 1] & 63;
                                                        if (x > 0) s1 = tilemap[x - 1][y] & 63;
                                                        if (x < mapwidth - 1) s2 = tilemap[x + 1][y] & 63;
                                                }
                                                else if (!n_sol)
                                                {
                                                        if (y < mapheight - 1) back_tex = tilemap[x][y + 1] & 63;
                                                        if (x > 0) s1 = tilemap[x - 1][y] & 63;
                                                        if (x < mapwidth - 1) s2 = tilemap[x + 1][y] & 63;
                                                }
                                                else if (!e_sol)
                                                {
                                                        if (x > 0) back_tex = tilemap[x - 1][y] & 63;
                                                        if (y > 0) s1 = tilemap[x][y - 1] & 63;
                                                        if (y < mapheight - 1) s2 = tilemap[x][y + 1] & 63;
                                                }
                                                else
                                                {
                                                        if (x < mapwidth - 1) back_tex = tilemap[x + 1][y] & 63;
                                                        if (y > 0) s1 = tilemap[x][y - 1] & 63;
                                                        if (y < mapheight - 1) s2 = tilemap[x][y + 1] & 63;
                                                }

                                                smin = (s1 < s2) ? s1 : s2;
                                                smax = (s1 < s2) ? s2 : s1;

                                                for (g = 0; g < num_niche_groups; g++)
                                                {
                                                        if (niche_groups[g].area == area &&
                                                            niche_groups[g].back_tex == back_tex &&
                                                            niche_groups[g].smin == smin &&
                                                            niche_groups[g].smax == smax)
                                                        {
                                                                ntype = niche_groups[g].special;
                                                                break;
                                                        }
                                                }

                                                if (!ntype)
                                                {
                                                        ntype = ((niche_idx & 1) == 0) ? CELL_FILL180 : CELL_NICCHIA;
                                                        niche_idx++;
                                                        if (num_niche_groups < 128)
                                                        {
                                                                niche_groups[num_niche_groups].area = area;
                                                                niche_groups[num_niche_groups].back_tex = back_tex;
                                                                niche_groups[num_niche_groups].smin = smin;
                                                                niche_groups[num_niche_groups].smax = smax;
                                                                niche_groups[num_niche_groups].special = ntype;
                                                                num_niche_groups++;
                                                        }
                                                }

                                                tileheight[x][y].special = ntype;
                                                if (ntype == CELL_FILL180)
                                                {
                                                        if (!s_sol)      tilefillet[x][y] = FILLET_NW | FILLET_NE;
                                                        else if (!n_sol) tilefillet[x][y] = FILLET_SW | FILLET_SE;
                                                        else if (!e_sol) tilefillet[x][y] = FILLET_NW | FILLET_SW;
                                                        else             tilefillet[x][y] = FILLET_NE | FILLET_SE;
                                                }
                                        }
                                        else
                                        {
                                                tileheight[x][y].special = CELL_ARCHWAY;
                                        }
                                }
                        }
                        else
                        {
                                // Solid wall tile
                                tileheight[x][y].ceilz = TILE_UNIT_HEIGHT * 2;
                        }
                }
        }

        // Second geometry pass: detect 90-degree curved elbows/fillets after all neighbor ceilz values are set
        for (x = 0; x < mapwidth; x++)
        {
                for (y = 0; y < mapheight; y++)
                {
                        if (tilemap[x][y] == 0 && !(tileheight[x][y].flags & TH_ARCH_CUTOUT) &&
                            tileheight[x][y].special == CELL_NORMAL)
                        {
                                byte full_f = 0;
                                byte fill_f = 0;
                                byte qcol_f = 0;
                                boolean w_sol = IsWallSolidForHeight(x - 1, y);
                                boolean e_sol = IsWallSolidForHeight(x + 1, y);
                                boolean n_sol = IsWallSolidForHeight(x, y - 1);
                                boolean s_sol = IsWallSolidForHeight(x, y + 1);
                                boolean e1, e2, w1, w2, n1, n2, s1, s2;

                                // NW concave corner: W and N solid
                                if (w_sol && n_sol)
                                {
                                        e1 = !e_sol && IsWallSolidForHeight(x + 1, y - 1);
                                        e2 = IsToroidalArmOk(x, y, 1, 0, 0, -1);
                                        s1 = !s_sol && IsWallSolidForHeight(x - 1, y + 1);
                                        s2 = IsToroidalArmOk(x, y, 0, 1, -1, 0);
                                        if (e2 && s2)
                                                full_f |= FILLET_NW;
                                        else if (e1 || s1)
                                                fill_f |= FILLET_NW;
                                        else if (!e_sol && !s_sol)
                                                qcol_f |= FILLET_NW;
                                }
                                // NE concave corner: E and N solid
                                if (e_sol && n_sol)
                                {
                                        w1 = !w_sol && IsWallSolidForHeight(x - 1, y - 1);
                                        w2 = IsToroidalArmOk(x, y, -1, 0, 0, -1);
                                        s1 = !s_sol && IsWallSolidForHeight(x + 1, y + 1);
                                        s2 = IsToroidalArmOk(x, y, 0, 1, 1, 0);
                                        if (w2 && s2)
                                                full_f |= FILLET_NE;
                                        else if (w1 || s1)
                                                fill_f |= FILLET_NE;
                                        else if (!w_sol && !s_sol)
                                                qcol_f |= FILLET_NE;
                                }
                                // SW concave corner: W and S solid
                                if (w_sol && s_sol)
                                {
                                        e1 = !e_sol && IsWallSolidForHeight(x + 1, y + 1);
                                        e2 = IsToroidalArmOk(x, y, 1, 0, 0, 1);
                                        n1 = !n_sol && IsWallSolidForHeight(x - 1, y - 1);
                                        n2 = IsToroidalArmOk(x, y, 0, -1, -1, 0);
                                        if (e2 && n2)
                                                full_f |= FILLET_SW;
                                        else if (e1 || n1)
                                                fill_f |= FILLET_SW;
                                        else if (!e_sol && !n_sol)
                                                qcol_f |= FILLET_SW;
                                }
                                // SE concave corner: E and S solid
                                if (e_sol && s_sol)
                                {
                                        w1 = !w_sol && IsWallSolidForHeight(x - 1, y + 1);
                                        w2 = IsToroidalArmOk(x, y, -1, 0, 0, 1);
                                        n1 = !n_sol && IsWallSolidForHeight(x + 1, y - 1);
                                        n2 = IsToroidalArmOk(x, y, 0, -1, 1, 0);
                                        if (w2 && n2)
                                                full_f |= FILLET_SE;
                                        else if (w1 || n1)
                                                fill_f |= FILLET_SE;
                                        else if (!w_sol && !n_sol)
                                                qcol_f |= FILLET_SE;
                                }

                                if (full_f != 0)
                                {
                                        tilefillet[x][y] = full_f;
                                        tileheight[x][y].special = CELL_FULL90;
                                        if (tileheight[x][y].ceilz == TILE_UNIT_HEIGHT)
                                                tileheight[x][y].flags |= TH_ARCH_CUTOUT;
                                }
                                else if (fill_f != 0)
                                {
                                        tilefillet[x][y] = fill_f;
                                        tileheight[x][y].special = CELL_FILL90;
                                }
                                else if (qcol_f != 0)
                                {
                                        tilefillet[x][y] = qcol_f;
                                        tileheight[x][y].special = CELL_QUARTERCOL;
                                }
                        }
                }
        }

        // (CELL_GROIN_VAULT detection runs after pillar validation & cross-cell ceiling lifting below)

        // Second pass: detect convex staircase wall corners (CELL_BEVEL90)
        for (x = 1; x < mapwidth - 1; x++)
        {
                for (y = 1; y < mapheight - 1; y++)
                {
                        byte bf = 0;
                        boolean w_sol, e_sol, n_sol, s_sol;

                        if (!IsWallSolidForHeight(x, y))
                                continue;

                        w_sol = IsWallSolidForHeight(x - 1, y);
                        e_sol = IsWallSolidForHeight(x + 1, y);
                        n_sol = IsWallSolidForHeight(x, y - 1);
                        s_sol = IsWallSolidForHeight(x, y + 1);

                        // NE convex corner
                        if (!n_sol && !e_sol && w_sol && s_sol &&
                            tileheight[x][y - 1].ceilz > TILE_UNIT_HEIGHT &&
                            tileheight[x + 1][y].ceilz > TILE_UNIT_HEIGHT &&
                            !IsWallSolidForHeight(x + 1, y - 1) &&
                            (IsWallSolidForHeight(x - 1, y - 1) || IsWallSolidForHeight(x + 1, y + 1)))
                                bf |= FILLET_NE;

                        // NW convex corner
                        if (!n_sol && !w_sol && e_sol && s_sol &&
                            tileheight[x][y - 1].ceilz > TILE_UNIT_HEIGHT &&
                            tileheight[x - 1][y].ceilz > TILE_UNIT_HEIGHT &&
                            !IsWallSolidForHeight(x - 1, y - 1) &&
                            (IsWallSolidForHeight(x + 1, y - 1) || IsWallSolidForHeight(x - 1, y + 1)))
                                bf |= FILLET_NW;

                        // SE convex corner
                        if (!s_sol && !e_sol && w_sol && n_sol &&
                            tileheight[x][y + 1].ceilz > TILE_UNIT_HEIGHT &&
                            tileheight[x + 1][y].ceilz > TILE_UNIT_HEIGHT &&
                            !IsWallSolidForHeight(x + 1, y + 1) &&
                            (IsWallSolidForHeight(x - 1, y + 1) || IsWallSolidForHeight(x + 1, y - 1)))
                                bf |= FILLET_SE;

                        // SW convex corner
                        if (!s_sol && !w_sol && e_sol && n_sol &&
                            tileheight[x][y + 1].ceilz > TILE_UNIT_HEIGHT &&
                            tileheight[x - 1][y].ceilz > TILE_UNIT_HEIGHT &&
                            !IsWallSolidForHeight(x - 1, y + 1) &&
                            (IsWallSolidForHeight(x + 1, y + 1) || IsWallSolidForHeight(x - 1, y - 1)))
                                bf |= FILLET_SW;

                        if (bf != 0)
                        {
                                tilefillet[x][y] = bf;
                                tileheight[x][y].special = CELL_BEVEL90;
                        }
                        else if (!w_sol && !e_sol && !n_sol && !s_sol &&
                                 !IsWallSolidForHeight(x - 1, y - 1) && !IsWallSolidForHeight(x + 1, y - 1) &&
                                 !IsWallSolidForHeight(x - 1, y + 1) && !IsWallSolidForHeight(x + 1, y + 1) &&
                                 tilemap[x - 1][y] == 0 && tilemap[x + 1][y] == 0 &&
                                 tilemap[x][y - 1] == 0 && tilemap[x][y + 1] == 0 &&
                                 tilemap[x - 1][y - 1] == 0 && tilemap[x + 1][y - 1] == 0 &&
                                 tilemap[x - 1][y + 1] == 0 && tilemap[x + 1][y + 1] == 0 &&
                                 tilemap[x][y] != ELEVATORTILE &&
                                 MAPSPOT(x, y, 1) != PUSHABLETILE)
                        {
                                tileheight[x][y].special = CELL_PILLAR;
                        }
                }
        }

        // Unify door types on the same continuous wall of a room, then init DoorSwing edges
        UnifyWallLineDoors(true);
        UnifyWallLineDoors(false);
        for (x = 0; x < mapwidth; x++)
        {
                for (y = 0; y < mapheight; y++)
                {
                        if ((tilemap[x][y] & 0x80) &&
                            (tileheight[x][y].special == CELL_DOOR_SWING || tileheight[x][y].special == CELL_DOOR_REVOLVE))
                        {
                                int dnum = tilemap[x][y] & 0x7f;
                                if (doorobjlist[dnum].vertical)
                                {
                                        int open_x;
                                        if (tileheight[x][y].special == CELL_DOOR_SWING)
                                        {
                                                boolean s0 = IsSwingOpenSideSafe(x - 1, y, 0, -1, -1, 0, 0, 1);
                                                boolean s1 = IsSwingOpenSideSafe(x + 1, y, 0, -1,  1, 0, 0, 1);
                                                if (!s0 && !s1)
                                                {
                                                        tileheight[x][y].special = CELL_DOOR_SPLIT;
                                                        dooredge[dnum] = 0;
                                                        continue;
                                                }
                                                else if (s0 && !s1) dooredge[dnum] = 0;
                                                else if (s1 && !s0) dooredge[dnum] = 1;
                                                else dooredge[dnum] = (player && player->x < ((long)x << TILESHIFT)) ? 1 : 0;
                                        }
                                        else
                                                dooredge[dnum] = (player && player->x < ((long)x << TILESHIFT)) ? 1 : 0;
                                        open_x = x + ((dooredge[dnum] == 0) ? -1 : 1);
                                        if (open_x >= 0 && open_x < mapwidth)
                                        {
                                                word oa = MAPSPOT(open_x, y, 0);
                                                if (oa >= AREATILE && oa < AREATILE + NUMAREAS)
                                                        MAPSPOT(x, y, 0) = oa;
                                        }
                                }
                                else
                                {
                                        int open_y;
                                        if (tileheight[x][y].special == CELL_DOOR_SWING)
                                        {
                                                boolean s0 = IsSwingOpenSideSafe(x, y - 1, -1, 0, 0, -1, 1, 0);
                                                boolean s1 = IsSwingOpenSideSafe(x, y + 1, -1, 0, 0,  1, 1, 0);
                                                if (!s0 && !s1)
                                                {
                                                        tileheight[x][y].special = CELL_DOOR_SPLIT;
                                                        dooredge[dnum] = 0;
                                                        continue;
                                                }
                                                else if (s0 && !s1) dooredge[dnum] = 0;
                                                else if (s1 && !s0) dooredge[dnum] = 1;
                                                else dooredge[dnum] = (player && player->y < ((long)y << TILESHIFT)) ? 1 : 0;
                                        }
                                        else
                                                dooredge[dnum] = (player && player->y < ((long)y << TILESHIFT)) ? 1 : 0;
                                        open_y = y + ((dooredge[dnum] == 0) ? -1 : 1);
                                        if (open_y >= 0 && open_y < mapheight)
                                        {
                                                word oa = MAPSPOT(x, open_y, 0);
                                                if (oa >= AREATILE && oa < AREATILE + NUMAREAS)
                                                        MAPSPOT(x, y, 0) = oa;
                                        }
                                }
                        }
                }
        }

        // (Corridor texture consistency table is computed after pillar ceiling lifts & groin vaults)

        // Third pass: find dominant wall texture per area for floor texturing
        {
                static short wall_counts[NUMAREAS][MAXWALLTILES];
                int a, w;
                memset(wall_counts, 0, sizeof(wall_counts));

                for (x = 0; x < mapwidth; x++)
                {
                        for (y = 0; y < mapheight; y++)
                        {
                                word atile;
                                int area;
                                int dx[4] = {-1, 1, 0, 0};
                                int dy[4] = {0, 0, -1, 1};
                                int d;

                                if (tilemap[x][y] != 0)
                                        continue;
                                atile = MAPSPOT(x, y, 0);
                                if (atile < AREATILE || atile >= AREATILE + NUMAREAS)
                                        continue;
                                area = atile - AREATILE;

                                for (d = 0; d < 4; d++)
                                {
                                        int nx = x + dx[d];
                                        int ny = y + dy[d];
                                        if (nx >= 0 && nx < mapwidth && ny >= 0 && ny < mapheight)
                                        {
                                                byte wt = tilemap[nx][ny];
                                                if (wt != 0 && !(wt & 0x80) && wt != 64)
                                                {
                                                        word widx = (walltex_map[nx][ny] > 0 && walltex_map[nx][ny] < MAXWALLTILES)
                                                                    ? walltex_map[nx][ny] : (word)(wt & 63);
                                                        if (widx > 0 && widx < MAXWALLTILES)
                                                                wall_counts[area][PlainWallTile(widx)]++;
                                                }
                                        }
                                }
                        }
                }

                for (a = 0; a < NUMAREAS; a++)
                {
                        int best_w = 1;
                        short best_c = 0;
                        for (w = 1; w < MAXWALLTILES; w++)
                        {
                                if (wall_counts[a][w] > best_c)
                                {
                                        best_c = wall_counts[a][w];
                                        best_w = w;
                                }
                        }
                        area_dom_wall[a] = best_w;
                        area_floor_tex[a] = horizwall[35];
                }
        }

        // Fix doorway jamb / arch texture once per DoorSwing tile using undecorated flanking wall
        for (x = 0; x < mapwidth; x++)
        {
                for (y = 0; y < mapheight; y++)
                {
                        if ((tilemap[x][y] & 0x80) &&
                            (tileheight[x][y].special == CELL_DOOR_SWING || tileheight[x][y].special == CELL_DOOR_REVOLVE))
                        {
                                int dnum = tilemap[x][y] & 0x7f;
                                boolean vert = doorobjlist[dnum].vertical;
                                int ax = vert ? (x + ((dooredge[dnum] == 0) ? -1 : 1)) : x;
                                int ay = vert ? y : (y + ((dooredge[dnum] == 0) ? -1 : 1));
                                int dw_area = 0;
                                int s1 = 0, s2 = 0, dw = 1;
                                if (ax >= 0 && ax < mapwidth && ay >= 0 && ay < mapheight)
                                {
                                        word atile = MAPSPOT(ax, ay, 0);
                                        if (atile >= AREATILE && atile < AREATILE + NUMAREAS)
                                                dw_area = area_dom_wall[atile - AREATILE];
                                }
                                if (vert)
                                {
                                        if (y > 0 && tilemap[x][y - 1] != 0 && !(tilemap[x][y - 1] & 0x80) && tilemap[x][y - 1] != 64)
                                                s1 = PlainWallTile(walltex_map[x][y - 1] > 0 ? walltex_map[x][y - 1] : (word)(tilemap[x][y - 1] & 63));
                                        if (y < mapheight - 1 && tilemap[x][y + 1] != 0 && !(tilemap[x][y + 1] & 0x80) && tilemap[x][y + 1] != 64)
                                                s2 = PlainWallTile(walltex_map[x][y + 1] > 0 ? walltex_map[x][y + 1] : (word)(tilemap[x][y + 1] & 63));
                                }
                                else
                                {
                                        if (x > 0 && tilemap[x - 1][y] != 0 && !(tilemap[x - 1][y] & 0x80) && tilemap[x - 1][y] != 64)
                                                s1 = PlainWallTile(walltex_map[x - 1][y] > 0 ? walltex_map[x - 1][y] : (word)(tilemap[x - 1][y] & 63));
                                        if (x < mapwidth - 1 && tilemap[x + 1][y] != 0 && !(tilemap[x + 1][y] & 0x80) && tilemap[x + 1][y] != 64)
                                                s2 = PlainWallTile(walltex_map[x + 1][y] > 0 ? walltex_map[x + 1][y] : (word)(tilemap[x + 1][y] & 63));
                                }
                                if (s1 > 0 && s1 == dw_area) dw = s1;
                                else if (s2 > 0 && s2 == dw_area) dw = s2;
                                else if (s1 > 0) dw = s1;
                                else if (s2 > 0) dw = s2;
                                else if (dw_area > 0) dw = dw_area;
                                tileheight[x][y].archtex = (word)dw;
                        }
                }
        }

        // Apply custom Info Plane (Plane 1) height, stair, geometry, wall & door tags (bit 15 = 0x8000)
        for (x = 0; x < mapwidth; x++)
        {
                for (y = 0; y < mapheight; y++)
                {
                        word tag = MAPSPOT(x, y, 1);
                        if (MAPSPOT(x, y, 0) > 255 &&
                            ((MAPSPOT(x, y, 0) & 0x00FF) >= AREATILE ||
                             ((MAPSPOT(x, y, 0) & 0x00FF) >= 90 && (MAPSPOT(x, y, 0) & 0x00FF) <= 105) ||
                             ((MAPSPOT(x, y, 0) & 0x00FF) >= 1 && (MAPSPOT(x, y, 0) & 0x00FF) <= 64)))
                        {
                                bridge_posts[x][y] = (word)(MAPSPOT(x, y, 0) >> 8);
                                MAPSPOT(x, y, 0) &= 0x00FF;
                        }
                        if (tilemap[x][y] & 0x80)
                        {
                                int dnum = tilemap[x][y] & 0x7f;
                                word dbp = bridge_posts[x][y];
                                if (dbp != 0)
                                {
                                        if (dbp & PSF_UNOPENABLE)
                                                door_unopenable[dnum] = 1;
                                        if ((dbp >> 1) & 0x7F)
                                        {
                                                panel_sprite_map[x][y] = (word)((dbp >> 1) & 0x7F);
                                                any_floor_sprites = 1;
                                        }
                                        bridge_posts[x][y] = 0;
                                }
                        }
                        if (!(tag & 0x8000))
                                continue;

                        if (tilemap[x][y] == 0)
                        {
                                int oid = tag & 0x01FF;
                                int fcode = (tag >> 9) & 7;
                                int ccode = (tag >> 12) & 7;
                                if (opt_subfloors)
                                {
                                        switch (fcode)
                                        {
                                        case 1: tileheight[x][y].floorz = -TILE_UNIT_HEIGHT; break;
                                        case 2: tileheight[x][y].floorz = -TILE_UNIT_HEIGHT * 2; break;
                                        case 3: tileheight[x][y].floorz = -TILE_UNIT_HEIGHT * 3; break;
                                        case 4: tileheight[x][y].floorz = TILE_UNIT_HEIGHT; break;
                                        case 5: tileheight[x][y].floorz = TILE_UNIT_HEIGHT * 2; break;
                                        case 6: tileheight[x][y].floorz = TILE_UNIT_HEIGHT / 2; break;
                                        case 7: tileheight[x][y].floorz = -TILE_UNIT_HEIGHT / 2; break;
                                        }
                                        if (fcode == 4 || fcode == 5 || fcode == 6 || fcode == 7)
                                        {
                                                if (ccode != 0 || tileheight[x][y].ceilz != TILE_UNIT_HEIGHT)
                                                {
                                                        tileheight[x][y].special = CELL_NORMAL;
                                                        tilefillet[x][y] = 0;
                                                }
                                        }
                                }
                                if (ccode >= 1 && ccode <= 4)
                                {
                                        tileheight[x][y].ceilz = (short)(ccode * TILE_UNIT_HEIGHT);
                                        tileheight[x][y].flags &= ~(TH_ARCH_CUTOUT | TH_SKY);
                                }
                                else if (ccode == 5)
                                {
                                        tileheight[x][y].ceilz = TILE_UNIT_HEIGHT * 2 + (TILE_UNIT_HEIGHT / 2);
                                        tileheight[x][y].flags &= ~(TH_ARCH_CUTOUT | TH_SKY);
                                }
                                else if (ccode == 6)
                                {
                                        tileheight[x][y].ceilz = TILE_UNIT_HEIGHT * 3;
                                        tileheight[x][y].flags = (byte)((tileheight[x][y].flags & ~TH_ARCH_CUTOUT) | TH_SKY);
                                }
                                else if (ccode == 7)
                                {
                                        tileheight[x][y].ceilz = (opt_subfloors && tileheight[x][y].floorz >= TILE_UNIT_HEIGHT)
                                                                 ? (short)(tileheight[x][y].floorz + TILE_UNIT_HEIGHT + (TILE_UNIT_HEIGHT / 2))
                                                                 : (short)(TILE_UNIT_HEIGHT + (TILE_UNIT_HEIGHT / 2));
                                        tileheight[x][y].flags = (byte)((tileheight[x][y].flags & ~TH_SKY) | TH_ARCH_CUTOUT);
                                        tileheight[x][y].special = CELL_ARCHWAY;
                                }
                                if (oid >= 300 && oid <= 303)
                                {
                                        tileheight[x][y].special = CELL_STAIR1_4;
                                        tileheight[x][y].flags = (byte)((tileheight[x][y].flags & ~TH_DIR_MASK) | (((oid - 300) & 3) << 1));
                                        tilefillet[x][y] = 0;
                                }
                                else if (oid >= 304 && oid <= 307)
                                {
                                        tileheight[x][y].special = CELL_STAIR_STEEP32;
                                        tileheight[x][y].flags = (byte)((tileheight[x][y].flags & ~TH_DIR_MASK) | (((oid - 304) & 3) << 1));
                                        tilefillet[x][y] = 0;
                                }
                                else if (oid >= 308 && oid <= 311)
                                {
                                        tileheight[x][y].special = CELL_SLOPE;
                                        tileheight[x][y].flags = (byte)((tileheight[x][y].flags & ~(TH_DIR_MASK | TH_SLOPE_UPPER | TH_SLOPE_FULL)) | (((oid - 308) & 3) << 1));
                                        tilefillet[x][y] = 0;
                                }
                                else if (oid >= 312 && oid <= 315)
                                {
                                        tileheight[x][y].special = CELL_SLOPE;
                                        tileheight[x][y].flags = (byte)((tileheight[x][y].flags & ~(TH_DIR_MASK | TH_SLOPE_FULL)) | (((oid - 312) & 3) << 1) | TH_SLOPE_UPPER);
                                        tilefillet[x][y] = 0;
                                }
                                else if (oid >= 316 && oid <= 319)
                                {
                                        tileheight[x][y].special = CELL_SLOPE;
                                        tileheight[x][y].flags = (byte)((tileheight[x][y].flags & ~(TH_DIR_MASK | TH_SLOPE_UPPER)) | (((oid - 316) & 3) << 1) | TH_SLOPE_FULL);
                                        tilefillet[x][y] = 0;
                                }
                                else if (oid == 320)
                                {
                                        tileheight[x][y].special = CELL_NORMAL;
                                        tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = 0;
                                }
                                else if (oid >= 321 && oid <= 335)
                                {
                                        tileheight[x][y].special = CELL_FILL90;
                                        tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = (byte)(oid - 320);
                                }
                                else if (oid >= 336 && oid <= 350)
                                {
                                        tileheight[x][y].special = CELL_FULL90;
                                        tilefillet[x][y] = (byte)(oid - 335);
                                        if (tileheight[x][y].ceilz == TILE_UNIT_HEIGHT && ccode == 0)
                                                tileheight[x][y].flags |= TH_ARCH_CUTOUT;
                                        else
                                                tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                }
                                else if (oid >= 351 && oid <= 365)
                                {
                                        tileheight[x][y].special = CELL_QUARTERCOL;
                                        if (ccode != 7) tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = (byte)(oid - 350);
                                }
                                else if (oid >= 411 && oid <= 425)
                                {
                                        tileheight[x][y].special = CELL_QUARTERBOX;
                                        if (ccode != 7) tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = (byte)(oid - 410);
                                }
                                else if (oid >= 426 && oid <= 429)
                                {
                                        tileheight[x][y].special = CELL_QUARTERBOX;
                                        if (ccode != 7) tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = (byte)(0x10 | (1 << (oid - 426)));
                                }
                                else if (oid >= 366 && oid <= 369)
                                {
                                        static const byte fill180_masks[4] = {
                                                FILLET_NW | FILLET_NE,
                                                FILLET_NE | FILLET_SE,
                                                FILLET_SW | FILLET_SE,
                                                FILLET_NW | FILLET_SW
                                        };
                                        tileheight[x][y].special = CELL_FILL180;
                                        tileheight[x][y].flags |= TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = fill180_masks[oid - 366];
                                }
                                else if (oid == 370)
                                {
                                        tileheight[x][y].special = CELL_NICCHIA;
                                        tileheight[x][y].flags |= TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = 0;
                                }
                                else if (oid == 371)
                                {
                                        tileheight[x][y].special = CELL_ARCHWAY;
                                        tileheight[x][y].flags |= TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = 0;
                                }
                                else if (oid >= 374 && oid <= 388)
                                {
                                        plat_bevel[x][y] = (byte)(oid - 373);
                                }
                                else if (oid == 430)
                                {
                                        tileheight[x][y].flags |= TH_NO_VAULT;
                                }
                                else if (oid == 431)
                                {
                                        tileheight[x][y].special = CELL_OPEN_PILLAR;
                                        if (ccode != 7) tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = 0;
                                }
                                else if (oid == 432)
                                {
                                        tileheight[x][y].special = CELL_QUARTERBOX;
                                        if (ccode != 7) tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = 0x10;
                                }
                                else if (oid == 433)
                                {
                                        tileheight[x][y].special = CELL_QUARTERBOX;
                                        if (ccode != 7) tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = 0x20;
                                }
                                else if (oid == 434)
                                {
                                        tileheight[x][y].special = CELL_QUARTERBOX;
                                        if (ccode != 7) tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = 0x40;
                                }
                                else if (oid >= 435 && oid <= 449)
                                {
                                        tileheight[x][y].special = CELL_SMALLBOX;
                                        if (ccode != 7) tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = (byte)(oid - 434);
                                }
                                else if (oid == 450)
                                {
                                        tileheight[x][y].special = CELL_SMALLBOX;
                                        if (ccode != 7) tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = 0x10;
                                }
                                else if (oid >= 451 && oid <= 456)
                                {
                                        word p2 = MAPSPOT(x, y, 2);
                                        int c_tex = (ceil_tex_map[x][y] > 0) ? (int)ceil_tex_map[x][y] : ((p2 >> 8) & 63);
                                        int f_tex = (floor_tex_map[x][y] > 0) ? (int)floor_tex_map[x][y] : (p2 & 63);
                                        tileheight[x][y].special = CELL_PANEL;
                                        if (ccode != 7) tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = (byte)(oid - 451);
                                        tileheight[x][y].archtex = (word)(c_tex > 0 ? c_tex : (f_tex > 0 ? f_tex : 0));
                                        if (bridge_posts[x][y] & 1)
                                                tileheight[x][y].flags2 |= TH2_PANEL_PASS;
                                        if ((bridge_posts[x][y] >> 1) & 0x7F)
                                                panel_sprite_map[x][y] = (byte)((bridge_posts[x][y] >> 1) & 0x7F);
                                        bridge_posts[x][y] = 0;
                                }
                                else if (oid >= 268 && oid <= 273)
                                {
                                        word p2 = MAPSPOT(x, y, 2);
                                        word bp = bridge_posts[x][y];
                                        int dy_lo = (int)((bp >> 6) & 3);
                                        int dy_mid = (int)((p2 >> 6) & 3);
                                        int dy_hi = (int)((p2 >> 14) & 3);
                                        tileheight[x][y].special = CELL_TELEPORT;
                                        if (ccode != 7) tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        teleport_map[x][y].active = 1;
                                        teleport_map[x][y].bidir = (byte)((oid - 268) & 1);
                                        teleport_map[x][y].fizzle = (byte)((oid - 268) >> 1);
                                        teleport_map[x][y].dest_x = (byte)(bp & 63);
                                        teleport_map[x][y].dest_y = (byte)(dy_lo | (dy_mid << 2) | (dy_hi << 4));
                                        bridge_posts[x][y] = 0;
                                }
                                else if (oid >= 274 && oid <= 277)
                                {
                                        tileheight[x][y].special = CELL_FLOOR_SPRITE;
                                        if (ccode != 7) tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        tileheight[x][y].flags = (byte)((tileheight[x][y].flags & ~TH_DIR_MASK) | (((oid - 274) & 3) << 1));
                                        if (bridge_posts[x][y] & 1)
                                                tileheight[x][y].flags2 |= TH2_FSPR_THICK;
                                        if ((bridge_posts[x][y] >> 1) & 0x7F)
                                        {
                                                panel_sprite_map[x][y] = (byte)((bridge_posts[x][y] >> 1) & 0x7F);
                                                any_floor_sprites = 1;
                                        }
                                        bridge_posts[x][y] = 0;
                                }
                                else if (oid == 278)
                                {
                                        int sp_hc = ((MAPSPOT(x, y, 2) >> 6) & 3) | (((MAPSPOT(x, y, 2) >> 14) & 3) << 2);
                                        byte anc = (byte)(bridge_posts[x][y] & 7);
                                        if (!cell_light_map[x][y].active)
                                        {
                                                cell_light_map[x][y].active = 1;
                                                cell_light_map[x][y].anchor = anc;
                                                if (sp_hc == 15) cell_light_map[x][y].hcode = 4;
                                                else if (sp_hc == 11 || sp_hc == 12) cell_light_map[x][y].hcode = 2;
                                                else if (sp_hc == 13) cell_light_map[x][y].hcode = 3;
                                                else if (sp_hc >= 2 && sp_hc <= 10) cell_light_map[x][y].hcode = (byte)(5 + (sp_hc - 2));
                                                else if (sp_hc == 1) cell_light_map[x][y].hcode = 14;
                                                else cell_light_map[x][y].hcode = 0;
                                        }
                                        bridge_posts[x][y] = 0;
                                }
                                else if (oid >= 484 && oid <= 487)
                                {
                                        tileheight[x][y].special = CELL_STAIR_8;
                                        tileheight[x][y].flags = (byte)((tileheight[x][y].flags & ~TH_DIR_MASK) | (((oid - 484) & 3) << 1));
                                        tilefillet[x][y] = 0;
                                }
                                else if (oid >= 488 && oid <= 495)
                                {
                                        int c_idx = (oid - 488) & 3;
                                        tileheight[x][y].special = CELL_STAIR_CURVE;
                                        tilefillet[x][y] = (byte)((1 << c_idx) | ((oid >= 492) ? 0x10 : 0));
                                }
                                else if (oid >= 496 && oid <= 503)
                                {
                                        int c_idx = (oid - 496) & 3;
                                        tileheight[x][y].special = CELL_STAIR_SQ_CURVE;
                                        tilefillet[x][y] = (byte)((1 << c_idx) | ((oid >= 500) ? 0x10 : 0));
                                }
                                else if (oid >= 504 && oid <= 506)
                                {
                                        tileheight[x][y].special = CELL_BRIDGE;
                                        if (ccode != 7) tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = (oid == 505) ? 0x20 : ((oid == 506) ? 0x40 : 0);
                                }
                                else if (oid == 507 || oid == 508)
                                {
                                        tileheight[x][y].special = CELL_OPEN_PILLAR;
                                        if (ccode != 7) tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = (byte)(oid - 506); // 1=32x32, 2=16x16
                                }
                                else if (oid >= 280 && oid <= 283)
                                {
                                        tileheight[x][y].special = CELL_BRIDGE;
                                        if (ccode != 7) tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        if (oid == 280 || oid == 283)
                                                tilefillet[x][y] = 0;
                                        else
                                                tilefillet[x][y] = (oid == 281) ? 0x20 : 0x40;
                                        tileheight[x][y].flags2 |= (oid == 283) ? TH2_BRIDGE_SQ32 : TH2_BRIDGE_SQ16;
                                        if (oid != 283)
                                                bridge_posts[x][y] |= BPOST_C;
                                }
                                else if (oid >= 509 && oid <= 511)
                                {
                                        tileheight[x][y].special = CELL_BRIDGE;
                                        if (ccode != 7) tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        if (oid == 509)
                                        {
                                                tilefillet[x][y] = 0;
                                                tileheight[x][y].flags2 |= TH2_BRIDGE_COL32;
                                        }
                                        else
                                        {
                                                tilefillet[x][y] = (oid == 510) ? 0x20 : 0x40;
                                                tileheight[x][y].flags2 |= TH2_BRIDGE_COL16;
                                        }
                                }
                                else if (oid >= 295 && oid <= 298)
                                {
                                        tileheight[x][y].special = CELL_TRAPDOOR;
                                        if (ccode != 7) tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        tileheight[x][y].flags = (byte)((tileheight[x][y].flags & ~TH_DIR_MASK) | (((oid - 295) & 3) << 1));
                                        tilefillet[x][y] = 0;
                                        bridge_posts[x][y] = 0;
                                }
                                else if (oid == 299)
                                {
                                        tileheight[x][y].special = CELL_TRAPDOOR;
                                        if (ccode != 7) tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = 0x10;
                                        bridge_posts[x][y] = 0;
                                }
                                else if (oid == 260)
                                {
                                        byte cm = (byte)(bridge_posts[x][y] & 0x0F);
                                        tileheight[x][y].special = CELL_CONCAVE32;
                                        if (ccode != 7) tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = cm ? cm : 1;
                                        bridge_posts[x][y] = 0;
                                }
                                else if (oid == 262)
                                {
                                        word p2v = MAPSPOT(x, y, 2);
                                        int sph = ((p2v >> 6) & 3) | (((p2v >> 14) & 3) << 2);
                                        tileheight[x][y].special = CELL_GROIN_VAULT;
                                        tileheight[x][y].flags |= TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = 0;
                                        if (ccode == 0 && sph != 15)
                                                tileheight[x][y].ceilz = (short)(tileheight[x][y].floorz + TILE_UNIT_HEIGHT);
                                }
                                if (oid == 260 || oid == 262 || (oid >= 280 && oid <= 283) || (oid >= 295 && oid <= 299) ||
                                    (oid >= 351 && oid <= 365) || (oid >= 411 && oid <= 429) ||
                                    (oid >= 431 && oid <= 450) || (oid >= 504 && oid <= 511))
                                {
                                        int c_tex = (ceil_tex_map[x][y] > 0) ? (int)ceil_tex_map[x][y] : ((MAPSPOT(x, y, 2) >> 8) & 63);
                                        if (c_tex > 0)
                                                tileheight[x][y].archtex = (word)c_tex;
                                }
                                if (walltex_map[x][y] > 0)
                                        tileheight[x][y].archtex = walltex_map[x][y];
                                if (ccode == 0 && !(tileheight[x][y].flags & TH_SKY))
                                {
                                        if (tileheight[x][y].special == CELL_SLOPE)
                                        {
                                                short z_off = (tileheight[x][y].flags & TH_SLOPE_UPPER) ? (TILE_UNIT_HEIGHT / 2) : 0;
                                                tileheight[x][y].flags |= TH_SLOPE_CEIL;
                                                tileheight[x][y].ceilz = (short)(tileheight[x][y].floorz + z_off + TILE_UNIT_HEIGHT);
                                        }
                                        else if (tileheight[x][y].special == CELL_STAIR_STEEP32 ||
                                                 tileheight[x][y].special == CELL_STAIR_8)
                                        {
                                                if (tileheight[x][y].ceilz < tileheight[x][y].floorz + TILE_UNIT_HEIGHT * 2)
                                                        tileheight[x][y].ceilz = (short)(tileheight[x][y].floorz + TILE_UNIT_HEIGHT * 2);
                                        }
                                        else if (tileheight[x][y].special == CELL_STAIR_CURVE ||
                                                 tileheight[x][y].special == CELL_STAIR_SQ_CURVE)
                                        {
                                                short min_c = (short)(tileheight[x][y].floorz + TILE_UNIT_HEIGHT + 32);
                                                if (tileheight[x][y].ceilz < min_c)
                                                        tileheight[x][y].ceilz = min_c;
                                        }
                                        else if (opt_subfloors && fcode != 0 && tileheight[x][y].ceilz == TILE_UNIT_HEIGHT)
                                        {
                                                tileheight[x][y].ceilz = (short)(tileheight[x][y].floorz + TILE_UNIT_HEIGHT);
                                        }
                                }
                        }
                        else if (!(tilemap[x][y] & 0x80))
                        {
                                int oid = tag & 0x01FF;
                                int fcode = (tag >> 9) & 7;
                                int ccode = (tag >> 12) & 7;
                                if (oid == 372)
                                {
                                        tileheight[x][y].special = CELL_NORMAL;
                                        tilefillet[x][y] = 0;
                                }
                                else if (oid == 373)
                                {
                                        tileheight[x][y].special = CELL_PILLAR;
                                        tilefillet[x][y] = 0;
                                }
                                else if (oid >= 374 && oid <= 388)
                                {
                                        tileheight[x][y].special = CELL_BEVEL90;
                                        tilefillet[x][y] = (byte)(oid - 373);
                                }
                                else if (oid >= 469 && oid <= 483)
                                {
                                        tileheight[x][y].special = CELL_BEVEL50;
                                        tilefillet[x][y] = (byte)(oid - 468);
                                }
                                else if (oid == 261)
                                {
                                        byte cm = (byte)(bridge_posts[x][y] & 0x0F);
                                        tileheight[x][y].special = CELL_BEVEL_CURVE;
                                        tilefillet[x][y] = cm ? cm : 1;
                                        bridge_posts[x][y] = 0;
                                }
                                else if (oid == 430)
                                {
                                        tileheight[x][y].flags |= TH_NO_VAULT;
                                }
                                else if (oid >= 389 && oid <= 392)
                                {
                                        static const int odx[4][2] = {{1, 0}, {-1, 0}, {1, 0}, {-1, 0}};
                                        static const int ody[4][2] = {{0, 1}, {0, 1}, {0, -1}, {0, -1}};
                                        int c = oid - 389;
                                        int k;
                                        tileheight[x][y].special = CELL_DIAG45;
                                        tilefillet[x][y] = (byte)(1 << c);
                                        tileheight[x][y].flags = 0;
                                        for (k = 0; k < 2; k++)
                                        {
                                                int nx = x + odx[c][k];
                                                int ny = y + ody[c][k];
                                                if (nx >= 0 && nx < mapwidth && ny >= 0 && ny < mapheight && tilemap[nx][ny] == 0)
                                                {
                                                        word oa = MAPSPOT(nx, ny, 0) & 0x00FF;
                                                        if (oa >= AREATILE && oa < AREATILE + NUMAREAS)
                                                                MAPSPOT(x, y, 0) = oa;
                                                        tileheight[x][y].floorz = tileheight[nx][ny].floorz;
                                                        tileheight[x][y].ceilz = tileheight[nx][ny].ceilz;
                                                        if (tileheight[nx][ny].flags & TH_SKY)
                                                                tileheight[x][y].flags |= TH_SKY;
                                                        break;
                                                }
                                        }
                                        if (opt_subfloors)
                                        {
                                                switch (fcode)
                                                {
                                                case 1: tileheight[x][y].floorz = -TILE_UNIT_HEIGHT; break;
                                                case 2: tileheight[x][y].floorz = -TILE_UNIT_HEIGHT * 2; break;
                                                case 3: tileheight[x][y].floorz = -TILE_UNIT_HEIGHT * 3; break;
                                                case 4: tileheight[x][y].floorz = TILE_UNIT_HEIGHT; break;
                                                case 5: tileheight[x][y].floorz = TILE_UNIT_HEIGHT * 2; break;
                                                case 6: tileheight[x][y].floorz = TILE_UNIT_HEIGHT / 2; break;
                                                case 7: tileheight[x][y].floorz = -TILE_UNIT_HEIGHT / 2; break;
                                                }
                                        }
                                        if (ccode >= 1 && ccode <= 4)
                                        {
                                                tileheight[x][y].ceilz = (short)(ccode * TILE_UNIT_HEIGHT);
                                                tileheight[x][y].flags &= ~TH_SKY;
                                        }
                                        else if (ccode == 5)
                                        {
                                                tileheight[x][y].ceilz = TILE_UNIT_HEIGHT * 2 + (TILE_UNIT_HEIGHT / 2);
                                                tileheight[x][y].flags &= ~TH_SKY;
                                        }
                                        else if (ccode == 6)
                                        {
                                                tileheight[x][y].ceilz = TILE_UNIT_HEIGHT * 3;
                                                tileheight[x][y].flags |= TH_SKY;
                                        }
                                }
                                else if ((oid >= 393 && oid <= 400) || (oid >= 407 && oid <= 410) || (oid >= 457 && oid <= 468))
                                {
                                        static const int ndx[4] = {0, 1, 0, -1};
                                        static const int ndy[4] = {-1, 0, 1, 0};
                                        boolean low_arch = (oid >= 407 && oid <= 410);
                                        boolean force_flat = (oid >= 457 && oid <= 460);
                                        boolean half_sx = (oid >= 461 && oid <= 464);
                                        boolean half_dx = (oid >= 465 && oid <= 468);
                                        int dir = low_arch ? (oid - 407) :
                                                  (force_flat ? (oid - 457) :
                                                  (half_sx ? (oid - 461) :
                                                  (half_dx ? (oid - 465) :
                                                  ((oid >= 397) ? (oid - 397) : (oid - 393)))));
                                        int nx = x + ndx[dir];
                                        int ny = y + ndy[dir];
                                        byte wt = tilemap[x][y];
                                        int arch_w = (walltex_map[x][y] > 0) ? PlainWallTile(walltex_map[x][y])
                                                   : ((wt != 64 && (wt & 63) > 0) ? PlainWallTile(wt & 63) : 1);
                                        boolean has_arch = ((oid >= 397 && oid <= 400) || half_sx || half_dx);

                                        tileheight[x][y].special = CELL_WALL_NICHE;
                                        tilefillet[x][y] = (byte)(half_sx ? 1 : (half_dx ? 2 : 0));
                                        tileheight[x][y].archtex = (word)arch_w;
                                        tileheight[x][y].flags = (byte)(dir << 1);

                                        if (nx >= 0 && nx < mapwidth && ny >= 0 && ny < mapheight && tilemap[nx][ny] == 0)
                                        {
                                                word oa = MAPSPOT(nx, ny, 0);
                                                if (oa >= AREATILE && oa < AREATILE + NUMAREAS)
                                                        MAPSPOT(x, y, 0) = oa;
                                                tileheight[x][y].floorz = tileheight[nx][ny].floorz;
                                                if (!has_arch && !force_flat)
                                                {
                                                        if ((tileheight[nx][ny].flags & TH_SKY) ||
                                                            tileheight[nx][ny].ceilz >= tileheight[nx][ny].floorz + TILE_UNIT_HEIGHT * 2)
                                                                has_arch = true;
                                                }
                                        }
                                        if (opt_subfloors)
                                        {
                                                switch (fcode)
                                                {
                                                case 1: tileheight[x][y].floorz = -TILE_UNIT_HEIGHT; break;
                                                case 2: tileheight[x][y].floorz = -TILE_UNIT_HEIGHT * 2; break;
                                                case 3: tileheight[x][y].floorz = -TILE_UNIT_HEIGHT * 3; break;
                                                case 4: tileheight[x][y].floorz = TILE_UNIT_HEIGHT; break;
                                                case 5: tileheight[x][y].floorz = TILE_UNIT_HEIGHT * 2; break;
                                                case 6: tileheight[x][y].floorz = TILE_UNIT_HEIGHT / 2; break;
                                                case 7: tileheight[x][y].floorz = -TILE_UNIT_HEIGHT / 2; break;
                                                }
                                        }
                                        if (low_arch)
                                        {
                                                tileheight[x][y].ceilz = (short)(tileheight[x][y].floorz + (TILE_UNIT_HEIGHT / 2));
                                                tileheight[x][y].flags |= TH_ARCH_CUTOUT;
                                        }
                                        else
                                        {
                                                if (ccode == 7)
                                                        has_arch = true;
                                                else if (ccode == 1)
                                                        has_arch = false;
                                                tileheight[x][y].ceilz = (short)(tileheight[x][y].floorz + TILE_UNIT_HEIGHT);
                                                if (has_arch)
                                                        tileheight[x][y].flags |= TH_ARCH_CUTOUT;
                                        }
                                }
                        }
                        else
                        {
                                int oid = tag & 0x01FF;
                                int dnum = tilemap[x][y] & 0x7f;
                                if (oid == 401)
                                {
                                        tileheight[x][y].special = CELL_ARCHWAY;
                                        dooredge[dnum] = 0;
                                }
                                else if (oid == 402)
                                {
                                        tileheight[x][y].special = CELL_DOOR_TOP;
                                        dooredge[dnum] = 0;
                                }
                                else if (oid == 403)
                                {
                                        tileheight[x][y].special = CELL_DOOR_SPLIT;
                                        dooredge[dnum] = 0;
                                }
                                else if (oid >= 289 && oid <= 294)
                                {
                                        boolean vert = doorobjlist[dnum].vertical;
                                        byte ed = (byte)(((oid - 289) & 1) ? 2 : 1);
                                        int ax = vert ? (x + ((ed == 1) ? -1 : 1)) : x;
                                        int ay = vert ? y : (y + ((ed == 1) ? -1 : 1));
                                        tileheight[x][y].special = (oid <= 290) ? CELL_ARCHWAY : ((oid <= 292) ? CELL_DOOR_TOP : CELL_DOOR_SPLIT);
                                        dooredge[dnum] = ed;
                                        if (ax >= 0 && ax < mapwidth && ay >= 0 && ay < mapheight && tilemap[ax][ay] == 0)
                                        {
                                                word oa = MAPSPOT(ax, ay, 0);
                                                if (oa >= AREATILE && oa < AREATILE + NUMAREAS)
                                                        MAPSPOT(x, y, 0) = oa;
                                        }
                                        if (walltex_map[x][y] > 0)
                                                tileheight[x][y].archtex = walltex_map[x][y];
                                        else if (tileheight[x][y].archtex == 0)
                                        {
                                                int s1 = vert ? ((y > 0 && tilemap[x][y - 1] && !(tilemap[x][y - 1] & 0x80) && tilemap[x][y - 1] != 64) ? PlainWallTile(walltex_map[x][y - 1] > 0 ? walltex_map[x][y - 1] : (word)(tilemap[x][y - 1] & 63)) : 0)
                                                              : ((x > 0 && tilemap[x - 1][y] && !(tilemap[x - 1][y] & 0x80) && tilemap[x - 1][y] != 64) ? PlainWallTile(walltex_map[x - 1][y] > 0 ? walltex_map[x - 1][y] : (word)(tilemap[x - 1][y] & 63)) : 0);
                                                int s2 = vert ? ((y < mapheight - 1 && tilemap[x][y + 1] && !(tilemap[x][y + 1] & 0x80) && tilemap[x][y + 1] != 64) ? PlainWallTile(walltex_map[x][y + 1] > 0 ? walltex_map[x][y + 1] : (word)(tilemap[x][y + 1] & 63)) : 0)
                                                              : ((x < mapwidth - 1 && tilemap[x + 1][y] && !(tilemap[x + 1][y] & 0x80) && tilemap[x + 1][y] != 64) ? PlainWallTile(walltex_map[x + 1][y] > 0 ? walltex_map[x + 1][y] : (word)(tilemap[x + 1][y] & 63)) : 0);
                                                tileheight[x][y].archtex = (word)(s1 > 0 ? s1 : (s2 > 0 ? s2 : 1));
                                        }
                                }
                                else if ((oid >= 404 && oid <= 406) || (oid >= 284 && oid <= 288))
                                {
                                        boolean vert = doorobjlist[dnum].vertical;
                                        int ax, ay;
                                        boolean was_piv = (tileheight[x][y].special == CELL_DOOR_SWING || tileheight[x][y].special == CELL_DOOR_PIVOT);
                                        tileheight[x][y].special = (oid == 284) ? CELL_DOOR_REVOLVE
                                                                 : ((oid >= 285) ? CELL_DOOR_PIVOT : CELL_DOOR_SWING);
                                        if (oid == 405 || oid == 287)
                                                dooredge[dnum] = 0;
                                        else if (oid == 406 || oid == 288)
                                                dooredge[dnum] = 1;
                                        else if (oid == 285)
                                                dooredge[dnum] = 2;
                                        else if ((oid == 404 || oid == 286) && !was_piv)
                                                dooredge[dnum] = vert
                                                        ? ((player && player->x < ((long)x << TILESHIFT)) ? 1 : 0)
                                                        : ((player && player->y < ((long)y << TILESHIFT)) ? 1 : 0);
                                        if (tileheight[x][y].special == CELL_DOOR_SWING)
                                        {
                                                boolean side_ok = vert
                                                        ? ((dooredge[dnum] == 0)
                                                           ? IsSwingOpenSideSafe(x - 1, y, 0, -1, -1, 0, 0, 1)
                                                           : IsSwingOpenSideSafe(x + 1, y, 0, -1,  1, 0, 0, 1))
                                                        : ((dooredge[dnum] == 0)
                                                           ? IsSwingOpenSideSafe(x, y - 1, -1, 0, 0, -1, 1, 0)
                                                           : IsSwingOpenSideSafe(x, y + 1, -1, 0, 0,  1, 1, 0));
                                                if (!side_ok)
                                                {
                                                        tileheight[x][y].special = CELL_DOOR_SPLIT;
                                                        dooredge[dnum] = 0;
                                                        continue;
                                                }
                                        }
                                        ax = vert ? (x + ((dooredge[dnum] == 0) ? -1 : 1)) : x;
                                        ay = vert ? y : (y + ((dooredge[dnum] == 0) ? -1 : 1));
                                        if (ax >= 0 && ax < mapwidth && ay >= 0 && ay < mapheight && tilemap[ax][ay] == 0)
                                        {
                                                word oa = MAPSPOT(ax, ay, 0);
                                                if (oa >= AREATILE && oa < AREATILE + NUMAREAS)
                                                        MAPSPOT(x, y, 0) = oa;
                                        }
                                        if (walltex_map[x][y] > 0)
                                                tileheight[x][y].archtex = walltex_map[x][y];
                                        else if (tileheight[x][y].archtex == 0)
                                        {
                                                int s1 = vert ? ((y > 0 && tilemap[x][y - 1] && !(tilemap[x][y - 1] & 0x80) && tilemap[x][y - 1] != 64) ? PlainWallTile(walltex_map[x][y - 1] > 0 ? walltex_map[x][y - 1] : (word)(tilemap[x][y - 1] & 63)) : 0)
                                                              : ((x > 0 && tilemap[x - 1][y] && !(tilemap[x - 1][y] & 0x80) && tilemap[x - 1][y] != 64) ? PlainWallTile(walltex_map[x - 1][y] > 0 ? walltex_map[x - 1][y] : (word)(tilemap[x - 1][y] & 63)) : 0);
                                                int s2 = vert ? ((y < mapheight - 1 && tilemap[x][y + 1] && !(tilemap[x][y + 1] & 0x80) && tilemap[x][y + 1] != 64) ? PlainWallTile(walltex_map[x][y + 1] > 0 ? walltex_map[x][y + 1] : (word)(tilemap[x][y + 1] & 63)) : 0)
                                                              : ((x < mapwidth - 1 && tilemap[x + 1][y] && !(tilemap[x + 1][y] & 0x80) && tilemap[x + 1][y] != 64) ? PlainWallTile(walltex_map[x + 1][y] > 0 ? walltex_map[x + 1][y] : (word)(tilemap[x + 1][y] & 63)) : 0);
                                                tileheight[x][y].archtex = (word)(s1 > 0 ? s1 : (s2 > 0 ? s2 : 1));
                                        }
                                }
                        }
                }
        }

        // Open cells carrying a bare Wolf3D entity (no 0x8000 tag) inherit room ceiling / uniform platform floor
        // from surrounding open neighbors so placing Player or sprites never punches a ceiling pillar drop.
        for (x = 1; x < mapwidth - 1; x++)
        {
                for (y = 1; y < mapheight - 1; y++)
                {
                        word p1 = MAPSPOT(x, y, 1);
                        if (tilemap[x][y] == 0 && p1 > 0 && !(p1 & 0x8000))
                        {
                                static const int edx[4] = {-1, 1, 0, 0};
                                static const int edy[4] = {0, 0, -1, 1};
                                short min_cz = 30000, min_fz = 30000, max_fz = -30000;
                                int d, open_cnt = 0, sky_cnt = 0;
                                boolean all_tall = true;

                                for (d = 0; d < 4; d++)
                                {
                                        int nx = x + edx[d], ny = y + edy[d];
                                        if (tilemap[nx][ny] == 0)
                                        {
                                                short ncz = tileheight[nx][ny].ceilz;
                                                short nfz = tileheight[nx][ny].floorz;
                                                byte nfl = tileheight[nx][ny].flags;
                                                open_cnt++;
                                                if (ncz <= TILE_UNIT_HEIGHT * 2 || (nfl & TH_ARCH_CUTOUT))
                                                        all_tall = false;
                                                if (ncz < min_cz) min_cz = ncz;
                                                if (nfl & TH_SKY) sky_cnt++;
                                                if (nfz < min_fz) min_fz = nfz;
                                                if (nfz > max_fz) max_fz = nfz;
                                        }
                                }
                                if (open_cnt > 0)
                                {
                                        if (all_tall && tileheight[x][y].ceilz == TILE_UNIT_HEIGHT * 2 &&
                                            !(tileheight[x][y].flags & TH_ARCH_CUTOUT))
                                        {
                                                tileheight[x][y].ceilz = min_cz;
                                                if (sky_cnt == open_cnt)
                                                        tileheight[x][y].flags |= TH_SKY;
                                        }
                                        if (opt_subfloors && tileheight[x][y].floorz == 0 &&
                                            min_fz == max_fz && min_fz > 0)
                                        {
                                                tileheight[x][y].floorz = min_fz;
                                        }
                                }
                        }
                }
        }

        // Keep cylindrical pillars when all 4 cardinal neighbors have matching flat floor (non-stair/non-slope)
        // or when explicitly forced via Plane 1 oid == 373 (allow mixed archways / ceiling heights around 1x1 columns)
        for (x = 1; x < mapwidth - 1; x++)
        {
                for (y = 1; y < mapheight - 1; y++)
                {
                        if (tileheight[x][y].special == CELL_PILLAR)
                        {
                                short ref_fz = tileheight[x - 1][y].floorz;
                                word ptag = MAPSPOT(x, y, 1);
                                boolean keep = ((ptag & 0x8000) && (ptag & 0x01FF) == 373);
                                if (!keep)
                                {
                                        int ox, oy;
                                        keep = true;
                                        for (oy = -1; oy <= 1 && keep; oy++)
                                        {
                                                for (ox = -1; ox <= 1; ox++)
                                                {
                                                        int px = x + ox, py = y + oy;
                                                        byte sp;
                                                        if (ox == 0 && oy == 0) continue;
                                                        sp = tileheight[px][py].special;
                                                        if (tilemap[px][py] != 0 ||
                                                            sp == CELL_STAIR1_4 || sp == CELL_STAIR_STEEP32 ||
                                                            sp == CELL_STAIR_8 || sp == CELL_STAIR_CURVE ||
                                                            sp == CELL_STAIR_SQ_CURVE || sp == CELL_SLOPE ||
                                                            (tileheight[px][py].flags & TH_SLOPE_CEIL) ||
                                                            tileheight[px][py].floorz != ref_fz)
                                                        {
                                                                keep = false;
                                                                break;
                                                        }
                                                }
                                        }
                                        if (!keep)
                                                tileheight[x][y].special = CELL_NORMAL;
                                }
                        }
                }
        }

        // Cross cells around a validated cylindrical pillar: raise ceilings to full 2-cell room height (128)
        // with clean flat ceiling (no low 64/96 architrave cutting the pillar, no groin vaults around pillars).
        for (x = 1; x < mapwidth - 1; x++)
        {
                for (y = 1; y < mapheight - 1; y++)
                {
                        if (tileheight[x][y].special == CELL_PILLAR)
                        {
                                static const int pdx[4] = {-1, 1, 0, 0};
                                static const int pdy[4] = {0, 0, -1, 1};
                                int d, ox, oy;
                                boolean all8_open = true;
                                for (oy = -1; oy <= 1 && all8_open; oy++)
                                {
                                        for (ox = -1; ox <= 1; ox++)
                                        {
                                                if ((ox || oy) && tilemap[x + ox][y + oy] != 0)
                                                {
                                                        all8_open = false;
                                                        break;
                                                }
                                        }
                                }
                                for (d = 0; d < 4; d++)
                                {
                                        int px = x + pdx[d], py = y + pdy[d];
                                        if (tilemap[px][py] == 0 && !(tileheight[px][py].flags & TH_SKY))
                                        {
                                                if (tileheight[px][py].ceilz < TILE_UNIT_HEIGHT * 2)
                                                        tileheight[px][py].ceilz = TILE_UNIT_HEIGHT * 2;
                                                tileheight[px][py].flags &= ~TH_ARCH_CUTOUT;
                                                if (tileheight[px][py].special == CELL_GROIN_VAULT ||
                                                    tileheight[px][py].special == CELL_ARCHWAY ||
                                                    tileheight[px][py].special == CELL_FULL90 ||
                                                    tileheight[px][py].special == CELL_FILL180 ||
                                                    tileheight[px][py].special == CELL_NICCHIA)
                                                {
                                                        tileheight[px][py].special = CELL_NORMAL;
                                                        tilefillet[px][py] = 0;
                                                }
                                        }
                                }
                                {
                                        static const int ddx[4] = {-1, 1, -1, 1};
                                        static const int ddy[4] = {-1, -1, 1, 1};
                                        for (d = 0; d < 4; d++)
                                        {
                                                int px = x + ddx[d], py = y + ddy[d];
                                                boolean open_quad = (tilemap[x + ddx[d]][y] == 0 && tilemap[x][y + ddy[d]] == 0);
                                                if ((all8_open || open_quad) &&
                                                    tilemap[px][py] == 0 && !(tileheight[px][py].flags & TH_SKY) &&
                                                    tileheight[px][py].ceilz < TILE_UNIT_HEIGHT * 2)
                                                {
                                                        tileheight[px][py].ceilz = TILE_UNIT_HEIGHT * 2;
                                                        tileheight[px][py].flags &= ~TH_ARCH_CUTOUT;
                                                        if (tileheight[px][py].special == CELL_GROIN_VAULT ||
                                                            tileheight[px][py].special == CELL_ARCHWAY ||
                                                            tileheight[px][py].special == CELL_FULL90 ||
                                                            tileheight[px][py].special == CELL_FILL180 ||
                                                            tileheight[px][py].special == CELL_NICCHIA)
                                                        {
                                                                tileheight[px][py].special = CELL_NORMAL;
                                                                tilefillet[px][py] = 0;
                                                        }
                                                }
                                        }
                                }
                        }
                }
        }

        // Lift fake auto-corridor/niche cells whose opposing walls include an open-facing CELL_DIAG45 face
        for (x = 1; x < mapwidth - 1; x++)
        {
                for (y = 1; y < mapheight - 1; y++)
                {
                        boolean w_sol, e_sol, n_sol, s_sol;
                        byte sp = tileheight[x][y].special;
                        if (tilemap[x][y] != 0 || (tileheight[x][y].flags & TH_SKY) || (MAPSPOT(x, y, 1) & 0x8000))
                                continue;
                        if (tileheight[x][y].ceilz >= TILE_UNIT_HEIGHT * 2)
                                continue;
                        if (!(sp == CELL_ARCHWAY || sp == CELL_FILL180 || sp == CELL_NICCHIA))
                                continue;
                        w_sol = IsWallFaceSolidToward(x - 1, y, x, y);
                        e_sol = IsWallFaceSolidToward(x + 1, y, x, y);
                        n_sol = IsWallFaceSolidToward(x, y - 1, x, y);
                        s_sol = IsWallFaceSolidToward(x, y + 1, x, y);
                        if (!((w_sol && e_sol) || (n_sol && s_sol)))
                        {
                                tileheight[x][y].ceilz = TILE_UNIT_HEIGHT * 2;
                                tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                tileheight[x][y].special = CELL_NORMAL;
                                tilefillet[x][y] = 0;
                        }
                }
        }

        // Lift orphan low elbows/vaults whose open cardinal neighbors are all tall flat ceilings (>= 128)
        for (x = 1; x < mapwidth - 1; x++)
        {
                for (y = 1; y < mapheight - 1; y++)
                {
                        boolean w_sol, e_sol, n_sol, s_sol;
                        if (tilemap[x][y] != 0 || (tileheight[x][y].flags & TH_SKY) || (MAPSPOT(x, y, 1) & 0x8000))
                                continue;
                        if (tileheight[x][y].ceilz >= TILE_UNIT_HEIGHT * 2)
                                continue;
                        if (tileheight[x][y].special != CELL_FULL90 && !(tileheight[x][y].flags & TH_ARCH_CUTOUT))
                                continue;
                        w_sol = IsWallSolidForHeight(x - 1, y);
                        e_sol = IsWallSolidForHeight(x + 1, y);
                        n_sol = IsWallSolidForHeight(x, y - 1);
                        s_sol = IsWallSolidForHeight(x, y + 1);
                        if ((w_sol && e_sol) || (n_sol && s_sol))
                                continue;
                        {
                                static const int odx[4] = {-1, 1, 0, 0};
                                static const int ody[4] = {0, 0, -1, 1};
                                int d, open_n = 0;
                                boolean all_tall = true;
                                for (d = 0; d < 4; d++)
                                {
                                        int nx = x + odx[d], ny = y + ody[d];
                                        if (tilemap[nx][ny] == 0)
                                        {
                                                open_n++;
                                                if (tileheight[nx][ny].ceilz < TILE_UNIT_HEIGHT * 2 ||
                                                    (tileheight[nx][ny].flags & TH_ARCH_CUTOUT))
                                                {
                                                        all_tall = false;
                                                        break;
                                                }
                                        }
                                }
                                if (open_n > 0 && all_tall)
                                {
                                        tileheight[x][y].ceilz = TILE_UNIT_HEIGHT * 2;
                                        tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        if (tileheight[x][y].special == CELL_FULL90 ||
                                            tileheight[x][y].special == CELL_GROIN_VAULT ||
                                            tileheight[x][y].special == CELL_ARCHWAY)
                                        {
                                                tileheight[x][y].special = CELL_NORMAL;
                                                tilefillet[x][y] = 0;
                                        }
                                }
                        }
                }
        }

        // Auto-detect "+" cross intersections and "T" junctions strictly between 1-tile arched corridors -> CELL_GROIN_VAULT
        // Never place a groin vault adjacent (even diagonally) to a CELL_PILLAR or in rooms with tall ceilings (128).
        for (x = 1; x < mapwidth - 1; x++)
        {
                for (y = 1; y < mapheight - 1; y++)
                {
                        boolean w_sol, e_sol, n_sol, s_sol;
                        boolean nw_sol, ne_sol, sw_sol, se_sol;
                        boolean near_pillar = false;
                        int ox, oy;

                        if (tilemap[x][y] != 0 ||
                            (tileheight[x][y].special != CELL_NORMAL && tileheight[x][y].special != CELL_ARCHWAY) ||
                            (tileheight[x][y].flags & TH_SKY))
                                continue;

                        for (oy = -1; oy <= 1 && !near_pillar; oy++)
                        {
                                for (ox = -1; ox <= 1; ox++)
                                {
                                        if ((ox || oy) && tileheight[x + ox][y + oy].special == CELL_PILLAR)
                                        {
                                                near_pillar = true;
                                                break;
                                        }
                                }
                        }
                        if (near_pillar)
                                continue;

                        w_sol = IsWallSolidForHeight(x - 1, y);
                        e_sol = IsWallSolidForHeight(x + 1, y);
                        n_sol = IsWallSolidForHeight(x, y - 1);
                        s_sol = IsWallSolidForHeight(x, y + 1);
                        nw_sol = IsWallSolidForHeight(x - 1, y - 1);
                        ne_sol = IsWallSolidForHeight(x + 1, y - 1);
                        sw_sol = IsWallSolidForHeight(x - 1, y + 1);
                        se_sol = IsWallSolidForHeight(x + 1, y + 1);

                        if (!w_sol && !e_sol && !n_sol && !s_sol)
                        {
                                /* "+" cross intersection: all 4 diagonal corners must be solid walls and arched corridor arms */
                                if (nw_sol && ne_sol && sw_sol && se_sol &&
                                    ((tileheight[x - 1][y].flags & TH_ARCH_CUTOUT) && tileheight[x - 1][y].ceilz == TILE_UNIT_HEIGHT) &&
                                    ((tileheight[x + 1][y].flags & TH_ARCH_CUTOUT) && tileheight[x + 1][y].ceilz == TILE_UNIT_HEIGHT) &&
                                    ((tileheight[x][y - 1].flags & TH_ARCH_CUTOUT) && tileheight[x][y - 1].ceilz == TILE_UNIT_HEIGHT) &&
                                    ((tileheight[x][y + 1].flags & TH_ARCH_CUTOUT) && tileheight[x][y + 1].ceilz == TILE_UNIT_HEIGHT))
                                {
                                        tileheight[x][y].special = CELL_GROIN_VAULT;
                                        tileheight[x][y].ceilz = TILE_UNIT_HEIGHT;
                                        tileheight[x][y].flags |= TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = 0;
                                }
                        }
                        else if ((w_sol ? 1 : 0) + (e_sol ? 1 : 0) + (n_sol ? 1 : 0) + (s_sol ? 1 : 0) == 1)
                        {
                                /* "T" junction between 3 arched 1-tile corridor arms */
                                byte t_closed = 0;
                                if (n_sol && sw_sol && se_sol &&
                                    ((tileheight[x - 1][y].flags & TH_ARCH_CUTOUT) && tileheight[x - 1][y].ceilz == TILE_UNIT_HEIGHT) &&
                                    ((tileheight[x + 1][y].flags & TH_ARCH_CUTOUT) && tileheight[x + 1][y].ceilz == TILE_UNIT_HEIGHT) &&
                                    ((tileheight[x][y + 1].flags & TH_ARCH_CUTOUT) && tileheight[x][y + 1].ceilz == TILE_UNIT_HEIGHT)) t_closed = 0x40;
                                else if (s_sol && nw_sol && ne_sol &&
                                    ((tileheight[x - 1][y].flags & TH_ARCH_CUTOUT) && tileheight[x - 1][y].ceilz == TILE_UNIT_HEIGHT) &&
                                    ((tileheight[x + 1][y].flags & TH_ARCH_CUTOUT) && tileheight[x + 1][y].ceilz == TILE_UNIT_HEIGHT) &&
                                    ((tileheight[x][y - 1].flags & TH_ARCH_CUTOUT) && tileheight[x][y - 1].ceilz == TILE_UNIT_HEIGHT)) t_closed = 0x80;
                                else if (w_sol && ne_sol && se_sol &&
                                    ((tileheight[x][y - 1].flags & TH_ARCH_CUTOUT) && tileheight[x][y - 1].ceilz == TILE_UNIT_HEIGHT) &&
                                    ((tileheight[x][y + 1].flags & TH_ARCH_CUTOUT) && tileheight[x][y + 1].ceilz == TILE_UNIT_HEIGHT) &&
                                    ((tileheight[x + 1][y].flags & TH_ARCH_CUTOUT) && tileheight[x + 1][y].ceilz == TILE_UNIT_HEIGHT)) t_closed = 0x10;
                                else if (e_sol && nw_sol && sw_sol &&
                                    ((tileheight[x][y - 1].flags & TH_ARCH_CUTOUT) && tileheight[x][y - 1].ceilz == TILE_UNIT_HEIGHT) &&
                                    ((tileheight[x][y + 1].flags & TH_ARCH_CUTOUT) && tileheight[x][y + 1].ceilz == TILE_UNIT_HEIGHT) &&
                                    ((tileheight[x - 1][y].flags & TH_ARCH_CUTOUT) && tileheight[x - 1][y].ceilz == TILE_UNIT_HEIGHT)) t_closed = 0x20;
                                if (t_closed)
                                {
                                        tileheight[x][y].special = CELL_GROIN_VAULT;
                                        tileheight[x][y].ceilz = TILE_UNIT_HEIGHT;
                                        tileheight[x][y].flags |= TH_ARCH_CUTOUT;
                                        tilefillet[x][y] = t_closed;
                                }
                        }
                }
        }

        // Precompute per-corridor-segment wall texture override ONLY for auto-generated corridors between doors
        // (never touching rooms or custom editor-tagged corridors / WMTEX walls).
        {
                static byte corr_vis[MAPSIZE][MAPSIZE];
                static short qx[MAPSIZE * MAPSIZE], qy[MAPSIZE * MAPSIZE];
                static const int cdx[4] = {-1, 1, 0, 0};
                static const int cdy[4] = {0, 0, -1, 1};
                memset(corr_vis, 0, sizeof(corr_vis));

                for (x = 1; x < mapwidth - 1; x++)
                {
                        for (y = 1; y < mapheight - 1; y++)
                        {
                                if (corr_vis[x][y] || !IsAutoCorridorCellForTex(x, y))
                                        continue;

                                {
                                        int qh = 0, qt = 0, i, d;
                                        int pure_cnt[MAXWALLTILES];
                                        int all_cnt[MAXWALLTILES];
                                        int first_w = 0;
                                        boolean any_mismatch = false;
                                        boolean has_custom = false;
                                        int best_w = 0, best_pure = 0, best_all = 0;

                                        memset(pure_cnt, 0, sizeof(pure_cnt));
                                        memset(all_cnt, 0, sizeof(all_cnt));
                                        corr_vis[x][y] = 1;
                                        qx[qt] = (short)x;
                                        qy[qt] = (short)y;
                                        qt++;

                                        while (qh < qt)
                                        {
                                                int cx = qx[qh], cy = qy[qh];
                                                qh++;
                                                for (d = 0; d < 4; d++)
                                                {
                                                        int nx = cx + cdx[d], ny = cy + cdy[d];
                                                        if (nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
                                                                continue;
                                                        if (IsWallSolidForHeight(nx, ny) && tilemap[nx][ny] != 64)
                                                        {
                                                                word wt;
                                                                if (walltex_map[nx][ny] > 0 &&
                                                                    (walltex_map[nx][ny] >= 64 ||
                                                                     walltex_map[nx][ny] != (word)(tilemap[nx][ny] & 63)))
                                                                {
                                                                        has_custom = true;
                                                                        continue;
                                                                }
                                                                wt = EffectiveCorridorWallIdx(nx, ny);
                                                                if (wt > 0 && wt < MAXWALLTILES)
                                                                {
                                                                        if (first_w == 0) first_w = (int)wt;
                                                                        else if ((int)wt != first_w) any_mismatch = true;
                                                                        all_cnt[wt]++;
                                                                        if (!WallBordersTallRoom(nx, ny))
                                                                                pure_cnt[wt]++;
                                                                }
                                                        }
                                                        else if (!corr_vis[nx][ny] && IsAutoCorridorCellForTex(nx, ny))
                                                        {
                                                                corr_vis[nx][ny] = 1;
                                                                qx[qt] = (short)nx;
                                                                qy[qt] = (short)ny;
                                                                qt++;
                                                        }
                                                }
                                        }

                                        if (!has_custom && any_mismatch)
                                        {
                                                for (i = 1; i < MAXWALLTILES; i++)
                                                {
                                                        if (pure_cnt[i] > best_pure)
                                                        {
                                                                best_pure = pure_cnt[i];
                                                                best_w = i;
                                                        }
                                                }
                                                if (best_w == 0)
                                                {
                                                        for (i = 1; i < MAXWALLTILES; i++)
                                                        {
                                                                if (all_cnt[i] > best_all)
                                                                {
                                                                        best_all = all_cnt[i];
                                                                        best_w = i;
                                                                }
                                                        }
                                                }
                                                if (best_w > 0 && best_w < MAXWALLTILES)
                                                {
                                                        for (i = 0; i < qt; i++)
                                                                corr_side_tex[qx[i]][qy[i]] = (byte)best_w;
                                                }
                                        }
                                }
                        }
                }
        }

        // Allow sp_hcode base floor offsets (+32 / +64 / explicit Z) on flat open tiles, stairs, and slopes
        for (y = 0; y < mapheight; y++)
        {
                for (x = 0; x < mapwidth; x++)
                {
                        word p1, p2;
                        int sp_hcode, ccode;
                        byte sp;
                        if (tilemap[x][y] != 0)
                                continue;
                        p1 = MAPSPOT(x, y, 1);
                        p2 = MAPSPOT(x, y, 2);
                        sp_hcode = ((p2 >> 6) & 3) | (((p2 >> 14) & 3) << 2);
                        sp = tileheight[x][y].special;
                        if (!(sp == CELL_NORMAL || sp == CELL_ARCHWAY || sp == CELL_NICCHIA ||
                              sp == CELL_STAIR1_4 || sp == CELL_STAIR_STEEP32 ||
                              sp == CELL_STAIR_8 || sp == CELL_STAIR_CURVE ||
                              sp == CELL_STAIR_SQ_CURVE || sp == CELL_SLOPE))
                                continue;
                        if (sp_hcode == 11 || sp_hcode == 12)
                                tileheight[x][y].floorz += (TILE_UNIT_HEIGHT / 2);
                        else if (sp_hcode == 13)
                                tileheight[x][y].floorz += TILE_UNIT_HEIGHT;
                        else
                                continue;

                        ccode = (p1 & 0x8000) ? ((p1 >> 12) & 7) : 0;
                        if (ccode == 0 && !(tileheight[x][y].flags & TH_SKY))
                        {
                                short fz = tileheight[x][y].floorz;
                                short min_c = (sp == CELL_STAIR_STEEP32 || sp == CELL_STAIR_8)
                                              ? (short)(fz + TILE_UNIT_HEIGHT * 2)
                                              : ((sp == CELL_STAIR_CURVE || sp == CELL_STAIR_SQ_CURVE || sp == CELL_STAIR1_4)
                                                 ? (short)(fz + TILE_UNIT_HEIGHT + 32)
                                                 : (short)(fz + TILE_UNIT_HEIGHT));
                                if (tileheight[x][y].ceilz < min_c)
                                        tileheight[x][y].ceilz = min_c;
                        }
                }
        }

        // Auto-apply R=64 fillet on round curved stairs whose outer 90-deg corner is enclosed by walls or a raised pit rim
        for (y = 1; y < mapheight - 1; y++)
        {
                for (x = 1; x < mapwidth - 1; x++)
                {
                        byte f;
                        int k, c = 0, opp, hx, vy;
                        short fz;
                        if (tilemap[x][y] != 0 || tileheight[x][y].special != CELL_STAIR_CURVE)
                                continue;
                        f = tilefillet[x][y];
                        for (k = 0; k < 4; k++) if (f & (1 << k)) { c = k; break; }
                        opp = c ^ 3;
                        hx = x + ((opp & 1) ? 1 : -1);
                        vy = y + ((opp & 2) ? 1 : -1);
                        fz = tileheight[x][y].floorz;
                        if (IsWallSolidForHeight(hx, y) && IsWallSolidForHeight(x, vy))
                        {
                                tileheight[x][y].flags2 |= TH2_CURVE_WALLFILLET;
                        }
                        else
                        {
                                boolean ok_h = IsWallSolidForHeight(hx, y) ||
                                               (tilemap[hx][y] == 0 && tileheight[hx][y].floorz >= fz + 32);
                                boolean ok_v = IsWallSolidForHeight(x, vy) ||
                                               (tilemap[x][vy] == 0 && tileheight[x][vy].floorz >= fz + 32);
                                boolean ok_diag = IsWallSolidForHeight(hx, vy) ||
                                                  (tilemap[hx][vy] == 0 && tileheight[hx][vy].floorz >= fz + 32);
                                if (ok_h && ok_v && ok_diag)
                                        plat_fillet[x][y] |= (byte)(1 << opp);
                        }
                }
        }

        InitPlatformEdges ();

        // Clear auto-generated curved fillets on open tiles adjacent to 45-degree walls (CELL_DIAG45 / explicit CELL_BEVEL90 / mismatched CELL_BEVEL50)
        for (y = 1; y < mapheight - 1; y++)
        {
                for (x = 1; x < mapwidth - 1; x++)
                {
                        byte sp = tileheight[x][y].special;
                        word p1 = MAPSPOT(x, y, 1);
                        int oid = (p1 & 0x8000) ? (p1 & 0x01FF) : 0;
                        boolean adj_45 = false;
                        int dx, dy;
                        if (tilemap[x][y] != 0 || tilefillet[x][y] == 0)
                                continue;
                        if (sp != CELL_FILL90 && sp != CELL_FULL90 && sp != CELL_QUARTERCOL && sp != CELL_FILL180)
                                continue;
                        if ((oid >= 321 && oid <= 365) || (oid >= 393 && oid <= 400) ||
                            (oid >= 407 && oid <= 410) || (oid >= 457 && oid <= 468))
                                continue;
                        for (dy = -1; dy <= 1 && !adj_45; dy++)
                        {
                                for (dx = -1; dx <= 1; dx++)
                                {
                                        int nx = x + dx, ny = y + dy;
                                        word np1;
                                        int noid;
                                        if (!(dx || dy))
                                                continue;
                                        if (tileheight[nx][ny].special == CELL_DIAG45)
                                        {
                                                adj_45 = true;
                                                break;
                                        }
                                        np1 = MAPSPOT(nx, ny, 1);
                                        noid = (np1 & 0x8000) ? (np1 & 0x01FF) : 0;
                                        if (tilemap[nx][ny] != 0 && !(tilemap[nx][ny] & 0x80) &&
                                            noid >= 374 && noid <= 388)
                                        {
                                                adj_45 = true;
                                                break;
                                        }
                                }
                        }
                        if (adj_45)
                        {
                                tilefillet[x][y] = 0;
                                if (sp == CELL_FILL180)
                                        tileheight[x][y].special = CELL_ARCHWAY;
                                else
                                {
                                        tileheight[x][y].special = CELL_NORMAL;
                                        tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                }
                        }
                        else if (sp != CELL_FILL180)
                        {
                                byte f = tilefillet[x][y];
                                byte keep_f = f;
                                int c;
                                for (c = 0; c < 4; c++)
                                {
                                        int ox = (c == 0 || c == 2) ? -1 : 1;
                                        int oy = (c == 0 || c == 1) ? -1 : 1;
                                        byte bad_h = (ox < 0) ? ((oy < 0) ? FILLET_NE : FILLET_SE) : ((oy < 0) ? FILLET_NW : FILLET_SW);
                                        byte bad_v = (oy < 0) ? ((ox < 0) ? FILLET_SW : FILLET_SE) : ((ox < 0) ? FILLET_NW : FILLET_NE);
                                        byte bad_d = (ox < 0) ? ((oy < 0) ? FILLET_SE : FILLET_NE) : ((oy < 0) ? FILLET_SW : FILLET_NW);
                                        if (!(f & (1 << c)))
                                                continue;
                                        if (((tileheight[x + ox][y].special == CELL_BEVEL50 || tileheight[x + ox][y].special == CELL_BEVEL_CURVE) && ((tilefillet[x + ox][y] & bad_h) || sp == CELL_FULL90)) ||
                                            ((tileheight[x][y + oy].special == CELL_BEVEL50 || tileheight[x][y + oy].special == CELL_BEVEL_CURVE) && ((tilefillet[x][y + oy] & bad_v) || sp == CELL_FULL90)) ||
                                            ((tileheight[x + ox][y + oy].special == CELL_BEVEL50 || tileheight[x + ox][y + oy].special == CELL_BEVEL_CURVE) && (tilefillet[x + ox][y + oy] & bad_d)))
                                                keep_f &= (byte)~(1 << c);
                                }
                                if (keep_f != f)
                                {
                                        tilefillet[x][y] = keep_f;
                                        if (keep_f == 0)
                                        {
                                                tileheight[x][y].special = CELL_NORMAL;
                                                tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        }
                                }
                        }
                }
        }

        // Compute contextual floor/ceil heights for solid wall tiles (matching editor Pass 2)
        for (y = 0; y < mapheight; y++)
        {
                for (x = 0; x < mapwidth; x++)
                {
                        word p1 = MAPSPOT(x, y, 1);
                        byte sp = tileheight[x][y].special;
                        short topZ = TILE_UNIT_HEIGHT * 2;
                        short botZ = 0;
                        boolean foundOpen = false;
                        int d;
                        static const int wdx[4] = {-1, 1, 0, 0};
                        static const int wdy[4] = {0, 0, -1, 1};

                        if (tilemap[x][y] == 0 || (tilemap[x][y] & 0x80))
                                continue;
                        if (sp == CELL_DIAG45)
                        {
                                static const int odx[4][2] = {{1, 0}, {-1, 0}, {1, 0}, {-1, 0}};
                                static const int ody[4][2] = {{0, 1}, {0, 1}, {0, -1}, {0, -1}};
                                byte df = tilefillet[x][y];
                                int c = (df == FILLET_NW) ? 0 : ((df == FILLET_NE) ? 1 : ((df == FILLET_SW) ? 2 : ((df == FILLET_SE) ? 3 : -1)));
                                int fcode = (p1 & 0x8000) ? ((p1 >> 9) & 7) : 0;
                                int ccode = (p1 & 0x8000) ? ((p1 >> 12) & 7) : 0;
                                int k;
                                if (c >= 0)
                                {
                                        for (k = 0; k < 2; k++)
                                        {
                                                int nx = x + odx[c][k];
                                                int ny = y + ody[c][k];
                                                if (nx >= 0 && nx < mapwidth && ny >= 0 && ny < mapheight && tilemap[nx][ny] == 0)
                                                {
                                                        word oa = MAPSPOT(nx, ny, 0) & 0x00FF;
                                                        if (oa >= AREATILE && oa < AREATILE + NUMAREAS)
                                                                MAPSPOT(x, y, 0) = oa;
                                                        if (!opt_subfloors || fcode == 0)
                                                                tileheight[x][y].floorz = tileheight[nx][ny].floorz;
                                                        if (ccode == 0)
                                                        {
                                                                tileheight[x][y].ceilz = tileheight[nx][ny].ceilz;
                                                                if (tileheight[nx][ny].flags & TH_SKY)
                                                                        tileheight[x][y].flags |= TH_SKY;
                                                                else
                                                                        tileheight[x][y].flags &= ~TH_SKY;
                                                        }
                                                        break;
                                                }
                                        }
                                }
                                continue;
                        }
                        if (sp == CELL_WALL_NICHE)
                                continue;

                        for (d = 0; d < 4; d++)
                        {
                                int nx = x + wdx[d], ny = y + wdy[d];
                                if (nx >= 0 && nx < mapwidth && ny >= 0 && ny < mapheight &&
                                    (tilemap[nx][ny] == 0 || (tilemap[nx][ny] & 0x80)))
                                {
                                        short ncz = (tileheight[nx][ny].flags & TH_SKY)
                                                    ? (short)(TILE_UNIT_HEIGHT * 3)
                                                    : tileheight[nx][ny].ceilz;
                                        short nfz = tileheight[nx][ny].floorz;
                                        if (!foundOpen)
                                        {
                                                topZ = ncz;
                                                botZ = nfz;
                                                foundOpen = true;
                                        }
                                        else
                                        {
                                                if (ncz > topZ) topZ = ncz;
                                                if (nfz < botZ) botZ = nfz;
                                        }
                                }
                        }
                        if (foundOpen)
                        {
                                if (topZ < TILE_UNIT_HEIGHT * 2)
                                        topZ = TILE_UNIT_HEIGHT * 2;
                                tileheight[x][y].floorz = botZ;
                                tileheight[x][y].ceilz = topZ;
                        }
                        if (p1 & 0x8000)
                        {
                                int fcode = (p1 >> 9) & 7;
                                int ccode = (p1 >> 12) & 7;
                                if (sp == CELL_PILLAR && opt_subfloors && fcode != 0)
                                {
                                        switch (fcode)
                                        {
                                        case 1: tileheight[x][y].floorz = -TILE_UNIT_HEIGHT; break;
                                        case 2: tileheight[x][y].floorz = -TILE_UNIT_HEIGHT * 2; break;
                                        case 3: tileheight[x][y].floorz = -TILE_UNIT_HEIGHT * 3; break;
                                        case 4: tileheight[x][y].floorz = TILE_UNIT_HEIGHT; break;
                                        case 5: tileheight[x][y].floorz = TILE_UNIT_HEIGHT * 2; break;
                                        case 6: tileheight[x][y].floorz = TILE_UNIT_HEIGHT / 2; break;
                                        case 7: tileheight[x][y].floorz = -TILE_UNIT_HEIGHT / 2; break;
                                        }
                                }
                                if (ccode >= 1 && ccode <= 4)
                                        tileheight[x][y].ceilz = (short)(ccode * TILE_UNIT_HEIGHT);
                                else if (ccode == 5)
                                        tileheight[x][y].ceilz = TILE_UNIT_HEIGHT * 2 + (TILE_UNIT_HEIGHT / 2);
                                else if (ccode == 6)
                                        tileheight[x][y].ceilz = TILE_UNIT_HEIGHT * 3;
                        }
                }
        }

        // Pass A: compute CELL_BRIDGE deck top Z first so adjacent support columns can stop at sp_topz - 8
        for (y = 0; y < mapheight; y++)
        {
                for (x = 0; x < mapwidth; x++)
                {
                        word p1 = MAPSPOT(x, y, 1);
                        word p2 = MAPSPOT(x, y, 2);
                        int sp_hcode = ((p2 >> 6) & 3) | (((p2 >> 14) & 3) << 2);
                        short fz = tileheight[x][y].floorz;
                        short cz = tileheight[x][y].ceilz;
                        short adj_upper_fz = fz;
                        boolean has_adj_upper = false;
                        int d;
                        static const int bdx[4] = {-1, 1, 0, 0};
                        static const int bdy[4] = {0, 0, -1, 1};
                        if (tilemap[x][y] != 0 ||
                            (tileheight[x][y].special != CELL_BRIDGE && tileheight[x][y].special != CELL_TRAPDOOR))
                                continue;
                        for (d = 0; d < 4; d++)
                        {
                                int nx = x + bdx[d], ny = y + bdy[d];
                                if (nx >= 0 && nx < mapwidth && ny >= 0 && ny < mapheight && tilemap[nx][ny] == 0)
                                {
                                        short nfz = tileheight[nx][ny].floorz;
                                        if (nfz > fz && (!has_adj_upper || nfz < adj_upper_fz))
                                        {
                                                adj_upper_fz = nfz;
                                                has_adj_upper = true;
                                        }
                                }
                        }
                        {
                                short tz;
                                short max_top = (tileheight[x][y].flags & TH_ARCH_CUTOUT)
                                                ? (short)(cz + (TILE_UNIT_HEIGHT / 2)) : cz;
                                int ccode = (p1 & 0x8000) ? ((p1 >> 12) & 7) : 0;
                                if (sp_hcode == 0)
                                        tz = has_adj_upper ? adj_upper_fz : (short)(fz + TILE_UNIT_HEIGHT);
                                else if (sp_hcode == 1)
                                        tz = has_adj_upper ? adj_upper_fz : cz;
                                else if (sp_hcode >= 2 && sp_hcode <= 10)
                                {
                                        static const short br_z[9] = { -128, -64, 0, 32, 64, 96, 128, 160, 192 };
                                        tz = br_z[sp_hcode - 2];
                                }
                                else if (sp_hcode == 11 || sp_hcode == 12)
                                        tz = (short)(fz + (TILE_UNIT_HEIGHT / 2));
                                else
                                        tz = (short)(fz + TILE_UNIT_HEIGHT);
                                if (tz < fz + 8) tz = (short)(fz + 8);
                                if (ccode == 0 && !(tileheight[x][y].flags & TH_SKY) &&
                                    tileheight[x][y].ceilz < tz + TILE_UNIT_HEIGHT)
                                {
                                        tileheight[x][y].ceilz = (short)(tz + TILE_UNIT_HEIGHT);
                                        cz = tileheight[x][y].ceilz;
                                        max_top = (tileheight[x][y].flags & TH_ARCH_CUTOUT)
                                                  ? (short)(cz + (TILE_UNIT_HEIGHT / 2)) : cz;
                                }
                                if (tz > max_top) tz = max_top;
                                tileheight[x][y].sp_topz = tz;
                        }
                }
        }

        // Apply optional per-cell special height / "stop at adjacent upper floor" from Plane 2 bits 6,7,14,15
        for (y = 0; y < mapheight; y++)
        {
                for (x = 0; x < mapwidth; x++)
                {
                        word p1 = MAPSPOT(x, y, 1);
                        word p2 = MAPSPOT(x, y, 2);
                        int oid = (p1 & 0x8000) ? (p1 & 0x01FF) : 0;
                        int sp_hcode = ((p2 >> 6) & 3) | (((p2 >> 14) & 3) << 2);
                        short fz = tileheight[x][y].floorz;
                        short cz = tileheight[x][y].ceilz;
                        short adj_upper_fz = fz;
                        boolean has_adj_upper = false;
                        int d;
                        static const int sdx[4] = {-1, 1, 0, 0};
                        static const int sdy[4] = {0, 0, -1, 1};

                        if (oid == 320)
                        {
                                plat_fillet[x][y] = 0;
                                plat_bevel[x][y] = 0;
                        }

                        if (tilemap[x][y] == 0 &&
                            (tileheight[x][y].special == CELL_BRIDGE ||
                             tileheight[x][y].special == CELL_TRAPDOOR ||
                             tileheight[x][y].special == CELL_TELEPORT))
                                continue;

                        for (d = 0; d < 4; d++)
                        {
                                int nx = x + sdx[d], ny = y + sdy[d];
                                if (nx >= 0 && nx < mapwidth && ny >= 0 && ny < mapheight && tilemap[nx][ny] == 0)
                                {
                                        short nfz = (tileheight[nx][ny].special == CELL_BRIDGE)
                                                    ? (short)(tileheight[nx][ny].sp_topz - 8)
                                                    : tileheight[nx][ny].floorz;
                                        if (nfz > fz && (!has_adj_upper || nfz < adj_upper_fz))
                                        {
                                                adj_upper_fz = nfz;
                                                has_adj_upper = true;
                                        }
                                }
                        }

                        if (sp_hcode == 14)
                                tileheight[x][y].flags |= TH_NO_VAULT;

                        if (sp_hcode == 15 && tilemap[x][y] == 0)
                        {
                                short ref_cz = cz;
                                short bz;
                                if (tileheight[x][y].flags & TH_SKY)
                                {
                                        short max_wall_cz = 0;
                                        boolean has_wall_cz = false;
                                        for (d = 0; d < 4; d++)
                                        {
                                                int nx = x + sdx[d], ny = y + sdy[d];
                                                if (nx >= 0 && nx < mapwidth && ny >= 0 && ny < mapheight &&
                                                    tilemap[nx][ny] != 0 && !(tilemap[nx][ny] & 0x80))
                                                {
                                                        word np1 = MAPSPOT(nx, ny, 1);
                                                        int ncc = (np1 & 0x8000) ? ((np1 >> 12) & 7) : 0;
                                                        if (ncc >= 1 && ncc <= 5)
                                                        {
                                                                short ncz = tileheight[nx][ny].ceilz;
                                                                if (!has_wall_cz || ncz > max_wall_cz)
                                                                {
                                                                        max_wall_cz = ncz;
                                                                        has_wall_cz = true;
                                                                }
                                                        }
                                                }
                                        }
                                        if (has_wall_cz)
                                        {
                                                ref_cz = max_wall_cz;
                                                tileheight[x][y].ceilz = ref_cz;
                                        }
                                }
                                tileheight[x][y].flags2 |= TH2_HANGING;
                                if (tileheight[x][y].special == CELL_FLOOR_SPRITE)
                                {
                                        short thick = (tileheight[x][y].flags2 & TH2_FSPR_THICK) ? 4 : 0;
                                        tileheight[x][y].sp_topz = (short)(ref_cz - thick);
                                }
                                else if (tileheight[x][y].special == CELL_LIGHT)
                                {
                                        short wz = (short)(ref_cz - 4);
                                        if (wz < fz + 2) wz = (short)(fz + 2);
                                        tileheight[x][y].sp_topz = wz;
                                }
                                else if (tileheight[x][y].special == CELL_GROIN_VAULT)
                                {
                                        bz = (short)(ref_cz - (TILE_UNIT_HEIGHT / 2));
                                        if (bz < fz + MIN_HEADROOM)
                                                bz = (short)(fz + MIN_HEADROOM);
                                        if (bz > ref_cz)
                                                bz = ref_cz;
                                        tileheight[x][y].ceilz = bz;
                                        tileheight[x][y].sp_topz = ref_cz;
                                        tileheight[x][y].flags |= TH_ARCH_CUTOUT;
                                }
                                else
                                {
                                        bz = (short)(ref_cz - (TILE_UNIT_HEIGHT / 2));
                                        if (bz < fz + MIN_HEADROOM)
                                                bz = (short)(fz + MIN_HEADROOM);
                                        if (bz > ref_cz)
                                                bz = ref_cz;
                                        tileheight[x][y].sp_topz = bz;
                                }
                        }
                        else if (tileheight[x][y].special == CELL_LIGHT)
                        {
                                short wz;
                                short max_top = (tileheight[x][y].flags & TH_ARCH_CUTOUT)
                                                ? (short)(cz + (TILE_UNIT_HEIGHT / 2)) : cz;
                                byte anc = tilefillet[x][y];
                                if (sp_hcode == 0)
                                        wz = (anc >= 1 && anc <= 4) ? (short)((fz + cz) / 2) : (short)(fz + 4);
                                else if (sp_hcode == 1 && has_adj_upper)
                                        wz = (short)(adj_upper_fz + 4);
                                else if (sp_hcode >= 2 && sp_hcode <= 10)
                                {
                                        static const short br_z[9] = { -128, -64, 0, 32, 64, 96, 128, 160, 192 };
                                        wz = br_z[sp_hcode - 2];
                                }
                                else if (sp_hcode == 11 || sp_hcode == 12)
                                        wz = (short)(fz + (TILE_UNIT_HEIGHT / 2));
                                else if (sp_hcode == 13)
                                        wz = (short)(fz + TILE_UNIT_HEIGHT);
                                else
                                        wz = (anc >= 1 && anc <= 4) ? (short)((fz + cz) / 2) : (short)(fz + 4);
                                if (wz < fz + 2) wz = (short)(fz + 2);
                                if (wz > max_top - 2) wz = (short)(max_top - 2);
                                if (wz < fz) wz = fz;
                                tileheight[x][y].sp_topz = wz;
                        }
                        else if (tileheight[x][y].special == CELL_FLOOR_SPRITE)
                        {
                                short thick = (tileheight[x][y].flags2 & TH2_FSPR_THICK) ? 4 : 0;
                                short bot = fz;
                                short max_top = (tileheight[x][y].flags & TH_ARCH_CUTOUT)
                                                ? (short)(cz + (TILE_UNIT_HEIGHT / 2)) : cz;
                                if (sp_hcode == 1 && has_adj_upper)
                                        bot = adj_upper_fz;
                                else if (sp_hcode >= 2 && sp_hcode <= 10)
                                {
                                        static const short br_z[9] = { -128, -64, 0, 32, 64, 96, 128, 160, 192 };
                                        bot = br_z[sp_hcode - 2];
                                }
                                else if (sp_hcode == 11 || sp_hcode == 12)
                                {
                                        bot = (short)(fz + (TILE_UNIT_HEIGHT / 2));
                                        tileheight[x][y].flags2 |= TH2_OFFSET32;
                                }
                                else if (sp_hcode == 13)
                                {
                                        bot = (short)(fz + TILE_UNIT_HEIGHT);
                                        tileheight[x][y].flags2 |= (TH2_OFFSET32 | TH2_OFFSET64);
                                }
                                if (bot < fz) bot = fz;
                                if (bot + thick > max_top) bot = (short)(max_top - thick);
                                if (bot < fz) bot = fz;
                                tileheight[x][y].sp_topz = (short)(bot + thick);
                        }
                        else if (sp_hcode == 1)
                        {
                                tileheight[x][y].sp_topz = has_adj_upper ? adj_upper_fz : cz;
                        }
                        else if (sp_hcode >= 2 && sp_hcode <= 13)
                        {
                                short tz = cz;
                                switch (sp_hcode)
                                {
                                case 2:  tz = -TILE_UNIT_HEIGHT * 2; break;
                                case 3:  tz = -TILE_UNIT_HEIGHT; break;
                                case 4:  tz = 0; break;
                                case 5:  tz = TILE_UNIT_HEIGHT / 2; break;
                                case 6:  tz = TILE_UNIT_HEIGHT; break;
                                case 7:  tz = TILE_UNIT_HEIGHT + (TILE_UNIT_HEIGHT / 2); break;
                                case 8:  tz = TILE_UNIT_HEIGHT * 2; break;
                                case 9:  tz = TILE_UNIT_HEIGHT * 2 + (TILE_UNIT_HEIGHT / 2); break;
                                case 10: tz = TILE_UNIT_HEIGHT * 3; break;
                                case 11:
                                        if (tileheight[x][y].special == CELL_PANEL)
                                        {
                                                tz = fz + TILE_UNIT_HEIGHT + (TILE_UNIT_HEIGHT / 2);
                                                tileheight[x][y].flags2 |= TH2_OFFSET32;
                                        }
                                        else
                                        {
                                                tz = fz + TILE_UNIT_HEIGHT;
                                                if (tilemap[x][y] == 0)
                                                        tileheight[x][y].flags2 |= TH2_OFFSET32;
                                        }
                                        break;
                                case 12:
                                        if (tileheight[x][y].special == CELL_PANEL)
                                        {
                                                tz = fz + TILE_UNIT_HEIGHT + (TILE_UNIT_HEIGHT / 2);
                                                tileheight[x][y].flags2 |= TH2_OFFSET32;
                                        }
                                        else
                                                tz = fz + (TILE_UNIT_HEIGHT / 2);
                                        break;
                                case 13:
                                        if (tileheight[x][y].special == CELL_PANEL)
                                        {
                                                tz = fz + TILE_UNIT_HEIGHT * 2;
                                                tileheight[x][y].flags2 |= (TH2_OFFSET32 | TH2_OFFSET64);
                                        }
                                        else
                                                tz = fz + TILE_UNIT_HEIGHT;
                                        break;
                                }
                                {
                                        short max_top = (tileheight[x][y].flags & TH_ARCH_CUTOUT)
                                                        ? (short)(cz + (TILE_UNIT_HEIGHT / 2)) : cz;
                                        if (tz < fz) tz = fz;
                                        if (tz > max_top) tz = max_top;
                                        tileheight[x][y].sp_topz = tz;
                                }
                        }
                        else
                        {
                                int ccode = (p1 & 0x8000) ? ((p1 >> 12) & 7) : 0;
                                if (tilemap[x][y] != 0 && !(tilemap[x][y] & 0x80) &&
                                    tileheight[x][y].special != CELL_WALL_NICHE &&
                                    !(ccode >= 1 && ccode <= 6))
                                {
                                        tileheight[x][y].sp_topz = TILE_UNIT_HEIGHT * 4;
                                }
                                else if (tilemap[x][y] == 0 &&
                                         tileheight[x][y].special == CELL_QUARTERBOX &&
                                         (tilefillet[x][y] & 0x60))
                                {
                                        short max_top = (tileheight[x][y].flags & TH_ARCH_CUTOUT)
                                                        ? (short)(cz + (TILE_UNIT_HEIGHT / 2)) : cz;
                                        short tz = (short)(fz + (TILE_UNIT_HEIGHT / 2));
                                        if (tz > max_top) tz = max_top;
                                        tileheight[x][y].sp_topz = tz;
                                }
                                else
                                {
                                        tileheight[x][y].sp_topz = (tilemap[x][y] == 0 &&
                                                (plat_fillet[x][y] || plat_bevel[x][y]) && has_adj_upper)
                                                ? adj_upper_fz : cz;
                                }
                        }
                        if (tilemap[x][y] == 0 && tileheight[x][y].special == CELL_GROIN_VAULT &&
                            !(tileheight[x][y].flags2 & TH2_HANGING))
                                tileheight[x][y].sp_topz = (short)(tileheight[x][y].ceilz + (TILE_UNIT_HEIGHT / 2));

                        if (tilemap[x][y] == 0 && tilefillet[x][y] != 0)
                        {
                                byte sp = tileheight[x][y].special;
                                if ((sp == CELL_FILL90 || sp == CELL_FULL90) &&
                                    has_adj_upper && tileheight[x][y].sp_topz <= adj_upper_fz)
                                {
                                        plat_fillet[x][y] |= tilefillet[x][y];
                                }
                                else if (sp == CELL_BEVEL90)
                                {
                                        plat_bevel[x][y] |= tilefillet[x][y];
                                }
                        }
                }
        }

        // Propagate lowered explicit courtyard wall height across connected hanging sky spans
        {
                int pass, changed = 1;
                static const int hdx[4] = {-1, 1, 0, 0};
                static const int hdy[4] = {0, 0, -1, 1};
                for (pass = 0; pass < 16 && changed; pass++)
                {
                        changed = 0;
                        for (y = 0; y < mapheight; y++)
                        {
                                for (x = 0; x < mapwidth; x++)
                                {
                                        if (tilemap[x][y] == 0 &&
                                            (tileheight[x][y].flags & TH_SKY) &&
                                            (tileheight[x][y].flags2 & TH2_HANGING))
                                        {
                                                int d;
                                                for (d = 0; d < 4; d++)
                                                {
                                                        int nx = x + hdx[d], ny = y + hdy[d];
                                                        if (nx >= 0 && nx < mapwidth && ny >= 0 && ny < mapheight &&
                                                            tilemap[nx][ny] == 0 &&
                                                            (tileheight[nx][ny].flags & TH_SKY) &&
                                                            (tileheight[nx][ny].flags2 & TH2_HANGING) &&
                                                            tileheight[nx][ny].ceilz < tileheight[x][y].ceilz)
                                                        {
                                                                short ncz = tileheight[nx][ny].ceilz;
                                                                short nbz = (short)(ncz - (TILE_UNIT_HEIGHT / 2));
                                                                if (nbz < tileheight[x][y].floorz + MIN_HEADROOM)
                                                                        nbz = (short)(tileheight[x][y].floorz + MIN_HEADROOM);
                                                                if (nbz > ncz) nbz = ncz;
                                                                tileheight[x][y].ceilz = ncz;
                                                                tileheight[x][y].sp_topz = nbz;
                                                                changed = 1;
                                                        }
                                                }
                                        }
                                }
                        }
                }
        }

        if (opt_floor_mode != 2)
                ApplyFlatFloorModePass ();
        else
                opt_high_ceil = true;

        // Per-cell Floor & Ceiling texture overrides from Plane 2 (0 = auto area texture)
        for (y = 0; y < mapheight; y++)
        {
                for (x = 0; x < mapwidth; x++)
                {
                        int idx = (y << mapshift) + x;
                        word atile = MAPSPOT(x, y, 0);
                        word solid_w = (walltex_map[x][y] > 0 && walltex_map[x][y] < MAXWALLTILES)
                                       ? walltex_map[x][y] : (word)(tilemap[x][y] & 63);
                        int def_pic = (tilemap[x][y] != 0 && !(tilemap[x][y] & 0x80) && tilemap[x][y] != 64)
                                      ? horizwall[PlainWallTile(solid_w)]
                                      : ((atile >= AREATILE && atile < AREATILE + NUMAREAS)
                                         ? area_floor_tex[atile - AREATILE] : horizwall[35]);
                        word p2 = MAPSPOT(x, y, 2);
                        int f_tile = (floor_tex_map[x][y] > 0) ? (int)floor_tex_map[x][y] : (p2 & 63);
                        int c_tile = (ceil_tex_map[x][y] > 0) ? (int)ceil_tex_map[x][y] : ((p2 >> 8) & 63);
                        byte sp = tileheight[x][y].special;
                        if (sp == CELL_PANEL)
                        {
                                if (tileheight[x][y].archtex == 0)
                                {
                                        int dom_w = (atile >= AREATILE && atile < AREATILE + NUMAREAS)
                                                    ? area_dom_wall[atile - AREATILE] : 1;
                                        tileheight[x][y].archtex = (word)(dom_w > 0 ? dom_w : 1);
                                }
                                c_tile = 0;
                        }
                        else if (sp == CELL_BRIDGE || sp == CELL_TRAPDOOR)
                        {
                                if (tileheight[x][y].archtex == 0)
                                {
                                        if (sp == CELL_TRAPDOOR)
                                                tileheight[x][y].archtex = (word)(c_tile > 0 ? c_tile : 35);
                                        else if (f_tile > 0)
                                                tileheight[x][y].archtex = (word)f_tile;
                                        else if (c_tile > 0)
                                                tileheight[x][y].archtex = (word)c_tile;
                                        else
                                        {
                                                int dom_w = (atile >= AREATILE && atile < AREATILE + NUMAREAS)
                                                            ? area_dom_wall[atile - AREATILE] : 1;
                                                tileheight[x][y].archtex = (word)(dom_w > 0 ? dom_w : 1);
                                        }
                                }
                                c_tile = 0;
                        }
                        else if ((sp == CELL_OPEN_PILLAR || sp == CELL_QUARTERBOX || sp == CELL_SMALLBOX ||
                                  sp == CELL_QUARTERCOL || sp == CELL_CONCAVE32) && tileheight[x][y].archtex > 0)
                        {
                                boolean is_float_slab = (sp == CELL_QUARTERBOX && (tilefillet[x][y] & 0x60) &&
                                                         tileheight[x][y].sp_topz > tileheight[x][y].floorz + (TILE_UNIT_HEIGHT / 2));
                                if ((tileheight[x][y].flags2 & TH2_HANGING) || is_float_slab)
                                {
                                        if (c_tile == 0)
                                                c_tile = tileheight[x][y].archtex;
                                }
                                else
                                        c_tile = 0;
                        }
                        if (strip_plat_ceil[x][y])
                                c_tile = 0;
                        tile_floor_pic[idx] = (f_tile > 0) ? (word)horizwall[f_tile] : (word)def_pic;
                        tile_ceil_pic[idx]  = (c_tile > 0) ? (word)horizwall[c_tile] : (word)def_pic;
                }
        }

        // Propagate room ceiling texture onto removed bridge / platform tiles
        if (opt_floor_mode != 2)
        {
                static byte plat_done[MAPSIZE][MAPSIZE];
                static const int pcdx[4] = {-1, 1, 0, 0};
                static const int pcdy[4] = {0, 0, -1, 1};
                int pass;
                memset (plat_done, 0, sizeof(plat_done));
                for (pass = 0; pass < 8; pass++)
                {
                        boolean any_rem = false;
                        for (y = 0; y < mapheight; y++)
                        {
                                for (x = 0; x < mapwidth; x++)
                                {
                                        int d;
                                        word atile;
                                        if (!strip_plat_ceil[x][y] || plat_done[x][y])
                                                continue;
                                        atile = MAPSPOT(x, y, 0);
                                        for (d = 0; d < 4; d++)
                                        {
                                                int nx = x + pcdx[d], ny = y + pcdy[d];
                                                if (nx >= 0 && nx < mapwidth && ny >= 0 && ny < mapheight &&
                                                    tilemap[nx][ny] == 0 &&
                                                    (!strip_plat_ceil[nx][ny] || plat_done[nx][ny]) &&
                                                    !(tileheight[nx][ny].flags2 & TH2_HANGING) &&
                                                    MAPSPOT(nx, ny, 0) == atile)
                                                {
                                                        tile_ceil_pic[(y << mapshift) + x] = tile_ceil_pic[(ny << mapshift) + nx];
                                                        plat_done[x][y] = 1;
                                                        break;
                                                }
                                        }
                                        if (!plat_done[x][y])
                                                any_rem = true;
                                }
                        }
                        if (!any_rem)
                                break;
                }
        }

        InitTrapdoors();

        // Collect lights from ext_lights (WMX2) and cell_light_map / CELL_LIGHT (compatible with niches, specials, and grid junctions)
        {
                int pass_lt;
                for (pass_lt = 0; pass_lt < ext_light_cnt + MAPSIZE * MAPSIZE && point_light_cnt < MAX_POINT_LIGHTS; pass_lt++)
                {
                        int x, y;
                        byte subx = 32, suby = 32, anc = 0, hc = 0;
                        boolean is_ext = (pass_lt < ext_light_cnt);
                        boolean use_sub = false;
                        boolean valid_cell = false;
                        int ref_tx, ref_ty;
                        byte sp;
                        long lx, ly;
                        byte eff_anc;
                        short fz, cz, max_top, wz;
                        int dx, dy;
                        pointlight_t *pl;

                        if (is_ext)
                        {
                                x = (int)ext_lights[pass_lt].tx;
                                y = (int)ext_lights[pass_lt].ty;
                                subx = ext_lights[pass_lt].subx;
                                suby = ext_lights[pass_lt].suby;
                                anc = ext_lights[pass_lt].anchor;
                                hc = ext_lights[pass_lt].hcode;
                                if ((unsigned)x >= (unsigned)mapwidth || (unsigned)y >= (unsigned)mapheight)
                                        continue;
                        }
                        else
                        {
                                int ci = pass_lt - ext_light_cnt;
                                x = ci % MAPSIZE;
                                y = ci / MAPSIZE;
                                if (x >= mapwidth || y >= mapheight)
                                        continue;
                                if (!cell_light_map[x][y].active && tileheight[x][y].special != CELL_LIGHT)
                                        continue;
                                anc = cell_light_map[x][y].active ? cell_light_map[x][y].anchor : tilefillet[x][y];
                                if (cell_light_map[x][y].active)
                                        hc = cell_light_map[x][y].hcode;
                                else
                                {
                                        word p2 = MAPSPOT(x, y, 2);
                                        int sph = ((p2 >> 6) & 3) | (((p2 >> 14) & 3) << 2);
                                        if (sph == 15)                      hc = 4;
                                        else if (sph == 11 || sph == 12)    hc = 2;
                                        else if (sph == 13)                 hc = 3;
                                        else if (sph >= 2 && sph <= 10)     hc = (byte)(sph + 3);
                                        else                                hc = 0;
                                }
                        }

                        use_sub = (anc == 7 || subx != 32 || suby != 32);
                        ref_tx = x;
                        ref_ty = y;
                        sp = tileheight[x][y].special;
                        valid_cell = (tilemap[x][y] == 0) || (sp == CELL_WALL_NICHE) || (sp == CELL_DIAG45);

                        if (use_sub)
                        {
                                long wx0 = ((long)x << TILESHIFT) + ((long)subx << 10);
                                long wy0 = ((long)y << TILESHIFT) + ((long)suby << 10);
                                int ntx = (int)(wx0 >> TILESHIFT), nty = (int)(wy0 >> TILESHIFT);
                                lx = wx0;
                                ly = wy0;
                                eff_anc = anc;
                                if (ntx >= 0 && ntx < mapwidth && nty >= 0 && nty < mapheight &&
                                    (tilemap[ntx][nty] == 0 || tileheight[ntx][nty].special == CELL_WALL_NICHE ||
                                     tileheight[ntx][nty].special == CELL_DIAG45))
                                {
                                        ref_tx = ntx;
                                        ref_ty = nty;
                                        valid_cell = true;
                                }
                                if (!valid_cell || subx == 0 || subx == 64 || suby == 0 || suby == 64)
                                {
                                        for (dx = -1; dx <= 1; dx++)
                                        {
                                                for (dy = -1; dy <= 1; dy++)
                                                {
                                                        int cx = x + dx, cy = y + dy;
                                                        long gx0, gx1, gy0, gy1;
                                                        if (cx < 0 || cx >= mapwidth || cy < 0 || cy >= mapheight)
                                                                continue;
                                                        if (tilemap[cx][cy] != 0 &&
                                                            tileheight[cx][cy].special != CELL_WALL_NICHE &&
                                                            tileheight[cx][cy].special != CELL_DIAG45)
                                                                continue;
                                                        gx0 = (long)cx << TILESHIFT; gx1 = gx0 + 65536L;
                                                        gy0 = (long)cy << TILESHIFT; gy1 = gy0 + 65536L;
                                                        if (wx0 >= gx0 - 4096L && wx0 <= gx1 + 4096L &&
                                                            wy0 >= gy0 - 4096L && wy0 <= gy1 + 4096L)
                                                        {
                                                                if (!valid_cell || tilemap[ref_tx][ref_ty] != 0)
                                                                {
                                                                        ref_tx = cx;
                                                                        ref_ty = cy;
                                                                        valid_cell = true;
                                                                }
                                                        }
                                                }
                                        }
                                }
                                if (!valid_cell)
                                        continue;
                                if (((lx & 65535L) == 0L || (ly & 65535L) == 0L))
                                {
                                        long kx = lx >> TILESHIFT, ky = ly >> TILESHIFT;
                                        if ((lx & 65535L) == 0L && kx > 0 && kx < mapwidth)
                                        {
                                                int ty_chk = (int)((ky >= 0 && ky < mapheight) ? ky : ref_ty);
                                                boolean r_sol = (ty_chk >= 0 && ty_chk < mapheight) &&
                                                                (tilemap[kx][ty_chk] != 0 && !(tilemap[kx][ty_chk] & 0x80) &&
                                                                 tileheight[kx][ty_chk].special != CELL_WALL_NICHE);
                                                boolean l_sol = (ty_chk >= 0 && ty_chk < mapheight) &&
                                                                (tilemap[kx - 1][ty_chk] != 0 && !(tilemap[kx - 1][ty_chk] & 0x80) &&
                                                                 tileheight[kx - 1][ty_chk].special != CELL_WALL_NICHE);
                                                boolean r_m1 = (ty_chk > 0) &&
                                                               (tilemap[kx][ty_chk - 1] != 0 && !(tilemap[kx][ty_chk - 1] & 0x80) &&
                                                                tileheight[kx][ty_chk - 1].special != CELL_WALL_NICHE);
                                                boolean l_m1 = (ty_chk > 0) &&
                                                               (tilemap[kx - 1][ty_chk - 1] != 0 && !(tilemap[kx - 1][ty_chk - 1] & 0x80) &&
                                                                tileheight[kx - 1][ty_chk - 1].special != CELL_WALL_NICHE);
                                                if ((ly & 65535L) == 0L)
                                                {
                                                        if ((l_sol || l_m1) && (!r_sol || !r_m1)) lx += 1024L;
                                                        else if ((r_sol || r_m1) && (!l_sol || !l_m1)) lx -= 1024L;
                                                }
                                                else
                                                {
                                                        if (r_sol && !l_sol) lx -= 1024L;
                                                        else if (l_sol && !r_sol) lx += 1024L;
                                                }
                                        }
                                        if ((ly & 65535L) == 0L && ky > 0 && ky < mapheight)
                                        {
                                                int tx_chk = (int)((kx >= 0 && kx < mapwidth) ? kx : ref_tx);
                                                boolean b_sol = (tx_chk >= 0 && tx_chk < mapwidth) &&
                                                                (tilemap[tx_chk][ky] != 0 && !(tilemap[tx_chk][ky] & 0x80) &&
                                                                 tileheight[tx_chk][ky].special != CELL_WALL_NICHE);
                                                boolean t_sol = (tx_chk >= 0 && tx_chk < mapwidth) &&
                                                                (tilemap[tx_chk][ky - 1] != 0 && !(tilemap[tx_chk][ky - 1] & 0x80) &&
                                                                 tileheight[tx_chk][ky - 1].special != CELL_WALL_NICHE);
                                                boolean b_m1 = (tx_chk > 0) &&
                                                               (tilemap[tx_chk - 1][ky] != 0 && !(tilemap[tx_chk - 1][ky] & 0x80) &&
                                                                tileheight[tx_chk - 1][ky].special != CELL_WALL_NICHE);
                                                boolean t_m1 = (tx_chk > 0) &&
                                                               (tilemap[tx_chk - 1][ky - 1] != 0 && !(tilemap[tx_chk - 1][ky - 1] & 0x80) &&
                                                                tileheight[tx_chk - 1][ky - 1].special != CELL_WALL_NICHE);
                                                if ((wx0 & 65535L) == 0L)
                                                {
                                                        if ((t_sol || t_m1) && (!b_sol || !b_m1)) ly += 1024L;
                                                        else if ((b_sol || b_m1) && (!t_sol || !t_m1)) ly -= 1024L;
                                                }
                                                else
                                                {
                                                        if (b_sol && !t_sol) ly -= 1024L;
                                                        else if (t_sol && !b_sol) ly += 1024L;
                                                }
                                        }
                                        ntx = (int)(lx >> TILESHIFT);
                                        nty = (int)(ly >> TILESHIFT);
                                        if (ntx >= 0 && ntx < mapwidth && nty >= 0 && nty < mapheight &&
                                            (tilemap[ntx][nty] == 0 || tileheight[ntx][nty].special == CELL_WALL_NICHE ||
                                             tileheight[ntx][nty].special == CELL_DIAG45))
                                        {
                                                ref_tx = ntx;
                                                ref_ty = nty;
                                        }
                                }
                                fz = GetPointTileFloorZ(ref_tx, ref_ty, lx, ly);
                                cz = GetPointTileCeilZ(ref_tx, ref_ty, lx, ly);
                                if (subx == 0 || subx == 64 || suby == 0 || suby == 64)
                                {
                                        for (dx = -1; dx <= 1; dx++)
                                        {
                                                for (dy = -1; dy <= 1; dy++)
                                                {
                                                        int cx = x + dx, cy = y + dy;
                                                        long gx0, gx1, gy0, gy1;
                                                        short ncz, nfz;
                                                        if (cx < 0 || cx >= mapwidth || cy < 0 || cy >= mapheight)
                                                                continue;
                                                        if (tilemap[cx][cy] != 0)
                                                                continue;
                                                        gx0 = (long)cx << TILESHIFT; gx1 = gx0 + 65536L;
                                                        gy0 = (long)cy << TILESHIFT; gy1 = gy0 + 65536L;
                                                        if (wx0 >= gx0 - 4096L && wx0 <= gx1 + 4096L &&
                                                            wy0 >= gy0 - 4096L && wy0 <= gy1 + 4096L)
                                                        {
                                                                nfz = GetPointTileFloorZ(cx, cy, lx, ly);
                                                                ncz = GetPointTileCeilZ(cx, cy, lx, ly);
                                                                if (ncz > cz) cz = ncz;
                                                                if (nfz < fz) fz = nfz;
                                                        }
                                                }
                                        }
                                }
                                sp = tileheight[ref_tx][ref_ty].special;
                        }
                        else
                        {
                                if (!valid_cell)
                                        continue;
                                lx = ((long)x << TILESHIFT) + 32768L;
                                ly = ((long)y << TILESHIFT) + 32768L;
                                eff_anc = anc;
                                if (sp == CELL_WALL_NICHE)
                                {
                                        int ndir = (tileheight[x][y].flags & TH_DIR_MASK) >> 1;
                                        if (eff_anc == 5 || eff_anc == 6)
                                        {
                                                if (ndir == 0)      eff_anc = (eff_anc == 5) ? 4 : 2;
                                                else if (ndir == 1) eff_anc = (eff_anc == 5) ? 1 : 3;
                                                else if (ndir == 2) eff_anc = (eff_anc == 5) ? 2 : 4;
                                                else                eff_anc = (eff_anc == 5) ? 3 : 1;
                                        }
                                        if (ndir == 0)
                                        {
                                                if (eff_anc == 2)      { lx = ((long)x << TILESHIFT) + 63488L; ly = ((long)y << TILESHIFT) + 16384L; }
                                                else if (eff_anc == 4) { lx = ((long)x << TILESHIFT) + 2048L;  ly = ((long)y << TILESHIFT) + 16384L; }
                                                else                   { ly = ((long)y << TILESHIFT) + 30720L; eff_anc = 3; }
                                        }
                                        else if (ndir == 1)
                                        {
                                                if (eff_anc == 1)      { lx = ((long)x << TILESHIFT) + 49152L; ly = ((long)y << TILESHIFT) + 2048L; }
                                                else if (eff_anc == 3) { lx = ((long)x << TILESHIFT) + 49152L; ly = ((long)y << TILESHIFT) + 63488L; }
                                                else                   { lx = ((long)x << TILESHIFT) + 34816L; eff_anc = 4; }
                                        }
                                        else if (ndir == 2)
                                        {
                                                if (eff_anc == 2)      { lx = ((long)x << TILESHIFT) + 63488L; ly = ((long)y << TILESHIFT) + 49152L; }
                                                else if (eff_anc == 4) { lx = ((long)x << TILESHIFT) + 2048L;  ly = ((long)y << TILESHIFT) + 49152L; }
                                                else                   { ly = ((long)y << TILESHIFT) + 34816L; eff_anc = 1; }
                                        }
                                        else
                                        {
                                                if (eff_anc == 1)      { lx = ((long)x << TILESHIFT) + 16384L; ly = ((long)y << TILESHIFT) + 2048L; }
                                                else if (eff_anc == 3) { lx = ((long)x << TILESHIFT) + 16384L; ly = ((long)y << TILESHIFT) + 63488L; }
                                                else                   { lx = ((long)x << TILESHIFT) + 30720L; eff_anc = 2; }
                                        }
                                }
                                else
                                {
                                        if (eff_anc == 0 && (sp == CELL_NICCHIA || sp == CELL_FILL180))
                                        {
                                                int odx[4] = {0, 1, 0, -1};
                                                int ody[4] = {-1, 0, 1, 0};
                                                int open_dir = -1, open_cnt = 0, d;
                                                for (d = 0; d < 4; d++)
                                                {
                                                        int nx = x + odx[d], ny = y + ody[d];
                                                        if (nx >= 0 && nx < mapwidth && ny >= 0 && ny < mapheight &&
                                                            (tilemap[nx][ny] == 0 || (tilemap[nx][ny] & 0x80)))
                                                        {
                                                                open_dir = d;
                                                                open_cnt++;
                                                        }
                                                }
                                                if (open_cnt == 1)
                                                        eff_anc = (byte)((open_dir ^ 2) + 1);
                                        }
                                        else if (eff_anc == 5 || eff_anc == 6)
                                        {
                                                boolean wL = (x > 0 && tilemap[x - 1][y] != 0 && !(tilemap[x - 1][y] & 0x80));
                                                boolean wR = (x < mapwidth - 1 && tilemap[x + 1][y] != 0 && !(tilemap[x + 1][y] & 0x80));
                                                boolean wU = (y > 0 && tilemap[x][y - 1] != 0 && !(tilemap[x][y - 1] & 0x80));
                                                boolean wD = (y < mapheight - 1 && tilemap[x][y + 1] != 0 && !(tilemap[x][y + 1] & 0x80));
                                                if (wL && wR)      eff_anc = (eff_anc == 5) ? 4 : 2;
                                                else if (wU && wD) eff_anc = (eff_anc == 5) ? 1 : 3;
                                                else if (wL)       eff_anc = 4;
                                                else if (wR)       eff_anc = 2;
                                                else if (wU)       eff_anc = 1;
                                                else if (wD)       eff_anc = 3;
                                                else               eff_anc = (eff_anc == 5) ? 4 : 2;
                                        }
                                        if (eff_anc == 1)      ly = ((long)y << TILESHIFT) + 2048L;
                                        else if (eff_anc == 2) lx = ((long)x << TILESHIFT) + 63488L;
                                        else if (eff_anc == 3) ly = ((long)y << TILESHIFT) + 63488L;
                                        else if (eff_anc == 4) lx = ((long)x << TILESHIFT) + 2048L;
                                }
                                fz = GetPointTileFloorZ(ref_tx, ref_ty, lx, ly);
                                cz = GetPointTileCeilZ(ref_tx, ref_ty, lx, ly);
                        }

                        pl = &point_lights[point_light_cnt++];
                        max_top = (tileheight[ref_tx][ref_ty].flags & TH_ARCH_CUTOUT)
                                  ? (short)(cz + (TILE_UNIT_HEIGHT / 2)) : cz;
                        if (hc == 4)
                                wz = (short)(cz - 4);
                        else if (hc == 1)
                                wz = (short)(fz + 4);
                        else if (hc == 2)
                                wz = (short)(fz + (TILE_UNIT_HEIGHT / 2));
                        else if (hc == 3)
                                wz = (short)(fz + TILE_UNIT_HEIGHT);
                        else if (hc >= 5 && hc <= 13)
                        {
                                static const short br_z[9] = { -128, -64, 0, 32, 64, 96, 128, 160, 192 };
                                wz = br_z[hc - 5];
                        }
                        else if (sp == CELL_WALL_NICHE || sp == CELL_NICCHIA || sp == CELL_FILL180 || eff_anc >= 1)
                        {
                                wz = (short)((fz + cz) / 2);
                        }
                        else
                                wz = (short)(fz + 4);

                        if (wz < fz + 2) wz = (short)(fz + 2);
                        if (wz > max_top - 2) wz = (short)(max_top - 2);
                        if (wz < fz) wz = fz;

                        pl->wx = lx;
                        pl->wy = ly;
                        pl->x64 = lx >> 10;
                        pl->y64 = ly >> 10;
                        pl->wz = wz;
                        pl->tx = (byte)ref_tx;
                        pl->ty = (byte)ref_ty;
                        pl->anchor = eff_anc;
                        {
                                int ow_l = 0, ow_r = 0, oh_u = 0, oh_d = 0, k;
                                for (k = 1; k <= 5 && ref_tx - k >= 0 && (tilemap[ref_tx - k][ref_ty] == 0 || (tilemap[ref_tx - k][ref_ty] & 0x80)); k++) ow_l++;
                                for (k = 1; k <= 5 && ref_tx + k < mapwidth && (tilemap[ref_tx + k][ref_ty] == 0 || (tilemap[ref_tx + k][ref_ty] & 0x80)); k++) ow_r++;
                                for (k = 1; k <= 5 && ref_ty - k >= 0 && (tilemap[ref_tx][ref_ty - k] == 0 || (tilemap[ref_tx][ref_ty - k] & 0x80)); k++) oh_u++;
                                for (k = 1; k <= 5 && ref_ty + k < mapheight && (tilemap[ref_tx][ref_ty + k] == 0 || (tilemap[ref_tx][ref_ty + k] & 0x80)); k++) oh_d++;
                                pl->is_enclosed = ((1 + ow_l + ow_r) <= 3 || (1 + oh_u + oh_d) <= 3) ? 1 : 0;
                        }
                        memset(pl->reach, 0, sizeof(pl->reach));
                        if (!is_ext && sp == CELL_LIGHT)
                                tilefillet[ref_tx][ref_ty] = 0;

                        for (dy = -2; dy <= 2; dy++)
                        {
                                for (dx = -2; dx <= 2; dx++)
                                {
                                        int nx = ref_tx + dx, ny = ref_ty + dy;
                                        long tx0, tx1, ty0, ty1, px, py;
                                        long dx_min, dy_min;
                                        boolean reach_ok = false;
                                        if (nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
                                                continue;
                                        dx_min = (pl->x64 < ((long)nx << 6)) ? (((long)nx << 6) - pl->x64)
                                                 : ((pl->x64 > ((long)(nx + 1) << 6) - 1L) ? (pl->x64 - ((long)(nx + 1) << 6) + 1L) : 0L);
                                        dy_min = (pl->y64 < ((long)ny << 6)) ? (((long)ny << 6) - pl->y64)
                                                 : ((pl->y64 > ((long)(ny + 1) << 6) - 1L) ? (pl->y64 - ((long)(ny + 1) << 6) + 1L) : 0L);
                                        if (dx_min * dx_min + dy_min * dy_min > 9216L)
                                                continue;
                                        tx0 = ((long)nx << 6) + 2L;
                                        tx1 = ((long)(nx + 1) << 6) - 2L;
                                        ty0 = ((long)ny << 6) + 2L;
                                        ty1 = ((long)(ny + 1) << 6) - 2L;
                                        if (tileheight[nx][ny].special == CELL_WALL_NICHE)
                                        {
                                                int nd = (tileheight[nx][ny].flags & TH_DIR_MASK) >> 1;
                                                px = ((long)nx << 6) + ((nd == 1) ? 48L : ((nd == 3) ? 16L : 32L));
                                                py = ((long)ny << 6) + ((nd == 2) ? 48L : ((nd == 0) ? 16L : 32L));
                                                reach_ok = IsPointLightVisible2D(ref_tx, ref_ty, pl->x64, pl->y64, px, py);
                                        }
                                        else
                                        {
                                                px = (pl->x64 < tx0) ? tx0 : ((pl->x64 > tx1) ? tx1 : pl->x64);
                                                py = (pl->y64 < ty0) ? ty0 : ((pl->y64 > ty1) ? ty1 : pl->y64);
                                                if (nx == ref_tx && ny == ref_ty)
                                                        reach_ok = true;
                                                else
                                                {
                                                        long cx64 = ((long)nx << 6) + 32L;
                                                        long cy64 = ((long)ny << 6) + 32L;
                                                        reach_ok = IsPointLightVisible2D(ref_tx, ref_ty, pl->x64, pl->y64, px, py) ||
                                                                   IsPointLightVisible2D(ref_tx, ref_ty, pl->x64, pl->y64, cx64, cy64);
                                                }
                                        }
                                        if (reach_ok)
                                        {
                                                boolean clear_rect = true;
                                                int xlo = (ref_tx < nx) ? ref_tx : nx;
                                                int xhi = (ref_tx > nx) ? ref_tx : nx;
                                                int ylo = (ref_ty < ny) ? ref_ty : ny;
                                                int yhi = (ref_ty > ny) ? ref_ty : ny;
                                                int rx, ry;
                                                for (ry = ylo; ry <= yhi && clear_rect; ry++)
                                                {
                                                        for (rx = xlo; rx <= xhi; rx++)
                                                        {
                                                                byte rtm = tilemap[rx][ry];
                                                                if (rtm != 0 && !(rtm & 0x80))
                                                                {
                                                                        clear_rect = false;
                                                                        break;
                                                                }
                                                        }
                                                }
                                                {
                                                        byte rval = clear_rect ? 1 : 2;
                                                        byte cnt = tile_light_cnt[nx][ny];
                                                        byte lidx = (byte)(point_light_cnt - 1);
                                                        pl->reach[dy + 2][dx + 2] = rval;
                                                        light_tile_mask[nx][ny] = 1;
                                                        if (rval == 2 &&
                                                            (nx != (int)pl->tx || ny != (int)pl->ty ||
                                                             tileheight[nx][ny].special == CELL_WALL_NICHE ||
                                                             tileheight[nx][ny].special == CELL_DIAG45))
                                                        {
                                                                tile_light_rval2[nx][ny] = 1;
                                                        }
                                                        if (cnt < MAX_TILE_LIGHTS)
                                                        {
                                                                tile_light_ids[nx][ny][cnt] = lidx;
                                                                tile_light_cnt[nx][ny] = (byte)(cnt + 1);
                                                        }
                                                        else
                                                        {
                                                                tile_light_cnt[nx][ny] = 255;
                                                                tile_light_rval2[nx][ny] = 1;
                                                        }
                                                }
                                        }
                                }
                        }
                }
        }

        // Also add point lights for lamp/chandelier statics that didn't already get an explicit ext_light
        for (stat = &statobjlist[0]; stat < laststatobj && point_light_cnt < MAX_POINT_LIGHTS; stat++)
        {
                boolean is_chand = (stat->shapenum == SPR_STAT_4);
                boolean is_lamp = is_chand ||
                                  stat->shapenum == SPR_STAT_3 ||
                                  stat->shapenum == SPR_STAT_14 ||
                                  stat->shapenum == SPR_STAT_2 ||
                                  (GetCustomSpriteFlags(stat->shapenum) & SPR_ANIM_LIGHT)
#ifdef SPEAR
                                  || stat->shapenum == SPR_STAT_40
#endif
                                  ;
                if (!is_lamp || stat->shapenum < 0)
                        continue;
                if ((unsigned)stat->tilex < (unsigned)mapwidth && (unsigned)stat->tiley < (unsigned)mapheight)
                {
                        long lx = stat->wx ? stat->wx : (((long)stat->tilex << TILESHIFT) + 32768L);
                        long ly = stat->wy ? stat->wy : (((long)stat->tiley << TILESHIFT) + 32768L);
                        short fz = GetPointTileFloorZ(stat->tilex, stat->tiley, lx, ly);
                        short cz = GetPointTileCeilZ(stat->tilex, stat->tiley, lx, ly);
                        short wz = is_chand
                                 ? ((fz + 96 <= cz - 4) ? (short)(fz + 96) : (short)(cz - 8))
                                 : (short)(fz + 40);
                        if (wz < fz + 2) wz = (short)(fz + 2);
                        if (wz > cz - 2) wz = (short)(cz - 2);
                        RegisterCompiledPointLight(stat->tilex, stat->tiley, lx, ly, 0, wz);
                }
        }

        // Apply WMX2 door-attached teleporters (v5) before registering bidirectional returns
        {
                int dt;
                for (dt = 0; dt < ext_door_tele_cnt; dt++)
                {
                        int tx = ext_door_teles[dt].tx;
                        int ty = ext_door_teles[dt].ty;
                        if (tx < mapwidth && ty < mapheight && (tilemap[tx][ty] & 0x80))
                        {
                                teleport_map[tx][ty].active = 1;
                                teleport_map[tx][ty].bidir = 0;
                                teleport_map[tx][ty].on_open = 1;
                                teleport_map[tx][ty].fizzle = ext_door_teles[dt].fizzle;
                                teleport_map[tx][ty].dest_x = ext_door_teles[dt].dest_x;
                                teleport_map[tx][ty].dest_y = ext_door_teles[dt].dest_y;
                        }
                }
        }

        // Auto-register return pads for bidirectional teleporters if destination has no pad
        for (x = 0; x < mapwidth; x++)
        {
                for (y = 0; y < mapheight; y++)
                {
                        if (teleport_map[x][y].active && teleport_map[x][y].bidir)
                        {
                                int dx = teleport_map[x][y].dest_x;
                                int dy = teleport_map[x][y].dest_y;
                                if (dx >= 0 && dx < mapwidth && dy >= 0 && dy < mapheight &&
                                    tilemap[dx][dy] == 0 && !teleport_map[dx][dy].active)
                                {
                                        teleport_map[dx][dy].active = 1;
                                        teleport_map[dx][dy].bidir = 1;
                                        teleport_map[dx][dy].fizzle = teleport_map[x][y].fizzle;
                                        teleport_map[dx][dy].dest_x = (byte)x;
                                        teleport_map[dx][dy].dest_y = (byte)y;
                                        if (tileheight[dx][dy].special == CELL_NORMAL)
                                                tileheight[dx][dy].special = CELL_TELEPORT;
                                }
                        }
                }
        }
        // Apply WMX2 panel/door sprite & trap extensions (v6)
        {
                int pi;
                for (pi = 0; pi < ext_panel_spr_cnt; pi++)
                {
                        int tx = (int)ext_panel_spr[pi].tx;
                        int ty = (int)ext_panel_spr[pi].ty;
                        word sid = ext_panel_spr[pi].spr_id;
                        byte fl = ext_panel_spr[pi].flags;
                        byte prm = ext_panel_spr[pi].param;
                        if (tx >= mapwidth || ty >= mapheight)
                                continue;
                        if (sid > 0)
                        {
                                panel_sprite_map[tx][ty] = sid;
                                any_floor_sprites = 1;
                        }
                        if (tilemap[tx][ty] & 0x80)
                        {
                                int d = tilemap[tx][ty] & 0x7f;
                                if (fl & PSF_UNOPENABLE)
                                        door_unopenable[d] = 1;
                                if (fl & PSF_HAZARD_DMG)
                                {
                                        door_hazard[d] = 1;
                                        door_hazard_dmg[d] = prm ? prm : 15;
                                        door_trap_hold[d] = 1;
                                        actorat[tx][ty] = 0;
                                }
                                if (fl & PSF_TRAP_START_OPEN)
                                {
                                        door_trap_hold[d] = 1;
                                        if (doorposition[d] == 0)
                                        {
                                                word *dm = mapsegs[0] + (ty << mapshift) + tx;
                                                unsigned a1 = doorobjlist[d].vertical ? (unsigned)*(dm + 1) : (unsigned)*(dm - mapwidth);
                                                unsigned a2 = doorobjlist[d].vertical ? (unsigned)*(dm - 1) : (unsigned)*(dm + mapwidth);
                                                a1 -= AREATILE;
                                                a2 -= AREATILE;
                                                if (a1 < NUMAREAS && a2 < NUMAREAS)
                                                {
                                                        areaconnect[a1][a2]++;
                                                        areaconnect[a2][a1]++;
                                                }
                                        }
                                        doorposition[d] = 0xffffu;
                                        doorobjlist[d].action = dr_open;
                                        actorat[tx][ty] = 0;
                                }
                        }
                        else if (tilemap[tx][ty] == 0 && tileheight[tx][ty].special == CELL_PANEL)
                        {
                                if (fl & PSF_HAZARD_DMG)
                                {
                                        panel_hazard_map[tx][ty] |= 1;
                                        panel_hazard_dmg[tx][ty] = prm ? prm : 15;
                                }
                        }
                }
        }
        ResetTeleporterState();
        ResetFloorTrapState();

        // Initialize entity and camera vertical coordinates
        if (player)
        {
                if (!loadedgame)
                {
                        objtype *ob;
                        player->z = GetPointTileFloorZ(player->tilex, player->tiley, player->x, player->y);
                        player->vz = 0;
                        for (ob = player->next; ob; ob = ob->next)
                        {
                                ob->z = GetPointTileFloorZ(ob->tilex, ob->tiley, ob->x, ob->y);
                                ob->vz = 0;
                        }
                }
                player_eye_z = player->z + 32;
                cam_eye_x = player->x;
                cam_eye_y = player->y;
                cam_eye_z = player_eye_z;
        }
        else
        {
                player_eye_z = 32;
                cam_eye_z = 32;
        }
        player_pitch = 0;
        cam_blend = 0;
        cam_auto_pitch = 0;
}

int GetCurveStairStep (byte fillet, long rx, long ry, boolean is_square)
{
        int c = -1, i, k, step;
        long dx, dy, r2, dx6, dy6;
        if (rx < 0) rx = 0; else if (rx > 65536L) rx = 65536L;
        if (ry < 0) ry = 0; else if (ry > 65536L) ry = 65536L;
        for (i = 0; i < 4; i++)
        {
                if (fillet & (1 << i)) { c = i; break; }
        }
        if (c < 0) c = 0;
        dx = (c & 1) ? (65536L - rx) : rx;
        dy = (c & 2) ? (65536L - ry) : ry;
        if (!is_square)
        {
                dx6 = dx >> 4;
                dy6 = dy >> 4;
                r2 = dx6 * dx6 + dy6 * dy6;
                if (r2 > 16777216L)
                        return -1;
        }
        if (dy * 1000L < dx * 414L)       k = 0;
        else if (dy < dx)                 k = 1;
        else if (dx * 1000L >= dy * 414L) k = 2;
        else                              k = 3;
        step = (c == 1 || c == 2) ? (3 - k) : k;
        if (fillet & 0x10)
                step = 3 - step;
        return step;
}

short GetPointTileFloorZ (int tx, int ty, fixed wx, fixed wy)
{
        byte sp;
        if (tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
                return 0;
        sp = tileheight[tx][ty].special;
        if (!opt_high_ceil)
                return 0;
        if (sp == CELL_SLOPE)
        {
                long rx = wx - ((long)tx << TILESHIFT);
                long ry = wy - ((long)ty << TILESHIFT);
                int sdir = (tileheight[tx][ty].flags >> 1) & 3;
                long frac;
                short z_off = (tileheight[tx][ty].flags & TH_SLOPE_UPPER) ? 32 : 0;
                short z_span = (tileheight[tx][ty].flags & TH_SLOPE_FULL) ? 64 : 32;
                if (rx < 0) rx = 0; else if (rx > 65536L) rx = 65536L;
                if (ry < 0) ry = 0; else if (ry > 65536L) ry = 65536L;
                if (sdir == 0)      frac = 65536L - ry;
                else if (sdir == 1) frac = rx;
                else if (sdir == 2) frac = ry;
                else                frac = 65536L - rx;
                return tileheight[tx][ty].floorz + z_off + (short)((frac * (long)z_span) >> 16);
        }
        if (sp == CELL_STAIR1_4)
        {
                int ux = (int)((wx - ((long)tx << TILESHIFT)) >> 10);
                int uy = (int)((wy - ((long)ty << TILESHIFT)) >> 10);
                int sdir = (tileheight[tx][ty].flags >> 1) & 3;
                int u, step;
                if (ux < 0) ux = 0; else if (ux > 63) ux = 63;
                if (uy < 0) uy = 0; else if (uy > 63) uy = 63;
                if (sdir == 0)      u = 63 - uy;
                else if (sdir == 1) u = ux;
                else if (sdir == 2) u = uy;
                else                u = 63 - ux;
                step = u >> 4;
                return tileheight[tx][ty].floorz + (short)((step + 1) * 8);
        }
        if (sp == CELL_STAIR_STEEP32 || sp == CELL_STAIR_8)
        {
                long rx = wx - ((long)tx << TILESHIFT);
                long ry = wy - ((long)ty << TILESHIFT);
                int sdir = (tileheight[tx][ty].flags >> 1) & 3;
                long u;
                int step;
                if (rx < 0) rx = 0; else if (rx > 65535L) rx = 65535L;
                if (ry < 0) ry = 0; else if (ry > 65535L) ry = 65535L;
                if (sdir == 0)      u = 65535L - ry;
                else if (sdir == 1) u = rx;
                else if (sdir == 2) u = ry;
                else                u = 65535L - rx;
                if (sp == CELL_STAIR_8)
                {
                        step = (int)(u >> 13);
                        if (step < 0) step = 0; else if (step > 7) step = 7;
                        return tileheight[tx][ty].floorz + (short)((step + 1) * 8);
                }
                if (u < 32768L)
                        return tileheight[tx][ty].floorz;
                step = (int)((u - 32768L) >> 13);
                if (step < 0) step = 0; else if (step > 3) step = 3;
                return tileheight[tx][ty].floorz + (short)((step + 1) * 16);
        }
        if (sp == CELL_STAIR_CURVE || sp == CELL_STAIR_SQ_CURVE)
        {
                long rx = wx - ((long)tx << TILESHIFT);
                long ry = wy - ((long)ty << TILESHIFT);
                int step = GetCurveStairStep(tilefillet[tx][ty], rx, ry, (boolean)(sp == CELL_STAIR_SQ_CURVE));
                if (step >= 0)
                        return tileheight[tx][ty].floorz + (short)((step + 1) * 8);
                if (sp == CELL_STAIR_CURVE && plat_fillet[tx][ty])
                {
                        byte pf = plat_fillet[tx][ty];
                        int k, opp = 0, hx, vy;
                        short fz = tileheight[tx][ty].floorz;
                        short out_z = fz;
                        boolean found = false;
                        for (k = 0; k < 4; k++) if (pf & (1 << k)) { opp = k; break; }
                        hx = tx + ((opp & 1) ? 1 : -1);
                        vy = ty + ((opp & 2) ? 1 : -1);
                        if (hx >= 0 && hx < mapwidth && tilemap[hx][ty] == 0 && tileheight[hx][ty].floorz >= fz + 32)
                        {
                                out_z = tileheight[hx][ty].floorz;
                                found = true;
                        }
                        if (vy >= 0 && vy < mapheight && tilemap[tx][vy] == 0 && tileheight[tx][vy].floorz >= fz + 32)
                        {
                                if (!found || tileheight[tx][vy].floorz < out_z)
                                        out_z = tileheight[tx][vy].floorz;
                                found = true;
                        }
                        if (found)
                                return out_z;
                }
                return tileheight[tx][ty].floorz;
        }
        return tileheight[tx][ty].floorz;
}

short GetPointTileCeilZ (int tx, int ty, fixed wx, fixed wy)
{
        if (tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
                return TILE_UNIT_HEIGHT;
        if (!opt_high_ceil)
                return TILE_UNIT_HEIGHT;
        if (tileheight[tx][ty].flags & TH_SLOPE_CEIL)
                return GetPointTileFloorZ(tx, ty, wx, wy) + TILE_UNIT_HEIGHT;
        return tileheight[tx][ty].ceilz;
}

static boolean IsPointInAABB2D (fixed wx, fixed wy, long bx0, long bx1, long by0, long by1, long pad)
{
        return (wx >= bx0 - pad && wx <= bx1 + pad &&
                wy >= by0 - pad && wy <= by1 + pad);
}

static boolean GetTileTopSurfaceAt (int cx, int cy, fixed wx, fixed wy, boolean allow_full_col, short *out_top)
{
        byte sp, mask;
        short fz, cz, topz;
        long x0, y0;
        const long edge_pad = 3072L;

        if (cx < 0 || cx >= mapwidth || cy < 0 || cy >= mapheight)
                return false;
        sp = tileheight[cx][cy].special;
        mask = tilefillet[cx][cy];
        fz = GetPointTileFloorZ(cx, cy, wx, wy);
        cz = opt_high_ceil ? tileheight[cx][cy].ceilz : TILE_UNIT_HEIGHT;
        topz = opt_high_ceil ? tileheight[cx][cy].sp_topz : TILE_UNIT_HEIGHT;
        x0 = (long)cx << TILESHIFT;
        y0 = (long)cy << TILESHIFT;

        if (tilemap[cx][cy] != 0)
        {
                if (sp == CELL_WALL_NICHE || sp == CELL_DIAG45 || (tilemap[cx][cy] & 0x80))
                        return false;
                if (opt_high_ceil && topz > fz && (topz < cz || allow_full_col))
                {
                        if (IsPointInAABB2D(wx, wy, x0, x0 + 65536L, y0, y0 + 65536L, edge_pad))
                        {
                                *out_top = topz;
                                return true;
                        }
                }
                return false;
        }

        if (sp == CELL_BRIDGE)
        {
                long bx0 = (mask & 0x40) ? x0 : ((mask & 0x20) ? (x0 + 16384L) : x0);
                long bx1 = (mask & 0x40) ? (x0 + 65536L) : ((mask & 0x20) ? (x0 + 49152L) : (x0 + 65536L));
                long by0 = (mask & 0x40) ? (y0 + 16384L) : y0;
                long by1 = (mask & 0x40) ? (y0 + 49152L) : (y0 + 65536L);
                if (topz > fz && IsPointInAABB2D(wx, wy, bx0, bx1, by0, by1, edge_pad))
                {
                        *out_top = topz;
                        return true;
                }
                return false;
        }
        if (sp == CELL_TRAPDOOR)
        {
                long bx0[2], bx1[2], by0[2], by1[2];
                int cnt = GetTrapdoorTileBoxes(cx, cy, bx0, bx1, by0, by1);
                int i;
                for (i = 0; i < cnt; i++)
                {
                        if (topz > fz && IsPointInAABB2D(wx, wy, bx0[i], bx1[i], by0[i], by1[i], edge_pad))
                        {
                                *out_top = topz;
                                return true;
                        }
                }
                return false;
        }
        if (!opt_high_ceil || topz <= fz)
                return false;
        if (topz >= cz && !allow_full_col)
                return false;
        if ((tileheight[cx][cy].flags2 & TH2_HANGING) && !allow_full_col)
                return false;

        if (sp == CELL_PILLAR)
        {
                if (IsPointInAABB2D(wx, wy, x0, x0 + 65536L, y0, y0 + 65536L, edge_pad))
                {
                        *out_top = topz;
                        return true;
                }
                return false;
        }
        if (sp == CELL_OPEN_PILLAR)
        {
                long rad = (mask == 1) ? 16384L : ((mask == 2) ? 8192L : 32768L);
                long dx = (wx - (x0 + 32768L)) >> 8;
                long dy = (wy - (y0 + 32768L)) >> 8;
                long rlim = (rad + edge_pad) >> 8;
                if (dx * dx + dy * dy <= rlim * rlim)
                {
                        *out_top = topz;
                        return true;
                }
                return false;
        }
        if (sp == CELL_QUARTERBOX && (mask & 0x70))
        {
                long bx0 = x0 + 16384L, bx1 = x0 + 49152L;
                long by0 = y0 + 16384L, by1 = y0 + 49152L;
                if (mask & 0x20) { by0 = y0; by1 = y0 + 65536L; }
                else if (mask & 0x40) { bx0 = x0; bx1 = x0 + 65536L; }
                else if (mask & 0x10)
                {
                        if (mask & 1) { by0 = y0; by1 = y0 + 32768L; }
                        else if (mask & 2) { bx0 = x0 + 32768L; bx1 = x0 + 65536L; }
                        else if (mask & 4) { by0 = y0 + 32768L; by1 = y0 + 65536L; }
                        else if (mask & 8) { bx0 = x0; bx1 = x0 + 32768L; }
                }
                if (IsPointInAABB2D(wx, wy, bx0, bx1, by0, by1, edge_pad))
                {
                        *out_top = topz;
                        return true;
                }
                return false;
        }
        if (sp == CELL_SMALLBOX && (mask & 0x10))
        {
                if (IsPointInAABB2D(wx, wy, x0 + 24576L, x0 + 40960L, y0 + 24576L, y0 + 40960L, edge_pad))
                {
                        *out_top = topz;
                        return true;
                }
                return false;
        }
        if ((sp == CELL_QUARTERCOL || sp == CELL_CONCAVE32 || sp == CELL_QUARTERBOX || sp == CELL_SMALLBOX) && (mask & 0x0F))
        {
                long side = (sp == CELL_SMALLBOX) ? 16384L : 32768L;
                int c;
                for (c = 0; c < 4; c++)
                {
                        long qx0, qy0, qx1, qy1;
                        if (!(mask & (1 << c))) continue;
                        qx0 = (c == 0 || c == 2) ? x0 : (x0 + 65536L - side);
                        qx1 = qx0 + side;
                        qy0 = (c == 0 || c == 1) ? y0 : (y0 + 65536L - side);
                        qy1 = qy0 + side;
                        if (IsPointInAABB2D(wx, wy, qx0, qx1, qy0, qy1, edge_pad))
                        {
                                if (sp == CELL_QUARTERCOL)
                                {
                                        long ccx = (c == 0 || c == 2) ? x0 : (x0 + 65536L);
                                        long ccy = (c == 0 || c == 1) ? y0 : (y0 + 65536L);
                                        long rlim = (32768L + edge_pad) >> 8;
                                        long dx = (wx - ccx) >> 8;
                                        long dy = (wy - ccy) >> 8;
                                        if (dx * dx + dy * dy > rlim * rlim)
                                                continue;
                                }
                                else if (sp == CELL_CONCAVE32)
                                {
                                        long ccx = (c == 0 || c == 2) ? x0 : (x0 + 65536L);
                                        long ccy = (c == 0 || c == 1) ? y0 : (y0 + 65536L);
                                        long rlim = (32768L - edge_pad) >> 8;
                                        long dx = (wx - ccx) >> 8;
                                        long dy = (wy - ccy) >> 8;
                                        if (rlim > 0 && dx * dx + dy * dy < rlim * rlim)
                                                continue;
                                }
                                *out_top = topz;
                                return true;
                        }
                }
        }
        return false;
}

short GetSpriteSupportZ (fixed wx, fixed wy, byte z_mode, boolean is_ceil_lamp)
{
        int tx = (int)(wx >> TILESHIFT);
        int ty = (int)(wy >> TILESHIFT);
        short fz, cz, best_z;
        int dx, dy;

        if (tx < 0) tx = 0; else if (tx >= mapwidth) tx = mapwidth - 1;
        if (ty < 0) ty = 0; else if (ty >= mapheight) ty = mapheight - 1;

        fz = GetPointTileFloorZ(tx, ty, wx, wy);
        cz = GetPointTileCeilZ(tx, ty, wx, wy);

        /* Sample open neighbors when placed on a grid junction / tile edge */
        if ((wx & 0xffffL) <= 4096L || (wx & 0xffffL) >= 61440L ||
            (wy & 0xffffL) <= 4096L || (wy & 0xffffL) >= 61440L)
        {
                for (dx = -1; dx <= 1; dx++)
                {
                        for (dy = -1; dy <= 1; dy++)
                        {
                                int cx = tx + dx, cy = ty + dy;
                                long gx0, gx1, gy0, gy1;
                                short nfz;
                                if (cx < 0 || cx >= mapwidth || cy < 0 || cy >= mapheight)
                                        continue;
                                if (tilemap[cx][cy] != 0 &&
                                    tileheight[cx][cy].special != CELL_WALL_NICHE &&
                                    tileheight[cx][cy].special != CELL_DIAG45)
                                        continue;
                                gx0 = (long)cx << TILESHIFT; gx1 = gx0 + 65536L;
                                gy0 = (long)cy << TILESHIFT; gy1 = gy0 + 65536L;
                                if (!IsPointInAABB2D(wx, wy, gx0, gx1, gy0, gy1, 4096L))
                                        continue;
                                nfz = GetPointTileFloorZ(cx, cy, wx, wy);
                                if (tilemap[tx][ty] != 0 &&
                                    tileheight[tx][ty].special != CELL_WALL_NICHE &&
                                    tileheight[tx][ty].special != CELL_DIAG45)
                                {
                                        fz = nfz;
                                        cz = GetPointTileCeilZ(cx, cy, wx, wy);
                                }
                                else if (nfz > fz && tileheight[cx][cy].special != CELL_QUARTERBOX)
                                {
                                        fz = nfz;
                                }
                        }
                }
        }

        if (z_mode == 1)
                return fz;
        if (z_mode == 3)
                return (short)(cz - 64);
        if (z_mode == 4)
                return (short)(fz + 32);
        if (z_mode == 5)
                return (short)(fz + 64);
        if (z_mode == 6)
                return (short)(fz + 96);
        if (z_mode >= 7 && z_mode <= 13)
        {
                static const short abs_z[7] = { 0, 32, 64, 96, 128, 160, 192 };
                return abs_z[z_mode - 7];
        }

        best_z = fz;
        {
                boolean found_top = false;
                boolean allow_full = (z_mode == 2);
                short top_cand = fz;
                for (dx = -1; dx <= 1; dx++)
                {
                        for (dy = -1; dy <= 1; dy++)
                        {
                                int cx = tx + dx, cy = ty + dy;
                                short tz;
                                if (GetTileTopSurfaceAt(cx, cy, wx, wy, allow_full, &tz))
                                {
                                        if (!found_top || tz > top_cand)
                                        {
                                                top_cand = tz;
                                                found_top = true;
                                        }
                                }
                        }
                }
                if (found_top)
                        return top_cand;
                if (z_mode == 2)
                        return (short)(fz + 64);
        }

        if (is_ceil_lamp && !(tileheight[tx][ty].flags & TH_SKY))
                return (short)(cz - 64);
        return best_z;
}

/*
=============================================================================

                                                 LOCAL VARIABLES

=============================================================================
*/



//===========================================================================
//===========================================================================


/*
==========================
=
= SetSoundLoc - Given the location of an object (in terms of global
=       coordinates, held in globalsoundx and globalsoundy), munges the values
=       for an approximate distance from the left and right ear, and puts
=       those values into leftchannel and rightchannel.
=
= JAB
=
==========================
*/

        fixed   globalsoundx,globalsoundy;
        int             leftchannel,rightchannel;
#define ATABLEMAX 15
byte righttable[ATABLEMAX][ATABLEMAX * 2] = {
{ 8, 8, 8, 8, 8, 8, 8, 7, 7, 7, 7, 7, 7, 6, 0, 0, 0, 0, 0, 1, 3, 5, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 7, 7, 7, 7, 7, 6, 4, 0, 0, 0, 0, 0, 2, 4, 6, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 7, 7, 7, 7, 6, 6, 4, 1, 0, 0, 0, 1, 2, 4, 6, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 7, 7, 7, 7, 6, 5, 4, 2, 1, 0, 1, 2, 3, 5, 7, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 7, 7, 7, 6, 5, 4, 3, 2, 2, 3, 3, 5, 6, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 7, 7, 7, 6, 6, 5, 4, 4, 4, 4, 5, 6, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 7, 7, 7, 6, 6, 5, 5, 5, 6, 6, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 7, 7, 7, 6, 6, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8}
};
byte lefttable[ATABLEMAX][ATABLEMAX * 2] = {
{ 8, 8, 8, 8, 8, 8, 8, 8, 5, 3, 1, 0, 0, 0, 0, 0, 6, 7, 7, 7, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 6, 4, 2, 0, 0, 0, 0, 0, 4, 6, 7, 7, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 6, 4, 2, 1, 0, 0, 0, 1, 4, 6, 6, 7, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 7, 5, 3, 2, 1, 0, 1, 2, 4, 5, 6, 7, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 6, 5, 3, 3, 2, 2, 3, 4, 5, 6, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 7, 6, 5, 4, 4, 4, 4, 5, 6, 6, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 7, 6, 6, 5, 5, 5, 6, 6, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 7, 7, 6, 6, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8}
};

void
SetSoundLoc(fixed gx,fixed gy)
{
        fixed   xt,yt;
        int             x,y;

//
// translate point to view centered coordinates
//
        gx -= viewx;
        gy -= viewy;

//
// calculate newx
//
        xt = FixedMul(gx,viewcos);
        yt = FixedMul(gy,viewsin);
        x = (xt - yt) >> TILESHIFT;

//
// calculate newy
//
        xt = FixedMul(gx,viewsin);
        yt = FixedMul(gy,viewcos);
        y = (yt + xt) >> TILESHIFT;

        if (y >= ATABLEMAX)
                y = ATABLEMAX - 1;
        else if (y <= -ATABLEMAX)
                y = -ATABLEMAX;
        if (x < 0)
                x = -x;
        if (x >= ATABLEMAX)
                x = ATABLEMAX - 1;
        leftchannel  =  lefttable[x][y + ATABLEMAX];
        rightchannel = righttable[x][y + ATABLEMAX];

#if 0
        CenterWindow(8,1);
        US_PrintSigned(leftchannel);
        US_Print(",");
        US_PrintSigned(rightchannel);
        VW_UpdateScreen();
#endif
}

/*
==========================
=
= SetSoundLocGlobal - Sets up globalsoundx & globalsoundy and then calls
=       UpdateSoundLoc() to transform that into relative channel volumes. Those
=       values are then passed to the Sound Manager so that they'll be used for
=       the next sound played (if possible).
=
= JAB
=
==========================
*/
void PlaySoundLocGlobal(word s,fixed gx,fixed gy)
{
        SetSoundLoc(gx,gy);
        SD_PositionSound(leftchannel,rightchannel);
        if (SD_PlaySound((soundnames) s))
        {
                globalsoundx = gx;
                globalsoundy = gy;
        }
}

void UpdateSoundLoc(void)
{
        if (SoundPositioned)
        {
                SetSoundLoc(globalsoundx,globalsoundy);
                SD_SetPosition(leftchannel,rightchannel);
        }
}

/*
**      JAB End
*/

/*
==========================
=
= ScanInfoPlane
=
= Spawn all actors and mark down special places
=
==========================
*/

void ScanInfoPlane (void)
{
        unsigned x,y;
        int                     tile;
        word *start;

        start = mapsegs[1];
        for (y=0;y<mapheight;y++)
                for (x=0;x<mapwidth;x++)
                {
                        tile = *start++;
                        if (!tile)
                                continue;
                        if (tile & 0x8000)
                        {
                                tile &= 0x01FF;
                                if (!tile)
                                        continue;
                        }

                        switch (tile)
                        {
                        case 19:
                        case 20:
                        case 21:
                        case 22:
                                SpawnPlayer(x,y,NORTH+tile-19);
                                break;

                        case 23:
                        case 24:
                        case 25:
                        case 26:
                        case 27:
                        case 28:
                        case 29:
                        case 30:

                        case 31:
                        case 32:
                        case 33:
                        case 34:
                        case 35:
                        case 36:
                        case 37:
                        case 38:

                        case 39:
                        case 40:
                        case 41:
                        case 42:
                        case 43:
                        case 44:
                        case 45:
                        case 46:

                        case 47:
                        case 48:
                        case 49:
                        case 50:
                        case 51:
                        case 52:
                        case 53:
                        case 54:

                        case 55:
                        case 56:
                        case 57:
                        case 58:
                        case 59:
                        case 60:
                        case 61:
                        case 62:

                        case 63:
                        case 64:
                        case 65:
                        case 66:
                        case 67:
                        case 68:
                        case 69:
                        case 70:
                        case 71:
                        case 72:
#ifdef SPEAR
                        case 73:                                                // TRUCK AND SPEAR!
                        case 74:
#endif
                                SpawnStatic(x,y,tile-23);
                                break;

//
// P wall
//
                        case 98:
                                if (!loadedgame)
                                  gamestate.secrettotal++;
                                break;

//
// guard
//
                        case 180:
                        case 181:
                        case 182:
                        case 183:
                                if (gamestate.difficulty<gd_hard)
                                        break;
                                tile -= 36;
                        case 144:
                        case 145:
                        case 146:
                        case 147:
                                if (gamestate.difficulty<gd_medium)
                                        break;
                                tile -= 36;
                        case 108:
                        case 109:
                        case 110:
                        case 111:
                                SpawnStand(en_guard,x,y,tile-108);
                                break;


                        case 184:
                        case 185:
                        case 186:
                        case 187:
                                if (gamestate.difficulty<gd_hard)
                                        break;
                                tile -= 36;
                        case 148:
                        case 149:
                        case 150:
                        case 151:
                                if (gamestate.difficulty<gd_medium)
                                        break;
                                tile -= 36;
                        case 112:
                        case 113:
                        case 114:
                        case 115:
                                SpawnPatrol(en_guard,x,y,tile-112);
                                break;

                        case 124:
                                SpawnDeadGuard (x,y);
                                break;
//
// officer
//
                        case 188:
                        case 189:
                        case 190:
                        case 191:
                                if (gamestate.difficulty<gd_hard)
                                        break;
                                tile -= 36;
                        case 152:
                        case 153:
                        case 154:
                        case 155:
                                if (gamestate.difficulty<gd_medium)
                                        break;
                                tile -= 36;
                        case 116:
                        case 117:
                        case 118:
                        case 119:
                                SpawnStand(en_officer,x,y,tile-116);
                                break;


                        case 192:
                        case 193:
                        case 194:
                        case 195:
                                if (gamestate.difficulty<gd_hard)
                                        break;
                                tile -= 36;
                        case 156:
                        case 157:
                        case 158:
                        case 159:
                                if (gamestate.difficulty<gd_medium)
                                        break;
                                tile -= 36;
                        case 120:
                        case 121:
                        case 122:
                        case 123:
                                SpawnPatrol(en_officer,x,y,tile-120);
                                break;


//
// ss
//
                        case 198:
                        case 199:
                        case 200:
                        case 201:
                                if (gamestate.difficulty<gd_hard)
                                        break;
                                tile -= 36;
                        case 162:
                        case 163:
                        case 164:
                        case 165:
                                if (gamestate.difficulty<gd_medium)
                                        break;
                                tile -= 36;
                        case 126:
                        case 127:
                        case 128:
                        case 129:
                                SpawnStand(en_ss,x,y,tile-126);
                                break;


                        case 202:
                        case 203:
                        case 204:
                        case 205:
                                if (gamestate.difficulty<gd_hard)
                                        break;
                                tile -= 36;
                        case 166:
                        case 167:
                        case 168:
                        case 169:
                                if (gamestate.difficulty<gd_medium)
                                        break;
                                tile -= 36;
                        case 130:
                        case 131:
                        case 132:
                        case 133:
                                SpawnPatrol(en_ss,x,y,tile-130);
                                break;

//
// dogs
//
                        case 206:
                        case 207:
                        case 208:
                        case 209:
                                if (gamestate.difficulty<gd_hard)
                                        break;
                                tile -= 36;
                        case 170:
                        case 171:
                        case 172:
                        case 173:
                                if (gamestate.difficulty<gd_medium)
                                        break;
                                tile -= 36;
                        case 134:
                        case 135:
                        case 136:
                        case 137:
                                SpawnStand(en_dog,x,y,tile-134);
                                break;


                        case 210:
                        case 211:
                        case 212:
                        case 213:
                                if (gamestate.difficulty<gd_hard)
                                        break;
                                tile -= 36;
                        case 174:
                        case 175:
                        case 176:
                        case 177:
                                if (gamestate.difficulty<gd_medium)
                                        break;
                                tile -= 36;
                        case 138:
                        case 139:
                        case 140:
                        case 141:
                                SpawnPatrol(en_dog,x,y,tile-138);
                                break;

//
// boss
//
#ifndef SPEAR
                        case 214:
                                SpawnBoss (x,y);
                                break;
                        case 197:
                                SpawnGretel (x,y);
                                break;
                        case 215:
                                SpawnGift (x,y);
                                break;
                        case 179:
                                SpawnFat (x,y);
                                break;
                        case 196:
                                SpawnSchabbs (x,y);
                                break;
                        case 160:
                                SpawnFakeHitler (x,y);
                                break;
                        case 178:
                                SpawnHitler (x,y);
                                break;
#else
                        case 106:
                                SpawnSpectre (x,y);
                                break;
                        case 107:
                                SpawnAngel (x,y);
                                break;
                        case 125:
                                SpawnTrans (x,y);
                                break;
                        case 142:
                                SpawnUber (x,y);
                                break;
                        case 143:
                                SpawnWill (x,y);
                                break;
                        case 161:
                                SpawnDeath (x,y);
                                break;

#endif

//
// mutants
//
                        case 252:
                        case 253:
                        case 254:
                        case 255:
                                if (gamestate.difficulty<gd_hard)
                                        break;
                                tile -= 18;
                        case 234:
                        case 235:
                        case 236:
                        case 237:
                                if (gamestate.difficulty<gd_medium)
                                        break;
                                tile -= 18;
                        case 216:
                        case 217:
                        case 218:
                        case 219:
                                SpawnStand(en_mutant,x,y,tile-216);
                                break;

                        case 256:
                        case 257:
                        case 258:
                        case 259:
                                if (gamestate.difficulty<gd_hard)
                                        break;
                                tile -= 18;
                        case 238:
                        case 239:
                        case 240:
                        case 241:
                                if (gamestate.difficulty<gd_medium)
                                        break;
                                tile -= 18;
                        case 220:
                        case 221:
                        case 222:
                        case 223:
                                SpawnPatrol(en_mutant,x,y,tile-220);
                                break;

//
// ghosts
//
#ifndef SPEAR
                        case 224:
                                SpawnGhosts (en_blinky,x,y);
                                break;
                        case 225:
                                SpawnGhosts (en_clyde,x,y);
                                break;
                        case 226:
                                SpawnGhosts (en_pinky,x,y);
                                break;
                        case 227:
                                SpawnGhosts (en_inky,x,y);
                                break;
#endif
                        default:
                                if (tile >= 1000 && tile < 3000)
                                {
                                        int sh = tile - 1000;
                                        SpawnCustomStatic(x, y, sh);
                                        if (GetCustomSpriteFlags((short)sh) & SPR_ANIM_LIGHT)
                                        {
                                                word at = MAPSPOT(x, y, 0);
                                                if (at >= AREATILE && at < AREATILE + NUMAREAS)
                                                        area_has_lamp[at - AREATILE] = true;
                                        }
                                }
                                break;
                        }
                }
}

void SpawnExtSprites (void)
{
        statobj_t *st;
        int ei;

        /* Re-center any Plane-1 static objects placed on niches or 45-deg diagonals before InitTileHeights */
        for (st = &statobjlist[0]; st < laststatobj; st++)
        {
                byte sp;
                if (st->shapenum < 0 || (st->custom_pos & 1))
                        continue;
                if ((unsigned)st->tilex >= (unsigned)mapwidth || (unsigned)st->tiley >= (unsigned)mapheight)
                        continue;
                sp = tileheight[st->tilex][st->tiley].special;
                if (sp == CELL_WALL_NICHE)
                {
                        int ndir = (tileheight[st->tilex][st->tiley].flags & TH_DIR_MASK) >> 1;
                        if (ndir == 0)      st->wy = ((long)st->tiley << TILESHIFT) + 0x4000L;
                        else if (ndir == 1) st->wx = ((long)st->tilex << TILESHIFT) + 0xC000L;
                        else if (ndir == 2) st->wy = ((long)st->tiley << TILESHIFT) + 0xC000L;
                        else                st->wx = ((long)st->tilex << TILESHIFT) + 0x4000L;
                        st->custom_pos |= 1;
                }
                else if (sp == CELL_DIAG45)
                {
                        byte df = tilefillet[st->tilex][st->tiley];
                        if (df == FILLET_NW)      { st->wx = ((long)st->tilex << TILESHIFT) + 0xB800L; st->wy = ((long)st->tiley << TILESHIFT) + 0xB800L; }
                        else if (df == FILLET_NE) { st->wx = ((long)st->tilex << TILESHIFT) + 0x4800L; st->wy = ((long)st->tiley << TILESHIFT) + 0xB800L; }
                        else if (df == FILLET_SW) { st->wx = ((long)st->tilex << TILESHIFT) + 0xB800L; st->wy = ((long)st->tiley << TILESHIFT) + 0x4800L; }
                        else if (df == FILLET_SE) { st->wx = ((long)st->tilex << TILESHIFT) + 0x4800L; st->wy = ((long)st->tiley << TILESHIFT) + 0x4800L; }
                        st->custom_pos |= 1;
                }
                else if (tilemap[st->tilex][st->tiley] != 0 || sp != CELL_NORMAL)
                {
                        st->custom_pos |= 1;
                        if (actorat[st->tilex][st->tiley] == (objtype *)64)
                                actorat[st->tilex][st->tiley] = NULL;
                }
        }

        /* Spawn WMX2 extended sprites placed on niches, specials, grid junctions, or columns */
        for (ei = 0; ei < ext_sprite_cnt; ei++)
        {
                const ext_sprite_t *es = &ext_sprites[ei];
                fixed wx = ((long)es->tx << TILESHIFT) + (((long)es->subx) << 10);
                fixed wy = ((long)es->ty << TILESHIFT) + (((long)es->suby) << 10);
                int oid = (int)es->oid;
                if (es->tx < MAPSIZE && es->ty < MAPSIZE && es->subx == 32 && es->suby == 32)
                {
                        byte sp = tileheight[es->tx][es->ty].special;
                        if (sp == CELL_WALL_NICHE)
                        {
                                int ndir = (tileheight[es->tx][es->ty].flags & TH_DIR_MASK) >> 1;
                                if (ndir == 0)      wy = ((long)es->ty << TILESHIFT) + 0x4000L;
                                else if (ndir == 1) wx = ((long)es->tx << TILESHIFT) + 0xC000L;
                                else if (ndir == 2) wy = ((long)es->ty << TILESHIFT) + 0xC000L;
                                else                wx = ((long)es->tx << TILESHIFT) + 0x4000L;
                        }
                        else if (sp == CELL_DIAG45)
                        {
                                byte df = tilefillet[es->tx][es->ty];
                                if (df == FILLET_NW)      { wx = ((long)es->tx << TILESHIFT) + 0xB800L; wy = ((long)es->ty << TILESHIFT) + 0xB800L; }
                                else if (df == FILLET_NE) { wx = ((long)es->tx << TILESHIFT) + 0x4800L; wy = ((long)es->ty << TILESHIFT) + 0xB800L; }
                                else if (df == FILLET_SW) { wx = ((long)es->tx << TILESHIFT) + 0xB800L; wy = ((long)es->ty << TILESHIFT) + 0x4800L; }
                                else if (df == FILLET_SE) { wx = ((long)es->tx << TILESHIFT) + 0x4800L; wy = ((long)es->ty << TILESHIFT) + 0x4800L; }
                        }
                }
                if (oid >= 23 && oid <= 74 && laststatobj < &statobjlist[MAXSTATS])
                {
                        SpawnStaticAt(wx, wy, oid - 23, es->z_mode, es->rot_lock, true);
                        if (oid == 25 || oid == 26 || oid == 27 || oid == 37)
                        {
                                word at = MAPSPOT(es->tx, es->ty, 0);
                                if (at >= AREATILE && at < AREATILE + NUMAREAS)
                                        area_has_lamp[at - AREATILE] = true;
                                if ((unsigned)es->tx < (unsigned)mapwidth && (unsigned)es->ty < (unsigned)mapheight)
                                {
                                        short fz = GetPointTileFloorZ(es->tx, es->ty, wx, wy);
                                        short cz = GetPointTileCeilZ(es->tx, es->ty, wx, wy);
                                        short wz = (oid == 27)
                                                 ? ((fz + 96 <= cz - 4) ? (short)(fz + 96) : (short)(cz - 8))
                                                 : (short)(fz + 40);
                                        if (wz < fz + 2) wz = (short)(fz + 2);
                                        if (wz > cz - 2) wz = (short)(cz - 2);
                                        RegisterCompiledPointLight(es->tx, es->ty, wx, wy, 0, wz);
                                }
                        }
                }
                else if (oid >= 1000 && oid < 3000 && laststatobj < &statobjlist[MAXSTATS])
                {
                        int sh = oid - 1000;
                        SpawnCustomStaticAt(wx, wy, sh, es->z_mode, es->rot_lock, true);
                        if (GetCustomSpriteFlags((short)sh) & SPR_ANIM_LIGHT)
                        {
                                word at = MAPSPOT(es->tx, es->ty, 0);
                                if (at >= AREATILE && at < AREATILE + NUMAREAS)
                                        area_has_lamp[at - AREATILE] = true;
                                if ((unsigned)es->tx < (unsigned)mapwidth && (unsigned)es->ty < (unsigned)mapheight)
                                {
                                        short fz = GetPointTileFloorZ(es->tx, es->ty, wx, wy);
                                        short cz = GetPointTileCeilZ(es->tx, es->ty, wx, wy);
                                        short wz = (short)(fz + 40);
                                        if (wz > cz - 2) wz = (short)(cz - 2);
                                        RegisterCompiledPointLight(es->tx, es->ty, wx, wy, 0, wz);
                                }
                        }
                }
        }
}

//==========================================================================

/*
==================
=
= SetupGameLevel
=
==================
*/

void SetupGameLevel (void)
{
        int     x,y;
        word *map;
        word tile;


        if (!loadedgame)
        {
         gamestate.TimeCount=
         gamestate.secrettotal=
         gamestate.killtotal=
         gamestate.treasuretotal=
         gamestate.secretcount=
         gamestate.killcount=
         gamestate.treasurecount=
         pwallstate = pwallpos = 0;
        }

        if (demoplayback || demorecord)
                US_InitRndT (false);
        else
                US_InitRndT (true);

//
// load the level
//
        CA_CacheMap (gamestate.mapon+10*gamestate.episode);
        mapon-=gamestate.episode*10;

/*      mapwidth = mapheaderseg[mapon]->width;
        mapheight = mapheaderseg[mapon]->height;

        if (mapwidth != 64 || mapheight != 64)
                Quit ("Map not 64*64!");*/

//
// copy the wall data to a data segment array
//
        memset (tilemap,0,sizeof(tilemap));
        memset (actorat,0,sizeof(actorat));
        Automap_InitLevel ();
        map = mapsegs[0];
        for (y=0;y<mapheight;y++)
                for (x=0;x<mapwidth;x++)
                {
                        tile = *map;
                        if (tile > 255 && ((tile & 0x00FF) >= AREATILE || ((tile & 0x00FF) >= 90 && (tile & 0x00FF) <= 105) || ((tile & 0x00FF) >= 1 && (tile & 0x00FF) <= 64)))
                        {
                                bridge_posts[x][y] = (word)(tile >> 8);
                                tile &= 0x00FF;
                                *map = tile;
                        }
                        else
                                bridge_posts[x][y] = 0;
                        map++;
                        if (tile<AREATILE)
                        {
                        // solid wall
                                tilemap[x][y] = (byte) tile;
                                actorat[x][y] = (objtype *) tile;
                        }
                        else
                        {
                        // area floor
                                tilemap[x][y] = 0;
                                actorat[x][y] = 0;
                        }
                }

//
// spawn doors
//
        InitActorList ();                       // start spawning things with a clean slate
        InitDoorList ();
        InitStaticList ();

        map = mapsegs[0];
        for (y=0;y<mapheight;y++)
                for (x=0;x<mapwidth;x++)
                {
                        tile = *map++;
                        if (tile >= 90 && tile <= 101)
                        {
                        // door
                                switch (tile)
                                {
                                case 90:
                                case 92:
                                case 94:
                                case 96:
                                case 98:
                                case 100:
                                        SpawnDoor (x,y,1,(tile-90)/2);
                                        break;
                                case 91:
                                case 93:
                                case 95:
                                case 97:
                                case 99:
                                case 101:
                                        SpawnDoor (x,y,0,(tile-91)/2);
                                        break;
                                }
                        }
                }

//
// spawn actors
//
        ScanInfoPlane ();
                
        
//
// take out the ambush markers
//
        map = mapsegs[0];
        for (y=0;y<mapheight;y++)
                for (x=0;x<mapwidth;x++)
                {
                        tile = *map++;
                        if (tile == AMBUSHTILE)
                        {
                                tilemap[x][y] = 0;
                                if ( (unsigned)actorat[x][y] == AMBUSHTILE)
                                        actorat[x][y] = NULL;

                                if (*map >= AREATILE)
                                        tile = *map;
                                if (*(map-1-mapwidth) >= AREATILE)
                                        tile = *(map-1-mapwidth);
                                if (*(map-1+mapwidth) >= AREATILE)
                                        tile = *(map-1+mapwidth);
                                if ( *(map-2) >= AREATILE)
                                        tile = *(map-2);

                                *(map-1) = tile;
                        }
                }

//
// Load optional per-cell wall/riser texture sidecar (WMTEX.WL6) before InitTileHeights
//
        memset (walltex_map, 0, sizeof(walltex_map));
        memset (floor_tex_map, 0, sizeof(floor_tex_map));
        memset (ceil_tex_map, 0, sizeof(ceil_tex_map));
        memset (vault_slate_map, 0, sizeof(vault_slate_map));
        memset (cell_light_map, 0, sizeof(cell_light_map));
        ext_light_cnt = 0;
        ext_sprite_cnt = 0;
        ext_door_tele_cnt = 0;
        ext_panel_spr_cnt = 0;
        trap_switch_cnt = 0;
        memset (trap_switch_map, 0, sizeof(trap_switch_map));
        {
                FILE *wtfp = fopen ("WMTEX.WL6", "rb");
                if (wtfp)
                {
                        char hdr[4];
                        word num_maps = 0;
                        if (fread (hdr, 1, 4, wtfp) == 4 &&
                            hdr[0] == 'W' && hdr[1] == 'M' && hdr[2] == 'T' && hdr[3] == 'X' &&
                            fread (&num_maps, 2, 1, wtfp) == 1)
                        {
                                long ext_off;
                                char xhdr[4];
                                word ver = 0, mcnt = 0, mi;
                                if ((word)gamestate.mapon < num_maps)
                                {
                                        byte buf[MAPSIZE * MAPSIZE];
                                        fseek (wtfp, 6L + (long)gamestate.mapon * (long)(MAPSIZE * MAPSIZE), SEEK_SET);
                                        if (fread (buf, 1, MAPSIZE * MAPSIZE, wtfp) == MAPSIZE * MAPSIZE)
                                        {
                                                int wx, wy;
                                                for (wy = 0; wy < MAPSIZE; wy++)
                                                        for (wx = 0; wx < MAPSIZE; wx++)
                                                                walltex_map[wx][wy] = (word)buf[wy * MAPSIZE + wx];
                                        }
                                }
                                ext_off = 6L + (long)num_maps * (long)(MAPSIZE * MAPSIZE);
                                fseek (wtfp, ext_off, SEEK_SET);
                                if (fread (xhdr, 1, 4, wtfp) == 4 &&
                                    xhdr[0] == 'W' && xhdr[1] == 'M' && xhdr[2] == 'X' && xhdr[3] == '2' &&
                                    fread (&ver, 2, 1, wtfp) == 1 && (ver >= 1 && ver <= 6) &&
                                    fread (&mcnt, 2, 1, wtfp) == 1)
                                {
                                        int rec_sz = (ver >= 2) ? 6 : 4;
                                        for (mi = 0; mi < mcnt; mi++)
                                        {
                                                word map_idx = 0, n_lt = 0, n_sp = 0, k;
                                                if (fread (&map_idx, 2, 1, wtfp) != 1) break;
                                                if (fread (&n_lt, 2, 1, wtfp) != 1) break;
                                                for (k = 0; k < n_lt; k++)
                                                {
                                                        byte rec[6];
                                                        if (fread (rec, 1, rec_sz, wtfp) != (size_t)rec_sz) break;
                                                        if (map_idx == (word)gamestate.mapon &&
                                                            rec[0] < MAPSIZE && rec[1] < MAPSIZE &&
                                                            ext_light_cnt < MAX_POINT_LIGHTS)
                                                        {
                                                                ext_light_t *el = &ext_lights[ext_light_cnt++];
                                                                el->tx = rec[0];
                                                                el->ty = rec[1];
                                                                if (ver >= 2)
                                                                {
                                                                        el->subx = rec[2];
                                                                        el->suby = rec[3];
                                                                        el->anchor = rec[4];
                                                                        el->hcode = rec[5];
                                                                }
                                                                else
                                                                {
                                                                        el->subx = 32;
                                                                        el->suby = 32;
                                                                        el->anchor = rec[2];
                                                                        el->hcode = rec[3];
                                                                }
                                                        }
                                                }
                                                if (fread (&n_sp, 2, 1, wtfp) != 1) break;
                                                for (k = 0; k < n_sp; k++)
                                                {
                                                        byte rec[8];
                                                        if (fread (rec, 1, 8, wtfp) != 8) break;
                                                        if (map_idx == (word)gamestate.mapon &&
                                                            rec[0] < MAPSIZE && rec[1] < MAPSIZE &&
                                                            ext_sprite_cnt < MAX_EXT_SPRITES)
                                                        {
                                                                ext_sprite_t *es = &ext_sprites[ext_sprite_cnt++];
                                                                es->tx = rec[0];
                                                                es->ty = rec[1];
                                                                es->subx = rec[2];
                                                                es->suby = rec[3];
                                                                es->oid = (word)(rec[4] | ((word)rec[5] << 8));
                                                                es->z_mode = rec[6];
                                                                es->rot_lock = rec[7];
                                                        }
                                                }
                                                if (ver >= 3)
                                                {
                                                        word n_tx = 0;
                                                        if (fread (&n_tx, 2, 1, wtfp) != 1) break;
                                                        for (k = 0; k < n_tx; k++)
                                                        {
                                                                byte trec[8];
                                                                if (fread (trec, 1, 8, wtfp) != 8) break;
                                                                if (map_idx == (word)gamestate.mapon &&
                                                                    trec[0] < MAPSIZE && trec[1] < MAPSIZE)
                                                                {
                                                                        word w_id = (word)(trec[2] | ((word)trec[3] << 8));
                                                                        word f_id = (word)(trec[4] | ((word)trec[5] << 8));
                                                                        word c_id = (word)(trec[6] | ((word)trec[7] << 8));
                                                                        if (w_id > 0 && w_id < MAXWALLTILES)
                                                                                walltex_map[trec[0]][trec[1]] = w_id;
                                                                        if (f_id > 0 && f_id < MAXWALLTILES)
                                                                                floor_tex_map[trec[0]][trec[1]] = f_id;
                                                                        if (c_id > 0 && c_id < MAXWALLTILES)
                                                                                ceil_tex_map[trec[0]][trec[1]] = c_id;
                                                                }
                                                        }
                                                }
                                                if (ver >= 4)
                                                {
                                                        word n_vs = 0;
                                                        if (fread (&n_vs, 2, 1, wtfp) != 1) break;
                                                        for (k = 0; k < n_vs; k++)
                                                        {
                                                                byte vrec[3];
                                                                if (fread (vrec, 1, 3, wtfp) != 3) break;
                                                                if (map_idx == (word)gamestate.mapon &&
                                                                    vrec[0] < MAPSIZE && vrec[1] < MAPSIZE)
                                                                        vault_slate_map[vrec[0]][vrec[1]] = vrec[2];
                                                        }
                                                }
                                                if (ver >= 5)
                                                {
                                                        word n_dt = 0;
                                                        if (fread (&n_dt, 2, 1, wtfp) != 1) break;
                                                        for (k = 0; k < n_dt; k++)
                                                        {
                                                                byte drec[5];
                                                                if (fread (drec, 1, 5, wtfp) != 5) break;
                                                                if (map_idx == (word)gamestate.mapon &&
                                                                    drec[0] < MAPSIZE && drec[1] < MAPSIZE &&
                                                                    ext_door_tele_cnt < MAXDOORS)
                                                                {
                                                                        ext_door_teles[ext_door_tele_cnt].tx = drec[0];
                                                                        ext_door_teles[ext_door_tele_cnt].ty = drec[1];
                                                                        ext_door_teles[ext_door_tele_cnt].dest_x = drec[2];
                                                                        ext_door_teles[ext_door_tele_cnt].dest_y = drec[3];
                                                                        ext_door_teles[ext_door_tele_cnt].fizzle = drec[4];
                                                                        ext_door_tele_cnt++;
                                                                }
                                                        }
                                                }
                                                if (ver >= 6)
                                                {
                                                        word n_ps = 0, n_tr = 0;
                                                        if (fread (&n_ps, 2, 1, wtfp) != 1) break;
                                                        for (k = 0; k < n_ps; k++)
                                                        {
                                                                byte prec[6];
                                                                if (fread (prec, 1, 6, wtfp) != 6) break;
                                                                if (map_idx == (word)gamestate.mapon &&
                                                                    prec[0] < MAPSIZE && prec[1] < MAPSIZE &&
                                                                    ext_panel_spr_cnt < MAX_EXT_PANEL_SPR)
                                                                {
                                                                        ext_panel_spr[ext_panel_spr_cnt].tx = prec[0];
                                                                        ext_panel_spr[ext_panel_spr_cnt].ty = prec[1];
                                                                        ext_panel_spr[ext_panel_spr_cnt].spr_id = (word)(prec[2] | ((word)prec[3] << 8));
                                                                        ext_panel_spr[ext_panel_spr_cnt].flags = prec[4];
                                                                        ext_panel_spr[ext_panel_spr_cnt].param = prec[5];
                                                                        ext_panel_spr_cnt++;
                                                                }
                                                        }
                                                        if (fread (&n_tr, 2, 1, wtfp) != 1) break;
                                                        for (k = 0; k < n_tr; k++)
                                                        {
                                                                byte trrec[6];
                                                                if (fread (trrec, 1, 6, wtfp) != 6) break;
                                                                if (map_idx == (word)gamestate.mapon &&
                                                                    trrec[0] < MAPSIZE && trrec[1] < MAPSIZE &&
                                                                    trap_switch_cnt < MAX_TRAP_SWITCHES)
                                                                {
                                                                        trap_switch_t *sw = &trap_switches[trap_switch_cnt++];
                                                                        sw->tx = trrec[0];
                                                                        sw->ty = trrec[1];
                                                                        sw->tgt_x = trrec[2];
                                                                        sw->tgt_y = trrec[3];
                                                                        sw->mode = trrec[4];
                                                                        sw->dmg = trrec[5];
                                                                        trap_switch_map[sw->tx][sw->ty] = (byte)trap_switch_cnt;
                                                                }
                                                        }
                                                }
                                        }
                                }
                        }
                        fclose (wtfp);
                }
        }

//
// compute per-tile floor/ceiling heights after ambush markers and WMTEX/WMX2 sidecar are loaded
//
        SnapshotLevelForFloorMode ();
        InitTileHeights ();
        SpawnExtSprites ();


//
// have the caching manager load and purge stuff to make sure all marks
// are in memory
//
        CA_LoadAllSounds ();
}


//==========================================================================


/*
===================
=
= DrawPlayBorderSides
=
= To fix window overwrites
=
===================
*/

void DrawPlayBorderSides (void)
{
        int     xl,yl;

        xl = 160-viewwidth/2;
        yl = (200-STATUSLINES-viewheight)/2;

        VWB_Bar (0,0,xl-1,200-STATUSLINES,bordercol);
        VWB_Bar (xl+viewwidth+1,0,xl-2,200-STATUSLINES,bordercol);

        VWB_Bar (0,0,320,yl-1,bordercol);
        VWB_Bar (0,yl+viewheight+1,320,yl-1,bordercol);

        VWB_Vlin (yl-1,yl+viewheight,xl-1,0);
        VWB_Vlin (yl-1,yl+viewheight,xl+viewwidth,bordercol-2);

        VWB_Hlin (xl-1,xl+viewwidth,yl-1,0);
        VWB_Hlin (xl-1,xl+viewwidth,yl+viewheight,bordercol-2);
        VWB_Plot (xl-1,yl+viewheight,bordercol-3);
}


/*
===================
=
= DrawAllPlayBorderSides
=
===================
*/

void DrawAllPlayBorderSides (void)
{
        int i;
        byte *temp;

        temp = vbuf;
        for (i=0;i<3;i++)
        {
                vbuf = (byte *)(0xa0000+screenloc[i]);
                DrawPlayBorderSides ();
        }
        vbuf = temp;
}


/*
===================
=
= DrawStatusBorder
=
===================
*/

void DrawStatusBorder (byte color)
{
        VWB_Bar (0,0,320,163,color);
        VWB_Bar (0,163,8,36,color);
        VWB_Bar (0,198,320,2,color);
        VWB_Bar (312,163,8,36,color);
                                        
        VWB_Bar (9,197,97,1,color-1);
        VWB_Bar (106,197,161,1,color-2);
        VWB_Bar (267,197,44,1,color-3);
        VWB_Bar (311,164,1,20,color-2);
        VWB_Bar (311,184,1,14,color-3);
}


/*
===================
=
= DrawAllStatusBorder
=
===================
*/
void DrawAllStatusBorder (byte color)
{
        int i;
        byte *temp;

        temp = vbuf;
        for (i=0;i<3;i++)
        {
                vbuf = (byte *)(0xa0000+screenloc[i]);
                DrawStatusBorder (color);
        }
        vbuf = temp;
}


/*
===================
=
= DrawPlayBorder
=
===================
*/

void DrawPlayBorder (void)
{
        int     xl,yl;

        if (bordercol != VIEWCOLOR)
                DrawStatusBorder(bordercol);

        VWB_Bar (0,0,320,200-STATUSLINES,bordercol);

        xl = 160-viewwidth/2;
        yl = (200-STATUSLINES-viewheight)/2;
        VWB_Bar (xl,yl,viewwidth,viewheight,0);

        VWB_Hlin (xl-1,xl+viewwidth,yl-1,0);
        VWB_Hlin (xl-1,xl+viewwidth,yl+viewheight,bordercol-2);
        VWB_Vlin (yl-1,yl+viewheight,xl-1,0);
        VWB_Vlin (yl-1,yl+viewheight,xl+viewwidth,bordercol-2);
        VWB_Plot (xl-1,yl+viewheight,bordercol-3);

}

/*
===================
=
= DrawAllPlayBorder
=
===================
*/
void DrawAllPlayBorder (void)
{
        int i;
        byte *temp;

        temp = vbuf;
        for (i=0;i<3;i++)
        {
                vbuf = (byte *)(0xa0000+screenloc[i]);
                DrawPlayBorder ();
        }
        vbuf = temp;
}


/*
===================
=
= DrawPlayScreen
=
===================
*/

void DrawPlayScreen (void)
{
        int     i;
        byte *temp;

        VW_FadeOut ();

        temp = vbuf;

        CA_CacheGrChunk (STATUSBARPIC);

        for (i=0;i<3;i++)
        {
                vbuf = (byte *)(0xa0000+screenloc[i]);
                VWB_DrawPic (0,200-STATUSLINES,STATUSBARPIC);
                DrawPlayBorder ();
        }

        vbuf = temp;

        UNCACHEGRCHUNK (STATUSBARPIC);

        DrawFace ();
        DrawHealth ();
        DrawLives ();
        DrawLevel ();
        DrawAmmo ();
        DrawKeys ();
        DrawWeapon ();
        DrawScore ();
}



//==========================================================================

/*
==================
=
= StartDemoRecord
=
==================
*/

char    demoname[13] = "DEMO?.";

#ifndef REMDEBUG
#define MAXDEMOSIZE     8192

void StartDemoRecord (int levelnumber)
{
        demobuffer=malloc(MAXDEMOSIZE);
        demoptr = (char *) demobuffer;
        lastdemoptr = demoptr+MAXDEMOSIZE;

        *demoptr = levelnumber;
        demoptr += 4;                           // leave space for length
        demorecord = true;
}


/*
==================
=
= FinishDemoRecord
=
==================
*/

void FinishDemoRecord (void)
{
        long    length,level;

        demorecord = false;

        length = demoptr - (char *)demobuffer;

        demoptr = ((char *)demobuffer)+1;
        *(word *)demoptr = (word) length;

        VW_FadeIn();
        CenterWindow(24,3);
        PrintY+=6;
        fontnumber=0;
        SETFONTCOLOR(0,15);
        US_Print(" Demo number (0-9): ");
        VW_UpdateScreen();

        if (US_LineInput (px,py,str,NULL,true,1,0))
        {
                level = atoi (str);
                if (level>=0 && level<=9)
                {
                        demoname[4] = (char)('0'+level);
                        CA_WriteFile (demoname,demobuffer,length);
                }
        }

        free(demobuffer);
}

//==========================================================================

/*
==================
=
= RecordDemo
=
= Fades the screen out, then starts a demo.  Exits with the screen faded
=
==================
*/

void RecordDemo (void)
{
        int level,esc,maps;

        CenterWindow(26,3);
        PrintY+=6;
        CA_CacheGrChunk(STARTFONT);
        fontnumber=0;
        SETFONTCOLOR(0,15);
#ifndef SPEAR
#ifdef UPLOAD
        US_Print("  Demo which level(1-10): "); maps = 10;
#else
        US_Print("  Demo which level(1-60): "); maps = 60;
#endif
#else
        US_Print("  Demo which level(1-21): "); maps = 21;
#endif
        VW_UpdateScreen();
        VW_FadeIn ();
        esc = !US_LineInput (px,py,str,NULL,true,2,0);
        if (esc)
                return;

        level = atoi (str);
        level--;

        if (level >= maps || level < 0)
                return;

        VW_FadeOut ();

#ifndef SPEAR
        NewGame (gd_hard,level/10);
        gamestate.mapon = level%10;
#else
        NewGame (gd_hard,0);
        gamestate.mapon = level;
#endif

        StartDemoRecord (level);

        DrawPlayScreen ();
        VW_FadeIn ();

        startgame = false;
        demorecord = true;

        SetupGameLevel ();
        StartMusic ();
        
        fizzlein = true;

        PlayLoop ();

        demoplayback = false;

        StopMusic ();
        VW_FadeOut ();
        ClearMemory ();

        FinishDemoRecord ();
}
#else
void FinishDemoRecord (void) {return;}
void RecordDemo (void) {return;}
#endif



//==========================================================================

/*
==================
=
= PlayDemo
=
= Fades the screen out, then starts a demo.  Exits with the screen faded
=
==================
*/

void PlayDemo (int demonumber)
{
        int length;

#ifdef DEMOSEXTERN
// debug: load chunk
#ifndef SPEARDEMO
        int dems[4]={T_DEMO0,T_DEMO1,T_DEMO2,T_DEMO3};
#else
        int dems[1]={T_DEMO0};
#endif

        CA_CacheGrChunk(dems[demonumber]);
        demoptr = (char *) grsegs[dems[demonumber]];
#else
        demoname[4] = '0'+demonumber;
        CA_LoadFile (demoname,&demobuffer);
        MM_SetLock (&demobuffer,true);
        demoptr = (char far *)demobuffer;
#endif

        NewGame (1,0);
        gamestate.mapon = *demoptr++;
        gamestate.difficulty = gd_hard;
        length = *((word *)demoptr);
        demoptr+=2;
        demoptr++;
        lastdemoptr = demoptr-4+length;

        VW_FadeOut ();

        SETFONTCOLOR(0,15);
        DrawPlayScreen ();
        VW_FadeIn ();

        startgame = false;
        demoplayback = true;

        SetupGameLevel ();
        StartMusic ();
        
        fizzlein = true;

        PlayLoop ();

#ifdef DEMOSEXTERN
        UNCACHEGRCHUNK(dems[demonumber]);
#else
        MM_FreePtr (&demobuffer);
#endif

        demoplayback = false;

        StopMusic ();
        VW_FadeOut ();
        ClearMemory ();
}

//==========================================================================

/*
==================
=
= Died
=
==================
*/

#define DEATHROTATE 2

void Died (void)
{
        float fangle;
        long    dx,dy;
        int             iangle,curangle,clockwise,counter,change;

        if (screenfaded)
                VW_FadeIn ();

        gamestate.weapon = (weapontype) -1;                     // take away weapon
        SD_PlaySound (PLAYERDEATHSND);

//
// swing around to face attacker
//
        dx = killerobj->x - player->x;
        dy = player->y - killerobj->y;

        fangle = atan2(dy,dx);                  // returns -pi to pi
        if (fangle<0)
                fangle = M_PI*2+fangle;

        iangle = fangle/(M_PI*2)*ANGLES;

        if (player->angle > iangle)
        {
                counter = player->angle - iangle;
                clockwise = ANGLES-player->angle + iangle;
        }
        else
        {
                clockwise = iangle - player->angle;
                counter = player->angle + ANGLES-iangle;
        }

        curangle = player->angle;

        if (clockwise<counter)
        {
        //
        // rotate clockwise
        //
                if (curangle>iangle)
                        curangle -= ANGLES;
                do
                {
                        change = tics*DEATHROTATE;
                        if (curangle + change > iangle)
                                change = iangle-curangle;

                        curangle += change;
                        player->angle += change;
                        if (player->angle >= ANGLES)
                                player->angle -= ANGLES;

                        ThreeDRefresh ();
                        CalcTics ();
                } while (curangle != iangle);
        }
        else
        {
        //
        // rotate counterclockwise
        //
                if (curangle<iangle)
                        curangle += ANGLES;
                do
                {
                        change = -tics*DEATHROTATE;
                        if (curangle + change < iangle)
                                change = iangle-curangle;

                        curangle += change;
                        player->angle += change;
                        if (player->angle < 0)
                                player->angle += ANGLES;

                        ThreeDRefresh ();
                        CalcTics ();
                } while (curangle != iangle);
        }

//
// fade to red
//
        FinishPaletteShifts ();

        vbuf += screenofs;
        VW_Bar (0,0,viewwidth,viewheight,4);

        IN_ClearKeysDown ();

        FizzleFade((long)vbuf-0xa0000,(long)vdisp-0xa0000+screenofs,viewwidth,viewheight,70,false);
        
        vbuf -= screenofs;
        IN_UserInput(100);
        SD_WaitSoundDone ();
        ClearMemory();                  // Tricob's "Out of Memory" fix

        if (tedlevel == false)  // SO'S YA DON'T GET KILLED WHILE LAUNCHING!
          gamestate.lives--;

        if (gamestate.lives > -1)
        {
                gamestate.health = 100;
                gamestate.weapon = gamestate.bestweapon
                        = gamestate.chosenweapon = wp_pistol;
                gamestate.ammo = STARTAMMO;
                gamestate.keys = 0;
                pwallstate = pwallpos = 0;
                gamestate.attackframe = gamestate.attackcount =
                gamestate.weaponframe = 0;

                DrawKeys ();
                DrawWeapon ();
                DrawAmmo ();
                DrawHealth ();
                DrawFace ();
                DrawLives ();
        }

}

//==========================================================================

/*
===================
=
= GameLoop
=
===================
*/

void GameLoop (void)
{
        boolean died;
#ifdef MYPROFILE
        clock_t start,end;
#endif

restartgame:
        ClearMemory ();
        SETFONTCOLOR(0,15);
        DrawPlayScreen ();
        died = false;
        do
        {
                if (!loadedgame)
                  gamestate.score = gamestate.oldscore;
                DrawScore();

                startgame = false;
                if (!loadedgame)
                        SetupGameLevel ();

#ifdef SPEAR
                if (gamestate.mapon == 20)      // give them the key allways
                {
                        gamestate.keys |= 1;
                        DrawKeys ();
                }
#endif

                ingame = true;
                if(loadedgame)
                {
                        ContinueMusic(lastgamemusicoffset);
                        loadedgame = false;
                }
                else StartMusic ();
                
                if (!died)
                        PreloadGraphics ();             // TODO: Let this do something useful!
                else
                        died = false;

                fizzlein = true;

                DrawLevel ();

//              VW_FadeIn();

#ifdef SPEAR
startplayloop:
#endif
                PlayLoop ();

#ifdef SPEAR
                if (spearflag)
                {
                        SD_StopSound();
                        SD_PlaySound(GETSPEARSND);
                        if (DigiMode != sds_Off)
                        {
                                long lasttimecount = TimeCount;

                                while(TimeCount < lasttimecount+150)
                                //while(DigiPlaying!=false)
                                        SD_Poll();
                        }
                        else
                                SD_WaitSoundDone();

                        ClearMemory ();
                        gamestate.oldscore = gamestate.score;
                        gamestate.mapon = 20;
                        SetupGameLevel ();
                        StartMusic ();
//                      PM_CheckMainMem ();
                        player->x = spearx;
                        player->y = speary;
                        player->angle = (short)spearangle;
                        spearflag = false;
                        Thrust (0,0);
                        goto startplayloop;
                }
#endif

                StopMusic ();
                ingame = false;

                if (demorecord && playstate != ex_warped)
                        FinishDemoRecord ();

                if (startgame || loadedgame)
                        goto restartgame;

                switch (playstate)
                {
                case ex_completed:
                case ex_secretlevel:
                        gamestate.keys = 0;
                        DrawKeys ();
                        VW_FadeOut ();

                        ClearMemory ();

                        LevelCompleted ();              // do the intermission

#ifdef SPEARDEMO
                        if (gamestate.mapon == 1)
                        {
                                died = true;                    // don't "get psyched!"

                                VW_FadeOut ();

                                ClearMemory ();

                                CheckHighScore (gamestate.score,gamestate.mapon+1);

                                #pragma warn -sus
                                #ifndef JAPAN
                                _fstrcpy(MainMenu[viewscores].string,STR_VS);
                                #endif
                                MainMenu[viewscores].routine = CP_ViewScores;
                                #pragma warn +sus

                                return;
                        }
#endif

#ifdef JAPDEMO
                        if (gamestate.mapon == 3)
                        {
                                died = true;                    // don't "get psyched!"

                                VW_FadeOut ();

                                ClearMemory ();

                                CheckHighScore (gamestate.score,gamestate.mapon+1);

                                #pragma warn -sus
                                #ifndef JAPAN
                                _fstrcpy(MainMenu[viewscores].string,STR_VS);
                                #endif
                                MainMenu[viewscores].routine = CP_ViewScores;
                                #pragma warn +sus

                                return;
                        }
#endif

                        gamestate.oldscore = gamestate.score;

#ifndef SPEAR
                        //
                        // COMING BACK FROM SECRET LEVEL
                        //
                        if (gamestate.mapon == 9)
                                gamestate.mapon = ElevatorBackTo[gamestate.episode];    // back from secret
                        else
                        //
                        // GOING TO SECRET LEVEL
                        //
                        if (playstate == ex_secretlevel)
                                gamestate.mapon = 9;
#else

#define FROMSECRET1             3
#define FROMSECRET2             11

                        //
                        // GOING TO SECRET LEVEL
                        //
                        if (playstate == ex_secretlevel)
                                switch(gamestate.mapon)
                                {
                                 case FROMSECRET1: gamestate.mapon = 18; break;
                                 case FROMSECRET2: gamestate.mapon = 19; break;
                                }
                        else
                        //
                        // COMING BACK FROM SECRET LEVEL
                        //
                        if (gamestate.mapon == 18 || gamestate.mapon == 19)
                                switch(gamestate.mapon)
                                {
                                 case 18: gamestate.mapon = FROMSECRET1+1; break;
                                 case 19: gamestate.mapon = FROMSECRET2+1; break;
                                }
#endif
                        else
                        //
                        // GOING TO NEXT LEVEL
                        //
                                gamestate.mapon++;


                        break;

                case ex_died:
                        Died ();
                        died = true;                    // don't "get psyched!"

                        if (gamestate.lives > -1)
                                break;                          // more lives left

                        VW_FadeOut ();

                        ClearMemory ();

                        CheckHighScore (gamestate.score,gamestate.mapon+1);

                        #pragma warn -sus
                        #ifndef JAPAN
                        _fstrcpy(MainMenu[viewscores].string,STR_VS);
                        #endif
                        MainMenu[viewscores].routine = CP_ViewScores;
                        #pragma warn +sus

                        return;

                case ex_victorious:

#ifndef SPEAR
                        VW_FadeOut ();
#else
                        VL_FadeOut (0,255,0,17,17,300);
#endif
                        ClearMemory ();

                        Victory ();

                        ClearMemory ();

                        CheckHighScore (gamestate.score,gamestate.mapon+1);

                        #pragma warn -sus
                        #ifndef JAPAN
                        strcpy(MainMenu[viewscores].string,STR_VS);
                        #endif
                        MainMenu[viewscores].routine = CP_ViewScores;
                        #pragma warn +sus

                        return;

                default:
                        ClearMemory ();
                        break;
                }

        } while (1);

}

