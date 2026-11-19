// WL_DRAW.C

#include "WL_DEF.H"
#include <dos.h>
#pragma hdrstop

#define PROFILE_WOLF 0

#if PROFILE_WOLF
#include <stdio.h>

static unsigned long prof_rdtsc(void);
#pragma aux prof_rdtsc = \
   "rdtsc" \
   value [eax] \
   modify [edx];

enum {
   PROF_THREED = 0,
   PROF_VGACLEAR,
   PROF_TEX_PLANES,
   PROF_TEX_CEIL,
   PROF_TEX_FLOOR,
   PROF_WALLREFRESH,
   PROF_DRAW_SLICE,
   PROF_VAULT_SPAN,
   PROF_ROOM_VAULT,
   PROF_ARCH_VAULT,
   PROF_HT_VERT,
   PROF_HT_HORIZ,
   PROF_RADIAL_FILLET,
   PROF_QUARTER_COL,
   PROF_BEVEL90,
   PROF_PILLAR_RAY,
   PROF_PILLAR_TEX,
   PROF_BISECTOR_TEX,
   PROF_CORNER_SHADE,
   PROF_FILLET_BLEND,
   PROF_FOG_SHADE,
   PROF_BLEND50,
   PROF_DRAW_SCALEDS,
   PROF_COUNT
};

typedef struct {
   const char *name;
   unsigned long calls;
   double total_cycles;
} prof_slot_t;

static prof_slot_t prof_slots[PROF_COUNT] = {
   {"ThreeDRefresh (total)",    0, 0.0},
   {"VGAClearScreen",           0, 0.0},
   {"DrawTexturedFloor (tot)",  0, 0.0},
   {"  DrawTexturedCeil",       0, 0.0},
   {"  DrawTexturedFloorPass",  0, 0.0},
   {"WallRefresh",              0, 0.0},
   {"DrawWallSlice",            0, 0.0},
   {"DrawVaultSpan",            0, 0.0},
   {"DrawRoomVault",            0, 0.0},
   {"DrawArchVault",            0, 0.0},
   {"CheckHeightTransVert",     0, 0.0},
   {"CheckHeightTransHoriz",    0, 0.0},
   {"ApplyRadialFillet",        0, 0.0},
   {"ApplyQuarterCol",          0, 0.0},
   {"Bevel90RayTest",           0, 0.0},
   {"PillarRayTest",            0, 0.0},
   {"ApplyPillarTex",           0, 0.0},
   {"ApplyBisectorWallTex",     0, 0.0},
   {"CalcCornerShadeLevel",     0, 0.0},
   {"CalcFilletBlendLevel",     0, 0.0},
   {"CalcFogShadeLevel",        0, 0.0},
   {"Blend50",                  0, 0.0},
   {"DrawScaleds",              0, 0.0}
};

static unsigned long prof_frames = 0;

struct ProfScope {
   int id;
   unsigned long t0;
   ProfScope(int i) : id(i), t0(prof_rdtsc()) {}
   ~ProfScope() {
      unsigned long dt = prof_rdtsc() - t0;
      prof_slots[id].calls++;
      prof_slots[id].total_cycles += (double)dt;
   }
};

static void ProfDumpToFile(void)
{
   FILE *fp;
   int order[PROF_COUNT];
   int i, j;
   double frame_cyc;

   if (prof_frames == 0)
      return;
   frame_cyc = prof_slots[PROF_THREED].total_cycles;
   if (frame_cyc <= 0.0)
      frame_cyc = 1.0;

   for (i = 0; i < PROF_COUNT; i++)
      order[i] = i;
   for (i = 0; i < PROF_COUNT - 1; i++)
   {
      for (j = i + 1; j < PROF_COUNT; j++)
      {
         if (prof_slots[order[j]].total_cycles > prof_slots[order[i]].total_cycles)
         {
            int tmp = order[i];
            order[i] = order[j];
            order[j] = tmp;
         }
      }
   }

   fp = fopen("PROFILE.TXT", "wt");
   if (!fp)
      return;
   fprintf(fp, "Wolf4GW Profiling Report (Frames: %lu, Avg Cycles/Frame: %.0f)\n",
           prof_frames, frame_cyc / (double)prof_frames);
   fprintf(fp, "%-25s %10s %8s %12s %12s %7s\n",
           "Function", "Calls", "Calls/Fr", "Cyc/Call", "Cyc/Frame", "%Frame");
   fprintf(fp, "------------------------------------------------------------------------------\n");
   for (i = 0; i < PROF_COUNT; i++)
   {
      int idx = order[i];
      double c = prof_slots[idx].total_cycles;
      unsigned long n = prof_slots[idx].calls;
      double c_per_call = (n > 0) ? (c / (double)n) : 0.0;
      fprintf(fp, "%-25s %10lu %8.1f %12.1f %12.0f %6.2f%%\n",
              prof_slots[idx].name, n,
              (double)n / (double)prof_frames,
              c_per_call,
              c / (double)prof_frames,
              (c * 100.0) / frame_cyc);
   }
   fclose(fp);
}

#define PROF_SCOPE(id) ProfScope _prof_##id(id)
#else
#define PROF_SCOPE(id)
#endif

//#define DEBUGWALLS

/*
=============================================================================

                                                 LOCAL CONSTANTS

=============================================================================
*/

// the door is the last picture before the sprites
#define DOORWALL        (PMSpriteStart-8)

#define ACTORSIZE       0x4000

/*
=============================================================================

                                                 GLOBAL VARIABLES

=============================================================================
*/

#ifdef DEBUGWALLS
unsigned screenloc[3]= {0,0,0};
#else
unsigned screenloc[3]= {PAGE1START,PAGE2START,PAGE3START};
#endif
unsigned freelatch = FREESTART;

long    lasttimecount;
long    frameon;
boolean fpscounter = true;

int         fps_frames=0, fps_time=0, fps=0;

int wallheight[MAXVIEWWIDTH];

//
// math tables
//
short pixelangle[MAXVIEWWIDTH];
long finetangent[FINEANGLES/4];
fixed sintable[ANGLES+ANGLES/4];
fixed *costable = sintable+(ANGLES/4);

//
// refresh variables
//
fixed   viewx,viewy;                    // the focal point
short viewangle;
fixed   viewsin,viewcos;

void    TransformActor (objtype *ob);
void    BuildTables (void);
void    ClearScreen (void);
int     CalcRotate (objtype *ob);
void    DrawScaleds (void);
void    CalcTics (void);
void    FixOfs (void);
void    ThreeDRefresh (void);



//
// wall optimization variables
//
int     lastside;               // true for vertical
long    lastintercept;
int     lasttilehit;
int     lasttexture;

//
// ray tracing variables
//
short focaltx,focalty,viewtx,viewty;
longword xpartialup,xpartialdown,ypartialup,ypartialdown;

short midangle,angle;

word tilehit;
int pixx;

short xtile,ytile;
short xtilestep,ytilestep;
long xintercept,yintercept;
word xstep,ystep; // long
word xspot,yspot;
int texdelta;

word horizwall[MAXWALLTILES],vertwall[MAXWALLTILES];


/*
============================================================================

                           3 - D  DEFINITIONS

============================================================================
*/

/*
========================
=
= TransformActor
=
= Takes paramaters:
=   gx,gy               : globalx/globaly of point
=
= globals:
=   viewx,viewy         : point of view
=   viewcos,viewsin     : sin/cos of viewangle
=   scale               : conversion from global value to screen value
=
= sets:
=   screenx,transx,transy,screenheight: projected edge location and size
=
========================
*/


//
// transform actor
//
void TransformActor (objtype *ob)
{
        fixed gx,gy,gxt,gyt,nx,ny;

//
// translate point to view centered coordinates
//
        gx = ob->x-viewx;
        gy = ob->y-viewy;

//
// calculate newx
//
        gxt = FixedMul(gx,viewcos);
        gyt = FixedMul(gy,viewsin);
        nx = gxt-gyt-ACTORSIZE;         // fudge the shape forward a bit, because
                                                                // the midpoint could put parts of the shape
                                                                // into an adjacent wall

//
// calculate newy
//
        gxt = FixedMul(gx,viewsin);
        gyt = FixedMul(gy,viewcos);
        ny = gyt+gxt;

//
// calculate perspective ratio
//
        ob->transx = nx;
        ob->transy = ny;

        if (nx<mindist)                 // too close, don't overflow the divide
        {
          ob->viewheight = 0;
          return;
        }

        ob->viewx = (word)(centerx + ny*scale/nx);      // DEBUG: use assembly divide

//
// calculate height (heightnumerator/(nx>>8))
//
        ob->viewheight = (word)(heightnumerator/(nx>>8));
}

//==========================================================================

/*
========================
=
= TransformTile
=
= Takes paramaters:
=   tx,ty               : tile the object is centered in
=
= globals:
=   viewx,viewy         : point of view
=   viewcos,viewsin     : sin/cos of viewangle
=   scale               : conversion from global value to screen value
=
= sets:
=   screenx,transx,transy,screenheight: projected edge location and size
=
= Returns true if the tile is withing getting distance
=
========================
*/

boolean TransformTile (int tx, int ty, short *dispx, short *dispheight)
{
        fixed gx,gy,gxt,gyt,nx,ny;

//
// translate point to view centered coordinates
//
        gx = ((long)tx<<TILESHIFT)+0x8000-viewx;
        gy = ((long)ty<<TILESHIFT)+0x8000-viewy;

//
// calculate newx
//
        gxt = FixedMul(gx,viewcos);
        gyt = FixedMul(gy,viewsin);
        nx = gxt-gyt-0x2000;            // 0x2000 is size of object

//
// calculate newy
//
        gxt = FixedMul(gx,viewsin);
        gyt = FixedMul(gy,viewcos);
        ny = gyt+gxt;


//
// calculate height / perspective ratio
//
        if (nx<mindist)                 // too close, don't overflow the divide
                *dispheight = 0;
        else
        {
                *dispx = (short)(centerx + ny*scale/nx);        // DEBUG: use assembly divide
                *dispheight = (short)(heightnumerator/(nx>>8));
        }

//
// see if it should be grabbed (measured from player body, not pulled-back camera)
//
        gx = ((long)tx<<TILESHIFT)+0x8000-player->x;
        gy = ((long)ty<<TILESHIFT)+0x8000-player->y;
        if (gx > -0xB000L && gx < 0xB000L && gy > -0xB000L && gy < 0xB000L)
                return true;
        else
                return false;
}

//==========================================================================

/*
====================
=
= CalcHeight
=
= Calculates the height of xintercept,yintercept from viewx,viewy
=
====================
*/

int CalcHeight();
#pragma aux CalcHeight = \
        "mov    eax,dword ptr xintercept" \
        "sub    eax,dword ptr viewx" \
        "imul   dword ptr viewcos" \
        "shrd   eax,edx,16" \
        "mov    edi,eax" \
        "mov    eax,dword ptr yintercept" \
        "sub    eax,dword ptr viewy" \
        "imul   dword ptr viewsin" \
        "shrd   eax,edx,16" \
        "sub    edi,eax" \
        "cmp    edi,1024" \
        "jge    dontclip" \
        "mov    edi,1024" \
        "dontclip:" \
        "xor    edx,edx" \
        "sar    edi,9" \
        "mov    eax,dword ptr heightnumerator" \
        "sar    eax,1" \
        "div    edi" \
        value [eax] \
        modify exact [eax edx edi]

//==========================================================================

/*
===================
=
= ScalePost
=
===================
*/

byte *postsource;
int postx;
int postwidth;
static int horiz_y = 100;

// usage: masks[width-1][xpos&3]
byte masks[4][4]={{1,2,4,8},{3,6,12,0},{7,14,0,0},{15,0,0,0}};

void ScalePost()
{
   int ywcount,yoffs,yw,yd,yendoffs;
   byte col;

   VGAMAPMASK(masks[postwidth-1][postx&3]);
   ywcount=yd=wallheight[postx]>>3;

   if(yd<=0) yd=100;
   yoffs=(horiz_y-ywcount)*80;
   if(yoffs<0) yoffs=0;
   yoffs+=postx>>2;
   yendoffs=horiz_y+ywcount-1;
   yw=63;
   while(yendoffs>=viewheight)
   {
      ywcount-=32;
      while(ywcount<=0)
      {
         ywcount+=yd;
         yw--;
      }
      yendoffs--;
   }
   if(yw<0) return;
   col=((byte *)postsource)[yw];
   yendoffs=yendoffs*80+(postx>>2);
   while(yoffs<=yendoffs)
   {
      vbuf[yendoffs]=col;
      ywcount-=32;
      if(ywcount<=0)
      {
         do
         {
            ywcount+=yd;
            yw--;
         }
         while(ywcount<=0);
         if(yw<0) break;
         col=postsource[yw];
      }
      yendoffs-=80;
   }
}

boolean opt_edge_control = true;
boolean opt_arc = true;
boolean opt_planes = true;
boolean opt_room_light = true;
boolean opt_floors = true;
boolean opt_high_ceil = true;
boolean opt_subfloors = true;
int opt_notex = 0;
boolean opt_mouselook = false;
boolean opt_thirdperson = true;
short   player_pitch = 0;
short   cam_blend = 0;
long    cam_eye_x = 0, cam_eye_y = 0;
short   cam_eye_z = 32;
short   cam_auto_pitch = 0;
int opt_vault = 1;

enum {
   DBG_WALL_N = 0,
   DBG_WALL_S,
   DBG_WALL_W,
   DBG_WALL_E,
   DBG_EDGE_CURVE,
   DBG_ARCH_VAULT,
   DBG_ARCH_LUNETTE,
   DBG_ROOM_VAULT,
   DBG_STAIR,
   DBG_SLOPE,
   DBG_FLOOR_0,
   DBG_FLOOR_LOW,
   DBG_FLOOR_HIGH,
   DBG_CEIL_1,
   DBG_CEIL_2,
   DBG_SKY,
   DBG_DOOR,
   DBG_COL_CNT
};
static byte dbg_col[DBG_COL_CNT];
static boolean dbg_cols_built = false;
static int col_dbg_face = -1;
static void BuildDbgCols(void);

#define SKY_PLANE_Z 30000

static short cur_floorz, cur_ceilz, cur_viewz, arch_niche_ceilz;
static boolean cur_ceil_sky = false;
static int col_ytop, col_ybot;
static byte hit_door_arch, arch_niche_dir;

static short CurCeilPlaneZ(void)
{
   return cur_ceil_sky ? (short)SKY_PLANE_Z : cur_ceilz;
}

#define MAX_FRAME_PLANES 16
#define MAX_CEIL_SPANS 8
#define MAX_FLOOR_SPANS 16
#define MAX_PORTAL_CLIPS 4

typedef struct
{
   int wh;
   short ytop;
   short ybot;
} portalclip_t;

static short frame_ceil_z[MAX_FRAME_PLANES];
static int   frame_ceil_cnt = 0;
static int   frame_ceil_max_y[MAX_FRAME_PLANES];
static short frame_floor_z[MAX_FRAME_PLANES];
static int   frame_floor_cnt = 0;
static int   frame_floor_min_y[MAX_FRAME_PLANES];
static int   frame_floor_max_y[MAX_FRAME_PLANES];

static short col_ceil_y0[MAXVIEWWIDTH][MAX_CEIL_SPANS];
static short col_ceil_y1[MAXVIEWWIDTH][MAX_CEIL_SPANS];
static byte  col_ceil_ci[MAXVIEWWIDTH][MAX_CEIL_SPANS];
static byte  col_ceil_cnt[MAXVIEWWIDTH];
static short col_floor_sp_y0[MAXVIEWWIDTH][MAX_FLOOR_SPANS];
static short col_floor_sp_y1[MAXVIEWWIDTH][MAX_FLOOR_SPANS];
static byte  col_floor_sp_fi[MAXVIEWWIDTH][MAX_FLOOR_SPANS];
static byte  col_floor_sp_cnt[MAXVIEWWIDTH];
static short col_ceil_cap[MAXVIEWWIDTH];
static short col_floor_cap[MAXVIEWWIDTH];
static portalclip_t col_clip[MAXVIEWWIDTH][MAX_PORTAL_CLIPS];
static byte  col_clip_cnt[MAXVIEWWIDTH];
static int   col_topdoor_wh[MAXVIEWWIDTH];
static short col_topdoor_y[MAXVIEWWIDTH];
static int   col_botdoor_wh[MAXVIEWWIDTH];
static short col_botdoor_y[MAXVIEWWIDTH];
static int   col_uncov_top, col_uncov_bot, span_half_h;
static int   span_max_ceil_y, span_min_ceil_cov_y;
static int   span_min_floor_y, span_max_floor_y, span_min_floor_bot;
static boolean col_skip_ceil_span = false;
static boolean col_skip_floor_span = false;
static short cur_sprite_z = 0;

static void PushColPortalClip(int x, int wh, int ytop, int ybot_excl)
{
   byte cnt = col_clip_cnt[x];
   if(ytop <= 0 && ybot_excl >= viewheight)
      return;
   if(cnt > 0 && col_clip[x][cnt - 1].wh == wh)
   {
      if(ytop > col_clip[x][cnt - 1].ytop) col_clip[x][cnt - 1].ytop = (short)ytop;
      if(ybot_excl < col_clip[x][cnt - 1].ybot) col_clip[x][cnt - 1].ybot = (short)ybot_excl;
      return;
   }
   if(cnt < MAX_PORTAL_CLIPS)
   {
      col_clip[x][cnt].wh = wh;
      col_clip[x][cnt].ytop = (short)ytop;
      col_clip[x][cnt].ybot = (short)ybot_excl;
      col_clip_cnt[x] = cnt + 1;
   }
}

static byte GetCeilPlaneIdx(short cz)
{
   int i;
   for(i = 0; i < frame_ceil_cnt; i++)
      if(frame_ceil_z[i] == cz) return (byte)i;
   if(frame_ceil_cnt < MAX_FRAME_PLANES)
   {
      i = frame_ceil_cnt++;
      frame_ceil_z[i] = cz;
      frame_ceil_max_y[i] = -1;
      return (byte)i;
   }
   return (byte)(MAX_FRAME_PLANES - 1);
}

static byte GetFloorPlaneIdx(short fz)
{
   int i;
   for(i = 0; i < frame_floor_cnt; i++)
      if(frame_floor_z[i] == fz) return (byte)i;
   if(frame_floor_cnt < MAX_FRAME_PLANES)
   {
      i = frame_floor_cnt++;
      frame_floor_z[i] = fz;
      frame_floor_min_y[i] = viewheight;
      frame_floor_max_y[i] = -1;
      return (byte)i;
   }
   return (byte)(MAX_FRAME_PLANES - 1);
}

static void PushUncovCeilSpan(int x, int y0, int y1, short cz)
{
   if(cz <= cur_viewz)
      return;
   if(y1 >= (int)col_ceil_cap[x])
      y1 = (int)col_ceil_cap[x] - 1;
   if(y1 >= span_half_h)
      y1 = span_half_h - 1;
   if(y0 < 0)
      y0 = 0;
   if(y0 <= y1 && col_ceil_cnt[x] < MAX_CEIL_SPANS)
   {
      int idx = col_ceil_cnt[x]++;
      col_ceil_y0[x][idx] = (short)y0;
      col_ceil_y1[x][idx] = (short)y1;
      col_ceil_ci[x][idx] = GetCeilPlaneIdx(cz);
   }
}

static void PushUncovFloorSpan(int x, int y0, int y1, short fz)
{
   if(fz >= cur_viewz)
      return;
   if(y0 < (int)col_floor_cap[x])
      y0 = (int)col_floor_cap[x];
   if(y0 < span_half_h)
      y0 = span_half_h;
   if(y1 >= viewheight)
      y1 = viewheight - 1;
   if(y0 <= y1 && col_floor_sp_cnt[x] < MAX_FLOOR_SPANS)
   {
      int idx = col_floor_sp_cnt[x]++;
      col_floor_sp_y0[x][idx] = (short)y0;
      col_floor_sp_y1[x][idx] = (short)y1;
      col_floor_sp_fi[x][idx] = GetFloorPlaneIdx(fz);
   }
}

static void MarkColDrawnSpan(int x, int y0, int y1)
{
   int top_end, bot_beg;
   if(!opt_floors)
      return;
   if(col_skip_ceil_span)
   {
      if(y0 < (int)col_ceil_cap[x])
         col_ceil_cap[x] = (short)y0;
      if(y1 >= span_half_h)
      {
         bot_beg = y1 + 1;
         if(bot_beg <= col_uncov_bot)
            PushUncovFloorSpan(x, bot_beg, col_uncov_bot, cur_floorz);
      }
      if(y0 - 1 < col_uncov_bot)
         col_uncov_bot = y0 - 1;
      return;
   }
   if(col_skip_floor_span)
   {
      if(y1 + 1 > (int)col_floor_cap[x])
         col_floor_cap[x] = (short)(y1 + 1);
      if(y0 < span_half_h)
      {
         top_end = y0 - 1;
         if(col_uncov_top <= top_end)
            PushUncovCeilSpan(x, col_uncov_top, top_end, CurCeilPlaneZ());
      }
      if(y1 + 1 > col_uncov_top)
         col_uncov_top = y1 + 1;
      return;
   }
   if(y0 < span_half_h)
   {
      top_end = y0 - 1;
      if(col_uncov_top <= top_end)
         PushUncovCeilSpan(x, col_uncov_top, top_end, CurCeilPlaneZ());
      if(y1 + 1 > col_uncov_top)
         col_uncov_top = y1 + 1;
   }
   if(y1 >= span_half_h)
   {
      bot_beg = y1 + 1;
      if(bot_beg <= col_uncov_bot)
         PushUncovFloorSpan(x, bot_beg, col_uncov_bot, cur_floorz);
      if(y0 - 1 < col_uncov_bot)
         col_uncov_bot = y0 - 1;
   }
}

static void FinalizeColSpan(int x)
{
   int c, k;
   if(!opt_floors)
      return;
   if(col_uncov_top < span_half_h)
      PushUncovCeilSpan(x, col_uncov_top, span_half_h - 1, CurCeilPlaneZ());
   if(col_uncov_bot >= span_half_h)
      PushUncovFloorSpan(x, span_half_h, col_uncov_bot, cur_floorz);

   c = col_ceil_cnt[x];
   if(c == 0)
      span_min_ceil_cov_y = 0;
   else
   {
      int last_y1 = col_ceil_y1[x][c - 1];
      if(last_y1 > span_max_ceil_y)
         span_max_ceil_y = last_y1;
      if(col_ceil_y0[x][0] > 0)
         span_min_ceil_cov_y = 0;
      else if(col_ceil_y1[x][0] + 1 < span_min_ceil_cov_y)
         span_min_ceil_cov_y = col_ceil_y1[x][0] + 1;
      for(k = 0; k < c; k++)
      {
         int ci = col_ceil_ci[x][k];
         int y1 = col_ceil_y1[x][k];
         if(y1 > frame_ceil_max_y[ci])
            frame_ceil_max_y[ci] = y1;
      }
   }

   c = col_floor_sp_cnt[x];
   if(c == 0)
      span_min_floor_bot = span_half_h - 1;
   else
   {
      int min_y0 = col_floor_sp_y0[x][c - 1];
      int max_y1 = col_floor_sp_y1[x][0];
      if(min_y0 < span_min_floor_y)
         span_min_floor_y = min_y0;
      if(c == 1 && max_y1 == viewheight - 1)
      {
         if(col_floor_sp_y0[x][0] > span_max_floor_y)
            span_max_floor_y = col_floor_sp_y0[x][0];
      }
      else
         span_max_floor_y = viewheight;
      if(max_y1 < span_min_floor_bot)
         span_min_floor_bot = max_y1;
      for(k = 0; k < c; k++)
      {
         int fi = col_floor_sp_fi[x][k];
         int fy0 = col_floor_sp_y0[x][k];
         int fy1 = col_floor_sp_y1[x][k];
         if(fy0 < frame_floor_min_y[fi]) frame_floor_min_y[fi] = fy0;
         if(fy1 > frame_floor_max_y[fi]) frame_floor_max_y[fi] = fy1;
      }
   }
}

// Semicircular arch cutout profile (0 at u=0,63; 32 at u=31,32)
static const byte arch_offset[64] = {
   0,  8, 11, 13, 15, 17, 19, 20,
  21, 22, 24, 24, 25, 26, 27, 28,
  28, 29, 29, 30, 30, 30, 31, 31,
  31, 31, 32, 32, 32, 32, 32, 32,
  32, 32, 32, 32, 32, 32, 31, 31,
  31, 31, 30, 30, 30, 29, 29, 28,
  28, 27, 26, 25, 24, 24, 22, 21,
  20, 19, 17, 15, 13, 11,  8,  0
};

static int WallTexRow(int z, int z_top)
{
   int row = (~z) & 63;
   if(z_top > 64 || z < 0)
   {
      if(row == 0)
         row = 1;
      else if(row == 63)
         row = 62;
   }
   return row;
}

static byte wall_shade_lut[8][256];
static byte dark_wall_shade_lut[8][256];
static byte half_bright_lut[256];
static byte ident_lut[256];
static boolean wall_shade_built = false;

#ifdef USE_ASM
#if AREATILE != 107 || NUMAREAS != 37
#error "Update AREATILE/NUMAREAS in WL_DRAW_A.ASM"
#endif
extern "C" {
void __cdecl AsmDrawWallFast(byte *vmem, int count, long z_fp, long z_step,
                             const byte *tex, const byte *slut, int is_tall);
void __cdecl AsmDrawVaultSpan(byte *vmem, int count, long z_fp, long z_step,
                              long v_fp, long v_step, const byte *tex_base,
                              const byte *slut, int mode);
void __cdecl AsmDrawPlaneRow(byte *dst, int row_bytes, long wx, long wy,
                             long step4_x, long step4_y, const word *map0,
                             byte **area_ftex, const byte *area_dark,
                             const byte *lit_slut, const byte *dark_slut,
                             const byte *cur_ftex, const byte *cur_slut);
}
#endif
static int col_shade_level = -1;
static byte *col_blend_tex = NULL;
static int col_blend_level = 0;
static boolean col_dark_room = false;
static int col_z_tex_shift = 0;
static boolean col_z_tex_double = false;
static boolean col_mirror_top = false;
static void BuildWallShadeLUT(void);
static void BuildTexAvgColors(void);
static byte LookupTexAvgColor(const byte *tex);
static byte tex_avg_color[512];
static boolean tex_avg_built = false;

static void FillColSpanDown(byte *vmem, int cnt, byte col)
{
   while(cnt-- > 0)
   {
      *vmem = col;
      vmem += 80;
   }
}

static byte Blend50(byte c1, byte c2);
static byte blend50_lut[256][256];
static byte blend50_valid[256][32];

#define FAST_BLEND50(c1, c2) \
   (((c1) == (c2)) ? (c1) : \
    ((blend50_valid[c1][(c2) >> 3] & (1 << ((c2) & 7))) ? blend50_lut[c1][c2] : Blend50((c1), (c2))))

static signed char fog_lut[1024];
static int fog_lut_vh = -1;
static byte sqrt_lut[81][81];
static long inv_span_lut[512];
static long z_step_lut[1024];
static int wh_lut[4096];
static long wh_lut_hn = -1;
static boolean fast_luts_built = false;

static void BuildWhLUT(void)
{
   long hn_half = heightnumerator >> 1;
   int i;
   for(i = 2; i < 4096; i++)
   {
      int v = (int)(hn_half / (long)i);
      wh_lut[i] = (v > 0) ? v : 800;
   }
   wh_lut[0] = wh_lut[2];
   wh_lut[1] = wh_lut[2];
   wh_lut_hn = heightnumerator;
}

static void BuildFastMathLUTs(void)
{
   int i, j;
   for(i = 0; i < 81; i++)
      for(j = 0; j < 81; j++)
         sqrt_lut[i][j] = (byte)sqrt((double)(i * i + j * j));
   inv_span_lut[0] = 65536L;
   for(i = 1; i < 512; i++)
      inv_span_lut[i] = 65536L / (long)i;
   z_step_lut[0] = 16777216L;
   for(i = 1; i < 1024; i++)
      z_step_lut[i] = 16777216L / (long)i;
   BuildWhLUT();
   for(i = 0; i < 256; i++)
      ident_lut[i] = (byte)i;
   fast_luts_built = true;
}

static void BuildFogLUT(void)
{
   int shade_h = ((viewheight >> 1) * 3) / 4;
   int i;
   for(i = 0; i < 1024; i++)
   {
      if(shade_h <= 0 || i >= shade_h)
         fog_lut[i] = -1;
      else
      {
         int s = 7 - (i * 8) / shade_h;
         if(s < 0) s = 0;
         if(s > 7) s = 7;
         fog_lut[i] = (signed char)s;
      }
   }
   fog_lut_vh = viewheight;
}

static boolean IsCellDark(int tx, int ty)
{
   word t;
   if(!opt_room_light)
      return false;
   if(tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return false;
   t = *(mapsegs[0] + (ty << mapshift) + tx);
   if(t >= AREATILE && t < AREATILE + NUMAREAS)
      return !area_has_lamp[t - AREATILE];
   if(player && player->areanumber < NUMAREAS)
      return !area_has_lamp[player->areanumber];
   return false;
}

static byte SampleWallTex(byte *tex, int row, byte *btex, int blevel, byte *slut, boolean dark)
{
   byte c1 = tex[row];
   if(blevel > 0 && btex)
   {
      byte c2 = btex[row];
      if(c1 != c2)
      {
         if(blevel >= 8)      c1 = c2;
         else if(blevel == 7) c1 = FAST_BLEND50(c2, FAST_BLEND50(c2, FAST_BLEND50(c1, c2)));
         else if(blevel == 6) c1 = FAST_BLEND50(c2, FAST_BLEND50(c1, c2));
         else if(blevel == 5) c1 = FAST_BLEND50(FAST_BLEND50(c1, c2), FAST_BLEND50(c2, FAST_BLEND50(c1, c2)));
         else if(blevel == 4) c1 = FAST_BLEND50(c1, c2);
         else if(blevel == 2) c1 = FAST_BLEND50(c1, FAST_BLEND50(c1, c2));
         else if(blevel == 1) c1 = FAST_BLEND50(c1, FAST_BLEND50(c1, FAST_BLEND50(c1, c2)));
         else                 c1 = FAST_BLEND50(FAST_BLEND50(c1, c2), FAST_BLEND50(c1, FAST_BLEND50(c1, c2)));
      }
   }
   if(slut)
      c1 = slut[c1];
   if(dark)
      c1 = half_bright_lut[c1];
   return c1;
}

static int CalcFogShadeLevel(int wh)
{
   int dy_eq;
   PROF_SCOPE(PROF_FOG_SHADE);
   if(!opt_planes)
      return -1;
   if(fog_lut_vh != viewheight)
      BuildFogLUT();
   dy_eq = wh >> 3;
   if(dy_eq < 0) dy_eq = 0;
   if(dy_eq >= 1024) return -1;
   return (int)fog_lut[dy_eq];
}

static void DrawWallSlice(int x, int zbot, int ztop, int wallh, byte *tex, int yclip_top, int yclip_bot)
{
   int y1, y2, y_cur, y_start;
   int eff_shade, fog_s, prev_z;
   long z_step, z_fp;
   byte col;
   byte *vmem;
   byte *slut = NULL;
   PROF_SCOPE(PROF_DRAW_SLICE);

   if(ztop <= zbot || yclip_top > yclip_bot)
      return;

   if(wallh <= 0) wallh = 800;

   eff_shade = col_shade_level;
   fog_s = CalcFogShadeLevel(wallh);
   if(fog_s >= 0)
   {
      if(eff_shade < 0)
         eff_shade = fog_s;
      else
      {
         eff_shade = fog_s + (eff_shade >> 1);
         if(eff_shade > 7) eff_shade = 7;
      }
   }

   if(eff_shade >= 0 || col_dark_room)
   {
      if(!wall_shade_built)
         BuildWallShadeLUT();
      if(eff_shade >= 0)
         slut = col_dark_room ? dark_wall_shade_lut[eff_shade] : wall_shade_lut[eff_shade];
      else
         slut = half_bright_lut;
   }

   y1 = horiz_y - (int)(((long)(ztop - cur_viewz) * (long)wallh) / 256L);
   y2 = horiz_y - (int)(((long)(zbot - cur_viewz) * (long)wallh) / 256L) - 1;

   if(y1 > yclip_bot || y2 < yclip_top || y1 > y2)
      return;

   y_cur = y2;
   y_start = (y1 < yclip_top) ? yclip_top : y1;
   if(!fast_luts_built)
      BuildFastMathLUTs();
   z_step = (wallh < 1024) ? z_step_lut[wallh] : (16777216L / (long)wallh);
   z_fp = (long)(zbot - col_z_tex_shift) << 16;
   if(col_z_tex_double)
   {
      z_step <<= 1;
      z_fp <<= 1;
   }

   if(y_cur > yclip_bot)
   {
      z_fp += (long)(y_cur - yclip_bot) * z_step;
      y_cur = yclip_bot;
   }

   MarkColDrawnSpan(x, y_start, y_cur);
   vmem = vbuf + y_cur * 80 + (x >> 2);
   prev_z = -32000;
   col = 0;

   if(opt_notex == 1)
   {
      int cnt = y_cur - y_start + 1;
      byte dc;
      if(!dbg_cols_built) BuildDbgCols();
      dc = dbg_col[(col_dbg_face >= 0 && col_dbg_face < DBG_COL_CNT) ? col_dbg_face : DBG_WALL_N];
      col = SampleWallTex(&dc, 0, NULL, 0, slut, false);
      while(cnt-- > 0)
      {
         *vmem = col;
         vmem -= 80;
      }
   }
   else if(opt_notex)
   {
      byte c1 = LookupTexAvgColor(tex);
      byte c2 = (col_blend_tex && col_blend_level > 0) ? LookupTexAvgColor(col_blend_tex) : c1;
      int cnt = y_cur - y_start + 1;
      col = SampleWallTex(&c1, 0, (col_blend_tex && col_blend_level > 0) ? &c2 : NULL, col_blend_level, slut, false);
      while(cnt-- > 0)
      {
         *vmem = col;
         vmem -= 80;
      }
   }
   else if(col_mirror_top)
   {
      while(y_cur >= y_start)
      {
         int z_tex = (int)(z_fp >> 16);
         if(z_tex != prev_z)
         {
            int row = (z_tex >= 64) ? ((z_tex - 64) & 63) : ((~z_tex) & 63);
            prev_z = z_tex;
            col = tex[row];
            if(slut) col = slut[col];
         }
         *vmem = col;
         vmem -= 80;
         y_cur--;
         z_fp += z_step;
      }
   }
   else if(!col_blend_tex || col_blend_level <= 0)
   {
      int is_tall = (!col_z_tex_double && (ztop - zbot > 64 || (ztop - col_z_tex_shift) > 64)) ? 1 : 0;
#ifdef USE_ASM
      AsmDrawWallFast(vmem, y_cur - y_start + 1, z_fp, z_step, tex,
                      slut ? slut : ident_lut, is_tall);
#else
      while(y_cur >= y_start)
      {
         int z_tex = (int)(z_fp >> 16);
         if(z_tex != prev_z)
         {
            int row = (~z_tex) & 63;
            prev_z = z_tex;
            if(is_tall)
            {
               if(row == 0) row = 1;
               else if(row == 63) row = 62;
            }
            col = tex[row];
            if(slut) col = slut[col];
         }
         *vmem = col;
         vmem -= 80;
         y_cur--;
         z_fp += z_step;
      }
#endif
   }
   else
   {
      int row_top = (ztop - zbot > 64 || (ztop - col_z_tex_shift) > 64) ? (TILE_UNIT_HEIGHT * 2) : (ztop - col_z_tex_shift);
      while(y_cur >= y_start)
      {
         int z_tex = (int)(z_fp >> 16);
         if(z_tex != prev_z)
         {
            prev_z = z_tex;
            col = SampleWallTex(tex, WallTexRow(z_tex, row_top), col_blend_tex, col_blend_level, slut, false);
         }
         *vmem = col;
         vmem -= 80;
         y_cur--;
         z_fp += z_step;
      }
   }
}

static int PickArchTextureVert(int nx, int ny);
static int PickArchTextureHoriz(int nx, int ny);

static void DrawVaultSpan(int y_target, int wpic, int v0, int v1, int z0, int z1, boolean vault_dark, int fog_s)
{
   int span, y_end;
   long inv_s, z_fp, z_step, v_fp, v_step;
   byte *vmem;
   byte *tex_base;
   byte *slut = NULL;
   PROF_SCOPE(PROF_VAULT_SPAN);

   if(y_target <= col_ytop || col_ytop > col_ybot)
      return;
   if(wpic < 0)
   {
      col_ytop = (y_target <= col_ybot + 1) ? y_target : col_ybot + 1;
      return;
   }

   if(fog_s >= 0)
   {
      if(!wall_shade_built)
         BuildWallShadeLUT();
      slut = vault_dark ? dark_wall_shade_lut[fog_s] : wall_shade_lut[fog_s];
   }

   if(!fast_luts_built)
      BuildFastMathLUTs();

   span = y_target - col_ytop;
   inv_s = (span < 512) ? inv_span_lut[span] : (65536L / (long)span);
   z_step = (long)(z1 - z0) * inv_s;
   v_step = (long)(v1 - v0) * inv_s;
   z_fp = ((long)z0 << 16) + 0x8000L;
   v_fp = ((long)v0 << 16) + 0x8000L;
   tex_base = Pages + (wpic << 12);

   y_end = (y_target - 1 < col_ybot) ? (y_target - 1) : col_ybot;
   vmem = vbuf + col_ytop * 80 + (pixx >> 2);
   col_skip_floor_span = true;
   if(opt_notex)
   {
      int cnt = y_end - col_ytop + 1;
      if(cnt > 0)
      {
         byte pcol;
         if(opt_notex == 1)
         {
            if(!dbg_cols_built) BuildDbgCols();
            pcol = dbg_col[DBG_ROOM_VAULT];
         }
         else
         {
            if(!tex_avg_built) BuildTexAvgColors();
            pcol = (wpic < 512) ? tex_avg_color[wpic] : 0;
         }
         if(slut) pcol = slut[pcol];
         else if(vault_dark) pcol = half_bright_lut[pcol];
         MarkColDrawnSpan(pixx, col_ytop, y_end);
         FillColSpanDown(vmem, cnt, pcol);
         col_ytop += cnt;
      }
   }
   else
   {
#ifdef USE_ASM
   {
      int cnt = y_end - col_ytop + 1;
      if(cnt > 0)
      {
         MarkColDrawnSpan(pixx, col_ytop, y_end);
         AsmDrawVaultSpan(vmem, cnt, z_fp, z_step, v_fp, v_step, tex_base,
                          slut ? slut : (vault_dark ? half_bright_lut : ident_lut), 0);
         col_ytop += cnt;
      }
   }
#else
   if(col_ytop <= y_end)
      MarkColDrawnSpan(pixx, col_ytop, y_end);
   while(col_ytop <= y_end)
   {
      int z_interp = (int)(z_fp >> 16);
      int v_interp = (int)(v_fp >> 16);
      int vrow = WallTexRow(z_interp, cur_ceilz);
      byte pcol;
      if(vrow < 3) vrow = 3;
      else if(vrow > 60) vrow = 60;
      pcol = (tex_base + ((v_interp & 63) << 6))[vrow];
      if(slut)
         pcol = slut[pcol];
      else if(vault_dark)
         pcol = half_bright_lut[pcol];
      *vmem = pcol;
      vmem += 80;
      col_ytop++;
      z_fp += z_step;
      v_fp += v_step;
   }
#endif
   }
   col_skip_floor_span = false;
}

static int VaultHeightOffset(int d)
{
   if(d >= 32)
      return 32;
   if(d < 0)
      d = 0;
   if(opt_vault == 2)
      return d;
   return arch_offset[d];
}

static int VaultDistToNeighbor(int tx, int ty, int ux_raw, int uy_raw, int dir)
{
   int nx = tx, ny = ty;
   int d, d_bev;
   byte bf;

   if(dir == 0)      { nx = tx - 1; d = ux_raw; }
   else if(dir == 1) { nx = tx + 1; d = 63 - ux_raw; }
   else if(dir == 2) { ny = ty - 1; d = uy_raw; }
   else              { ny = ty + 1; d = 63 - uy_raw; }

   if(opt_edge_control && nx >= 0 && nx < mapwidth && ny >= 0 && ny < mapheight &&
      tileheight[nx][ny].special == CELL_BEVEL90)
   {
      bf = tilefillet[nx][ny];
      if(dir == 0)
      {
         int lx = 64 + ux_raw, ly = uy_raw;
         if((bf & FILLET_NE) && ly < 16)       { d_bev = ((lx - ly - 48) * 181) >> 8; if(d_bev > d) d = d_bev; }
         else if((bf & FILLET_SE) && ly >= 48) { d_bev = ((lx + ly - 112) * 181) >> 8; if(d_bev > d) d = d_bev; }
      }
      else if(dir == 1)
      {
         int lx = ux_raw - 64, ly = uy_raw;
         if((bf & FILLET_NW) && ly < 16)       { d_bev = ((16 - lx - ly) * 181) >> 8; if(d_bev > d) d = d_bev; }
         else if((bf & FILLET_SW) && ly >= 48) { d_bev = ((ly - lx - 48) * 181) >> 8; if(d_bev > d) d = d_bev; }
      }
      else if(dir == 2)
      {
         int lx = ux_raw, ly = 64 + uy_raw;
         if((bf & FILLET_SW) && lx < 16)       { d_bev = ((ly - lx - 48) * 181) >> 8; if(d_bev > d) d = d_bev; }
         else if((bf & FILLET_SE) && lx >= 48) { d_bev = ((lx + ly - 112) * 181) >> 8; if(d_bev > d) d = d_bev; }
      }
      else
      {
         int lx = ux_raw, ly = uy_raw - 64;
         if((bf & FILLET_NW) && lx < 16)       { d_bev = ((16 - lx - ly) * 181) >> 8; if(d_bev > d) d = d_bev; }
         else if((bf & FILLET_NE) && lx >= 48) { d_bev = ((lx - ly - 48) * 181) >> 8; if(d_bev > d) d = d_bev; }
      }
   }

   if(d < 0) d = 0;
   return d;
}

static boolean IsTallArchNeighbor(int nx, int ny, short ref_ceilz)
{
   if(nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
      return false;
   return (tilemap[nx][ny] == 0 &&
           (tileheight[nx][ny].flags & TH_ARCH_CUTOUT) &&
           tileheight[nx][ny].ceilz + 32 > ref_ceilz - 32);
}

static boolean IsVaultSolidForCeil(int nx, int ny, short ref_ceilz)
{
   byte t;
   if(nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
      return false;
   if(IsTallArchNeighbor(nx, ny, ref_ceilz))
      return false;
   t = tilemap[nx][ny];
   return ((t != 0 && !(t & 0x80) && t != 64) || tileheight[nx][ny].ceilz < ref_ceilz);
}

static int VaultDistToDiagCorner(int tx, int ty, int ux_raw, int uy_raw, int diag_dir, int *out_vtex)
{
   int nx, ny, dx, dy, d;
   byte opp_corner;

   if(diag_dir == 0)      { nx = tx - 1; ny = ty - 1; dx = ux_raw;      dy = uy_raw;      opp_corner = FILLET_SE; }
   else if(diag_dir == 1) { nx = tx + 1; ny = ty - 1; dx = 63 - ux_raw; dy = uy_raw;      opp_corner = FILLET_SW; }
   else if(diag_dir == 2) { nx = tx - 1; ny = ty + 1; dx = ux_raw;      dy = 63 - uy_raw; opp_corner = FILLET_NE; }
   else                   { nx = tx + 1; ny = ty + 1; dx = 63 - ux_raw; dy = 63 - uy_raw; opp_corner = FILLET_NW; }

   if(opt_edge_control && tileheight[nx][ny].special == CELL_BEVEL90 &&
      (tilefillet[nx][ny] & opp_corner))
   {
      if(dx - dy > 16)
      {
         int ax = (dx < 0) ? -dx : dx, ay = dy + 16;
         if(ay < 0) ay = -ay;
         d = (ax < 81 && ay < 81) ? sqrt_lut[ax][ay] : (int)sqrt((double)(dx * dx + (dy + 16) * (dy + 16)));
      }
      else if(dy - dx > 16)
      {
         int ax = dx + 16, ay = (dy < 0) ? -dy : dy;
         if(ax < 0) ax = -ax;
         d = (ax < 81 && ay < 81) ? sqrt_lut[ax][ay] : (int)sqrt((double)((dx + 16) * (dx + 16) + dy * dy));
      }
      else
         d = ((dx + dy + 16) * 181) >> 8;
      *out_vtex = (32 + dx - dy) & 63;
   }
   else
   {
      if(opt_vault == 2)
         d = (dx > dy) ? dx : dy;
      else
      {
         int ax = (dx < 0) ? -dx : dx, ay = (dy < 0) ? -dy : dy;
         d = (ax < 81 && ay < 81) ? sqrt_lut[ax][ay] : (int)sqrt((double)(dx * dx + dy * dy));
      }
      *out_vtex = (dx > dy) ? dy : dx;
   }

   if(d < 0) d = 0;
   return d;
}

static boolean IsWallBetweenQuarterCols(int tx, int ty, int dir, short ref_ceilz)
{
   int step, s;
   boolean found[2];

   if(!opt_edge_control)
      return false;

   for(s = 0; s < 2; s++)
   {
      int d = (s == 0) ? -1 : 1;
      found[s] = false;
      for(step = 1; step <= 8; step++)
      {
         int cx = tx + ((dir >= 2) ? step * d : 0);
         int cy = ty + ((dir < 2) ? step * d : 0);
         int wx = cx + ((dir == 0) ? -1 : (dir == 1) ? 1 : 0);
         int wy = cy + ((dir == 2) ? -1 : (dir == 3) ? 1 : 0);
         if(cx < 0 || cx >= mapwidth || cy < 0 || cy >= mapheight)
            break;
         if(tileheight[cx][cy].special == CELL_QUARTERCOL)
         {
            found[s] = true;
            break;
         }
         if(IsVaultSolidForCeil(cx, cy, ref_ceilz) || !IsVaultSolidForCeil(wx, wy, ref_ceilz))
            break;
      }
   }
   return (found[0] && found[1]);
}

static int VaultFilletDist(int tx, int ty, int ux_raw, int uy_raw)
{
   byte sp, f;
   int cx, cy, R, dx, dy, dist;
   if(!opt_edge_control)
      return 64;
   sp = tileheight[tx][ty].special;
   f = tilefillet[tx][ty];
   if(!f)
      return 64;
   if(sp == CELL_FILL90)
   {
      if((f & FILLET_NW) && ux_raw < 32 && uy_raw < 32)      { cx = 32; cy = 32; }
      else if((f & FILLET_NE) && ux_raw >= 32 && uy_raw < 32) { cx = 32; cy = 32; }
      else if((f & FILLET_SW) && ux_raw < 32 && uy_raw >= 32) { cx = 32; cy = 32; }
      else if((f & FILLET_SE) && ux_raw >= 32 && uy_raw >= 32){ cx = 32; cy = 32; }
      else return 64;
      R = 32;
   }
   else if(sp == CELL_FULL90)
   {
      if(f & FILLET_NW)      { cx = 64; cy = 64; }
      else if(f & FILLET_NE) { cx = 0;  cy = 64; }
      else if(f & FILLET_SW) { cx = 64; cy = 0;  }
      else if(f & FILLET_SE) { cx = 0;  cy = 0;  }
      else return 64;
      R = 64;
   }
   else
      return 64;
   dx = cx - ux_raw;
   dy = cy - uy_raw;
   {
      int ax = (dx < 0) ? -dx : dx, ay = (dy < 0) ? -dy : dy;
      dist = R - ((ax < 81 && ay < 81) ? (int)sqrt_lut[ax][ay] : (int)sqrt((double)(dx * dx + dy * dy)));
   }
   return (dist < 0) ? 0 : dist;
}

static byte vault_mask_cache[MAPSIZE][MAPSIZE];
static byte vault_flags_cache[MAPSIZE][MAPSIZE];
static short vault_wpic_cache[MAPSIZE][MAPSIZE][8];
static byte vault_dark_cache[MAPSIZE][MAPSIZE];
static int vault_cache_map = -1;
static boolean vault_cache_edge = false;
static boolean vault_cache_light = false;

static void BuildVaultTileCache(void)
{
   int tx, ty;
   for(tx = 0; tx < mapwidth; tx++)
   {
      for(ty = 0; ty < mapheight; ty++)
      {
         byte mask = 0;
         byte vflags = 0;
         boolean raw_w, raw_e, raw_n, raw_s;
         boolean arch_w, arch_e, arch_n, arch_s;
         boolean w_sol, e_sol, n_sol, s_sol;
         boolean nw_sol, ne_sol, sw_sol, se_sol;

         vault_dark_cache[tx][ty] = IsCellDark(tx, ty) ? 1 : 0;
         if(tilemap[tx][ty] != 0 || (tileheight[tx][ty].flags & TH_SKY) ||
            tileheight[tx][ty].ceilz < TILE_UNIT_HEIGHT * 2 ||
            (opt_edge_control && tileheight[tx][ty].special == CELL_QUARTERCOL))
         {
            vault_mask_cache[tx][ty] = 0;
            vault_flags_cache[tx][ty] = 0;
            continue;
         }

         if(opt_edge_control)
         {
            byte sp = tileheight[tx][ty].special;
            int dx_n, dy_n;
            if(tilefillet[tx][ty] != 0 && (sp == CELL_FILL90 || sp == CELL_FULL90))
               vflags |= 0x01;
            for(dx_n = -1; dx_n <= 1 && !(vflags & 0x02); dx_n++)
            {
               for(dy_n = -1; dy_n <= 1; dy_n++)
               {
                  int nbx = tx + dx_n, nby = ty + dy_n;
                  if((dx_n || dy_n) && nbx >= 0 && nbx < mapwidth && nby >= 0 && nby < mapheight &&
                     tileheight[nbx][nby].special == CELL_BEVEL90)
                  {
                     vflags |= 0x02;
                     break;
                  }
               }
            }
         }
         vault_flags_cache[tx][ty] = vflags;

         raw_w = IsVaultSolidForCeil(tx - 1, ty, tileheight[tx][ty].ceilz);
         raw_e = IsVaultSolidForCeil(tx + 1, ty, tileheight[tx][ty].ceilz);
         raw_n = IsVaultSolidForCeil(tx, ty - 1, tileheight[tx][ty].ceilz);
         raw_s = IsVaultSolidForCeil(tx, ty + 1, tileheight[tx][ty].ceilz);
         arch_w = IsTallArchNeighbor(tx - 1, ty, tileheight[tx][ty].ceilz);
         arch_e = IsTallArchNeighbor(tx + 1, ty, tileheight[tx][ty].ceilz);
         arch_n = IsTallArchNeighbor(tx, ty - 1, tileheight[tx][ty].ceilz);
         arch_s = IsTallArchNeighbor(tx, ty + 1, tileheight[tx][ty].ceilz);
         w_sol = raw_w && !IsWallBetweenQuarterCols(tx, ty, 0, tileheight[tx][ty].ceilz);
         e_sol = raw_e && !IsWallBetweenQuarterCols(tx, ty, 1, tileheight[tx][ty].ceilz);
         n_sol = raw_n && !IsWallBetweenQuarterCols(tx, ty, 2, tileheight[tx][ty].ceilz);
         s_sol = raw_s && !IsWallBetweenQuarterCols(tx, ty, 3, tileheight[tx][ty].ceilz);
         nw_sol = (!raw_w && !raw_n && !arch_w && !arch_n && IsVaultSolidForCeil(tx - 1, ty - 1, tileheight[tx][ty].ceilz));
         ne_sol = (!raw_e && !raw_n && !arch_e && !arch_n && IsVaultSolidForCeil(tx + 1, ty - 1, tileheight[tx][ty].ceilz));
         sw_sol = (!raw_w && !raw_s && !arch_w && !arch_s && IsVaultSolidForCeil(tx - 1, ty + 1, tileheight[tx][ty].ceilz));
         se_sol = (!raw_e && !raw_s && !arch_e && !arch_s && IsVaultSolidForCeil(tx + 1, ty + 1, tileheight[tx][ty].ceilz));

         if(w_sol)  { mask |= 0x01; vault_wpic_cache[tx][ty][0] = (tilemap[tx - 1][ty] != 0 && !(tilemap[tx - 1][ty] & 0x80)) ? vertwall[tilemap[tx - 1][ty] & 63] : PickArchTextureVert(tx - 1, ty); }
         if(e_sol)  { mask |= 0x02; vault_wpic_cache[tx][ty][1] = (tilemap[tx + 1][ty] != 0 && !(tilemap[tx + 1][ty] & 0x80)) ? vertwall[tilemap[tx + 1][ty] & 63] : PickArchTextureVert(tx + 1, ty); }
         if(n_sol)  { mask |= 0x04; vault_wpic_cache[tx][ty][2] = (tilemap[tx][ty - 1] != 0 && !(tilemap[tx][ty - 1] & 0x80)) ? horizwall[tilemap[tx][ty - 1] & 63] : PickArchTextureHoriz(tx, ty - 1); }
         if(s_sol)  { mask |= 0x08; vault_wpic_cache[tx][ty][3] = (tilemap[tx][ty + 1] != 0 && !(tilemap[tx][ty + 1] & 0x80)) ? horizwall[tilemap[tx][ty + 1] & 63] : PickArchTextureHoriz(tx, ty + 1); }
         if(nw_sol) { mask |= 0x10; vault_wpic_cache[tx][ty][4] = (tilemap[tx - 1][ty - 1] != 0 && !(tilemap[tx - 1][ty - 1] & 0x80)) ? vertwall[tilemap[tx - 1][ty - 1] & 63] : PickArchTextureVert(tx - 1, ty - 1); }
         if(ne_sol) { mask |= 0x20; vault_wpic_cache[tx][ty][5] = (tilemap[tx + 1][ty - 1] != 0 && !(tilemap[tx + 1][ty - 1] & 0x80)) ? vertwall[tilemap[tx + 1][ty - 1] & 63] : PickArchTextureVert(tx + 1, ty - 1); }
         if(sw_sol) { mask |= 0x40; vault_wpic_cache[tx][ty][6] = (tilemap[tx - 1][ty + 1] != 0 && !(tilemap[tx - 1][ty + 1] & 0x80)) ? vertwall[tilemap[tx - 1][ty + 1] & 63] : PickArchTextureVert(tx - 1, ty + 1); }
         if(se_sol) { mask |= 0x80; vault_wpic_cache[tx][ty][7] = (tilemap[tx + 1][ty + 1] != 0 && !(tilemap[tx + 1][ty + 1] & 0x80)) ? vertwall[tilemap[tx + 1][ty + 1] & 63] : PickArchTextureVert(tx + 1, ty + 1); }
         vault_mask_cache[tx][ty] = mask;
      }
   }
   vault_cache_map = gamestate.episode * 10 + mapon;
   vault_cache_edge = opt_edge_control;
   vault_cache_light = opt_room_light;
}

#define VAULT_FAST_DIAG(sol, cx_e, cy_e, wp) \
   if(sol) { \
      int cdx = (cx_e), cdy = (cy_e); \
      int adx = (cdx < 0) ? -cdx : cdx, ady = (cdy < 0) ? -cdy : cdy; \
      int dd = use_lin ? ((cdx > cdy) ? cdx : cdy) \
                       : ((adx < 81 && ady < 81) ? (int)sqrt_lut[adx][ady] : (int)sqrt((double)(cdx * cdx + cdy * cdy))); \
      if(dd < 0) dd = 0; \
      if(dd < d_min) { d_min = dd; wpic = (wp); v_tex = (cdx > cdy) ? cdy : cdx; } \
   }

static void DrawRoomVault(int tx, int ty, long x0, long y0, long x1, long y1)
{
   byte mask;
   boolean w_sol, e_sol, n_sol, s_sol;
   boolean nw_sol, ne_sol, sw_sol, se_sol;
   int steps, shift, k;
   long dx, dy, dist0, dist1, ddist, step_dist;
   long rx_fp, ry_fp, step_rx, step_ry, dist;
   boolean vault_dark, use_lin;
   byte vflags;
   int prev_z_v = cur_ceilz, prev_v_tex = 0, prev_d = 64;
   boolean have_prev_y = false;

   short *wpic_arr;
   int wpic_w, wpic_e, wpic_n, wpic_s;
   int wpic_nw, wpic_ne, wpic_sw, wpic_se;
   PROF_SCOPE(PROF_ROOM_VAULT);

   if(!opt_vault)
      return;
   if(tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return;
   if(!fast_luts_built)
      BuildFastMathLUTs();
   else if(wh_lut_hn != heightnumerator)
      BuildWhLUT();
   if(vault_cache_map != gamestate.episode * 10 + mapon ||
      vault_cache_edge != opt_edge_control ||
      vault_cache_light != opt_room_light)
      BuildVaultTileCache();

   mask = vault_mask_cache[tx][ty];
   if(!mask)
      return;
   if(col_ytop > col_ybot || cur_ceilz < TILE_UNIT_HEIGHT * 2)
      return;

   vflags = vault_flags_cache[tx][ty];
   w_sol  = (mask & 0x01) != 0;
   e_sol  = (mask & 0x02) != 0;
   n_sol  = (mask & 0x04) != 0;
   s_sol  = (mask & 0x08) != 0;
   nw_sol = (mask & 0x10) != 0;
   ne_sol = (mask & 0x20) != 0;
   sw_sol = (mask & 0x40) != 0;
   se_sol = (mask & 0x80) != 0;

   wpic_arr = vault_wpic_cache[tx][ty];
   wpic_w = wpic_arr[0]; wpic_e = wpic_arr[1]; wpic_n = wpic_arr[2]; wpic_s = wpic_arr[3];
   wpic_nw = wpic_arr[4]; wpic_ne = wpic_arr[5]; wpic_sw = wpic_arr[6]; wpic_se = wpic_arr[7];

   vault_dark = vault_dark_cache[tx][ty] != 0;
   if(vault_dark && !wall_shade_built)
      BuildWallShadeLUT();

   dx = x1 - x0;
   dy = y1 - y0;
   dist0 = FixedMul(x0 - viewx, viewcos) - FixedMul(y0 - viewy, viewsin);
   dist1 = FixedMul(x1 - viewx, viewcos) - FixedMul(y1 - viewy, viewsin);
   ddist = dist1 - dist0;

   if(dist0 >= 1024 && dist1 >= 1024)
   {
      unsigned long d9_0 = (unsigned long)(dist0 >> 9);
      unsigned long d9_1 = (unsigned long)(dist1 >> 9);
      int wh0_chk = (d9_0 < 4096UL) ? wh_lut[d9_0] : (int)((heightnumerator >> 1) / (long)d9_0);
      int wh1_chk = (d9_1 < 4096UL) ? wh_lut[d9_1] : (int)((heightnumerator >> 1) / (long)d9_1);
      int min_wh = (wh0_chk < wh1_chk) ? wh0_chk : wh1_chk;
      int y_max_poss = horiz_y - (int)(((long)(cur_ceilz - 32 - cur_viewz) * (long)min_wh) / 256L);
      if(y_max_poss <= col_ytop)
         return;
   }

   rx_fp = (x0 - ((long)tx << TILESHIFT)) << 6;
   ry_fp = (y0 - ((long)ty << TILESHIFT)) << 6;

   if(!vflags)
   {
      int ux0_raw = (int)(rx_fp >> 16);
      int uy0_raw = (int)(ry_fp >> 16);
      int ux1_raw = (int)((x1 - ((long)tx << TILESHIFT)) >> 10);
      int uy1_raw = (int)((y1 - ((long)ty << TILESHIFT)) >> 10);
      boolean need_w = (ux0_raw < 32 || ux1_raw < 32);
      boolean need_e = (ux0_raw > 31 || ux1_raw > 31);
      boolean need_n = (uy0_raw < 32 || uy1_raw < 32);
      boolean need_s = (uy0_raw > 31 || uy1_raw > 31);
      if(!( (w_sol && need_w) || (e_sol && need_e) || (n_sol && need_n) || (s_sol && need_s) ||
            (nw_sol && need_w && need_n) || (ne_sol && need_e && need_n) ||
            (sw_sol && need_w && need_s) || (se_sol && need_e && need_s) ))
      {
         if(dist1 >= 1024)
         {
            unsigned long d9_1 = (unsigned long)(dist1 >> 9);
            int wh1 = (d9_1 < 4096UL) ? wh_lut[d9_1] : (int)((heightnumerator >> 1) / (long)d9_1);
            int y1_scr;
            if(wh1 <= 0) wh1 = 800;
            y1_scr = horiz_y - (int)(((long)(cur_ceilz - cur_viewz) * (long)wh1) / 256L);
            if(y1_scr > col_ytop)
            {
               col_ytop = (y1_scr <= col_ybot + 1) ? y1_scr : col_ybot + 1;
               if(col_ytop > (int)col_floor_cap[pixx])
                  col_floor_cap[pixx] = (short)col_ytop;
            }
         }
         return;
      }
   }

   shift = (dist0 > 131072L) ? 3 : 4;
   steps = 1 << shift;
   step_rx = (dx << 6) >> shift;
   step_ry = (dy << 6) >> shift;
   step_dist = ddist >> shift;
   use_lin = (opt_vault == 2);
   dist = dist0;

   for(k = 0; k <= steps; k++, dist += step_dist, rx_fp += step_rx, ry_fp += step_ry)
   {
      unsigned long d9;
      int wh, ux_raw, uy_raw, ux, uy, d_min, v_tex, wpic, z_v, y_v;

      if(dist < 1024)
         continue;

      d9 = (unsigned long)(dist >> 9);
      wh = (d9 < 4096UL) ? wh_lut[d9] : (int)((heightnumerator >> 1) / (long)d9);
      if(wh <= 0) wh = 800;

      ux_raw = (int)(rx_fp >> 16);
      uy_raw = (int)(ry_fp >> 16);
      ux = ux_raw; uy = uy_raw;
      if(ux < 0) ux = 0; if(ux > 63) ux = 63;
      if(uy < 0) uy = 0; if(uy > 63) uy = 63;
      d_min = 64;
      wpic = -1;
      v_tex = ux;

      if(!vflags)
      {
         if(w_sol) { int dw = (ux_raw < 0) ? 0 : ux_raw; if(dw < d_min) { d_min = dw; wpic = wpic_w; v_tex = 63 - uy; } }
         if(e_sol) { int de = 63 - ux_raw; if(de < 0) de = 0; if(de < d_min) { d_min = de; wpic = wpic_e; v_tex = uy; } }
         if(n_sol) { int dn = (uy_raw < 0) ? 0 : uy_raw; if(dn < d_min) { d_min = dn; wpic = wpic_n; v_tex = ux; } }
         if(s_sol) { int ds = 63 - uy_raw; if(ds < 0) ds = 0; if(ds < d_min) { d_min = ds; wpic = wpic_s; v_tex = 63 - ux; } }
         if(mask & 0xF0)
         {
            VAULT_FAST_DIAG(nw_sol, ux_raw, uy_raw, wpic_nw);
            VAULT_FAST_DIAG(ne_sol, 63 - ux_raw, uy_raw, wpic_ne);
            VAULT_FAST_DIAG(sw_sol, ux_raw, 63 - uy_raw, wpic_sw);
            VAULT_FAST_DIAG(se_sol, 63 - ux_raw, 63 - uy_raw, wpic_se);
         }
      }
      else
      {
         if(w_sol)  { int dw = VaultDistToNeighbor(tx, ty, ux_raw, uy_raw, 0); if(dw < d_min) { d_min = dw; wpic = wpic_w; v_tex = 63 - uy; } }
         if(e_sol)  { int de = VaultDistToNeighbor(tx, ty, ux_raw, uy_raw, 1); if(de < d_min) { d_min = de; wpic = wpic_e; v_tex = uy; } }
         if(n_sol)  { int dn = VaultDistToNeighbor(tx, ty, ux_raw, uy_raw, 2); if(dn < d_min) { d_min = dn; wpic = wpic_n; v_tex = ux; } }
         if(s_sol)  { int ds = VaultDistToNeighbor(tx, ty, ux_raw, uy_raw, 3); if(ds < d_min) { d_min = ds; wpic = wpic_s; v_tex = 63 - ux; } }
         if(nw_sol) { int dv, dd = VaultDistToDiagCorner(tx, ty, ux_raw, uy_raw, 0, &dv); if(dd < d_min) { d_min = dd; wpic = wpic_nw; v_tex = dv; } }
         if(ne_sol) { int dv, dd = VaultDistToDiagCorner(tx, ty, ux_raw, uy_raw, 1, &dv); if(dd < d_min) { d_min = dd; wpic = wpic_ne; v_tex = dv; } }
         if(sw_sol) { int dv, dd = VaultDistToDiagCorner(tx, ty, ux_raw, uy_raw, 2, &dv); if(dd < d_min) { d_min = dd; wpic = wpic_sw; v_tex = dv; } }
         if(se_sol) { int dv, dd = VaultDistToDiagCorner(tx, ty, ux_raw, uy_raw, 3, &dv); if(dd < d_min) { d_min = dd; wpic = wpic_se; v_tex = dv; } }
         if(vflags & 0x01) { int df = VaultFilletDist(tx, ty, ux_raw, uy_raw); if(df < d_min) d_min = df; }
      }

      z_v = (d_min < 32) ? (cur_ceilz - 32 + VaultHeightOffset(d_min)) : cur_ceilz;
      y_v = horiz_y - (int)(((long)(z_v - cur_viewz) * (long)wh) / 256L);

      if(!have_prev_y)
      {
         if(z_v < cur_ceilz)
         {
            int y_ceil0 = horiz_y - (int)(((long)(cur_ceilz - cur_viewz) * (long)wh) / 256L);
            if(y_ceil0 > col_ytop)
            {
               col_ytop = (y_ceil0 <= col_ybot + 1) ? y_ceil0 : (col_ybot + 1);
               if(col_ytop > (int)col_floor_cap[pixx])
                  col_floor_cap[pixx] = (short)col_ytop;
            }
            if(y_v > col_ytop)
               DrawVaultSpan(y_v, wpic, v_tex, v_tex, cur_ceilz, z_v, vault_dark, CalcFogShadeLevel(wh));
         }
         else if(y_v > col_ytop)
         {
            col_ytop = (y_v <= col_ybot + 1) ? y_v : (col_ybot + 1);
            if(col_ytop > (int)col_floor_cap[pixx])
               col_floor_cap[pixx] = (short)col_ytop;
         }
         have_prev_y = true;
         prev_d = d_min;
         prev_z_v = z_v;
         prev_v_tex = v_tex;
         if(col_ytop > col_ybot)
            break;
         continue;
      }

      if(d_min < 32 || prev_d < 32)
      {
         DrawVaultSpan(y_v, wpic, prev_v_tex, v_tex, prev_z_v, z_v, vault_dark, CalcFogShadeLevel(wh));
         if(col_ytop > col_ybot)
            break;
      }
      else
      {
         if(y_v > col_ytop)
            col_ytop = (y_v <= col_ybot + 1) ? y_v : col_ybot + 1;
         if(col_ytop > col_ybot)
            break;
      }

      prev_d = d_min;
      prev_z_v = z_v;
      prev_v_tex = v_tex;
   }
}
#undef VAULT_FAST_DIAG

static int PickArchTextureVert(int nx, int ny)
{
   byte t;
   word atile;
   if(tileheight[nx][ny].special == CELL_DOOR_SWING && tileheight[nx][ny].archtex)
      return vertwall[tileheight[nx][ny].archtex];
   if(tileheight[nx][ny].archtex)
      return vertwall[tileheight[nx][ny].archtex];
   if(ny > 0)
   {
      t = tilemap[nx][ny - 1];
      if(t != 0 && !(t & 0x80) && t != 64)
         return vertwall[PlainWallTile(t & 63)];
   }
   if(ny < mapheight - 1)
   {
      t = tilemap[nx][ny + 1];
      if(t != 0 && !(t & 0x80) && t != 64)
         return vertwall[PlainWallTile(t & 63)];
   }
   atile = MAPSPOT(nx, ny, 0);
   if(atile >= AREATILE && atile < AREATILE + NUMAREAS)
      return vertwall[area_dom_wall[atile - AREATILE]];
   return vertwall[1];
}

static int PickArchTextureHoriz(int nx, int ny)
{
   byte t;
   word atile;
   if(tileheight[nx][ny].special == CELL_DOOR_SWING && tileheight[nx][ny].archtex)
      return horizwall[tileheight[nx][ny].archtex];
   if(tileheight[nx][ny].archtex)
      return horizwall[tileheight[nx][ny].archtex];
   if(nx > 0)
   {
      t = tilemap[nx - 1][ny];
      if(t != 0 && !(t & 0x80) && t != 64)
         return horizwall[PlainWallTile(t & 63)];
   }
   if(nx < mapwidth - 1)
   {
      t = tilemap[nx + 1][ny];
      if(t != 0 && !(t & 0x80) && t != 64)
         return horizwall[PlainWallTile(t & 63)];
   }
   atile = MAPSPOT(nx, ny, 0);
   if(atile >= AREATILE && atile < AREATILE + NUMAREAS)
      return horizwall[area_dom_wall[atile - AREATILE]];
   return horizwall[1];
}

static void DrawStairsSegment(int tx, int ty, long x0, long y0, long x1, long y1)
{
   byte sp;
   int sdir, base_off, s_start, s_end, s;
   short base_z;
   long rx0, ry0, rx1, ry1, u0, u1, du;
   long dx, dy;

   if(tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return;
   if(col_ytop > col_ybot)
      return;
   sp = tileheight[tx][ty].special;
   if(sp != CELL_STAIR1_4 && sp != CELL_STAIR5_8)
      return;

   rx0 = x0 - ((long)tx << TILESHIFT);
   ry0 = y0 - ((long)ty << TILESHIFT);
   rx1 = x1 - ((long)tx << TILESHIFT);
   ry1 = y1 - ((long)ty << TILESHIFT);
   sdir = (tileheight[tx][ty].flags >> 1) & 3;
   base_off = (sp == CELL_STAIR5_8) ? 5 : 1;
   base_z = tileheight[tx][ty].floorz;

   if(sdir == 0)      { u0 = 65536L - ry0; u1 = 65536L - ry1; }
   else if(sdir == 1) { u0 = rx0;           u1 = rx1; }
   else if(sdir == 2) { u0 = ry0;           u1 = ry1; }
   else               { u0 = 65536L - rx0; u1 = 65536L - rx1; }

   if(u0 < 0) u0 = 0; else if(u0 > 65536L) u0 = 65536L;
   if(u1 < 0) u1 = 0; else if(u1 > 65536L) u1 = 65536L;
   du = u1 - u0;
   if(du == 0)
      return;

   if(du > 0)
   {
      s_start = (int)(u0 >> 14);
      s_end = (int)((u1 - 1) >> 14);
   }
   else
   {
      s_start = (int)((u0 - 1) >> 14);
      s_end = (int)(u1 >> 14);
   }
   if(s_start < 0) s_start = 0; else if(s_start > 3) s_start = 3;
   if(s_end < 0) s_end = 0; else if(s_end > 3) s_end = 3;
   if(s_start == s_end)
      return;

   dx = x1 - x0;
   dy = y1 - y0;

   if(du > 0)
   {
      int wallpic = (sdir == 0 || sdir == 2) ? PickArchTextureHoriz(tx, ty) : PickArchTextureVert(tx, ty);
      for(s = s_start; s < s_end; s++)
      {
         long u_edge = (long)(s + 1) << 14;
         long rx_r = x0 + (long)(((double)(u_edge - u0) * (double)dx) / (double)du);
         long ry_r = y0 + (long)(((double)(u_edge - u0) * (double)dy) / (double)du);
         long old_x = xintercept, old_y = yintercept;
         int wallh, tex_col, y_bound;
         short z_low = base_z + (short)((s + base_off) * 8);
         short z_high = z_low + 8;
         byte *tex;

         xintercept = rx_r;
         yintercept = ry_r;
         wallh = CalcHeight();
         xintercept = old_x;
         yintercept = old_y;
         if(wallh <= 0) wallh = 800;

         if(sdir == 0)      tex_col = (int)((rx_r >> 10) & 63);
         else if(sdir == 1) tex_col = (int)((ry_r >> 10) & 63);
         else if(sdir == 2) tex_col = 63 - (int)((rx_r >> 10) & 63);
         else               tex_col = 63 - (int)((ry_r >> 10) & 63);
         tex = Pages + (wallpic << 12) + (tex_col << 6);

         col_dark_room = IsCellDark(tx, ty);
         col_shade_level = 1;
         col_skip_ceil_span = true;
         col_dbg_face = DBG_STAIR;
         DrawWallSlice(pixx, z_low, z_high, wallh, tex, col_ytop, col_ybot);
         col_dbg_face = -1;
         col_skip_ceil_span = false;
         col_shade_level = -1;
         col_dark_room = false;

         y_bound = horiz_y - (int)(((long)(z_high - cur_viewz) * (long)wallh) / 256L);
         if(y_bound - 1 < col_ybot)
         {
            col_ybot = y_bound - 1;
            if(col_ybot + 1 < (int)col_ceil_cap[pixx])
               col_ceil_cap[pixx] = (short)(col_ybot + 1);
         }
         if(opt_floors && y_bound - 1 < col_uncov_bot)
            col_uncov_bot = y_bound - 1;
         cur_floorz = z_high;
         PushColPortalClip(pixx, wallh, col_ytop, col_ybot + 1);
         if(col_ytop > col_ybot)
            break;
      }
   }
   else
   {
      for(s = s_start; s > s_end; s--)
      {
         long u_edge = (long)s << 14;
         long rx_d = x0 + (long)(((double)(u_edge - u0) * (double)dx) / (double)du);
         long ry_d = y0 + (long)(((double)(u_edge - u0) * (double)dy) / (double)du);
         long old_x = xintercept, old_y = yintercept;
         int wallh, y_lip;
         short zs = base_z + (short)((s + base_off) * 8);
         short z_next = zs - 8;

         xintercept = rx_d;
         yintercept = ry_d;
         wallh = CalcHeight();
         xintercept = old_x;
         yintercept = old_y;
         if(wallh <= 0) wallh = 800;

         y_lip = horiz_y - (int)(((long)(zs - cur_viewz) * (long)wallh) / 256L);
         if(opt_floors && y_lip <= col_uncov_bot)
         {
            int bot_beg = (y_lip > span_half_h) ? y_lip : span_half_h;
            if(bot_beg <= col_uncov_bot)
               PushUncovFloorSpan(pixx, bot_beg, col_uncov_bot, zs);
            if(y_lip - 1 < col_uncov_bot)
               col_uncov_bot = y_lip - 1;
         }
         if(y_lip - 1 < col_ybot)
         {
            col_ybot = y_lip - 1;
            if(col_ybot + 1 < (int)col_ceil_cap[pixx])
               col_ceil_cap[pixx] = (short)(col_ybot + 1);
         }
         cur_floorz = z_next;
         PushColPortalClip(pixx, wallh, col_ytop, col_ybot + 1);
         if(col_ytop > col_ybot)
            break;
      }
   }
}

static void DrawSlopeSegment(int tx, int ty, long x0, long y0, long x1, long y1)
{
   byte sp;
   int sdir, steps, k, area;
   short base_z, z_off, z_span;
   long dx, dy, dist0, dist1, ddist, step_x, step_y, step_dist, cur_x, cur_y, cur_dist;
   byte *ftex;
   boolean slope_dark;
   int prev_y_s;
   long prev_wx, prev_wy;

   if(tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return;
   if(col_ytop > col_ybot)
      return;
   sp = tileheight[tx][ty].special;
   if(sp != CELL_SLOPE)
      return;

   sdir = (tileheight[tx][ty].flags >> 1) & 3;
   z_off = (tileheight[tx][ty].flags & TH_SLOPE_UPPER) ? 32 : 0;
   z_span = (tileheight[tx][ty].flags & TH_SLOPE_FULL) ? 64 : 32;
   base_z = tileheight[tx][ty].floorz + z_off;
   slope_dark = IsCellDark(tx, ty);

   {
      word atile = MAPSPOT(tx, ty, 0);
      int ft;
      area = (atile >= AREATILE && atile < AREATILE + NUMAREAS) ? (atile - AREATILE) : 0;
      ft = area_floor_tex[area];
      ftex = Pages + (ft << 12);
   }

   dx = x1 - x0;
   dy = y1 - y0;
   if(dx == 0 && dy == 0)
      return;

   dist0 = FixedMul(x0 - viewx, viewcos) - FixedMul(y0 - viewy, viewsin);
   dist1 = FixedMul(x1 - viewx, viewcos) - FixedMul(y1 - viewy, viewsin);
   ddist = dist1 - dist0;
   steps = (dist0 < 131072L) ? 24 : 12;
   step_x = dx / steps;
   step_y = dy / steps;
   step_dist = ddist / steps;

   if(!fast_luts_built)
      BuildFastMathLUTs();
   else if(wh_lut_hn != heightnumerator)
      BuildWhLUT();
   if(opt_notex == 1 && !dbg_cols_built)
      BuildDbgCols();
   else if(opt_notex == 2 && !tex_avg_built)
      BuildTexAvgColors();

   cur_x = x0;
   cur_y = y0;
   cur_dist = dist0;
   prev_y_s = viewheight + 100;
   prev_wx = x0;
   prev_wy = y0;

   for(k = 0; k <= steps; k++, cur_x += step_x, cur_y += step_y, cur_dist += step_dist)
   {
      long sx = (k == steps) ? x1 : cur_x;
      long sy = (k == steps) ? y1 : cur_y;
      long sdist = (k == steps) ? dist1 : cur_dist;
      long rx = sx - ((long)tx << TILESHIFT);
      long ry = sy - ((long)ty << TILESHIFT);
      long frac;
      short z_s;
      int wh, y_s;

      if(rx < 0) rx = 0; else if(rx > 65536L) rx = 65536L;
      if(ry < 0) ry = 0; else if(ry > 65536L) ry = 65536L;
      if(sdir == 0)      frac = 65536L - ry;
      else if(sdir == 1) frac = rx;
      else if(sdir == 2) frac = ry;
      else               frac = 65536L - rx;
      z_s = base_z + (short)((frac * (long)z_span) >> 16);

      if(sdist < 1024L)
      {
         prev_y_s = horiz_y - (int)(((long)(z_s - cur_viewz) * 800L) / 256L);
         prev_wx = sx;
         prev_wy = sy;
         if(k == steps)
            cur_floorz = z_s;
         continue;
      }

      {
         unsigned long d9 = (unsigned long)(sdist >> 9);
         wh = (d9 < 4096UL) ? wh_lut[d9] : (int)((heightnumerator >> 1) / (long)d9);
         if(wh <= 0) wh = 800;
      }
      y_s = horiz_y - (int)(((long)(z_s - cur_viewz) * (long)wh) / 256L);

      if(k == 0)
      {
         if(opt_floors && y_s <= col_uncov_bot)
         {
            int bot_beg = (y_s > span_half_h) ? y_s : span_half_h;
            if(bot_beg <= col_uncov_bot)
               PushUncovFloorSpan(pixx, bot_beg, col_uncov_bot, cur_floorz);
            if(y_s - 1 < col_uncov_bot)
               col_uncov_bot = y_s - 1;
         }
         if(y_s - 1 < col_ybot)
         {
            col_ybot = y_s - 1;
            if(col_ybot + 1 < (int)col_ceil_cap[pixx])
               col_ceil_cap[pixx] = (short)(col_ybot + 1);
         }
         prev_y_s = y_s;
         prev_wx = sx;
         prev_wy = sy;
         if(col_ytop > col_ybot)
            break;
         continue;
      }

      if(y_s <= col_ybot)
      {
         int y_top = (y_s < col_ytop) ? col_ytop : y_s;
         int y_bot = col_ybot;
         int fog_s = CalcFogShadeLevel(wh);
         byte *slut = NULL;
         if(fog_s >= 0)
         {
            if(!wall_shade_built)
               BuildWallShadeLUT();
            slut = slope_dark ? dark_wall_shade_lut[fog_s] : wall_shade_lut[fog_s];
         }
         if(y_top <= y_bot)
         {
            byte *vmem = vbuf + y_bot * 80 + (pixx >> 2);
            if(opt_notex == 1)
            {
               byte pcol = dbg_col[DBG_SLOPE];
               int yy;
               if(slut) pcol = slut[pcol];
               else if(slope_dark) pcol = half_bright_lut[pcol];
               for(yy = y_bot; yy >= y_top; yy--, vmem -= 80)
                  *vmem = pcol;
            }
            else if(opt_notex == 2)
            {
               int ft = area_floor_tex[area];
               byte pcol = (ft >= 0 && ft < 512) ? tex_avg_color[ft] : 0;
               int yy;
               if(slut) pcol = slut[pcol];
               else if(slope_dark) pcol = half_bright_lut[pcol];
               for(yy = y_bot; yy >= y_top; yy--, vmem -= 80)
                  *vmem = pcol;
            }
            else
            {
               int span = prev_y_s - y_s;
               long wx_step = 0, wy_step = 0;
               long wx_fp = prev_wx, wy_fp = prev_wy;
               int yy;
               if(span > 0)
               {
                  wx_step = (sx - prev_wx) / span;
                  wy_step = (sy - prev_wy) / span;
                  if(prev_y_s > y_bot)
                  {
                     long skip = (long)(prev_y_s - y_bot);
                     wx_fp += wx_step * skip;
                     wy_fp += wy_step * skip;
                  }
               }
               for(yy = y_bot; yy >= y_top; yy--, vmem -= 80, wx_fp += wx_step, wy_fp += wy_step)
               {
                  byte col = ftex[((wx_fp >> 4) & 0xfc0) + ((wy_fp >> 10) & 63)];
                  if(slut) col = slut[col];
                  else if(slope_dark) col = half_bright_lut[col];
                  *vmem = col;
               }
            }
            col_ybot = y_top - 1;
            if(col_ybot < col_uncov_bot)
               col_uncov_bot = col_ybot;
            if(col_ybot + 1 < (int)col_ceil_cap[pixx])
               col_ceil_cap[pixx] = (short)(col_ybot + 1);
         }
      }

      prev_y_s = y_s;
      prev_wx = sx;
      prev_wy = sy;
      cur_floorz = z_s;
      PushColPortalClip(pixx, wh, col_ytop, col_ybot + 1);
      if(col_ytop > col_ybot)
         break;
   }
}

static boolean IsArchSideSolid(int nx, int ny, short ref_ceilz)
{
   byte t;
   if(nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
      return false;
   t = tilemap[nx][ny];
   if(t != 0 && !(t & 0x80) && t != 64)
      return true;
   if((t & 0x80) && tileheight[nx][ny].ceilz < ref_ceilz)
      return true;
   return (tileheight[nx][ny].floorz >= ref_ceilz);
}

static boolean IsArchCutoutOnAxis(int tx, int ty, boolean is_vert)
{
   short cz;
   if(tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return false;
   if(!(tileheight[tx][ty].flags & TH_ARCH_CUTOUT))
      return false;
   if(tilemap[tx][ty] & 0x80)
      return (doorobjlist[tilemap[tx][ty] & 0x7f].vertical == is_vert);
   if(tileheight[tx][ty].special == CELL_FULL90)
      return true;
   cz = tileheight[tx][ty].ceilz;
   if(is_vert)
      return IsArchSideSolid(tx, ty - 1, cz) && IsArchSideSolid(tx, ty + 1, cz);
   return IsArchSideSolid(tx - 1, ty, cz) && IsArchSideSolid(tx + 1, ty, cz);
}

static boolean ComputeRadialFilletAt(long cx, long cy, double R, long hitx, long hity, long *outx, long *outy);
static int CalcHeightAtPoint(long ox, long oy);

static void ElbowRadialTex(long sx, long sy, long cx, long cy, int *out_r, int *out_v, boolean *out_use_x)
{
   long dx_w = sx - cx;
   long dy_w = sy - cy;
   long sum;
   int dx64, dy64, r;

   if(dx_w < 0) dx_w = -dx_w;
   if(dy_w < 0) dy_w = -dy_w;
   dx64 = (int)((dx_w + 512L) >> 10);
   dy64 = (int)((dy_w + 512L) >> 10);
   if(dx64 > 80) dx64 = 80;
   if(dy64 > 80) dy64 = 80;
   r = sqrt_lut[dx64][dy64];
   if(r > 63) r = 63;
   sum = dx_w + dy_w;
   *out_r = r;
   *out_v = (sum > 0) ? (int)((dy_w * 63L) / sum) : 0;
   *out_use_x = (dx_w >= dy_w);
}

static void DrawElbowVault(int tx, int ty, long x0, long y0, long x1, long y1)
{
   byte f = tilefillet[tx][ty];
   long cx = (long)tx << TILESHIFT;
   long cy = (long)ty << TILESHIFT;
   int wx, wy, wpic_x, wpic_y;
   long fx, fy, dx, dy, dist0, dist1, ddist, step_wx, step_wy, step_dist, cur_wx, cur_wy, dist;
   int shift, steps, k;
   int prev_r, prev_v_tex, prev_z_tex, prev_y_v;
   boolean prev_use_x;
   boolean hit_curved = false;
   boolean vault_dark = IsCellDark(tx, ty);

   if(!fast_luts_built)
      BuildFastMathLUTs();
   else if(wh_lut_hn != heightnumerator)
      BuildWhLUT();
   if(vault_dark && !wall_shade_built)
      BuildWallShadeLUT();

   if(f & FILLET_NW)      { cx += TILEGLOBAL; cy += TILEGLOBAL; }
   else if(f & FILLET_NE) { cy += TILEGLOBAL; }
   else if(f & FILLET_SW) { cx += TILEGLOBAL; }

   if(opt_edge_control && ComputeRadialFilletAt(cx, cy, 65536.0, x1, y1, &fx, &fy))
   {
      x1 = fx;
      y1 = fy;
      hit_curved = true;
   }

   wx = (f & (FILLET_NW | FILLET_SW)) ? (tx - 1) : (tx + 1);
   wy = (f & (FILLET_NW | FILLET_NE)) ? (ty - 1) : (ty + 1);
   wpic_x = (wx >= 0 && wx < mapwidth && tilemap[wx][ty] != 0 && !(tilemap[wx][ty] & 0x80))
            ? vertwall[PlainWallTile(tilemap[wx][ty] & 63)] : PickArchTextureVert(wx, ty);
   wpic_y = (wy >= 0 && wy < mapheight && tilemap[tx][wy] != 0 && !(tilemap[tx][wy] & 0x80))
            ? horizwall[PlainWallTile(tilemap[tx][wy] & 63)] : PickArchTextureHoriz(tx, wy);

   dx = x1 - x0;
   dy = y1 - y0;
   dist0 = FixedMul(x0 - viewx, viewcos) - FixedMul(y0 - viewy, viewsin);
   dist1 = FixedMul(x1 - viewx, viewcos) - FixedMul(y1 - viewy, viewsin);
   ddist = dist1 - dist0;
   if(ddist <= 0)
      return;

   shift = (dist0 > 131072L) ? 3 : 4;
   steps = 1 << shift;
   step_wx = dx / steps;
   step_wy = dy / steps;
   step_dist = ddist >> shift;
   cur_wx = x0;
   cur_wy = y0;
   dist = dist0 + step_dist;

   ElbowRadialTex(x0, y0, cx, cy, &prev_r, &prev_v_tex, &prev_use_x);
   prev_z_tex = TILE_UNIT_HEIGHT + arch_offset[prev_r];
   prev_y_v = -20000;
   if(dist0 >= 1024L)
   {
      unsigned long d9 = (unsigned long)(dist0 >> 9);
      int wh0 = (d9 < 4096UL) ? wh_lut[d9] : (int)((heightnumerator >> 1) / (long)d9);
      if(wh0 <= 0) wh0 = 800;
      prev_y_v = horiz_y - (int)(((long)(cur_ceilz + arch_offset[prev_r] - cur_viewz) * (long)wh0) / 256L);
   }

   for(k = 1; k <= steps; k++, dist += step_dist)
   {
      unsigned long d9;
      int wh, r, v_tex, z_v, z_tex, y_v, y_end, wpic;
      boolean use_x;
      long sx, sy, sdist;
      byte *vmem;

      cur_wx += step_wx;
      cur_wy += step_wy;
      sx = (k == steps) ? x1 : cur_wx;
      sy = (k == steps) ? y1 : cur_wy;
      sdist = (k == steps) ? dist1 : dist;

      ElbowRadialTex(sx, sy, cx, cy, &r, &v_tex, &use_x);
      if(k == steps && hit_curved)
         r = 63;
      z_tex = TILE_UNIT_HEIGHT + arch_offset[r];
      z_v = cur_ceilz + arch_offset[r];

      if(sdist < 1024L)
      {
         prev_r = r;
         prev_v_tex = v_tex;
         prev_z_tex = z_tex;
         continue;
      }

      if(k == steps && hit_curved)
         wh = CalcHeightAtPoint(x1, y1);
      else
      {
         d9 = (unsigned long)(sdist >> 9);
         wh = (d9 < 4096UL) ? wh_lut[d9] : (int)((heightnumerator >> 1) / (long)d9);
         if(wh <= 0) wh = 800;
      }
      y_v = horiz_y - (int)(((long)(z_v - cur_viewz) * (long)wh) / 256L);

      if(y_v > col_ytop)
      {
         int span = y_v - col_ytop;
         int p_zt = prev_z_tex;
         int p_vt = prev_v_tex;
         long inv_s, z_step, v_step, z_fp, v_fp;
         int fog_s = CalcFogShadeLevel(wh);
         byte *slut = NULL;
         if(prev_y_v < col_ytop && prev_y_v > -10000)
         {
            int full_s = y_v - prev_y_v;
            if(full_s > span && full_s > 0)
            {
               long adj = (long)(col_ytop - prev_y_v);
               p_zt += (int)(((long)(z_tex - prev_z_tex) * adj) / (long)full_s);
               p_vt += (int)(((long)(v_tex - prev_v_tex) * adj) / (long)full_s);
            }
         }
         inv_s = (span < 512) ? inv_span_lut[span] : (65536L / (long)span);
         z_step = (long)(z_tex - p_zt) * inv_s;
         v_step = (long)(v_tex - p_vt) * inv_s;
         z_fp = ((long)p_zt << 16) + 0x8000L;
         v_fp = ((long)p_vt << 16) + 0x8000L;
         if(fog_s >= 0)
         {
            if(!wall_shade_built)
               BuildWallShadeLUT();
            slut = vault_dark ? dark_wall_shade_lut[fog_s] : wall_shade_lut[fog_s];
         }
         wpic = use_x ? wpic_x : wpic_y;
         y_end = (y_v - 1 < col_ybot) ? (y_v - 1) : col_ybot;
         vmem = vbuf + col_ytop * 80 + (pixx >> 2);
         col_skip_floor_span = true;
         if(opt_notex)
         {
            int cnt = y_end - col_ytop + 1;
            if(cnt > 0)
            {
               byte pcol;
               if(opt_notex == 1)
               {
                  if(!dbg_cols_built) BuildDbgCols();
                  pcol = dbg_col[DBG_ARCH_VAULT];
               }
               else
               {
                  if(!tex_avg_built) BuildTexAvgColors();
                  pcol = (wpic >= 0 && wpic < 512) ? tex_avg_color[wpic] : 0;
               }
               if(slut) pcol = slut[pcol];
               else if(vault_dark) pcol = half_bright_lut[pcol];
               MarkColDrawnSpan(pixx, col_ytop, y_end);
               FillColSpanDown(vmem, cnt, pcol);
               col_ytop += cnt;
            }
         }
         else
         {
            byte *tex_base = Pages + (wpic << 12);
#ifdef USE_ASM
            int cnt = y_end - col_ytop + 1;
            if(cnt > 0)
            {
               int mode = (r >= 32) ? 1 : 2;
               MarkColDrawnSpan(pixx, col_ytop, y_end);
               AsmDrawVaultSpan(vmem, cnt, z_fp, z_step, v_fp, v_step, tex_base,
                                slut ? slut : (vault_dark ? half_bright_lut : ident_lut), mode);
               col_ytop += cnt;
            }
#else
            if(col_ytop <= y_end)
               MarkColDrawnSpan(pixx, col_ytop, y_end);
            while(col_ytop <= y_end)
            {
               int z_interp = (int)(z_fp >> 16);
               int v_interp = (int)(v_fp >> 16);
               int v_col = (r < 32) ? (63 - (v_interp & 63)) : (v_interp & 63);
               byte pcol = (tex_base + (v_col << 6))[WallTexRow(z_interp, TILE_UNIT_HEIGHT * 2)];
               if(slut)
                  pcol = slut[pcol];
               else if(vault_dark)
                  pcol = half_bright_lut[pcol];
               *vmem = pcol;
               vmem += 80;
               col_ytop++;
               z_fp += z_step;
               v_fp += v_step;
            }
#endif
         }
         col_skip_floor_span = false;
         if(col_ytop > col_ybot)
            break;
      }

      prev_r = r;
      prev_v_tex = v_tex;
      prev_z_tex = z_tex;
      prev_y_v = y_v;
   }
}

static void DrawArchVault(int tx, int ty, long x0, long y0, long x1, long y1)
{
   boolean ns_corridor, ew_corridor, slope_ceil;
   short exit_ceilz;
   int wallpic_a, wallpic_b;
   int steps = 24;
   int k;
   long dx, dy;
   PROF_SCOPE(PROF_ARCH_VAULT);

   if(tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return;
   slope_ceil = opt_high_ceil && ((tileheight[tx][ty].flags & TH_SLOPE_CEIL) != 0);
   exit_ceilz = slope_ceil ? GetPointTileCeilZ(tx, ty, x1, y1) : cur_ceilz;
   if(tileheight[tx][ty].special == CELL_STAIR1_4 || tileheight[tx][ty].special == CELL_STAIR5_8)
   {
      if(opt_high_ceil && !(tileheight[tx][ty].flags & (TH_ARCH_CUTOUT | TH_SKY)) &&
         tileheight[tx][ty].ceilz >= TILE_UNIT_HEIGHT * 2)
         DrawRoomVault(tx, ty, x0, y0, x1, y1);
      DrawStairsSegment(tx, ty, x0, y0, x1, y1);
      return;
   }
   if(tileheight[tx][ty].special == CELL_SLOPE)
   {
      DrawSlopeSegment(tx, ty, x0, y0, x1, y1);
      if(!opt_arc || !opt_high_ceil)
      {
         cur_ceilz = exit_ceilz;
         return;
      }
      if(!(tileheight[tx][ty].flags & TH_ARCH_CUTOUT))
      {
         if(!(tileheight[tx][ty].flags & TH_SKY) && tileheight[tx][ty].ceilz >= TILE_UNIT_HEIGHT * 2)
            DrawRoomVault(tx, ty, x0, y0, x1, y1);
         cur_ceilz = exit_ceilz;
         return;
      }
      if(col_ytop > col_ybot)
      {
         cur_ceilz = exit_ceilz;
         return;
      }
   }
   if(tileheight[tx][ty].special == CELL_FULL90 && (tileheight[tx][ty].flags & TH_ARCH_CUTOUT) && tilefillet[tx][ty])
   {
      if(opt_arc && opt_high_ceil && col_ytop <= col_ybot)
         DrawElbowVault(tx, ty, x0, y0, x1, y1);
      cur_ceilz = exit_ceilz;
      return;
   }
   if(!opt_arc || !opt_high_ceil)
   {
      cur_ceilz = exit_ceilz;
      return;
   }
   if(!(tileheight[tx][ty].flags & TH_ARCH_CUTOUT))
   {
      if(!(tileheight[tx][ty].flags & TH_SKY) && tileheight[tx][ty].ceilz >= TILE_UNIT_HEIGHT * 2)
         DrawRoomVault(tx, ty, x0, y0, x1, y1);
      cur_ceilz = exit_ceilz;
      return;
   }
   if(col_ytop > col_ybot)
   {
      cur_ceilz = exit_ceilz;
      return;
   }

   ns_corridor = IsArchSideSolid(tx - 1, ty, cur_ceilz) && IsArchSideSolid(tx + 1, ty, cur_ceilz);
   ew_corridor = IsArchSideSolid(tx, ty - 1, cur_ceilz) && IsArchSideSolid(tx, ty + 1, cur_ceilz);

   if(!ns_corridor && !ew_corridor)
   {
      cur_ceilz = exit_ceilz;
      return;
   }

   if(ns_corridor)
   {
      wallpic_a = (tilemap[tx - 1][ty] != 0 && !(tilemap[tx - 1][ty] & 0x80)) ? vertwall[PlainWallTile(tilemap[tx - 1][ty] & 63)] : PickArchTextureVert(tx - 1, ty);
      wallpic_b = (tilemap[tx + 1][ty] != 0 && !(tilemap[tx + 1][ty] & 0x80)) ? vertwall[PlainWallTile(tilemap[tx + 1][ty] & 63)] : PickArchTextureVert(tx + 1, ty);
   }
   else
   {
      wallpic_a = (tilemap[tx][ty - 1] != 0 && !(tilemap[tx][ty - 1] & 0x80)) ? horizwall[PlainWallTile(tilemap[tx][ty - 1] & 63)] : PickArchTextureHoriz(tx, ty - 1);
      wallpic_b = (tilemap[tx][ty + 1] != 0 && !(tilemap[tx][ty + 1] & 0x80)) ? horizwall[PlainWallTile(tilemap[tx][ty + 1] & 63)] : PickArchTextureHoriz(tx, ty + 1);
   }
   if(tileheight[tx][ty].special == CELL_DOOR_SWING)
   {
      if(tileheight[tx][ty].archtex)
         wallpic_a = wallpic_b = ns_corridor ? vertwall[tileheight[tx][ty].archtex] : horizwall[tileheight[tx][ty].archtex];
      else
      {
         word atile = MAPSPOT(tx, ty, 0);
         if(atile >= AREATILE && atile < AREATILE + NUMAREAS)
            wallpic_a = wallpic_b = area_floor_tex[atile - AREATILE];
      }
   }
   else if(tilemap[tx][ty] & 0x80)
   {
      wallpic_a = wallpic_b = ns_corridor ? (DOORWALL + 3) : (DOORWALL + 2);
   }

   dx = x1 - x0;
   dy = y1 - y0;

   {
      boolean vault_dark = IsCellDark(tx, ty);
      long dist0 = FixedMul(x0 - viewx, viewcos) - FixedMul(y0 - viewy, viewsin);
      long dist1 = FixedMul(x1 - viewx, viewcos) - FixedMul(y1 - viewy, viewsin);
      long ddist = dist1 - dist0;
      int shift = ((dist0 > 131072L) && !(slope_ceil && (tileheight[tx][ty].flags & TH_SLOPE_FULL))) ? 3 : 4;
      long cur_wx = x0;
      long cur_wy = y0;
      long step_wx, step_wy;
      long rx0 = (x0 - ((long)tx << TILESHIFT)) << 6;
      long ry0 = (y0 - ((long)ty << TILESHIFT)) << 6;
      long u_fp = ns_corridor ? rx0 : ry0;
      long v_fp = ns_corridor ? ry0 : rx0;
      long step_u = ((ns_corridor ? dx : dy) << 6) >> shift;
      long step_v = ((ns_corridor ? dy : dx) << 6) >> shift;
      long step_dist = ddist >> shift;
      long dist = dist0 + step_dist;
      int prev_z_v, prev_z_tex, prev_v_tex, prev_u;
      steps = 1 << shift;
      step_wx = dx / steps;
      step_wy = dy / steps;
      if(vault_dark && !wall_shade_built)
         BuildWallShadeLUT();
      prev_u = (int)(u_fp >> 16);
      if(prev_u < 0) prev_u = 0; else if(prev_u > 63) prev_u = 63;
      prev_v_tex = (int)(v_fp >> 16);
      if(prev_v_tex < 0) prev_v_tex = 0; else if(prev_v_tex > 63) prev_v_tex = 63;
      prev_z_v = (slope_ceil ? GetPointTileCeilZ(tx, ty, x0, y0) : cur_ceilz) + arch_offset[prev_u];
      prev_z_tex = slope_ceil ? (TILE_UNIT_HEIGHT + arch_offset[prev_u]) : prev_z_v;

      if(!fast_luts_built)
         BuildFastMathLUTs();
      else if(wh_lut_hn != heightnumerator)
         BuildWhLUT();
      for(k = 1; k <= steps; k++, dist += step_dist)
      {
         unsigned long d9;
         int wh, u, v_tex, z_v, z_tex, y_v, y_end, wpic;
         long sx, sy;
         byte *vmem;

         u_fp += step_u;
         v_fp += step_v;
         cur_wx += step_wx;
         cur_wy += step_wy;
         sx = (k == steps) ? x1 : cur_wx;
         sy = (k == steps) ? y1 : cur_wy;
         if(dist < 1024)
         {
            if(slope_ceil)
            {
               u = (int)(u_fp >> 16);
               if(u < 0) u = 0; else if(u > 63) u = 63;
               v_tex = (int)(v_fp >> 16);
               if(v_tex < 0) v_tex = 0; else if(v_tex > 63) v_tex = 63;
               prev_v_tex = v_tex;
               prev_z_v = GetPointTileCeilZ(tx, ty, sx, sy) + arch_offset[u];
               prev_z_tex = TILE_UNIT_HEIGHT + arch_offset[u];
            }
            continue;
         }

         d9 = (unsigned long)(dist >> 9);
         wh = (d9 < 4096UL) ? wh_lut[d9] : (int)((heightnumerator >> 1) / (long)d9);
         if(wh <= 0) wh = 800;

         u = (int)(u_fp >> 16);
         if(u < 0) u = 0; else if(u > 63) u = 63;
         v_tex = (int)(v_fp >> 16);
         if(v_tex < 0) v_tex = 0; else if(v_tex > 63) v_tex = 63;

         z_v = (slope_ceil ? GetPointTileCeilZ(tx, ty, sx, sy) : cur_ceilz) + arch_offset[u];
         z_tex = slope_ceil ? (TILE_UNIT_HEIGHT + arch_offset[u]) : z_v;
         y_v = horiz_y - (int)(((long)(z_v - cur_viewz) * (long)wh) / 256L);

         if(y_v > col_ytop)
         {
            int span = y_v - col_ytop;
            long inv_s = (span < 512) ? inv_span_lut[span] : (65536L / (long)span);
            long z_step = (long)(z_tex - prev_z_tex) * inv_s;
            long v_step = (long)(v_tex - prev_v_tex) * inv_s;
            long z_fp = ((long)prev_z_tex << 16) + 0x8000L;
            long v_fp = ((long)prev_v_tex << 16) + 0x8000L;
            int fog_s = CalcFogShadeLevel(wh);
            byte *slut = NULL;
            if(fog_s >= 0)
            {
               if(!wall_shade_built)
                  BuildWallShadeLUT();
               slut = vault_dark ? dark_wall_shade_lut[fog_s] : wall_shade_lut[fog_s];
            }
            wpic = (u < 32) ? wallpic_a : wallpic_b;
            y_end = (y_v - 1 < col_ybot) ? (y_v - 1) : col_ybot;
            vmem = vbuf + col_ytop * 80 + (pixx >> 2);
            col_skip_floor_span = true;
            if(opt_notex)
            {
               int cnt = y_end - col_ytop + 1;
               if(cnt > 0)
               {
                  byte pcol;
                  if(opt_notex == 1)
                  {
                     if(!dbg_cols_built) BuildDbgCols();
                     pcol = dbg_col[DBG_ARCH_VAULT];
                  }
                  else
                  {
                     if(!tex_avg_built) BuildTexAvgColors();
                     pcol = (wpic >= 0 && wpic < 512) ? tex_avg_color[wpic] : 0;
                  }
                  if(slut) pcol = slut[pcol];
                  else if(vault_dark) pcol = half_bright_lut[pcol];
                  MarkColDrawnSpan(pixx, col_ytop, y_end);
                  FillColSpanDown(vmem, cnt, pcol);
                  col_ytop += cnt;
               }
            }
            else
            {
               byte *tex_base = Pages + (wpic << 12);
#ifdef USE_ASM
               int cnt = y_end - col_ytop + 1;
               if(cnt > 0)
               {
                  int mode = ((ns_corridor && u < 32) || (!ns_corridor && u >= 32)) ? 2 : 1;
                  MarkColDrawnSpan(pixx, col_ytop, y_end);
                  AsmDrawVaultSpan(vmem, cnt, z_fp, z_step, v_fp, v_step, tex_base,
                                   slut ? slut : (vault_dark ? half_bright_lut : ident_lut), mode);
                  col_ytop += cnt;
               }
#else
               if(col_ytop <= y_end)
                  MarkColDrawnSpan(pixx, col_ytop, y_end);
               while(col_ytop <= y_end)
               {
                  int z_interp = (int)(z_fp >> 16);
                  int v_interp = (int)(v_fp >> 16);
                  int v_col = ((ns_corridor && u < 32) || (!ns_corridor && u >= 32))
                              ? (63 - (v_interp & 63)) : (v_interp & 63);
                  byte pcol = (tex_base + (v_col << 6))[WallTexRow(z_interp, TILE_UNIT_HEIGHT * 2)];
                  if(slut)
                     pcol = slut[pcol];
                  else if(vault_dark)
                     pcol = half_bright_lut[pcol];
                  *vmem = pcol;
                  vmem += 80;
                  col_ytop++;
                  z_fp += z_step;
                  v_fp += v_step;
               }
#endif
            }
            col_skip_floor_span = false;
            if(col_ytop > col_ybot)
               break;
         }

         prev_z_v = z_v;
         prev_z_tex = z_tex;
         prev_v_tex = v_tex;
      }
   }
   cur_ceilz = exit_ceilz;
}

static boolean Bevel90RayTest(int wx, int wy, byte corner, long hitx, long hity, long *outx, long *outy);

static boolean ComputeRadialFilletAt(long cx, long cy, double R, long hitx, long hity, long *outx, long *outy)
{
   double dx = (double)(hitx - cx);
   double dy = (double)(hity - cy);
   double dist = sqrt(dx * dx + dy * dy);
   if(dist > R)
   {
      double vx = (double)(hitx - viewx);
      double vy = (double)(hity - viewy);
      double px = (double)(viewx - cx);
      double py = (double)(viewy - cy);
      double a = vx * vx + vy * vy;
      double b = px * vx + py * vy;
      double c = px * px + py * py - R * R;
      double disc = b * b - a * c;
      if(a > 0.0 && disc >= 0.0)
      {
         double u = (-b + sqrt(disc)) / a;
         if(u > 0.0 && u < 1.0)
         {
            *outx = viewx + (long)(u * vx);
            *outy = viewy + (long)(u * vy);
            return true;
         }
      }
      {
         double s = R / dist;
         *outx = cx + (long)(dx * s);
         *outy = cy + (long)(dy * s);
         return true;
      }
   }
   *outx = hitx;
   *outy = hity;
   return false;
}

static boolean Bevel90ExitTest(int wx, int wy, byte corner, long hitx, long hity, long *outx, long *outy)
{
   double x0 = (double)((long)wx << TILESHIFT);
   double y0 = (double)((long)wy << TILESHIFT);
   double q = 16384.0;
   double full = 65536.0;
   double rx = (double)hitx - x0;
   double ry = (double)hity - y0;
   double vx = (double)(hitx - viewx);
   double vy = (double)(hity - viewy);
   double ax, ay, rhs, denom, u, nx, ny;
   double xmin, xmax, ymin, ymax;

   if(corner == FILLET_NW)      { ax = 1.0;  ay = 1.0;  rhs = q;              xmin = 0.0;      xmax = q;    ymin = 0.0;      ymax = q; }
   else if(corner == FILLET_NE) { ax = 1.0;  ay = -1.0; rhs = full - q;       xmin = full - q; xmax = full; ymin = 0.0;      ymax = q; }
   else if(corner == FILLET_SW) { ax = -1.0; ay = 1.0;  rhs = full - q;       xmin = 0.0;      xmax = q;    ymin = full - q; ymax = full; }
   else                         { ax = 1.0;  ay = 1.0;  rhs = 2.0 * full - q; xmin = full - q; xmax = full; ymin = full - q; ymax = full; }

   denom = ax * vx + ay * vy;
   if(corner == FILLET_NW)
   {
      if(denom >= 0.0) return false;
   }
   else
   {
      if(denom <= 0.0) return false;
   }
   u = (rhs - (ax * rx + ay * ry)) / denom;
   if(u > 0.0001 || u < -1.0)
      return false;
   if(u > 0.0) u = 0.0;
   nx = rx + u * vx;
   ny = ry + u * vy;
   if(nx < xmin - 1.0 || nx > xmax + 1.0 || ny < ymin - 1.0 || ny > ymax + 1.0)
      return false;
   if(nx < xmin) nx = xmin;
   if(nx > xmax) nx = xmax;
   ny = (rhs - ax * nx) / ay;
   *outx = (long)(x0 + nx);
   *outy = (long)(y0 + ny);
   return true;
}

static boolean PlatDropFilletPoint(int tx, int ty, byte corner, long hitx, long hity, long *outx, long *outy, boolean *skip_drop)
{
   double cx = (double)(((long)tx << TILESHIFT) + 0x8000L);
   double cy = (double)(((long)ty << TILESHIFT) + 0x8000L);
   double R = 32768.0;
   double vx = (double)(hitx - viewx);
   double vy = (double)(hity - viewy);
   double px = (double)hitx - cx;
   double py = (double)hity - cy;
   double a = vx * vx + vy * vy;
   double b = px * vx + py * vy;
   double c = px * px + py * py - R * R;
   double disc, u, ix, iy;

   *skip_drop = false;
   if(c <= 0.0)
   {
      *outx = hitx;
      *outy = hity;
      return true;
   }
   if(a <= 0.0 || (disc = b * b - a * c) < 0.0)
   {
      *skip_drop = true;
      return false;
   }
   u = (-b - sqrt(disc)) / a;
   if(u < 0.0)
   {
      *skip_drop = true;
      return false;
   }
   ix = (double)hitx + u * vx;
   iy = (double)hity + u * vy;
   if((corner == FILLET_NW && (ix > cx + 1.0 || iy > cy + 1.0)) ||
      (corner == FILLET_NE && (ix < cx - 1.0 || iy > cy + 1.0)) ||
      (corner == FILLET_SW && (ix > cx + 1.0 || iy < cy - 1.0)) ||
      (corner == FILLET_SE && (ix < cx - 1.0 || iy < cy - 1.0)))
   {
      *skip_drop = true;
      return false;
   }
   *outx = (long)ix;
   *outy = (long)iy;
   return true;
}

static int CalcHeightAtPoint(long ox, long oy)
{
   long old_x = xintercept, old_y = yintercept;
   int wh;
   xintercept = ox;
   yintercept = oy;
   wh = CalcHeight();
   xintercept = old_x;
   yintercept = old_y;
   return (wh <= 0) ? 800 : wh;
}

static void ApplyFloorTransition(int nx, int ny, int prev_x, int prev_y, boolean is_vert,
                                 long raw_x, long raw_y, short next_floorz, int wallh)
{
   long frac = is_vert ? (raw_y & 0xffffL) : (raw_x & 0xffffL);
   long ox, oy;
   int adj_wh = wallh;

   if(next_floorz < cur_floorz)
   {
      int y_lip;
      if(opt_edge_control && prev_x >= 0 && prev_x < mapwidth && prev_y >= 0 && prev_y < mapheight &&
         plat_bevel[prev_x][prev_y])
      {
         byte pb = plat_bevel[prev_x][prev_y];
         byte b1 = is_vert ? ((xtilestep == -1) ? FILLET_NW : FILLET_NE) : ((ytilestep == -1) ? FILLET_NW : FILLET_SW);
         byte b2 = is_vert ? ((xtilestep == -1) ? FILLET_SW : FILLET_SE) : ((ytilestep == -1) ? FILLET_NE : FILLET_SE);
         if((frac < 0x4000L && (pb & b1) && Bevel90ExitTest(prev_x, prev_y, b1, raw_x, raw_y, &ox, &oy)) ||
            (frac >= 0xc000L && (pb & b2) && Bevel90ExitTest(prev_x, prev_y, b2, raw_x, raw_y, &ox, &oy)))
         {
            adj_wh = CalcHeightAtPoint(ox, oy);
         }
      }
      if(opt_edge_control && plat_fillet[nx][ny])
      {
         byte pf = plat_fillet[nx][ny];
         byte f1 = is_vert ? ((xtilestep == -1) ? FILLET_NE : FILLET_NW) : ((ytilestep == -1) ? FILLET_SW : FILLET_NW);
         byte f2 = is_vert ? ((xtilestep == -1) ? FILLET_SE : FILLET_SW) : ((ytilestep == -1) ? FILLET_SE : FILLET_NE);
         byte fc = (frac < 0x8000L) ? ((pf & f1) ? f1 : 0) : ((pf & f2) ? f2 : 0);
         if(fc)
         {
            boolean skip_drop = false;
            if(PlatDropFilletPoint(nx, ny, fc, raw_x, raw_y, &ox, &oy, &skip_drop))
               adj_wh = CalcHeightAtPoint(ox, oy);
            else if(skip_drop)
               return;
         }
      }

      y_lip = horiz_y - (int)(((long)(cur_floorz - cur_viewz) * (long)adj_wh) / 256L);
      if(opt_floors && y_lip <= col_uncov_bot)
      {
         int bot_beg = (y_lip > span_half_h) ? y_lip : span_half_h;
         if(bot_beg <= col_uncov_bot)
            PushUncovFloorSpan(pixx, bot_beg, col_uncov_bot, cur_floorz);
         if(y_lip - 1 < col_uncov_bot)
            col_uncov_bot = y_lip - 1;
      }
      if(y_lip - 1 < col_ybot)
      {
         col_ybot = y_lip - 1;
         if(col_ybot + 1 < (int)col_ceil_cap[pixx])
            col_ceil_cap[pixx] = (short)(col_ybot + 1);
      }
      cur_floorz = next_floorz;
      return;
   }

   if(next_floorz > cur_floorz)
   {
      int wallpic = is_vert ? PickArchTextureVert(nx, ny) : PickArchTextureHoriz(nx, ny);
      int other_pic = is_vert ? PickArchTextureHoriz(nx, ny) : PickArchTextureVert(nx, ny);
      int texture = (int)(((is_vert ? raw_y : raw_x) + texdelta) >> 4) & 0xfc0;
      int y_bound;
      byte *tex;

      if(is_vert ? (xtilestep == -1) : (ytilestep != -1))
         texture = 0xfc0 - texture;

      if(opt_edge_control && prev_x >= 0 && prev_x < mapwidth && prev_y >= 0 && prev_y < mapheight &&
         plat_fillet[prev_x][prev_y])
      {
         byte pf = plat_fillet[prev_x][prev_y];
         byte c1 = is_vert ? ((xtilestep == -1) ? FILLET_NW : FILLET_NE) : ((ytilestep == -1) ? FILLET_NW : FILLET_SW);
         byte c2 = is_vert ? ((xtilestep == -1) ? FILLET_SW : FILLET_SE) : ((ytilestep == -1) ? FILLET_NE : FILLET_SE);
         byte fc = (frac < 0x8000L) ? ((pf & c1) ? c1 : 0) : ((pf & c2) ? c2 : 0);
         if(fc)
         {
            long cx = ((long)prev_x << TILESHIFT) + 0x8000L;
            long cy = ((long)prev_y << TILESHIFT) + 0x8000L;
            long rx, ry, d;
            int lvl;
            ComputeRadialFilletAt(cx, cy, 32768.0, raw_x, raw_y, &ox, &oy);
            adj_wh = CalcHeightAtPoint(ox, oy);
            rx = ox - ((long)prev_x << TILESHIFT);
            ry = oy - ((long)prev_y << TILESHIFT);
            if(fc == FILLET_NW && rx <= ry)       { wallpic = PickArchTextureVert(prev_x - 1, prev_y); other_pic = PickArchTextureHoriz(prev_x, prev_y - 1); texture = 0xfc0 - (int)(((oy + texdelta) >> 4) & 0xfc0); }
            else if(fc == FILLET_NW)              { wallpic = PickArchTextureHoriz(prev_x, prev_y - 1); other_pic = PickArchTextureVert(prev_x - 1, prev_y); texture = (int)(((ox + texdelta) >> 4) & 0xfc0); }
            else if(fc == FILLET_NE && (TILEGLOBAL - rx) <= ry) { wallpic = PickArchTextureVert(prev_x + 1, prev_y); other_pic = PickArchTextureHoriz(prev_x, prev_y - 1); texture = (int)(((oy + texdelta) >> 4) & 0xfc0); }
            else if(fc == FILLET_NE)              { wallpic = PickArchTextureHoriz(prev_x, prev_y - 1); other_pic = PickArchTextureVert(prev_x + 1, prev_y); texture = (int)(((ox + texdelta) >> 4) & 0xfc0); }
            else if(fc == FILLET_SW && rx <= (TILEGLOBAL - ry)) { wallpic = PickArchTextureVert(prev_x - 1, prev_y); other_pic = PickArchTextureHoriz(prev_x, prev_y + 1); texture = 0xfc0 - (int)(((oy + texdelta) >> 4) & 0xfc0); }
            else if(fc == FILLET_SW)              { wallpic = PickArchTextureHoriz(prev_x, prev_y + 1); other_pic = PickArchTextureVert(prev_x - 1, prev_y); texture = 0xfc0 - (int)(((ox + texdelta) >> 4) & 0xfc0); }
            else if((TILEGLOBAL - rx) <= (TILEGLOBAL - ry)) { wallpic = PickArchTextureVert(prev_x + 1, prev_y); other_pic = PickArchTextureHoriz(prev_x, prev_y + 1); texture = (int)(((oy + texdelta) >> 4) & 0xfc0); }
            else                                  { wallpic = PickArchTextureHoriz(prev_x, prev_y + 1); other_pic = PickArchTextureVert(prev_x + 1, prev_y); texture = 0xfc0 - (int)(((ox + texdelta) >> 4) & 0xfc0); }

            d = (frac < 0x8000L) ? frac : (0x10000L - frac);
            if(d < 0x257eL) d = 0x257eL;
            lvl = (int)(((0x8000L - d) * 4L + 0x2d41L) / 0x5a82L);
            col_blend_level = (lvl > 4) ? 4 : lvl;
            if(col_blend_level > 0)
               col_blend_tex = Pages + (other_pic << 12) + texture;
         }
      }
      else if(opt_edge_control && plat_bevel[nx][ny])
      {
         byte pb = plat_bevel[nx][ny];
         byte b1 = is_vert ? ((xtilestep == -1) ? FILLET_NE : FILLET_NW) : ((ytilestep == -1) ? FILLET_SW : FILLET_NW);
         byte b2 = is_vert ? ((xtilestep == -1) ? FILLET_SE : FILLET_SW) : ((ytilestep == -1) ? FILLET_SE : FILLET_NE);
         byte bc = (frac < 0x4000L) ? ((pb & b1) ? b1 : 0) : ((frac >= 0xc000L && (pb & b2)) ? b2 : 0);
         if(bc)
         {
            if(!Bevel90RayTest(nx, ny, bc, raw_x, raw_y, &ox, &oy))
               return;
            adj_wh = CalcHeightAtPoint(ox, oy);
            col_blend_level = 4;
            col_blend_tex = Pages + (other_pic << 12) + texture;
         }
      }

      tex = Pages + (wallpic << 12) + texture;
      col_dark_room = IsCellDark(prev_x, prev_y);
      col_skip_ceil_span = true;
      col_dbg_face = (col_blend_level > 0) ? DBG_EDGE_CURVE : DBG_FLOOR_HIGH;
      DrawWallSlice(pixx, cur_floorz, next_floorz, adj_wh, tex, col_ytop, col_ybot);
      col_dbg_face = -1;
      col_skip_ceil_span = false;
      col_dark_room = false;
      col_blend_level = 0;
      col_blend_tex = NULL;

      y_bound = horiz_y - (int)(((long)(next_floorz - cur_viewz) * (long)adj_wh) / 256L);
      if(y_bound - 1 < col_ybot)
      {
         col_ybot = y_bound - 1;
         if(col_ybot + 1 < (int)col_ceil_cap[pixx])
            col_ceil_cap[pixx] = (short)(col_ybot + 1);
      }
      if(opt_floors && y_bound - 1 < col_uncov_bot)
         col_uncov_bot = y_bound - 1;
      cur_floorz = next_floorz;
   }
}

static void CheckHeightTransitionVert(int nx, int ny, int prev_x, int prev_y)
{
   short next_floorz, next_ceilz, cut_z;
   boolean next_sky, exit_arch_to_flat, enter_flat_to_arch;
   long old_xint, bnd_x;
   int wallh, y_bound, wallpic, texture, u;
   byte *tex;
   PROF_SCOPE(PROF_HT_VERT);

   if(nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
      return;

   bnd_x = (xtilestep == -1) ? ((long)(nx + 1) << TILESHIFT) : ((long)nx << TILESHIFT);
   next_floorz = GetPointTileFloorZ(nx, ny, bnd_x, yintercept);
   next_ceilz = GetPointTileCeilZ(nx, ny, bnd_x, yintercept);
   next_sky = opt_high_ceil && ((tileheight[nx][ny].flags & TH_SKY) != 0);
   exit_arch_to_flat = (next_ceilz == cur_ceilz && !cur_ceil_sky && !next_sky &&
                        opt_arc && !(tileheight[nx][ny].flags & TH_ARCH_CUTOUT) &&
                        IsArchCutoutOnAxis(prev_x, prev_y, true));
   enter_flat_to_arch = (next_ceilz == cur_ceilz && !cur_ceil_sky && !next_sky &&
                         opt_arc && !(tileheight[prev_x][prev_y].flags & TH_ARCH_CUTOUT) &&
                         IsArchCutoutOnAxis(nx, ny, true));

   if(next_ceilz != cur_ceilz || next_sky != cur_ceil_sky || next_floorz != cur_floorz ||
      exit_arch_to_flat || enter_flat_to_arch)
   {
      old_xint = xintercept;
      xintercept = bnd_x;
      wallh = CalcHeight();
      xintercept = old_xint;

      if(wallh <= 0) wallh = 800;

      if(exit_arch_to_flat)
      {
         short top_z;
         u = ((yintercept + texdelta) >> 10) & 63;
         top_z = cur_ceilz + arch_offset[u];
         if(top_z > next_ceilz)
         {
            wallpic = (tileheight[nx][ny].special == CELL_FULL90) ? vertwall[12] : PickArchTextureVert(prev_x, prev_y);
            texture = ((yintercept + texdelta) >> 4) & 0xfc0;
            if(xtilestep == -1)
               texture = 0xfc0 - texture;
            tex = Pages + (wallpic << 12) + texture;
            col_dark_room = IsCellDark(prev_x, prev_y);
            col_skip_floor_span = true;
            col_dbg_face = DBG_ARCH_LUNETTE;
            if(prev_x >= 0 && prev_x < mapwidth && prev_y >= 0 && prev_y < mapheight &&
               (tileheight[prev_x][prev_y].flags & TH_SLOPE_CEIL))
               col_z_tex_shift = cur_floorz;
            DrawWallSlice(pixx, next_ceilz, top_z, wallh, tex, col_ytop, col_ybot);
            col_z_tex_shift = 0;
            col_dbg_face = -1;
            col_skip_floor_span = false;
            col_dark_room = false;
         }
         y_bound = horiz_y - (int)(((long)(next_ceilz - cur_viewz) * (long)wallh) / 256L);
         if(y_bound > col_ytop)
         {
            col_ytop = y_bound;
            if(col_ytop > (int)col_floor_cap[pixx])
               col_floor_cap[pixx] = (short)col_ytop;
         }
         if(opt_floors && y_bound > col_uncov_top)
         {
            int top_end = (y_bound <= span_half_h) ? (y_bound - 1) : (span_half_h - 1);
            PushUncovCeilSpan(pixx, col_uncov_top, top_end, CurCeilPlaneZ());
            col_uncov_top = y_bound;
         }
      }
      else if(enter_flat_to_arch)
      {
         y_bound = horiz_y - (int)(((long)(cur_ceilz - cur_viewz) * (long)wallh) / 256L);
         if(y_bound > col_ytop)
         {
            col_ytop = y_bound;
            if(col_ytop > (int)col_floor_cap[pixx])
               col_floor_cap[pixx] = (short)col_ytop;
         }
         if(opt_floors && y_bound > col_uncov_top)
         {
            int top_end = (y_bound <= span_half_h) ? (y_bound - 1) : (span_half_h - 1);
            PushUncovCeilSpan(pixx, col_uncov_top, top_end, CurCeilPlaneZ());
            col_uncov_top = y_bound;
         }
      }
      else if(!(cur_ceil_sky && next_sky))
      {
         if(next_ceilz < cur_ceilz)
         {
            short top_z = cur_ceilz;
            cut_z = next_ceilz;
            if(opt_arc && IsArchCutoutOnAxis(nx, ny, true))
            {
               u = ((yintercept + texdelta) >> 10) & 63;
               cut_z = next_ceilz + arch_offset[u];
               if(cut_z > cur_ceilz) cut_z = cur_ceilz;
               if(cur_ceilz > arch_niche_ceilz)
               {
                  arch_niche_ceilz = cur_ceilz;
                  arch_niche_dir = 1;
               }
            }
            if(opt_arc && IsArchCutoutOnAxis(prev_x, prev_y, true))
            {
               u = ((yintercept + texdelta) >> 10) & 63;
               top_z = cur_ceilz + arch_offset[u];
            }

            wallpic = PickArchTextureVert(nx, ny);
            texture = ((yintercept + texdelta) >> 4) & 0xfc0;
            if(xtilestep == -1)
               texture = 0xfc0 - texture;
            tex = Pages + (wallpic << 12) + texture;
            col_dark_room = IsCellDark(prev_x, prev_y);
            col_skip_floor_span = true;
            col_dbg_face = DBG_ARCH_LUNETTE;
            if(prev_x >= 0 && prev_x < mapwidth && prev_y >= 0 && prev_y < mapheight &&
               (tileheight[prev_x][prev_y].flags & TH_SLOPE_CEIL))
               col_z_tex_shift = cur_floorz;
            DrawWallSlice(pixx, cut_z, top_z, wallh, tex, col_ytop, col_ybot);
            col_z_tex_shift = 0;
            col_dbg_face = -1;
            col_skip_floor_span = false;
            col_dark_room = false;

            y_bound = horiz_y - (int)(((long)(cut_z - cur_viewz) * (long)wallh) / 256L);
            if(y_bound > col_ytop)
            {
               col_ytop = y_bound;
               if(col_ytop > (int)col_floor_cap[pixx])
                  col_floor_cap[pixx] = (short)col_ytop;
            }
            if(opt_floors && y_bound > col_uncov_top)
            {
               int top_end = (y_bound <= span_half_h) ? (y_bound - 1) : (span_half_h - 1);
               PushUncovCeilSpan(pixx, col_uncov_top, top_end, CurCeilPlaneZ());
               col_uncov_top = y_bound;
            }
         }
         else if(next_ceilz > cur_ceilz || cur_ceil_sky != next_sky)
         {
            cut_z = cur_ceilz;
            if(next_ceilz > cur_ceilz && opt_arc && IsArchCutoutOnAxis(prev_x, prev_y, true))
            {
               u = ((yintercept + texdelta) >> 10) & 63;
               cut_z = cur_ceilz + arch_offset[u];
               if(cut_z > next_ceilz) cut_z = next_ceilz;
            }

            y_bound = horiz_y - (int)(((long)(cut_z - cur_viewz) * (long)wallh) / 256L);
            if(y_bound > col_ytop)
            {
               col_ytop = y_bound;
               if(col_ytop > (int)col_floor_cap[pixx])
                  col_floor_cap[pixx] = (short)col_ytop;
            }
            if(opt_floors && y_bound > col_uncov_top)
            {
               int top_end = (y_bound <= span_half_h) ? (y_bound - 1) : (span_half_h - 1);
               PushUncovCeilSpan(pixx, col_uncov_top, top_end, CurCeilPlaneZ());
               col_uncov_top = y_bound;
            }
         }
      }
      cur_ceilz = next_ceilz;
      cur_ceil_sky = next_sky;

      ApplyFloorTransition(nx, ny, prev_x, prev_y, true, bnd_x, yintercept, next_floorz, wallh);
      PushColPortalClip(pixx, wallh, col_ytop, col_ybot + 1);
   }
}

static void CheckHeightTransitionHoriz(int nx, int ny, int prev_x, int prev_y)
{
   short next_floorz, next_ceilz, cut_z;
   boolean next_sky, exit_arch_to_flat, enter_flat_to_arch;
   long old_yint, bnd_y;
   int wallh, y_bound, wallpic, texture, u;
   byte *tex;
   PROF_SCOPE(PROF_HT_HORIZ);

   if(nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
      return;

   bnd_y = (ytilestep == -1) ? ((long)(ny + 1) << TILESHIFT) : ((long)ny << TILESHIFT);
   next_floorz = GetPointTileFloorZ(nx, ny, xintercept, bnd_y);
   next_ceilz = GetPointTileCeilZ(nx, ny, xintercept, bnd_y);
   next_sky = opt_high_ceil && ((tileheight[nx][ny].flags & TH_SKY) != 0);
   exit_arch_to_flat = (next_ceilz == cur_ceilz && !cur_ceil_sky && !next_sky &&
                        opt_arc && !(tileheight[nx][ny].flags & TH_ARCH_CUTOUT) &&
                        IsArchCutoutOnAxis(prev_x, prev_y, false));
   enter_flat_to_arch = (next_ceilz == cur_ceilz && !cur_ceil_sky && !next_sky &&
                         opt_arc && !(tileheight[prev_x][prev_y].flags & TH_ARCH_CUTOUT) &&
                         IsArchCutoutOnAxis(nx, ny, false));

   if(next_ceilz != cur_ceilz || next_sky != cur_ceil_sky || next_floorz != cur_floorz ||
      exit_arch_to_flat || enter_flat_to_arch)
   {
      old_yint = yintercept;
      yintercept = bnd_y;
      wallh = CalcHeight();
      yintercept = old_yint;

      if(wallh <= 0) wallh = 800;

      if(exit_arch_to_flat)
      {
         short top_z;
         u = ((xintercept + texdelta) >> 10) & 63;
         top_z = cur_ceilz + arch_offset[u];
         if(top_z > next_ceilz)
         {
            wallpic = (tileheight[nx][ny].special == CELL_FULL90) ? horizwall[12] : PickArchTextureHoriz(prev_x, prev_y);
            texture = ((xintercept + texdelta) >> 4) & 0xfc0;
            if(ytilestep != -1)
               texture = 0xfc0 - texture;
            tex = Pages + (wallpic << 12) + texture;
            col_dark_room = IsCellDark(prev_x, prev_y);
            col_skip_floor_span = true;
            col_dbg_face = DBG_ARCH_LUNETTE;
            if(prev_x >= 0 && prev_x < mapwidth && prev_y >= 0 && prev_y < mapheight &&
               (tileheight[prev_x][prev_y].flags & TH_SLOPE_CEIL))
               col_z_tex_shift = cur_floorz;
            DrawWallSlice(pixx, next_ceilz, top_z, wallh, tex, col_ytop, col_ybot);
            col_z_tex_shift = 0;
            col_dbg_face = -1;
            col_skip_floor_span = false;
            col_dark_room = false;
         }
         y_bound = horiz_y - (int)(((long)(next_ceilz - cur_viewz) * (long)wallh) / 256L);
         if(y_bound > col_ytop)
         {
            col_ytop = y_bound;
            if(col_ytop > (int)col_floor_cap[pixx])
               col_floor_cap[pixx] = (short)col_ytop;
         }
         if(opt_floors && y_bound > col_uncov_top)
         {
            int top_end = (y_bound <= span_half_h) ? (y_bound - 1) : (span_half_h - 1);
            PushUncovCeilSpan(pixx, col_uncov_top, top_end, CurCeilPlaneZ());
            col_uncov_top = y_bound;
         }
      }
      else if(enter_flat_to_arch)
      {
         y_bound = horiz_y - (int)(((long)(cur_ceilz - cur_viewz) * (long)wallh) / 256L);
         if(y_bound > col_ytop)
         {
            col_ytop = y_bound;
            if(col_ytop > (int)col_floor_cap[pixx])
               col_floor_cap[pixx] = (short)col_ytop;
         }
         if(opt_floors && y_bound > col_uncov_top)
         {
            int top_end = (y_bound <= span_half_h) ? (y_bound - 1) : (span_half_h - 1);
            PushUncovCeilSpan(pixx, col_uncov_top, top_end, CurCeilPlaneZ());
            col_uncov_top = y_bound;
         }
      }
      else if(!(cur_ceil_sky && next_sky))
      {
         if(next_ceilz < cur_ceilz)
         {
            short top_z = cur_ceilz;
            cut_z = next_ceilz;
            if(opt_arc && IsArchCutoutOnAxis(nx, ny, false))
            {
               u = ((xintercept + texdelta) >> 10) & 63;
               cut_z = next_ceilz + arch_offset[u];
               if(cut_z > cur_ceilz) cut_z = cur_ceilz;
               if(cur_ceilz > arch_niche_ceilz)
               {
                  arch_niche_ceilz = cur_ceilz;
                  arch_niche_dir = 2;
               }
            }
            if(opt_arc && IsArchCutoutOnAxis(prev_x, prev_y, false))
            {
               u = ((xintercept + texdelta) >> 10) & 63;
               top_z = cur_ceilz + arch_offset[u];
            }

            wallpic = PickArchTextureHoriz(nx, ny);
            texture = ((xintercept + texdelta) >> 4) & 0xfc0;
            if(ytilestep != -1)
               texture = 0xfc0 - texture;
            tex = Pages + (wallpic << 12) + texture;
            col_dark_room = IsCellDark(prev_x, prev_y);
            col_skip_floor_span = true;
            col_dbg_face = DBG_ARCH_LUNETTE;
            if(prev_x >= 0 && prev_x < mapwidth && prev_y >= 0 && prev_y < mapheight &&
               (tileheight[prev_x][prev_y].flags & TH_SLOPE_CEIL))
               col_z_tex_shift = cur_floorz;
            DrawWallSlice(pixx, cut_z, top_z, wallh, tex, col_ytop, col_ybot);
            col_z_tex_shift = 0;
            col_dbg_face = -1;
            col_skip_floor_span = false;
            col_dark_room = false;

            y_bound = horiz_y - (int)(((long)(cut_z - cur_viewz) * (long)wallh) / 256L);
            if(y_bound > col_ytop)
            {
               col_ytop = y_bound;
               if(col_ytop > (int)col_floor_cap[pixx])
                  col_floor_cap[pixx] = (short)col_ytop;
            }
            if(opt_floors && y_bound > col_uncov_top)
            {
               int top_end = (y_bound <= span_half_h) ? (y_bound - 1) : (span_half_h - 1);
               PushUncovCeilSpan(pixx, col_uncov_top, top_end, CurCeilPlaneZ());
               col_uncov_top = y_bound;
            }
         }
         else if(next_ceilz > cur_ceilz || cur_ceil_sky != next_sky)
         {
            cut_z = cur_ceilz;
            if(next_ceilz > cur_ceilz && opt_arc && IsArchCutoutOnAxis(prev_x, prev_y, false))
            {
               u = ((xintercept + texdelta) >> 10) & 63;
               cut_z = cur_ceilz + arch_offset[u];
               if(cut_z > next_ceilz) cut_z = next_ceilz;
            }

            y_bound = horiz_y - (int)(((long)(cut_z - cur_viewz) * (long)wallh) / 256L);
            if(y_bound > col_ytop)
            {
               col_ytop = y_bound;
               if(col_ytop > (int)col_floor_cap[pixx])
                  col_floor_cap[pixx] = (short)col_ytop;
            }
            if(opt_floors && y_bound > col_uncov_top)
            {
               int top_end = (y_bound <= span_half_h) ? (y_bound - 1) : (span_half_h - 1);
               PushUncovCeilSpan(pixx, col_uncov_top, top_end, CurCeilPlaneZ());
               col_uncov_top = y_bound;
            }
         }
      }
      cur_ceilz = next_ceilz;
      cur_ceil_sky = next_sky;

      ApplyFloorTransition(nx, ny, prev_x, prev_y, false, xintercept, bnd_y, next_floorz, wallh);
      PushColPortalClip(pixx, wallh, col_ytop, col_ybot + 1);
   }
}


static void ApplyRadialFillet(long cx, long cy, double R)
{
   long ox, oy;
   PROF_SCOPE(PROF_RADIAL_FILLET);
   if(ComputeRadialFilletAt(cx, cy, R, xintercept, yintercept, &ox, &oy))
   {
      xintercept = ox;
      yintercept = oy;
   }
}

static void ApplyCornerFillet(int tx, int ty)
{
   ApplyRadialFillet(((long)tx << TILESHIFT) + 0x8000L,
                     ((long)ty << TILESHIFT) + 0x8000L, 32768.0);
}

static void ApplyFullCornerFillet(int tx, int ty, byte corner)
{
   long cx = (long)tx << TILESHIFT;
   long cy = (long)ty << TILESHIFT;
   if(corner == FILLET_NW)      { cx += TILEGLOBAL; cy += TILEGLOBAL; }
   else if(corner == FILLET_NE) { cy += TILEGLOBAL; }
   else if(corner == FILLET_SW) { cx += TILEGLOBAL; }
   ApplyRadialFillet(cx, cy, 65536.0);
}

static void ApplyQuarterCol(int tx, int ty, byte corner)
{
   long cx = (long)tx << TILESHIFT;
   long cy = (long)ty << TILESHIFT;
   double vx, vy, px, py, a, b, c, disc, u, ix, iy;
   double R = 32768.0;
   PROF_SCOPE(PROF_QUARTER_COL);

   if(corner == FILLET_NE)      { cx += TILEGLOBAL; }
   else if(corner == FILLET_SW) { cy += TILEGLOBAL; }
   else if(corner == FILLET_SE) { cx += TILEGLOBAL; cy += TILEGLOBAL; }

   vx = (double)(xintercept - viewx);
   vy = (double)(yintercept - viewy);
   px = (double)(viewx - cx);
   py = (double)(viewy - cy);
   a = vx * vx + vy * vy;
   b = px * vx + py * vy;
   c = px * px + py * py - R * R;

   if(c <= 0.0 || a <= 0.0)
      return;

   disc = b * b - a * c;
   if(disc < 0.0)
      return;

   u = (-b - sqrt(disc)) / a;
   if(u <= 0.0 || u >= 1.0)
      return;

   ix = (double)viewx + u * vx;
   iy = (double)viewy + u * vy;

   if(corner == FILLET_NW && (ix < (double)cx || iy < (double)cy)) return;
   if(corner == FILLET_NE && (ix > (double)cx || iy < (double)cy)) return;
   if(corner == FILLET_SW && (ix < (double)cx || iy > (double)cy)) return;
   if(corner == FILLET_SE && (ix > (double)cx || iy > (double)cy)) return;

   xintercept = (long)ix;
   yintercept = (long)iy;
}

static boolean Bevel90RayTest(int wx, int wy, byte corner, long hitx, long hity, long *outx, long *outy)
{
   double x0 = (double)((long)wx << TILESHIFT);
   double y0 = (double)((long)wy << TILESHIFT);
   double q = 16384.0;
   double full = 65536.0;
   double rx = (double)hitx - x0;
   double ry = (double)hity - y0;
   double vx = (double)(hitx - viewx);
   double vy = (double)(hity - viewy);
   double ax, ay, rhs, denom, u, nx, ny;
   double xmin, xmax, ymin, ymax;
   PROF_SCOPE(PROF_BEVEL90);

   if(corner == FILLET_NW)      { ax = 1.0;  ay = 1.0;  rhs = q;              xmin = 0.0;      xmax = q;    ymin = 0.0;      ymax = q; }
   else if(corner == FILLET_NE) { ax = 1.0;  ay = -1.0; rhs = full - q;       xmin = full - q; xmax = full; ymin = 0.0;      ymax = q; }
   else if(corner == FILLET_SW) { ax = -1.0; ay = 1.0;  rhs = full - q;       xmin = 0.0;      xmax = q;    ymin = full - q; ymax = full; }
   else                         { ax = 1.0;  ay = 1.0;  rhs = 2.0 * full - q; xmin = full - q; xmax = full; ymin = full - q; ymax = full; }

   denom = ax * vx + ay * vy;
   if(corner == FILLET_NW)
   {
      if(denom <= 0.0) return false;
   }
   else
   {
      if(denom >= 0.0) return false;
   }

   u = (rhs - (ax * rx + ay * ry)) / denom;
   if(u < -0.0001)
      return false;
   if(u < 0.0) u = 0.0;

   nx = rx + u * vx;
   ny = ry + u * vy;
   if(nx < xmin - 1.0 || nx > xmax + 1.0 || ny < ymin - 1.0 || ny > ymax + 1.0)
      return false;

   if(nx < xmin) nx = xmin;
   if(nx > xmax) nx = xmax;
   ny = (rhs - ax * nx) / ay;
   *outx = (long)(x0 + nx);
   *outy = (long)(y0 + ny);
   return true;
}

static void ApplyBevel90(int wx, int wy, byte corner)
{
   long ox, oy;
   if(Bevel90RayTest(wx, wy, corner, xintercept, yintercept, &ox, &oy))
   {
      xintercept = ox;
      yintercept = oy;
   }
}

static boolean PillarRayTest(int wx, int wy, long hitx, long hity, long *outx, long *outy)
{
   double cx = (double)(((long)wx << TILESHIFT) + 0x8000L);
   double cy = (double)(((long)wy << TILESHIFT) + 0x8000L);
   double R = 32768.0;
   double vx = (double)(hitx - viewx);
   double vy = (double)(hity - viewy);
   double px = (double)viewx - cx;
   double py = (double)viewy - cy;
   double a = vx * vx + vy * vy;
   double b = px * vx + py * vy;
   double c = px * px + py * py - R * R;
   double disc, u;
   PROF_SCOPE(PROF_PILLAR_RAY);

   if(c <= 0.0)
   {
      *outx = hitx;
      *outy = hity;
      return true;
   }
   if(a <= 0.0)
      return false;
   disc = b * b - a * c;
   if(disc < 0.0)
      return false;
   u = (-b - sqrt(disc)) / a;
   if(u < 0.0)
      return false;
   *outx = viewx + (long)(u * vx);
   *outy = viewy + (long)(u * vy);
   return true;
}

static void ApplyPillarTex(int wx, int wy, long ox, long oy, int *wallpic, int *other_pic, int *tex_col)
{
   double dx = (double)(ox - (((long)wx << TILESHIFT) + 0x8000L));
   double dy = (double)(oy - (((long)wy << TILESHIFT) + 0x8000L));
   double adx = fabs(dx);
   double ady = fabs(dy);
   double ang = atan2(dy, dx) + 3.1415926535897932;
   double ratio;
   int t = ((int)((ang / 6.2831853071795865) * 256.0) + 32) & 63;
   byte wt = tilemap[wx][wy] & 63;
   PROF_SCOPE(PROF_PILLAR_TEX);
   if(adx >= ady)
   {
      *wallpic = vertwall[wt];
      *other_pic = horizwall[wt];
      ratio = (adx > 0.0) ? (ady / adx) : 0.0;
   }
   else
   {
      *wallpic = horizwall[wt];
      *other_pic = vertwall[wt];
      ratio = (ady > 0.0) ? (adx / ady) : 0.0;
   }
   col_blend_level = (int)(ratio * 4.0 + 0.5);
   if(col_blend_level > 4) col_blend_level = 4;
   *tex_col = t << 6;
}

static boolean IsSolidWallTile(int x, int y)
{
   byte t;
   if(x < 0 || x >= mapwidth || y < 0 || y >= mapheight)
      return true;
   t = tilemap[x][y];
   return (t != 0 && !(t & 0x80));
}

static int CalcCornerShadeLevel(int tx, int ty, long frac, long adj_frac, byte c1, byte c2, boolean is_vert)
{
   byte sp;
   PROF_SCOPE(PROF_CORNER_SHADE);
   (void)adj_frac;
   (void)c1;
   (void)c2;
   if(!opt_edge_control || tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return -1;
   sp = tileheight[tx][ty].special;
   if(sp == CELL_FILL90 || sp == CELL_FULL90 || sp == CELL_FILL180 || sp == CELL_QUARTERCOL)
      return -1;
   // Non-fillet concave corners: 8 texels on each side
   if(frac < 0x2000L)
   {
      boolean has_corner = is_vert ? IsSolidWallTile(tx, ty - 1) : IsSolidWallTile(tx - 1, ty);
      if(has_corner)
         return 7 - (int)(frac >> 10);
   }
   if(frac >= 0xe000L)
   {
      boolean has_corner = is_vert ? IsSolidWallTile(tx, ty + 1) : IsSolidWallTile(tx + 1, ty);
      if(has_corner)
         return 7 - (int)((0xffffL - frac) >> 10);
   }
   return -1;
}

static int CalcFilletBlendLevel(int tx, int ty, long frac, byte c1, byte c2)
{
   byte sp, f;
   long d;
   PROF_SCOPE(PROF_FILLET_BLEND);
   if(!opt_edge_control || tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return 0;
   sp = tileheight[tx][ty].special;
   if(sp != CELL_FILL90 && sp != CELL_FULL90 && sp != CELL_FILL180)
      return 0;
   f = tilefillet[tx][ty];
   if(!f)
      return 0;
   if(sp == CELL_FULL90)
   {
      int lvl;
      if(f & c1)      d = frac;
      else if(f & c2) d = 0x10000L - frac;
      else            return 0;
      if(d < 0x4af0L) d = 0x4af0L;
      lvl = (int)(((0x10000L - d) * 4L + 0x5a88L) / 0xb510L);
      return (lvl > 4) ? 4 : lvl;
   }
   // CELL_FILL90 / CELL_FILL180: radius 0.5 cell
   if((f & c1) && frac < 0x8000L)
      d = frac;
   else if((f & c2) && frac >= 0x8000L)
      d = 0x10000L - frac;
   else
      return 0;
   {
      int lvl;
      if(d < 0x257eL) d = 0x257eL;
      lvl = (int)(((0x8000L - d) * 4L + 0x2d41L) / 0x5a82L);
      return (lvl > 4) ? 4 : lvl;
   }
}

static void ApplyBisectorWallTex(int tx, int ty, long adj_x, long adj_y, boolean was_vert, int *wallpic, int *other_pic, int *tex_col)
{
   byte sp, f, corner = 0, wt;
   long rx, ry;
   boolean use_vert = false;
   int w_tx = tx, h_ty = ty;
   PROF_SCOPE(PROF_BISECTOR_TEX);

   (void)was_vert;
   if(!opt_edge_control || tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return;

   sp = tileheight[tx][ty].special;
   if(sp != CELL_FILL90 && sp != CELL_FULL90 && sp != CELL_FILL180 && sp != CELL_QUARTERCOL)
      return;

   f = tilefillet[tx][ty];
   if(!f)
      return;

   rx = adj_x - ((long)tx << TILESHIFT);
   ry = adj_y - ((long)ty << TILESHIFT);

   if(sp == CELL_FULL90)
   {
      if(f & FILLET_NW)      corner = FILLET_NW;
      else if(f & FILLET_NE) corner = FILLET_NE;
      else if(f & FILLET_SW) corner = FILLET_SW;
      else if(f & FILLET_SE) corner = FILLET_SE;
   }
   else if(sp == CELL_QUARTERCOL)
   {
      if((f & FILLET_NW) && rx <= 0x8010L && ry <= 0x8010L)      corner = FILLET_NW;
      else if((f & FILLET_NE) && rx >= 0x7ff0L && ry <= 0x8010L) corner = FILLET_NE;
      else if((f & FILLET_SW) && rx <= 0x8010L && ry >= 0x7ff0L) corner = FILLET_SW;
      else if((f & FILLET_SE) && rx >= 0x7ff0L && ry >= 0x7ff0L) corner = FILLET_SE;
   }
   else
   {
      if(rx <= 0x8010L && ry <= 0x8010L && (f & FILLET_NW))       corner = FILLET_NW;
      else if(rx >= 0x7ff0L && ry <= 0x8010L && (f & FILLET_NE)) corner = FILLET_NE;
      else if(rx <= 0x8010L && ry >= 0x7ff0L && (f & FILLET_SW)) corner = FILLET_SW;
      else if(rx >= 0x7ff0L && ry >= 0x7ff0L && (f & FILLET_SE)) corner = FILLET_SE;
   }

   if(!corner)
      return;

   if(corner == FILLET_NW)      { w_tx = tx - 1; h_ty = ty - 1; use_vert = (rx <= ry); }
   else if(corner == FILLET_NE) { w_tx = tx + 1; h_ty = ty - 1; use_vert = ((TILEGLOBAL - rx) <= ry); }
   else if(corner == FILLET_SW) { w_tx = tx - 1; h_ty = ty + 1; use_vert = (rx <= (TILEGLOBAL - ry)); }
   else                         { w_tx = tx + 1; h_ty = ty + 1; use_vert = ((TILEGLOBAL - rx) <= (TILEGLOBAL - ry)); }

   if(sp == CELL_QUARTERCOL)
   {
      int dv = 99, dh = 99, step;
      int dy = (h_ty < ty) ? 1 : -1;
      int dx = (w_tx < tx) ? 1 : -1;
      for(step = 1; step <= 6; step++)
      {
         int cy = ty + step * dy;
         if(cy < 0 || cy >= mapheight) break;
         if(tilemap[tx][cy] & 0x80) { dv = step; break; }
         if(w_tx >= 0 && w_tx < mapwidth && (tilemap[w_tx][cy] & 0x80)) { dv = step; break; }
         if(tilemap[tx][cy] != 0) break;
      }
      for(step = 1; step <= 6; step++)
      {
         int cx = tx + step * dx;
         if(cx < 0 || cx >= mapwidth) break;
         if(tilemap[cx][ty] & 0x80) { dh = step; break; }
         if(h_ty >= 0 && h_ty < mapheight && (tilemap[cx][h_ty] & 0x80)) { dh = step; break; }
         if(tilemap[cx][ty] != 0) break;
      }
      if(dv != dh)
         use_vert = (dv < dh);
      else
         use_vert = true;

      {
         long qdx = (corner == FILLET_NW || corner == FILLET_SW) ? rx : (TILEGLOBAL - rx);
         long qdy = (corner == FILLET_NW || corner == FILLET_NE) ? ry : (TILEGLOBAL - ry);
         long qsum;
         if(qdx < 0) qdx = 0; if(qdx > 0x8000L) qdx = 0x8000L;
         if(qdy < 0) qdy = 0; if(qdy > 0x8000L) qdy = 0x8000L;
         qsum = qdx + qdy;
         if(qsum > 0)
         {
            long num = use_vert ? qdx : qdy;
            col_blend_level = (int)((num * 8L + (qsum >> 1)) / qsum);
         }
         {
            double ang = use_vert ? atan2((double)qdx, (double)qdy) : atan2((double)qdy, (double)qdx);
            int t = (int)((ang / 1.5707963267948966) * 32.0);
            int qtex;
            if(t < 0) t = 0;
            if(t > 31) t = 31;
            if(use_vert)
               qtex = (corner == FILLET_NW || corner == FILLET_SE) ? (32 + t) : (31 - t);
            else
               qtex = (corner == FILLET_NE || corner == FILLET_SW) ? (32 + t) : (31 - t);
            *tex_col = qtex << 6;
         }
      }
   }
   else if(sp == CELL_FILL180)
   {
      double dx = (double)(rx - 0x8000L);
      double dy = (double)(ry - 0x8000L);
      double ang = 0.0;
      int t;
      if(f == (FILLET_NW | FILLET_NE))      ang = atan2(-dy, -dx);
      else if(f == (FILLET_SW | FILLET_SE)) ang = atan2(dy, dx);
      else if(f == (FILLET_NW | FILLET_SW)) ang = atan2(-dx, dy);
      else if(f == (FILLET_NE | FILLET_SE)) ang = atan2(dx, -dy);
      if(ang < 0.0) ang = 0.0;
      if(ang > 3.1415926535897932) ang = 3.1415926535897932;
      t = (int)((ang / 3.1415926535897932) * 64.0);
      if(t > 63) t = 63;
      *tex_col = (t & 63) << 6;
   }

   if(use_vert)
   {
      if(w_tx < 0 || w_tx >= mapwidth) return;
      wt = tilemap[w_tx][ty];
      if(wt == 0 || (wt & 0x80)) return;
      wt &= 63;
      *wallpic = vertwall[wt];
      *other_pic = horizwall[wt];
      if((!was_vert || sp == CELL_FULL90 || sp == CELL_FILL90) && sp != CELL_QUARTERCOL && sp != CELL_FILL180)
      {
         *tex_col = (int)(((adj_y + texdelta) >> 4) & 0xfc0);
         if(w_tx < tx)
            *tex_col = 0xfc0 - *tex_col;
      }
   }
   else
   {
      if(h_ty < 0 || h_ty >= mapheight) return;
      wt = tilemap[tx][h_ty];
      if(wt == 0 || (wt & 0x80)) return;
      wt &= 63;
      *wallpic = horizwall[wt];
      *other_pic = vertwall[wt];
      if((was_vert || sp == CELL_FULL90 || sp == CELL_FILL90) && sp != CELL_QUARTERCOL && sp != CELL_FILL180)
      {
         *tex_col = (int)(((adj_x + texdelta) >> 4) & 0xfc0);
         if(h_ty > ty)
            *tex_col = 0xfc0 - *tex_col;
      }
   }
}

static void ApplyEdgeControlVert(int tx, int ty, int wx, int wy)
{
   long frac = yintercept & 0xffffL;
   if(tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight)
   {
      byte f = tilefillet[tx][ty];
      if(f)
      {
         byte sp = tileheight[tx][ty].special;
         byte c1 = (xtilestep == -1) ? FILLET_NW : FILLET_NE;
         byte c2 = (xtilestep == -1) ? FILLET_SW : FILLET_SE;
         if(sp == CELL_FULL90)
         {
            if(f & c1) ApplyFullCornerFillet(tx, ty, c1);
            else if(f & c2) ApplyFullCornerFillet(tx, ty, c2);
         }
         else if(sp == CELL_QUARTERCOL)
         {
            if(f & c1) ApplyQuarterCol(tx, ty, c1);
            if(f & c2) ApplyQuarterCol(tx, ty, c2);
         }
         else
         {
            if((frac < 0x8000L && (f & c1)) || (frac >= 0x8000L && (f & c2)))
               ApplyCornerFillet(tx, ty);
         }
      }
   }
   if(wx >= 0 && wx < mapwidth && wy >= 0 && wy < mapheight &&
      tileheight[wx][wy].special == CELL_BEVEL90)
   {
      byte bf = tilefillet[wx][wy];
      byte b1 = (xtilestep == -1) ? FILLET_NE : FILLET_NW;
      byte b2 = (xtilestep == -1) ? FILLET_SE : FILLET_SW;
      if(frac < 0x4000L && (bf & b1))      ApplyBevel90(wx, wy, b1);
      else if(frac >= 0xc000L && (bf & b2)) ApplyBevel90(wx, wy, b2);
   }
}

static void ApplyEdgeControlHoriz(int tx, int ty, int wx, int wy)
{
   long frac = xintercept & 0xffffL;
   if(tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight)
   {
      byte f = tilefillet[tx][ty];
      if(f)
      {
         byte sp = tileheight[tx][ty].special;
         byte c1 = (ytilestep == -1) ? FILLET_NW : FILLET_SW;
         byte c2 = (ytilestep == -1) ? FILLET_NE : FILLET_SE;
         if(sp == CELL_FULL90)
         {
            if(f & c1) ApplyFullCornerFillet(tx, ty, c1);
            else if(f & c2) ApplyFullCornerFillet(tx, ty, c2);
         }
         else if(sp == CELL_QUARTERCOL)
         {
            if(f & c1) ApplyQuarterCol(tx, ty, c1);
            if(f & c2) ApplyQuarterCol(tx, ty, c2);
         }
         else
         {
            if((frac < 0x8000L && (f & c1)) || (frac >= 0x8000L && (f & c2)))
               ApplyCornerFillet(tx, ty);
         }
      }
   }
   if(wx >= 0 && wx < mapwidth && wy >= 0 && wy < mapheight &&
      tileheight[wx][wy].special == CELL_BEVEL90)
   {
      byte bf = tilefillet[wx][wy];
      byte b1 = (ytilestep == -1) ? FILLET_SW : FILLET_NW;
      byte b2 = (ytilestep == -1) ? FILLET_SE : FILLET_NE;
      if(frac < 0x4000L && (bf & b1))      ApplyBevel90(wx, wy, b1);
      else if(frac >= 0xc000L && (bf & b2)) ApplyBevel90(wx, wy, b2);
   }
}

static boolean IsBevel90Hit(int wx, int wy, long frac, byte b1, byte b2)
{
   byte bf;
   if(!opt_edge_control || wx < 0 || wx >= mapwidth || wy < 0 || wy >= mapheight)
      return false;
   if(tileheight[wx][wy].special != CELL_BEVEL90)
      return false;
   bf = tilefillet[wx][wy];
   return ((frac < 0x4000L && (bf & b1)) || (frac >= 0xc000L && (bf & b2)));
}

/*
====================
=
= HitVertWall
=
= tilehit bit 7 is 0, because it's not a door tile
= if bit 6 is 1 and the adjacent tile is a door tile, use door side pic
=
====================
*/

void HitVertWall (void)
{
        int wallpic;
        int texture;
        int wh;
        int tx, ty;
        int pillar_other_pic = -1;
        long old_xint, old_yint, adj_xint, adj_yint;

        texture = ((yintercept+texdelta)>>4)&0xfc0;
        if (xtilestep == -1)
        {
                texture = 0xfc0-texture;
                xintercept += TILEGLOBAL;
        }

        if (tilehit & 0x40)
        {                                                               // check for adjacent doors
                ytile = (short)(yintercept>>TILESHIFT);
                if ( tilemap[xtile-xtilestep][ytile]&0x80 )
                {
                        if (tileheight[xtile-xtilestep][ytile].special == CELL_DOOR_SWING)
                        {
                                int dw = tileheight[xtile-xtilestep][ytile].archtex;
                                wallpic = vertwall[(dw > 0) ? dw : 1];
                        }
                        else
                                wallpic = DOORWALL+3;
                }
                else
                        wallpic = vertwall[tilehit & ~0x40];
        }
        else
                wallpic = vertwall[tilehit];

        old_xint = xintercept;
        old_yint = yintercept;
        tx = xtile - xtilestep;
        ty = (int)(yintercept >> TILESHIFT);
        if (opt_edge_control && xtile >= 0 && xtile < mapwidth && ty >= 0 && ty < mapheight &&
            tileheight[xtile][ty].special == CELL_PILLAR)
        {
                long ox, oy;
                if (PillarRayTest(xtile, ty, xintercept, yintercept, &ox, &oy))
                {
                        xintercept = ox;
                        yintercept = oy;
                        ApplyPillarTex(xtile, ty, ox, oy, &wallpic, &pillar_other_pic, &texture);
                }
        }
        else if (opt_edge_control)
                ApplyEdgeControlVert(tx, ty, xtile, ty);

        wh = CalcHeight();
        adj_xint = xintercept;
        adj_yint = yintercept;
        xintercept = old_xint;
        yintercept = old_yint;
        if (!hit_door_arch)
                wallheight[pixx] = wh;

        {
                short wall_top = cur_ceilz;
                boolean is_niche_back = false;
                boolean is_door_jamb = ((tilehit & 0x40) && (tilemap[xtile - xtilestep][ytile] & 0x80));
                int other_pic = (pillar_other_pic >= 0) ? pillar_other_pic : horizwall[tilehit & ~0x40];
                if (tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                    (tileheight[tx][ty].flags & TH_SLOPE_CEIL))
                        wall_top = GetPointTileCeilZ(tx, ty, adj_xint, adj_yint);
                if (!is_door_jamb)
                        ApplyBisectorWallTex(tx, ty, adj_xint, adj_yint, true, &wallpic, &other_pic, &texture);
                if (!is_door_jamb && tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight)
                {
                        byte sp = tileheight[tx][ty].special;
                        if (sp == CELL_NICCHIA || sp == CELL_FILL180)
                        {
                                int opp_x = tx - xtilestep;
                                if (opp_x >= 0 && opp_x < mapwidth &&
                                    (tilemap[opp_x][ty] == 0 || (tilemap[opp_x][ty] & 0x80)))
                                        is_niche_back = true;
                                else if (sp == CELL_FILL180 && tilefillet[tx][ty])
                                {
                                        byte ff = tilefillet[tx][ty];
                                        long rx = adj_xint - ((long)tx << TILESHIFT);
                                        long ry = adj_yint - ((long)ty << TILESHIFT);
                                        if ((ff == (FILLET_NW | FILLET_NE) && ry < 0x8000L) ||
                                            (ff == (FILLET_SW | FILLET_SE) && ry >= 0x8000L) ||
                                            (ff == (FILLET_NW | FILLET_SW) && rx < 0x8000L) ||
                                            (ff == (FILLET_NE | FILLET_SE) && rx >= 0x8000L))
                                                is_niche_back = true;
                                }
                        }
                }
                if (opt_arc && opt_high_ceil && (is_niche_back || (!(tilehit & 0x40) && arch_niche_dir == 1 && arch_niche_ceilz > cur_ceilz)))
                {
                        int arch_u = (texture >> 6) & 63;
                        if (tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                            tileheight[tx][ty].special == CELL_FILL180)
                        {
                                byte ff = tilefillet[tx][ty];
                                arch_u = (ff == (FILLET_NW | FILLET_NE) || ff == (FILLET_SW | FILLET_SE))
                                         ? (int)((adj_xint >> 10) & 63)
                                         : (int)((adj_yint >> 10) & 63);
                        }
                        wall_top = cur_ceilz + arch_offset[arch_u];
                        if (arch_niche_ceilz > cur_ceilz && wall_top > arch_niche_ceilz)
                                wall_top = arch_niche_ceilz;
                }
                col_shade_level = CalcCornerShadeLevel(
                        tx, ty, old_yint & 0xffffL, adj_yint & 0xffffL,
                        (xtilestep == -1) ? FILLET_NW : FILLET_NE,
                        (xtilestep == -1) ? FILLET_SW : FILLET_SE,
                        true);
                if (!is_door_jamb)
                {
                        if (col_blend_level == 0)
                                col_blend_level = CalcFilletBlendLevel(
                                        tx, ty, adj_yint & 0xffffL,
                                        (xtilestep == -1) ? FILLET_NW : FILLET_NE,
                                        (xtilestep == -1) ? FILLET_SW : FILLET_SE);
                        if (col_blend_level == 0 &&
                            IsBevel90Hit(xtile, ty, old_yint & 0xffffL,
                                         (xtilestep == -1) ? FILLET_NE : FILLET_NW,
                                         (xtilestep == -1) ? FILLET_SE : FILLET_SW))
                                col_blend_level = 4;
                        if (col_blend_level > 0)
                        {
                                if (tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                                    (tileheight[tx][ty].special == CELL_FILL90 ||
                                     tileheight[tx][ty].special == CELL_FULL90))
                                {
                                        int tc = (texture >> 6) & 63;
                                        if (tc < 3) tc = 3;
                                        else if (tc > 60) tc = 60;
                                        texture = tc << 6;
                                }
                                col_blend_tex = Pages + (other_pic << 12) + texture;
                        }
                }
                col_dark_room = IsCellDark(tx, ty);
                if (col_blend_level > 0 || pillar_other_pic >= 0 ||
                    (tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                     (tileheight[tx][ty].special == CELL_FULL90 ||
                      tileheight[tx][ty].special == CELL_FILL90 ||
                      tileheight[tx][ty].special == CELL_FILL180 ||
                      tileheight[tx][ty].special == CELL_QUARTERCOL)))
                        col_dbg_face = DBG_EDGE_CURVE;
                else
                        col_dbg_face = (xtilestep == -1) ? DBG_WALL_E : DBG_WALL_W;
                if (tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                    (tileheight[tx][ty].flags & TH_SLOPE_CEIL))
                        col_z_tex_shift = GetPointTileFloorZ(tx, ty, adj_xint, adj_yint);
                DrawWallSlice(pixx, cur_floorz, wall_top, wh, Pages+(wallpic<<12)+texture, col_ytop, col_ybot);
                col_z_tex_shift = 0;
                col_dbg_face = -1;
                col_dark_room = false;
                col_shade_level = -1;
                col_blend_level = 0;
                col_blend_tex = NULL;
        }
}


/*
====================
=
= HitHorizWall
=
= tilehit bit 7 is 0, because it's not a door tile
= if bit 6 is 1 and the adjacent tile is a door tile, use door side pic
=
====================
*/

void HitHorizWall (void)
{
        int wallpic;
        int texture;
        int wh;
        int tx, ty;
        int pillar_other_pic = -1;
        long old_xint, old_yint, adj_xint, adj_yint;

        texture = ((xintercept+texdelta)>>4)&0xfc0;
        if (ytilestep == -1)
                yintercept += TILEGLOBAL;
        else
                texture = 0xfc0-texture;

        if (tilehit & 0x40)
        {                                                               // check for adjacent doors
                xtile = (short)(xintercept>>TILESHIFT);
                if ( tilemap[xtile][ytile-ytilestep]&0x80)
                {
                        if (tileheight[xtile][ytile-ytilestep].special == CELL_DOOR_SWING)
                        {
                                int dw = tileheight[xtile][ytile-ytilestep].archtex;
                                wallpic = horizwall[(dw > 0) ? dw : 1];
                        }
                        else
                                wallpic = DOORWALL+2;
                }
                else
                        wallpic = horizwall[tilehit & ~0x40];
        }
        else
                wallpic = horizwall[tilehit];

        old_xint = xintercept;
        old_yint = yintercept;
        tx = (int)(xintercept >> TILESHIFT);
        ty = ytile - ytilestep;
        if (opt_edge_control && tx >= 0 && tx < mapwidth && ytile >= 0 && ytile < mapheight &&
            tileheight[tx][ytile].special == CELL_PILLAR)
        {
                long ox, oy;
                if (PillarRayTest(tx, ytile, xintercept, yintercept, &ox, &oy))
                {
                        xintercept = ox;
                        yintercept = oy;
                        ApplyPillarTex(tx, ytile, ox, oy, &wallpic, &pillar_other_pic, &texture);
                }
        }
        else if (opt_edge_control)
                ApplyEdgeControlHoriz(tx, ty, tx, ytile);

        wh = CalcHeight();
        adj_xint = xintercept;
        adj_yint = yintercept;
        xintercept = old_xint;
        yintercept = old_yint;
        if (!hit_door_arch)
                wallheight[pixx] = wh;

        {
                short wall_top = cur_ceilz;
                boolean is_niche_back = false;
                boolean is_door_jamb = ((tilehit & 0x40) && (tilemap[xtile][ytile - ytilestep] & 0x80));
                int other_pic = (pillar_other_pic >= 0) ? pillar_other_pic : vertwall[tilehit & ~0x40];
                if (tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                    (tileheight[tx][ty].flags & TH_SLOPE_CEIL))
                        wall_top = GetPointTileCeilZ(tx, ty, adj_xint, adj_yint);
                if (!is_door_jamb)
                        ApplyBisectorWallTex(tx, ty, adj_xint, adj_yint, false, &wallpic, &other_pic, &texture);
                if (!is_door_jamb && tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight)
                {
                        byte sp = tileheight[tx][ty].special;
                        if (sp == CELL_NICCHIA || sp == CELL_FILL180)
                        {
                                int opp_y = ty - ytilestep;
                                if (opp_y >= 0 && opp_y < mapheight &&
                                    (tilemap[tx][opp_y] == 0 || (tilemap[tx][opp_y] & 0x80)))
                                        is_niche_back = true;
                                else if (sp == CELL_FILL180 && tilefillet[tx][ty])
                                {
                                        byte ff = tilefillet[tx][ty];
                                        long rx = adj_xint - ((long)tx << TILESHIFT);
                                        long ry = adj_yint - ((long)ty << TILESHIFT);
                                        if ((ff == (FILLET_NW | FILLET_NE) && ry < 0x8000L) ||
                                            (ff == (FILLET_SW | FILLET_SE) && ry >= 0x8000L) ||
                                            (ff == (FILLET_NW | FILLET_SW) && rx < 0x8000L) ||
                                            (ff == (FILLET_NE | FILLET_SE) && rx >= 0x8000L))
                                                is_niche_back = true;
                                }
                        }
                }
                if (opt_arc && opt_high_ceil && (is_niche_back || (!(tilehit & 0x40) && arch_niche_dir == 2 && arch_niche_ceilz > cur_ceilz)))
                {
                        int arch_u = (texture >> 6) & 63;
                        if (tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                            tileheight[tx][ty].special == CELL_FILL180)
                        {
                                byte ff = tilefillet[tx][ty];
                                arch_u = (ff == (FILLET_NW | FILLET_NE) || ff == (FILLET_SW | FILLET_SE))
                                         ? (int)((adj_xint >> 10) & 63)
                                         : (int)((adj_yint >> 10) & 63);
                        }
                        wall_top = cur_ceilz + arch_offset[arch_u];
                        if (arch_niche_ceilz > cur_ceilz && wall_top > arch_niche_ceilz)
                                wall_top = arch_niche_ceilz;
                }
                col_shade_level = CalcCornerShadeLevel(
                        tx, ty, old_xint & 0xffffL, adj_xint & 0xffffL,
                        (ytilestep == -1) ? FILLET_NW : FILLET_SW,
                        (ytilestep == -1) ? FILLET_NE : FILLET_SE,
                        false);
                if (!is_door_jamb)
                {
                        if (col_blend_level == 0)
                                col_blend_level = CalcFilletBlendLevel(
                                        tx, ty, adj_xint & 0xffffL,
                                        (ytilestep == -1) ? FILLET_NW : FILLET_SW,
                                        (ytilestep == -1) ? FILLET_NE : FILLET_SE);
                        if (col_blend_level == 0 &&
                            IsBevel90Hit(tx, ytile, old_xint & 0xffffL,
                                         (ytilestep == -1) ? FILLET_SW : FILLET_NW,
                                         (ytilestep == -1) ? FILLET_SE : FILLET_NE))
                                col_blend_level = 4;
                        if (col_blend_level > 0)
                        {
                                if (tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                                    (tileheight[tx][ty].special == CELL_FILL90 ||
                                     tileheight[tx][ty].special == CELL_FULL90))
                                {
                                        int tc = (texture >> 6) & 63;
                                        if (tc < 3) tc = 3;
                                        else if (tc > 60) tc = 60;
                                        texture = tc << 6;
                                }
                                col_blend_tex = Pages + (other_pic << 12) + texture;
                        }
                }
                col_dark_room = IsCellDark(tx, ty);
                if (col_blend_level > 0 || pillar_other_pic >= 0 ||
                    (tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                     (tileheight[tx][ty].special == CELL_FULL90 ||
                      tileheight[tx][ty].special == CELL_FILL90 ||
                      tileheight[tx][ty].special == CELL_FILL180 ||
                      tileheight[tx][ty].special == CELL_QUARTERCOL)))
                        col_dbg_face = DBG_EDGE_CURVE;
                else
                        col_dbg_face = (ytilestep == -1) ? DBG_WALL_S : DBG_WALL_N;
                if (tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                    (tileheight[tx][ty].flags & TH_SLOPE_CEIL))
                        col_z_tex_shift = GetPointTileFloorZ(tx, ty, adj_xint, adj_yint);
                DrawWallSlice(pixx, cur_floorz, wall_top, wh, Pages+(wallpic<<12)+texture, col_ytop, col_ybot);
                col_z_tex_shift = 0;
                col_dbg_face = -1;
                col_dark_room = false;
                col_shade_level = -1;
                col_blend_level = 0;
                col_blend_tex = NULL;
        }
}

//==========================================================================

static boolean DoorSwingRayTestDir (int cur_tx, int cur_ty, int doornum, long entry_x, long entry_y,
                                    double rx, double ry,
                                    long *out_x, long *out_y, int *out_tex_u, boolean *out_use_vert_shade)
{
        int dtx = doorobjlist[doornum].tilex;
        int dty = doorobjlist[doornum].tiley;
        byte edge = dooredge[doornum];
        int sdir = doorswingdir[doornum] ? (int)doorswingdir[doornum] : ((edge == 0) ? -1 : 1);
        double edge_ofs = (edge == 0) ? 1024.0 : 64512.0;
        double theta, cs, sn, hx, hy, lx, ly, px, py, denom, t, u;
        long hit_x, hit_y;
        theta = ((double)doorposition[doornum] / 65535.0) * (3.14159265358979323846 * 0.5);
        cs = cos(theta);
        sn = sin(theta);
        if (doorobjlist[doornum].vertical)
        {
                hx = (double)((long)dtx << TILESHIFT) + edge_ofs;
                hy = (double)((long)dty << TILESHIFT) + 64512.0;
                lx = (double)sdir * 63488.0 * sn;
                ly = -63488.0 * cs;
                *out_use_vert_shade = (cs >= sn);
        }
        else
        {
                hx = (double)((long)dtx << TILESHIFT) + 64512.0;
                hy = (double)((long)dty << TILESHIFT) + edge_ofs;
                lx = -63488.0 * cs;
                ly = (double)sdir * 63488.0 * sn;
                *out_use_vert_shade = (sn > cs);
        }
        px = (double)entry_x;
        py = (double)entry_y;
        denom = rx * ly - ry * lx;
        if (denom > -1e-3 && denom < 1e-3)
                return false;
        t = ((hx - px) * ly - (hy - py) * lx) / denom;
        u = ((hx - px) * ry - (hy - py) * rx) / denom;
        if (t < -0.001 || u < 0.0 || u > 1.0)
                return false;
        hit_x = (long)(hx + u * lx + 0.5);
        hit_y = (long)(hy + u * ly + 0.5);
        if ((int)(hit_x >> TILESHIFT) != cur_tx || (int)(hit_y >> TILESHIFT) != cur_ty)
                return false;
        *out_x = hit_x;
        *out_y = hit_y;
        *out_tex_u = (int)(u * 63.999);
        return true;
}

static boolean DoorSwingRayTest (int cur_tx, int cur_ty, int doornum, long entry_x, long entry_y,
                                 long *out_x, long *out_y, int *out_tex_u, boolean *out_use_vert_shade)
{
        double rx = (double)(entry_x - viewx);
        double ry = (double)(entry_y - viewy);
        if (rx == 0.0 && ry == 0.0)
        {
                rx = (double)xtilestep * 65536.0;
                ry = (double)ystep;
        }
        return DoorSwingRayTestDir(cur_tx, cur_ty, doornum, entry_x, entry_y, rx, ry,
                                   out_x, out_y, out_tex_u, out_use_vert_shade);
}

static boolean DrawSwingDoorSlice (int doornum, int prev_x, int prev_y,
                                   long hit_x, long hit_y, int tex_u, boolean use_vert_shade)
{
        long old_x = xintercept, old_y = yintercept;
        int wh, wood_pic, texture, y_top_door;
        int dtx = doorobjlist[doornum].tilex;
        int dty = doorobjlist[doornum].tiley;
        short d_floorz = tileheight[dtx][dty].floorz;
        short d_top = opt_high_ceil ? tileheight[dtx][dty].ceilz : TILE_UNIT_HEIGHT;
        xintercept = hit_x;
        yintercept = hit_y;
        wh = CalcHeight();
        xintercept = old_x;
        yintercept = old_y;
        if (opt_arc && opt_high_ceil && (tileheight[dtx][dty].flags & TH_ARCH_CUTOUT))
                d_top += arch_offset[tex_u & 63];
        else if (d_top > cur_ceilz)
                d_top = cur_ceilz;
        wood_pic = use_vert_shade ? vertwall[12] : horizwall[12];
        texture = (tex_u & 63) << 6;
        col_dark_room = IsCellDark(prev_x, prev_y);
        col_z_tex_double = true;
        col_skip_ceil_span = (d_top < cur_ceilz);
        DrawWallSlice(pixx, d_floorz, d_top, wh, Pages + (wood_pic << 12) + texture, col_ytop, col_ybot);
        col_skip_ceil_span = false;
        col_z_tex_double = false;
        col_dark_room = false;
        y_top_door = horiz_y - (int)(((long)(d_top - cur_viewz) * (long)wh) / 256L);
        if (y_top_door <= col_ytop)
        {
                wallheight[pixx] = wh;
                return true;
        }
        if (y_top_door - 1 < col_ybot)
                col_ybot = y_top_door - 1;
        col_botdoor_wh[pixx] = wh;
        col_botdoor_y[pixx] = (short)((y_top_door > viewheight) ? viewheight : y_top_door);
        return (col_ytop > col_ybot);
}

static byte doortop_rot_tex[8][4096];
static byte doortop_rot_valid[8];

static byte *GetRotatedDoorTex (int doorpage, int tex_col_u)
{
        int idx = doorpage - DOORWALL;
        if (idx < 0 || idx >= 8)
                return Pages + (doorpage << 12) + ((tex_col_u & 63) << 6);
        if (!doortop_rot_valid[idx])
        {
                byte *src = Pages + (doorpage << 12);
                int u, r;
                for (u = 0; u < 64; u++)
                        for (r = 0; r < 64; r++)
                                doortop_rot_tex[idx][(u << 6) + r] = src[((63 - r) << 6) + u];
                doortop_rot_valid[idx] = 1;
        }
        return &doortop_rot_tex[idx][(tex_col_u & 63) << 6];
}

static void DrawDoorLeafSlice (byte dsp, int doorpage, int texture,
                               int door_bot, int door_top, int wh, int lift)
{
        if (dsp == CELL_ARCHWAY && door_top > TILE_UNIT_HEIGHT)
        {
                col_z_tex_shift = 0;
                col_mirror_top = true;
                DrawWallSlice(pixx, TILE_UNIT_HEIGHT, door_top, wh,
                              GetRotatedDoorTex(doorpage, (texture >> 6) & 63), col_ytop, col_ybot);
                col_mirror_top = false;
                if (door_bot < TILE_UNIT_HEIGHT)
                        DrawWallSlice(pixx, door_bot, TILE_UNIT_HEIGHT, wh,
                                      Pages + (doorpage << 12) + texture, col_ytop, col_ybot);
        }
        else
        {
                byte *slice_tex = (dsp == CELL_DOOR_TOP)
                                  ? GetRotatedDoorTex(doorpage, (texture >> 6) & 63)
                                  : (Pages + (doorpage << 12) + texture);
                col_z_tex_shift = lift;
                col_mirror_top = (dsp == CELL_DOOR_TOP || dsp == CELL_DOOR_SPLIT);
                col_skip_floor_span = (lift > 0);
                DrawWallSlice(pixx, door_bot, door_top, wh, slice_tex, col_ytop, col_ybot);
                col_skip_floor_span = false;
                col_mirror_top = false;
                col_z_tex_shift = 0;
        }
}

/*
====================
=
= HitHorizDoor
=
====================
*/

int HitHorizDoor (void)
{
        int doorpage;
        int doornum;
        int texture;
        int wh;
        int dtx = (int)(xintercept >> TILESHIFT);
        byte dsp = (dtx >= 0 && dtx < mapwidth && ytile >= 0 && ytile < mapheight)
                   ? tileheight[dtx][ytile].special : (byte)CELL_ARCHWAY;

        doornum = tilehit&0x7f;
        if (dsp == CELL_DOOR_SPLIT)
        {
                word half_open = doorposition[doornum] >> 1;
                word u = (word)xintercept;
                word u_tex = (u < 0x8000u) ? (word)(u + half_open) : (word)(u - half_open);
                u_tex = (word)(u_tex + 0x8000u);
                texture = (u_tex >> 4) & 0xfc0;
        }
        else if (dsp == CELL_DOOR_TOP || dsp == CELL_DOOR_SWING)
                texture = (xintercept >> 4) & 0xfc0;
        else
                texture = ((xintercept-doorposition[doornum])>>4)&0xfc0;
        wh = CalcHeight();
        if (!hit_door_arch && !(dsp == CELL_DOOR_TOP && doorposition[doornum] > 0))
                wallheight[pixx] = wh;

        if (dsp == CELL_DOOR_SWING)
                doorpage = horizwall[12];
        else switch(doorobjlist[doornum].lock)
        {
                case dr_normal:
                        doorpage = DOORWALL;
                        break;
                case dr_lock1:
                case dr_lock2:
                case dr_lock3:
                case dr_lock4:
                        doorpage = DOORWALL+6;
                        break;
                case dr_elevator:
                        doorpage = DOORWALL+4;
                        break;
                default:
                        doorpage = DOORWALL;
                        break;
        }

        {
                int door_top = cur_ceilz;
                int door_bot = cur_floorz;
                int lift = 0;
                if (opt_arc && opt_high_ceil && dtx >= 0 && dtx < mapwidth && ytile >= 0 && ytile < mapheight &&
                    (tileheight[dtx][ytile].flags & TH_ARCH_CUTOUT))
                {
                        int u = (int)((xintercept >> 10) & 63);
                        door_top = cur_ceilz + arch_offset[u];
                }
                if (dsp == CELL_DOOR_TOP)
                {
                        lift = (int)(((long)(doorposition[doornum] + 1L) * (long)TILE_UNIT_HEIGHT) >> 16);
                        door_bot = cur_floorz + lift;
                }
                col_dark_room = IsCellDark(dtx, ytile - ytilestep);
                DrawDoorLeafSlice(dsp, doorpage, texture, door_bot, door_top, wh, lift);
                col_dark_room = false;
                if (lift > 0)
                {
                        int y_bot_door = horiz_y - (int)(((long)(door_bot - cur_viewz) * (long)wh) / 256L);
                        if (y_bot_door > col_ytop)
                                col_ytop = y_bot_door;
                        col_topdoor_wh[pixx] = wh;
                        col_topdoor_y[pixx] = (short)((y_bot_door < 0) ? 0 : y_bot_door);
                }
        }
        return wh;
}

//==========================================================================

/*
====================
=
= HitVertDoor
=
====================
*/

int HitVertDoor (void)
{
        int doorpage;
        int doornum;
        int texture;
        int wh;
        int dty = (int)(yintercept >> TILESHIFT);
        byte dsp = (xtile >= 0 && xtile < mapwidth && dty >= 0 && dty < mapheight)
                   ? tileheight[xtile][dty].special : (byte)CELL_ARCHWAY;

        doornum = tilehit&0x7f;
        if (dsp == CELL_DOOR_SPLIT)
        {
                word half_open = doorposition[doornum] >> 1;
                word u = (word)yintercept;
                word u_tex = (u < 0x8000u) ? (word)(u + half_open) : (word)(u - half_open);
                u_tex = (word)(u_tex + 0x8000u);
                texture = (u_tex >> 4) & 0xfc0;
        }
        else if (dsp == CELL_DOOR_TOP || dsp == CELL_DOOR_SWING)
                texture = (yintercept >> 4) & 0xfc0;
        else
                texture = ((yintercept-doorposition[doornum])>>4)&0xfc0;
        wh = CalcHeight();
        if (!hit_door_arch && !(dsp == CELL_DOOR_TOP && doorposition[doornum] > 0))
                wallheight[pixx] = wh;

        if (dsp == CELL_DOOR_SWING)
                doorpage = vertwall[12];
        else switch(doorobjlist[doornum].lock)
        {
                case dr_normal:
                        doorpage = DOORWALL+1;
                        break;
                case dr_lock1:
                case dr_lock2:
                case dr_lock3:
                case dr_lock4:
                        doorpage = DOORWALL+7;
                        break;
                case dr_elevator:
                        doorpage = DOORWALL+5;
                        break;
                default:
                        doorpage = DOORWALL+1;
                        break;
        }

        {
                int door_top = cur_ceilz;
                int door_bot = cur_floorz;
                int lift = 0;
                if (opt_arc && opt_high_ceil && xtile >= 0 && xtile < mapwidth && dty >= 0 && dty < mapheight &&
                    (tileheight[xtile][dty].flags & TH_ARCH_CUTOUT))
                {
                        int u = (int)((yintercept >> 10) & 63);
                        door_top = cur_ceilz + arch_offset[u];
                }
                if (dsp == CELL_DOOR_TOP)
                {
                        lift = (int)(((long)(doorposition[doornum] + 1L) * (long)TILE_UNIT_HEIGHT) >> 16);
                        door_bot = cur_floorz + lift;
                }
                col_dark_room = IsCellDark(xtile - xtilestep, dty);
                DrawDoorLeafSlice(dsp, doorpage, texture, door_bot, door_top, wh, lift);
                col_dark_room = false;
                if (lift > 0)
                {
                        int y_bot_door = horiz_y - (int)(((long)(door_bot - cur_viewz) * (long)wh) / 256L);
                        if (y_bot_door > col_ytop)
                                col_ytop = y_bot_door;
                        col_topdoor_wh[pixx] = wh;
                        col_topdoor_y[pixx] = (short)((y_bot_door < 0) ? 0 : y_bot_door);
                }
        }
        return wh;
}

//==========================================================================


/*
====================
=
= HitHorizPWall
=
= A pushable wall in action has been hit
=
====================
*/

void HitHorizPWall (void)
{
        int wallpic;
        int texture,offset,wh;

        texture = (xintercept>>4)&0xfc0;
        offset = pwallpos<<10;
        if (ytilestep == -1)
                yintercept += TILEGLOBAL-offset;
        else
        {
                texture = 0xfc0-texture;
                yintercept += offset;
        }
        
        wh = CalcHeight();
        if (!hit_door_arch)
                wallheight[pixx] = wh;
        wallpic = horizwall[pwalltile&63];
        {
                short wall_top = cur_ceilz;
                if (arch_niche_dir == 2 && arch_niche_ceilz > cur_ceilz)
                {
                        wall_top = cur_ceilz + arch_offset[(texture >> 6) & 63];
                        if (wall_top > arch_niche_ceilz)
                                wall_top = arch_niche_ceilz;
                }
                col_dark_room = IsCellDark((int)(xintercept >> TILESHIFT), ytile - ytilestep);
                DrawWallSlice(pixx, cur_floorz, wall_top, wh, Pages+(wallpic<<12)+texture, col_ytop, col_ybot);
                col_dark_room = false;
        }
}

/*
====================
=
= HitVertPWall
=
= A pushable wall in action has been hit
=
====================
*/

void HitVertPWall (void)
{
        int wallpic;
        int texture,offset,wh;

        texture = (yintercept>>4)&0xfc0;
        offset = pwallpos<<10;
        if (xtilestep == -1)
        {
                xintercept += TILEGLOBAL-offset;
                texture = 0xfc0-texture;
        }
        else
                xintercept += offset;
                
        wh = CalcHeight();
        if (!hit_door_arch)
                wallheight[pixx] = wh;
        wallpic = vertwall[pwalltile&63];
        {
                short wall_top = cur_ceilz;
                if (arch_niche_dir == 1 && arch_niche_ceilz > cur_ceilz)
                {
                        wall_top = cur_ceilz + arch_offset[(texture >> 6) & 63];
                        if (wall_top > arch_niche_ceilz)
                                wall_top = arch_niche_ceilz;
                }
                col_dark_room = IsCellDark(xtile - xtilestep, (int)(yintercept >> TILESHIFT));
                DrawWallSlice(pixx, cur_floorz, wall_top, wh, Pages+(wallpic<<12)+texture, col_ytop, col_ybot);
                col_dark_room = false;
        }
}

#define HitHorizBorder HitHorizWall
#define HitVertBorder HitVertWall

//==========================================================================

unsigned vgaCeiling[]=
{
#ifndef SPEAR
 0x1d1d,0x1d1d,0x1d1d,0x1d1d,0x1d1d,0x1d1d,0x1d1d,0x1d1d,0x1d1d,0xbfbf,
 0x4e4e,0x4e4e,0x4e4e,0x1d1d,0x8d8d,0x4e4e,0x1d1d,0x2d2d,0x1d1d,0x8d8d,
 0x1d1d,0x1d1d,0x1d1d,0x1d1d,0x1d1d,0x2d2d,0xdddd,0x1d1d,0x1d1d,0x9898,

 0x1d1d,0x9d9d,0x2d2d,0xdddd,0xdddd,0x9d9d,0x2d2d,0x4d4d,0x1d1d,0xdddd,
 0x7d7d,0x1d1d,0x2d2d,0x2d2d,0xdddd,0xd7d7,0x1d1d,0x1d1d,0x1d1d,0x2d2d,
 0x1d1d,0x1d1d,0x1d1d,0x1d1d,0xdddd,0xdddd,0x7d7d,0xdddd,0xdddd,0xdddd
#else
 0x6f6f,0x4f4f,0x1d1d,0xdede,0xdfdf,0x2e2e,0x7f7f,0x9e9e,0xaeae,0x7f7f,
 0x1d1d,0xdede,0xdfdf,0xdede,0xdfdf,0xdede,0xe1e1,0xdcdc,0x2e2e,0x1d1d,0xdcdc
#endif
};

/*
=====================
=
= VGAClearScreen
=
=====================
*/

extern unsigned char gamepal[];

static byte ceil_row_col[MAXSCANLINES];
static byte floor_row_col[MAXSCANLINES];
static int  shade_cached_ceil = -1;
static int  shade_cached_vh   = -1;
static boolean shade_cached_dark = false;

static byte FindClosestPaletteColor(int r, int g, int b)
{
        int i, dr, dg, db, dist;
        int best_dist = 0x7fffffff;
        byte best = 0;

        for (i = 0; i < 256; i++)
        {
                dr = r - (int)gamepal[i * 3];
                dg = g - (int)gamepal[i * 3 + 1];
                db = b - (int)gamepal[i * 3 + 2];
                dist = dr * dr + dg * dg + db * db;
                if (dist < best_dist)
                {
                        best_dist = dist;
                        best = (byte)i;
                }
        }
        return best;
}

static void BuildDbgCols(void)
{
        dbg_col[DBG_WALL_N]       = FindClosestPaletteColor(10, 48, 56);
        dbg_col[DBG_WALL_S]       = FindClosestPaletteColor(14, 24, 58);
        dbg_col[DBG_WALL_W]       = FindClosestPaletteColor(14, 54, 18);
        dbg_col[DBG_WALL_E]       = FindClosestPaletteColor( 8, 38, 22);
        dbg_col[DBG_EDGE_CURVE]   = FindClosestPaletteColor(58, 52, 12);
        dbg_col[DBG_ARCH_VAULT]   = FindClosestPaletteColor(54, 16, 48);
        dbg_col[DBG_ARCH_LUNETTE] = FindClosestPaletteColor(38, 12, 54);
        dbg_col[DBG_ROOM_VAULT]   = FindClosestPaletteColor(58, 32,  8);
        dbg_col[DBG_STAIR]        = FindClosestPaletteColor(56, 12, 12);
        dbg_col[DBG_SLOPE]        = FindClosestPaletteColor(58, 20, 32);
        dbg_col[DBG_FLOOR_0]      = FindClosestPaletteColor(34, 34, 16);
        dbg_col[DBG_FLOOR_LOW]    = FindClosestPaletteColor(10, 32, 30);
        dbg_col[DBG_FLOOR_HIGH]   = FindClosestPaletteColor(48, 40, 24);
        dbg_col[DBG_CEIL_1]       = FindClosestPaletteColor(22, 30, 46);
        dbg_col[DBG_CEIL_2]       = FindClosestPaletteColor(18, 18, 40);
        dbg_col[DBG_SKY]          = FindClosestPaletteColor( 4,  8, 24);
        dbg_col[DBG_DOOR]         = FindClosestPaletteColor(44, 18, 10);
        dbg_cols_built = true;
}

#define SKY_W 512
#define SKY_H 128
static byte sky_tex[SKY_H][SKY_W];
static byte sky_u_lut[MAXVIEWWIDTH];
static byte sky_flat_col = 0;
static boolean sky_tex_built = false;

static void BuildSkyTex(void)
{
        static const int bayer4[4][4] = {
                {  0,  8,  2, 10 },
                { 12,  4, 14,  6 },
                {  3, 11,  1,  9 },
                { 15,  7, 13,  5 }
        };
        byte sky_ramp[32];
        byte moon_ramp[16];
        byte star_bright, star_dim, moon_mare;
        int i, u, v;
        unsigned long rng = 0x5A17C391UL;

        for (i = 0; i < 32; i++)
        {
                int r = 1 + (i * 11) / 31;
                int g = 2 + (i * 15) / 31;
                int b = 7 + (i * 23) / 31;
                sky_ramp[i] = FindClosestPaletteColor(r, g, b);
        }
        for (i = 0; i < 16; i++)
        {
                int r = 12 + (i * 44) / 15;
                int g = 16 + (i * 41) / 15;
                int b = 26 + (i * 34) / 15;
                moon_ramp[i] = FindClosestPaletteColor(r, g, b);
        }
        star_bright = FindClosestPaletteColor(54, 56, 61);
        star_dim = FindClosestPaletteColor(28, 34, 48);
        moon_mare = FindClosestPaletteColor(38, 40, 48);
        sky_flat_col = FindClosestPaletteColor(4, 7, 18);

        for (v = 0; v < SKY_H; v++)
        {
                double fv = (double)v / (double)(SKY_H - 1);
                double base_lvl = 1.0 + fv * fv * 16.0;
                for (u = 0; u < SKY_W; u++)
                {
                        double ang = (double)u * (2.0 * 3.14159265 / (double)SKY_W);
                        double c1 = sin(ang * 3.0 + fv * 4.5);
                        double c2 = sin(ang * 7.0 - fv * 7.0 + 1.1);
                        double c3 = cos(ang * 13.0 + fv * 11.0);
                        double cloud = 0.5 + 0.25 * c1 + 0.16 * c2 + 0.09 * c3;
                        double dither = ((double)bayer4[v & 3][u & 3] - 7.5) / 16.0;
                        double lvl = base_lvl + cloud * 12.0;
                        int du_m, dv_m, m_d2;

                        if (lvl < 0.0) lvl = 0.0;
                        if (lvl > 30.9) lvl = 30.9;
                        {
                                int idx = (int)(lvl + dither * 0.85);
                                if (idx < 0) idx = 0;
                                if (idx > 31) idx = 31;
                                sky_tex[v][u] = sky_ramp[idx];
                        }

                        // Deterministic stars in upper night sky
                        if (v < 90 && cloud < 0.58)
                        {
                                rng = rng * 1664525UL + 1013904223UL;
                                if ((rng & 511UL) == 0UL)
                                        sky_tex[v][u] = star_bright;
                                else if ((rng & 255UL) == 1UL)
                                        sky_tex[v][u] = star_dim;
                        }

                        // Glowing full moon + subtle craters + halo (centered near South courtyard view u=352)
                        du_m = u - 352;
                        if (du_m > 256) du_m -= 512;
                        if (du_m < -256) du_m += 512;
                        dv_m = v - 42;
                        m_d2 = (du_m * du_m) * 4 + dv_m * dv_m;
                        if (m_d2 <= 144)
                        {
                                // Moon disc
                                if (((du_m + 3) * (du_m + 3) * 4 + (dv_m + 2) * (dv_m + 2) < 18) ||
                                    ((du_m - 4) * (du_m - 4) * 4 + (dv_m - 3) * (dv_m - 3) < 14))
                                        sky_tex[v][u] = moon_mare;
                                else
                                {
                                        int m_idx = 15 - (m_d2 / 36);
                                        if (m_idx < 10) m_idx = 10;
                                        sky_tex[v][u] = moon_ramp[m_idx];
                                }
                        }
                        else if (m_d2 <= 529)
                        {
                                // Soft lunar halo
                                double halo = 1.0 - (double)(m_d2 - 144) / 385.0;
                                int h_idx = (int)(halo * 9.0 + dither * 0.7);
                                if (h_idx > 2)
                                        sky_tex[v][u] = moon_ramp[h_idx];
                        }
                }
        }
        sky_tex_built = true;
}

static void BuildTexAvgColors(void)
{
        int pg, max_pg;
        if (!Pages)
                return;
        max_pg = (PMSpriteStart < 512) ? PMSpriteStart : 512;
        for (pg = 0; pg < max_pg; pg++)
        {
                const byte *p = Pages + ((long)pg << 12);
                int sr = 0, sg = 0, sb = 0, u, r;
                for (u = 31; u <= 33; u++)
                {
                        for (r = 31; r <= 33; r++)
                        {
                                byte c = p[(u << 6) + r];
                                sr += (int)gamepal[c * 3];
                                sg += (int)gamepal[c * 3 + 1];
                                sb += (int)gamepal[c * 3 + 2];
                        }
                }
                tex_avg_color[pg] = FindClosestPaletteColor((sr + 4) / 9, (sg + 4) / 9, (sb + 4) / 9);
        }
        tex_avg_built = true;
}

static byte LookupTexAvgColor(const byte *tex)
{
        if (!tex_avg_built)
                BuildTexAvgColors();
        if (tex >= Pages && tex < Pages + ((long)PMSpriteStart << 12))
        {
                int pg = (int)((tex - Pages) >> 12);
                if (pg >= 0 && pg < 512)
                        return tex_avg_color[pg];
        }
        if (tex >= &doortop_rot_tex[0][0] && tex < &doortop_rot_tex[8][0])
        {
                int idx = (int)((tex - &doortop_rot_tex[0][0]) >> 12);
                int pg = DOORWALL + idx;
                if (pg >= 0 && pg < 512)
                        return tex_avg_color[pg];
        }
        return tex ? tex[32] : 0;
}

static void BuildWallShadeLUT(void)
{
        int s, i;
        for (s = 0; s < 8; s++)
        {
                double factor = 1.0 - ((double)(s + 1) / 8.0) * 0.55;
                for (i = 0; i < 256; i++)
                {
                        int r = (int)((double)gamepal[i * 3] * factor);
                        int g = (int)((double)gamepal[i * 3 + 1] * factor);
                        int b = (int)((double)gamepal[i * 3 + 2] * factor);
                        wall_shade_lut[s][i] = FindClosestPaletteColor(r, g, b);
                }
        }
        for (i = 0; i < 256; i++)
        {
                half_bright_lut[i] = FindClosestPaletteColor(
                        ((int)gamepal[i * 3] * 3) >> 2,
                        ((int)gamepal[i * 3 + 1] * 3) >> 2,
                        ((int)gamepal[i * 3 + 2] * 3) >> 2);
        }
        for (s = 0; s < 8; s++)
        {
                for (i = 0; i < 256; i++)
                        dark_wall_shade_lut[s][i] = half_bright_lut[wall_shade_lut[s][i]];
        }
        for (i = 0; i < 256; i++)
                ident_lut[i] = (byte)i;
        wall_shade_built = true;
}

static byte Blend50(byte c1, byte c2)
{
        byte res;
        PROF_SCOPE(PROF_BLEND50);
        if (c1 == c2)
                return c1;
        if (blend50_valid[c1][c2 >> 3] & (1 << (c2 & 7)))
                return blend50_lut[c1][c2];
        res = FindClosestPaletteColor(
                ((int)gamepal[c1 * 3]     + (int)gamepal[c2 * 3])     >> 1,
                ((int)gamepal[c1 * 3 + 1] + (int)gamepal[c2 * 3 + 1]) >> 1,
                ((int)gamepal[c1 * 3 + 2] + (int)gamepal[c2 * 3 + 2]) >> 1);
        blend50_lut[c1][c2] = res;
        blend50_lut[c2][c1] = res;
        blend50_valid[c1][c2 >> 3] |= (1 << (c2 & 7));
        blend50_valid[c2][c1 >> 3] |= (1 << (c1 & 7));
        return res;
}

static void BuildPlaneShadeTables(byte ceil_col, byte floor_col, boolean dark_room)
{
        int half_h = viewheight / 2;
        int y, dy;
        double room_scale = dark_room ? 0.75 : 1.0;
        int cr = gamepal[ceil_col * 3];
        int cg = gamepal[ceil_col * 3 + 1];
        int cb = gamepal[ceil_col * 3 + 2];
        int fr = gamepal[floor_col * 3];
        int fg = gamepal[floor_col * 3 + 1];
        int fb = gamepal[floor_col * 3 + 2];

        for (y = 0; y < half_h; y++)
        {
                double t, dither;
                dy = half_h - 1 - y;
                t = (double)(dy + 1) / (double)half_h;
                // Smooth perspective falloff with subtle row dither
                t = sqrt(t);
                dither = (y & 1) ? 0.03 : -0.03;
                t += dither;
                if (t < 0.0) t = 0.0;
                if (t > 1.0) t = 1.0;
                t *= room_scale;

                ceil_row_col[y] = FindClosestPaletteColor(
                        (int)(cr * t), (int)(cg * t), (int)(cb * t));
        }

        for (y = half_h; y < viewheight; y++)
        {
                double t, dither;
                dy = y - half_h;
                t = (double)(dy + 1) / (double)half_h;
                t = sqrt(t);
                dither = (y & 1) ? 0.03 : -0.03;
                t += dither;
                if (t < 0.0) t = 0.0;
                if (t > 1.0) t = 1.0;
                t *= room_scale;

                floor_row_col[y] = FindClosestPaletteColor(
                        (int)(fr * t), (int)(fg * t), (int)(fb * t));
        }

        shade_cached_ceil = ceil_col;
        shade_cached_vh = viewheight;
        shade_cached_dark = dark_room;
}

void VGAClearScreen (void)
{
        byte ceiling = (byte)(vgaCeiling[gamestate.episode*10+mapon] & 0xff);
        byte floor_col = 0x19;
        int row_bytes = viewwidth >> 2;
        int half_h = horiz_y;
        int base_half = viewheight >> 1;
        int y;
        byte *dst = vbuf;
        boolean dark_room = false;
        PROF_SCOPE(PROF_VGACLEAR);

        if (half_h < 0) half_h = 0;
        if (half_h > viewheight) half_h = viewheight;

        if (player && player->areanumber < NUMAREAS)
                dark_room = opt_room_light && !area_has_lamp[player->areanumber];

        VGAMAPMASK(15);

        if (!opt_planes)
        {
                if (!opt_floors)
                {
                        if (dark_room)
                        {
                                if (!wall_shade_built)
                                        BuildWallShadeLUT();
                                ceiling = half_bright_lut[ceiling];
                                floor_col = half_bright_lut[floor_col];
                        }
                        for (y = 0; y < half_h; y++)
                        {
                                memset(dst, ceiling, row_bytes);
                                dst += 80;
                        }
                        for (y = half_h; y < viewheight; y++)
                        {
                                memset(dst, floor_col, row_bytes);
                                dst += 80;
                        }
                }
                return;
        }

        if (!opt_floors)
        {
                if (shade_cached_ceil != (int)ceiling || shade_cached_vh != viewheight || shade_cached_dark != dark_room)
                        BuildPlaneShadeTables(ceiling, floor_col, dark_room);

                for (y = 0; y < half_h; y++)
                {
                        int sy = base_half - 1 - (half_h - 1 - y);
                        if (sy < 0) sy = 0;
                        memset(dst, ceil_row_col[sy], row_bytes);
                        dst += 80;
                }
                for (y = half_h; y < viewheight; y++)
                {
                        int sy = base_half + (y - half_h);
                        if (sy >= viewheight) sy = viewheight - 1;
                        memset(dst, floor_row_col[sy], row_bytes);
                        dst += 80;
                }
        }
}

static long unit_plane_dist16[MAXSCANLINES];
static long unit_plane_step1024[MAXSCANLINES];
static byte *eq_ceil_lit[MAXSCANLINES];
static byte *eq_ceil_dark[MAXSCANLINES];
static byte *eq_floor_lit[MAXSCANLINES];
static byte *eq_floor_dark[MAXSCANLINES];
static int plane_lut_vh = -1, plane_lut_vw = -1;
static long plane_lut_hn = -1, plane_lut_sc = -1;
static boolean plane_lut_opt = false;

static void BuildPlaneRowLUT(void)
{
        int half_h = viewheight >> 1;
        int shade_h = (half_h * 3) / 4;
        double dscale = (double)scale;
        int dy;

        if (!wall_shade_built)
                BuildWallShadeLUT();

        for (dy = 0; dy < viewheight; dy++)
        {
                double row_dy = (double)dy + 0.5;
                double udist = (double)heightnumerator / row_dy;
                unit_plane_dist16[dy] = (long)(udist * 16.0 + 0.5);
                unit_plane_step1024[dy] = (long)((udist / dscale) * 1024.0 + 0.5);

                eq_ceil_lit[dy] = wall_shade_lut[1];
                eq_ceil_dark[dy] = dark_wall_shade_lut[1];
                eq_floor_lit[dy] = NULL;
                eq_floor_dark[dy] = half_bright_lut;
                if (opt_planes && shade_h > 0 && dy < shade_h)
                {
                        int sc = (7 - (dy * 8) / shade_h) + 2;
                        int sf = 7 - (dy * 8) / shade_h;
                        if (sc < 1) sc = 1;
                        if (sc > 7) sc = 7;
                        if (sf < 0) sf = 0;
                        if (sf > 7) sf = 7;
                        eq_ceil_lit[dy] = wall_shade_lut[sc];
                        eq_ceil_dark[dy] = dark_wall_shade_lut[sc];
                        eq_floor_lit[dy] = wall_shade_lut[sf];
                        eq_floor_dark[dy] = dark_wall_shade_lut[sf];
                }
        }

        plane_lut_vh = viewheight;
        plane_lut_vw = viewwidth;
        plane_lut_hn = heightnumerator;
        plane_lut_sc = scale;
        plane_lut_opt = opt_planes;
}

static int IsCeilSpanUncov(int x, int y, int ci_req)
{
        int cnt = col_ceil_cnt[x];
        int k;
        for (k = 0; k < cnt; k++)
                if ((ci_req < 0 || col_ceil_ci[x][k] == (byte)ci_req) &&
                    y >= col_ceil_y0[x][k] && y <= col_ceil_y1[x][k])
                        return 1;
        return 0;
}

static int IsFloorSpanUncov(int x, int y, int fi_req)
{
        int cnt = col_floor_sp_cnt[x];
        int k;
        for (k = 0; k < cnt; k++)
                if ((fi_req < 0 || col_floor_sp_fi[x][k] == (byte)fi_req) &&
                    y >= col_floor_sp_y0[x][k] && y <= col_floor_sp_y1[x][k])
                        return 1;
        return 0;
}

#ifndef USE_ASM
static void DrawPlaneSpanC(byte *dst, int count, long wx, long wy,
                           long step4_x, long step4_y,
                           byte **area_ftex, const byte *area_dark,
                           byte *lit_slut, byte *dark_slut,
                           byte *cur_ftex, byte *cur_slut)
{
        int prev_tx = -1, prev_ty = -1;
        int xb;
        for (xb = 0; xb < count; xb++)
        {
                int tx = (int)(wx >> 16);
                int ty = (int)(wy >> 16);
                byte col;

                if (tx != prev_tx || ty != prev_ty)
                {
                        prev_tx = tx;
                        prev_ty = ty;
                        if ((unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight)
                        {
                                word atile = *(mapsegs[0] + (ty << mapshift) + tx);
                                if (atile >= AREATILE && atile < AREATILE + NUMAREAS)
                                {
                                        int a = atile - AREATILE;
                                        cur_ftex = area_ftex[a];
                                        cur_slut = area_dark[a] ? dark_slut : lit_slut;
                                }
                        }
                }

                col = cur_ftex[((wx >> 4) & 0xfc0) + ((wy >> 10) & 63)];
                if (cur_slut)
                        col = cur_slut[col];
                *dst++ = col;
                wx += step4_x;
                wy += step4_y;
        }
}
#endif

static void SetupPlaneScanlines(int is_ceil, int horiz,
                                int dz, int y_beg, int y_end, long base_x_off_fp,
                                long *out_wx0, long *out_wy0,
                                long *out_sx, long *out_sy,
                                long *out_s4x, long *out_s4y)
{
        int y;
        for (y = y_beg; y <= y_end; y++)
        {
                int dy = is_ceil ? (horiz - 1 - y) : (y - horiz);
                long rdist, s256, sx, sy;
                if (dy < 0) dy = 0;
                else if (dy >= viewheight) dy = viewheight - 1;
                rdist = ((long)dz * unit_plane_dist16[dy]) >> 4;
                s256 = ((long)dz * unit_plane_step1024[dy]) >> 2;
                sx = FixedMul(s256, viewsin) >> 8;
                sy = FixedMul(s256, viewcos) >> 8;
                out_sx[y] = sx;
                out_sy[y] = sy;
                out_s4x[y] = sx << 2;
                out_s4y[y] = sy << 2;
                out_wx0[y] = viewx + FixedMul(rdist, viewcos) + FixedMul(base_x_off_fp, sx);
                out_wy0[y] = viewy - FixedMul(rdist, viewsin) + FixedMul(base_x_off_fp, sy);
        }
}

static void DrawSolidPlaneSpan(byte *dst, int count, long wx, long wy,
                               long step4_x, long step4_y,
                               const byte *area_avg, const byte *area_dark,
                               byte *lit_slut, byte *dark_slut,
                               byte cur_col, byte *cur_slut)
{
        int prev_tx = -1, prev_ty = -1;
        int xb;
        for (xb = 0; xb < count; xb++)
        {
                int tx = (int)(wx >> 16);
                int ty = (int)(wy >> 16);
                byte col;

                if (tx != prev_tx || ty != prev_ty)
                {
                        prev_tx = tx;
                        prev_ty = ty;
                        if ((unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight)
                        {
                                word atile = *(mapsegs[0] + (ty << mapshift) + tx);
                                if (atile >= AREATILE && atile < AREATILE + NUMAREAS)
                                {
                                        int a = atile - AREATILE;
                                        cur_col = area_avg[a];
                                        cur_slut = area_dark[a] ? dark_slut : lit_slut;
                                }
                        }
                }

                col = cur_col;
                if (cur_slut)
                        col = cur_slut[col];
                *dst++ = col;
                wx += step4_x;
                wy += step4_y;
        }
}

#ifdef USE_ASM
#define EMIT_PLANE_SPAN(dst_ptr, span_len, wx_val, wy_val) \
        do { \
                if (opt_notex == 1) \
                        memset((dst_ptr), cur_slut ? cur_slut[plane_dbg_col] : plane_dbg_col, (span_len)); \
                else if (opt_notex) \
                        DrawSolidPlaneSpan((dst_ptr), (span_len), (wx_val), (wy_val), step4_x, step4_y, \
                                           area_avg, area_dark, lit_slut, dark_slut, \
                                           area_avg[def_area], cur_slut); \
                else \
                        AsmDrawPlaneRow((dst_ptr), (span_len), (wx_val), (wy_val), step4_x, step4_y, mapsegs[0], \
                                        area_ftex, area_dark, \
                                        lit_slut ? lit_slut : ident_lut, dark_slut, \
                                        cur_ftex, cur_slut ? cur_slut : ident_lut); \
        } while(0)
#else
#define EMIT_PLANE_SPAN(dst_ptr, span_len, wx_val, wy_val) \
        do { \
                if (opt_notex == 1) \
                        memset((dst_ptr), cur_slut ? cur_slut[plane_dbg_col] : plane_dbg_col, (span_len)); \
                else if (opt_notex) \
                        DrawSolidPlaneSpan((dst_ptr), (span_len), (wx_val), (wy_val), step4_x, step4_y, \
                                           area_avg, area_dark, lit_slut, dark_slut, \
                                           area_avg[def_area], cur_slut); \
                else \
                        DrawPlaneSpanC((dst_ptr), (span_len), (wx_val), (wy_val), step4_x, step4_y, \
                                       area_ftex, area_dark, lit_slut, dark_slut, \
                                       cur_ftex, cur_slut); \
        } while(0)
#endif

static void DrawTexturedFloor(void)
{
        int half_h = horiz_y;
        int row_bytes = viewwidth >> 2;
        int half_w = viewwidth >> 1;
        int ceil_end_y = (span_max_ceil_y < half_h) ? span_max_ceil_y : (half_h - 1);
        int floor_beg_y = (span_min_floor_y >= half_h) ? span_min_floor_y : half_h;
        int y, p, a, px;
        int def_area = 0;
        byte *area_ftex[NUMAREAS];
        byte area_avg[NUMAREAS];
        byte area_dark[NUMAREAS];
        long base_x_off_fp;
        boolean any_sky = false;
        byte plane_dbg_col = 0;
        PROF_SCOPE(PROF_TEX_PLANES);

        if (!opt_floors)
                return;
        if (ceil_end_y < 0 && floor_beg_y >= viewheight)
                return;

        if (plane_lut_vh != viewheight || plane_lut_vw != viewwidth ||
            plane_lut_hn != heightnumerator || plane_lut_sc != scale ||
            plane_lut_opt != opt_planes)
                BuildPlaneRowLUT();

        if (opt_notex == 1 && !dbg_cols_built)
                BuildDbgCols();
        else if (opt_notex == 2 && !tex_avg_built)
                BuildTexAvgColors();

        if (player && player->areanumber < NUMAREAS)
                def_area = player->areanumber;

        for (a = 0; a < NUMAREAS; a++)
        {
                int ft = area_floor_tex[a];
                area_ftex[a] = Pages + (ft << 12);
                area_avg[a] = (opt_notex && ft >= 0 && ft < 512) ? tex_avg_color[ft] : 0;
                area_dark[a] = opt_room_light && !area_has_lamp[a];
        }

        base_x_off_fp = ((long)(-half_w) << 16) + 0x8000L;
        {
                static long row_cwx0[MAX_FRAME_PLANES][MAXSCANLINES], row_cwy0[MAX_FRAME_PLANES][MAXSCANLINES];
                static long row_csx[MAX_FRAME_PLANES][MAXSCANLINES], row_csy[MAX_FRAME_PLANES][MAXSCANLINES];
                static long row_cs4x[MAX_FRAME_PLANES][MAXSCANLINES], row_cs4y[MAX_FRAME_PLANES][MAXSCANLINES];
                static long row_fwx0[MAX_FRAME_PLANES][MAXSCANLINES], row_fwy0[MAX_FRAME_PLANES][MAXSCANLINES];
                static long row_fsx[MAX_FRAME_PLANES][MAXSCANLINES], row_fsy[MAX_FRAME_PLANES][MAXSCANLINES];
                static long row_fs4x[MAX_FRAME_PLANES][MAXSCANLINES], row_fs4y[MAX_FRAME_PLANES][MAXSCANLINES];
                int row_max_cy[MAX_FRAME_PLANES];
                int row_min_fy[MAX_FRAME_PLANES];
                int row_max_fy[MAX_FRAME_PLANES];
                int c_idx, f_idx;
                boolean multi_ci = (frame_ceil_cnt > 1);
                boolean multi_fi = (frame_floor_cnt > 1);

                if (ceil_end_y >= 0 && frame_ceil_cnt > 0)
                {
                        for (c_idx = 0; c_idx < frame_ceil_cnt; c_idx++)
                        {
                                int max_cy = (frame_ceil_max_y[c_idx] < half_h) ? frame_ceil_max_y[c_idx] : (half_h - 1);
                                boolean is_sky = (frame_ceil_z[c_idx] == SKY_PLANE_Z);
                                int dz = (int)frame_ceil_z[c_idx] - (int)cur_viewz;
                                row_max_cy[c_idx] = max_cy;
                                if (is_sky)
                                {
                                        if (max_cy >= 0)
                                                any_sky = true;
                                        else
                                                row_max_cy[c_idx] = -1;
                                }
                                else if (max_cy >= 0 && dz > 0)
                                        SetupPlaneScanlines(1, half_h, dz,
                                                            0, max_cy, base_x_off_fp,
                                                            row_cwx0[c_idx], row_cwy0[c_idx],
                                                            row_csx[c_idx], row_csy[c_idx],
                                                            row_cs4x[c_idx], row_cs4y[c_idx]);
                                else
                                        row_max_cy[c_idx] = -1;
                        }
                }
                if (any_sky)
                {
                        if (!sky_tex_built)
                                BuildSkyTex();
                        if (!opt_notex)
                        {
                                for (px = 0; px < viewwidth; px++)
                                {
                                        int ang = midangle + pixelangle[px];
                                        while (ang < 0) ang += FINEANGLES;
                                        while (ang >= FINEANGLES) ang -= FINEANGLES;
                                        sky_u_lut[px] = (byte)(((long)ang * 512L / FINEANGLES) & 511);
                                }
                        }
                }
                if (floor_beg_y < viewheight && frame_floor_cnt > 0)
                {
                        for (f_idx = 0; f_idx < frame_floor_cnt; f_idx++)
                        {
                                int min_fy = (frame_floor_min_y[f_idx] >= half_h) ? frame_floor_min_y[f_idx] : half_h;
                                int max_fy = (frame_floor_max_y[f_idx] < viewheight) ? frame_floor_max_y[f_idx] : (viewheight - 1);
                                int dz = (int)cur_viewz - (int)frame_floor_z[f_idx];
                                row_min_fy[f_idx] = min_fy;
                                row_max_fy[f_idx] = max_fy;
                                if (min_fy <= max_fy && dz > 0)
                                        SetupPlaneScanlines(0, half_h, dz,
                                                            min_fy, max_fy, base_x_off_fp,
                                                            row_fwx0[f_idx], row_fwy0[f_idx],
                                                            row_fsx[f_idx], row_fsy[f_idx],
                                                            row_fs4x[f_idx], row_fs4y[f_idx]);
                                else
                                        row_max_fy[f_idx] = -1;
                        }
                }

        for (p = 0; p < 4; p++)
        {
                VGAMAPMASK(1 << p);
                if (ceil_end_y >= 0 && frame_ceil_cnt > 0)
                {
                PROF_SCOPE(PROF_TEX_CEIL);
                for (c_idx = 0; c_idx < frame_ceil_cnt; c_idx++)
                {
                        int max_cy = row_max_cy[c_idx];
                        boolean is_sky = (frame_ceil_z[c_idx] == SKY_PLANE_Z);
                        int dz = (int)frame_ceil_z[c_idx] - (int)cur_viewz;
                        int ci_req = multi_ci ? c_idx : -1;
                        if (max_cy < 0 || (!is_sky && dz <= 0))
                                continue;
                        if (opt_notex == 1)
                        {
                                if (is_sky)
                                        plane_dbg_col = dbg_col[DBG_SKY];
                                else if (frame_ceil_z[c_idx] <= TILE_UNIT_HEIGHT)
                                        plane_dbg_col = dbg_col[DBG_CEIL_1];
                                else
                                        plane_dbg_col = dbg_col[DBG_CEIL_2];
                        }
                        if (is_sky)
                        {
                                byte s_dbg = (opt_notex == 1) ? dbg_col[DBG_SKY] : sky_flat_col;
                                for (y = 0; y <= max_cy; y++)
                                {
                                        byte *dst = vbuf + y * 80;
                                        int sky_v = 127 + (((y - half_h) * 2) / 3);
                                        const byte *srow;
                                        if (sky_v < 0) sky_v = 0;
                                        else if (sky_v > 127) sky_v = 127;
                                        srow = sky_tex[sky_v];

                                        if (!multi_ci && y < span_min_ceil_cov_y)
                                        {
                                                if (opt_notex)
                                                        memset(dst, s_dbg, row_bytes);
                                                else
                                                {
                                                        byte *sdst = dst;
                                                        int si, spx = p;
                                                        for (si = 0; si < row_bytes; si++, spx += 4)
                                                                *sdst++ = srow[sky_u_lut[spx]];
                                                }
                                        }
                                        else
                                        {
                                                int xcur = 0;
                                                int cpx = p;
                                                int x0, len, px0;
                                                while (xcur < row_bytes)
                                                {
                                                        while (xcur < row_bytes && !IsCeilSpanUncov(cpx, y, ci_req))
                                                        {
                                                                xcur++;
                                                                cpx += 4;
                                                        }
                                                        if (xcur >= row_bytes)
                                                                break;
                                                        x0 = xcur;
                                                        px0 = cpx;
                                                        while (xcur < row_bytes && IsCeilSpanUncov(cpx, y, ci_req))
                                                        {
                                                                xcur++;
                                                                cpx += 4;
                                                        }
                                                        len = xcur - x0;
                                                        if (opt_notex)
                                                                memset(dst + x0, s_dbg, len);
                                                        else
                                                        {
                                                                byte *sdst = dst + x0;
                                                                int si, spx = px0;
                                                                for (si = 0; si < len; si++, spx += 4)
                                                                        *sdst++ = srow[sky_u_lut[spx]];
                                                        }
                                                }
                                        }
                                }
                                continue;
                        }
                        for (y = 0; y <= max_cy; y++)
                        {
                                long wx = row_cwx0[c_idx][y];
                                long wy = row_cwy0[c_idx][y];
                                long step4_x = row_cs4x[c_idx][y];
                                long step4_y = row_cs4y[c_idx][y];
                                byte *dst = vbuf + y * 80;
                                int dy = half_h - 1 - y;
                                int dy_eq = (dy * 32) / dz;
                                byte *lit_slut;
                                byte *dark_slut;
                                byte *cur_ftex = area_ftex[def_area];
                                byte *cur_slut;
                                if (dy_eq < 0) dy_eq = 0;
                                else if (dy_eq >= viewheight) dy_eq = viewheight - 1;
                                lit_slut = eq_ceil_lit[dy_eq];
                                dark_slut = eq_ceil_dark[dy_eq];
                                cur_slut = area_dark[def_area] ? dark_slut : lit_slut;

                                if (!multi_ci && y < span_min_ceil_cov_y)
                                {
                                        EMIT_PLANE_SPAN(dst, row_bytes, wx, wy);
                                }
                                else
                                {
                                        int xcur = 0;
                                        int cpx = p;
                                        int x0, len;
                                        while (xcur < row_bytes)
                                        {
                                                while (xcur < row_bytes && !IsCeilSpanUncov(cpx, y, ci_req))
                                                {
                                                        xcur++;
                                                        cpx += 4;
                                                }
                                                if (xcur >= row_bytes)
                                                        break;
                                                x0 = xcur;
                                                while (xcur < row_bytes && IsCeilSpanUncov(cpx, y, ci_req))
                                                {
                                                        xcur++;
                                                        cpx += 4;
                                                }
                                                len = xcur - x0;
                                                EMIT_PLANE_SPAN(dst + x0, len,
                                                                wx + (long)x0 * step4_x, wy + (long)x0 * step4_y);
                                        }
                                }
                                row_cwx0[c_idx][y] += row_csx[c_idx][y];
                                row_cwy0[c_idx][y] += row_csy[c_idx][y];
                        }
                }
                }
                if (floor_beg_y < viewheight && frame_floor_cnt > 0)
                {
                PROF_SCOPE(PROF_TEX_FLOOR);
                for (f_idx = 0; f_idx < frame_floor_cnt; f_idx++)
                {
                        int min_fy = row_min_fy[f_idx];
                        int max_fy = row_max_fy[f_idx];
                        int dz = (int)cur_viewz - (int)frame_floor_z[f_idx];
                        int fi_req = multi_fi ? f_idx : -1;
                        if (max_fy < min_fy || dz <= 0)
                                continue;
                        if (opt_notex == 1)
                        {
                                short fz = frame_floor_z[f_idx];
                                plane_dbg_col = dbg_col[(fz < 0) ? DBG_FLOOR_LOW : ((fz > 0) ? DBG_FLOOR_HIGH : DBG_FLOOR_0)];
                        }
                        for (y = min_fy; y <= max_fy; y++)
                        {
                                long wx = row_fwx0[f_idx][y];
                                long wy = row_fwy0[f_idx][y];
                                long step4_x = row_fs4x[f_idx][y];
                                long step4_y = row_fs4y[f_idx][y];
                                byte *dst = vbuf + y * 80;
                                int dy = y - half_h;
                                int dy_eq = (dy * 32) / dz;
                                byte *lit_slut;
                                byte *dark_slut;
                                byte *cur_ftex = area_ftex[def_area];
                                byte *cur_slut;
                                if (dy_eq < 0) dy_eq = 0;
                                else if (dy_eq >= viewheight) dy_eq = viewheight - 1;
                                lit_slut = eq_floor_lit[dy_eq];
                                dark_slut = eq_floor_dark[dy_eq];
                                cur_slut = area_dark[def_area] ? dark_slut : lit_slut;

                                if (!multi_fi && y >= span_max_floor_y && y <= span_min_floor_bot)
                                {
                                        EMIT_PLANE_SPAN(dst, row_bytes, wx, wy);
                                }
                                else
                                {
                                        int xcur = 0;
                                        int fpx = p;
                                        int x0, len;
                                        while (xcur < row_bytes)
                                        {
                                                while (xcur < row_bytes && !IsFloorSpanUncov(fpx, y, fi_req))
                                                {
                                                        xcur++;
                                                        fpx += 4;
                                                }
                                                if (xcur >= row_bytes)
                                                        break;
                                                x0 = xcur;
                                                while (xcur < row_bytes && IsFloorSpanUncov(fpx, y, fi_req))
                                                {
                                                        xcur++;
                                                        fpx += 4;
                                                }
                                                len = xcur - x0;
                                                EMIT_PLANE_SPAN(dst + x0, len,
                                                                wx + (long)x0 * step4_x, wy + (long)x0 * step4_y);
                                        }
                                }
                                row_fwx0[f_idx][y] += row_fsx[f_idx][y];
                                row_fwy0[f_idx][y] += row_fsy[f_idx][y];
                        }
                }
                }
        }
        }
}
#undef EMIT_PLANE_SPAN

//==========================================================================

/*
=====================
=
= CalcRotate
=
=====================
*/

int     CalcRotate (objtype *ob)
{
        int     angle,viewangle;

        // this isn't exactly correct, as it should vary by a trig value,
        // but it is close enough with only eight rotations

        viewangle = player->angle + (centerx - ob->viewx)/8;

        if (ob->obclass == rocketobj || ob->obclass == hrocketobj)
                angle =  (viewangle-180)- ob->angle;
        else
                angle =  (viewangle-180)- dirangle[ob->dir];

        angle+=ANGLES/16;
        while (angle>=ANGLES)
                angle-=ANGLES;
        while (angle<0)
                angle+=ANGLES;

        if (ob->state->rotate == 2)             // 2 rotation pain frame
                return 0;               // pain with shooting frame bugfix

        return angle/(ANGLES/8);
}


static int sprite_flip_v = 0;

void ScaleShape (int xcenter, int shapenum, unsigned height)
{
        t_compshape   *shape;
        unsigned scale,pixheight;
        unsigned starty,endy;
        word *cmdptr;
        word *cline;
        word *line;
        byte *vmem;
        int actx,i,upperedge;
        short newstart;
        int scrstarty,screndy,j,lpix,rpix,pixcnt,ycnt;
        byte col;
#ifdef SHADE_COUNT
        byte shade;
        byte *curshades;
#endif

        shape=(t_compshape *)(Pages+((PMSpriteStart+shapenum)<<12));

        scale=height>>3;                 // low three bits are fractional
        if(!scale/* || scale>maxscale*/) return;   // too close or far away

#ifdef SHADE_COUNT
        switch(shapenum)
        {
                case 5:
                case 6:
                case 16:
                case 437:
                        shade=0;   // let lamps "shine" in the dark
                        break;
                default:
                        shade=(scale<<2)/((maxscaleshl2>>8)+1+LSHADE_flag);
                        if(shade>32) shade=32;
                        else if(shade<1) shade=1;
                        shade=32-shade;
                        break;
        }
        curshades=shadetable[shade];
#endif

        pixheight=scale*2;
        actx=xcenter-scale;
        upperedge=horiz_y-(int)(((long)(cur_sprite_z+64-cur_viewz)*(long)height)/256L);

        cmdptr=(word *) shape->dataofs;

        for(i=shape->leftpix,pixcnt=i*pixheight,rpix=(pixcnt>>6)+actx;i<=shape->rightpix;i++,cmdptr++)
        {
                lpix=rpix;
                if(lpix>=viewwidth) break;
                pixcnt+=pixheight;
                rpix=(pixcnt>>6)+actx;
                if(lpix!=rpix && rpix>0)
                {
                        if(lpix<0) lpix=0;
                        if(rpix>viewwidth) rpix=viewwidth,i=shape->rightpix+1;
                        cline=(word *)((byte *)shape + *cmdptr);
                        while(lpix<rpix)
                        {
                                if(wallheight[lpix]<=height)
                                {
                                        int pclip_top = 0, pclip_bot = viewheight;
                                        if(col_topdoor_wh[lpix]>(int)height && col_topdoor_y[lpix] > pclip_top)
                                                pclip_top = col_topdoor_y[lpix];
                                        if(col_botdoor_wh[lpix]>(int)height && col_botdoor_y[lpix] < pclip_bot)
                                                pclip_bot = col_botdoor_y[lpix];
                                        if(col_clip_cnt[lpix] > 0)
                                        {
                                                int pc;
                                                for(pc = 0; pc < col_clip_cnt[lpix]; pc++)
                                                {
                                                        if(col_clip[lpix][pc].wh > (int)height)
                                                        {
                                                                if(col_clip[lpix][pc].ytop > pclip_top)
                                                                        pclip_top = col_clip[lpix][pc].ytop;
                                                                if(col_clip[lpix][pc].ybot < pclip_bot)
                                                                        pclip_bot = col_clip[lpix][pc].ybot;
                                                        }
                                                }
                                        }
                                        VGAMAPMASK(1<<(lpix&3));
                                        line=cline;
                                        while(*line)
                                        {
                                                starty=(*(line+2))>>1;
                                                endy=(*line)>>1;
                                                newstart=(*(line+1));
                                                j=starty;
                                                ycnt=j*pixheight;
                                                if(sprite_flip_v)
                                                {
                                                        int bot_y = upperedge;
                                                        screndy = bot_y - (ycnt >> 6);
                                                        for(;j<endy;j++)
                                                        {
                                                                int y_hi, y_lo;
                                                                scrstarty = screndy;
                                                                ycnt += pixheight;
                                                                screndy = bot_y - (ycnt >> 6);
                                                                if(scrstarty != screndy && scrstarty > 0)
                                                                {
#ifdef SHADE_COUNT
                                                                        col=curshades[((byte _seg *)shape)[newstart+j]];
#else
                                                                        col=((byte *)shape)[newstart+j];
#endif
                                                                        y_hi = screndy;
                                                                        y_lo = scrstarty;
                                                                        if(y_hi < pclip_top) y_hi = pclip_top;
                                                                        if(y_lo > pclip_bot) y_lo = pclip_bot;
                                                                        if(y_hi < y_lo)
                                                                        {
                                                                                vmem = vbuf + y_hi * 80 + (lpix >> 2);
                                                                                while(y_hi < y_lo)
                                                                                {
                                                                                        *vmem = col;
                                                                                        vmem += 80;
                                                                                        y_hi++;
                                                                                }
                                                                        }
                                                                }
                                                        }
                                                }
                                                else
                                                {
                                                        screndy=(ycnt>>6)+upperedge;
                                                        if(screndy<0) vmem=vbuf+(lpix>>2);
                                                        else vmem=vbuf+screndy*80+(lpix>>2);
                                                        for(;j<endy;j++)
                                                        {
                                                                scrstarty=screndy;
                                                                ycnt+=pixheight;
                                                                screndy=(ycnt>>6)+upperedge;
                                                                if(scrstarty!=screndy && screndy>0)
                                                                {
#ifdef SHADE_COUNT
                                                                        col=curshades[((byte _seg *)shape)[newstart+j]];
#else
                                                                        col=((byte *)shape)[newstart+j];
#endif
                                                                        if(scrstarty<0) scrstarty=0;
                                                                        if(screndy>viewheight) screndy=viewheight,j=endy;
                                                                        {
                                                                                int draw_end = (screndy < pclip_bot) ? screndy : pclip_bot;
                                                                                int y_skip_to = (draw_end < pclip_top) ? draw_end : pclip_top;
                                                                                if(scrstarty < y_skip_to)
                                                                                {
                                                                                        vmem += (y_skip_to - scrstarty) * 80;
                                                                                        scrstarty = y_skip_to;
                                                                                }
                                                                                while(scrstarty<draw_end)
                                                                                {
                                                                                        *vmem=col;
                                                                                        vmem+=80;
                                                                                        scrstarty++;
                                                                                }
                                                                                if(scrstarty < screndy)
                                                                                        vmem += (screndy - scrstarty) * 80;
                                                                        }
                                                                }
                                                        }
                                                }
                                                line+=3;
                                        }
                                }
                                lpix++;
                        }
                }
        }
}

void SimpleScaleShape (int xcenter, int shapenum, unsigned height)
{
        t_compshape   *shape;
        unsigned scale,pixheight;
        unsigned starty,endy;
        word *cmdptr;
        word *cline;
        word *line;
        int actx,i,upperedge;
        short newstart;
        int scrstarty,screndy,j,lpix,rpix,pixcnt,ycnt;
        byte mask,col;
        byte *vmem;

        shape=(t_compshape *)(Pages+((PMSpriteStart+shapenum)<<12));

        scale=height>>1;                 // low three bits are fractional
        if(!scale/* || scale>maxscale*/) return;   // too close or far away

        pixheight=scale*2;
        actx=xcenter-scale;
        upperedge=viewheight/2-scale;

        cmdptr=shape->dataofs;

        for(i=shape->leftpix,pixcnt=i*pixheight,rpix=(pixcnt>>6)+actx;i<=shape->rightpix;i++,cmdptr++)
        {
                lpix=rpix;
                if(lpix>=viewwidth) break;
                pixcnt+=pixheight;
                rpix=(pixcnt>>6)+actx;
                if(lpix!=rpix && rpix>0)
                {
                        if(lpix<0) lpix=0;
                        if(rpix>viewwidth) rpix=viewwidth,i=shape->rightpix+1;
                        cline=(word *)((byte *)shape + *cmdptr);
                        while(lpix<rpix)
                        {
                                mask=1<<(lpix&3);
                                VGAMAPMASK(mask);
                                line=cline;
                                while(*line)
                                {
                                        starty=(*(line+2))>>1;
                                        endy=(*line)>>1;
                                        newstart=(*(line+1));
                                        j=starty;
                                        ycnt=j*pixheight;
                                        screndy=(ycnt>>6)+upperedge;
                                        if(screndy<0) vmem=vbuf+(lpix>>2);
                                        else vmem=vbuf+screndy*80+(lpix>>2);
                                        for(;j<endy;j++)
                                        {
                                                scrstarty=screndy;
                                                ycnt+=pixheight;
                                                screndy=(ycnt>>6)+upperedge;
                                                if(scrstarty!=screndy && screndy>0)
                                                {
                                                        col=((byte *)shape)[newstart+j];
                                                        if(scrstarty<0) scrstarty=0;
                                                        if(screndy>viewheight) screndy=viewheight,j=endy;

                                                        while(scrstarty<screndy)
                                                        {
                                                                *vmem=col;
                                                                vmem+=80;
                                                                scrstarty++;
                                                        }
                                                }
                                        }
                                        line+=3;
                                }
                                lpix++;
                        }
                }
        }
}

/*
=====================
=
= DrawScaleds
=
= Draws all objects that are visable
=
=====================
*/

#define MAXVISABLE      50

typedef struct
{
        short   viewx,
                viewheight,
                shapenum;
        short   ent_z;
        byte    double_tall;
} visobj_t;

visobj_t        vislist[MAXVISABLE];
visobj_t *visptr,*visstep,*farthest;

static boolean IsCamHeroVisible (void)
{
        long dx = cam_eye_x - player->x;
        long dy = cam_eye_y - player->y;
        if (cam_blend <= 64)
                return false;
        if (dx < 0) dx = -dx;
        if (dy < 0) dy = -dy;
        return (dx > 0x2000L || dy > 0x2000L);
}

void DrawScaleds (void)
{
        int             i,least,numvisable,height;
        byte            *tilespot,*visspot;
        unsigned spotloc;

        statobj_t       *statptr;
        objtype         *obj;
        PROF_SCOPE(PROF_DRAW_SCALEDS);

        visptr = &vislist[0];

//
// place static objects
//
        for (statptr = &statobjlist[0] ; statptr !=laststatobj ; statptr++)
        {
                if ((visptr->shapenum = statptr->shapenum) == -1)
                        continue;                                               // object has been deleted

                if (!*statptr->visspot)
                        continue;                                               // not visable

                if (TransformTile (statptr->tilex,statptr->tiley
                        ,&visptr->viewx,&visptr->viewheight) && statptr->flags & FL_BONUS)
                {
                        GetBonus (statptr);
                        continue;
                }

                if (!visptr->viewheight)
                        continue;                                               // to close to the object

                if (statptr->tilex < (byte)mapwidth && statptr->tiley < (byte)mapheight)
                {
                        if ((statptr->shapenum == SPR_STAT_4 || statptr->shapenum == SPR_STAT_14) &&
                            !(tileheight[statptr->tilex][statptr->tiley].flags & TH_SKY))
                        {
                                short cz = opt_high_ceil ? tileheight[statptr->tilex][statptr->tiley].ceilz : TILE_UNIT_HEIGHT;
                                visptr->ent_z = cz - 64;
                        }
                        else
                                visptr->ent_z = tileheight[statptr->tilex][statptr->tiley].floorz;
                }
                else
                        visptr->ent_z = 0;

                visptr->double_tall = (opt_high_ceil &&
                        (statptr->shapenum == SPR_STAT_7
#ifdef SPEAR
                         || statptr->shapenum == SPR_STAT_48
#endif
                        ) &&
                        statptr->tilex < (byte)mapwidth && statptr->tiley < (byte)mapheight &&
                        tileheight[statptr->tilex][statptr->tiley].ceilz >= TILE_UNIT_HEIGHT * 2) ? 1 : 0;

                if (visptr < &vislist[MAXVISABLE-1])    // don't let it overflow
                        visptr++;
        }

//
// place active objects
//
        for (obj = player->next;obj;obj=obj->next)
        {
                if ((visptr->shapenum = obj->state->shapenum)==0)
                        continue;                                               // no shape

                spotloc = (obj->tilex<<mapshift)+obj->tiley;   // optimize: keep in struct?
                visspot = &spotvis[0][0]+spotloc;
                tilespot = &tilemap[0][0]+spotloc;

                //
                // could be in any of the nine surrounding tiles
                //
                if (*visspot
                || ( *(visspot-1) && !*(tilespot-1) )
                || ( *(visspot+1) && !*(tilespot+1) )
                || ( *(visspot-65) && !*(tilespot-65) )
                || ( *(visspot-64) && !*(tilespot-64) )
                || ( *(visspot-63) && !*(tilespot-63) )
                || ( *(visspot+65) && !*(tilespot+65) )
                || ( *(visspot+64) && !*(tilespot+64) )
                || ( *(visspot+63) && !*(tilespot+63) ) )
                {
                        obj->active = ac_yes;
                        TransformActor (obj);
                        if (!obj->viewheight)
                                continue;                                               // too close or far away

                        visptr->viewx = obj->viewx;
                        visptr->viewheight = obj->viewheight;
                        visptr->ent_z = obj->z;
                        visptr->double_tall = 0;
                        if (visptr->shapenum == -1)
                                visptr->shapenum = obj->temp1;  // special shape

                        if (obj->state->rotate)
                                visptr->shapenum += CalcRotate (obj);

                        if (visptr < &vislist[MAXVISABLE-1])    // don't let it overflow
                                visptr++;
                        obj->flags |= FL_VISABLE;
                }
                else
                        obj->flags &= ~FL_VISABLE;
        }

        if (IsCamHeroVisible ())
        {
                TransformActor (player);
                if (player->viewheight > 0 && visptr < &vislist[MAXVISABLE-1])
                {
                        int vang = player->angle + (centerx - (int)player->viewx) / 8;
                        int rot = (vang - 180) - player->angle + ANGLES / 16;
                        int sh;
                        while (rot >= ANGLES) rot -= ANGLES;
                        while (rot < 0) rot += ANGLES;
                        rot = rot / (ANGLES / 8);
                        if (gamestate.attackframe > 0)
                                sh = SPR_GRD_SHOOT1 + (gamestate.attackframe % 3);
                        else if (controlx || controly)
                                sh = SPR_GRD_W1_1 + (((int)(TimeCount >> 3) & 3) << 3) + rot;
                        else
                                sh = SPR_GRD_S_1 + rot;
                        visptr->viewx = player->viewx;
                        visptr->viewheight = player->viewheight;
                        visptr->ent_z = player->z;
                        visptr->double_tall = 0;
                        visptr->shapenum = sh;
                        visptr++;
                }
        }

//
// draw from back to front
//
        numvisable = visptr-&vislist[0];

        if (!numvisable)
                return;                                                                 // no visable objects

        for (i = 0; i<numvisable; i++)
        {
                least = 32000;
                for (visstep=&vislist[0] ; visstep<visptr ; visstep++)
                {
                        height = visstep->viewheight;
                        if (height < least)
                        {
                                least = height;
                                farthest = visstep;
                        }
                }
                //
                // draw farthest
                //
                cur_sprite_z = farthest->ent_z;
                if (farthest->double_tall)
                {
                        sprite_flip_v = 1;
                        ScaleShape(farthest->viewx,farthest->shapenum,farthest->viewheight);
                        sprite_flip_v = 0;
                }
                ScaleShape(farthest->viewx,farthest->shapenum,farthest->viewheight);
                cur_sprite_z = 0;

                farthest->viewheight = 32000;
        }

}

//==========================================================================

/*
==============
=
= DrawPlayerWeapon
=
= Draw the player's hands
=
==============
*/

int     weaponscale[NUMWEAPONS] = {SPR_KNIFEREADY,SPR_PISTOLREADY
        ,SPR_MACHINEGUNREADY,SPR_CHAINREADY};

void DrawPlayerWeapon (void)
{
        int     shapenum;

        if (IsCamHeroVisible ())
                return;

#ifndef SPEAR
        if (gamestate.victoryflag)
        {
                if (player->state == &s_deathcam && (TimeCount&32) )
                        SimpleScaleShape(viewwidth/2,SPR_DEATHCAM,viewheight+1);
                return;
        }
#endif

        if (gamestate.weapon != -1)
        {
                shapenum = weaponscale[gamestate.weapon]+gamestate.weaponframe;
                SimpleScaleShape(viewwidth/2,shapenum,viewheight+1);
        }

        if (demorecord || demoplayback)
                SimpleScaleShape(viewwidth/2,SPR_DEMO,viewheight+1);
}


//==========================================================================


/*
=====================
=
= CalcTics
=
=====================
*/

void CalcTics (void)
{
        long    newtime;

//
// calculate tics since last refresh for adaptive timing
//
        if (lasttimecount > TimeCount)
                TimeCount = lasttimecount;              // if the game was paused a LONG time

        do
        {
                newtime = TimeCount;
                tics = newtime-lasttimecount;
        } while (!tics);                        // make sure at least one tic passes

        lasttimecount = newtime;

        if (tics>MAXTICS)
        {
                TimeCount -= (tics-MAXTICS);
                tics = MAXTICS;
        }
}


//==========================================================================


/*
========================
=
= FixOfs
=
========================
*/

void    FixOfs (void)
{
        VW_ScreenToScreen (vdisp,vbuf,viewwidth/8,viewheight);
}


//==========================================================================

//#define DEBUGRAYTRACER

#ifdef DEBUGRAYTRACER
#define LOGF if(dolog) fprintf
#define MARKPIX(y,col) VGAMAPMASK(1<<(pixx&3)); \
	vbuf[(pixx>>2)+(y)*80]=(col);
#else
#define LOGF 0 &&
#define MARKPIX(y,col)
#endif

void AsmRefresh()
{
    long xstep,ystep;
    longword xpartial,ypartial;

#ifdef DEBUGRAYTRACER
	 static int logpressed=0;
	 int dolog=0;
    FILE *log=NULL;
#endif

    frame_ceil_cnt = 0;
    frame_floor_cnt = 0;
    span_half_h = horiz_y;
    span_max_ceil_y = -1;
    span_min_ceil_cov_y = span_half_h;
    span_min_floor_y = viewheight;
    span_max_floor_y = span_half_h;
    span_min_floor_bot = viewheight - 1;

    for(pixx=0;pixx<viewwidth;pixx++)
    {
        short angl=midangle+pixelangle[pixx];
        long ray_x = viewx, ray_y = viewy;
        int ray_tx = focaltx, ray_ty = focalty;

        col_uncov_top = 0;
        col_uncov_bot = viewheight - 1;
        col_ceil_cnt[pixx] = 0;
        col_floor_sp_cnt[pixx] = 0;
        col_clip_cnt[pixx] = 0;
        col_ceil_cap[pixx] = (short)span_half_h;
        col_floor_cap[pixx] = (short)span_half_h;

        cur_viewz  = (cam_blend > 0) ? cam_eye_z : player_eye_z;
        if (focaltx >= 0 && focaltx < mapwidth && focalty >= 0 && focalty < mapheight &&
            (tilemap[focaltx][focalty] == 0 || (tilemap[focaltx][focalty] & 0x80)))
        {
            cur_floorz = GetPointTileFloorZ(focaltx, focalty, viewx, viewy);
            cur_ceilz  = GetPointTileCeilZ(focaltx, focalty, viewx, viewy);
            cur_ceil_sky = opt_high_ceil && ((tileheight[focaltx][focalty].flags & TH_SKY) != 0);
            if (cur_floorz >= cur_viewz - 2)
            {
                fixed ex = (cam_blend > 0) ? cam_eye_x : player->x;
                fixed ey = (cam_blend > 0) ? cam_eye_y : player->y;
                cur_floorz = GetPointTileFloorZ(viewtx, viewty, ex, ey);
                cur_ceilz  = GetPointTileCeilZ(viewtx, viewty, ex, ey);
                cur_ceil_sky = opt_high_ceil && ((tileheight[viewtx][viewty].flags & TH_SKY) != 0);
            }
        }
        else
        {
            fixed ex = (cam_blend > 0) ? cam_eye_x : player->x;
            fixed ey = (cam_blend > 0) ? cam_eye_y : player->y;
            cur_floorz = GetPointTileFloorZ(viewtx, viewty, ex, ey);
            cur_ceilz  = GetPointTileCeilZ(viewtx, viewty, ex, ey);
            cur_ceil_sky = opt_high_ceil && ((tileheight[viewtx][viewty].flags & TH_SKY) != 0);
        }
        arch_niche_ceilz = 0;
        arch_niche_dir = 0;
        col_ytop   = 0;
        col_ybot   = viewheight - 1;
        hit_door_arch = 0;
        col_topdoor_wh[pixx] = 0;
        col_topdoor_y[pixx] = 0;
        col_botdoor_wh[pixx] = 0;
        col_botdoor_y[pixx] = viewheight;
        if(angl<0) angl+=FINEANGLES;
        if(angl>=3600) angl-=FINEANGLES;
        if(angl<900)
        {
            xtilestep=1;
            ytilestep=-1;
            xstep=finetangent[900-1-angl];
            ystep=-finetangent[angl];
            xpartial=xpartialup;
            ypartial=ypartialdown;
        }
        else if(angl<1800)
        {
            xtilestep=-1;
            ytilestep=-1;
            xstep=-finetangent[angl-900];
            ystep=-finetangent[1800-1-angl];
            xpartial=xpartialdown;
            ypartial=ypartialdown;
        }
        else if(angl<2700)
        {
            xtilestep=-1;
            ytilestep=1;
            xstep=-finetangent[2700-1-angl];
            ystep=finetangent[angl-1800];
            xpartial=xpartialdown;
            ypartial=ypartialup;
        }
        else if(angl<3600)
        {
            xtilestep=1;
            ytilestep=1;
            xstep=finetangent[angl-2700];
            ystep=finetangent[3600-1-angl];
            xpartial=xpartialup;
            ypartial=ypartialup;
        }
        yintercept=FixedMul(ystep,xpartial)+viewy;
        xtile=focaltx+xtilestep;
        xspot=(xtile<<mapshift)+*((word *)&yintercept+1);
        xintercept=FixedMul(xstep,ypartial)+viewx;
        ytile=focalty+ytilestep;
        yspot=(*((word *)&xintercept+1)<<mapshift)+ytile;
		  texdelta=0;

        if(xintercept<0) xintercept=0;
        if(xintercept>mapwidth*65536-1) xintercept=mapwidth*65536-1;
        if(yintercept<0) yintercept=0;
        if(yintercept>mapheight*65536-1) yintercept=mapheight*65536-1;

        VGAMAPMASK(1 << (pixx & 3));

#ifdef DEBUGRAYTRACER
		  if(pixx==93)
		  {
			  VGAMAPMASK(1<<(pixx&3));
			  vbuf[(pixx>>2)+80]=14;
			  if(logpressed)
			  {
				  if(!Keyboard[sc_L]) logpressed=0;
			  }
			  else
			  {
				  if(Keyboard[sc_L])
				  {
					  logpressed=1;
					  dolog=1;
					  log=fopen("draw93.txt","wt");
					  if(!log) return;
					  fprintf(log,"player->x=%.8X  player->y=%.8X  player->angle=%i  pixx=%i\nxintercept=%.8X  xtile=%.4X  xtilestep=%i  xstep=%.8X\nyintercept=%.8X  ytile=%.4X  ytilestep=%i  ystep=%.8X\n",player->x,player->y,player->angle,pixx,xintercept,xtile,xtilestep,xstep,yintercept,ytile,ytilestep,ystep);
				  }
			  }
		  }
#endif

        if (focaltx >= 0 && focaltx < mapwidth && focalty >= 0 && focalty < mapheight)
        {
            int start_d = -1;
            if (swing_adj[focaltx][focalty])
                start_d = swing_adj[focaltx][focalty] - 1;
            else if ((tilemap[focaltx][focalty] & 0x80) &&
                     tileheight[focaltx][focalty].special == CELL_DOOR_SWING &&
                     doorposition[tilemap[focaltx][focalty] & 0x7f] > 0)
                start_d = tilemap[focaltx][focalty] & 0x7f;
            if (start_d >= 0)
            {
                long ox, oy;
                int tex_u;
                boolean use_vert_s;
                long ay = (ystep < 0) ? -ystep : ystep;
                double rdx = (ay <= 65536L) ? (double)xtilestep * 65536.0 : (double)xstep;
                double rdy = (ay <= 65536L) ? (double)ystep : (double)ytilestep * 65536.0;
                if (DoorSwingRayTestDir(focaltx, focalty, start_d, viewx, viewy, rdx, rdy,
                                        &ox, &oy, &tex_u, &use_vert_s))
                {
                    if (DrawSwingDoorSlice(start_d, focaltx, focalty, ox, oy, tex_u, use_vert_s))
                    {
                        FinalizeColSpan(pixx);
                        continue;
                    }
                }
            }
        }

        do
        {
            if(ytilestep==-1 && *((short *)&yintercept+1)<=ytile) goto horizentry;
            if(ytilestep==1 && *((short *)&yintercept+1)>=ytile) goto horizentry;
vertentry:
            if((longword)yintercept>mapheight*65536-1 || (word)xtile>=mapwidth)
            {
                if(xtile<0) xintercept=0;
                if(xtile>=mapwidth) xintercept=mapwidth<<TILESHIFT;
                if(yintercept<0) yintercept=0;
                if(yintercept>=(mapheight<<TILESHIFT)) yintercept=mapheight<<TILESHIFT;
                yspot=0xffff;
                HitHorizBorder();
                break;
            }
            if(xspot>mapspotend) break;
            tilehit=*((byte *)tilemap+xspot);
            {
                long bnd_x = (xtilestep == -1) ? ((long)(xtile + 1) << TILESHIFT) : ((long)xtile << TILESHIFT);
                long bnd_y = yintercept;
                if(tilehit==0 || (tilehit&0x80))
                {
                    DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, bnd_x, bnd_y);
                    ray_x = bnd_x;
                    ray_y = bnd_y;
                    ray_tx = xtile;
                    ray_ty = *((word *)&yintercept+1);
                    CheckHeightTransitionVert(xtile, ray_ty, xtile - xtilestep, ray_ty);
                }
                else if(tilehit != 64)
                {
                    if (opt_edge_control)
                    {
                        int wy = (int)(bnd_y >> TILESHIFT);
                        if (xtile >= 0 && xtile < mapwidth && wy >= 0 && wy < mapheight &&
                            tileheight[xtile][wy].special == CELL_BEVEL90)
                        {
                            byte bf = tilefillet[xtile][wy];
                            long frac = bnd_y & 0xffffL;
                            byte b1 = (xtilestep == -1) ? FILLET_NE : FILLET_NW;
                            byte b2 = (xtilestep == -1) ? FILLET_SE : FILLET_SW;
                            long ox, oy;
                            if ((frac < 0x4000L && (bf & b1) && Bevel90RayTest(xtile, wy, b1, bnd_x, bnd_y, &ox, &oy)) ||
                                (frac >= 0xc000L && (bf & b2) && Bevel90RayTest(xtile, wy, b2, bnd_x, bnd_y, &ox, &oy)))
                            {
                                bnd_x = ox;
                                bnd_y = oy;
                            }
                        }
                    }
                    DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, bnd_x, bnd_y);
                    ray_x = bnd_x;
                    ray_y = bnd_y;
                }
                if (tilehit == 0 && xtile >= 0 && xtile < mapwidth && ray_ty >= 0 && ray_ty < mapheight &&
                    swing_adj[xtile][ray_ty])
                {
                    long ox, oy;
                    int tex_u;
                    boolean use_vert_s;
                    int sd = swing_adj[xtile][ray_ty] - 1;
                    if (DoorSwingRayTest(xtile, ray_ty, sd, ray_x, ray_y, &ox, &oy, &tex_u, &use_vert_s))
                    {
                        if (DrawSwingDoorSlice(sd, xtile - xtilestep, ray_ty, ox, oy, tex_u, use_vert_s))
                            break;
                    }
                }
            }
            if(tilehit)
            {
                if(tilehit&0x80)
                {
                    int dnum = tilehit & 0x7f;
                    int dty_hit = *((word *)&yintercept + 1);
                    byte dsp = (xtile >= 0 && xtile < mapwidth && dty_hit >= 0 && dty_hit < mapheight)
                               ? tileheight[xtile][dty_hit].special : (byte)CELL_ARCHWAY;
                    if (!doorobjlist[dnum].vertical)
                        goto passvert;
                    if (dsp == CELL_DOOR_SWING)
                    {
                        long ox, oy;
                        int tex_u;
                        boolean use_vert_s;
                        if (!DoorSwingRayTest(xtile, dty_hit, dnum, ray_x, ray_y, &ox, &oy, &tex_u, &use_vert_s))
                            goto passvert;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, ox, oy);
                        if (!DrawSwingDoorSlice(dnum, xtile - xtilestep, dty_hit, ox, oy, tex_u, use_vert_s))
                            goto passvert;
                    }
                    else if (dsp == CELL_DOOR_TOP)
                    {
                        long yintbuf = yintercept + (ystep >> 1);
                        long old_x = xintercept, old_y = yintercept;
                        if (*((word *)&yintbuf + 1) != *((word *)&yintercept + 1))
                            goto passvert;
                        yintercept = yintbuf;
                        xintercept = (xtile << TILESHIFT) | 0x8000;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                        ray_x = xintercept;
                        ray_y = yintercept;
                        HitVertDoor();
                        if (doorposition[dnum] > 0 && col_ytop <= col_ybot)
                        {
                            xintercept = old_x;
                            yintercept = old_y;
                            goto passvert;
                        }
                    }
                    else if (dsp == CELL_DOOR_SPLIT)
                    {
                        long yintbuf = yintercept + (ystep >> 1);
                        word half_open = doorposition[dnum] >> 1;
                        word u_hit = (word)yintbuf;
                        if (*((word *)&yintbuf + 1) != *((word *)&yintercept + 1))
                            goto passvert;
                        if (half_open > 0 && u_hit >= (word)(0x8000u - half_open) && u_hit < (word)(0x8000u + half_open))
                            goto passvert;
                        yintercept = yintbuf;
                        xintercept = (xtile << TILESHIFT) | 0x8000;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                        ray_x = xintercept;
                        ray_y = yintercept;
                        HitVertDoor();
                    }
                    else
                    {
                        long yintbuf=yintercept+(ystep>>1);
                        if(*((word *)&yintbuf+1)!=*((word *)&yintercept+1))
                            goto passvert;
                        if((word)yintbuf<doorposition[dnum])
                            goto passvert;
                        yintercept=yintbuf;
                        xintercept=(xtile<<TILESHIFT)|0x8000;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                        ray_x = xintercept;
                        ray_y = yintercept;
                        HitVertDoor();
                    }
                }
                else
                {
                    if(tilehit==64)
                    {
							  	if(pwalldir==di_west || pwalldir==di_east)
								{
	                        long yintbuf;
									int pwallposnorm;
									int pwallposinv;
									if(pwalldir==di_west)
									{
										pwallposnorm = 63-pwallpos;
										pwallposinv = pwallpos;
									}
									else
									{
										pwallposnorm = pwallpos;
										pwallposinv = 63-pwallpos;
									}
									if(pwalldir == di_east && xtile==pwallx && *((word *)&yintercept+1)==pwally
										|| pwalldir == di_west && !(xtile==pwallx && *((word *)&yintercept+1)==pwally))
									{
										yintbuf=yintercept+((ystep*pwallposnorm)>>6);
	   	                     if(*((word *)&yintbuf+1)!=*((word *)&yintercept+1))
   	   	                     goto passvert;
											
									   MARKPIX(4,2);

         		               xintercept=(xtile<<TILESHIFT)+TILEGLOBAL-(pwallposinv<<10);
      	      	            yintercept=yintbuf;
										tilehit=pwalltile;
                                                                           // LOGF(log,"Pushwall hit 1: HitVertWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%i\n",xintercept,xtile,yintercept,ytile,pwallpos);
	               	         HitVertWall();
									}
									else
									{
										yintbuf=yintercept+((ystep*pwallposinv)>>6);
	   	                     if(*((word *)&yintbuf+1)!=*((word *)&yintercept+1))
   	   	                     goto passvert;
										
									   MARKPIX(4,1);

         		               xintercept=(xtile<<TILESHIFT)-(pwallposinv<<10);
      	      	            yintercept=yintbuf;
										tilehit=pwalltile;
                                                                           // LOGF(log,"Pushwall hit 2: HitVertWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%i\n",xintercept,xtile,yintercept,ytile,pwallpos);
	               	         HitVertWall();
									}
								}
								else
								{
									int pwallposi = pwallpos;
									if(pwalldir==di_north) pwallposi = 63-pwallpos;
									if(pwalldir==di_south && (word)yintercept<(pwallposi<<10)
											|| pwalldir==di_north && (word)yintercept>(pwallposi<<10))
									{
										if(*((word *)&yintercept+1)==pwally && xtile==pwallx)
										{												
										   if(pwalldir==di_south && (long)((word)yintercept)+ystep<(pwallposi<<10)
													|| pwalldir==di_north && (long)((word)yintercept)+ystep>(pwallposi<<10))
											   goto passvert;
												
										   MARKPIX(5,15);

                                                                              // LOGF(log,"Pushwall hit 3: HitHorizWall old values:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%.4X",xintercept,xtile,yintercept,ytile,pwallpos);
											if(pwalldir==di_south)
											   yintercept=(yintercept&0xffff0000)+(pwallposi<<10);
											else
											   yintercept=(yintercept&0xffff0000)-TILEGLOBAL+(pwallposi<<10);
     		      	               xintercept=xintercept-((xstep*(63-pwallpos))>>6);
											tilehit=pwalltile;
                                                                              // LOGF(log,"Pushwall hit 3: HitHorizWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%.4X\n",xintercept,xtile,yintercept,ytile,pwallpos);
	               	            HitHorizWall();
										}
										else
										{
										   MARKPIX(3,11);
										
									      texdelta = -(pwallposi<<10);
											xintercept=xtile<<TILESHIFT;
											tilehit=pwalltile;
                                                                              // LOGF(log,"Pushwall hit 4: HitVertWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%.4X\n",xintercept,xtile,yintercept,ytile,pwallpos);
											HitVertWall();
										}
									}
									else
									{
										if(*((word *)&yintercept+1)==pwally && xtile==pwallx)
										{
										   MARKPIX(3,12);
										
									      texdelta = -(pwallposi<<10);
											xintercept=xtile<<TILESHIFT;
											tilehit=pwalltile;
                                                                                   // LOGF(log,"Pushwall hit 5: HitVertWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%.4X\n",xintercept,xtile,yintercept,ytile,pwallpos);
											HitVertWall();
										}
										else
										{
										   if(pwalldir==di_south && (long)((word)yintercept)+ystep>(pwallposi<<10)
													|| pwalldir==di_north && (long)((word)yintercept)+ystep<(pwallposi<<10))
											   goto passvert;
											
										   MARKPIX(3,3);

											if(pwalldir==di_south)
											   yintercept=(yintercept&0xffff0000)-((63-pwallpos)<<10);
											else
											   yintercept=(yintercept&0xffff0000)+((63-pwallpos)<<10);
     		      	               xintercept=xintercept-((xstep*pwallpos)>>6);
											tilehit=pwalltile;
                                                                                   // LOGF(log,"Pushwall hit 6: HitHorizWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%.4X\n",xintercept,xtile,yintercept,ytile,pwallpos);
	               	            HitHorizWall();
										}
									}
								}
                    }
                    else
                    {
                        if (opt_edge_control)
                        {
                                int wy = (int)(yintercept >> TILESHIFT);
                                if (xtile >= 0 && xtile < mapwidth && wy >= 0 && wy < mapheight)
                                {
                                    long hx = (xtilestep == -1) ? (((long)xtile + 1) << TILESHIFT) : ((long)xtile << TILESHIFT);
                                    if (tileheight[xtile][wy].special == CELL_BEVEL90)
                                    {
                                        byte bf = tilefillet[xtile][wy];
                                        long frac = yintercept & 0xffffL;
                                        byte b1 = (xtilestep == -1) ? FILLET_NE : FILLET_NW;
                                        byte b2 = (xtilestep == -1) ? FILLET_SE : FILLET_SW;
                                        long ox, oy;
                                        if ((frac < 0x4000L && (bf & b1) && !Bevel90RayTest(xtile, wy, b1, hx, yintercept, &ox, &oy)) ||
                                            (frac >= 0xc000L && (bf & b2) && !Bevel90RayTest(xtile, wy, b2, hx, yintercept, &ox, &oy)))
                                                goto passvert;
                                    }
                                    else if (tileheight[xtile][wy].special == CELL_PILLAR)
                                    {
                                        long ox, oy;
                                        if (!PillarRayTest(xtile, wy, hx, yintercept, &ox, &oy))
                                                goto passvert;
                                    }
                                }
                        }
                        xintercept=xtile<<TILESHIFT;
                        HitVertWall();
                    }
                }
                break;
            }
passvert:
            *((byte *)spotvis+xspot)=1;
            xtile+=xtilestep;
            yintercept+=ystep;
            xspot=(xtile<<mapshift)+*((word *)&yintercept+1);
                           // LOGF(log,"passvert:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n",xintercept,xtile,yintercept,ytile);
        }
        while(1);
        FinalizeColSpan(pixx);
#ifdef DEBUGRAYTRACER
		  if(dolog)
		  {
			  fclose(log);
			  dolog=0;
			  log=NULL;
		  }
#endif
        continue;
        do
        {
            if(xtilestep==-1 && *((short *)&xintercept+1)<=xtile) goto vertentry;
            if(xtilestep==1 && *((short *)&xintercept+1)>=xtile) goto vertentry;
horizentry:
            if((longword)xintercept>mapwidth*65536-1 || (word)ytile>=mapheight)
            {
                if(ytile<0) yintercept=0;
                if(ytile>=mapheight) yintercept=mapheight<<TILESHIFT;
                if(xintercept<0) xintercept=0;
                if(xintercept>=(mapwidth<<TILESHIFT)) xintercept=mapwidth<<TILESHIFT;
                xspot=0xffff;
                HitVertBorder();
                break;
            }
            if(yspot>mapspotend) break;
            tilehit=*((byte *)tilemap+yspot);
            {
                long bnd_x = xintercept;
                long bnd_y = (ytilestep == -1) ? ((long)(ytile + 1) << TILESHIFT) : ((long)ytile << TILESHIFT);
                if(tilehit==0 || (tilehit&0x80))
                {
                    DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, bnd_x, bnd_y);
                    ray_x = bnd_x;
                    ray_y = bnd_y;
                    ray_tx = *((word *)&xintercept+1);
                    ray_ty = ytile;
                    CheckHeightTransitionHoriz(ray_tx, ytile, ray_tx, ytile - ytilestep);
                }
                else if(tilehit != 64)
                {
                    if (opt_edge_control)
                    {
                        int wx = (int)(bnd_x >> TILESHIFT);
                        if (wx >= 0 && wx < mapwidth && ytile >= 0 && ytile < mapheight &&
                            tileheight[wx][ytile].special == CELL_BEVEL90)
                        {
                            byte bf = tilefillet[wx][ytile];
                            long frac = bnd_x & 0xffffL;
                            byte b1 = (ytilestep == -1) ? FILLET_SW : FILLET_NW;
                            byte b2 = (ytilestep == -1) ? FILLET_SE : FILLET_NE;
                            long ox, oy;
                            if ((frac < 0x4000L && (bf & b1) && Bevel90RayTest(wx, ytile, b1, bnd_x, bnd_y, &ox, &oy)) ||
                                (frac >= 0xc000L && (bf & b2) && Bevel90RayTest(wx, ytile, b2, bnd_x, bnd_y, &ox, &oy)))
                            {
                                bnd_x = ox;
                                bnd_y = oy;
                            }
                        }
                    }
                    DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, bnd_x, bnd_y);
                    ray_x = bnd_x;
                    ray_y = bnd_y;
                }
                if (tilehit == 0 && ray_tx >= 0 && ray_tx < mapwidth && ytile >= 0 && ytile < mapheight &&
                    swing_adj[ray_tx][ytile])
                {
                    long ox, oy;
                    int tex_u;
                    boolean use_vert_s;
                    int sd = swing_adj[ray_tx][ytile] - 1;
                    if (DoorSwingRayTest(ray_tx, ytile, sd, ray_x, ray_y, &ox, &oy, &tex_u, &use_vert_s))
                    {
                        if (DrawSwingDoorSlice(sd, ray_tx, ytile - ytilestep, ox, oy, tex_u, use_vert_s))
                            break;
                    }
                }
            }
            if(tilehit)
            {
                if(tilehit&0x80)
                {
                    int dnum = tilehit & 0x7f;
                    int dtx_hit = *((word *)&xintercept + 1);
                    byte dsp = (dtx_hit >= 0 && dtx_hit < mapwidth && ytile >= 0 && ytile < mapheight)
                               ? tileheight[dtx_hit][ytile].special : (byte)CELL_ARCHWAY;
                    if (doorobjlist[dnum].vertical)
                        goto passhoriz;
                    if (dsp == CELL_DOOR_SWING)
                    {
                        long ox, oy;
                        int tex_u;
                        boolean use_vert_s;
                        if (!DoorSwingRayTest(dtx_hit, ytile, dnum, ray_x, ray_y, &ox, &oy, &tex_u, &use_vert_s))
                            goto passhoriz;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, ox, oy);
                        if (!DrawSwingDoorSlice(dnum, dtx_hit, ytile - ytilestep, ox, oy, tex_u, use_vert_s))
                            goto passhoriz;
                    }
                    else if (dsp == CELL_DOOR_TOP)
                    {
                        long xintbuf = xintercept + (xstep >> 1);
                        long old_x = xintercept, old_y = yintercept;
                        if (*((word *)&xintbuf + 1) != *((word *)&xintercept + 1))
                            goto passhoriz;
                        xintercept = xintbuf;
                        yintercept = (ytile << TILESHIFT) + 0x8000;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                        ray_x = xintercept;
                        ray_y = yintercept;
                        HitHorizDoor();
                        if (doorposition[dnum] > 0 && col_ytop <= col_ybot)
                        {
                            xintercept = old_x;
                            yintercept = old_y;
                            goto passhoriz;
                        }
                    }
                    else if (dsp == CELL_DOOR_SPLIT)
                    {
                        long xintbuf = xintercept + (xstep >> 1);
                        word half_open = doorposition[dnum] >> 1;
                        word u_hit = (word)xintbuf;
                        if (*((word *)&xintbuf + 1) != *((word *)&xintercept + 1))
                            goto passhoriz;
                        if (half_open > 0 && u_hit >= (word)(0x8000u - half_open) && u_hit < (word)(0x8000u + half_open))
                            goto passhoriz;
                        xintercept = xintbuf;
                        yintercept = (ytile << TILESHIFT) + 0x8000;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                        ray_x = xintercept;
                        ray_y = yintercept;
                        HitHorizDoor();
                    }
                    else
                    {
                        long xintbuf=xintercept+(xstep>>1);
                        if(*((word *)&xintbuf+1)!=*((word *)&xintercept+1))
                            goto passhoriz;
                        if((word)xintbuf<doorposition[dnum])
                            goto passhoriz;
                        xintercept=xintbuf;
                        yintercept=(ytile<<TILESHIFT)+0x8000;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                        ray_x = xintercept;
                        ray_y = yintercept;
                        HitHorizDoor();
                    }
                }
                else
                {
                    if(tilehit==64)
                    {
							   if(pwalldir==di_north || pwalldir==di_south)
								{
	                        long xintbuf;
									int pwallposnorm;
									int pwallposinv;
									if(pwalldir==di_north)
									{
										pwallposnorm = 63-pwallpos;
										pwallposinv = pwallpos;
									}
									else
									{
										pwallposnorm = pwallpos;
										pwallposinv = 63-pwallpos;
									}
									if(pwalldir == di_south && ytile==pwally && *((word *)&xintercept+1)==pwallx
										|| pwalldir == di_north && !(ytile==pwally && *((word *)&xintercept+1)==pwallx))
									{
										xintbuf=xintercept+((xstep*pwallposnorm)>>6);
	   	                     if(*((word *)&xintbuf+1)!=*((word *)&xintercept+1))
   	   	                     goto passhoriz;
											
									   MARKPIX(4,2);

         		               yintercept=(ytile<<TILESHIFT)+TILEGLOBAL-(pwallposinv<<10);
      	      	            xintercept=xintbuf;
										tilehit=pwalltile;
                                                                           // LOGF(log,"Pushwall hit 7: HitHorizWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%i\n",xintercept,xtile,yintercept,ytile,pwallpos);
	               	         HitHorizWall();
									}
									else
									{
										xintbuf=xintercept+((xstep*pwallposinv)>>6);
	   	                     if(*((word *)&xintbuf+1)!=*((word *)&xintercept+1))
   	   	                     goto passhoriz;
										
									   MARKPIX(4,1);

         		               yintercept=(ytile<<TILESHIFT)-(pwallposinv<<10);
      	      	            xintercept=xintbuf;
										tilehit=pwalltile;
                                                                           // LOGF(log,"Pushwall hit 8: HitHorizWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%i\n",xintercept,xtile,yintercept,ytile,pwallpos);
	               	         HitHorizWall();
									}
								}
								else
								{
									int pwallposi = pwallpos;
									if(pwalldir==di_west) pwallposi = 63-pwallpos;
									if(pwalldir==di_east && (word)xintercept<(pwallposi<<10)
											|| pwalldir==di_west && (word)xintercept>(pwallposi<<10))
									{
										if(*((word *)&xintercept+1)==pwallx && ytile==pwally)
										{												
										   if(pwalldir==di_east && (long)((word)xintercept)+xstep<(pwallposi<<10)
													|| pwalldir==di_west && (long)((word)xintercept)+xstep>(pwallposi<<10))
											   goto passhoriz;
												
										   MARKPIX(3,15);

                                                                              // LOGF(log,"Pushwall hit 9: HitVertWall old values:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%.4X",xintercept,xtile,yintercept,ytile,pwallpos);

											if(pwalldir==di_east)
											   xintercept=(xintercept&0xffff0000)+(pwallposi<<10);
											else
											   xintercept=(xintercept&0xffff0000)-TILEGLOBAL+(pwallposi<<10);
     		      	               yintercept=yintercept-((ystep*(63-pwallpos))>>6);
											tilehit=pwalltile;
                                                                              // LOGF(log,"Pushwall hit 9: HitVertWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%.4X\n",xintercept,xtile,yintercept,ytile,pwallpos);
	               	            HitVertWall();
										}
										else
										{
										   MARKPIX(3,11);
											
									      texdelta = -(pwallposi<<10);
											yintercept=ytile<<TILESHIFT;
											tilehit=pwalltile;
                                                                                   // LOGF(log,"Pushwall hit 10: HitHorizWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%.4X\n",xintercept,xtile,yintercept,ytile,pwallpos);
											HitHorizWall();
										}
									}
									else
									{
										if(*((word *)&xintercept+1)==pwallx && ytile==pwally)
										{
										   MARKPIX(3,12);
										
									      texdelta = -(pwallposi<<10);
											yintercept=ytile<<TILESHIFT;
											tilehit=pwalltile;
                                                                                   // LOGF(log,"Pushwall hit 11: HitHorizWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%.4X\n",xintercept,xtile,yintercept,ytile,pwallpos);
											HitHorizWall();
										}
										else
										{
										   if(pwalldir==di_east && (long)((word)xintercept)+xstep>(pwallposi<<10)
													|| pwalldir==di_west && (long)((word)xintercept)+xstep<(pwallposi<<10))
											   goto passhoriz;
												
										   MARKPIX(3,3);

											if(pwalldir==di_east)
											   xintercept=(xintercept&0xffff0000)-((63-pwallpos)<<10);
											else
											   xintercept=(xintercept&0xffff0000)+((63-pwallpos)<<10);
     		      	               yintercept=yintercept-((ystep*pwallpos)>>6);
											tilehit=pwalltile;
                                                                                   // LOGF(log,"Pushwall hit 12: HitVertWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%.4X\n",xintercept,xtile,yintercept,ytile,pwallpos);
	               	            HitVertWall();
										}
									}
								}
                    }
                    else
                    {
                        if (opt_edge_control)
                        {
                                int wx = (int)(xintercept >> TILESHIFT);
                                if (wx >= 0 && wx < mapwidth && ytile >= 0 && ytile < mapheight)
                                {
                                    long hy = (ytilestep == -1) ? (((long)ytile + 1) << TILESHIFT) : ((long)ytile << TILESHIFT);
                                    if (tileheight[wx][ytile].special == CELL_BEVEL90)
                                    {
                                        byte bf = tilefillet[wx][ytile];
                                        long frac = xintercept & 0xffffL;
                                        byte b1 = (ytilestep == -1) ? FILLET_SW : FILLET_NW;
                                        byte b2 = (ytilestep == -1) ? FILLET_SE : FILLET_NE;
                                        long ox, oy;
                                        if ((frac < 0x4000L && (bf & b1) && !Bevel90RayTest(wx, ytile, b1, xintercept, hy, &ox, &oy)) ||
                                            (frac >= 0xc000L && (bf & b2) && !Bevel90RayTest(wx, ytile, b2, xintercept, hy, &ox, &oy)))
                                                goto passhoriz;
                                    }
                                    else if (tileheight[wx][ytile].special == CELL_PILLAR)
                                    {
                                        long ox, oy;
                                        if (!PillarRayTest(wx, ytile, xintercept, hy, &ox, &oy))
                                                goto passhoriz;
                                    }
                                }
                        }
                        yintercept=ytile<<TILESHIFT;
                        HitHorizWall();
                    }
                }
                break;
            }
passhoriz:
            *((byte *)spotvis+yspot)=1;
            ytile+=ytilestep;
            xintercept+=xstep;
            yspot=(*((word *)&xintercept+1)<<mapshift)+ytile;
                           // LOGF(log,"passhoriz:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n",xintercept,xtile,yintercept,ytile);
        }
        while(1);
        FinalizeColSpan(pixx);
#ifdef DEBUGRAYTRACER
		  if(dolog)
		  {
			  fclose(log);
			  dolog=0;
			  log=NULL;
		  }
#endif
    }
}

/*
====================
=
= WallRefresh
=
====================
*/

static void UpdateHorizY (void)
{
        horiz_y = (viewheight >> 1) + player_pitch + cam_auto_pitch;
        if (horiz_y < 8) horiz_y = 8;
        else if (horiz_y > viewheight - 8) horiz_y = viewheight - 8;
}

void WallRefresh (void)
{
        long cx = (cam_blend > 0) ? cam_eye_x : player->x;
        long cy = (cam_blend > 0) ? cam_eye_y : player->y;
        short ez = (cam_blend > 0) ? cam_eye_z : player_eye_z;
        int k;

        UpdateHorizY ();
//
// set up variables for this view
//
        viewangle = player->angle;
        midangle = viewangle*(FINEANGLES/ANGLES);
        viewsin = sintable[viewangle];
        viewcos = costable[viewangle];
        viewx = cx;
        viewy = cy;
        for (k = 8; k >= 0; k--)
        {
                long fd = (focallength * (long)k) >> 3;
                long txp = cx - FixedMul(fd, viewcos);
                long typ = cy + FixedMul(fd, viewsin);
                int ftx = (int)(txp >> TILESHIFT);
                int fty = (int)(typ >> TILESHIFT);
                boolean ok = (ftx >= 0 && ftx < mapwidth && fty >= 0 && fty < mapheight &&
                              (tilemap[ftx][fty] == 0 || (tilemap[ftx][fty] & 0x80)));
                if (ok && GetPointTileFloorZ(ftx, fty, txp, typ) >= ez - 4)
                        ok = false;
                if (ok && !(tileheight[ftx][fty].flags & TH_SKY) &&
                    GetPointTileCeilZ(ftx, fty, txp, typ) <= ez &&
                    !(tileheight[ftx][fty].flags & TH_ARCH_CUTOUT))
                        ok = false;
                if (ok)
                {
                        viewx = txp;
                        viewy = typ;
                        break;
                }
        }

        focaltx = (short)(viewx>>TILESHIFT);
        focalty = (short)(viewy>>TILESHIFT);

        viewtx = (short)(cx >> TILESHIFT);
        viewty = (short)(cy >> TILESHIFT);

        xpartialdown = viewx&(TILEGLOBAL-1);
        xpartialup = TILEGLOBAL-xpartialdown;
        ypartialdown = viewy&(TILEGLOBAL-1);
        ypartialup = TILEGLOBAL-ypartialdown;

        lastside = -1;                  // the first pixel is on a new wall
        {
                PROF_SCOPE(PROF_WALLREFRESH);
                AsmRefresh ();
        }
        DrawTexturedFloor ();
}

//==========================================================================

/*
========================
=
= ThreeDRefresh
=
========================
*/

void    ThreeDRefresh (void)
{
        {
        PROF_SCOPE(PROF_THREED);
//
// clear out the traced array
//
        memset(spotvis,0,maparea);
        spotvis[player->tilex][player->tiley] = 1;       // Detect all sprites over player fix

        vbuf+=screenofs;

        UpdateHorizY ();

//
// follow the walls from there to the right, drawwing as we go
//
        VGAClearScreen ();

        WallRefresh ();

//
// draw all the scaled images
//
        DrawScaleds();                  // draw scaled stuff
        DrawPlayerWeapon ();    // draw player's hands

//
// show screen and time last cycle
//

        if (fizzlein)
        {
                FizzleFade((long)vbuf-0xa0000,(long)vdisp-0xa0000+screenofs,viewwidth,viewheight,20,false);
                fizzlein = false;

                lasttimecount = TimeCount = 0;          // don't make a big tic count
        }
        
        vbuf-=screenofs;
        vdisp=vbuf;

        _asm {
                cli
                mov     edx,0x3d4
                mov     al,0x0c
                out     dx,al
                inc     edx
                mov     al,byte ptr vdisp+1
                out     dx,al
                sti
        }

        vbuf+=SCREENSIZE;

        if((long)vbuf > 0xa0000+PAGE3START)
                vbuf=(byte *) 0xa0000;
        }
#if PROFILE_WOLF
        prof_frames++;
        if ((prof_frames % 70) == 0)
                ProfDumpToFile();
#endif

#ifndef REMDEBUG
        if (fpscounter)
        {
                fps_frames++;
                fps_time+=tics;

                if(fps_time>35)
                {
                        fps_time-=35;
                        fps=fps_frames<<1;
                        fps_frames=0;
                }
                fontnumber = 0;
                SETFONTCOLOR(7,127);
                PrintX=4; PrintY=190;
                VWB_Bar(2,189,86,10,bordercol);
                US_PrintSigned(fps);
                US_Print("fps ");
                US_PrintSigned((fps > 0) ? (1000 / fps) : 0);
                US_Print("ms");
        }
#endif

                
}


//===========================================================================

