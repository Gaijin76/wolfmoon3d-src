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
unsigned freelatch = 0;

long    lasttimecount;
long    frameon;
boolean fpscounter = true;

int         fps_frames=0, fps_time=0, fps=0, fps_ms=0;
static unsigned long real_frame_tics = 1;
static unsigned long fps_win_tsc = 0;
static unsigned long fps_win_tc = 0;
static unsigned long fps_render_cyc = 0;
static boolean fps_tsc_init = false;

static unsigned long fps_rdtsc(void);
#pragma aux fps_rdtsc = \
   "rdtsc" \
   value [eax] \
   modify [edx];

int wallheight[MAXVIEWWIDTH];

#define MAX_PANEL_SPR_COLS 2400
typedef struct
{
   short pixx;
   byte  tx, ty;
   int   wh, wh_out;
   short eff_bot, eff_top;
   short ytop, ybot;
   byte  tc, tc_out;
   byte  is_side;
   byte  is_horiz;
   byte  drawn;
   short shapenum;
   long  ox, oy, ex, ey;
} panel_spr_col_t;
static panel_spr_col_t panel_spr_cols[MAX_PANEL_SPR_COLS];
static int panel_spr_cnt = 0;

#define MAX_FSPR_CACHE 128
typedef struct
{
   short shapenum;
   byte  top_row;
   byte  bot_row;
   byte  min_u;
   byte  max_u;
   byte  sh_top_row;
   byte  sh_bot_row;
   byte  sh_min_u;
   byte  sh_max_u;
   double contact_rad;
   byte  pix[4096];
   byte  mask[512];
   byte  sh_mask[512];
} floorspr_cache_t;
static floorspr_cache_t floorspr_cache[MAX_FSPR_CACHE];
static int floorspr_cache_cnt = 0;
static byte *floorspr_pages_ptr = NULL;

typedef struct
{
   long x64;
   long y64;
   long r2;
   long dz2;
} asm_pl_t;

#define SHADOW_LEVELS 8
#define MAX_FLOOR_SHADOWS 96
#define MAX_WALL_SHADOWS  48
typedef struct
{
   byte   is_contact;   /* 1=diffuse contact disc under sprite, 2=overhead multi-light diffuse, 0=3D light-POV silhouette */
   byte   strength;     /* 0=dark close, 1=mid, 2=light far */
   byte   is_enclosed;  /* 1 if inside <=3x3 dark corridor/room (uniform dark) */
   byte   fade_shift;   /* extra diffusion softening for multi-light centroid */
   byte   solid_src;    /* 1 if virtual centroid falls inside a solid tile */
   short  floor_z;      /* floor plane height where shadow lands */
   short  cz64;         /* bottom z of caster sprite */
   short  h_spr;        /* vertical height of caster sprite */
   long   lx64, ly64;   /* 3D light pos (projected) or caster center (contact) */
   long   src_x64, src_y64; /* caster center for fallback LOS when solid_src!=0 */
   short  lz;           /* light height (projected) */
   double ux, uy, rx, ry;
   double d_xy, max_fwd, zero_dist, contact_r2;
   long   ux_fp, uy_fp, rx_fp, ry_fp;
   long   d_xy_min_fp, d_xy_fp, d_xy_num, max_fwd_fp, bot_r_inv_h_fp;
   long   contact_r2_i, contact_r2_half_i;
   long   sh_r2_thresh[SHADOW_LEVELS];
   const floorspr_cache_t *fc;
   int    min_tx, max_tx, min_ty, max_ty;
} floor_shadow_t;

typedef struct
{
   long   lx64, ly64;
   long   src_x64, src_y64;
   short  lz, cz64, h_spr;
   byte   strength;
   byte   is_enclosed;
   byte   fade_shift;
   byte   solid_src;
   byte   skip_above, skip_below;
   double ux, uy, rx, ry;
   double d_xy, max_fwd, zero_dist;
   long   ux_fp, uy_fp, rx_fp, ry_fp;
   long   d_xy_min_fp, d_xy_num, max_fwd_fp, bot_r_inv_h_fp;
   long   sh_r2_thresh[SHADOW_LEVELS];
   const floorspr_cache_t *fc;
   int    min_tx, max_tx, min_ty, max_ty;
   double z_top;
} wall_shadow_t;

static floor_shadow_t floor_shadows[MAX_FLOOR_SHADOWS];
static int floor_shadow_cnt = 0;
static byte floor_shadow_tile[MAPSIZE][MAPSIZE];
static wall_shadow_t wall_shadows[MAX_WALL_SHADOWS];
static int wall_shadow_cnt = 0;
static byte wall_shadow_tile[MAPSIZE][MAPSIZE];
static byte ceil_shadow_tile[MAPSIZE][MAPSIZE];
static byte layer_pl_ok[MAX_POINT_LIGHTS];
static long layer_pl_r2[MAX_POINT_LIGHTS];
static asm_pl_t layer_asm_pl[MAX_POINT_LIGHTS];
static long layer_pl_z_cached = -999999L;
static byte frame_pl_vis[MAX_POINT_LIGHTS];
static byte frame_pl_vis_any = 0;
static byte frame_fs_vis[MAX_FLOOR_SHADOWS];
static byte frame_ws_vis[MAX_WALL_SHADOWS];
static byte pl_near_cam[MAX_POINT_LIGHTS];
static byte has_near_cam_light = 0;
static byte frame_any_near_light = 0;
static byte frame_any_near_wshadow = 0;
static short col_ray_angl = 0;
static boolean col_ray_k_ready = false;

//
// math tables
//
short pixelangle[MAXVIEWWIDTH];
long finetangent[FINEANGLES/4];
fixed sintable[ANGLES+ANGLES/4+1];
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

static boolean TransformWorldPoint (fixed wx, fixed wy, short *dispx, short *dispheight)
{
        fixed gx,gy,gxt,gyt,nx,ny;

//
// translate point to view centered coordinates
//
        gx = wx-viewx;
        gy = wy-viewy;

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
        gx = wx-player->x;
        gy = wy-player->y;
        if (gx > -0xB000L && gx < 0xB000L && gy > -0xB000L && gy < 0xB000L)
                return true;
        else
                return false;
}

boolean TransformTile (int tx, int ty, short *dispx, short *dispheight)
{
        return TransformWorldPoint (((long)tx<<TILESHIFT)+0x8000L,
                                    ((long)ty<<TILESHIFT)+0x8000L,
                                    dispx, dispheight);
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

   ywcount=yd=wallheight[postx]>>3;

   if(yd<=0) yd=100;
   yoffs=(horiz_y-ywcount)*320;
   if(yoffs<0) yoffs=0;
   yoffs+=postx;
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
   yendoffs=yendoffs*320+postx;
   while(yoffs<=yendoffs)
   {
      if(postwidth <= 1)
         vbuf[yendoffs]=col;
      else
         memset(vbuf+yendoffs, col, postwidth);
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
      yendoffs-=320;
   }
}

boolean opt_edge_control = true;
boolean opt_arc = true;
boolean opt_planes = true;
boolean opt_room_light = true;
boolean opt_floors = true;
boolean opt_high_ceil = true;
int opt_floor_mode = 2;
boolean opt_subfloors = true;
boolean opt_shadows = true;
int opt_shadow_diffuse = 1;
#define SPR_SHADOW_IDX 254
boolean opt_lights = true;
int opt_notex = 0;
boolean opt_mouselook = false;
boolean opt_thirdperson = true;
short   player_pitch = 0;
short   cam_blend = 0;
long    cam_eye_x = 0, cam_eye_y = 0;
short   cam_eye_z = 32;
short   cam_auto_pitch = 0;
int opt_vault = 1;
int opt_half_cols = 3;
boolean opt_pano = false;
int opt_cave_voxel = 0;
#define CAVE_MAX_D9     896     /* 7.0 tiles (128 d9 units per tile) */
#define CAVE_FADE_D9    640     /* fade rocks smoothly from 5.0 to 7.0 tiles */
boolean dbg_half_cols = false;
boolean dbg_pano_cols = false;
static boolean last_col_half_ok = false;
static boolean half_active_now = false;
static long prev_half_vx = -1, prev_half_vy = -1;
static int prev_half_va = -1;
static int half_idle_tics = 100;

static short VaultMinCeilZ(void)
{
   return (opt_floor_mode == 1) ? FLOORHIGH_CEILZ : (TILE_UNIT_HEIGHT * 2);
}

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
static short arch_niche_tx = -1, arch_niche_ty = -1;

static short CurCeilPlaneZ(void)
{
   return cur_ceil_sky ? (short)SKY_PLANE_Z : cur_ceilz;
}

#define MAX_FRAME_PLANES 32
#define MAX_CEIL_SPANS 16
#define MAX_FLOOR_SPANS 32
#define MAX_PORTAL_CLIPS 64

typedef struct
{
   int wh;
   short ytop;
   short ybot;
} portalclip_t;

static short frame_ceil_z[MAX_FRAME_PLANES];
static int   frame_ceil_cnt = 0;
static int   frame_ceil_max_y[MAX_FRAME_PLANES];
static int   frame_ceil_min_x[MAX_FRAME_PLANES];
static int   frame_ceil_max_x[MAX_FRAME_PLANES];
static short frame_floor_z[MAX_FRAME_PLANES];
static int   frame_floor_cnt = 0;
static int   frame_floor_min_y[MAX_FRAME_PLANES];
static int   frame_floor_max_y[MAX_FRAME_PLANES];
static int   frame_floor_min_x[MAX_FRAME_PLANES];
static int   frame_floor_max_x[MAX_FRAME_PLANES];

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
#define MAX_COL_SOCC 16
static portalclip_t col_socc[MAXVIEWWIDTH][MAX_COL_SOCC];
static byte  col_socc_cnt[MAXVIEWWIDTH];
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

static void PushColSolidOcc(int x, int wh, int y0, int y1_excl)
{
   byte cnt;
   if(y0 < 0) y0 = 0;
   if(y1_excl > viewheight) y1_excl = viewheight;
   if(y0 >= y1_excl)
      return;
   cnt = col_socc_cnt[x];
   if(cnt > 0 && col_socc[x][cnt - 1].wh == wh &&
      y0 <= (int)col_socc[x][cnt - 1].ybot && y1_excl >= (int)col_socc[x][cnt - 1].ytop)
   {
      if(y0 < (int)col_socc[x][cnt - 1].ytop) col_socc[x][cnt - 1].ytop = (short)y0;
      if(y1_excl > (int)col_socc[x][cnt - 1].ybot) col_socc[x][cnt - 1].ybot = (short)y1_excl;
      return;
   }
   if(cnt < MAX_COL_SOCC)
   {
      col_socc[x][cnt].wh = wh;
      col_socc[x][cnt].ytop = (short)y0;
      col_socc[x][cnt].ybot = (short)y1_excl;
      col_socc_cnt[x] = cnt + 1;
   }
}

static boolean IsPixOccludedByColSocc(int x, int spr_wh, int y)
{
   int k, cnt = (int)col_socc_cnt[x];
   for(k = 0; k < cnt; k++)
   {
      if(col_socc[x][k].wh > spr_wh && y >= (int)col_socc[x][k].ytop && y < (int)col_socc[x][k].ybot)
         return true;
   }
   return false;
}

static void EmitClippedSpriteRun(int lpix, int spr_wh, byte col, int y0, int y1)
{
   int n = col_socc_cnt[lpix];
   if(n == 0)
   {
      byte *vmem = vbuf + y0 * 320 + lpix;
      while(y0 < y1)
      {
         *vmem = col;
         vmem += 320;
         y0++;
      }
      return;
   }
   {
      int seg_a[16], seg_b[16];
      int scnt = 1, k, i;
      seg_a[0] = y0;
      seg_b[0] = y1;
      for(k = 0; k < n && scnt > 0; k++)
      {
         int oy0, oy1;
         if(col_socc[lpix][k].wh <= spr_wh)
            continue;
         oy0 = (int)col_socc[lpix][k].ytop;
         oy1 = (int)col_socc[lpix][k].ybot;
         for(i = 0; i < scnt; )
         {
            int a = seg_a[i], b = seg_b[i];
            if(oy1 <= a || oy0 >= b)
            {
               i++;
               continue;
            }
            if(oy0 <= a && oy1 >= b)
            {
               seg_a[i] = seg_a[scnt - 1];
               seg_b[i] = seg_b[scnt - 1];
               scnt--;
               continue;
            }
            if(oy0 <= a)
            {
               seg_a[i] = oy1;
               i++;
            }
            else if(oy1 >= b)
            {
               seg_b[i] = oy0;
               i++;
            }
            else
            {
               seg_b[i] = oy0;
               if(scnt < 16)
               {
                  seg_a[scnt] = oy1;
                  seg_b[scnt] = b;
                  scnt++;
               }
               i++;
            }
         }
      }
      for(i = 0; i < scnt; i++)
      {
         int yy = seg_a[i], ye = seg_b[i];
         byte *vmem = vbuf + yy * 320 + lpix;
         while(yy < ye)
         {
            *vmem = col;
            vmem += 320;
            yy++;
         }
      }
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
      frame_ceil_min_x[i] = viewwidth;
      frame_ceil_max_x[i] = -1;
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
      frame_floor_min_x[i] = viewwidth;
      frame_floor_max_x[i] = -1;
      return (byte)i;
   }
   return (byte)(MAX_FRAME_PLANES - 1);
}

#define MAX_BRIDGE_OCC 16
static short col_br_y0[MAX_BRIDGE_OCC];
static short col_br_y1[MAX_BRIDGE_OCC];
static int   col_br_cnt = 0;
static boolean col_br_drawing = false;
static boolean col_no_span_mark = false;

static int SubtractBridgeIntervals(int a, int b, int *out_y0, int *out_y1, int max_out)
{
   int k, p, cnt = 1;
   out_y0[0] = a;
   out_y1[0] = b;
   for(k = 0; k < col_br_cnt; k++)
   {
      int oy0 = (int)col_br_y0[k];
      int oy1 = (int)col_br_y1[k];
      for(p = 0; p < cnt; p++)
      {
         int sy0 = out_y0[p], sy1 = out_y1[p];
         if(sy0 > sy1 || sy1 < oy0 || sy0 > oy1)
            continue;
         if(sy0 >= oy0 && sy1 <= oy1)
         {
            out_y0[p] = 1; out_y1[p] = 0;
         }
         else if(sy0 < oy0 && sy1 > oy1)
         {
            out_y1[p] = oy0 - 1;
            if(cnt < max_out)
            {
               out_y0[cnt] = oy1 + 1;
               out_y1[cnt] = sy1;
               cnt++;
            }
         }
         else if(sy0 < oy0)
            out_y1[p] = oy0 - 1;
         else
            out_y0[p] = oy1 + 1;
      }
   }
   return cnt;
}

static void PushUncovCeilSpanRaw(int x, int y0, int y1, short cz)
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

static void PushUncovFloorSpanRaw(int x, int y0, int y1, short fz)
{
   if(fz >= cur_viewz)
      return;
   if(y0 < (int)col_floor_cap[x])
      y0 = (int)col_floor_cap[x];
   if(y0 < span_half_h)
      y0 = span_half_h;
   if(y1 > col_uncov_bot)
      y1 = col_uncov_bot;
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

static void PushUncovCeilSpan(int x, int y0, int y1, short cz)
{
   int seg_y0[32], seg_y1[32], cnt, p;
   if(y0 > y1) return;
   if(col_br_cnt == 0 || col_br_drawing)
   {
      PushUncovCeilSpanRaw(x, y0, y1, cz);
      return;
   }
   cnt = SubtractBridgeIntervals(y0, y1, seg_y0, seg_y1, 32);
   for(p = 0; p < cnt; p++)
      if(seg_y0[p] <= seg_y1[p])
         PushUncovCeilSpanRaw(x, seg_y0[p], seg_y1[p], cz);
}

static void PushUncovFloorSpan(int x, int y0, int y1, short fz)
{
   int seg_y0[32], seg_y1[32], cnt, p;
   if(y0 > y1) return;
   if(col_br_cnt == 0 || col_br_drawing)
   {
      PushUncovFloorSpanRaw(x, y0, y1, fz);
      return;
   }
   cnt = SubtractBridgeIntervals(y0, y1, seg_y0, seg_y1, 32);
   for(p = 0; p < cnt; p++)
      if(seg_y0[p] <= seg_y1[p])
         PushUncovFloorSpanRaw(x, seg_y0[p], seg_y1[p], fz);
}

static void MarkColDrawnSpan(int x, int y0, int y1)
{
   int top_end, bot_beg;
   if(!opt_floors || col_no_span_mark)
      return;
   if(col_skip_ceil_span)
   {
      if(opt_floors && y1 + 1 < (int)col_ceil_cap[x] && col_uncov_top < (int)col_ceil_cap[x])
      {
         int gap_beg = (y1 + 1 > col_uncov_top) ? (y1 + 1) : col_uncov_top;
         int gap_end = ((int)col_ceil_cap[x] - 1 < span_half_h - 1) ? ((int)col_ceil_cap[x] - 1) : (span_half_h - 1);
         if(gap_beg <= gap_end)
            PushUncovCeilSpan(x, gap_beg, gap_end, CurCeilPlaneZ());
      }
      if(y0 < (int)col_ceil_cap[x])
         col_ceil_cap[x] = (short)y0;
      if(col_uncov_bot >= span_half_h)
      {
         bot_beg = (y1 + 1 > span_half_h) ? (y1 + 1) : span_half_h;
         if(bot_beg <= col_uncov_bot)
            PushUncovFloorSpan(x, bot_beg, col_uncov_bot, cur_floorz);
      }
      if(y0 - 1 < col_uncov_bot)
         col_uncov_bot = y0 - 1;
      return;
   }
   if(col_skip_floor_span)
   {
      if(opt_floors && y0 > (int)col_floor_cap[x] && col_uncov_bot >= (int)col_floor_cap[x])
      {
         int gap_end = (y0 - 1 < col_uncov_bot) ? (y0 - 1) : col_uncov_bot;
         if((int)col_floor_cap[x] <= gap_end)
            PushUncovFloorSpan(x, (int)col_floor_cap[x], gap_end, cur_floorz);
      }
      if(y1 + 1 > (int)col_floor_cap[x])
         col_floor_cap[x] = (short)(y1 + 1);
      if(col_uncov_top < span_half_h)
      {
         top_end = (y0 - 1 < span_half_h - 1) ? (y0 - 1) : (span_half_h - 1);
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

/* Advance col_ytop/col_floor_cap without stranding uncovered rows above painted_top. */
static void AdvanceColTopFloorCap(int x, int new_ytop, int painted_top, short gap_floorz)
{
   int prev_cap = (int)col_floor_cap[x];
   int gap_end = (painted_top < new_ytop) ? (painted_top - 1) : (new_ytop - 1);
   if(gap_end > col_uncov_bot)
      gap_end = col_uncov_bot;
   if(opt_floors && prev_cap <= gap_end)
      PushUncovFloorSpan(x, prev_cap, gap_end, gap_floorz);
   if(new_ytop > col_ytop)
      col_ytop = new_ytop;
   if(new_ytop > (int)col_floor_cap[x])
      col_floor_cap[x] = (short)new_ytop;
}

static boolean cv_active = false;
static void FlushCorrVaultRun(void);

static void FinalizeColSpan(int x)
{
   int c, k;
   if(cv_active)
      FlushCorrVaultRun();
   if(!opt_floors)
      return;
   {
      int ceil_end = (span_half_h - 1 < col_uncov_bot) ? (span_half_h - 1) : col_uncov_bot;
      int fl_beg = (span_half_h > col_uncov_top) ? span_half_h : col_uncov_top;
      if(col_uncov_top <= ceil_end)
         PushUncovCeilSpan(x, col_uncov_top, ceil_end, CurCeilPlaneZ());
      if(fl_beg <= col_uncov_bot)
         PushUncovFloorSpan(x, fl_beg, col_uncov_bot, cur_floorz);
   }

   c = col_ceil_cnt[x];
   if(c == 0)
      span_min_ceil_cov_y = 0;
   else
   {
      int max_y1 = -1;
      for(k = 0; k < c; k++)
      {
         int ci = col_ceil_ci[x][k];
         int y1 = col_ceil_y1[x][k];
         if(y1 > max_y1)
            max_y1 = y1;
         if(y1 > frame_ceil_max_y[ci])
            frame_ceil_max_y[ci] = y1;
         if(x < frame_ceil_min_x[ci])
            frame_ceil_min_x[ci] = x;
         if(x > frame_ceil_max_x[ci])
            frame_ceil_max_x[ci] = x;
      }
      if(max_y1 > span_max_ceil_y)
         span_max_ceil_y = max_y1;
      if(col_ceil_y0[x][0] > 0)
         span_min_ceil_cov_y = 0;
      else if(col_ceil_y1[x][0] + 1 < span_min_ceil_cov_y)
         span_min_ceil_cov_y = col_ceil_y1[x][0] + 1;
   }

   c = col_floor_sp_cnt[x];
   if(c == 0)
      span_min_floor_bot = span_half_h - 1;
   else
   {
      int min_y0 = viewheight;
      int max_y1 = -1;
      for(k = 0; k < c; k++)
      {
         int fi = col_floor_sp_fi[x][k];
         int fy0 = col_floor_sp_y0[x][k];
         int fy1 = col_floor_sp_y1[x][k];
         if(fy0 < min_y0) min_y0 = fy0;
         if(fy1 > max_y1) max_y1 = fy1;
         if(fy0 < frame_floor_min_y[fi]) frame_floor_min_y[fi] = fy0;
         if(fy1 > frame_floor_max_y[fi]) frame_floor_max_y[fi] = fy1;
         if(x < frame_floor_min_x[fi]) frame_floor_min_x[fi] = x;
         if(x > frame_floor_max_x[fi]) frame_floor_max_x[fi] = x;
      }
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

static boolean IsTileSlate(int tx, int ty)
{
   if(opt_vault == 2)
      return true;
   return (tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight && vault_slate_map[tx][ty] != 0);
}

static int VaultArchVal(int u, boolean is_slate)
{
   u &= 63;
   if(is_slate)
      return (u < 32) ? u : (63 - u);
   return (int)arch_offset[u];
}

static byte NicheArchOffset(int tx, int ty, int u)
{
   u &= 63;
   if(tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight)
   {
      if(tileheight[tx][ty].special == CELL_WALL_NICHE)
      {
         byte mode = tilefillet[tx][ty];
         if(mode == 1 || mode == 2)
         {
            int dir = (tileheight[tx][ty].flags & TH_DIR_MASK) >> 1;
            int u_lr = (dir == 0 || dir == 1) ? (63 - u) : u;
            int idx = (mode == 1) ? (u_lr >> 1) : ((63 - u_lr) >> 1);
            return arch_offset[idx];
         }
      }
      else if(tileheight[tx][ty].special == CELL_GROIN_VAULT &&
              tileheight[tx][ty].sp_topz > tileheight[tx][ty].ceilz)
      {
         int raw = VaultArchVal(u, IsTileSlate(tx, ty));
         int span = (int)(tileheight[tx][ty].sp_topz - tileheight[tx][ty].ceilz);
         if(span != (TILE_UNIT_HEIGHT / 2))
            return (byte)((raw * span + 16) >> 5);
         return (byte)raw;
      }
   }
   return arch_offset[u];
}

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
static byte light_glow_lut[3][256];
static byte shadow_lut[SHADOW_LEVELS][256];
static byte half_bright_lut[256];
static byte ident_lut[256];
static boolean wall_shade_built = false;
static long col_ray_kx_fp = 4096L, col_ray_ky_fp = 0L;
static long ray_cos_fp[FINEANGLES];
static long ray_sin_fp[FINEANGLES];
static long ray_inv_cosp_fp[MAXVIEWWIDTH];
static boolean ray_angle_luts_built = false;
static int ray_cosp_vw = -1;
static int ray_cosp_sc = -1;

static long FastRoundDouble(double v)
{
   return (v >= 0.0) ? (long)(v + 0.5) : -(long)(-v + 0.5);
}

static int FastFloorDouble(double v)
{
   int i = (int)v;
   return ((double)i > v) ? (i - 1) : i;
}

static void BuildRayAngleLUTs(void)
{
   int i;
   if (!ray_angle_luts_built)
   {
      double step = 6.28318530717958647692 / (double)FINEANGLES;
      for (i = 0; i < FINEANGLES; i++)
      {
         double a = (double)i * step;
         ray_cos_fp[i] = FastRoundDouble(cos(a) * 4096.0);
         ray_sin_fp[i] = FastRoundDouble(sin(a) * 4096.0);
      }
      ray_angle_luts_built = true;
   }
   if (ray_cosp_vw != viewwidth || ray_cosp_sc != scale)
   {
      double pstep = 6.28318530717958647692 / (double)FINEANGLES;
      for (i = 0; i < viewwidth && i < MAXVIEWWIDTH; i++)
      {
         double cp = cos((double)pixelangle[i] * pstep);
         if (cp < 0.05 && cp > -0.05)
            cp = (cp >= 0.0) ? 0.05 : -0.05;
         ray_inv_cosp_fp[i] = FastRoundDouble((1.0 / cp) * 4096.0);
      }
      ray_cosp_vw = viewwidth;
      ray_cosp_sc = scale;
   }
}

static boolean tf_cache_valid = false;
static int tf_cache_notex = -1;
static int tf_cache_fmode = -1;
static boolean tf_cache_hceil = false;
static byte *tf_cache_pages = NULL;

static boolean panel_cache_valid = false;
static boolean p2_spec_cache_valid = false;
static boolean p2_vault_cache_valid = false;
static boolean vis_area_adj_valid = false;
static byte vis_area_adj[NUMAREAS][NUMAREAS];
static byte vis_area[NUMAREAS];

static void EnsureVisAreaAdj(void)
{
   int tx, ty;
   if(vis_area_adj_valid)
      return;
   memset(vis_area_adj, 0, sizeof(vis_area_adj));
   for(tx = 0; tx < mapwidth; tx++)
   {
      for(ty = 0; ty < mapheight; ty++)
      {
         word a0;
         int idx0;
         if(tilemap[tx][ty] != 0)
            continue;
         a0 = MAPSPOT(tx, ty, 0);
         if(a0 < AREATILE || a0 >= AREATILE + NUMAREAS)
         {
            if(tx > 0 && tx + 1 < mapwidth && tilemap[tx - 1][ty] == 0 && tilemap[tx + 1][ty] == 0)
            {
               word al = MAPSPOT(tx - 1, ty, 0), ar = MAPSPOT(tx + 1, ty, 0);
               if(al >= AREATILE && al < AREATILE + NUMAREAS && ar >= AREATILE && ar < AREATILE + NUMAREAS && al != ar)
               {
                  vis_area_adj[al - AREATILE][ar - AREATILE] = 1;
                  vis_area_adj[ar - AREATILE][al - AREATILE] = 1;
               }
            }
            if(ty > 0 && ty + 1 < mapheight && tilemap[tx][ty - 1] == 0 && tilemap[tx][ty + 1] == 0)
            {
               word au = MAPSPOT(tx, ty - 1, 0), ad = MAPSPOT(tx, ty + 1, 0);
               if(au >= AREATILE && au < AREATILE + NUMAREAS && ad >= AREATILE && ad < AREATILE + NUMAREAS && au != ad)
               {
                  vis_area_adj[au - AREATILE][ad - AREATILE] = 1;
                  vis_area_adj[ad - AREATILE][au - AREATILE] = 1;
               }
            }
            continue;
         }
         idx0 = (int)(a0 - AREATILE);
         if(tx + 1 < mapwidth && tilemap[tx + 1][ty] == 0)
         {
            word a1 = MAPSPOT(tx + 1, ty, 0);
            if(a1 >= AREATILE && a1 < AREATILE + NUMAREAS)
            {
               int idx1 = (int)(a1 - AREATILE);
               if(idx1 != idx0)
               {
                  vis_area_adj[idx0][idx1] = 1;
                  vis_area_adj[idx1][idx0] = 1;
               }
            }
         }
         if(ty + 1 < mapheight && tilemap[tx][ty + 1] == 0)
         {
            word a1 = MAPSPOT(tx, ty + 1, 0);
            if(a1 >= AREATILE && a1 < AREATILE + NUMAREAS)
            {
               int idx1 = (int)(a1 - AREATILE);
               if(idx1 != idx0)
               {
                  vis_area_adj[idx0][idx1] = 1;
                  vis_area_adj[idx1][idx0] = 1;
               }
            }
         }
      }
   }
   vis_area_adj_valid = true;
}

static void UpdateVisAreas(void)
{
   byte q[NUMAREAS];
   int qh = 0, qt = 0, a, b;
   EnsureVisAreaAdj();
   for(a = 0; a < NUMAREAS; a++)
   {
      if(areabyplayer[a])
      {
         vis_area[a] = 1;
         q[qt++] = (byte)a;
      }
      else
         vis_area[a] = 0;
   }
   if((unsigned)focaltx < (unsigned)mapwidth && (unsigned)focalty < (unsigned)mapheight)
   {
      word af = MAPSPOT(focaltx, focalty, 0);
      if(af >= AREATILE && af < AREATILE + NUMAREAS && !vis_area[af - AREATILE])
      {
         vis_area[af - AREATILE] = 1;
         q[qt++] = (byte)(af - AREATILE);
      }
   }
   if(player && (unsigned)player->tilex < (unsigned)mapwidth && (unsigned)player->tiley < (unsigned)mapheight)
   {
      word ap = MAPSPOT(player->tilex, player->tiley, 0);
      if(ap >= AREATILE && ap < AREATILE + NUMAREAS && !vis_area[ap - AREATILE])
      {
         vis_area[ap - AREATILE] = 1;
         q[qt++] = (byte)(ap - AREATILE);
      }
   }
   while(qh < qt)
   {
      a = (int)q[qh++];
      for(b = 0; b < NUMAREAS; b++)
      {
         if(!vis_area[b] && vis_area_adj[a][b])
         {
            vis_area[b] = 1;
            q[qt++] = (byte)b;
         }
      }
   }
}

void Draw_InvalidateLevelCache(void)
{
   tf_cache_valid = false;
   panel_cache_valid = false;
   p2_spec_cache_valid = false;
   p2_vault_cache_valid = false;
   vis_area_adj_valid = false;
}

#ifdef USE_ASM
#if AREATILE != 107 || NUMAREAS != 37
#error "Update AREATILE/NUMAREAS in WL_DRAW_A.ASM"
#endif
extern "C" {
void __cdecl AsmDrawWallFast(byte *vmem, int count, long z_fp, long z_step,
                             const byte *tex, const byte *slut, int is_tall);
void __cdecl AsmDrawWallBlend(byte *vmem, int count, long z_fp, long z_step,
                              const byte *tex, const byte *btex,
                              const byte *slut, int is_tall,
                              const byte *blend_lut);
void __cdecl AsmDrawVaultSpan(byte *vmem, int count, long z_fp, long z_step,
                              long v_fp, long v_step, const byte *tex_base,
                              const byte *slut, int mode);
void __cdecl AsmDrawVaultSpanBlend(byte *vmem, int count, long z_fp, long z_step,
                                   long v_fp, long v_step, const byte *tex_base,
                                   const byte *btex_base, const byte *slut,
                                   int mode, const byte *blend_lut);
void __cdecl AsmDrawPlaneRow(byte *dst, int row_bytes, long wx, long wy,
                             long step4_x, long step4_y, const word *map0,
                             byte **area_ftex, const byte *area_dark,
                             const byte *lit_slut, const byte *dark_slut,
                             const byte *cur_ftex, const byte *cur_slut,
                             byte *const *tile_ftex);
void __cdecl AsmDrawPlaneRowMip16(byte *dst, int row_bytes, long wx, long wy,
                                  long step4_x, long step4_y, const word *map0,
                                  byte **area_ftex, const byte *area_dark,
                                  const byte *lit_slut, const byte *dark_slut,
                                  const byte *cur_ftex, const byte *cur_slut,
                                  byte *const *tile_ftex);
void __cdecl AsmDrawPlaneRowMip8(byte *dst, int row_bytes, long wx, long wy,
                                 long step4_x, long step4_y, const word *map0,
                                 byte **area_ftex, const byte *area_dark,
                                 const byte *lit_slut, const byte *dark_slut,
                                 const byte *cur_ftex, const byte *cur_slut,
                                 byte *const *tile_ftex);
int __cdecl AsmPatchPointLightSpan(
                             byte *dst, int count, long wx, long wy,
                             long step4_x, long step4_y,
                             byte *const *tile_ptrs, const word *map0,
                             const byte *area_dark, const byte *const *luts6,
                             const void *asm_pls, const byte *layer_pl_ok,
                             const byte *tile_pl_cnt, const byte *tile_pl_ids,
                             const byte *tile_pl_rval2, int player_dark);
}
#endif
static int col_shade_level = -1;
static boolean col_force_shade = false;
static byte *col_blend_tex = NULL;
static int col_blend_level = 0;
static boolean col_dark_room = false;
static int col_z_tex_shift = 0;
static boolean col_z_tex_double = false;
static boolean col_mirror_top = false;
static void BuildWallShadeLUT(void);
static void BuildTexAvgColors(void);
static byte LookupTexAvgColor(const byte *tex);
static byte tex_avg_color[MAXWALLTILES * 2];
static boolean tex_avg_built = false;

static void FillColSpanDown(byte *vmem, int cnt, byte col)
{
   while(cnt-- > 0)
   {
      *vmem = col;
      vmem += 320;
   }
}

static byte Blend50(byte c1, byte c2);
static byte blend50_lut[256][256];
static byte blend50_valid[256][32];
#ifdef USE_ASM
static boolean blend50_full_built = false;
static void BuildFullBlend50LUT(void);
#endif

static inline byte FastBlend50Func(byte c1, byte c2)
{
   if(c1 == c2)
      return c1;
   if(blend50_valid[c1][c2 >> 3] & (1 << (c2 & 7)))
      return blend50_lut[c1][c2];
   return Blend50(c1, c2);
}
#define FAST_BLEND50(c1, c2) FastBlend50Func((c1), (c2))

static byte col_blend_buf[64];

static byte *BuildColBlendBuf64(const byte *t1, const byte *t2, int bl)
{
   int r;
#ifdef USE_ASM
   if(!blend50_full_built)
      BuildFullBlend50LUT();
#endif
   if(bl == 4)
   {
      for(r = 0; r < 64; r++)
      {
         byte c1 = t1[r], c2 = t2[r];
#ifdef USE_ASM
         col_blend_buf[r] = (c1 == c2) ? c1 : blend50_lut[c1][c2];
#else
         col_blend_buf[r] = FastBlend50Func(c1, c2);
#endif
      }
   }
   else if(bl == 2)
   {
      for(r = 0; r < 64; r++)
      {
         byte c1 = t1[r], c2 = t2[r];
#ifdef USE_ASM
         col_blend_buf[r] = (c1 == c2) ? c1 : blend50_lut[c1][blend50_lut[c1][c2]];
#else
         col_blend_buf[r] = (c1 == c2) ? c1 : FastBlend50Func(c1, FastBlend50Func(c1, c2));
#endif
      }
   }
   else if(bl == 6)
   {
      for(r = 0; r < 64; r++)
      {
         byte c1 = t1[r], c2 = t2[r];
#ifdef USE_ASM
         col_blend_buf[r] = (c1 == c2) ? c1 : blend50_lut[c2][blend50_lut[c1][c2]];
#else
         col_blend_buf[r] = (c1 == c2) ? c1 : FastBlend50Func(c2, FastBlend50Func(c1, c2));
#endif
      }
   }
   else if(bl == 1)
   {
      for(r = 0; r < 64; r++)
      {
         byte c1 = t1[r], c2 = t2[r];
#ifdef USE_ASM
         col_blend_buf[r] = (c1 == c2) ? c1 : blend50_lut[c1][blend50_lut[c1][blend50_lut[c1][c2]]];
#else
         byte m = FastBlend50Func(c1, c2);
         col_blend_buf[r] = (c1 == c2) ? c1 : FastBlend50Func(c1, FastBlend50Func(c1, m));
#endif
      }
   }
   else if(bl == 7)
   {
      for(r = 0; r < 64; r++)
      {
         byte c1 = t1[r], c2 = t2[r];
#ifdef USE_ASM
         col_blend_buf[r] = (c1 == c2) ? c1 : blend50_lut[c2][blend50_lut[c2][blend50_lut[c1][c2]]];
#else
         byte m = FastBlend50Func(c1, c2);
         col_blend_buf[r] = (c1 == c2) ? c1 : FastBlend50Func(c2, FastBlend50Func(c2, m));
#endif
      }
   }
   else if(bl == 5)
   {
      for(r = 0; r < 64; r++)
      {
         byte c1 = t1[r], c2 = t2[r];
#ifdef USE_ASM
         byte m = blend50_lut[c1][c2];
         col_blend_buf[r] = (c1 == c2) ? c1 : blend50_lut[m][blend50_lut[c2][m]];
#else
         byte m = FastBlend50Func(c1, c2);
         col_blend_buf[r] = (c1 == c2) ? c1 : FastBlend50Func(m, FastBlend50Func(c2, m));
#endif
      }
   }
   else
   {
      for(r = 0; r < 64; r++)
      {
         byte c1 = t1[r], c2 = t2[r];
#ifdef USE_ASM
         byte m = blend50_lut[c1][c2];
         col_blend_buf[r] = (c1 == c2) ? c1 : blend50_lut[m][blend50_lut[c1][m]];
#else
         byte m = FastBlend50Func(c1, c2);
         col_blend_buf[r] = (c1 == c2) ? c1 : FastBlend50Func(m, FastBlend50Func(c1, m));
#endif
      }
   }
   return col_blend_buf;
}

static signed char fog_lut[1024];
static int fog_lut_vh = -1;
static byte sqrt_lut[81][81];
static byte atan_qcol_lut[65][65];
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

static unsigned long isqrt32(unsigned long n)
{
   unsigned long res = 0;
   unsigned long bit = 1UL << 30;
   while(bit > n) bit >>= 2;
   while(bit != 0)
   {
      if(n >= res + bit)
      {
         n -= res + bit;
         res = (res >> 1) + bit;
      }
      else
         res >>= 1;
      bit >>= 2;
   }
   return res;
}

static unsigned long isqrt64(unsigned __int64 n)
{
   unsigned __int64 res = 0;
   unsigned __int64 bit = (unsigned __int64)1 << 62;
   while(bit > n) bit >>= 2;
   while(bit != 0)
   {
      if(n >= res + bit)
      {
         n -= res + bit;
         res = (res >> 1) + bit;
      }
      else
         res >>= 1;
      bit >>= 2;
   }
   return (unsigned long)res;
}

static const byte atan_oct_lut[65] = {
   0, 1, 1, 2, 3, 3, 4, 4, 5, 6, 6, 7, 8, 8, 9, 9,
   10, 11, 11, 12, 12, 13, 13, 14, 15, 15, 16, 16, 17, 17, 18, 18,
   19, 19, 20, 20, 21, 21, 22, 22, 23, 23, 24, 24, 25, 25, 25, 26,
   26, 27, 27, 27, 28, 28, 29, 29, 29, 30, 30, 30, 31, 31, 31, 32, 32
};

static int FastAtan256(long dx, long dy)
{
   long adx = (dx < 0) ? -dx : dx;
   long ady = (dy < 0) ? -dy : dy;
   int q_ang, ang256;
   if(adx >= ady)
   {
      if(adx > 0)
      {
         int idx = (int)((ady << 6) / adx);
         if(idx > 64) idx = 64;
         q_ang = (int)atan_oct_lut[idx];
      }
      else
         q_ang = 0;
   }
   else
   {
      int idx = (int)((adx << 6) / ady);
      if(idx > 64) idx = 64;
      q_ang = 64 - (int)atan_oct_lut[idx];
   }
   if(dx >= 0)
      ang256 = (dy >= 0) ? (128 + q_ang) : (128 - q_ang);
   else
      ang256 = (dy >= 0) ? (256 - q_ang) : q_ang;
   return ang256;
}

static void BuildFastMathLUTs(void)
{
   int i, j;
   for(i = 0; i < 81; i++)
      for(j = 0; j < 81; j++)
         sqrt_lut[i][j] = (byte)sqrt((double)(i * i + j * j));
   for(i = 0; i < 65; i++)
      for(j = 0; j < 65; j++)
      {
         if(i == 0 && j == 0)
            atan_qcol_lut[0][0] = 0;
         else
         {
            int tc = (int)(atan2((double)j, (double)i) * (64.0 / 1.5707963267948966));
            if(tc < 0) tc = 0;
            else if(tc > 63) tc = 63;
            atan_qcol_lut[i][j] = (byte)tc;
         }
      }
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
   if(automap_mode == 3 || tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return false;
   t = *(mapsegs[0] + (ty << mapshift) + tx);
   if(t >= AREATILE && t < AREATILE + NUMAREAS)
      return !area_has_lamp[t - AREATILE];
   if(player && player->areanumber < NUMAREAS)
      return !area_has_lamp[player->areanumber];
   return false;
}

static long col_pl_wx = -999999L, col_pl_wy = -999999L;
static byte col_pl_vis[MAX_POINT_LIGHTS];
static byte pl_has_bridge[MAX_POINT_LIGHTS];
static int pl_bridge_map = -1;
static int pl_bridge_cnt = -1;

typedef struct {
   short wz;
   long d2_xy;
   byte pl_idx;
   byte has_bridge;
} col_pl_act_t;
static col_pl_act_t col_pl_act[MAX_POINT_LIGHTS];
static int col_pl_act_cnt = 0;

static void InitPointLightBridges(void)
{
   int i, dx, dy;
   int cur_m = gamestate.episode * 10 + mapon;
   if(pl_bridge_map == cur_m && pl_bridge_cnt == point_light_cnt)
      return;
   pl_bridge_map = cur_m;
   pl_bridge_cnt = point_light_cnt;
   for(i = 0; i < point_light_cnt; i++)
   {
      const pointlight_t *pl = &point_lights[i];
      byte has_b = 0;
      for(dy = -2; dy <= 2 && !has_b; dy++)
      {
         int ny = (int)pl->ty + dy;
         if((unsigned)ny >= (unsigned)mapheight) continue;
         for(dx = -2; dx <= 2; dx++)
         {
            int nx = (int)pl->tx + dx;
            if((unsigned)nx < (unsigned)mapwidth && tileheight[nx][ny].special == CELL_BRIDGE)
            {
               has_b = 1;
               break;
            }
         }
      }
      pl_has_bridge[i] = has_b;
      if(has_b)
      {
         for(dy = -2; dy <= 2; dy++)
         {
            int ny = (int)pl->ty + dy;
            if((unsigned)ny >= (unsigned)mapheight) continue;
            for(dx = -2; dx <= 2; dx++)
            {
               int nx = (int)pl->tx + dx;
               if((unsigned)nx < (unsigned)mapwidth && pl->reach[dy + 2][dx + 2])
                  tile_light_rval2[nx][ny] = 1;
            }
         }
      }
   }
}

static void BridgeDeckZ(int bx, int by, short *out_bot, short *out_top)
{
   short top_z = opt_high_ceil ? tileheight[bx][by].sp_topz : TILE_UNIT_HEIGHT;
   short bot_z = (short)(top_z - 8);
   if(bot_z < tileheight[bx][by].floorz)
      bot_z = tileheight[bx][by].floorz;
   *out_bot = bot_z;
   *out_top = top_z;
}

static boolean BridgeDeckContains64(int bx, int by, long px64, long py64, short *out_bot, short *out_top)
{
   byte mask;
   long rx, ry;
   if((unsigned)bx >= (unsigned)mapwidth || (unsigned)by >= (unsigned)mapheight)
      return false;
   if(tileheight[bx][by].special != CELL_BRIDGE)
      return false;
   mask = tilefillet[bx][by];
   rx = px64 & 63L;
   ry = py64 & 63L;
   if((mask & 0x20) && (rx < 16L || rx > 48L))
      return false;
   if((mask & 0x40) && (ry < 16L || ry > 48L))
      return false;
   BridgeDeckZ(bx, by, out_bot, out_top);
   return true;
}

static boolean TestBridgeRayAtTile(int bx, int by, const pointlight_t *pl, long x64, long y64, long z64, long dz)
{
   short sb, st, sb2, st2;
   long z_mid, ix, iy;
   if((unsigned)bx >= (unsigned)mapwidth || (unsigned)by >= (unsigned)mapheight)
      return false;
   if(tileheight[bx][by].special != CELL_BRIDGE)
      return false;
   BridgeDeckZ(bx, by, &sb, &st);
   if(!(((long)pl->wz > (long)st && z64 <= (long)sb) ||
        ((long)pl->wz < (long)sb && z64 >= (long)st)))
      return false;
   z_mid = ((long)sb + (long)st) >> 1;
   ix = pl->x64 + ((x64 - pl->x64) * (z_mid - (long)pl->wz)) / dz;
   iy = pl->y64 + ((y64 - pl->y64) * (z_mid - (long)pl->wz)) / dz;
   if(BridgeDeckContains64((int)(ix >> 6), (int)(iy >> 6), ix, iy, &sb2, &st2))
   {
      if(((long)pl->wz > (long)st2 && z64 <= (long)sb2) ||
         ((long)pl->wz < (long)sb2 && z64 >= (long)st2))
         return true;
   }
   return false;
}

static boolean IsPointLightBridgeBlocked(int i, long x64, long y64, long z64)
{
   const pointlight_t *pl = &point_lights[i];
   long dz = z64 - (long)pl->wz;
   int tx, ty, ltx, lty;
   short sb, st;
   if(dz == 0L)
      return false;
   tx = (int)(x64 >> 6);
   ty = (int)(y64 >> 6);
   if(BridgeDeckContains64(tx, ty, x64, y64, &sb, &st))
   {
      if(z64 >= (long)sb - 1L && z64 <= (long)st + 1L)
      {
         if(((long)pl->wz > (long)st && z64 <= (long)sb) ||
            ((long)pl->wz < (long)sb && z64 >= (long)st))
            return true;
      }
      if(TestBridgeRayAtTile(tx, ty, pl, x64, y64, z64, dz))
         return true;
   }
   ltx = (int)pl->tx;
   lty = (int)pl->ty;
   if((ltx != tx || lty != ty) && TestBridgeRayAtTile(ltx, lty, pl, x64, y64, z64, dz))
      return true;
   if(tx != ltx || ty != lty)
   {
      int m1x = (int)((pl->x64 + (x64 - pl->x64) / 3L) >> 6);
      int m1y = (int)((pl->y64 + (y64 - pl->y64) / 3L) >> 6);
      int m2x = (int)((pl->x64 + ((x64 - pl->x64) * 2L) / 3L) >> 6);
      int m2y = (int)((pl->y64 + ((y64 - pl->y64) * 2L) / 3L) >> 6);
      if((m1x != tx || m1y != ty) && (m1x != ltx || m1y != lty) &&
         TestBridgeRayAtTile(m1x, m1y, pl, x64, y64, z64, dz))
         return true;
      if((m2x != tx || m2y != ty) && (m2x != ltx || m2y != lty) && (m2x != m1x || m2y != m1y) &&
         TestBridgeRayAtTile(m2x, m2y, pl, x64, y64, z64, dz))
         return true;
   }
   return false;
}

static int EvalColPointLightZ(long z64)
{
   int k, best = 0;
   for(k = 0; k < col_pl_act_cnt; k++)
   {
      long dz = z64 - (long)col_pl_act[k].wz;
      long d2;
      if(dz < -160L || dz > 160L)
         continue;
      if(col_pl_act[k].has_bridge && IsPointLightBridgeBlocked((int)col_pl_act[k].pl_idx, col_pl_wx, col_pl_wy, z64))
         continue;
      dz >>= 1;
      d2 = col_pl_act[k].d2_xy + dz * dz;
      if(d2 > 9216L)
         continue;
      if(d2 <= 1024L)
         return 3;
      if(best < 2 && d2 <= 4096L)
         best = 2;
      else if(best < 1)
         best = 1;
   }
   return best;
}

static int EvalPointLightBoost(long x64, long y64, long z64, int reach_tx, int reach_ty)
{
   int k, best = 0;
   boolean use_col_vis;
   byte reach_sp;
   byte tcnt;
   int n;
   if(!opt_lights || point_light_cnt <= 0)
      return 0;
   if((unsigned)reach_tx >= (unsigned)mapwidth || (unsigned)reach_ty >= (unsigned)mapheight)
      return 0;
   tcnt = tile_light_cnt[reach_tx][reach_ty];
   if(tcnt == 0)
      return 0;
   use_col_vis = (x64 == col_pl_wx && y64 == col_pl_wy);
   reach_sp = tileheight[reach_tx][reach_ty].special;
   n = (tcnt == 255) ? point_light_cnt : (int)tcnt;
   for(k = 0; k < n; k++)
   {
      int i = (tcnt == 255) ? k : (int)tile_light_ids[reach_tx][reach_ty][k];
      const pointlight_t *pl = &point_lights[i];
      int dx_t = reach_tx - (int)pl->tx;
      int dy_t = reach_ty - (int)pl->ty;
      byte rval;
      long dx, dy, dz, d2;
      if(dx_t < -2 || dx_t > 2 || dy_t < -2 || dy_t > 2)
         continue;
      rval = pl->reach[dy_t + 2][dx_t + 2];
      if(!rval)
         continue;
      dx = x64 - pl->x64;
      if(dx < -96L || dx > 96L) continue;
      dy = y64 - pl->y64;
      if(dy < -96L || dy > 96L) continue;
      dz = z64 - (long)pl->wz;
      if(dz < -160L || dz > 160L) continue;
      dz >>= 1;
      d2 = dx * dx + dy * dy + dz * dz;
      if(d2 > 9216L)
         continue;
      if(best >= 2 && d2 > 1024L)
         continue;
      if(best >= 1 && d2 > 4096L)
         continue;
      if(use_col_vis)
      {
         if(!col_pl_vis[i])
            continue;
      }
      else if(rval == 2 && (dx_t != 0 || dy_t != 0 || reach_sp == CELL_WALL_NICHE || reach_sp == CELL_DIAG45))
      {
         if(!IsPointLightVisible2D((int)pl->tx, (int)pl->ty, pl->x64, pl->y64, x64, y64))
            continue;
      }
      if(pl_has_bridge[i] && IsPointLightBridgeBlocked(i, x64, y64, z64))
         continue;
      if(d2 <= 1024L)
         return 3;
      else if(d2 <= 4096L)
         best = 2;
      else
         best = 1;
   }
   return best;
}

static boolean HasPointLightNearCol(long x64, long y64, long los_x64, long los_y64, int reach_tx, int reach_ty,
                                    int z_lo, int z_hi)
{
   int k, n;
   byte tcnt;
   boolean any = false;
   if(!opt_lights || point_light_cnt <= 0)
      return false;
   if((unsigned)reach_tx >= (unsigned)mapwidth || (unsigned)reach_ty >= (unsigned)mapheight)
      return false;
   tcnt = tile_light_cnt[reach_tx][reach_ty];
   if(tcnt == 0)
      return false;
   col_pl_wx = x64;
   col_pl_wy = y64;
   col_pl_act_cnt = 0;
   if(tcnt == 255)
   {
      memset(col_pl_vis, 0, (size_t)point_light_cnt);
      n = point_light_cnt;
   }
   else
      n = (int)tcnt;
   for(k = 0; k < n; k++)
   {
      int i = (tcnt == 255) ? k : (int)tile_light_ids[reach_tx][reach_ty][k];
      const pointlight_t *pl = &point_lights[i];
      int dx_t = reach_tx - (int)pl->tx;
      int dy_t = reach_ty - (int)pl->ty;
      byte rval;
      long dx, dy, dz_c, d2_xy;
      col_pl_vis[i] = 0;
      if(dx_t < -2 || dx_t > 2 || dy_t < -2 || dy_t > 2)
         continue;
      rval = pl->reach[dy_t + 2][dx_t + 2];
      if(!rval)
         continue;
      dz_c = ((long)pl->wz < (long)z_lo) ? ((long)z_lo - (long)pl->wz)
           : (((long)pl->wz > (long)z_hi) ? ((long)pl->wz - (long)z_hi) : 0L);
      if(dz_c > 160L)
         continue;
      dx = x64 - pl->x64;
      if(dx < -96L || dx > 96L) continue;
      dy = y64 - pl->y64;
      if(dy < -96L || dy > 96L) continue;
      dz_c >>= 1;
      d2_xy = dx * dx + dy * dy;
      if(d2_xy + dz_c * dz_c > 9216L)
         continue;
      if(rval == 2 && !IsPointLightVisible2D((int)pl->tx, (int)pl->ty, pl->x64, pl->y64, los_x64, los_y64))
         continue;
      if(pl_has_bridge[i] &&
         IsPointLightBridgeBlocked(i, x64, y64, (long)z_lo) &&
         IsPointLightBridgeBlocked(i, x64, y64, (long)z_hi))
         continue;
      col_pl_vis[i] = 1;
      if(col_pl_act_cnt < MAX_POINT_LIGHTS)
      {
         col_pl_act[col_pl_act_cnt].wz = pl->wz;
         col_pl_act[col_pl_act_cnt].d2_xy = d2_xy;
         col_pl_act[col_pl_act_cnt].pl_idx = (byte)i;
         col_pl_act[col_pl_act_cnt].has_bridge = pl_has_bridge[i];
         col_pl_act_cnt++;
      }
      any = true;
   }
   return any;
}

static byte *GetPointLightLUT(int base_shade, boolean is_dark, int boost)
{
   if(!wall_shade_built)
      BuildWallShadeLUT();
   if(boost <= 0)
   {
      if(base_shade >= 0)
         return is_dark ? dark_wall_shade_lut[base_shade] : wall_shade_lut[base_shade];
      return is_dark ? half_bright_lut : NULL;
   }
   if(is_dark)
   {
      if(boost == 3)
         return (base_shade >= 6) ? light_glow_lut[1] : light_glow_lut[2];
      if(boost == 2)
         return (base_shade >= 6) ? ident_lut : light_glow_lut[0];
      if(base_shade <= 0) return wall_shade_lut[0];
      if(base_shade <= 3) return wall_shade_lut[1];
      if(base_shade <= 5) return wall_shade_lut[2];
      return wall_shade_lut[3];
   }
   if(boost == 3)
      return (base_shade >= 6) ? light_glow_lut[1] : light_glow_lut[2];
   if(boost == 2)
      return (base_shade >= 5) ? light_glow_lut[0] : light_glow_lut[1];
   if(base_shade <= 2) return light_glow_lut[0];
   if(base_shade <= 5) return ident_lut;
   return wall_shade_lut[1];
}

static boolean IsDarkShadowCell(int tx, int ty)
{
   word t;
   if(!opt_room_light)
      return false;
   if((unsigned)tx >= (unsigned)mapwidth || (unsigned)ty >= (unsigned)mapheight)
      return false;
   if(tileheight[tx][ty].flags & TH_SKY)
      return false;
   t = *(mapsegs[0] + (ty << mapshift) + tx);
   if(t == (word)(AREATILE + 2))
      return true;
   return IsCellDark(tx, ty);
}

static int ShadowStrengthAtR2(long r2, const long *thresh);
static boolean LightHasLOS3D(long lx64, long ly64, long lz64, long tx64, long ty64, long tz64);
static unsigned long sh_los_key[512];
static byte sh_los_val[512];
static boolean CachedShadowLOS(byte is_wall, int sh_idx, long rx64, long ry64, long rz64,
                               long tx64, long ty64, long tz64)
{
   unsigned long qx = (unsigned long)(tx64 >> 4) & 0x3FFUL;
   unsigned long qy = (unsigned long)(ty64 >> 4) & 0xFFUL;
   unsigned long qz = is_wall ? ((unsigned long)(tz64 >> 4) & 0x1FUL) : 0UL;
   unsigned long k = ((unsigned long)is_wall << 30) | ((unsigned long)(sh_idx & 0x7F) << 23) |
                     (qz << 18) | (qy << 10) | qx;
   unsigned int slot = (unsigned int)((k ^ (k >> 9) ^ (k >> 18)) & 511UL);
   if(sh_los_key[slot] == k)
      return (boolean)(sh_los_val[slot] != 0);
   {
      boolean res = LightHasLOS3D(rx64, ry64, rz64, tx64, ty64, tz64);
      sh_los_key[slot] = k;
      sh_los_val[slot] = res ? 1 : 0;
      return res;
   }
}

#define MAX_COL_WSH 16
typedef struct {
   short ws_idx;
   short los_z_lo;
   short los_z_hi;
   byte u;
   byte bot_r;
   byte strength;
   byte los_mode;
   long t_fp;
} col_ws_act_t;
static col_ws_act_t col_ws_act[MAX_COL_WSH];
static int col_ws_act_cnt = 0;

static boolean HasWallShadowNearCol(long w_x64, long w_y64, long los_x64, long los_y64,
                                    int reach_tx, int reach_ty, int zbot, int ztop)
{
   int i, tx = (int)(w_x64 >> 6), ty = (int)(w_y64 >> 6);
   boolean reach_valid = false, need_2d_chk = false;
   col_ws_act_cnt = 0;
   if(!opt_shadows || wall_shadow_cnt <= 0)
      return false;
   if((unsigned)reach_tx < (unsigned)mapwidth && (unsigned)reach_ty < (unsigned)mapheight)
   {
      if(!IsDarkShadowCell(reach_tx, reach_ty))
         return false;
      reach_valid = true;
      {
         byte reach_sp = tileheight[reach_tx][reach_ty].special;
         need_2d_chk = (reach_sp == CELL_WALL_NICHE || reach_sp == CELL_DIAG45);
      }
   }
   if(((unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight && wall_shadow_tile[tx][ty]) ||
      (reach_valid && wall_shadow_tile[reach_tx][reach_ty]))
   {
      for(i = 0; i < wall_shadow_cnt; i++)
      {
         const wall_shadow_t *ws = &wall_shadows[i];
         long dx, dy, fwd14, fden, t_fp, side14, sv, r2;
         long zc0, zc1, dz_lo, dz_hi;
         int u, s;
         byte l_mode = 2;
         short lz_lo = -32000, lz_hi = 32000;
         if((reach_tx < ws->min_tx || reach_tx > ws->max_tx || reach_ty < ws->min_ty || reach_ty > ws->max_ty) &&
            (tx < ws->min_tx || tx > ws->max_tx || ty < ws->min_ty || ty > ws->max_ty))
            continue;
         if((long)zbot > (long)ws->lz && ws->skip_above)
            continue;
         if((long)ztop < (long)ws->lz && ws->skip_below)
            continue;
         dx = w_x64 - ws->lx64;
         dy = w_y64 - ws->ly64;
         if(dx < -640L || dx > 640L || dy < -640L || dy > 640L)
            continue;
         fwd14 = dx * ws->ux_fp + dy * ws->uy_fp;
         if(fwd14 <= ws->d_xy_min_fp || fwd14 > ws->max_fwd_fp)
            continue;
         r2 = dx * dx + dy * dy;
         s = ShadowStrengthAtR2(r2, ws->sh_r2_thresh);
         if(s < 0)
            continue;
         s += (int)ws->fade_shift;
         if(s >= SHADOW_LEVELS)
            continue;
         fden = fwd14 >> 6;
         if(fden <= 0L)
            continue;
         t_fp = ws->d_xy_num / fden;
         if(t_fp > 8192L) t_fp = 8192L;
         side14 = dx * ws->rx_fp + dy * ws->ry_fp;
         sv = (side14 >> 7) * t_fp;
         u = 32 + ((sv >= 0L) ? (int)((sv + 524288L) >> 20) : -(int)((-sv + 524288L) >> 20));
         if(u < (int)ws->fc->sh_min_u || u > (int)ws->fc->sh_max_u)
            continue;
         zc0 = ((long)ws->lz << 13) + ((long)zbot - (long)ws->lz) * t_fp;
         zc1 = ((long)ws->lz << 13) + ((long)ztop - (long)ws->lz) * t_fp;
         dz_lo = ((zc0 < zc1) ? zc0 : zc1) - ((long)ws->cz64 << 13);
         dz_hi = ((zc0 > zc1) ? zc0 : zc1) - ((long)ws->cz64 << 13);
         if(dz_hi < -((long)ws->h_spr << 14) || dz_lo > ((long)ws->h_spr << 15))
            continue;
         if(reach_valid)
         {
            boolean l_lo, l_hi;
            long ref_x = ws->solid_src ? ws->src_x64 : ws->lx64;
            long ref_y = ws->solid_src ? ws->src_y64 : ws->ly64;
            long ref_z = ws->solid_src ? ((long)ws->cz64 + 8L) : (long)ws->lz;
            if(need_2d_chk &&
               !IsPointLightVisible2D((int)(ref_x >> 6), (int)(ref_y >> 6), ref_x, ref_y, los_x64, los_y64))
               continue;
            l_lo = LightHasLOS3D(ref_x, ref_y, ref_z, los_x64, los_y64, (long)zbot);
            l_hi = LightHasLOS3D(ref_x, ref_y, ref_z, los_x64, los_y64, (long)ztop);
            if(l_lo && l_hi)
            {
               l_mode = 2;
            }
            else if(l_lo && !l_hi)
            {
               int a = zbot, b = ztop;
               while(b - a > 1)
               {
                  int mid = (a + b) >> 1;
                  if(LightHasLOS3D(ref_x, ref_y, ref_z, los_x64, los_y64, (long)mid))
                     a = mid;
                  else
                     b = mid;
               }
               l_mode = 2;
               lz_hi = (short)a;
            }
            else if(!l_lo && l_hi)
            {
               int a = zbot, b = ztop;
               while(b - a > 1)
               {
                  int mid = (a + b) >> 1;
                  if(LightHasLOS3D(ref_x, ref_y, ref_z, los_x64, los_y64, (long)mid))
                     b = mid;
                  else
                     a = mid;
               }
               l_mode = 2;
               lz_lo = (short)b;
            }
            else if(!LightHasLOS3D(ref_x, ref_y, ref_z, los_x64, los_y64, (long)((zbot + ztop) >> 1)))
               continue;
            else
               l_mode = 1;
         }
         if(col_ws_act_cnt < MAX_COL_WSH)
         {
            col_ws_act_t *c = &col_ws_act[col_ws_act_cnt++];
            c->ws_idx = (short)i;
            c->los_z_lo = lz_lo;
            c->los_z_hi = lz_hi;
            c->u = (byte)u;
            c->bot_r = (ws->fc->sh_bot_row > 0) ? ws->fc->sh_bot_row : (byte)63;
            c->strength = (byte)s;
            c->los_mode = l_mode;
            c->t_fp = t_fp;
         }
      }
   }
   return (col_ws_act_cnt > 0);
}

static int EvalColWallShadowZ(long wz64, long los_x64, long los_y64)
{
   int k, best = -1;
   for(k = 0; k < col_ws_act_cnt; k++)
   {
      const col_ws_act_t *c = &col_ws_act[k];
      const wall_shadow_t *ws = &wall_shadows[c->ws_idx];
      long zc13, dz13, dz9, vv;
      int v, idx, bot_r, s;
      if(best >= 0 && (int)c->strength >= best)
         continue;
      if(c->los_mode == 2 && (wz64 < (long)c->los_z_lo || wz64 > (long)c->los_z_hi))
         continue;
      if(wz64 > (long)ws->lz && ws->skip_above)
         continue;
      if(wz64 < (long)ws->lz && ws->skip_below)
         continue;
      bot_r = (int)c->bot_r;
      zc13 = ((long)ws->lz << 13) + (wz64 - (long)ws->lz) * c->t_fp;
      dz13 = zc13 - ((long)ws->cz64 << 13);
      if(dz13 < -((long)ws->h_spr << 14) || dz13 > ((long)ws->h_spr << 15))
         continue;
      dz9 = dz13 >> 4;
      vv = dz9 * ws->bot_r_inv_h_fp;
      v = bot_r - ((vv >= 0L) ? (int)((vv + 1048576L) >> 21) : -(int)((-vv + 1048576L) >> 21));
      if(v < (int)ws->fc->sh_top_row || v > bot_r)
         continue;
      idx = (v << 6) + (int)c->u;
      if(ws->fc->sh_mask[idx >> 3] & (1 << (idx & 7)))
      {
         if(c->los_mode == 1)
         {
            long ref_x = ws->solid_src ? ws->src_x64 : ws->lx64;
            long ref_y = ws->solid_src ? ws->src_y64 : ws->ly64;
            long ref_z = ws->solid_src ? ((long)ws->cz64 + 8L) : (long)ws->lz;
            if(!CachedShadowLOS(1, c->ws_idx, ref_x, ref_y, ref_z, los_x64, los_y64, wz64))
               continue;
         }
         s = (int)c->strength;
         best = s;
         if(best == 0)
            return 0;
      }
   }
   return best;
}

static int ShadowStrengthAtDist(double d_from_light, double zero_dist)
{
   double t;
   int s;
   if(zero_dist <= 0.0 || d_from_light >= zero_dist)
      return -1;
   if(d_from_light <= 0.0)
      return 0;
   t = sqrt(d_from_light / zero_dist);
   s = (int)(t * (double)SHADOW_LEVELS);
   if(s < 0) s = 0;
   if(s >= SHADOW_LEVELS) s = SHADOW_LEVELS - 1;
   return s;
}

static void FillShadowR2Thresh(long *out, double zero_dist)
{
   int s;
   for(s = 0; s < SHADOW_LEVELS; s++)
   {
      double frac = (double)(s + 1) / (double)SHADOW_LEVELS;
      double d = zero_dist * frac * frac;
      double r2 = d * d;
      out[s] = (r2 > 2000000000.0) ? 2000000000L : (long)r2;
   }
}

static int ShadowStrengthAtR2(long r2, const long *thresh)
{
   int s;
   if(r2 >= thresh[SHADOW_LEVELS - 1])
      return -1;
   for(s = 0; s < SHADOW_LEVELS - 1; s++)
   {
      if(r2 < thresh[s])
         return s;
   }
   return SHADOW_LEVELS - 1;
}

static boolean LightHasLOS3D(long lx64, long ly64, long lz64, long tx64, long ty64, long tz64);
static int EvalFloorShadowAt(long fx64, long fy64, short fz64, int tx, int ty);

static int EvalWallShadowAtPoint(long wx64, long wy64, long wz64, int reach_tx, int reach_ty,
                                 long los_x64, long los_y64)
{
   int i, best = -1;
   int pt_tx = (int)(wx64 >> 6), pt_ty = (int)(wy64 >> 6);
   byte reach_sp = 0;
   boolean need_2d_chk = false;
   if((unsigned)reach_tx < (unsigned)mapwidth && (unsigned)reach_ty < (unsigned)mapheight)
   {
      if(!IsDarkShadowCell(reach_tx, reach_ty))
         return -1;
      reach_sp = tileheight[reach_tx][reach_ty].special;
      need_2d_chk = (reach_sp == CELL_WALL_NICHE || reach_sp == CELL_DIAG45);
   }
   for(i = 0; i < wall_shadow_cnt; i++)
   {
      const wall_shadow_t *ws = &wall_shadows[i];
      long dx, dy, fwd14, t_fp, side14, sv, zc13, dz13, dz9, vv, r2;
      int u, v, idx, bot_r;
      if((reach_tx < ws->min_tx || reach_tx > ws->max_tx || reach_ty < ws->min_ty || reach_ty > ws->max_ty) &&
         (pt_tx < ws->min_tx || pt_tx > ws->max_tx || pt_ty < ws->min_ty || pt_ty > ws->max_ty))
         continue;
      if(wz64 > (long)ws->lz && ws->skip_above)
         continue;
      if(wz64 < (long)ws->lz && ws->skip_below)
         continue;
      dx = wx64 - ws->lx64;
      dy = wy64 - ws->ly64;
      if(dx < -640L || dx > 640L || dy < -640L || dy > 640L)
         continue;
      fwd14 = dx * ws->ux_fp + dy * ws->uy_fp;
      if(fwd14 <= ws->d_xy_min_fp || fwd14 > ws->max_fwd_fp)
         continue;
      {
         long fden = fwd14 >> 6;
         if(fden <= 0L) continue;
         t_fp = ws->d_xy_num / fden;
         if(t_fp > 8192L) t_fp = 8192L;
      }
      side14 = dx * ws->rx_fp + dy * ws->ry_fp;
      sv = (side14 >> 7) * t_fp;
      u = 32 + ((sv >= 0L) ? (int)((sv + 524288L) >> 20) : -(int)((-sv + 524288L) >> 20));
      if(u < (int)ws->fc->sh_min_u || u > (int)ws->fc->sh_max_u)
         continue;
      bot_r = (ws->fc->sh_bot_row > 0) ? (int)ws->fc->sh_bot_row : 63;
      zc13 = ((long)ws->lz << 13) + (wz64 - (long)ws->lz) * t_fp;
      dz13 = zc13 - ((long)ws->cz64 << 13);
      if(dz13 < -((long)ws->h_spr << 14) || dz13 > ((long)ws->h_spr << 15))
         continue;
      dz9 = dz13 >> 4;
      vv = dz9 * ws->bot_r_inv_h_fp;
      v = bot_r - ((vv >= 0L) ? (int)((vv + 1048576L) >> 21) : -(int)((-vv + 1048576L) >> 21));
      if(v < (int)ws->fc->sh_top_row || v > bot_r)
         continue;
      idx = (v << 6) + u;
      if(ws->fc->sh_mask[idx >> 3] & (1 << (idx & 7)))
      {
         int s;
         if((unsigned)reach_tx < (unsigned)mapwidth && (unsigned)reach_ty < (unsigned)mapheight)
         {
            long ref_x = ws->solid_src ? ws->src_x64 : ws->lx64;
            long ref_y = ws->solid_src ? ws->src_y64 : ws->ly64;
            long ref_z = ws->solid_src ? ((long)ws->cz64 + 8L) : (long)ws->lz;
            if(need_2d_chk &&
               !IsPointLightVisible2D((int)(ref_x >> 6), (int)(ref_y >> 6), ref_x, ref_y, los_x64, los_y64))
               continue;
            if(!CachedShadowLOS(1, i, ref_x, ref_y, ref_z, los_x64, los_y64, wz64))
               continue;
         }
         r2 = dx * dx + dy * dy;
         s = ShadowStrengthAtR2(r2, ws->sh_r2_thresh);
         if(s >= 0)
         {
            s += (int)ws->fade_shift;
            if(s < SHADOW_LEVELS && (best < 0 || s < best))
               best = s;
            if(best == 0)
               return 0;
         }
      }
   }
   return best;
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

static boolean col_exact_hit_active = false;
static long col_exact_wx64 = 0, col_exact_wy64 = 0, col_exact_lx64 = 0, col_exact_ly64 = 0;
static int col_exact_rtx = 0, col_exact_rty = 0;

static void SetColExactHit(long wx_fp, long wy_fp, int step_x64, int step_y64)
{
   col_exact_hit_active = true;
   col_exact_wx64 = wx_fp >> 10;
   col_exact_wy64 = wy_fp >> 10;
   col_exact_lx64 = col_exact_wx64 + (long)step_x64;
   col_exact_ly64 = col_exact_wy64 + (long)step_y64;
   col_exact_rtx = (int)(col_exact_lx64 >> 6);
   col_exact_rty = (int)(col_exact_ly64 >> 6);
}

static void DrawWallSliceRaw(int x, int zbot, int ztop, int wallh, byte *tex, int yclip_top, int yclip_bot)
{
   int y1, y2, y_cur, y_start;
   int eff_shade, fog_s, prev_z;
   long z_step, z_fp;
   byte col;
   byte *vmem;
   byte *slut = NULL;
   boolean has_col_light = false;
   boolean has_col_shadow = false;
   long w_x64 = 0, w_y64 = 0, los_x64 = 0, los_y64 = 0;
   int reach_tx = 0, reach_ty = 0;
   PROF_SCOPE(PROF_DRAW_SLICE);

   if(automap_mode == 3 || ztop <= zbot || yclip_top > yclip_bot)
      return;

   if(wallh <= 0) wallh = 800;

   eff_shade = col_shade_level;
   fog_s = CalcFogShadeLevel(wallh);
   if(fog_s >= 0)
   {
      if(eff_shade < 0)
         eff_shade = fog_s;
      else if(col_force_shade)
      {
         if(fog_s > eff_shade) eff_shade = fog_s;
      }
      else
      {
         eff_shade = fog_s + (eff_shade >> 1);
         if(eff_shade > 7) eff_shade = 7;
      }
   }

   if(!opt_notex && ((opt_lights && frame_any_near_light) || (opt_shadows && frame_any_near_wshadow)))
   {
      if(col_exact_hit_active)
      {
         boolean need_pl = (opt_lights && frame_any_near_light &&
                            (unsigned)col_exact_rtx < (unsigned)mapwidth &&
                            (unsigned)col_exact_rty < (unsigned)mapheight &&
                            tile_light_cnt[col_exact_rtx][col_exact_rty] > 0);
         int wtx_c = (int)(col_exact_wx64 >> 6);
         int wty_c = (int)(col_exact_wy64 >> 6);
         boolean need_ws = (opt_shadows && frame_any_near_wshadow &&
                            (((unsigned)wtx_c < (unsigned)mapwidth && (unsigned)wty_c < (unsigned)mapheight && wall_shadow_tile[wtx_c][wty_c]) ||
                             ((unsigned)col_exact_rtx < (unsigned)mapwidth && (unsigned)col_exact_rty < (unsigned)mapheight && wall_shadow_tile[col_exact_rtx][col_exact_rty])));
         if(need_pl || need_ws)
         {
            w_x64 = col_exact_wx64;
            w_y64 = col_exact_wy64;
            los_x64 = col_exact_lx64;
            los_y64 = col_exact_ly64;
            reach_tx = col_exact_rtx;
            reach_ty = col_exact_rty;
            if(need_pl)
               has_col_light = HasPointLightNearCol(w_x64, w_y64, los_x64, los_y64, reach_tx, reach_ty, zbot, ztop);
            if(need_ws)
               has_col_shadow = HasWallShadowNearCol(w_x64, w_y64, los_x64, los_y64, reach_tx, reach_ty, zbot, ztop);
         }
      }
      else
      {
         long dist64_fp4 = (heightnumerator << 2) / (long)wallh;
         long back_fp4;
         long vx64 = viewx >> 10, vy64 = viewy >> 10;
         long dx_w, dy_w, dx_l, dy_l;
         if(!col_ray_k_ready)
         {
            long inv_cp_fp = ray_inv_cosp_fp[x];
            col_ray_kx_fp = (ray_cos_fp[col_ray_angl] * inv_cp_fp) >> 12;
            col_ray_ky_fp = -((ray_sin_fp[col_ray_angl] * inv_cp_fp) >> 12);
            col_ray_k_ready = true;
         }
         if(dist64_fp4 > 65536L) dist64_fp4 = 65536L;
         back_fp4 = (dist64_fp4 > 48L) ? (dist64_fp4 - 32L) : (dist64_fp4 >> 1);
         dx_w = dist64_fp4 * col_ray_kx_fp;
         dy_w = dist64_fp4 * col_ray_ky_fp;
         dx_l = back_fp4 * col_ray_kx_fp;
         dy_l = back_fp4 * col_ray_ky_fp;
         w_x64   = vx64 + ((dx_w >= 0L) ? ((dx_w + 0x8000L) >> 16) : -((-dx_w + 0x8000L) >> 16));
         w_y64   = vy64 + ((dy_w >= 0L) ? ((dy_w + 0x8000L) >> 16) : -((-dy_w + 0x8000L) >> 16));
         los_x64 = vx64 + ((dx_l >= 0L) ? ((dx_l + 0x8000L) >> 16) : -((-dx_l + 0x8000L) >> 16));
         los_y64 = vy64 + ((dy_l >= 0L) ? ((dy_l + 0x8000L) >> 16) : -((-dy_l + 0x8000L) >> 16));
         reach_tx = (int)(los_x64 >> 6);
         reach_ty = (int)(los_y64 >> 6);
         if((unsigned)reach_tx < (unsigned)mapwidth && (unsigned)reach_ty < (unsigned)mapheight &&
            tilemap[reach_tx][reach_ty] != 0 && !(tilemap[reach_tx][reach_ty] & 0x80) &&
            tileheight[reach_tx][reach_ty].special != CELL_WALL_NICHE &&
            tileheight[reach_tx][reach_ty].special != CELL_DIAG45)
         {
            int k_back;
            long try_fp4 = back_fp4;
            for(k_back = 0; k_back < 10 && try_fp4 > 32L; k_back++)
            {
               int ntx, nty;
               long tdx, tdy;
               try_fp4 -= 48L;
               if(try_fp4 < 16L) try_fp4 = 16L;
               tdx = try_fp4 * col_ray_kx_fp;
               tdy = try_fp4 * col_ray_ky_fp;
               los_x64 = vx64 + ((tdx >= 0L) ? ((tdx + 0x8000L) >> 16) : -((-tdx + 0x8000L) >> 16));
               los_y64 = vy64 + ((tdy >= 0L) ? ((tdy + 0x8000L) >> 16) : -((-tdy + 0x8000L) >> 16));
               ntx = (int)(los_x64 >> 6);
               nty = (int)(los_y64 >> 6);
               if((unsigned)ntx >= (unsigned)mapwidth || (unsigned)nty >= (unsigned)mapheight)
                  break;
               if(tilemap[ntx][nty] == 0 || (tilemap[ntx][nty] & 0x80) ||
                  tileheight[ntx][nty].special == CELL_WALL_NICHE ||
                  tileheight[ntx][nty].special == CELL_DIAG45)
               {
                  reach_tx = ntx;
                  reach_ty = nty;
                  break;
               }
            }
         }
         if(opt_lights && frame_any_near_light)
            has_col_light = HasPointLightNearCol(w_x64, w_y64, los_x64, los_y64, reach_tx, reach_ty, zbot, ztop);
         if(opt_shadows && frame_any_near_wshadow)
            has_col_shadow = HasWallShadowNearCol(w_x64, w_y64, los_x64, los_y64, reach_tx, reach_ty, zbot, ztop);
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
   z_fp = (long)(zbot - col_z_tex_shift) * 65536L;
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
   vmem = vbuf + y_cur * 320 + x;
   prev_z = -32000;
   col = 0;

   if(has_col_light && !has_col_shadow)
   {
      int z_t0 = (int)(z_fp >> 16);
      int z_t1 = (int)((z_fp + (long)(y_cur - y_start) * z_step) >> 16);
      int z_w0 = col_z_tex_double ? ((z_t0 >> 1) + col_z_tex_shift) : (z_t0 + col_z_tex_shift);
      int z_w1 = col_z_tex_double ? ((z_t1 >> 1) + col_z_tex_shift) : (z_t1 + col_z_tex_shift);
      int z_lo = (z_w0 < z_w1) ? z_w0 : z_w1;
      int z_hi = (z_w0 > z_w1) ? z_w0 : z_w1;
      int b0 = EvalColPointLightZ((long)z_lo);
      int b1 = EvalColPointLightZ((long)z_hi);
      if(b0 == b1)
      {
         boolean same = true;
         byte tcnt = ((unsigned)reach_tx < (unsigned)mapwidth && (unsigned)reach_ty < (unsigned)mapheight)
                     ? tile_light_cnt[reach_tx][reach_ty] : 0;
         int k, n = (tcnt == 255) ? point_light_cnt : (int)tcnt;
         for(k = 0; k < col_pl_act_cnt; k++)
         {
            if(col_pl_act[k].has_bridge)
            {
               same = false;
               break;
            }
         }
         for(k = 0; same && k < n; k++)
         {
            int li = (tcnt == 255) ? k : (int)tile_light_ids[reach_tx][reach_ty][k];
            if(col_pl_vis[li] && point_lights[li].wz > z_lo && point_lights[li].wz < z_hi)
            {
               if(EvalColPointLightZ((long)point_lights[li].wz) != b0)
               {
                  same = false;
                  break;
               }
            }
         }
         if(same)
         {
            slut = GetPointLightLUT(eff_shade, col_dark_room, b0);
            has_col_light = false;
         }
      }
   }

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
         vmem -= 320;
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
         vmem -= 320;
      }
   }
   else if(has_col_light || has_col_shadow)
   {
      byte *use_tex = tex;
      byte *use_btex = col_blend_tex;
      int use_bl = col_blend_level;
      if(use_btex && use_bl > 0 && !col_mirror_top && !col_z_tex_double)
      {
         if(use_bl >= 8)
         {
            use_tex = use_btex;
            use_btex = NULL;
            use_bl = 0;
         }
         else
         {
            use_tex = BuildColBlendBuf64(use_tex, use_btex, use_bl);
            use_btex = NULL;
            use_bl = 0;
         }
      }
      if(!has_col_shadow && !col_mirror_top &&
         (!use_btex || use_bl <= 0) &&
         !col_z_tex_double && col_pl_act_cnt == 1)
      {
         int is_tall = (ztop - zbot > 64 || (ztop - col_z_tex_shift) > 64 || (int)(z_fp >> 16) < 0) ? 1 : 0;
         long wz_0 = (long)col_pl_act[0].wz;
         long d2_0 = col_pl_act[0].d2_xy;
         int brk[6], nbrk = 0;
         int lo1 = 0, hi1 = 0, lo2 = 0, hi2 = 0, lo3 = 0, hi3 = 0;
         boolean has1 = false, has2 = false, has3 = false;
         if(d2_0 <= 9216L)
         {
            int r = 0, bit = 64;
            long rem = 9216L - d2_0;
            while(bit > 0) { if((long)(r + bit) * (long)(r + bit) <= rem) r += bit; bit >>= 1; }
            lo1 = (int)wz_0 - (r << 1); hi1 = (int)wz_0 + (r << 1) + 2; has1 = true;
         }
         if(d2_0 <= 4096L)
         {
            int r = 0, bit = 64;
            long rem = 4096L - d2_0;
            while(bit > 0) { if((long)(r + bit) * (long)(r + bit) <= rem) r += bit; bit >>= 1; }
            lo2 = (int)wz_0 - (r << 1); hi2 = (int)wz_0 + (r << 1) + 2; has2 = true;
         }
         if(d2_0 <= 1024L)
         {
            int r = 0, bit = 32;
            long rem = 1024L - d2_0;
            while(bit > 0) { if((long)(r + bit) * (long)(r + bit) <= rem) r += bit; bit >>= 1; }
            lo3 = (int)wz_0 - (r << 1); hi3 = (int)wz_0 + (r << 1) + 2; has3 = true;
         }
         if(has1) brk[nbrk++] = lo1;
         if(has2) brk[nbrk++] = lo2;
         if(has3) brk[nbrk++] = lo3;
         if(has3) brk[nbrk++] = hi3;
         if(has2) brk[nbrk++] = hi2;
         if(has1) brk[nbrk++] = hi1;
         while(y_cur >= y_start)
         {
            int z_cur_w = (int)(z_fp >> 16) + col_z_tex_shift;
            int boost = EvalColPointLightZ((long)z_cur_w);
            byte *p_slut = GetPointLightLUT(eff_shade, col_dark_room, boost);
            int k, next_z = 32767;
            int rem_px = y_cur - y_start + 1;
            int cnt = rem_px;
            for(k = 0; k < nbrk; k++)
            {
               if(brk[k] > z_cur_w)
               {
                  next_z = brk[k];
                  break;
               }
            }
            if(next_z < 32767 && z_step > 0)
            {
               long z_fp_tgt = (long)(next_z - col_z_tex_shift) << 16;
               if(z_fp_tgt > z_fp)
               {
                  long dc = (z_fp_tgt - z_fp + z_step - 1L) / z_step;
                  if(dc < (long)cnt) cnt = (int)dc;
               }
               if(cnt < 1) cnt = 1;
            }
#ifdef USE_ASM
            AsmDrawWallFast(vmem, cnt, z_fp, z_step, use_tex, p_slut ? p_slut : ident_lut, is_tall);
            vmem -= cnt * 320;
            z_fp += (long)cnt * z_step;
            y_cur -= cnt;
#else
            while(cnt-- > 0)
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
                  col = use_tex[row];
                  if(p_slut) col = p_slut[col];
               }
               *vmem = col;
               vmem -= 320;
               y_cur--;
               z_fp += z_step;
            }
#endif
         }
         col_pl_wx = -999999L;
         col_pl_wy = -999999L;
      }
      else
      {
         int row_top = (ztop - zbot > 64 || (ztop - col_z_tex_shift) > 64) ? (TILE_UNIT_HEIGHT * 2) : (ztop - col_z_tex_shift);
         int is_tall = (!col_z_tex_double && (ztop - zbot > 64 || (ztop - col_z_tex_shift) > 64)) ? 1 : 0;
         while(y_cur >= y_start)
         {
            int z_tex = (int)(z_fp >> 16);
            if(z_tex != prev_z)
            {
               int z_world = col_z_tex_double ? ((z_tex >> 1) + col_z_tex_shift) : (z_tex + col_z_tex_shift);
               int boost = has_col_light ? EvalColPointLightZ((long)z_world) : 0;
               byte *p_slut = (boost > 0 || has_col_light) ? GetPointLightLUT(eff_shade, col_dark_room, boost) : slut;
               prev_z = z_tex;
               if(col_mirror_top)
               {
                  int row = (z_tex >= 64) ? ((z_tex - 64) & 63) : ((~z_tex) & 63);
                  col = use_tex[row];
                  if(p_slut) col = p_slut[col];
               }
               else if(!use_btex || use_bl <= 0)
               {
                  int row = (~z_tex) & 63;
                  if(is_tall)
                  {
                     if(row == 0) row = 1;
                     else if(row == 63) row = 62;
                  }
                  col = use_tex[row];
                  if(p_slut) col = p_slut[col];
               }
               else
               {
                  col = SampleWallTex(use_tex, WallTexRow(z_tex, row_top), use_btex, use_bl, p_slut, false);
               }
               if(has_col_shadow)
               {
                  int sh_str = EvalColWallShadowZ((long)z_world, los_x64, los_y64);
                  if(sh_str >= 0)
                     col = shadow_lut[sh_str][col];
               }
            }
            *vmem = col;
            vmem -= 320;
            y_cur--;
            z_fp += z_step;
         }
         col_pl_wx = -999999L;
         col_pl_wy = -999999L;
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
         vmem -= 320;
         y_cur--;
         z_fp += z_step;
      }
      col_pl_wx = -999999L;
      col_pl_wy = -999999L;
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
         vmem -= 320;
         y_cur--;
         z_fp += z_step;
      }
#endif
   }
   else
   {
      int is_tall = (!col_z_tex_double && (ztop - zbot > 64 || (ztop - col_z_tex_shift) > 64 || (int)(z_fp >> 16) < 0)) ? 1 : 0;
#ifdef USE_ASM
      if (col_blend_level == 4 && !col_z_tex_double)
      {
         if (!blend50_full_built)
            BuildFullBlend50LUT();
         AsmDrawWallBlend(vmem, y_cur - y_start + 1, z_fp, z_step, tex, col_blend_tex,
                          slut ? slut : ident_lut, is_tall, &blend50_lut[0][0]);
      }
      else if (!col_z_tex_double && (y_cur - y_start + 1) >= 12)
      {
         byte *btex = (col_blend_level >= 8) ? col_blend_tex : BuildColBlendBuf64(tex, col_blend_tex, col_blend_level);
         AsmDrawWallFast(vmem, y_cur - y_start + 1, z_fp, z_step, btex,
                         slut ? slut : ident_lut, is_tall);
      }
      else
#endif
      {
         int row_top = (ztop - zbot > 64 || (ztop - col_z_tex_shift) > 64) ? (TILE_UNIT_HEIGHT * 2) : (ztop - col_z_tex_shift);
         int bl = col_blend_level;
         boolean clamp_edge = (row_top > 64);
#ifdef USE_ASM
         if (!blend50_full_built)
            BuildFullBlend50LUT();
#endif
         while(y_cur >= y_start)
         {
            int z_tex = (int)(z_fp >> 16);
            if(z_tex != prev_z)
            {
               int row = (~z_tex) & 63;
               byte c1, c2;
               prev_z = z_tex;
               if((clamp_edge || z_tex < 0) && (row == 0 || row == 63))
                  row = (row == 0) ? 1 : 62;
               c1 = tex[row];
               c2 = col_blend_tex[row];
               if(c1 != c2)
               {
#ifdef USE_ASM
                  if(bl >= 8)      c1 = c2;
                  else if(bl == 7) c1 = blend50_lut[c2][blend50_lut[c2][blend50_lut[c1][c2]]];
                  else if(bl == 6) c1 = blend50_lut[c2][blend50_lut[c1][c2]];
                  else if(bl == 5) c1 = blend50_lut[blend50_lut[c1][c2]][blend50_lut[c2][blend50_lut[c1][c2]]];
                  else if(bl == 4) c1 = blend50_lut[c1][c2];
                  else if(bl == 2) c1 = blend50_lut[c1][blend50_lut[c1][c2]];
                  else if(bl == 1) c1 = blend50_lut[c1][blend50_lut[c1][blend50_lut[c1][c2]]];
                  else             c1 = blend50_lut[blend50_lut[c1][c2]][blend50_lut[c1][blend50_lut[c1][c2]]];
#else
                  c1 = SampleWallTex(tex, row, col_blend_tex, bl, NULL, false);
#endif
               }
               if(slut) c1 = slut[c1];
               col = c1;
            }
            *vmem = col;
            vmem -= 320;
            y_cur--;
            z_fp += z_step;
         }
         col_pl_wx = -999999L;
         col_pl_wy = -999999L;
      }
   }
}

static void MarkWallSpanFull(int x, short zbot, short ztop, int wallh, int yclip_top, int yclip_bot);

static void DrawWallSlice(int x, int zbot, int ztop, int wallh, byte *tex, int yclip_top, int yclip_bot)
{
   int seg_y0[32], seg_y1[32], cnt, p;
   boolean sv_nsm;
   if(automap_mode == 3 || ztop <= zbot || yclip_top > yclip_bot)
      return;
   if(col_br_cnt == 0 || col_br_drawing)
   {
      DrawWallSliceRaw(x, zbot, ztop, wallh, tex, yclip_top, yclip_bot);
      return;
   }
   cnt = SubtractBridgeIntervals(yclip_top, yclip_bot, seg_y0, seg_y1, 32);
   sv_nsm = col_no_span_mark;
   col_no_span_mark = true;
   for(p = 0; p < cnt; p++)
   {
      if(seg_y0[p] <= seg_y1[p])
         DrawWallSliceRaw(x, zbot, ztop, wallh, tex, seg_y0[p], seg_y1[p]);
   }
   col_no_span_mark = sv_nsm;
   MarkWallSpanFull(x, zbot, ztop, wallh, yclip_top, yclip_bot);
}

static word GetCellWallIdx(int tx, int ty, word fallback)
{
   word w;
   if((unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight)
   {
      byte tm = tilemap[tx][ty];
      if(tm != 0 && !(tm & 0x80) && tm != 64)
      {
         if(walltex_map[tx][ty] > 0 && walltex_map[tx][ty] < MAXWALLTILES)
            return walltex_map[tx][ty];
         w = (word)(tm & 63);
         if(w > 0 && w < MAXWALLTILES)
            return w;
      }
      else if(walltex_map[tx][ty] > 0 && walltex_map[tx][ty] < MAXWALLTILES)
         return walltex_map[tx][ty];
   }
   return (fallback > 0 && fallback < MAXWALLTILES) ? fallback : 1;
}

static word ResolveSideWallTex(int from_x, int from_y, int wx, int wy, word wall_idx)
{
   (void)wx;
   (void)wy;
   if((unsigned)from_x < (unsigned)mapwidth && (unsigned)from_y < (unsigned)mapheight &&
      corr_side_tex[from_x][from_y] > 0)
      return (word)corr_side_tex[from_x][from_y];
   return wall_idx;
}

static word ResolveUpperWallIdx(word base_idx)
{
   if(base_idx >= MAXWALLTILES)
      return 1;
   if(upper_wall_tex[base_idx] > 0 && upper_wall_tex[base_idx] < MAXWALLTILES)
      return upper_wall_tex[base_idx];
   return base_idx;
}

static void MarkWallSpanFull(int x, short zbot, short ztop, int wallh, int yclip_top, int yclip_bot)
{
   int y1, y2, y_start, y_cur;
   if(col_no_span_mark || !opt_floors || ztop <= zbot || yclip_top > yclip_bot)
      return;
   if(wallh <= 0) wallh = 800;
   y1 = horiz_y - (int)(((long)(ztop - cur_viewz) * (long)wallh) / 256L);
   y2 = horiz_y - (int)(((long)(zbot - cur_viewz) * (long)wallh) / 256L) - 1;
   if(y1 > yclip_bot || y2 < yclip_top || y1 > y2)
      return;
   y_start = (y1 < yclip_top) ? yclip_top : y1;
   y_cur   = (y2 > yclip_bot) ? yclip_bot : y2;
   if(y_start <= y_cur)
      MarkColDrawnSpan(x, y_start, y_cur);
}

static void DrawWallSliceWithUpper(int x, short zbot, short ztop, int wallh,
                                   int wallpic, int tex_off, int other_pic,
                                   short base_ref_z, int yclip_top, int yclip_bot)
{
   word base_idx;
   word up_idx;
   boolean is_vert;
   short split_z;
   byte *save_blend = col_blend_tex;

   if(automap_mode == 3 || ztop <= zbot || yclip_top > yclip_bot)
      return;
   if(wallpic < 0 || wallpic >= DOORWALL || col_z_tex_double || col_mirror_top)
   {
      DrawWallSlice(x, zbot, ztop, wallh, Pages + (wallpic << 12) + tex_off, yclip_top, yclip_bot);
      return;
   }

   base_idx = (word)((wallpic >> 1) + 1);
   is_vert = (wallpic & 1) != 0;
   up_idx = (base_idx < MAXWALLTILES) ? upper_wall_tex[base_idx] : 0;
   if(up_idx == 0 || up_idx >= MAXWALLTILES || up_idx == base_idx)
   {
      DrawWallSlice(x, zbot, ztop, wallh, Pages + (wallpic << 12) + tex_off, yclip_top, yclip_bot);
      return;
   }

   split_z = (base_ref_z < 0) ? (short)TILE_UNIT_HEIGHT : (short)(base_ref_z + TILE_UNIT_HEIGHT);
   if(zbot >= split_z)
   {
      int up_wp = is_vert ? vertwall[up_idx] : horizwall[up_idx];
      if(save_blend != NULL && other_pic >= 0 && other_pic < DOORWALL)
      {
         word o_idx = (word)((other_pic >> 1) + 1);
         word o_up = ResolveUpperWallIdx(o_idx);
         int op_hi = (other_pic & 1) ? vertwall[o_up] : horizwall[o_up];
         col_blend_tex = Pages + (op_hi << 12) + tex_off;
      }
      DrawWallSlice(x, zbot, ztop, wallh, Pages + (up_wp << 12) + tex_off, yclip_top, yclip_bot);
      col_blend_tex = save_blend;
      return;
   }

   if(ztop > split_z)
   {
      int up_wp = is_vert ? vertwall[up_idx] : horizwall[up_idx];
      boolean sv_nsm = col_no_span_mark;
      col_no_span_mark = true;
      DrawWallSlice(x, zbot, split_z, wallh, Pages + (wallpic << 12) + tex_off, yclip_top, yclip_bot);
      if(save_blend != NULL && other_pic >= 0 && other_pic < DOORWALL)
      {
         word o_idx = (word)((other_pic >> 1) + 1);
         word o_up = ResolveUpperWallIdx(o_idx);
         int op_hi = (other_pic & 1) ? vertwall[o_up] : horizwall[o_up];
         col_blend_tex = Pages + (op_hi << 12) + tex_off;
      }
      DrawWallSlice(x, split_z, ztop, wallh, Pages + (up_wp << 12) + tex_off, yclip_top, yclip_bot);
      col_blend_tex = save_blend;
      col_no_span_mark = sv_nsm;
      MarkWallSpanFull(x, zbot, ztop, wallh, yclip_top, yclip_bot);
      return;
   }

   DrawWallSlice(x, zbot, ztop, wallh, Pages + (wallpic << 12) + tex_off, yclip_top, yclip_bot);
}

static int PickArchTextureVert(int nx, int ny);
static int PickArchTextureHoriz(int nx, int ny);
static int CalcHeightAtPoint(long ox, long oy);

static boolean vault_pl_active = false;
static int vault_pl_tx = 0, vault_pl_ty = 0, vault_pl_fog = -1, vault_pl_zoff = 0;
static long vault_pl_x64_0 = 0, vault_pl_y64_0 = 0, vault_pl_x64_1 = 0, vault_pl_y64_1 = 0;

static void SetVaultBandLight(int reach_tx, int reach_ty,
                              long x64_0, long y64_0, long x64_1, long y64_1,
                              int z_off, int fog_s)
{
   vault_pl_active = true;
   vault_pl_tx = reach_tx;
   vault_pl_ty = reach_ty;
   vault_pl_x64_0 = x64_0;
   vault_pl_y64_0 = y64_0;
   vault_pl_x64_1 = x64_1;
   vault_pl_y64_1 = y64_1;
   vault_pl_zoff = z_off;
   vault_pl_fog = fog_s;
}

static boolean BandHasPointLight(int reach_tx, int reach_ty, long x0, long y0, long x1, long y1,
                               long z_lo, long z_hi)
{
   int k, n;
   byte tcnt;
   long minx, maxx, miny, maxy;
   if(!opt_lights || opt_notex || point_light_cnt <= 0)
      return false;
   if((unsigned)reach_tx >= (unsigned)mapwidth || (unsigned)reach_ty >= (unsigned)mapheight)
      return false;
   tcnt = tile_light_cnt[reach_tx][reach_ty];
   if(tcnt == 0)
      return false;
   minx = (x0 < x1) ? x0 : x1;
   maxx = (x0 > x1) ? x0 : x1;
   miny = (y0 < y1) ? y0 : y1;
   maxy = (y0 > y1) ? y0 : y1;
   n = (tcnt == 255) ? point_light_cnt : (int)tcnt;
   for(k = 0; k < n; k++)
   {
      int i = (tcnt == 255) ? k : (int)tile_light_ids[reach_tx][reach_ty][k];
      const pointlight_t *pl = &point_lights[i];
      int dx_t = reach_tx - (int)pl->tx;
      int dy_t = reach_ty - (int)pl->ty;
      long dx_d, dy_d, dz_d;
      if(dx_t < -2 || dx_t > 2 || dy_t < -2 || dy_t > 2)
         continue;
      if(!pl->reach[dy_t + 2][dx_t + 2])
         continue;
      if(pl->x64 < minx - 96L || pl->x64 > maxx + 96L ||
         pl->y64 < miny - 96L || pl->y64 > maxy + 96L)
         continue;
      dz_d = ((long)pl->wz < z_lo) ? (z_lo - (long)pl->wz)
           : (((long)pl->wz > z_hi) ? ((long)pl->wz - z_hi) : 0L);
      if(dz_d > 160L)
         continue;
      dx_d = (pl->x64 < minx) ? (minx - pl->x64) : ((pl->x64 > maxx) ? (pl->x64 - maxx) : 0L);
      dy_d = (pl->y64 < miny) ? (miny - pl->y64) : ((pl->y64 > maxy) ? (pl->y64 - maxy) : 0L);
      dz_d >>= 1;
      if(dx_d * dx_d + dy_d * dy_d + dz_d * dz_d <= 9216L)
         return true;
   }
   return false;
}

static boolean BandHasWallShadow(int reach_tx, int reach_ty, long z_lo, long z_hi)
{
   int i;
   if(!opt_shadows || opt_notex || wall_shadow_cnt <= 0)
      return false;
   if((unsigned)reach_tx >= (unsigned)mapwidth || (unsigned)reach_ty >= (unsigned)mapheight)
      return false;
   if(!wall_shadow_tile[reach_tx][reach_ty] || !IsDarkShadowCell(reach_tx, reach_ty))
      return false;
   for(i = 0; i < wall_shadow_cnt; i++)
   {
      const wall_shadow_t *ws = &wall_shadows[i];
      if(reach_tx < ws->min_tx || reach_tx > ws->max_tx ||
         reach_ty < ws->min_ty || reach_ty > ws->max_ty)
         continue;
      if(z_lo > (long)ws->lz && ws->z_top <= (double)ws->lz + 0.5)
         continue;
      if(z_hi < (long)ws->lz && (double)ws->cz64 >= (double)ws->lz - 0.5)
         continue;
      return true;
   }
   return false;
}

/* Render one vault/arch band clipped against any active bridge intervals. */
static void EmitVaultBand(int y_target, int wpic, int bpic, long z_fp, long z_step,
                          long v_fp, long v_step, byte dbg_type, int row_ref_z,
                          int mode, boolean vault_dark, byte *slut)
{
   int y_orig = col_ytop;
   int y_end = (y_target - 1 < col_ybot) ? (y_target - 1) : col_ybot;
   int seg_y0[32], seg_y1[32], vcnt, p, i, j;
   byte *tex_base;
   boolean band_lit = false, band_shadow = false;
   long vx64_fp = 0, vy64_fp = 0, vx64_step = 0, vy64_step = 0;

   if(y_end < y_orig || wpic < 0)
   {
      vault_pl_active = false;
      if(wpic < 0 && y_target > col_ytop)
         col_ytop = (y_target <= col_ybot + 1) ? y_target : (col_ybot + 1);
      return;
   }

   if(vault_pl_active)
   {
      long bz0 = (z_fp >> 16) + (long)vault_pl_zoff;
      long bz1 = ((z_fp + (long)(y_end - y_orig) * z_step) >> 16) + (long)vault_pl_zoff;
      long z_lo = (bz0 < bz1) ? bz0 : bz1;
      long z_hi = (bz0 > bz1) ? bz0 : bz1;
      band_lit = BandHasPointLight(vault_pl_tx, vault_pl_ty,
                                   vault_pl_x64_0, vault_pl_y64_0,
                                   vault_pl_x64_1, vault_pl_y64_1,
                                   z_lo, z_hi);
      band_shadow = BandHasWallShadow(vault_pl_tx, vault_pl_ty, z_lo, z_hi);
      if(band_lit && !band_shadow)
      {
         int b0 = EvalPointLightBoost(vault_pl_x64_0, vault_pl_y64_0, bz0, vault_pl_tx, vault_pl_ty);
         int b1 = EvalPointLightBoost(vault_pl_x64_1, vault_pl_y64_1, bz1, vault_pl_tx, vault_pl_ty);
         if(b0 == b1)
         {
            byte *p_lut = GetPointLightLUT(vault_pl_fog, vault_dark, b0);
            if(p_lut != NULL || b0 > 0)
               slut = p_lut;
            band_lit = false;
         }
      }
   }
   if(band_lit || band_shadow)
   {
      int bspan = y_target - y_orig;
      long binv;
      if(bspan < 1) bspan = 1;
      if(!fast_luts_built) BuildFastMathLUTs();
      binv = (bspan < 512) ? inv_span_lut[bspan] : (65536L / (long)bspan);
      vx64_fp = vault_pl_x64_0 * 65536L + 0x8000L;
      vy64_fp = vault_pl_y64_0 * 65536L + 0x8000L;
      vx64_step = (vault_pl_x64_1 - vault_pl_x64_0) * binv;
      vy64_step = (vault_pl_y64_1 - vault_pl_y64_0) * binv;
   }

   if(col_br_cnt > 0 && !col_br_drawing)
   {
      int raw_cnt = SubtractBridgeIntervals(y_orig, y_end, seg_y0, seg_y1, 32);
      vcnt = 0;
      for(p = 0; p < raw_cnt; p++)
      {
         if(seg_y0[p] <= seg_y1[p])
         {
            seg_y0[vcnt] = seg_y0[p];
            seg_y1[vcnt] = seg_y1[p];
            vcnt++;
         }
      }
      for(i = 1; i < vcnt; i++)
      {
         int ky0 = seg_y0[i], ky1 = seg_y1[i];
         j = i - 1;
         while(j >= 0 && seg_y0[j] > ky0)
         {
            seg_y0[j + 1] = seg_y0[j];
            seg_y1[j + 1] = seg_y1[j];
            j--;
         }
         seg_y0[j + 1] = ky0;
         seg_y1[j + 1] = ky1;
      }
   }
   else
   {
      seg_y0[0] = y_orig;
      seg_y1[0] = y_end;
      vcnt = 1;
   }

   {
   boolean multi_br = (col_br_cnt > 0 && !col_br_drawing);
   boolean sv_nsm = col_no_span_mark;
   tex_base = Pages + (wpic << 12);
   col_skip_floor_span = true;
   if(multi_br)
      col_no_span_mark = true;
   for(p = 0; p < vcnt; p++)
   {
      int s0 = seg_y0[p];
      int s1 = seg_y1[p];
      int scnt = s1 - s0 + 1;
      long off = (long)(s0 - y_orig);
      long sz_fp = z_fp + off * z_step;
      long sv_fp = v_fp + off * v_step;
      byte *svmem = vbuf + s0 * 320 + pixx;
      if(!multi_br)
         MarkColDrawnSpan(pixx, s0, s1);

      if(opt_notex)
      {
         byte pcol;
         if(opt_notex == 1)
         {
            if(!dbg_cols_built) BuildDbgCols();
            pcol = (bpic >= 0)
                   ? FAST_BLEND50(dbg_col[dbg_type], dbg_col[DBG_EDGE_CURVE])
                   : dbg_col[dbg_type];
         }
         else
         {
            if(!tex_avg_built) BuildTexAvgColors();
            pcol = (wpic < MAXWALLTILES * 2) ? tex_avg_color[wpic] : 0;
            if(bpic >= 0 && bpic < MAXWALLTILES * 2)
               pcol = FAST_BLEND50(pcol, tex_avg_color[bpic]);
         }
         if(slut) pcol = slut[pcol];
         else if(vault_dark) pcol = half_bright_lut[pcol];
         FillColSpanDown(svmem, scnt, pcol);
      }
      else if(band_lit || band_shadow)
      {
         byte *btex_base = (bpic >= 0) ? (Pages + (bpic << 12)) : NULL;
         long sx64_fp = vx64_fp + off * vx64_step;
         long sy64_fp = vy64_fp + off * vy64_step;
         int r_rem = scnt;
         while(r_rem-- > 0)
         {
            int z_interp = (int)(sz_fp >> 16);
            int v_interp = (int)(sv_fp >> 16);
            int vrow = WallTexRow(z_interp, row_ref_z);
            int v_col = (mode == 2) ? (63 - (v_interp & 63)) : (v_interp & 63);
            int col_off = v_col << 6;
            long px64 = sx64_fp >> 16;
            long py64 = sy64_fp >> 16;
            long pz64 = (long)(z_interp + vault_pl_zoff);
            int boost = band_lit ? EvalPointLightBoost(px64, py64, pz64, vault_pl_tx, vault_pl_ty) : 0;
            byte *p_slut = (band_lit || vault_pl_fog >= 0 || vault_dark)
                           ? GetPointLightLUT(vault_pl_fog, vault_dark, boost) : slut;
            byte pcol;
            if(mode == 0)
            {
               if(vrow < 3) vrow = 3;
               else if(vrow > 60) vrow = 60;
            }
            pcol = (tex_base + col_off)[vrow];
            if(btex_base)
            {
               byte c2 = (btex_base + col_off)[vrow];
               if(pcol != c2) pcol = FAST_BLEND50(pcol, c2);
            }
            if(p_slut) pcol = p_slut[pcol];
            if(band_shadow)
            {
               int sh_s = EvalWallShadowAtPoint(px64, py64, pz64, vault_pl_tx, vault_pl_ty, px64, py64);
               if(sh_s >= 0) pcol = shadow_lut[sh_s][pcol];
            }
            *svmem = pcol;
            svmem += 320;
            sz_fp += z_step;
            sv_fp += v_step;
            sx64_fp += vx64_step;
            sy64_fp += vy64_step;
         }
      }
      else if(bpic >= 0)
      {
         byte *btex_base = Pages + (bpic << 12);
         byte *slut_use = slut ? slut : (vault_dark ? half_bright_lut : ident_lut);
#ifdef USE_ASM
         if(!blend50_full_built)
            BuildFullBlend50LUT();
         AsmDrawVaultSpanBlend(svmem, scnt, sz_fp, z_step, sv_fp, v_step,
                               tex_base, btex_base, slut_use, mode, &blend50_lut[0][0]);
#else
         int r_rem = scnt;
         while(r_rem-- > 0)
         {
            int z_interp = (int)(sz_fp >> 16);
            int v_interp = (int)(sv_fp >> 16);
            int vrow = WallTexRow(z_interp, row_ref_z);
            int v_col = (mode == 2) ? (63 - (v_interp & 63)) : (v_interp & 63);
            int col_off = v_col << 6;
            byte c1, c2;
            if(mode == 0)
            {
               if(vrow < 3) vrow = 3;
               else if(vrow > 60) vrow = 60;
            }
            c1 = (tex_base + col_off)[vrow];
            c2 = (btex_base + col_off)[vrow];
            *svmem = slut_use[(c1 == c2) ? c1 : FAST_BLEND50(c1, c2)];
            svmem += 320;
            sz_fp += z_step;
            sv_fp += v_step;
         }
#endif
      }
      else
      {
#ifdef USE_ASM
         AsmDrawVaultSpan(svmem, scnt, sz_fp, z_step, sv_fp, v_step, tex_base,
                          slut ? slut : (vault_dark ? half_bright_lut : ident_lut), mode);
#else
         int r_rem = scnt;
         while(r_rem-- > 0)
         {
            int z_interp = (int)(sz_fp >> 16);
            int v_interp = (int)(sv_fp >> 16);
            int vrow = WallTexRow(z_interp, row_ref_z);
            int v_col = (mode == 2) ? (63 - (v_interp & 63)) : (v_interp & 63);
            byte pcol;
            if(mode == 0)
            {
               if(vrow < 3) vrow = 3;
               else if(vrow > 60) vrow = 60;
            }
            pcol = (tex_base + (v_col << 6))[vrow];
            if(slut)
               pcol = slut[pcol];
            else if(vault_dark)
               pcol = half_bright_lut[pcol];
            *svmem = pcol;
            svmem += 320;
            sz_fp += z_step;
            sv_fp += v_step;
         }
#endif
      }
   }
   if(multi_br)
   {
      col_no_span_mark = sv_nsm;
      MarkColDrawnSpan(pixx, y_orig, y_end);
   }
   }
   vault_pl_active = false;
   col_skip_floor_span = false;
   col_ytop = y_end + 1;
}

static void DrawVaultSpanEx(int y_target, int wpic, int bpic, int v0, int v1, int z0, int z1, boolean vault_dark, int fog_s)
{
   int span;
   long inv_s, z_fp, z_step, v_fp, v_step;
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
   z_fp = (long)z0 * 65536L + (z_step >> 1);
   if(z_step == 0L && z0 >= cur_ceilz && (z0 & 63) == 0)
      z_fp = (long)(z0 - 1) * 65536L;
   v_fp = (long)v0 * 65536L + 0x8000L;
   EmitVaultBand(y_target, wpic, bpic, z_fp, z_step, v_fp, v_step,
                 DBG_ROOM_VAULT, cur_ceilz, 1, vault_dark, slut);
}

static void DrawVaultSpan(int y_target, int wpic, int v0, int v1, int z0, int z1, boolean vault_dark, int fog_s)
{
   DrawVaultSpanEx(y_target, wpic, -1, v0, v1, z0, z1, vault_dark, fog_s);
}

static int VaultHeightOffset(int d, boolean is_slate)
{
   if(d >= 32)
      return 32;
   if(d < 0)
      d = 0;
   if(is_slate)
      return d;
   return arch_offset[d];
}

static boolean IsBevelCell(byte sp)
{
   return (sp == CELL_BEVEL90 || sp == CELL_BEVEL50);
}

static byte BevelPickCorner(int wx, int wy, long frac, byte b1, byte b2)
{
   byte sp, bf;
   long lo, hi;
   if(wx < 0 || wx >= mapwidth || wy < 0 || wy >= mapheight)
      return 0;
   sp = tileheight[wx][wy].special;
   if(!IsBevelCell(sp))
      return 0;
   bf = tilefillet[wx][wy];
   lo = (sp == CELL_BEVEL50) ? 0x8000L : 0x4000L;
   hi = (sp == CELL_BEVEL50) ? 0x8000L : 0xc000L;
   if(frac < lo && (bf & b1))  return b1;
   if(frac >= hi && (bf & b2)) return b2;
   return 0;
}

static int VaultBevelDist(int lx, int ly, byte corner, int bev_q, int *out_vtex)
{
   int ax = (corner == FILLET_NE || corner == FILLET_SE) ? (64 - lx) : lx;
   int ay = (corner == FILLET_SW || corner == FILLET_SE) ? (64 - ly) : ly;
   int perp = bev_q - ax - ay;
   int s = (corner == FILLET_NE || corner == FILLET_SW) ? (ax - ay) : (ay - ax);
   int d = (perp <= 0) ? 0 : (int)(((long)perp * 181L + 128L) >> 8);
   if(out_vtex)
   {
      int vt = 32 + (int)(((long)s * 181L) >> 8);
      if(vt < 0) vt = 0;
      else if(vt > 63) vt = 63;
      *out_vtex = vt;
   }
   return d;
}

static void VaultBevelPics(int nx, int ny, int *out_wpic, int *out_bpic)
{
   word pw = ResolveUpperWallIdx(PlainWallTile(GetCellWallIdx(nx, ny, 1)));
   if(pw <= 0) pw = 1;
   *out_wpic = vertwall[pw];
   *out_bpic = horizwall[pw];
}

static int VaultBevelCurveDist(int lx, int ly, int *out_vtex)
{
   int dx = lx - 32;
   int dy = ly - 32;
   int adx = (dx < 0) ? -dx : dx;
   int ady = (dy < 0) ? -dy : dy;
   int rf = (adx < 81 && ady < 81) ? (int)sqrt_lut[adx][ady] : (int)isqrt32((unsigned long)(dx * dx + dy * dy));
   int d = rf - 32;
   if(out_vtex)
      *out_vtex = (FastAtan256((long)dx, (long)dy) + 32) & 63;
   return (d < 0) ? 0 : d;
}

static int VaultDiag45Dist(int nx, int ny, int lx, int ly,
                           int *out_vtex, int *out_wpic, int *out_bpic)
{
   byte corner = tilefillet[nx][ny];
   int ax = (corner == FILLET_NE || corner == FILLET_SE) ? (64 - lx) : lx;
   int ay = (corner == FILLET_SW || corner == FILLET_SE) ? (64 - ly) : ly;
   int s2 = 64 + ax - ay;
   int perp = ax + ay - 64;
   boolean is_slate = IsTileSlate(nx, ny);
   int d, s_along;

   if(s2 < 0)
   {
      int dx = ax, dy = 64 - ay;
      int adx = (dx < 0) ? -dx : dx, ady = (dy < 0) ? -dy : dy;
      d = is_slate ? ((adx > ady) ? adx : ady)
                   : ((adx < 81 && ady < 81) ? (int)sqrt_lut[adx][ady]
                                             : (int)isqrt32((unsigned long)(dx * dx + dy * dy)));
      s_along = 0;
   }
   else if(s2 > 128)
   {
      int dx = ax - 64, dy = -ay;
      int adx = (dx < 0) ? -dx : dx, ady = (dy < 0) ? -dy : dy;
      d = is_slate ? ((adx > ady) ? adx : ady)
                   : ((adx < 81 && ady < 81) ? (int)sqrt_lut[adx][ady]
                                             : (int)isqrt32((unsigned long)(dx * dx + dy * dy)));
      s_along = 63;
   }
   else
   {
      d = (perp <= 0) ? 0 : (int)(((long)perp * 181L + 128L) >> 8);
      s_along = s2 >> 1;
      if(s_along > 63) s_along = 63;
   }

   if(out_vtex)
      *out_vtex = (corner == FILLET_NE || corner == FILLET_SW) ? (63 - s_along) : s_along;
   if(out_wpic && out_bpic)
      VaultBevelPics(nx, ny, out_wpic, out_bpic);
   return d;
}

static boolean IsDiag45EdgeOpen(int nx, int ny, int from_x, int from_y);

static void VaultAdjDiag45Dist(int tx, int ty, int ux_raw, int uy_raw, short ref_ceilz,
                               int *io_dmin, int *io_wpic, int *io_bpic, int *io_vtex)
{
   static const int adx[4] = {-1, 1, 0, 0};
   static const int ady[4] = {0, 0, -1, 1};
   int i;

   for(i = 0; i < 4; i++)
   {
      int nx = tx + adx[i];
      int ny = ty + ady[i];
      int dd, dvt, cw, cb;
      if(nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
         continue;
      if(tileheight[nx][ny].special != CELL_DIAG45 ||
         tilemap[nx][ny] == 0 || (tilemap[nx][ny] & 0x80))
         continue;
      if((tileheight[nx][ny].flags & TH_NO_VAULT) ||
         tileheight[nx][ny].ceilz < ref_ceilz ||
         !IsDiag45EdgeOpen(nx, ny, tx, ty))
         continue;
      dd = VaultDiag45Dist(nx, ny, ux_raw - adx[i] * 64, uy_raw - ady[i] * 64,
                           &dvt, &cw, &cb);
      if(dd < *io_dmin)
      {
         *io_dmin = dd;
         *io_wpic = cw;
         *io_bpic = cb;
         *io_vtex = dvt;
      }
   }
}

static int VaultDistToNeighbor(int tx, int ty, int ux_raw, int uy_raw, int dir, short ref_ceilz,
                               int *out_vtex, int *out_wpic, int *out_bpic)
{
   int nx = tx, ny = ty;
   int d;
   byte bf;

   if(dir == 0)      { nx = tx - 1; d = ux_raw; }
   else if(dir == 1) { nx = tx + 1; d = 63 - ux_raw; }
   else if(dir == 2) { ny = ty - 1; d = uy_raw; }
   else              { ny = ty + 1; d = 63 - uy_raw; }

   *out_bpic = -1;
   if(opt_edge_control && nx >= 0 && nx < mapwidth && ny >= 0 && ny < mapheight &&
      tileheight[nx][ny].sp_topz >= ref_ceilz &&
      !(tileheight[nx][ny].flags & TH_NO_VAULT) &&
      (IsBevelCell(tileheight[nx][ny].special) || tileheight[nx][ny].special == CELL_BEVEL_CURVE))
   {
      int lx = ux_raw + (tx - nx) * 64;
      int ly = uy_raw + (ty - ny) * 64;
      int coord = (dir < 2) ? ly : lx;
      boolean is_curv = (tileheight[nx][ny].special == CELL_BEVEL_CURVE);
      int bq = (tileheight[nx][ny].special == CELL_BEVEL50 || is_curv) ? 32 : 16;
      byte c1 = (dir == 0) ? FILLET_NE : ((dir == 1) ? FILLET_NW : ((dir == 2) ? FILLET_SW : FILLET_NW));
      byte c2 = (dir == 0) ? FILLET_SE : ((dir == 1) ? FILLET_SW : ((dir == 2) ? FILLET_SE : FILLET_NE));
      byte corner = 0;
      bf = tilefillet[nx][ny];
      if(coord < bq && (bf & c1))            corner = c1;
      else if(coord >= 64 - bq && (bf & c2)) corner = c2;
      if(corner)
      {
         int bev_vt = 32;
         int d_bev = is_curv ? VaultBevelCurveDist(lx, ly, &bev_vt)
                             : VaultBevelDist(lx, ly, corner, bq, &bev_vt);
         if(d_bev > d)
         {
            d = d_bev;
            *out_vtex = bev_vt;
            VaultBevelPics(nx, ny, out_wpic, out_bpic);
         }
      }
   }

   if(d < 0) d = 0;
   return d;
}

static boolean IsDiag45EdgeOpen(int nx, int ny, int from_x, int from_y)
{
   byte f;
   int dx, dy;
   if(nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
      return false;
   if(tileheight[nx][ny].special != CELL_DIAG45)
      return false;
   f = tilefillet[nx][ny];
   dx = from_x - nx;
   dy = from_y - ny;
   if(dx == -1 && dy == 0) return ((f & (FILLET_NW | FILLET_SW)) == 0);
   if(dx ==  1 && dy == 0) return ((f & (FILLET_NE | FILLET_SE)) == 0);
   if(dx ==  0 && dy == -1) return ((f & (FILLET_NW | FILLET_NE)) == 0);
   if(dx ==  0 && dy ==  1) return ((f & (FILLET_SW | FILLET_SE)) == 0);
   if(dx == -1 && dy == -1) return (f == FILLET_SE);
   if(dx ==  1 && dy == -1) return (f == FILLET_SW);
   if(dx == -1 && dy ==  1) return (f == FILLET_NE);
   if(dx ==  1 && dy ==  1) return (f == FILLET_NW);
   return false;
}

static boolean IsNicheFaceToward(int nx, int ny, int from_x, int from_y)
{
   int dir;
   if(nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
      return false;
   if(tileheight[nx][ny].special != CELL_WALL_NICHE)
      return false;
   dir = (tileheight[nx][ny].flags & TH_DIR_MASK) >> 1;
   if(dir == 0) return (from_x == nx && from_y == ny - 1);
   if(dir == 1) return (from_x == nx + 1 && from_y == ny);
   if(dir == 2) return (from_x == nx && from_y == ny + 1);
   return (from_x == nx - 1 && from_y == ny);
}

static boolean IsTallArchNeighborFrom(int nx, int ny, int from_x, int from_y, short ref_ceilz)
{
   if(nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
      return false;
   if(!(tileheight[nx][ny].flags & TH_ARCH_CUTOUT))
      return false;
   if(tileheight[nx][ny].ceilz + 32 <= ref_ceilz - 32)
      return false;
   return (tilemap[nx][ny] == 0 || (tilemap[nx][ny] & 0x80) || IsNicheFaceToward(nx, ny, from_x, from_y));
}

static boolean IsVaultSolidForCeilFrom(int nx, int ny, int from_x, int from_y, short ref_ceilz)
{
   byte t;
   if(nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
      return false;
   if(tileheight[nx][ny].flags & TH_NO_VAULT)
      return false;
   if(IsTallArchNeighborFrom(nx, ny, from_x, from_y, ref_ceilz))
      return false;
   if(IsDiag45EdgeOpen(nx, ny, from_x, from_y))
      return (tileheight[nx][ny].ceilz < ref_ceilz);
   t = tilemap[nx][ny];
   if(t == 0 && (tileheight[nx][ny].special == CELL_OPEN_PILLAR ||
                 tileheight[nx][ny].special == CELL_BRIDGE ||
                 tileheight[nx][ny].special == CELL_TRAPDOOR))
      return false;
   return ((t != 0 && !(t & 0x80) && t != 64) || tileheight[nx][ny].ceilz < ref_ceilz);
}

static int VaultDistToDiagCorner(int tx, int ty, int ux_raw, int uy_raw, int diag_dir,
                                 int *out_vtex, int *out_wpic, int *out_bpic, short ref_ceilz)
{
   int nx, ny, dx, dy, d;
   byte opp_corner;

   if(diag_dir == 0)      { nx = tx - 1; ny = ty - 1; dx = ux_raw;      dy = uy_raw;      opp_corner = FILLET_SE; }
   else if(diag_dir == 1) { nx = tx + 1; ny = ty - 1; dx = 63 - ux_raw; dy = uy_raw;      opp_corner = FILLET_SW; }
   else if(diag_dir == 2) { nx = tx - 1; ny = ty + 1; dx = ux_raw;      dy = 63 - uy_raw; opp_corner = FILLET_NE; }
   else                   { nx = tx + 1; ny = ty + 1; dx = 63 - ux_raw; dy = 63 - uy_raw; opp_corner = FILLET_NW; }

   *out_bpic = -1;
   if(opt_edge_control &&
      (IsBevelCell(tileheight[nx][ny].special) || tileheight[nx][ny].special == CELL_BEVEL_CURVE) &&
      tileheight[nx][ny].sp_topz >= ref_ceilz &&
      !(tileheight[nx][ny].flags & TH_NO_VAULT) &&
      (tilefillet[nx][ny] & opp_corner))
   {
      int lx = ux_raw + (tx - nx) * 64;
      int ly = uy_raw + (ty - ny) * 64;
      if(tileheight[nx][ny].special == CELL_BEVEL_CURVE)
         d = VaultBevelCurveDist(lx, ly, out_vtex);
      else
      {
         int bq = (tileheight[nx][ny].special == CELL_BEVEL50) ? 32 : 16;
         d = VaultBevelDist(lx, ly, opp_corner, bq, out_vtex);
      }
      VaultBevelPics(nx, ny, out_wpic, out_bpic);
   }
   else
   {
      if(IsTileSlate(tx, ty))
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
         if(tileheight[cx][cy].special == CELL_QUARTERCOL &&
            tileheight[cx][cy].sp_topz >= ref_ceilz &&
            (tileheight[cx][cy].flags & TH_NO_VAULT))
         {
            found[s] = true;
            break;
         }
         if(IsVaultSolidForCeilFrom(cx, cy, tx, ty, ref_ceilz) || !IsVaultSolidForCeilFrom(wx, wy, cx, cy, ref_ceilz))
            break;
      }
   }
   return (found[0] && found[1]);
}

static int VaultFilletDist(int tx, int ty, int ux_raw, int uy_raw, int *out_vtex)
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
      if(out_vtex)
      {
         int sum = ax + ay;
         *out_vtex = (sum > 0 && sum < 512) ? (int)(((long)ax * 63L * inv_span_lut[sum]) >> 16) : 0;
      }
   }
   return (dist < 0) ? 0 : dist;
}

static boolean IsQuarterColActive(int tx, int ty)
{
   if(tileheight[tx][ty].special != CELL_QUARTERCOL)
      return false;
   if(opt_edge_control)
      return true;
   {
      word p1 = MAPSPOT(tx, ty, 1);
      return ((p1 & 0x8000) && (p1 & 0x01FF) >= 351 && (p1 & 0x01FF) <= 365);
   }
}

static int VaultQuarterColDist(int tx, int ty, long rx_fp, long ry_fp, int *out_vtex, int *out_wpic)
{
   byte f = tilefillet[tx][ty];
   int ux, uy;
   int best_d = 64;
   int c;
   if(!f)
      return 64;
   ux = (int)(rx_fp >> 16);
   uy = (int)(ry_fp >> 16);
   for(c = 0; c < 4; c++)
   {
      int dx, dy, adx, ady, rf, d;
      if(!(f & (1 << c)))
         continue;
      dx = ux - ((c == 0 || c == 2) ? 0 : 64);
      dy = uy - ((c == 0 || c == 1) ? 0 : 64);
      adx = (dx < 0) ? -dx : dx;
      ady = (dy < 0) ? -dy : dy;
      if(adx >= 64 || ady >= 64)
         continue;
      rf = (int)sqrt_lut[adx][ady];
      d = (rf <= 32) ? 0 : (rf - 32);
      if(d < best_d)
      {
         best_d = d;
         if(out_vtex)
            *out_vtex = (int)atan_qcol_lut[adx][ady];
         if(out_wpic)
         {
            int wx = (c == 0 || c == 2) ? (tx - 1) : (tx + 1);
            int wy = (c == 0 || c == 1) ? (ty - 1) : (ty + 1);
            if(adx >= ady)
               *out_wpic = (wx >= 0 && wx < mapwidth && tilemap[wx][ty] != 0 && !(tilemap[wx][ty] & 0x80))
                           ? vertwall[ResolveUpperWallIdx(PlainWallTile(GetCellWallIdx(wx, ty, 1)))] : PickArchTextureVert(tx, ty);
            else
               *out_wpic = (wy >= 0 && wy < mapheight && tilemap[tx][wy] != 0 && !(tilemap[tx][wy] & 0x80))
                           ? horizwall[ResolveUpperWallIdx(PlainWallTile(GetCellWallIdx(tx, wy, 1)))] : PickArchTextureHoriz(tx, ty);
         }
      }
   }
   return best_d;
}

static byte vault_mask_cache[MAPSIZE][MAPSIZE];
static byte vault_flags_cache[MAPSIZE][MAPSIZE];
static byte vault_arch_cache[MAPSIZE][MAPSIZE];
static short vault_wpic_cache[MAPSIZE][MAPSIZE][8];
static byte vault_dark_cache[MAPSIZE][MAPSIZE];
static int vault_cache_map = -1;
static boolean vault_cache_edge = false;
static boolean vault_cache_light = false;
static int vault_cache_floor_mode = -1;

static void BuildVaultTileCache(void)
{
   short min_vault_cz = VaultMinCeilZ();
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
         byte tsp = tileheight[tx][ty].special;
         boolean is_diag45 = (tsp == CELL_DIAG45 && tilemap[tx][ty] != 0 && !(tilemap[tx][ty] & 0x80));
         int dx_n, dy_n;

         vault_dark_cache[tx][ty] = IsCellDark(tx, ty) ? 1 : 0;
         if((tilemap[tx][ty] != 0 && !is_diag45) || (tileheight[tx][ty].flags & (TH_SKY | TH_NO_VAULT)) ||
            tileheight[tx][ty].ceilz < min_vault_cz)
         {
            vault_mask_cache[tx][ty] = 0;
            vault_flags_cache[tx][ty] = 0;
            vault_arch_cache[tx][ty] = 0;
            continue;
         }

         if(is_diag45)
            vflags |= 0x08;
         if(!is_diag45 && IsQuarterColActive(tx, ty) && tileheight[tx][ty].sp_topz >= tileheight[tx][ty].ceilz)
            vflags |= 0x04;

         if(opt_edge_control && !is_diag45 && tilefillet[tx][ty] != 0 &&
            (tsp == CELL_FILL90 || tsp == CELL_FULL90))
            vflags |= 0x01;

         for(dx_n = -1; dx_n <= 1; dx_n++)
         {
            for(dy_n = -1; dy_n <= 1; dy_n++)
            {
               int nbx = tx + dx_n, nby = ty + dy_n;
               if(!(dx_n || dy_n) || nbx < 0 || nbx >= mapwidth || nby < 0 || nby >= mapheight)
                  continue;
               if(is_diag45 && !IsDiag45EdgeOpen(tx, ty, nbx, nby))
                  continue;
               if(opt_edge_control && !(vflags & 0x02) &&
                  (IsBevelCell(tileheight[nbx][nby].special) || tileheight[nbx][nby].special == CELL_BEVEL_CURVE) &&
                  tileheight[nbx][nby].sp_topz >= tileheight[tx][ty].ceilz &&
                  !(tileheight[nbx][nby].flags & TH_NO_VAULT))
                  vflags |= 0x02;
               if((dx_n == 0 || dy_n == 0) && !(vflags & 0x10) &&
                  tileheight[nbx][nby].special == CELL_DIAG45 &&
                  tilemap[nbx][nby] != 0 && !(tilemap[nbx][nby] & 0x80) &&
                  tileheight[nbx][nby].ceilz >= tileheight[tx][ty].ceilz &&
                  !(tileheight[nbx][nby].flags & TH_NO_VAULT) &&
                  IsDiag45EdgeOpen(nbx, nby, tx, ty))
                  vflags |= 0x10;
            }
         }
         vault_flags_cache[tx][ty] = vflags;

         raw_w = IsVaultSolidForCeilFrom(tx - 1, ty, tx, ty, tileheight[tx][ty].ceilz);
         raw_e = IsVaultSolidForCeilFrom(tx + 1, ty, tx, ty, tileheight[tx][ty].ceilz);
         raw_n = IsVaultSolidForCeilFrom(tx, ty - 1, tx, ty, tileheight[tx][ty].ceilz);
         raw_s = IsVaultSolidForCeilFrom(tx, ty + 1, tx, ty, tileheight[tx][ty].ceilz);
         arch_w = IsTallArchNeighborFrom(tx - 1, ty, tx, ty, tileheight[tx][ty].ceilz);
         arch_e = IsTallArchNeighborFrom(tx + 1, ty, tx, ty, tileheight[tx][ty].ceilz);
         arch_n = IsTallArchNeighborFrom(tx, ty - 1, tx, ty, tileheight[tx][ty].ceilz);
         arch_s = IsTallArchNeighborFrom(tx, ty + 1, tx, ty, tileheight[tx][ty].ceilz);
         vault_arch_cache[tx][ty] = (byte)((arch_w ? 1 : 0) | (arch_e ? 2 : 0) | (arch_n ? 4 : 0) | (arch_s ? 8 : 0));
         w_sol = raw_w && !IsWallBetweenQuarterCols(tx, ty, 0, tileheight[tx][ty].ceilz);
         e_sol = raw_e && !IsWallBetweenQuarterCols(tx, ty, 1, tileheight[tx][ty].ceilz);
         n_sol = raw_n && !IsWallBetweenQuarterCols(tx, ty, 2, tileheight[tx][ty].ceilz);
         s_sol = raw_s && !IsWallBetweenQuarterCols(tx, ty, 3, tileheight[tx][ty].ceilz);
         nw_sol = (!raw_w && !raw_n && !arch_w && !arch_n && IsVaultSolidForCeilFrom(tx - 1, ty - 1, tx, ty, tileheight[tx][ty].ceilz));
         ne_sol = (!raw_e && !raw_n && !arch_e && !arch_n && IsVaultSolidForCeilFrom(tx + 1, ty - 1, tx, ty, tileheight[tx][ty].ceilz));
         sw_sol = (!raw_w && !raw_s && !arch_w && !arch_s && IsVaultSolidForCeilFrom(tx - 1, ty + 1, tx, ty, tileheight[tx][ty].ceilz));
         se_sol = (!raw_e && !raw_s && !arch_e && !arch_s && IsVaultSolidForCeilFrom(tx + 1, ty + 1, tx, ty, tileheight[tx][ty].ceilz));
         if(is_diag45)
         {
            byte df = tilefillet[tx][ty];
            if(!(df & (FILLET_NE | FILLET_SE))) w_sol = false;
            if(!(df & (FILLET_NW | FILLET_SW))) e_sol = false;
            if(!(df & (FILLET_SW | FILLET_SE))) n_sol = false;
            if(!(df & (FILLET_NW | FILLET_NE))) s_sol = false;
            if(df != FILLET_SE) nw_sol = false;
            if(df != FILLET_SW) ne_sol = false;
            if(df != FILLET_NE) sw_sol = false;
            if(df != FILLET_NW) se_sol = false;
         }

         if(w_sol)  { mask |= 0x01; vault_wpic_cache[tx][ty][0] = corr_side_tex[tx][ty] ? vertwall[corr_side_tex[tx][ty]] : ((tilemap[tx - 1][ty] != 0 && !(tilemap[tx - 1][ty] & 0x80)) ? vertwall[ResolveUpperWallIdx(ResolveSideWallTex(tx, ty, tx - 1, ty, GetCellWallIdx(tx - 1, ty, 1)))] : PickArchTextureVert(tx - 1, ty)); }
         if(e_sol)  { mask |= 0x02; vault_wpic_cache[tx][ty][1] = corr_side_tex[tx][ty] ? vertwall[corr_side_tex[tx][ty]] : ((tilemap[tx + 1][ty] != 0 && !(tilemap[tx + 1][ty] & 0x80)) ? vertwall[ResolveUpperWallIdx(ResolveSideWallTex(tx, ty, tx + 1, ty, GetCellWallIdx(tx + 1, ty, 1)))] : PickArchTextureVert(tx + 1, ty)); }
         if(n_sol)  { mask |= 0x04; vault_wpic_cache[tx][ty][2] = corr_side_tex[tx][ty] ? horizwall[corr_side_tex[tx][ty]] : ((tilemap[tx][ty - 1] != 0 && !(tilemap[tx][ty - 1] & 0x80)) ? horizwall[ResolveUpperWallIdx(ResolveSideWallTex(tx, ty, tx, ty - 1, GetCellWallIdx(tx, ty - 1, 1)))] : PickArchTextureHoriz(tx, ty - 1)); }
         if(s_sol)  { mask |= 0x08; vault_wpic_cache[tx][ty][3] = corr_side_tex[tx][ty] ? horizwall[corr_side_tex[tx][ty]] : ((tilemap[tx][ty + 1] != 0 && !(tilemap[tx][ty + 1] & 0x80)) ? horizwall[ResolveUpperWallIdx(ResolveSideWallTex(tx, ty, tx, ty + 1, GetCellWallIdx(tx, ty + 1, 1)))] : PickArchTextureHoriz(tx, ty + 1)); }
         if(nw_sol) { mask |= 0x10; vault_wpic_cache[tx][ty][4] = corr_side_tex[tx][ty] ? vertwall[corr_side_tex[tx][ty]] : ((tilemap[tx - 1][ty - 1] != 0 && !(tilemap[tx - 1][ty - 1] & 0x80)) ? vertwall[ResolveUpperWallIdx(ResolveSideWallTex(tx, ty, tx - 1, ty - 1, GetCellWallIdx(tx - 1, ty - 1, 1)))] : PickArchTextureVert(tx - 1, ty - 1)); }
         if(ne_sol) { mask |= 0x20; vault_wpic_cache[tx][ty][5] = corr_side_tex[tx][ty] ? vertwall[corr_side_tex[tx][ty]] : ((tilemap[tx + 1][ty - 1] != 0 && !(tilemap[tx + 1][ty - 1] & 0x80)) ? vertwall[ResolveUpperWallIdx(ResolveSideWallTex(tx, ty, tx + 1, ty - 1, GetCellWallIdx(tx + 1, ty - 1, 1)))] : PickArchTextureVert(tx + 1, ty - 1)); }
         if(sw_sol) { mask |= 0x40; vault_wpic_cache[tx][ty][6] = corr_side_tex[tx][ty] ? vertwall[corr_side_tex[tx][ty]] : ((tilemap[tx - 1][ty + 1] != 0 && !(tilemap[tx - 1][ty + 1] & 0x80)) ? vertwall[ResolveUpperWallIdx(ResolveSideWallTex(tx, ty, tx - 1, ty + 1, GetCellWallIdx(tx - 1, ty + 1, 1)))] : PickArchTextureVert(tx - 1, ty + 1)); }
         if(se_sol) { mask |= 0x80; vault_wpic_cache[tx][ty][7] = corr_side_tex[tx][ty] ? vertwall[corr_side_tex[tx][ty]] : ((tilemap[tx + 1][ty + 1] != 0 && !(tilemap[tx + 1][ty + 1] & 0x80)) ? vertwall[ResolveUpperWallIdx(ResolveSideWallTex(tx, ty, tx + 1, ty + 1, GetCellWallIdx(tx + 1, ty + 1, 1)))] : PickArchTextureVert(tx + 1, ty + 1)); }
         vault_mask_cache[tx][ty] = mask;
      }
   }
   vault_cache_map = gamestate.episode * 10 + mapon;
   vault_cache_edge = opt_edge_control;
   vault_cache_light = opt_room_light;
   vault_cache_floor_mode = opt_floor_mode;
}

#define VAULT_FAST_DIAG(sol, cx_e, cy_e, wp) \
   if(sol) { \
      int cdx = (cx_e), cdy = (cy_e); \
      int adx = (cdx < 0) ? -cdx : cdx, ady = (cdy < 0) ? -cdy : cdy; \
      int dd = use_lin ? ((cdx > cdy) ? cdx : cdy) \
                       : ((adx < 81 && ady < 81) ? (int)sqrt_lut[adx][ady] : (int)sqrt((double)(cdx * cdx + cdy * cdy))); \
      if(dd < 0) dd = 0; \
      if(dd < d_min) { int vt = (cdx > cdy) ? cdy : cdx; if(vt < 0) vt = 0; else if(vt > 63) vt = 63; d_min = dd; wpic = (wp); v_tex = vt; } \
   }

static void RoomVaultPoint64(int tx, int ty, long rx_fp, long ry_fp, long *out_x64, long *out_y64)
{
   int ux = (int)(rx_fp >> 16);
   int uy = (int)(ry_fp >> 16);
   if(ux < 0) ux = 0; else if(ux > 63) ux = 63;
   if(uy < 0) uy = 0; else if(uy > 63) uy = 63;
   *out_x64 = ((long)tx << 6) + (long)ux;
   *out_y64 = ((long)ty << 6) + (long)uy;
}

static int cv_tx = 0, cv_ty = 0, cv_run_tiles = 0;
static long cv_x0 = 0, cv_y0 = 0, cv_x1 = 0, cv_y1 = 0;
static byte cv_mask = 0, cv_dark = 0;
static boolean cv_slate = false, cv_drawing_batch = false;
static short cv_ceilz = 0, cv_wp0 = -1, cv_wp1 = -1;

static void EnsureVaultTileCache(void)
{
   if(vault_cache_map != gamestate.episode * 10 + mapon ||
      vault_cache_edge != opt_edge_control ||
      vault_cache_light != opt_room_light ||
      vault_cache_floor_mode != opt_floor_mode)
      BuildVaultTileCache();
}

typedef struct {
   boolean mergeable;
   boolean half_ok;
   byte    side;        /* 0=vert, 1=horiz */
   signed char step_sign;
   short   plane_coord; /* xtile (vert) or ytile (horiz) */
   short   wallpic;
   byte    hit_tile;
   word    hit_wtex;
   short   floorz, ceilz;
   byte    ceil_sky, dark;
   byte    dbg_face;
   int     wh;
   long    u_cont;      /* continuous texel coord (world >> 10) */
} sr_probe_t;

static sr_probe_t *sr_cur_probe = NULL;
static boolean sr_ray_dirty = false;
static boolean col_prev_p2_vault = false;
static int col_prev_p2_tx = 0, col_prev_p2_ty = 0;
static short col_prev_p2_cz = 0;
static int col_ceil_enter_wh = 32000;

static byte p2_vault_tile[MAPSIZE][MAPSIZE];
static void EnsurePass2VaultCatalog(void);

static void DrawRoomVault(int tx, int ty, long x0, long y0, long x1, long y1)
{
   byte mask;
   boolean w_sol, e_sol, n_sol, s_sol;
   boolean nw_sol, ne_sol, sw_sol, se_sol;
   int steps, shift, k, d_ceil;
   long dx, dy, dist0, dist1, ddist, step_dist;
   long rx_fp, ry_fp, step_rx, step_ry, dist;
   long prev_rx_fp = 0, prev_ry_fp = 0;
   boolean vault_dark, use_lin, need_band_fx;
   byte vflags;
   int prev_z_v = cur_ceilz, prev_z_tex = cur_ceilz, prev_v_tex = 0, prev_d = 64, prev_wpic = -1, prev_bpic = -1;
   int z_tex_top = cur_ceilz;
   long prev_dist = 0;
   boolean have_prev_y = false;
   int rv_occ_y0 = viewheight, rv_occ_y1 = -1, rv_occ_wh = 32767;

   short *wpic_arr;
   int wpic_w, wpic_e, wpic_n, wpic_s;
   int wpic_nw, wpic_ne, wpic_sw, wpic_se;
   boolean from_p2_vault;
   int prev_p2_tx = col_prev_p2_tx, prev_p2_ty = col_prev_p2_ty;
   short prev_p2_cz = col_prev_p2_cz;
   PROF_SCOPE(PROF_ROOM_VAULT);

   if(!opt_vault)
      return;
   if(automap_mode == 3 || tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return;
   if(!fast_luts_built)
      BuildFastMathLUTs();
   else if(wh_lut_hn != heightnumerator)
      BuildWhLUT();
   EnsureVaultTileCache();
   if(p2_vault_tile[tx][ty])
   {
      col_prev_p2_vault = true;
      col_prev_p2_tx = tx;
      col_prev_p2_ty = ty;
      col_prev_p2_cz = cur_ceilz;
      return;
   }
   from_p2_vault = col_prev_p2_vault;
   col_prev_p2_vault = false;

   mask = vault_mask_cache[tx][ty];
   vflags = vault_flags_cache[tx][ty];
   if(!mask && !(vflags & (0x01 | 0x04 | 0x08 | 0x10)))
      return;
   if(col_ytop > col_ybot || cur_ceilz < VaultMinCeilZ())
      return;
   sr_ray_dirty = true;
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
   need_band_fx = (boolean)(!opt_notex && ((frame_any_near_light && tile_light_cnt[tx][ty] > 0) ||
                                           (frame_any_near_wshadow && wall_shadow_tile[tx][ty])));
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

   rx_fp = (x0 - ((long)tx << TILESHIFT)) * 64L;
   ry_fp = (y0 - ((long)ty << TILESHIFT)) * 64L;
   prev_rx_fp = rx_fp;
   prev_ry_fp = ry_fp;

   use_lin = IsTileSlate(tx, ty);
   d_ceil = use_lin ? 32 : 26;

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
      boolean flat_mid = ((mask == 0x03 && ux0_raw >= d_ceil && ux0_raw <= 63 - d_ceil &&
                           ux1_raw >= d_ceil && ux1_raw <= 63 - d_ceil) ||
                          (mask == 0x0C && uy0_raw >= d_ceil && uy0_raw <= 63 - d_ceil &&
                           uy1_raw >= d_ceil && uy1_raw <= 63 - d_ceil));
      if(flat_mid ||
         !( (w_sol && need_w) || (e_sol && need_e) || (n_sol && need_n) || (s_sol && need_s) ||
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

   shift = (dist0 > 524288L) ? 1 : ((dist0 > 196608L) ? 2 : ((dist0 > 65536L) ? 3 : 4));
   if(!vflags)
   {
      int ux0_raw = (int)(rx_fp >> 16);
      int uy0_raw = (int)(ry_fp >> 16);
      int ux1_raw = (int)((x1 - ((long)tx << TILESHIFT)) >> 10);
      int uy1_raw = (int)((y1 - ((long)ty << TILESHIFT)) >> 10);
      int du = (ux1_raw >= ux0_raw) ? (ux1_raw - ux0_raw) : (ux0_raw - ux1_raw);
      int dv = (uy1_raw >= uy0_raw) ? (uy1_raw - uy0_raw) : (uy0_raw - uy1_raw);
      int max_duv = (du > dv) ? du : dv;
      if(max_duv <= 2 && shift > 1) shift = 1;
      else if(max_duv <= 4 && shift > 2) shift = 2;
      else if(max_duv <= 8 && shift > 3) shift = 3;
   }
   steps = 1 << shift;
   step_rx = (dx * 64L) >> shift;
   step_ry = (dy * 64L) >> shift;
   step_dist = ddist >> shift;
   dist = dist0;

   for(k = 0; k <= steps; k++, dist += step_dist, rx_fp += step_rx, ry_fp += step_ry)
   {
      unsigned long d9;
      int wh, ux_raw, uy_raw, ux, uy, d_min, v_tex, wpic, bpic, z_v, y_v;

      if(k == steps)
      {
         dist = dist1;
         rx_fp = (x1 - ((long)tx << TILESHIFT)) * 64L;
         ry_fp = (y1 - ((long)ty << TILESHIFT)) * 64L;
      }

      if(dist < 1024)
         continue;

      if(k == steps && vflags)
         wh = CalcHeightAtPoint(x1, y1);
      else
      {
         d9 = (unsigned long)(dist >> 9);
         wh = (d9 < 4096UL) ? wh_lut[d9] : (int)((heightnumerator >> 1) / (long)d9);
         if(wh <= 0) wh = 800;
      }

      ux_raw = (int)(rx_fp >> 16);
      uy_raw = (int)(ry_fp >> 16);
      ux = ux_raw; uy = uy_raw;
      if(ux < 0) ux = 0; if(ux > 63) ux = 63;
      if(uy < 0) uy = 0; if(uy > 63) uy = 63;
      d_min = 64;
      wpic = -1;
      bpic = -1;
      v_tex = ux;

      if(!vflags)
      {
         if(w_sol) { int dw = (ux_raw < 0) ? 0 : ux_raw; if(dw < d_min) { d_min = dw; wpic = wpic_w; v_tex = cv_drawing_batch ? (63 - uy_raw) : (63 - uy); } }
         if(e_sol) { int de = 63 - ux_raw; if(de < 0) de = 0; if(de < d_min) { d_min = de; wpic = wpic_e; v_tex = cv_drawing_batch ? uy_raw : uy; } }
         if(n_sol) { int dn = (uy_raw < 0) ? 0 : uy_raw; if(dn < d_min) { d_min = dn; wpic = wpic_n; v_tex = cv_drawing_batch ? ux_raw : ux; } }
         if(s_sol) { int ds = 63 - uy_raw; if(ds < 0) ds = 0; if(ds < d_min) { d_min = ds; wpic = wpic_s; v_tex = cv_drawing_batch ? (63 - ux_raw) : (63 - ux); } }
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
         if(vflags & 0x02)
         {
            if(w_sol && ux_raw < d_min)  { int cw = wpic_w,  cb = -1, cv = 63 - uy, dw = VaultDistToNeighbor(tx, ty, ux_raw, uy_raw, 0, cur_ceilz, &cv, &cw, &cb); if(dw < d_min) { d_min = dw; wpic = cw; bpic = cb; v_tex = cv; } }
            if(e_sol && (63 - ux_raw) < d_min)  { int cw = wpic_e,  cb = -1, cv = uy,      de = VaultDistToNeighbor(tx, ty, ux_raw, uy_raw, 1, cur_ceilz, &cv, &cw, &cb); if(de < d_min) { d_min = de; wpic = cw; bpic = cb; v_tex = cv; } }
            if(n_sol && uy_raw < d_min)  { int cw = wpic_n,  cb = -1, cv = ux,      dn = VaultDistToNeighbor(tx, ty, ux_raw, uy_raw, 2, cur_ceilz, &cv, &cw, &cb); if(dn < d_min) { d_min = dn; wpic = cw; bpic = cb; v_tex = cv; } }
            if(s_sol && (63 - uy_raw) < d_min)  { int cw = wpic_s,  cb = -1, cv = 63 - ux, ds = VaultDistToNeighbor(tx, ty, ux_raw, uy_raw, 3, cur_ceilz, &cv, &cw, &cb); if(ds < d_min) { d_min = ds; wpic = cw; bpic = cb; v_tex = cv; } }
            if(nw_sol && ux_raw < d_min && uy_raw < d_min) { int cw = wpic_nw, cb = -1, dv, dd = VaultDistToDiagCorner(tx, ty, ux_raw, uy_raw, 0, &dv, &cw, &cb, cur_ceilz); if(dd < d_min) { d_min = dd; wpic = cw; bpic = cb; v_tex = dv; } }
            if(ne_sol && (63 - ux_raw) < d_min && uy_raw < d_min) { int cw = wpic_ne, cb = -1, dv, dd = VaultDistToDiagCorner(tx, ty, ux_raw, uy_raw, 1, &dv, &cw, &cb, cur_ceilz); if(dd < d_min) { d_min = dd; wpic = cw; bpic = cb; v_tex = dv; } }
            if(sw_sol && ux_raw < d_min && (63 - uy_raw) < d_min) { int cw = wpic_sw, cb = -1, dv, dd = VaultDistToDiagCorner(tx, ty, ux_raw, uy_raw, 2, &dv, &cw, &cb, cur_ceilz); if(dd < d_min) { d_min = dd; wpic = cw; bpic = cb; v_tex = dv; } }
            if(se_sol && (63 - ux_raw) < d_min && (63 - uy_raw) < d_min) { int cw = wpic_se, cb = -1, dv, dd = VaultDistToDiagCorner(tx, ty, ux_raw, uy_raw, 3, &dv, &cw, &cb, cur_ceilz); if(dd < d_min) { d_min = dd; wpic = cw; bpic = cb; v_tex = dv; } }
         }
         else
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
         if(vflags & 0x01)
         {
            int f_vtex = ux_raw;
            int df = VaultFilletDist(tx, ty, ux_raw, uy_raw, &f_vtex);
            if(df < d_min)
            {
               d_min = df;
               v_tex = f_vtex;
               bpic = -1;
               if(wpic < 0)
                  wpic = PickArchTextureVert(tx, ty);
            }
         }
         if(vflags & 0x04)
         {
            int q_vtex = ux_raw, q_wpic = -1;
            int dq = VaultQuarterColDist(tx, ty, rx_fp, ry_fp, &q_vtex, &q_wpic);
            if(dq < d_min)
            {
               d_min = dq;
               v_tex = q_vtex;
               bpic = -1;
               if(q_wpic >= 0)
                  wpic = q_wpic;
               else if(wpic < 0)
                  wpic = PickArchTextureVert(tx, ty);
            }
         }
         if(vflags & 0x08)
         {
            int cw = -1, cb = -1, dvt = ux_raw;
            int dd = VaultDiag45Dist(tx, ty, ux_raw, uy_raw, &dvt, &cw, &cb);
            if(dd < d_min)
            {
               d_min = dd;
               wpic = cw;
               bpic = cb;
               v_tex = dvt;
            }
         }
         if(vflags & 0x10)
            VaultAdjDiag45Dist(tx, ty, ux_raw, uy_raw, cur_ceilz, &d_min, &wpic, &bpic, &v_tex);
      }

      if(d_min < 32 && vault_arch_cache[tx][ty] != 0)
      {
         byte amask = vault_arch_cache[tx][ty];
         int z_arch_min = cur_ceilz - 32;
         if((amask & 1) && ux < 32)
         {
            int az = (int)tileheight[tx - 1][ty].ceilz + (int)NicheArchOffset(tx - 1, ty, uy) - ux;
            if(az > z_arch_min) z_arch_min = az;
         }
         if((amask & 2) && ux >= 32)
         {
            int az = (int)tileheight[tx + 1][ty].ceilz + (int)NicheArchOffset(tx + 1, ty, uy) - (63 - ux);
            if(az > z_arch_min) z_arch_min = az;
         }
         if((amask & 4) && uy < 32)
         {
            int az = (int)tileheight[tx][ty - 1].ceilz + (int)NicheArchOffset(tx, ty - 1, ux) - uy;
            if(az > z_arch_min) z_arch_min = az;
         }
         if((amask & 8) && uy >= 32)
         {
            int az = (int)tileheight[tx][ty + 1].ceilz + (int)NicheArchOffset(tx, ty + 1, ux) - (63 - uy);
            if(az > z_arch_min) z_arch_min = az;
         }
         if(z_arch_min >= cur_ceilz)
            d_min = 32;
         else if(z_arch_min > cur_ceilz - 32 + VaultHeightOffset(d_min, use_lin))
         {
            int need_off = z_arch_min - (cur_ceilz - 32);
            while(d_min < 32 && VaultHeightOffset(d_min, use_lin) < need_off)
               d_min++;
         }
      }
      int z_tex, z_off_v;
      z_off_v = (d_min < d_ceil) ? VaultHeightOffset(d_min, use_lin) : 32;
      z_v = (d_min < d_ceil) ? (cur_ceilz - 32 + z_off_v) : cur_ceilz;
      if(use_lin)
         z_tex = z_v;
      else
         z_tex = (d_min <= 0) ? (cur_ceilz - 32)
               : ((d_min >= d_ceil) ? z_tex_top : (cur_ceilz - 32 + (((z_off_v + d_min) * 31 + 29) / 58)));
      y_v = horiz_y - (int)(((long)(z_v - cur_viewz) * (long)wh) / 256L);

      if(!have_prev_y)
      {
         if(z_v < cur_ceilz)
         {
            int z_cap = cur_ceilz;
            int z_cap_tex = z_tex_top;
            int y_ceil0;
            if(from_p2_vault && prev_p2_cz == cur_ceilz)
            {
               int pux = (int)((x0 - ((long)prev_p2_tx << TILESHIFT)) >> 10);
               int puy = (int)((y0 - ((long)prev_p2_ty << TILESHIFT)) >> 10);
               byte pm = vault_mask_cache[prev_p2_tx][prev_p2_ty];
               boolean p_lin = IsTileSlate(prev_p2_tx, prev_p2_ty);
               int p_dc = p_lin ? 32 : 26;
               int pd = 64;
               if(pux < 0) pux = 0; else if(pux > 63) pux = 63;
               if(puy < 0) puy = 0; else if(puy > 63) puy = 63;
               if((pm & 0x01) && pux < pd) pd = pux;
               if((pm & 0x02) && (63 - pux) < pd) pd = 63 - pux;
               if((pm & 0x04) && puy < pd) pd = puy;
               if((pm & 0x08) && (63 - puy) < pd) pd = 63 - puy;
               if(pd < p_dc)
               {
                  int pz_off = VaultHeightOffset(pd, p_lin);
                  z_cap = cur_ceilz - 32 + pz_off;
                  z_cap_tex = p_lin ? z_cap : (cur_ceilz - 32 + (((pz_off + pd) * 31 + 29) / 58));
               }
            }
            y_ceil0 = horiz_y - (int)(((long)(z_cap - cur_viewz) * (long)wh) / 256L);
            if(y_ceil0 > col_ytop)
            {
               col_ytop = (y_ceil0 <= col_ybot + 1) ? y_ceil0 : (col_ybot + 1);
               if(col_ytop > (int)col_floor_cap[pixx])
                  col_floor_cap[pixx] = (short)col_ytop;
            }
            if(y_v > col_ytop)
            {
               int y0_b = col_ytop;
               int fog_v = CalcFogShadeLevel(wh);
               if(need_band_fx)
               {
                  long x64_v, y64_v;
                  RoomVaultPoint64(tx, ty, rx_fp, ry_fp, &x64_v, &y64_v);
                  SetVaultBandLight(tx, ty, x64_v, y64_v, x64_v, y64_v, 0, fog_v);
               }
               DrawVaultSpanEx(y_v, wpic, bpic, v_tex, v_tex, z_cap_tex, z_tex, vault_dark, fog_v);
               if(col_ytop > y0_b)
               {
                  if(y0_b < rv_occ_y0) rv_occ_y0 = y0_b;
                  if(col_ytop - 1 > rv_occ_y1) rv_occ_y1 = col_ytop - 1;
                  if(wh < rv_occ_wh) rv_occ_wh = wh;
               }
            }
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
         prev_z_tex = z_tex;
         prev_v_tex = v_tex;
         prev_wpic = wpic;
         prev_bpic = bpic;
         prev_dist = dist;
         prev_rx_fp = rx_fp;
         prev_ry_fp = ry_fp;
         if(col_ytop > col_ybot)
            break;
         continue;
      }

      if(prev_d >= d_ceil && d_min < d_ceil)
      {
         int dd_span = prev_d - d_min;
         long t_fp = (dd_span > 0 && dd_span < 512) ? ((long)(prev_d - d_ceil) * inv_span_lut[dd_span]) : 0L;
         long dist_32 = prev_dist + (((dist - prev_dist) * (t_fp >> 4)) >> 12);
         unsigned long d9_32 = (dist_32 >= 1024L) ? (unsigned long)(dist_32 >> 9) : 2UL;
         int wh_32 = (d9_32 < 4096UL) ? wh_lut[d9_32] : (int)((heightnumerator >> 1) / (long)d9_32);
         int y_32, fog_v;
         long x64_0, y64_0, x64_1, y64_1;
         if(wh_32 <= 0) wh_32 = 800;
         y_32 = horiz_y - (int)(((long)(cur_ceilz - cur_viewz) * (long)wh_32) / 256L);
         if(y_32 > col_ytop)
         {
            col_ytop = (y_32 <= col_ybot + 1) ? y_32 : (col_ybot + 1);
            if(col_ytop > (int)col_floor_cap[pixx])
               col_floor_cap[pixx] = (short)col_ytop;
         }
         if(col_ytop > col_ybot)
            break;
         if(y_v > col_ytop)
         {
            int y0_b = col_ytop;
            fog_v = CalcFogShadeLevel(wh);
            if(need_band_fx)
            {
               RoomVaultPoint64(tx, ty, prev_rx_fp + ((((rx_fp - prev_rx_fp) >> 6) * (t_fp >> 4)) >> 6),
                                prev_ry_fp + ((((ry_fp - prev_ry_fp) >> 6) * (t_fp >> 4)) >> 6), &x64_0, &y64_0);
               RoomVaultPoint64(tx, ty, rx_fp, ry_fp, &x64_1, &y64_1);
               SetVaultBandLight(tx, ty, x64_0, y64_0, x64_1, y64_1, 0, fog_v);
            }
            DrawVaultSpanEx(y_v, wpic, bpic, v_tex, v_tex, z_tex_top, z_tex, vault_dark, fog_v);
            if(col_ytop > y0_b)
            {
               if(y0_b < rv_occ_y0) rv_occ_y0 = y0_b;
               if(col_ytop - 1 > rv_occ_y1) rv_occ_y1 = col_ytop - 1;
               if(wh < rv_occ_wh) rv_occ_wh = wh;
            }
            if(col_ytop > col_ybot)
               break;
         }
      }
      else if(prev_d < d_ceil && d_min >= d_ceil)
      {
         int dd_span = d_min - prev_d;
         long t_fp = (dd_span > 0 && dd_span < 512) ? ((long)(d_ceil - prev_d) * inv_span_lut[dd_span]) : 0L;
         long dist_32 = prev_dist + (((dist - prev_dist) * (t_fp >> 4)) >> 12);
         unsigned long d9_32 = (dist_32 >= 1024L) ? (unsigned long)(dist_32 >> 9) : 2UL;
         int wh_32 = (d9_32 < 4096UL) ? wh_lut[d9_32] : (int)((heightnumerator >> 1) / (long)d9_32);
         int y_32, fog_v;
         int use_wpic = (prev_wpic >= 0) ? prev_wpic : wpic;
         int use_bpic = (prev_wpic >= 0) ? prev_bpic : bpic;
         long x64_0, y64_0, x64_1, y64_1;
         if(wh_32 <= 0) wh_32 = 800;
         y_32 = horiz_y - (int)(((long)(cur_ceilz - cur_viewz) * (long)wh_32) / 256L);
         if(y_32 > col_ytop)
         {
            int y0_b = col_ytop;
            fog_v = CalcFogShadeLevel(wh_32);
            if(need_band_fx)
            {
               RoomVaultPoint64(tx, ty, prev_rx_fp, prev_ry_fp, &x64_0, &y64_0);
               RoomVaultPoint64(tx, ty, prev_rx_fp + ((((rx_fp - prev_rx_fp) >> 6) * (t_fp >> 4)) >> 6),
                                prev_ry_fp + ((((ry_fp - prev_ry_fp) >> 6) * (t_fp >> 4)) >> 6), &x64_1, &y64_1);
               SetVaultBandLight(tx, ty, x64_0, y64_0, x64_1, y64_1, 0, fog_v);
            }
            DrawVaultSpanEx(y_32, use_wpic, use_bpic, prev_v_tex, prev_v_tex, prev_z_tex, z_tex_top, vault_dark, fog_v);
            if(col_ytop > y0_b)
            {
               if(y0_b < rv_occ_y0) rv_occ_y0 = y0_b;
               if(col_ytop - 1 > rv_occ_y1) rv_occ_y1 = col_ytop - 1;
               if(wh_32 < rv_occ_wh) rv_occ_wh = wh_32;
            }
            if(col_ytop > col_ybot)
               break;
         }
         if(y_v > col_ytop)
         {
            col_ytop = (y_v <= col_ybot + 1) ? y_v : (col_ybot + 1);
            if(col_ytop > (int)col_floor_cap[pixx])
               col_floor_cap[pixx] = (short)col_ytop;
         }
         if(col_ytop > col_ybot)
            break;
      }
      else if(d_min < d_ceil || prev_d < d_ceil)
      {
         if(!(d_min == 0 && prev_d == 0) && y_v > col_ytop)
         {
            int y0_b = col_ytop;
            int span_v0 = (wpic != prev_wpic || bpic != prev_bpic) ? v_tex : prev_v_tex;
            int fog_v = CalcFogShadeLevel(wh);
            if(need_band_fx)
            {
               long x64_0, y64_0, x64_1, y64_1;
               RoomVaultPoint64(tx, ty, prev_rx_fp, prev_ry_fp, &x64_0, &y64_0);
               RoomVaultPoint64(tx, ty, rx_fp, ry_fp, &x64_1, &y64_1);
               SetVaultBandLight(tx, ty, x64_0, y64_0, x64_1, y64_1, 0, fog_v);
            }
            DrawVaultSpanEx(y_v, wpic, bpic, span_v0, v_tex, prev_z_tex, z_tex, vault_dark, fog_v);
            if(col_ytop > y0_b)
            {
               if(y0_b < rv_occ_y0) rv_occ_y0 = y0_b;
               if(col_ytop - 1 > rv_occ_y1) rv_occ_y1 = col_ytop - 1;
               if(wh < rv_occ_wh) rv_occ_wh = wh;
            }
            if(col_ytop > col_ybot)
               break;
         }
      }
      else
      {
         if(y_v > col_ytop)
         {
            col_ytop = (y_v <= col_ybot + 1) ? y_v : (col_ybot + 1);
            if(col_ytop > (int)col_floor_cap[pixx])
               col_floor_cap[pixx] = (short)col_ytop;
         }
         if(col_ytop > col_ybot)
            break;
      }

      prev_d = d_min;
      prev_z_v = z_v;
      prev_z_tex = z_tex;
      prev_v_tex = v_tex;
      prev_wpic = wpic;
      prev_bpic = bpic;
      prev_dist = dist;
      prev_rx_fp = rx_fp;
      prev_ry_fp = ry_fp;
      prev_dist = dist;
   }
   if(rv_occ_y0 <= rv_occ_y1 && rv_occ_wh < 32767)
      PushColSolidOcc(pixx, rv_occ_wh, rv_occ_y0, rv_occ_y1 + 1);
}
#undef VAULT_FAST_DIAG

static boolean IsPivotDoor(byte sp)
{
   return (sp == CELL_DOOR_SWING || sp == CELL_DOOR_REVOLVE || sp == CELL_DOOR_PIVOT);
}

static boolean IsOpenSpecShape(byte sp)
{
   return (sp == CELL_OPEN_PILLAR || sp == CELL_QUARTERBOX || sp == CELL_SMALLBOX ||
           sp == CELL_QUARTERCOL || sp == CELL_CONCAVE32 || sp == CELL_PANEL);
}

static int PickArchTextureVert(int nx, int ny)
{
   byte t, nsp;
   word atile;
   nsp = tileheight[nx][ny].special;
   if(IsPivotDoor(nsp) && tileheight[nx][ny].archtex)
      return vertwall[tileheight[nx][ny].archtex];
   if((unsigned)nx < (unsigned)mapwidth && (unsigned)ny < (unsigned)mapheight && corr_side_tex[nx][ny] > 0)
      return vertwall[corr_side_tex[nx][ny]];
   if(!IsOpenSpecShape(nsp) && tileheight[nx][ny].archtex)
      return vertwall[tileheight[nx][ny].archtex];
   if(ny > 0)
   {
      t = tilemap[nx][ny - 1];
      if(t != 0 && !(t & 0x80) && t != 64)
         return vertwall[PlainWallTile(GetCellWallIdx(nx, ny - 1, 1))];
   }
   if(ny < mapheight - 1)
   {
      t = tilemap[nx][ny + 1];
      if(t != 0 && !(t & 0x80) && t != 64)
         return vertwall[PlainWallTile(GetCellWallIdx(nx, ny + 1, 1))];
   }
   atile = MAPSPOT(nx, ny, 0);
   if(atile >= AREATILE && atile < AREATILE + NUMAREAS)
      return vertwall[area_dom_wall[atile - AREATILE]];
   return vertwall[1];
}

static int PickArchTextureHoriz(int nx, int ny)
{
   byte t, nsp;
   word atile;
   nsp = tileheight[nx][ny].special;
   if(IsPivotDoor(nsp) && tileheight[nx][ny].archtex)
      return horizwall[tileheight[nx][ny].archtex];
   if((unsigned)nx < (unsigned)mapwidth && (unsigned)ny < (unsigned)mapheight && corr_side_tex[nx][ny] > 0)
      return horizwall[corr_side_tex[nx][ny]];
   if(!IsOpenSpecShape(nsp) && tileheight[nx][ny].archtex)
      return horizwall[tileheight[nx][ny].archtex];
   if(nx > 0)
   {
      t = tilemap[nx - 1][ny];
      if(t != 0 && !(t & 0x80) && t != 64)
         return horizwall[PlainWallTile(GetCellWallIdx(nx - 1, ny, 1))];
   }
   if(nx < mapwidth - 1)
   {
      t = tilemap[nx + 1][ny];
      if(t != 0 && !(t & 0x80) && t != 64)
         return horizwall[PlainWallTile(GetCellWallIdx(nx + 1, ny, 1))];
   }
   atile = MAPSPOT(nx, ny, 0);
   if(atile >= AREATILE && atile < AREATILE + NUMAREAS)
      return horizwall[area_dom_wall[atile - AREATILE]];
   return horizwall[1];
}

static void DrawStairsSegment(int tx, int ty, long x0, long y0, long x1, long y1)
{
   byte sp;
   int sdir, base_off, s_start, s_end, s, step_h;
   short base_z;
   long rx0, ry0, rx1, ry1, u0, u1, du;
   long dx, dy;

   if(automap_mode == 3 || tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return;
   if(!opt_high_ceil || col_ytop > col_ybot)
      return;
   sp = tileheight[tx][ty].special;
   if(sp != CELL_STAIR1_4)
      return;

   rx0 = x0 - ((long)tx << TILESHIFT);
   ry0 = y0 - ((long)ty << TILESHIFT);
   rx1 = x1 - ((long)tx << TILESHIFT);
   ry1 = y1 - ((long)ty << TILESHIFT);
   sdir = (tileheight[tx][ty].flags >> 1) & 3;
   base_off = 1;
   step_h = opt_high_ceil ? 8 : 4;
   base_z = opt_high_ceil ? tileheight[tx][ty].floorz : 0;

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
         short z_low = base_z + (short)((s + base_off) * step_h);
         short z_high = z_low + step_h;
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
         if(opt_floors && y_bound <= col_uncov_bot)
         {
            int bot_beg = (y_bound > span_half_h) ? y_bound : span_half_h;
            if(bot_beg <= col_uncov_bot)
               PushUncovFloorSpan(pixx, bot_beg, col_uncov_bot, cur_floorz);
         }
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
         short zs = base_z + (short)((s + base_off) * step_h);
         short z_next = zs - step_h;

         xintercept = rx_d;
         yintercept = ry_d;
         wallh = CalcHeight();
         xintercept = old_x;
         yintercept = old_y;
         if(wallh <= 0) wallh = 800;

         if(cur_viewz > zs)
         {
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
         }
         cur_floorz = z_next;
         PushColPortalClip(pixx, wallh, col_ytop, col_ybot + 1);
         if(col_ytop > col_ybot)
            break;
      }
   }
}

static void DrawCustomStairsSegment(int tx, int ty, long x0, long y0, long x1, long y1)
{
   typedef struct { double t; byte kind; byte is_side; } stairhit_t;
   stairhit_t hits[16];
   int nhits = 0, i, j, c_idx = 0;
   double rx0, ry0, dx, dy, ox, oy;
   double u0, du;
   double cx = 0.0, cy = 0.0, sx = 1.0, sy = 1.0, ax0 = 0.0, ay0 = 0.0, dax = 0.0, day = 0.0;
   byte sp, fillet;
   int sdir;

   if(automap_mode == 3 || tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return;
   if(!opt_high_ceil || col_ytop > col_ybot)
      return;
   sp = tileheight[tx][ty].special;
   if(sp != CELL_STAIR_STEEP32 && sp != CELL_STAIR_8 &&
      sp != CELL_STAIR_CURVE && sp != CELL_STAIR_SQ_CURVE)
      return;

   ox = (double)((long)tx << TILESHIFT);
   oy = (double)((long)ty << TILESHIFT);
   rx0 = (double)x0 - ox;
   ry0 = (double)y0 - oy;
   dx = (double)(x1 - x0);
   dy = (double)(y1 - y0);
   sdir = (tileheight[tx][ty].flags >> 1) & 3;
   fillet = tilefillet[tx][ty];

   if(sp == CELL_STAIR_STEEP32 || sp == CELL_STAIR_8)
   {
      int s, s_start = (sp == CELL_STAIR_STEEP32) ? 4 : 1;
      int s_end = 7;
      if(sdir == 0)      { u0 = 65536.0 - ry0; du = -dy; }
      else if(sdir == 1) { u0 = rx0;           du = dx;  }
      else if(sdir == 2) { u0 = ry0;           du = dy;  }
      else               { u0 = 65536.0 - rx0; du = -dx; }

      if(fabs(du) > 1e-3)
      {
         for(s = s_start; s <= s_end; s++)
         {
            double t = ((double)s * 8192.0 - u0) / du;
            if(t > 1e-7 && t < 1.0 - 1e-7 && nhits < 16)
            {
               hits[nhits].t = t;
               hits[nhits].kind = 0;
               hits[nhits].is_side = 0;
               nhits++;
            }
         }
      }
   }
   else
   {
      static const double slopes[3] = { 0.41421356237, 1.0, 2.41421356237 };
      double A, B, C, disc;
      int k;
      for(k = 0; k < 4; k++)
         if(fillet & (1 << k)) { c_idx = k; break; }
      cx = (c_idx & 1) ? 65536.0 : 0.0;
      cy = (c_idx & 2) ? 65536.0 : 0.0;
      sx = (c_idx & 1) ? -1.0 : 1.0;
      sy = (c_idx & 2) ? -1.0 : 1.0;
      ax0 = (rx0 - cx) * sx;
      ay0 = (ry0 - cy) * sy;
      dax = dx * sx;
      day = dy * sy;

      for(k = 0; k < 3; k++)
      {
         double m = slopes[k];
         double denom = day - m * dax;
         if(fabs(denom) > 1e-3)
         {
            double t = (m * ax0 - ay0) / denom;
            if(t > 1e-7 && t < 1.0 - 1e-7 && nhits < 16)
            {
               double axh = ax0 + t * dax;
               double ayh = ay0 + t * day;
               boolean in_dom = (sp == CELL_STAIR_SQ_CURVE)
                                ? (axh >= -4.0 && ayh >= -4.0 && axh <= 65540.0 && ayh <= 65540.0)
                                : (axh >= -4.0 && ayh >= -4.0 && (axh * axh + ayh * ayh) <= 4294983680.0);
               if(in_dom)
               {
                  hits[nhits].t = t;
                  hits[nhits].kind = 1;
                  hits[nhits].is_side = 0;
                  nhits++;
               }
            }
         }
      }
      if(sp == CELL_STAIR_CURVE)
      {
         A = dax * dax + day * day;
         B = ax0 * dax + ay0 * day;
         C = ax0 * ax0 + ay0 * ay0 - 4294967296.0;
         if(A > 1.0)
         {
            disc = B * B - A * C;
            if(disc > 0.0)
            {
               double sq = sqrt(disc);
               double ts[2];
               ts[0] = (-B - sq) / A;
               ts[1] = (-B + sq) / A;
               for(k = 0; k < 2; k++)
               {
                  double t = ts[k];
                  if(t > 1e-7 && t < 1.0 - 1e-7 && nhits < 16)
                  {
                     double axh = ax0 + t * dax;
                     double ayh = ay0 + t * day;
                     if(axh >= -4.0 && ayh >= -4.0)
                     {
                        hits[nhits].t = t;
                        hits[nhits].kind = 2;
                        hits[nhits].is_side = 1;
                        nhits++;
                     }
                  }
               }
            }
         }
      }
   }

   if(nhits == 0)
      return;

   for(i = 1; i < nhits; i++)
   {
      stairhit_t key = hits[i];
      j = i - 1;
      while(j >= 0 && hits[j].t > key.t)
      {
         hits[j + 1] = hits[j];
         j--;
      }
      hits[j + 1] = key;
   }

   for(i = 0; i < nhits; i++)
   {
      double t_next = (i + 1 < nhits) ? hits[i + 1].t : 1.0;
      long mx, my, hx, hy;
      short z_after;
      int wallh, wallpic, tex_col, y_bound;
      byte *tex;

      if(t_next - hits[i].t < 1e-5)
         continue;

      mx = x0 + (long)(0.5 * (hits[i].t + t_next) * dx);
      my = y0 + (long)(0.5 * (hits[i].t + t_next) * dy);
      z_after = GetPointTileFloorZ(tx, ty, mx, my);
      if(z_after == cur_floorz)
         continue;

      hx = x0 + (long)(hits[i].t * dx);
      hy = y0 + (long)(hits[i].t * dy);
      wallh = CalcHeightAtPoint(hx, hy);
      if(wallh <= 0) wallh = 800;

      if(z_after > cur_floorz)
      {
         if(sp == CELL_STAIR_CURVE)
         {
            double axh = ax0 + hits[i].t * dax;
            double ayh = ay0 + hits[i].t * day;
            if(hits[i].kind == 2)
            {
               double ang = atan2(ayh, axh);
               if(ang < 0.0) ang = 0.0;
               tex_col = (int)((ang / 1.57079632679) * 64.0);
               if(tex_col < 0) tex_col = 0;
               else if(tex_col > 63) tex_col = 63;
               wallpic = PickArchTextureHoriz(tx, ty);
            }
            else
            {
               double rr = sqrt(axh * axh + ayh * ayh);
               tex_col = ((int)(rr / 1024.0)) & 63;
               wallpic = PickArchTextureVert(tx, ty);
            }
         }
         else
         {
            boolean is_ns_face = (hits[i].is_side == 0) ? (sdir == 0 || sdir == 2) : (sdir == 1 || sdir == 3);
            wallpic = is_ns_face ? PickArchTextureHoriz(tx, ty) : PickArchTextureVert(tx, ty);
            tex_col = (int)(((is_ns_face ? hx : hy) >> 10) & 63);
            if((hits[i].is_side == 0) ? (sdir == 2 || sdir == 3) : (sdir == 1 || sdir == 2))
               tex_col = 63 - tex_col;
         }
         tex = Pages + (wallpic << 12) + (tex_col << 6);

         col_dark_room = IsCellDark(tx, ty);
         col_shade_level = hits[i].is_side ? 2 : 1;
         col_skip_ceil_span = true;
         col_dbg_face = DBG_STAIR;
         DrawWallSlice(pixx, cur_floorz, z_after, wallh, tex, col_ytop, col_ybot);
         col_dbg_face = -1;
         col_skip_ceil_span = false;
         col_shade_level = -1;
         col_dark_room = false;

         y_bound = horiz_y - (int)(((long)(z_after - cur_viewz) * (long)wallh) / 256L);
         if(opt_floors && y_bound <= col_uncov_bot)
         {
            int bot_beg = (y_bound > span_half_h) ? y_bound : span_half_h;
            if(bot_beg <= col_uncov_bot)
               PushUncovFloorSpan(pixx, bot_beg, col_uncov_bot, cur_floorz);
         }
         if(y_bound - 1 < col_ybot)
         {
            col_ybot = y_bound - 1;
            if(col_ybot + 1 < (int)col_ceil_cap[pixx])
               col_ceil_cap[pixx] = (short)(col_ybot + 1);
         }
         if(opt_floors && y_bound - 1 < col_uncov_bot)
            col_uncov_bot = y_bound - 1;
      }
      else if(cur_viewz > cur_floorz)
      {
         y_bound = horiz_y - (int)(((long)(cur_floorz - cur_viewz) * (long)wallh) / 256L);
         if(opt_floors && y_bound <= col_uncov_bot)
         {
            int bot_beg = (y_bound > span_half_h) ? y_bound : span_half_h;
            if(bot_beg <= col_uncov_bot)
               PushUncovFloorSpan(pixx, bot_beg, col_uncov_bot, cur_floorz);
            if(y_bound - 1 < col_uncov_bot)
               col_uncov_bot = y_bound - 1;
         }
         if(y_bound - 1 < col_ybot)
         {
            col_ybot = y_bound - 1;
            if(col_ybot + 1 < (int)col_ceil_cap[pixx])
               col_ceil_cap[pixx] = (short)(col_ybot + 1);
         }
      }

      cur_floorz = z_after;
      PushColPortalClip(pixx, wallh, col_ytop, col_ybot + 1);
      if(col_ytop > col_ybot)
         break;
   }
}

static void DrawSlopeSegment(int tx, int ty, long x0, long y0, long x1, long y1)
{
   byte sp;
   int sdir, steps, k, area;
   short base_z, z_off, z_span;
   long dx, dy, dist0, dist1, ddist, step_x, step_y, step_dist, cur_x, cur_y, cur_dist;
   byte *ftex;
   boolean slope_dark, slope_lit, slope_shadow;
   int prev_y_s;
   long prev_wx, prev_wy;
   short prev_z_s;

   if(automap_mode == 3 || tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return;
   if(!opt_high_ceil || col_ytop > col_ybot)
      return;
   sp = tileheight[tx][ty].special;
   if(sp != CELL_SLOPE)
      return;

   sdir = (tileheight[tx][ty].flags >> 1) & 3;
   z_off = (tileheight[tx][ty].flags & TH_SLOPE_UPPER) ? 32 : 0;
   z_span = (tileheight[tx][ty].flags & TH_SLOPE_FULL) ? 64 : 32;
   base_z = tileheight[tx][ty].floorz + z_off;
   slope_dark = IsCellDark(tx, ty);
   slope_lit = (opt_lights && !opt_notex && point_light_cnt > 0 && light_tile_mask[tx][ty]);
   slope_shadow = (opt_shadows && !opt_notex && IsDarkShadowCell(tx, ty) &&
                   (floor_shadow_tile[tx][ty] || wall_shadow_tile[tx][ty]));
   prev_z_s = base_z;

   {
      word atile = MAPSPOT(tx, ty, 0);
      int ft = tile_floor_pic[(ty << mapshift) + tx];
      area = (atile >= AREATILE && atile < AREATILE + NUMAREAS) ? (atile - AREATILE) : 0;
      if (ft == 0) ft = area_floor_tex[area];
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
         prev_z_s = z_s;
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
            if(col_ytop > col_ybot)
               wallheight[pixx] = wh;
            else
               PushColPortalClip(pixx, wh, col_ytop, col_ybot + 1);
         }
         prev_y_s = y_s;
         prev_wx = sx;
         prev_wy = sy;
         prev_z_s = z_s;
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
            byte *vmem = vbuf + y_bot * 320 + pixx;
            {
               boolean sv_sc = col_skip_ceil_span;
               col_skip_ceil_span = true;
               MarkColDrawnSpan(pixx, y_top, y_bot);
               col_skip_ceil_span = sv_sc;
            }
            if(opt_cave_voxel > 0 && (sdist >> 9) < (CAVE_MAX_D9 - 16))
            {
               /* Cave Voxel Pass draws the slope surface; skip expensive per-pixel rasterization */
            }
            else if(opt_notex == 1)
            {
               byte pcol = dbg_col[DBG_SLOPE];
               int yy;
               if(slut) pcol = slut[pcol];
               else if(slope_dark) pcol = half_bright_lut[pcol];
               for(yy = y_bot; yy >= y_top; yy--, vmem -= 320)
                  *vmem = pcol;
            }
            else if(opt_notex == 2)
            {
               int ft = tile_floor_pic[(ty << mapshift) + tx];
               byte pcol = (ft >= 0 && ft < MAXWALLTILES * 2) ? tex_avg_color[ft] : 0;
               int yy;
               if(slut) pcol = slut[pcol];
               else if(slope_dark) pcol = half_bright_lut[pcol];
               for(yy = y_bot; yy >= y_top; yy--, vmem -= 320)
                  *vmem = pcol;
            }
            else
            {
               int span = prev_y_s - y_s;
               long wx_step = 0, wy_step = 0, z_step = 0;
               long wx_fp = prev_wx, wy_fp = prev_wy;
               long z_fp = (long)prev_z_s * 65536L;
               int yy;
               if(span > 0)
               {
                  wx_step = (sx - prev_wx) / span;
                  wy_step = (sy - prev_wy) / span;
                  z_step = ((long)(z_s - prev_z_s) * 65536L) / (long)span;
                  if(prev_y_s > y_bot)
                  {
                     long skip = (long)(prev_y_s - y_bot);
                     wx_fp += wx_step * skip;
                     wy_fp += wy_step * skip;
                     z_fp += z_step * skip;
                  }
               }
               if(slope_lit || slope_shadow)
               {
                  for(yy = y_bot; yy >= y_top; yy--, vmem -= 320, wx_fp += wx_step, wy_fp += wy_step, z_fp += z_step)
                  {
                     byte col = ftex[((wx_fp >> 4) & 0xfc0) + ((wy_fp >> 10) & 63)];
                     long sx64 = wx_fp >> 10;
                     long sy64 = wy_fp >> 10;
                     long sz64 = z_fp >> 16;
                     if(slope_lit)
                     {
                        int boost = EvalPointLightBoost(sx64, sy64, sz64, tx, ty);
                        byte *p_slut = GetPointLightLUT(fog_s, slope_dark, boost);
                        if(p_slut) col = p_slut[col];
                     }
                     else if(slut)
                        col = slut[col];
                     else if(slope_dark)
                        col = half_bright_lut[col];
                     if(slope_shadow)
                     {
                        int sh_s = floor_shadow_tile[tx][ty]
                                   ? EvalFloorShadowAt(sx64, sy64, (short)sz64, tx, ty) : -1;
                        if(sh_s < 0 && wall_shadow_tile[tx][ty])
                           sh_s = EvalWallShadowAtPoint(sx64, sy64, sz64, tx, ty, sx64, sy64);
                        if(sh_s >= 0)
                           col = shadow_lut[sh_s][col];
                     }
                     *vmem = col;
                  }
               }
               else
               {
                  for(yy = y_bot; yy >= y_top; yy--, vmem -= 320, wx_fp += wx_step, wy_fp += wy_step)
                  {
                     byte col = ftex[((wx_fp >> 4) & 0xfc0) + ((wy_fp >> 10) & 63)];
                     if(slut) col = slut[col];
                     else if(slope_dark) col = half_bright_lut[col];
                     *vmem = col;
                  }
               }
            }
            col_ybot = y_top - 1;
            if(col_ybot < col_uncov_bot)
               col_uncov_bot = col_ybot;
            if(col_ybot + 1 < (int)col_ceil_cap[pixx])
               col_ceil_cap[pixx] = (short)(col_ybot + 1);
            if(col_ytop > col_ybot)
               wallheight[pixx] = wh;
            else
               PushColPortalClip(pixx, wh, col_ytop, col_ybot + 1);
         }
      }

      prev_y_s = y_s;
      prev_wx = sx;
      prev_wy = sy;
      prev_z_s = z_s;
      cur_floorz = z_s;
      if(col_ytop > col_ybot)
         break;
   }
}

static boolean IsArchSideSolidFrom(int nx, int ny, int from_x, int from_y, short ref_ceilz)
{
   byte t;
   if(nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
      return false;
   if(tileheight[nx][ny].special == CELL_DIAG45 && IsDiag45EdgeOpen(nx, ny, from_x, from_y))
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
   if(automap_mode == 3 || tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return false;
   if(!(tileheight[tx][ty].flags & TH_ARCH_CUTOUT))
      return false;
   if(tilemap[tx][ty] & 0x80)
      return (doorobjlist[tilemap[tx][ty] & 0x7f].vertical == is_vert);
   if(tileheight[tx][ty].special == CELL_WALL_NICHE)
   {
      int dir = (tileheight[tx][ty].flags & TH_DIR_MASK) >> 1;
      return is_vert ? (dir == 1 || dir == 3) : (dir == 0 || dir == 2);
   }
   if(tileheight[tx][ty].special == CELL_FULL90 || tileheight[tx][ty].special == CELL_GROIN_VAULT)
      return true;
   cz = tileheight[tx][ty].ceilz;
   if(is_vert)
      return IsArchSideSolidFrom(tx, ty - 1, tx, ty, cz) && IsArchSideSolidFrom(tx, ty + 1, tx, ty, cz);
   return IsArchSideSolidFrom(tx - 1, ty, tx, ty, cz) && IsArchSideSolidFrom(tx + 1, ty, tx, ty, cz);
}

static boolean ComputeRadialFilletAt(long cx, long cy, long R, long hitx, long hity, long *outx, long *outy);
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
   long prev_sx, prev_sy;
   int shift, steps, k;
   int prev_r, prev_v_tex, prev_z_tex, prev_y_v;
   boolean prev_use_x;
   boolean hit_curved = false;
   boolean vault_dark = IsCellDark(tx, ty);
   boolean is_slate = IsTileSlate(tx, ty);

   if(!fast_luts_built)
      BuildFastMathLUTs();
   else if(wh_lut_hn != heightnumerator)
      BuildWhLUT();
   if(vault_dark && !wall_shade_built)
      BuildWallShadeLUT();

   if(f & FILLET_NW)      { cx += TILEGLOBAL; cy += TILEGLOBAL; }
   else if(f & FILLET_NE) { cy += TILEGLOBAL; }
   else if(f & FILLET_SW) { cx += TILEGLOBAL; }

   if(opt_edge_control && ComputeRadialFilletAt(cx, cy, 65536L, x1, y1, &fx, &fy))
   {
      x1 = fx;
      y1 = fy;
      hit_curved = true;
   }

   wx = (f & (FILLET_NW | FILLET_SW)) ? (tx - 1) : (tx + 1);
   wy = (f & (FILLET_NW | FILLET_NE)) ? (ty - 1) : (ty + 1);
   if((unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight && corr_side_tex[tx][ty] > 0)
   {
      wpic_x = vertwall[corr_side_tex[tx][ty]];
      wpic_y = horizwall[corr_side_tex[tx][ty]];
   }
   else
   {
      wpic_x = (wx >= 0 && wx < mapwidth && tilemap[wx][ty] != 0 && !(tilemap[wx][ty] & 0x80))
               ? vertwall[PlainWallTile(GetCellWallIdx(wx, ty, 1))] : PickArchTextureVert(wx, ty);
      wpic_y = (wy >= 0 && wy < mapheight && tilemap[tx][wy] != 0 && !(tilemap[tx][wy] & 0x80))
               ? horizwall[PlainWallTile(GetCellWallIdx(tx, wy, 1))] : PickArchTextureHoriz(tx, wy);
   }

   dx = x1 - x0;
   dy = y1 - y0;
   dist0 = FixedMul(x0 - viewx, viewcos) - FixedMul(y0 - viewy, viewsin);
   dist1 = FixedMul(x1 - viewx, viewcos) - FixedMul(y1 - viewy, viewsin);
   ddist = dist1 - dist0;
   if(ddist <= 0)
      return;

   shift = (dist0 > 524288L) ? 1 : ((dist0 > 196608L) ? 2 : ((dist0 > 65536L) ? 3 : 4));
   steps = 1 << shift;
   step_wx = dx / steps;
   step_wy = dy / steps;
   step_dist = ddist >> shift;
   cur_wx = x0;
   cur_wy = y0;
   prev_sx = x0;
   prev_sy = y0;
   dist = dist0 + step_dist;

   ElbowRadialTex(x0, y0, cx, cy, &prev_r, &prev_v_tex, &prev_use_x);
   prev_z_tex = TILE_UNIT_HEIGHT + VaultArchVal(prev_r, is_slate);
   prev_y_v = -20000;
   if(dist0 >= 1024L)
   {
      unsigned long d9 = (unsigned long)(dist0 >> 9);
      int wh0 = (d9 < 4096UL) ? wh_lut[d9] : (int)((heightnumerator >> 1) / (long)d9);
      if(wh0 <= 0) wh0 = 800;
      prev_y_v = horiz_y - (int)(((long)(cur_ceilz + VaultArchVal(prev_r, is_slate) - cur_viewz) * (long)wh0) / 256L);
   }

   for(k = 1; k <= steps; k++, dist += step_dist)
   {
      unsigned long d9;
      int wh, r, v_tex, z_v, z_tex, y_v;
      boolean use_x;
      long sx, sy, sdist;

      cur_wx += step_wx;
      cur_wy += step_wy;
      sx = (k == steps) ? x1 : cur_wx;
      sy = (k == steps) ? y1 : cur_wy;
      sdist = (k == steps) ? dist1 : dist;

      ElbowRadialTex(sx, sy, cx, cy, &r, &v_tex, &use_x);
      if(k == steps && hit_curved)
         r = 63;
      {
         int aoff = VaultArchVal(r, is_slate);
         z_tex = TILE_UNIT_HEIGHT + aoff;
         z_v = cur_ceilz + aoff;
      }

      if(sdist < 1024L)
      {
         prev_r = r;
         prev_v_tex = v_tex;
         prev_z_tex = z_tex;
         prev_sx = sx;
         prev_sy = sy;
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
         z_fp = (long)p_zt * 65536L + 0x8000L;
         v_fp = (long)p_vt * 65536L + 0x8000L;
         if(fog_s >= 0)
         {
            if(!wall_shade_built)
               BuildWallShadeLUT();
            slut = vault_dark ? dark_wall_shade_lut[fog_s] : wall_shade_lut[fog_s];
         }
         SetVaultBandLight(tx, ty, prev_sx >> 10, prev_sy >> 10, sx >> 10, sy >> 10,
                           cur_ceilz - TILE_UNIT_HEIGHT, fog_s);
         EmitVaultBand(y_v, use_x ? wpic_x : wpic_y, -1, z_fp, z_step, v_fp, v_step,
                       DBG_ARCH_VAULT, TILE_UNIT_HEIGHT * 2, (r >= 32) ? 1 : 2, vault_dark, slut);
         if(col_ytop > col_ybot)
            break;
      }

      prev_r = r;
      prev_v_tex = v_tex;
      prev_z_tex = z_tex;
      prev_y_v = y_v;
      prev_sx = sx;
      prev_sy = sy;
   }
}

static int PickGroinWallVert(int wx, int wy, int fallback_tx, int fallback_ty)
{
   if(wx >= 0 && wx < mapwidth && wy >= 0 && wy < mapheight &&
      tilemap[wx][wy] != 0 && !(tilemap[wx][wy] & 0x80) && tilemap[wx][wy] != 64)
      return vertwall[PlainWallTile(GetCellWallIdx(wx, wy, 1))];
   return PickArchTextureVert(fallback_tx, fallback_ty);
}

static int PickGroinWallHoriz(int wx, int wy, int fallback_tx, int fallback_ty)
{
   if(wx >= 0 && wx < mapwidth && wy >= 0 && wy < mapheight &&
      tilemap[wx][wy] != 0 && !(tilemap[wx][wy] & 0x80) && tilemap[wx][wy] != 64)
      return horizwall[PlainWallTile(GetCellWallIdx(wx, wy, 1))];
   return PickArchTextureHoriz(fallback_tx, fallback_ty);
}

static int EvalGroinArch (byte gmask, int ux, int uy, int hx, int hy, boolean *out_use_ns)
{
   if(gmask & 0x10) { if(ux < 32) { *out_use_ns = true; return hx; } }
   else if(gmask & 0x20) { if(ux >= 32) { *out_use_ns = true; return hx; } }
   else if(gmask & 0x40) { if(uy < 32) { *out_use_ns = false; return hy; } }
   else if(gmask & 0x80) { if(uy >= 32) { *out_use_ns = false; return hy; } }
   *out_use_ns = (hx >= hy);
   return (*out_use_ns) ? hx : hy;
}

static void DrawGroinVault(int tx, int ty, long x0, long y0, long x1, long y1)
{
   byte gmask = (byte)(tilefillet[tx][ty] & 0xF0);
   int wpic_w, wpic_e, wpic_n, wpic_s;
   long dx, dy, dist0, dist1, ddist, step_dist, dist;
   long cur_wx, cur_wy, prev_sx, prev_sy, step_wx, step_wy;
   long rx_fp, ry_fp, step_rx, step_ry;
   int shift, steps, k;
   int prev_ux, prev_uy, prev_y_v;
   boolean have_prev_y = false;
   boolean vault_dark = IsCellDark(tx, ty);
   boolean is_slate = IsTileSlate(tx, ty);
   short base_z = cur_ceilz;
   short top_z = (tileheight[tx][ty].sp_topz > base_z)
                 ? tileheight[tx][ty].sp_topz
                 : (short)(base_z + (TILE_UNIT_HEIGHT / 2));
   int span_z = (int)(top_z - base_z);
   int row_ref_z = (top_z > TILE_UNIT_HEIGHT * 2) ? (int)top_z : (TILE_UNIT_HEIGHT * 2);
   int aw = tileheight[tx][ty].archtex;

   if(span_z <= 0)
      return;
   if((unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight && corr_side_tex[tx][ty] > 0)
   {
      int pw = (int)corr_side_tex[tx][ty];
      wpic_w = wpic_e = vertwall[pw];
      wpic_n = wpic_s = horizwall[pw];
   }
   else if(aw > 0 && aw < MAXWALLTILES)
   {
      int pw = PlainWallTile(aw);
      wpic_w = wpic_e = vertwall[pw];
      wpic_n = wpic_s = horizwall[pw];
   }
   else
   {
      wpic_w = (tx > 0 && ty > 0 && tilemap[tx - 1][ty - 1] != 0 && !(tilemap[tx - 1][ty - 1] & 0x80))
               ? PickGroinWallVert(tx - 1, ty - 1, tx, ty)
               : PickGroinWallVert(tx - 1, ty, tx, ty);
      wpic_e = (tx < mapwidth - 1 && ty > 0 && tilemap[tx + 1][ty - 1] != 0 && !(tilemap[tx + 1][ty - 1] & 0x80))
               ? PickGroinWallVert(tx + 1, ty - 1, tx, ty)
               : PickGroinWallVert(tx + 1, ty, tx, ty);
      wpic_n = (tx > 0 && ty > 0 && tilemap[tx - 1][ty - 1] != 0 && !(tilemap[tx - 1][ty - 1] & 0x80))
               ? PickGroinWallHoriz(tx - 1, ty - 1, tx, ty)
               : PickGroinWallHoriz(tx, ty - 1, tx, ty);
      wpic_s = (tx < mapwidth - 1 && ty < mapheight - 1 && tilemap[tx + 1][ty + 1] != 0 && !(tilemap[tx + 1][ty + 1] & 0x80))
               ? PickGroinWallHoriz(tx + 1, ty + 1, tx, ty)
               : PickGroinWallHoriz(tx, ty + 1, tx, ty);
   }

   dx = x1 - x0;
   dy = y1 - y0;
   dist0 = FixedMul(x0 - viewx, viewcos) - FixedMul(y0 - viewy, viewsin);
   dist1 = FixedMul(x1 - viewx, viewcos) - FixedMul(y1 - viewy, viewsin);
   ddist = dist1 - dist0;
   if(ddist <= 0)
      return;

   if(!fast_luts_built)
      BuildFastMathLUTs();
   else if(wh_lut_hn != heightnumerator)
      BuildWhLUT();
   if(vault_dark && !wall_shade_built)
      BuildWallShadeLUT();

   shift = (dist0 > 524288L) ? 2 : ((dist0 > 131072L) ? 3 : 4);
   steps = 1 << shift;
   step_wx = dx / steps;
   step_wy = dy / steps;
   cur_wx = x0;
   cur_wy = y0;
   prev_sx = x0;
   prev_sy = y0;

   rx_fp = (x0 - ((long)tx << TILESHIFT)) * 64L;
   ry_fp = (y0 - ((long)ty << TILESHIFT)) * 64L;
   step_rx = (dx * 64L) >> shift;
   step_ry = (dy * 64L) >> shift;
   step_dist = ddist >> shift;
   dist = dist0 + step_dist;

   prev_ux = (int)(rx_fp >> 16);
   if(prev_ux < 0) prev_ux = 0; else if(prev_ux > 63) prev_ux = 63;
   prev_uy = (int)(ry_fp >> 16);
   if(prev_uy < 0) prev_uy = 0; else if(prev_uy > 63) prev_uy = 63;

   {
      int phx = VaultArchVal(prev_ux, is_slate);
      int phy = VaultArchVal(prev_uy, is_slate);
      boolean dummy_ns = false;
      int praw = EvalGroinArch(gmask, prev_ux, prev_uy, phx, phy, &dummy_ns);
      int poff = (span_z == 32) ? praw : ((praw * span_z + 16) >> 5);
      int pz_v = (int)base_z + poff;
      int wh0 = (dist0 >= 1024) ? CalcHeightAtPoint(x0, y0) : 800;
      if(wh0 <= 0) wh0 = 800;
      prev_y_v = (dist0 >= 1024) ? (horiz_y - (int)(((long)(pz_v - cur_viewz) * (long)wh0) / 256L)) : -10000;
      have_prev_y = (dist0 >= 1024);
   }

   for(k = 1; k <= steps; k++, dist += step_dist)
   {
      unsigned long d9;
      int wh, ux, uy, hx, hy, raw_off, off, z_v, z_tex, y_v;
      int phx, phy, praw, poff, p_zt, p_vt, v_tex, wpic, shade_dir;
      boolean use_ns;
      long sx, sy;

      rx_fp += step_rx;
      ry_fp += step_ry;
      cur_wx += step_wx;
      cur_wy += step_wy;
      sx = (k == steps) ? x1 : cur_wx;
      sy = (k == steps) ? y1 : cur_wy;

      ux = (int)(rx_fp >> 16);
      if(ux < 0) ux = 0; else if(ux > 63) ux = 63;
      uy = (int)(ry_fp >> 16);
      if(uy < 0) uy = 0; else if(uy > 63) uy = 63;

      if(dist < 1024)
      {
         prev_ux = ux;
         prev_uy = uy;
         prev_sx = sx;
         prev_sy = sy;
         have_prev_y = false;
         continue;
      }

      if(k == steps)
         wh = CalcHeightAtPoint(x1, y1);
      else
      {
         d9 = (unsigned long)(dist >> 9);
         wh = (d9 < 4096UL) ? wh_lut[d9] : (int)((heightnumerator >> 1) / (long)d9);
         if(wh <= 0) wh = 800;
      }

      hx = VaultArchVal(ux, is_slate);
      hy = VaultArchVal(uy, is_slate);
      raw_off = EvalGroinArch(gmask, ux, uy, hx, hy, &use_ns);
      off = (span_z == 32) ? raw_off : ((raw_off * span_z + 16) >> 5);
      z_v = (int)base_z + off;
      z_tex = (span_z == 32 && top_z <= TILE_UNIT_HEIGHT * 2) ? (TILE_UNIT_HEIGHT + off) : z_v;

      phx = VaultArchVal(prev_ux, is_slate);
      phy = VaultArchVal(prev_uy, is_slate);
      praw = use_ns ? phx : phy;
      poff = (span_z == 32) ? praw : ((praw * span_z + 16) >> 5);
      p_zt = (span_z == 32 && top_z <= TILE_UNIT_HEIGHT * 2) ? (TILE_UNIT_HEIGHT + poff) : ((int)base_z + poff);

      v_tex = use_ns ? uy : ux;
      p_vt = use_ns ? prev_uy : prev_ux;
      if(use_ns)
      {
         wpic = (ux < 32) ? wpic_w : wpic_e;
         shade_dir = (ux < 32) ? 2 : 1;
      }
      else
      {
         wpic = (uy < 32) ? wpic_n : wpic_s;
         shade_dir = (uy < 32) ? 1 : 2;
      }

      y_v = horiz_y - (int)(((long)(z_v - cur_viewz) * (long)wh) / 256L);
      if(y_v > col_ytop)
      {
         int span = y_v - col_ytop;
         long inv_s, z_step, v_step, z_fp, v_fp;
         int fog_s = CalcFogShadeLevel(wh);
         byte *slut = NULL;
         if(have_prev_y && prev_y_v < col_ytop && prev_y_v > -10000)
         {
            int full_s = y_v - prev_y_v;
            if(full_s > span && full_s > 0)
            {
               long adj = (long)(col_ytop - prev_y_v);
               p_zt += (int)(((long)(z_tex - p_zt) * adj) / (long)full_s);
               p_vt += (int)(((long)(v_tex - p_vt) * adj) / (long)full_s);
            }
         }
         inv_s = (span < 512) ? inv_span_lut[span] : (65536L / (long)span);
         z_step = (long)(z_tex - p_zt) * inv_s;
         v_step = (long)(v_tex - p_vt) * inv_s;
         z_fp = (long)p_zt * 65536L + 0x8000L;
         v_fp = (long)p_vt * 65536L + 0x8000L;
         if(fog_s >= 0)
         {
            if(!wall_shade_built)
               BuildWallShadeLUT();
            slut = vault_dark ? dark_wall_shade_lut[fog_s] : wall_shade_lut[fog_s];
         }
         SetVaultBandLight(tx, ty, prev_sx >> 10, prev_sy >> 10, sx >> 10, sy >> 10,
                           z_v - z_tex, fog_s);
         EmitVaultBand(y_v, wpic, -1, z_fp, z_step, v_fp, v_step,
                       DBG_ARCH_VAULT, row_ref_z, shade_dir, vault_dark, slut);
         if(col_ytop > col_ybot)
            break;
      }

      prev_ux = ux;
      prev_uy = uy;
      prev_y_v = y_v;
      have_prev_y = true;
      prev_sx = sx;
      prev_sy = sy;
   }
}

static void FlushCorrVaultRun(void)
{
   if(!cv_active)
      return;
   cv_active = false;
   if(col_ytop <= col_ybot && cv_ceilz >= VaultMinCeilZ())
   {
      short sv_ceil = cur_ceilz;
      cur_ceilz = cv_ceilz;
      cv_drawing_batch = (cv_run_tiles > 1);
      DrawRoomVault(cv_tx, cv_ty, cv_x0, cv_y0, cv_x1, cv_y1);
      cv_drawing_batch = false;
      cur_ceilz = sv_ceil;
   }
   cv_run_tiles = 0;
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

   if(cv_active)
      FlushCorrVaultRun();

   if(automap_mode == 3 || tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return;
   {
      byte sp = tileheight[tx][ty].special;
      byte fl = tileheight[tx][ty].flags;
      if(sp == 0 && !(fl & (TH_ARCH_CUTOUT | TH_SLOPE_CEIL | TH_SKY)))
      {
         if(opt_vault && opt_arc && opt_high_ceil && opt_floor_mode != 0 &&
            col_ytop <= col_ybot && tileheight[tx][ty].ceilz >= VaultMinCeilZ())
            DrawRoomVault(tx, ty, x0, y0, x1, y1);
         return;
      }
   }
   sr_ray_dirty = true;
   slope_ceil = opt_high_ceil && ((tileheight[tx][ty].flags & TH_SLOPE_CEIL) != 0);
   exit_ceilz = slope_ceil ? GetPointTileCeilZ(tx, ty, x1, y1) : cur_ceilz;
   if(tileheight[tx][ty].special == CELL_STAIR1_4)
   {
      if(opt_high_ceil && !(tileheight[tx][ty].flags & (TH_ARCH_CUTOUT | TH_SKY)) &&
         tileheight[tx][ty].ceilz >= VaultMinCeilZ())
         DrawRoomVault(tx, ty, x0, y0, x1, y1);
      DrawStairsSegment(tx, ty, x0, y0, x1, y1);
      return;
   }
   if(tileheight[tx][ty].special == CELL_STAIR_STEEP32 ||
      tileheight[tx][ty].special == CELL_STAIR_8 ||
      tileheight[tx][ty].special == CELL_STAIR_CURVE ||
      tileheight[tx][ty].special == CELL_STAIR_SQ_CURVE)
   {
      if(opt_high_ceil && !(tileheight[tx][ty].flags & (TH_ARCH_CUTOUT | TH_SKY)) &&
         tileheight[tx][ty].ceilz >= VaultMinCeilZ())
         DrawRoomVault(tx, ty, x0, y0, x1, y1);
      DrawCustomStairsSegment(tx, ty, x0, y0, x1, y1);
      return;
   }
   if(tileheight[tx][ty].special == CELL_SLOPE)
   {
      DrawSlopeSegment(tx, ty, x0, y0, x1, y1);
      if(!opt_arc || !opt_high_ceil || opt_floor_mode == 0)
      {
         cur_ceilz = exit_ceilz;
         return;
      }
      if(!(tileheight[tx][ty].flags & TH_ARCH_CUTOUT))
      {
         if(!(tileheight[tx][ty].flags & TH_SKY) && tileheight[tx][ty].ceilz >= VaultMinCeilZ())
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
      if(opt_arc && opt_high_ceil && opt_floor_mode != 0 && col_ytop <= col_ybot)
         DrawElbowVault(tx, ty, x0, y0, x1, y1);
      cur_ceilz = exit_ceilz;
      return;
   }
   if(tileheight[tx][ty].special == CELL_GROIN_VAULT)
   {
      if(((opt_arc && opt_floor_mode != 0) || (tileheight[tx][ty].flags2 & TH2_HANGING)) &&
         opt_high_ceil && col_ytop <= col_ybot)
         DrawGroinVault(tx, ty, x0, y0, x1, y1);
      cur_ceilz = exit_ceilz;
      return;
   }
   if(!opt_arc || !opt_high_ceil || opt_floor_mode == 0)
   {
      cur_ceilz = exit_ceilz;
      return;
   }
   if(!(tileheight[tx][ty].flags & TH_ARCH_CUTOUT))
   {
      if(!(tileheight[tx][ty].flags & TH_SKY) && tileheight[tx][ty].ceilz >= VaultMinCeilZ())
         DrawRoomVault(tx, ty, x0, y0, x1, y1);
      cur_ceilz = exit_ceilz;
      return;
   }
   if(col_ytop > col_ybot)
   {
      cur_ceilz = exit_ceilz;
      return;
   }

   if(tileheight[tx][ty].special == CELL_WALL_NICHE)
   {
      int dir = (tileheight[tx][ty].flags & TH_DIR_MASK) >> 1;
      ns_corridor = (dir == 0 || dir == 2);
      ew_corridor = (dir == 1 || dir == 3);
   }
   else
   {
      ns_corridor = IsArchSideSolidFrom(tx - 1, ty, tx, ty, cur_ceilz) && IsArchSideSolidFrom(tx + 1, ty, tx, ty, cur_ceilz);
      ew_corridor = IsArchSideSolidFrom(tx, ty - 1, tx, ty, cur_ceilz) && IsArchSideSolidFrom(tx, ty + 1, tx, ty, cur_ceilz);
   }

   if(!ns_corridor && !ew_corridor)
   {
      cur_ceilz = exit_ceilz;
      return;
   }

   if(tileheight[tx][ty].special == CELL_WALL_NICHE)
   {
      int aw = tileheight[tx][ty].archtex ? tileheight[tx][ty].archtex : 1;
      wallpic_a = wallpic_b = ns_corridor ? vertwall[aw] : horizwall[aw];
   }
   else if(ns_corridor)
   {
      if((unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight && corr_side_tex[tx][ty] > 0)
         wallpic_a = wallpic_b = vertwall[corr_side_tex[tx][ty]];
      else
      {
         wallpic_a = (tilemap[tx - 1][ty] != 0 && !(tilemap[tx - 1][ty] & 0x80)) ? vertwall[PlainWallTile(GetCellWallIdx(tx - 1, ty, 1))] : PickArchTextureVert(tx - 1, ty);
         wallpic_b = (tilemap[tx + 1][ty] != 0 && !(tilemap[tx + 1][ty] & 0x80)) ? vertwall[PlainWallTile(GetCellWallIdx(tx + 1, ty, 1))] : PickArchTextureVert(tx + 1, ty);
      }
   }
   else
   {
      if((unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight && corr_side_tex[tx][ty] > 0)
         wallpic_a = wallpic_b = horizwall[corr_side_tex[tx][ty]];
      else
      {
         wallpic_a = (tilemap[tx][ty - 1] != 0 && !(tilemap[tx][ty - 1] & 0x80)) ? horizwall[PlainWallTile(GetCellWallIdx(tx, ty - 1, 1))] : PickArchTextureHoriz(tx, ty - 1);
         wallpic_b = (tilemap[tx][ty + 1] != 0 && !(tilemap[tx][ty + 1] & 0x80)) ? horizwall[PlainWallTile(GetCellWallIdx(tx, ty + 1, 1))] : PickArchTextureHoriz(tx, ty + 1);
      }
   }
   if(IsPivotDoor(tileheight[tx][ty].special))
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
      if(walltex_map[tx][ty] > 0)
      {
         int pw = PlainWallTile(walltex_map[tx][ty]);
         wallpic_a = wallpic_b = ns_corridor ? vertwall[pw] : horizwall[pw];
      }
      else if(dooredge[tilemap[tx][ty] & 0x7f] != 0)
      {
         int aw = tileheight[tx][ty].archtex;
         if(aw > 0 && aw < MAXWALLTILES)
            wallpic_a = wallpic_b = ns_corridor ? vertwall[aw] : horizwall[aw];
      }
      else
         wallpic_a = wallpic_b = ns_corridor ? (DOORWALL + 3) : (DOORWALL + 2);
   }

   dx = x1 - x0;
   dy = y1 - y0;

   {
      boolean vault_dark = IsCellDark(tx, ty);
      long dist0 = FixedMul(x0 - viewx, viewcos) - FixedMul(y0 - viewy, viewsin);
      long dist1 = FixedMul(x1 - viewx, viewcos) - FixedMul(y1 - viewy, viewsin);
      long ddist = dist1 - dist0;
      int shift = (!(slope_ceil && (tileheight[tx][ty].flags & TH_SLOPE_FULL)))
                  ? ((dist0 > 196608L) ? 2 : ((dist0 > 65536L) ? 3 : 4)) : 4;
      long cur_wx = x0;
      long cur_wy = y0;
      long prev_sx = x0, prev_sy = y0;
      long step_wx, step_wy;
      long rx0 = (x0 - ((long)tx << TILESHIFT)) * 64L;
      long ry0 = (y0 - ((long)ty << TILESHIFT)) * 64L;
      long u_fp = ns_corridor ? rx0 : ry0;
      long v_fp = ns_corridor ? ry0 : rx0;
      long step_u = ((ns_corridor ? dx : dy) * 64L) >> shift;
      long step_v = ((ns_corridor ? dy : dx) * 64L) >> shift;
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
      prev_z_v = (slope_ceil ? GetPointTileCeilZ(tx, ty, x0, y0) : cur_ceilz) + NicheArchOffset(tx, ty, prev_u);
      prev_z_tex = slope_ceil ? (TILE_UNIT_HEIGHT + NicheArchOffset(tx, ty, prev_u)) : prev_z_v;

      if(!fast_luts_built)
         BuildFastMathLUTs();
      else if(wh_lut_hn != heightnumerator)
         BuildWhLUT();

      for(k = 1; k <= steps; k++, dist += step_dist)
      {
         unsigned long d9;
         int wh, u, v_tex, z_v, z_tex, y_v, wpic;
         long sx, sy;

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
               prev_z_v = GetPointTileCeilZ(tx, ty, sx, sy) + NicheArchOffset(tx, ty, u);
               prev_z_tex = TILE_UNIT_HEIGHT + NicheArchOffset(tx, ty, u);
            }
            prev_sx = sx;
            prev_sy = sy;
            continue;
         }

         if(k == steps)
            wh = CalcHeightAtPoint(x1, y1);
         else
         {
            d9 = (unsigned long)(dist >> 9);
            wh = (d9 < 4096UL) ? wh_lut[d9] : (int)((heightnumerator >> 1) / (long)d9);
            if(wh <= 0) wh = 800;
         }

         u = (int)(u_fp >> 16);
         if(u < 0) u = 0; else if(u > 63) u = 63;
         v_tex = (int)(v_fp >> 16);
         if(v_tex < 0) v_tex = 0; else if(v_tex > 63) v_tex = 63;

         z_v = (slope_ceil ? GetPointTileCeilZ(tx, ty, sx, sy) : cur_ceilz) + NicheArchOffset(tx, ty, u);
         z_tex = slope_ceil ? (TILE_UNIT_HEIGHT + NicheArchOffset(tx, ty, u)) : z_v;
         y_v = horiz_y - (int)(((long)(z_v - cur_viewz) * (long)wh) / 256L);

         if(y_v > col_ytop)
         {
            int span = y_v - col_ytop;
            long inv_s = (span < 512) ? inv_span_lut[span] : (65536L / (long)span);
            long z_step = (long)(z_tex - prev_z_tex) * inv_s;
            long v_step = (long)(v_tex - prev_v_tex) * inv_s;
            long z_fp = (long)prev_z_tex * 65536L + 0x8000L;
            long v_fp = (long)prev_v_tex * 65536L + 0x8000L;
            int fog_s = CalcFogShadeLevel(wh);
            byte *slut = NULL;
            if(fog_s >= 0)
            {
               if(!wall_shade_built)
                  BuildWallShadeLUT();
               slut = vault_dark ? dark_wall_shade_lut[fog_s] : wall_shade_lut[fog_s];
            }
            wpic = (u < 32) ? wallpic_a : wallpic_b;
            SetVaultBandLight(tx, ty, prev_sx >> 10, prev_sy >> 10, sx >> 10, sy >> 10,
                              z_v - z_tex, fog_s);
            EmitVaultBand(y_v, wpic, -1, z_fp, z_step, v_fp, v_step, DBG_ARCH_VAULT,
                          TILE_UNIT_HEIGHT * 2, ((ns_corridor && u < 32) || (!ns_corridor && u >= 32)) ? 2 : 1,
                          vault_dark, slut);
            if(col_ytop > col_ybot)
               break;
         }

         prev_z_v = z_v;
         prev_z_tex = z_tex;
         prev_v_tex = v_tex;
         prev_sx = sx;
         prev_sy = sy;
      }
   }
   cur_ceilz = exit_ceilz;
}

static void DrawOpenTileArchVault(int tx, int ty, long x0, long y0, long x1, long y1)
{
   byte m;
   short wp0, wp1;
   if(automap_mode == 3 || !opt_vault || !opt_arc || !opt_high_ceil || opt_floor_mode == 0 ||
      col_ytop > col_ybot || tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
   {
      if(cv_active) FlushCorrVaultRun();
      return;
   }
   if(p2_vault_tile[tx][ty])
   {
      if(cv_active) FlushCorrVaultRun();
      col_prev_p2_vault = true;
      col_prev_p2_tx = tx;
      col_prev_p2_ty = ty;
      col_prev_p2_cz = cur_ceilz;
      return;
   }
   if(tilemap[tx][ty] == 0 && tileheight[tx][ty].special == CELL_NORMAL &&
      !(tileheight[tx][ty].flags & (TH_ARCH_CUTOUT | TH_SLOPE_CEIL | TH_SKY | TH_NO_VAULT)) &&
      tileheight[tx][ty].ceilz >= VaultMinCeilZ() &&
      !vault_flags_cache[tx][ty] &&
      !((frame_any_near_light && tile_light_cnt[tx][ty] > 0) ||
        (frame_any_near_wshadow && wall_shadow_tile[tx][ty])) &&
      ((m = vault_mask_cache[tx][ty]) == 0x03 || m == 0x0C))
   {
      wp0 = (m == 0x03) ? vault_wpic_cache[tx][ty][0] : vault_wpic_cache[tx][ty][2];
      wp1 = (m == 0x03) ? vault_wpic_cache[tx][ty][1] : vault_wpic_cache[tx][ty][3];
      if(cv_active && x0 == cv_x1 && y0 == cv_y1 && cv_run_tiles < 4 &&
         m == cv_mask && tileheight[tx][ty].ceilz == cv_ceilz &&
         wp0 == cv_wp0 && wp1 == cv_wp1 &&
         vault_dark_cache[tx][ty] == cv_dark &&
         IsTileSlate(tx, ty) == cv_slate &&
         ((m == 0x03 && tx == cv_tx) || (m == 0x0C && ty == cv_ty)))
      {
         cv_x1 = x1;
         cv_y1 = y1;
         cv_run_tiles++;
         return;
      }
      if(cv_active)
         FlushCorrVaultRun();
      if(col_ytop > col_ybot)
         return;
      cv_active = true;
      cv_tx = tx;
      cv_ty = ty;
      cv_x0 = x0;
      cv_y0 = y0;
      cv_x1 = x1;
      cv_y1 = y1;
      cv_mask = m;
      cv_ceilz = tileheight[tx][ty].ceilz;
      cv_wp0 = wp0;
      cv_wp1 = wp1;
      cv_dark = vault_dark_cache[tx][ty];
      cv_slate = IsTileSlate(tx, ty);
      cv_run_tiles = 1;
      return;
   }
   DrawArchVault(tx, ty, x0, y0, x1, y1);
}

static boolean Bevel90RayTest(int wx, int wy, byte corner, long hitx, long hity, long *outx, long *outy);

static boolean ComputeRadialFilletAt(long cx, long cy, long R, long hitx, long hity, long *outx, long *outy)
{
   if(!no_fpu)
   {
      double dx = (double)(hitx - cx);
      double dy = (double)(hity - cy);
      double dR = (double)R;
      double dist = sqrt(dx * dx + dy * dy);
      if(dist > dR)
      {
         double vx = (double)(hitx - viewx);
         double vy = (double)(hity - viewy);
         double px = (double)(viewx - cx);
         double py = (double)(viewy - cy);
         double a = vx * vx + vy * vy;
         double b = px * vx + py * vy;
         double c = px * px + py * py - dR * dR;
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
            double s = dR / dist;
            *outx = cx + (long)(dx * s);
            *outy = cy + (long)(dy * s);
            return true;
         }
      }
      *outx = hitx;
      *outy = hity;
      return false;
   }
   else
   {
      long dx = hitx - cx;
      long dy = hity - cy;
      __int64 dist_sq = (__int64)dx * dx + (__int64)dy * dy;
      __int64 r_sq = (__int64)R * R;
      if(dist_sq > r_sq)
      {
         long orig_vx = hitx - viewx;
         long orig_vy = hity - viewy;
         long vx = orig_vx >> 7;
         long vy = orig_vy >> 7;
         long px = (viewx - cx) >> 7;
         long py = (viewy - cy) >> 7;
         long r_s = R >> 7;
         __int64 a = (__int64)vx * vx + (__int64)vy * vy;
         __int64 b = (__int64)px * vx + (__int64)py * vy;
         __int64 c = (__int64)px * px + (__int64)py * py - (__int64)r_s * r_s;
         __int64 disc = b * b - a * c;
         if(a > 0 && disc >= 0)
         {
            __int64 sq = (__int64)isqrt64((unsigned __int64)disc);
            __int64 num = -b + sq;
            if(num > 0 && num < a)
            {
               *outx = viewx + (long)((num * orig_vx) / a);
               *outy = viewy + (long)((num * orig_vy) / a);
               return true;
            }
         }
         {
            long dist = (long)isqrt64((unsigned __int64)dist_sq);
            if(dist > 0)
            {
               *outx = cx + (long)(((__int64)dx * R) / dist);
               *outy = cy + (long)(((__int64)dy * R) / dist);
            }
            else
            {
               *outx = cx;
               *outy = cy;
            }
            return true;
         }
      }
      *outx = hitx;
      *outy = hity;
      return false;
   }
}

static boolean Bevel90ExitTest(int wx, int wy, byte corner, long hitx, long hity, long *outx, long *outy)
{
   if(!no_fpu)
   {
      double x0 = (double)((long)wx << TILESHIFT);
      double y0 = (double)((long)wy << TILESHIFT);
      double q = (tileheight[wx][wy].special == CELL_BEVEL50) ? 32768.0 : 16384.0;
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
   else
   {
      long x0 = (long)wx << TILESHIFT;
      long y0 = (long)wy << TILESHIFT;
      long q = (tileheight[wx][wy].special == CELL_BEVEL50) ? 32768L : 16384L;
      long full = 65536L;
      long rx = hitx - x0;
      long ry = hity - y0;
      long vx = hitx - viewx;
      long vy = hity - viewy;
      long ax, ay, rhs, denom, rhs_diff, nx, ny;
      long xmin, xmax, ymin, ymax;

      if(corner == FILLET_NW)      { ax = 1;  ay = 1;  rhs = q;              xmin = 0;        xmax = q;    ymin = 0;        ymax = q; }
      else if(corner == FILLET_NE) { ax = 1;  ay = -1; rhs = full - q;       xmin = full - q; xmax = full; ymin = 0;        ymax = q; }
      else if(corner == FILLET_SW) { ax = -1; ay = 1;  rhs = full - q;       xmin = 0;        xmax = q;    ymin = full - q; ymax = full; }
      else                         { ax = 1;  ay = 1;  rhs = 2 * full - q;   xmin = full - q; xmax = full; ymin = full - q; ymax = full; }

      denom = ax * vx + ay * vy;
      rhs_diff = rhs - (ax * rx + ay * ry);
      if(corner == FILLET_NW)
      {
         if(denom >= 0) return false;
         if(rhs_diff < (denom / 10000L) || rhs_diff > -denom) return false;
         if(rhs_diff > 0) { nx = rx; ny = ry; }
         else
         {
            nx = rx + (long)(((__int64)rhs_diff * vx) / denom);
            ny = ry + (long)(((__int64)rhs_diff * vy) / denom);
         }
      }
      else
      {
         if(denom <= 0) return false;
         if(rhs_diff > (denom / 10000L) || rhs_diff < -denom) return false;
         if(rhs_diff < 0) { nx = rx; ny = ry; }
         else
         {
            nx = rx + (long)(((__int64)rhs_diff * vx) / denom);
            ny = ry + (long)(((__int64)rhs_diff * vy) / denom);
         }
      }
      if(nx < xmin - 1 || nx > xmax + 1 || ny < ymin - 1 || ny > ymax + 1)
         return false;
      if(nx < xmin) nx = xmin;
      if(nx > xmax) nx = xmax;
      ny = (rhs - ax * nx) * ay;
      *outx = x0 + nx;
      *outy = y0 + ny;
      return true;
   }
}

static boolean PlatDropFilletPoint(int tx, int ty, byte corner, long hitx, long hity, long *outx, long *outy, boolean *skip_drop)
{
   long cx = ((long)tx << TILESHIFT) + 0x8000L;
   long cy = ((long)ty << TILESHIFT) + 0x8000L;
   boolean is_full = (tileheight[tx][ty].special == CELL_FULL90 || tileheight[tx][ty].special == CELL_STAIR_CURVE);
   if(is_full)
   {
      long bx = (long)tx << TILESHIFT;
      long by = (long)ty << TILESHIFT;
      if(corner == FILLET_NW)      { bx += TILEGLOBAL; by += TILEGLOBAL; }
      else if(corner == FILLET_NE) { by += TILEGLOBAL; }
      else if(corner == FILLET_SW) { bx += TILEGLOBAL; }
      cx = bx;
      cy = by;
   }
   *skip_drop = false;

   if(!no_fpu)
   {
      double R = is_full ? 65536.0 : 32768.0;
      double vx = (double)(hitx - viewx);
      double vy = (double)(hity - viewy);
      double px = (double)(hitx - cx);
      double py = (double)(hity - cy);
      double a = vx * vx + vy * vy;
      double b = px * vx + py * vy;
      double c = px * px + py * py - R * R;
      double disc, u, ix, iy;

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
      if((corner == FILLET_NW && (ix > (double)cx + 1.0 || iy > (double)cy + 1.0)) ||
         (corner == FILLET_NE && (ix < (double)cx - 1.0 || iy > (double)cy + 1.0)) ||
         (corner == FILLET_SW && (ix > (double)cx + 1.0 || iy < (double)cy - 1.0)) ||
         (corner == FILLET_SE && (ix < (double)cx - 1.0 || iy < (double)cy - 1.0)))
      {
         *skip_drop = true;
         return false;
      }
      *outx = (long)ix;
      *outy = (long)iy;
      return true;
   }
   else
   {
      long r_s = is_full ? 512L : 256L;
      long orig_vx = hitx - viewx;
      long orig_vy = hity - viewy;
      long vx = orig_vx >> 7;
      long vy = orig_vy >> 7;
      long px = (hitx - cx) >> 7;
      long py = (hity - cy) >> 7;
      __int64 a = (__int64)vx * vx + (__int64)vy * vy;
      __int64 b = (__int64)px * vx + (__int64)py * vy;
      __int64 c = (__int64)px * px + (__int64)py * py - (__int64)r_s * r_s;
      __int64 disc, sq, num;
      long ix, iy;

      if(c <= 0)
      {
         *outx = hitx;
         *outy = hity;
         return true;
      }
      if(a <= 0 || (disc = b * b - a * c) < 0)
      {
         *skip_drop = true;
         return false;
      }
      sq = (__int64)isqrt64((unsigned __int64)disc);
      num = -b - sq;
      if(num < 0)
      {
         *skip_drop = true;
         return false;
      }
      ix = hitx + (long)((num * orig_vx) / a);
      iy = hity + (long)((num * orig_vy) / a);
      if((corner == FILLET_NW && (ix > cx + 1 || iy > cy + 1)) ||
         (corner == FILLET_NE && (ix < cx - 1 || iy > cy + 1)) ||
         (corner == FILLET_SW && (ix > cx + 1 || iy < cy - 1)) ||
         (corner == FILLET_SE && (ix < cx - 1 || iy < cy - 1)))
      {
         *skip_drop = true;
         return false;
      }
      *outx = ix;
      *outy = iy;
      return true;
   }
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

static int PickPlatFilletTex(int tx, int ty, int prev_x, int prev_y, boolean is_vert)
{
   word wt = 0;
   if((unsigned)prev_x < (unsigned)mapwidth && (unsigned)prev_y < (unsigned)mapheight &&
      tileheight[prev_x][prev_y].special == CELL_STAIR_CURVE && tileheight[prev_x][prev_y].archtex > 0)
   {
      wt = PlainWallTile(tileheight[prev_x][prev_y].archtex);
   }
   if(wt == 0 && (unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight)
   {
      if(walltex_map[tx][ty] > 0)
         wt = PlainWallTile(walltex_map[tx][ty]);
      else if(tileheight[tx][ty].archtex > 0 && !IsOpenSpecShape(tileheight[tx][ty].special))
         wt = PlainWallTile(tileheight[tx][ty].archtex);
      else if(floor_tex_map[tx][ty] > 0)
         wt = PlainWallTile(floor_tex_map[tx][ty]);
      else if((MAPSPOT(tx, ty, 2) & 63) > 0)
         wt = PlainWallTile(MAPSPOT(tx, ty, 2) & 63);
   }
   if(wt == 0 && (unsigned)prev_x < (unsigned)mapwidth && (unsigned)prev_y < (unsigned)mapheight &&
      walltex_map[prev_x][prev_y] > 0)
   {
      wt = PlainWallTile(walltex_map[prev_x][prev_y]);
   }
   if(wt > 0 && wt < MAXWALLTILES)
      return is_vert ? vertwall[wt] : horizwall[wt];
   return is_vert ? PickArchTextureVert(tx, ty) : PickArchTextureHoriz(tx, ty);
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
         byte sp_n = tileheight[nx][ny].special;
         byte f1 = is_vert ? ((xtilestep == -1) ? FILLET_NE : FILLET_NW) : ((ytilestep == -1) ? FILLET_SW : FILLET_NW);
         byte f2 = is_vert ? ((xtilestep == -1) ? FILLET_SE : FILLET_SW) : ((ytilestep == -1) ? FILLET_SE : FILLET_NE);
         byte fc = (sp_n == CELL_FULL90 || sp_n == CELL_STAIR_CURVE)
                   ? ((pf & f1) ? f1 : ((pf & f2) ? f2 : 0))
                   : ((frac < 0x8000L) ? ((pf & f1) ? f1 : 0) : ((pf & f2) ? f2 : 0));
         if(fc)
         {
            boolean skip_drop = false;
            if(PlatDropFilletPoint(nx, ny, fc, raw_x, raw_y, &ox, &oy, &skip_drop))
               adj_wh = CalcHeightAtPoint(ox, oy);
            else if(skip_drop)
               return;
         }
      }

      if(cur_viewz > cur_floorz)
      {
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
            if(col_ytop > col_ybot)
               wallheight[pixx] = adj_wh;
            else
               PushColPortalClip(pixx, adj_wh, col_ytop, col_ybot + 1);
         }
      }
      cur_floorz = next_floorz;
      return;
   }

   if(next_floorz > cur_floorz)
   {
      int f_tex = (floor_tex_map[nx][ny] > 0) ? (int)floor_tex_map[nx][ny] : (MAPSPOT(nx, ny, 2) & 63);
      word wt_map = walltex_map[nx][ny];
      if(wt_map == 0 && prev_x >= 0 && prev_x < mapwidth && prev_y >= 0 && prev_y < mapheight)
         wt_map = walltex_map[prev_x][prev_y];
      byte sp_n = tileheight[nx][ny].special;
      boolean is_stair_n = (sp_n == CELL_STAIR1_4 || sp_n == CELL_STAIR_STEEP32 ||
                            sp_n == CELL_STAIR_8 || sp_n == CELL_STAIR_CURVE ||
                            sp_n == CELL_STAIR_SQ_CURVE);
      int wallpic, other_pic;
      int texture = (int)(((is_vert ? raw_y : raw_x) + texdelta) >> 4) & 0xfc0;
      int y_bound;
      byte *tex;
      if(wt_map > 0)
      {
         int pw = PlainWallTile(wt_map);
         wallpic = is_vert ? vertwall[pw] : horizwall[pw];
         other_pic = is_vert ? horizwall[pw] : vertwall[pw];
      }
      else if(f_tex > 0 && !is_stair_n && tileheight[nx][ny].archtex == 0)
      {
         int pw = PlainWallTile(f_tex);
         wallpic = is_vert ? vertwall[pw] : horizwall[pw];
         other_pic = is_vert ? horizwall[pw] : vertwall[pw];
      }
      else
      {
         wallpic = is_vert ? PickArchTextureVert(nx, ny) : PickArchTextureHoriz(nx, ny);
         other_pic = is_vert ? PickArchTextureHoriz(nx, ny) : PickArchTextureVert(nx, ny);
      }

      if(is_vert ? (xtilestep == -1) : (ytilestep != -1))
         texture = 0xfc0 - texture;

      if(opt_edge_control && prev_x >= 0 && prev_x < mapwidth && prev_y >= 0 && prev_y < mapheight &&
         plat_fillet[prev_x][prev_y])
      {
         byte pf = plat_fillet[prev_x][prev_y];
         byte sp_p = tileheight[prev_x][prev_y].special;
         byte c1 = is_vert ? ((xtilestep == -1) ? FILLET_NW : FILLET_NE) : ((ytilestep == -1) ? FILLET_NW : FILLET_SW);
         byte c2 = is_vert ? ((xtilestep == -1) ? FILLET_SW : FILLET_SE) : ((ytilestep == -1) ? FILLET_NE : FILLET_SE);
         byte fc = (sp_p == CELL_FULL90 || sp_p == CELL_STAIR_CURVE)
                   ? ((pf & c1) ? c1 : ((pf & c2) ? c2 : 0))
                   : ((frac < 0x8000L) ? ((pf & c1) ? c1 : 0) : ((pf & c2) ? c2 : 0));
         if(fc)
         {
            long cx = ((long)prev_x << TILESHIFT) + 0x8000L;
            long cy = ((long)prev_y << TILESHIFT) + 0x8000L;
            long R = 32768L;
            long rx, ry, d;
            int lvl;
            if(tileheight[prev_x][prev_y].special == CELL_FULL90 ||
               tileheight[prev_x][prev_y].special == CELL_STAIR_CURVE)
            {
               cx = (long)prev_x << TILESHIFT;
               cy = (long)prev_y << TILESHIFT;
               if(fc == FILLET_NW)      { cx += TILEGLOBAL; cy += TILEGLOBAL; }
               else if(fc == FILLET_NE) { cy += TILEGLOBAL; }
               else if(fc == FILLET_SW) { cx += TILEGLOBAL; }
               R = 65536L;
            }
            ComputeRadialFilletAt(cx, cy, R, raw_x, raw_y, &ox, &oy);
            adj_wh = CalcHeightAtPoint(ox, oy);
            rx = ox - ((long)prev_x << TILESHIFT);
            ry = oy - ((long)prev_y << TILESHIFT);
            if(fc == FILLET_NW && rx <= ry)       { wallpic = PickPlatFilletTex(prev_x - 1, prev_y, prev_x, prev_y, true);  other_pic = PickPlatFilletTex(prev_x, prev_y - 1, prev_x, prev_y, false); texture = 0xfc0 - (int)(((oy + texdelta) >> 4) & 0xfc0); }
            else if(fc == FILLET_NW)              { wallpic = PickPlatFilletTex(prev_x, prev_y - 1, prev_x, prev_y, false); other_pic = PickPlatFilletTex(prev_x - 1, prev_y, prev_x, prev_y, true);  texture = (int)(((ox + texdelta) >> 4) & 0xfc0); }
            else if(fc == FILLET_NE && (TILEGLOBAL - rx) <= ry) { wallpic = PickPlatFilletTex(prev_x + 1, prev_y, prev_x, prev_y, true);  other_pic = PickPlatFilletTex(prev_x, prev_y - 1, prev_x, prev_y, false); texture = (int)(((oy + texdelta) >> 4) & 0xfc0); }
            else if(fc == FILLET_NE)              { wallpic = PickPlatFilletTex(prev_x, prev_y - 1, prev_x, prev_y, false); other_pic = PickPlatFilletTex(prev_x + 1, prev_y, prev_x, prev_y, true);  texture = (int)(((ox + texdelta) >> 4) & 0xfc0); }
            else if(fc == FILLET_SW && rx <= (TILEGLOBAL - ry)) { wallpic = PickPlatFilletTex(prev_x - 1, prev_y, prev_x, prev_y, true);  other_pic = PickPlatFilletTex(prev_x, prev_y + 1, prev_x, prev_y, false); texture = 0xfc0 - (int)(((oy + texdelta) >> 4) & 0xfc0); }
            else if(fc == FILLET_SW)              { wallpic = PickPlatFilletTex(prev_x, prev_y + 1, prev_x, prev_y, false); other_pic = PickPlatFilletTex(prev_x - 1, prev_y, prev_x, prev_y, true);  texture = 0xfc0 - (int)(((ox + texdelta) >> 4) & 0xfc0); }
            else if((TILEGLOBAL - rx) <= (TILEGLOBAL - ry)) { wallpic = PickPlatFilletTex(prev_x + 1, prev_y, prev_x, prev_y, true);  other_pic = PickPlatFilletTex(prev_x, prev_y + 1, prev_x, prev_y, false); texture = (int)(((oy + texdelta) >> 4) & 0xfc0); }
            else                                  { wallpic = PickPlatFilletTex(prev_x, prev_y + 1, prev_x, prev_y, false); other_pic = PickPlatFilletTex(prev_x + 1, prev_y, prev_x, prev_y, true);  texture = 0xfc0 - (int)(((ox + texdelta) >> 4) & 0xfc0); }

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
      if(opt_floors && y_bound <= col_uncov_bot)
      {
         int bot_beg = (y_bound > span_half_h) ? y_bound : span_half_h;
         if(bot_beg <= col_uncov_bot)
            PushUncovFloorSpan(pixx, bot_beg, col_uncov_bot, cur_floorz);
      }
      if(y_bound - 1 < col_ybot)
      {
         col_ybot = y_bound - 1;
         if(col_ybot + 1 < (int)col_ceil_cap[pixx])
            col_ceil_cap[pixx] = (short)(col_ybot + 1);
         PushColPortalClip(pixx, adj_wh, col_ytop, col_ybot + 1);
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
   PROF_SCOPE(PROF_HT_VERT);

   if(nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
      return;

   bnd_x = (xtilestep == -1) ? ((long)(nx + 1) << TILESHIFT) : ((long)nx << TILESHIFT);
   next_floorz = GetPointTileFloorZ(nx, ny, bnd_x, yintercept);
   next_ceilz = GetPointTileCeilZ(nx, ny, bnd_x, yintercept);
   next_sky = opt_high_ceil && ((tileheight[nx][ny].flags & TH_SKY) != 0);
   exit_arch_to_flat = (next_ceilz == cur_ceilz && !cur_ceil_sky && !next_sky &&
                        opt_arc && opt_high_ceil && opt_floor_mode != 0 && !(tileheight[nx][ny].flags & TH_ARCH_CUTOUT) &&
                        IsArchCutoutOnAxis(prev_x, prev_y, true));
   enter_flat_to_arch = (next_ceilz == cur_ceilz && !cur_ceil_sky && !next_sky &&
                         opt_arc && opt_high_ceil && opt_floor_mode != 0 && !(tileheight[prev_x][prev_y].flags & TH_ARCH_CUTOUT) &&
                         IsArchCutoutOnAxis(nx, ny, true));

   if(next_ceilz != cur_ceilz || next_sky != cur_ceil_sky || next_floorz != cur_floorz ||
      exit_arch_to_flat || enter_flat_to_arch)
   {
      sr_ray_dirty = true;
      col_prev_p2_vault = false;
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
            wallpic = PickArchTextureVert(prev_x, prev_y);
            texture = ((yintercept + texdelta) >> 4) & 0xfc0;
            if(xtilestep == -1)
               texture = 0xfc0 - texture;
            col_dark_room = IsCellDark(prev_x, prev_y);
            col_skip_floor_span = true;
            col_dbg_face = DBG_ARCH_LUNETTE;
            if(prev_x >= 0 && prev_x < mapwidth && prev_y >= 0 && prev_y < mapheight &&
               (tileheight[prev_x][prev_y].flags & TH_SLOPE_CEIL))
               col_z_tex_shift = cur_floorz;
            DrawWallSliceWithUpper(pixx, next_ceilz, top_z, wallh, wallpic, texture, -1, cur_floorz, col_ytop, col_ybot);
            col_z_tex_shift = 0;
            col_dbg_face = -1;
            col_skip_floor_span = false;
            col_dark_room = false;
         }
         {
            int painted_top = (top_z > next_ceilz)
               ? (horiz_y - (int)(((long)(top_z - cur_viewz) * (long)wallh) / 256L))
               : 0;
            y_bound = horiz_y - (int)(((long)(next_ceilz - cur_viewz) * (long)wallh) / 256L);
            if(top_z <= next_ceilz) painted_top = y_bound;
            if(y_bound > col_ytop)
               AdvanceColTopFloorCap(pixx, y_bound, painted_top, cur_floorz);
            if(opt_floors && y_bound > col_uncov_top)
            {
               int top_end = (y_bound <= span_half_h) ? (y_bound - 1) : (span_half_h - 1);
               PushUncovCeilSpan(pixx, col_uncov_top, top_end, CurCeilPlaneZ());
               col_uncov_top = y_bound;
            }
         }
      }
      else if(enter_flat_to_arch)
      {
         y_bound = horiz_y - (int)(((long)(cur_ceilz - cur_viewz) * (long)wallh) / 256L);
         if(y_bound > col_ytop)
            AdvanceColTopFloorCap(pixx, y_bound, y_bound, cur_floorz);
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
            boolean arch_in_nx = ((opt_arc && opt_floor_mode != 0) ||
                                  (tileheight[nx][ny].special == CELL_GROIN_VAULT && (tileheight[nx][ny].flags2 & TH2_HANGING)));
            boolean arch_in_prev = ((opt_arc && opt_floor_mode != 0) ||
                                    (tileheight[prev_x][prev_y].special == CELL_GROIN_VAULT && (tileheight[prev_x][prev_y].flags2 & TH2_HANGING)));
            cut_z = next_ceilz;
            if(arch_in_nx && IsArchCutoutOnAxis(nx, ny, true))
            {
               u = ((yintercept + texdelta) >> 10) & 63;
               cut_z = next_ceilz + NicheArchOffset(nx, ny, u);
               if(cut_z > cur_ceilz) cut_z = cur_ceilz;
               if(cur_ceilz > arch_niche_ceilz)
               {
                  arch_niche_ceilz = cur_ceilz;
                  arch_niche_dir = 1;
                  arch_niche_tx = (short)nx;
                  arch_niche_ty = (short)ny;
               }
            }
            if(arch_in_prev && IsArchCutoutOnAxis(prev_x, prev_y, true))
            {
               u = ((yintercept + texdelta) >> 10) & 63;
               top_z = cur_ceilz + NicheArchOffset(prev_x, prev_y, u);
            }

            wallpic = PickArchTextureVert(nx, ny);
            texture = ((yintercept + texdelta) >> 4) & 0xfc0;
            if(xtilestep == -1)
               texture = 0xfc0 - texture;
            col_dark_room = IsCellDark(prev_x, prev_y);
            col_skip_floor_span = true;
            col_dbg_face = DBG_ARCH_LUNETTE;
            if(prev_x >= 0 && prev_x < mapwidth && prev_y >= 0 && prev_y < mapheight &&
               (tileheight[prev_x][prev_y].flags & TH_SLOPE_CEIL))
               col_z_tex_shift = cur_floorz;
            DrawWallSliceWithUpper(pixx, cut_z, top_z, wallh, wallpic, texture, -1, cur_floorz, col_ytop, col_ybot);
            col_z_tex_shift = 0;
            col_dbg_face = -1;
            col_skip_floor_span = false;
            col_dark_room = false;

            {
               int painted_top;
               y_bound = horiz_y - (int)(((long)(cut_z - cur_viewz) * (long)wallh) / 256L);
               painted_top = (top_z > cut_z)
                  ? (horiz_y - (int)(((long)(top_z - cur_viewz) * (long)wallh) / 256L))
                  : y_bound;
               if(y_bound > col_ytop)
                  AdvanceColTopFloorCap(pixx, y_bound, painted_top, cur_floorz);
               if(opt_floors && y_bound > col_uncov_top)
               {
                  int top_end = (y_bound <= span_half_h) ? (y_bound - 1) : (span_half_h - 1);
                  int next_top = (y_bound <= col_ybot + 1) ? y_bound : (col_ybot + 1);
                  if(col_uncov_top <= top_end)
                     PushUncovCeilSpan(pixx, col_uncov_top, top_end, CurCeilPlaneZ());
                  if(next_top > col_uncov_top)
                     col_uncov_top = next_top;
               }
            }
         }
         else if(next_ceilz > cur_ceilz || cur_ceil_sky != next_sky)
         {
            boolean arch_in_prev = ((opt_arc && opt_floor_mode != 0) ||
                                    (tileheight[prev_x][prev_y].special == CELL_GROIN_VAULT && (tileheight[prev_x][prev_y].flags2 & TH2_HANGING)));
            cut_z = cur_ceilz;
            if(next_ceilz > cur_ceilz && arch_in_prev && IsArchCutoutOnAxis(prev_x, prev_y, true))
            {
               u = ((yintercept + texdelta) >> 10) & 63;
               cut_z = cur_ceilz + NicheArchOffset(prev_x, prev_y, u);
               if(cut_z > next_ceilz) cut_z = next_ceilz;
            }

            y_bound = horiz_y - (int)(((long)(cut_z - cur_viewz) * (long)wallh) / 256L);
            if(y_bound > col_ytop)
               AdvanceColTopFloorCap(pixx, y_bound, y_bound, cur_floorz);
            if(opt_floors && y_bound > col_uncov_top)
            {
               int top_end = (y_bound <= span_half_h) ? (y_bound - 1) : (span_half_h - 1);
               PushUncovCeilSpan(pixx, col_uncov_top, top_end, CurCeilPlaneZ());
               if(next_ceilz > cur_ceilz && !cur_ceil_sky && top_end >= col_uncov_top)
                  PushColSolidOcc(pixx, col_ceil_enter_wh, col_uncov_top, top_end + 1);
               col_uncov_top = y_bound;
            }
         }
      }
      if(next_ceilz != cur_ceilz || cur_ceil_sky != next_sky)
         col_ceil_enter_wh = wallh;
      cur_ceilz = next_ceilz;
      cur_ceil_sky = next_sky;

      ApplyFloorTransition(nx, ny, prev_x, prev_y, true, bnd_x, yintercept, next_floorz, wallh);
      PushColPortalClip(pixx, wallh, col_ytop, col_ybot + 1);
      if(col_ytop > col_ybot)
         wallheight[pixx] = wallh;
   }
}

static void CheckHeightTransitionHoriz(int nx, int ny, int prev_x, int prev_y)
{
   short next_floorz, next_ceilz, cut_z;
   boolean next_sky, exit_arch_to_flat, enter_flat_to_arch;
   long old_yint, bnd_y;
   int wallh, y_bound, wallpic, texture, u;
   PROF_SCOPE(PROF_HT_HORIZ);

   if(nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
      return;

   bnd_y = (ytilestep == -1) ? ((long)(ny + 1) << TILESHIFT) : ((long)ny << TILESHIFT);
   next_floorz = GetPointTileFloorZ(nx, ny, xintercept, bnd_y);
   next_ceilz = GetPointTileCeilZ(nx, ny, xintercept, bnd_y);
   next_sky = opt_high_ceil && ((tileheight[nx][ny].flags & TH_SKY) != 0);
   exit_arch_to_flat = (next_ceilz == cur_ceilz && !cur_ceil_sky && !next_sky &&
                        opt_arc && opt_high_ceil && opt_floor_mode != 0 && !(tileheight[nx][ny].flags & TH_ARCH_CUTOUT) &&
                        IsArchCutoutOnAxis(prev_x, prev_y, false));
   enter_flat_to_arch = (next_ceilz == cur_ceilz && !cur_ceil_sky && !next_sky &&
                         opt_arc && opt_high_ceil && opt_floor_mode != 0 && !(tileheight[prev_x][prev_y].flags & TH_ARCH_CUTOUT) &&
                         IsArchCutoutOnAxis(nx, ny, false));

   if(next_ceilz != cur_ceilz || next_sky != cur_ceil_sky || next_floorz != cur_floorz ||
      exit_arch_to_flat || enter_flat_to_arch)
   {
      sr_ray_dirty = true;
      col_prev_p2_vault = false;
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
            wallpic = PickArchTextureHoriz(prev_x, prev_y);
            texture = ((xintercept + texdelta) >> 4) & 0xfc0;
            if(ytilestep != -1)
               texture = 0xfc0 - texture;
            col_dark_room = IsCellDark(prev_x, prev_y);
            col_skip_floor_span = true;
            col_dbg_face = DBG_ARCH_LUNETTE;
            if(prev_x >= 0 && prev_x < mapwidth && prev_y >= 0 && prev_y < mapheight &&
               (tileheight[prev_x][prev_y].flags & TH_SLOPE_CEIL))
               col_z_tex_shift = cur_floorz;
            DrawWallSliceWithUpper(pixx, next_ceilz, top_z, wallh, wallpic, texture, -1, cur_floorz, col_ytop, col_ybot);
            col_z_tex_shift = 0;
            col_dbg_face = -1;
            col_skip_floor_span = false;
            col_dark_room = false;
         }
         {
            int painted_top = (top_z > next_ceilz)
               ? (horiz_y - (int)(((long)(top_z - cur_viewz) * (long)wallh) / 256L))
               : 0;
            y_bound = horiz_y - (int)(((long)(next_ceilz - cur_viewz) * (long)wallh) / 256L);
            if(top_z <= next_ceilz) painted_top = y_bound;
            if(y_bound > col_ytop)
               AdvanceColTopFloorCap(pixx, y_bound, painted_top, cur_floorz);
            if(opt_floors && y_bound > col_uncov_top)
            {
               int top_end = (y_bound <= span_half_h) ? (y_bound - 1) : (span_half_h - 1);
               PushUncovCeilSpan(pixx, col_uncov_top, top_end, CurCeilPlaneZ());
               col_uncov_top = y_bound;
            }
         }
      }
      else if(enter_flat_to_arch)
      {
         y_bound = horiz_y - (int)(((long)(cur_ceilz - cur_viewz) * (long)wallh) / 256L);
         if(y_bound > col_ytop)
            AdvanceColTopFloorCap(pixx, y_bound, y_bound, cur_floorz);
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
            boolean arch_in_nx = ((opt_arc && opt_floor_mode != 0) ||
                                  (tileheight[nx][ny].special == CELL_GROIN_VAULT && (tileheight[nx][ny].flags2 & TH2_HANGING)));
            boolean arch_in_prev = ((opt_arc && opt_floor_mode != 0) ||
                                    (tileheight[prev_x][prev_y].special == CELL_GROIN_VAULT && (tileheight[prev_x][prev_y].flags2 & TH2_HANGING)));
            cut_z = next_ceilz;
            if(arch_in_nx && IsArchCutoutOnAxis(nx, ny, false))
            {
               u = ((xintercept + texdelta) >> 10) & 63;
               cut_z = next_ceilz + NicheArchOffset(nx, ny, u);
               if(cut_z > cur_ceilz) cut_z = cur_ceilz;
               if(cur_ceilz > arch_niche_ceilz)
               {
                  arch_niche_ceilz = cur_ceilz;
                  arch_niche_dir = 2;
                  arch_niche_tx = (short)nx;
                  arch_niche_ty = (short)ny;
               }
            }
            if(arch_in_prev && IsArchCutoutOnAxis(prev_x, prev_y, false))
            {
               u = ((xintercept + texdelta) >> 10) & 63;
               top_z = cur_ceilz + NicheArchOffset(prev_x, prev_y, u);
            }

            wallpic = PickArchTextureHoriz(nx, ny);
            texture = ((xintercept + texdelta) >> 4) & 0xfc0;
            if(ytilestep != -1)
               texture = 0xfc0 - texture;
            col_dark_room = IsCellDark(prev_x, prev_y);
            col_skip_floor_span = true;
            col_dbg_face = DBG_ARCH_LUNETTE;
            if(prev_x >= 0 && prev_x < mapwidth && prev_y >= 0 && prev_y < mapheight &&
               (tileheight[prev_x][prev_y].flags & TH_SLOPE_CEIL))
               col_z_tex_shift = cur_floorz;
            DrawWallSliceWithUpper(pixx, cut_z, top_z, wallh, wallpic, texture, -1, cur_floorz, col_ytop, col_ybot);
            col_z_tex_shift = 0;
            col_dbg_face = -1;
            col_skip_floor_span = false;
            col_dark_room = false;

            {
               int painted_top;
               y_bound = horiz_y - (int)(((long)(cut_z - cur_viewz) * (long)wallh) / 256L);
               painted_top = (top_z > cut_z)
                  ? (horiz_y - (int)(((long)(top_z - cur_viewz) * (long)wallh) / 256L))
                  : y_bound;
               if(y_bound > col_ytop)
                  AdvanceColTopFloorCap(pixx, y_bound, painted_top, cur_floorz);
               if(opt_floors && y_bound > col_uncov_top)
               {
                  int top_end = (y_bound <= span_half_h) ? (y_bound - 1) : (span_half_h - 1);
                  int next_top = (y_bound <= col_ybot + 1) ? y_bound : (col_ybot + 1);
                  if(col_uncov_top <= top_end)
                     PushUncovCeilSpan(pixx, col_uncov_top, top_end, CurCeilPlaneZ());
                  if(next_top > col_uncov_top)
                     col_uncov_top = next_top;
               }
            }
         }
         else if(next_ceilz > cur_ceilz || cur_ceil_sky != next_sky)
         {
            boolean arch_in_prev = ((opt_arc && opt_floor_mode != 0) ||
                                    (tileheight[prev_x][prev_y].special == CELL_GROIN_VAULT && (tileheight[prev_x][prev_y].flags2 & TH2_HANGING)));
            cut_z = cur_ceilz;
            if(next_ceilz > cur_ceilz && arch_in_prev && IsArchCutoutOnAxis(prev_x, prev_y, false))
            {
               u = ((xintercept + texdelta) >> 10) & 63;
               cut_z = cur_ceilz + NicheArchOffset(prev_x, prev_y, u);
               if(cut_z > next_ceilz) cut_z = next_ceilz;
            }

            y_bound = horiz_y - (int)(((long)(cut_z - cur_viewz) * (long)wallh) / 256L);
            if(y_bound > col_ytop)
               AdvanceColTopFloorCap(pixx, y_bound, y_bound, cur_floorz);
            if(opt_floors && y_bound > col_uncov_top)
            {
               int top_end = (y_bound <= span_half_h) ? (y_bound - 1) : (span_half_h - 1);
               PushUncovCeilSpan(pixx, col_uncov_top, top_end, CurCeilPlaneZ());
               if(next_ceilz > cur_ceilz && !cur_ceil_sky && top_end >= col_uncov_top)
                  PushColSolidOcc(pixx, col_ceil_enter_wh, col_uncov_top, top_end + 1);
               col_uncov_top = y_bound;
            }
         }
      }
      if(next_ceilz != cur_ceilz || cur_ceil_sky != next_sky)
         col_ceil_enter_wh = wallh;
      cur_ceilz = next_ceilz;
      cur_ceil_sky = next_sky;

      ApplyFloorTransition(nx, ny, prev_x, prev_y, false, xintercept, bnd_y, next_floorz, wallh);
      PushColPortalClip(pixx, wallh, col_ytop, col_ybot + 1);
      if(col_ytop > col_ybot)
         wallheight[pixx] = wallh;
   }
}


static void ApplyRadialFillet(long cx, long cy, long R)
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
                     ((long)ty << TILESHIFT) + 0x8000L, 32768L);
}

static void ApplyFullCornerFillet(int tx, int ty, byte corner)
{
   long cx = (long)tx << TILESHIFT;
   long cy = (long)ty << TILESHIFT;
   if(corner == FILLET_NW)      { cx += TILEGLOBAL; cy += TILEGLOBAL; }
   else if(corner == FILLET_NE) { cy += TILEGLOBAL; }
   else if(corner == FILLET_SW) { cx += TILEGLOBAL; }
   ApplyRadialFillet(cx, cy, 65536L);
}

static void ApplyQuarterCol(int tx, int ty, byte corner)
{
   long cx = (long)tx << TILESHIFT;
   long cy = (long)ty << TILESHIFT;
   PROF_SCOPE(PROF_QUARTER_COL);

   if(corner == FILLET_NE)      { cx += TILEGLOBAL; }
   else if(corner == FILLET_SW) { cy += TILEGLOBAL; }
   else if(corner == FILLET_SE) { cx += TILEGLOBAL; cy += TILEGLOBAL; }

   if(!no_fpu)
   {
      double vx = (double)(xintercept - viewx);
      double vy = (double)(yintercept - viewy);
      double px = (double)(viewx - cx);
      double py = (double)(viewy - cy);
      double R = 32768.0;
      double a = vx * vx + vy * vy;
      double b = px * vx + py * vy;
      double c = px * px + py * py - R * R;
      double disc, u, ix, iy;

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
   else
   {
      long orig_vx = xintercept - viewx;
      long orig_vy = yintercept - viewy;
      long vx = orig_vx >> 7;
      long vy = orig_vy >> 7;
      long px = (viewx - cx) >> 7;
      long py = (viewy - cy) >> 7;
      __int64 a = (__int64)vx * vx + (__int64)vy * vy;
      __int64 b = (__int64)px * vx + (__int64)py * vy;
      __int64 c = (__int64)px * px + (__int64)py * py - (256L * 256L);
      __int64 disc, sq, num;
      long ix, iy;

      if(c <= 0 || a <= 0)
         return;
      disc = b * b - a * c;
      if(disc < 0)
         return;
      sq = (__int64)isqrt64((unsigned __int64)disc);
      num = -b - sq;
      if(num <= 0 || num >= a)
         return;

      ix = viewx + (long)((num * orig_vx) / a);
      iy = viewy + (long)((num * orig_vy) / a);

      if(corner == FILLET_NW && (ix < cx || iy < cy)) return;
      if(corner == FILLET_NE && (ix > cx || iy < cy)) return;
      if(corner == FILLET_SW && (ix < cx || iy > cy)) return;
      if(corner == FILLET_SE && (ix > cx || iy > cy)) return;

      xintercept = ix;
      yintercept = iy;
   }
}

static void RenderShortWallSliceWithTopCap(long ex, long ey,
                                           int wh_entry, int wpic, int opic, int tc, int bl,
                                           short bot_z, short top_z, boolean is_dark, byte dbg_face)
{
   long old_x = xintercept, old_y = yintercept;
   int wh_exit, y_front, y_back, y_occ;

   col_dark_room = is_dark;
   col_blend_level = bl;
   if(bl > 0)
      col_blend_tex = Pages + (opic << 12) + ((tc & 63) << 6);
   col_skip_ceil_span = true;
   col_dbg_face = dbg_face;
   DrawWallSlice(pixx, bot_z, top_z, wh_entry, Pages + (wpic << 12) + ((tc & 63) << 6), col_ytop, col_ybot);
   col_dbg_face = -1;
   col_skip_ceil_span = false;
   col_blend_level = 0;
   col_blend_tex = NULL;
   col_dark_room = false;

   y_front = horiz_y - (int)(((long)(top_z - cur_viewz) * (long)wh_entry) / 256L);
   xintercept = ex;
   yintercept = ey;
   wh_exit = CalcHeight();
   xintercept = old_x;
   yintercept = old_y;
   if(wh_exit <= 0) wh_exit = wh_entry;
   y_back = horiz_y - (int)(((long)(top_z - cur_viewz) * (long)wh_exit) / 256L);

   if(cur_viewz > top_z)
   {
      int cap_y0 = (y_back > col_ytop) ? y_back : col_ytop;
      int cap_y1 = y_front - 1;
      if(cap_y1 > col_ybot) cap_y1 = col_ybot;
      if(opt_floors && cap_y1 > col_uncov_bot) cap_y1 = col_uncov_bot;
      if(opt_floors && cap_y0 <= cap_y1)
         PushUncovFloorSpan(pixx, cap_y0, cap_y1, top_z);
      y_occ = (y_back < y_front) ? y_back : y_front;
   }
   else
   {
      y_occ = y_front;
   }

   if(y_occ - 1 < col_ybot)
   {
      col_ybot = y_occ - 1;
      if(col_ybot + 1 < (int)col_ceil_cap[pixx])
         col_ceil_cap[pixx] = (short)(col_ybot + 1);
   }
   if(col_ytop > col_ybot)
      wallheight[pixx] = (cur_viewz > top_z && y_back < y_front && col_ytop >= y_front) ? wh_entry
                       : ((cur_viewz > top_z && y_back < y_front) ? wh_exit : wh_entry);
   else if(cur_viewz > top_z && y_back < y_front)
   {
      PushColPortalClip(pixx, wh_entry, col_ytop, y_front);
      PushColPortalClip(pixx, wh_exit, col_ytop, col_ybot + 1);
   }
   else
      PushColPortalClip(pixx, wh_entry, col_ytop, col_ybot + 1);
   {
      int floor_occ = (cur_viewz > top_z) ? y_front : y_occ;
      if(opt_floors && floor_occ <= col_uncov_bot)
      {
         int bot_beg = (floor_occ > span_half_h) ? floor_occ : span_half_h;
         if(bot_beg <= col_uncov_bot)
            PushUncovFloorSpan(pixx, bot_beg, col_uncov_bot, cur_floorz);
      }
   }
   if(opt_floors && y_occ - 1 < col_uncov_bot)
      col_uncov_bot = y_occ - 1;
}

static void RenderHangingWallSliceWithBotCap(long ex, long ey,
                                              int wh_entry, int wpic, int opic, int tc, int bl,
                                              short bot_z, short top_z, boolean is_dark, byte dbg_face)
{
   long old_x = xintercept, old_y = yintercept;
   int wh_exit, y_top_f, y_bot_f, y_bot_b, y_occ_top;

   y_top_f = horiz_y - (int)(((long)(top_z - cur_viewz) * (long)wh_entry) / 256L);
   y_bot_f = horiz_y - (int)(((long)(bot_z - cur_viewz) * (long)wh_entry) / 256L);

   if(opt_floors && y_top_f > col_uncov_top)
   {
      int ceil_end = (y_top_f - 1 < col_ybot) ? (y_top_f - 1) : col_ybot;
      if(col_uncov_top <= ceil_end)
         PushUncovCeilSpan(pixx, col_uncov_top, ceil_end, CurCeilPlaneZ());
   }

   col_dark_room = is_dark;
   col_blend_level = bl;
   if(bl > 0)
      col_blend_tex = Pages + (opic << 12) + ((tc & 63) << 6);
   col_no_span_mark = true;
   col_dbg_face = dbg_face;
   DrawWallSlice(pixx, bot_z, top_z, wh_entry, Pages + (wpic << 12) + ((tc & 63) << 6), col_ytop, col_ybot);
   col_dbg_face = -1;
   col_no_span_mark = false;
   col_blend_level = 0;
   col_blend_tex = NULL;
   col_dark_room = false;

   xintercept = ex;
   yintercept = ey;
   wh_exit = CalcHeight();
   xintercept = old_x;
   yintercept = old_y;
   if(wh_exit <= 0) wh_exit = wh_entry;
   y_bot_b = horiz_y - (int)(((long)(bot_z - cur_viewz) * (long)wh_exit) / 256L);

   if(cur_viewz < bot_z && y_bot_b > y_bot_f)
   {
      int cap_y0 = (y_bot_f > col_ytop) ? y_bot_f : col_ytop;
      int cap_y1 = (y_bot_b - 1 < col_ybot) ? (y_bot_b - 1) : col_ybot;
      if(opt_floors && cap_y0 <= cap_y1)
      {
         PushUncovCeilSpan(pixx, cap_y0, cap_y1, bot_z);
         PushColSolidOcc(pixx, wh_entry, cap_y0, cap_y1 + 1);
      }
      y_occ_top = y_bot_b;
   }
   else
   {
      y_occ_top = y_bot_f;
   }

   if(y_occ_top > col_ytop)
      AdvanceColTopFloorCap(pixx, y_occ_top, (top_z > bot_z) ? y_top_f : y_occ_top, cur_floorz);
   if(col_ytop > col_uncov_top)
      col_uncov_top = col_ytop;
   if(col_ytop > col_ybot)
      wallheight[pixx] = wh_entry;
   else
      PushColPortalClip(pixx, wh_entry, col_ytop, col_ybot + 1);
}

static void CalcQuarterCrossBox(byte mask, double x0, double y0,
                                double *bx0, double *bx1, double *by0, double *by1)
{
   double lx0 = x0 + 16384.0, lx1 = x0 + 49152.0;
   double ly0 = y0 + 16384.0, ly1 = y0 + 49152.0;
   if(mask & 0x20) { ly0 = y0; ly1 = y0 + 65536.0; }
   else if(mask & 0x40) { lx0 = x0; lx1 = x0 + 65536.0; }
   else if(mask & 0x10)
   {
      if(mask & 1) { ly0 = y0; ly1 = y0 + 32768.0; }
      else if(mask & 2) { lx0 = x0 + 32768.0; lx1 = x0 + 65536.0; }
      else if(mask & 4) { ly0 = y0 + 32768.0; ly1 = y0 + 65536.0; }
      else if(mask & 8) { lx0 = x0; lx1 = x0 + 32768.0; }
   }
   *bx0 = lx0; *bx1 = lx1; *by0 = ly0; *by1 = ly1;
}

static void AddColBridgeOcc(int nb0, int nb1)
{
   int k;
   if(nb0 > nb1)
      return;
   for(k = 0; k < col_br_cnt; )
   {
      if(nb0 <= (int)col_br_y1[k] + 1 && nb1 >= (int)col_br_y0[k] - 1)
      {
         if((int)col_br_y0[k] < nb0) nb0 = (int)col_br_y0[k];
         if((int)col_br_y1[k] > nb1) nb1 = (int)col_br_y1[k];
         col_br_y0[k] = col_br_y0[col_br_cnt - 1];
         col_br_y1[k] = col_br_y1[col_br_cnt - 1];
         col_br_cnt--;
      }
      else
         k++;
   }
   if(col_br_cnt < MAX_BRIDGE_OCC)
   {
      col_br_y0[col_br_cnt] = (short)nb0;
      col_br_y1[col_br_cnt] = (short)nb1;
      col_br_cnt++;
   }
}

static void EmitDeferredBridgeCeil(int cy0, int cy1, short eff_bot, int occ_wh)
{
   if(!opt_floors || cur_viewz >= eff_bot || cy0 > cy1)
      return;
   if(cy1 >= (int)col_ceil_cap[pixx])
      cy1 = (int)col_ceil_cap[pixx] - 1;
   if(cy1 > col_ybot)
      cy1 = col_ybot;
   if(cy0 <= cy1)
   {
      PushUncovCeilSpan(pixx, cy0, cy1, eff_bot);
      AddColBridgeOcc(cy0, cy1);
      PushColSolidOcc(pixx, occ_wh, cy0, cy1 + 1);
   }
}

static void RenderFloatBoxOccluderEx(int tx, int ty, long ox, long oy, long ex, long ey,
                                     int wpic, int opic, int tc, int bl,
                                     boolean inside, boolean hide_rim,
                                     short eff_bot, short eff_top, byte dbg_face,
                                     boolean defer_bot_ceil, int *out_cy0, int *out_cy1, int *out_occ_wh)
{
   long old_x = xintercept, old_y = yintercept;
   int wh, wh_exit, y_top_f, y_bot_f, y_top_b, y_bot_b, b_y0, b_y1, ceil_occ_wh;
   boolean at_cam = (inside && labs(ox - viewx) <= 2 && labs(oy - viewy) <= 2);

   if(out_cy0) *out_cy0 = 1;
   if(out_cy1) *out_cy1 = 0;
   if(out_occ_wh) *out_occ_wh = 800;

   xintercept = ox; yintercept = oy; wh = CalcHeight(); if(wh <= 0) wh = 800;
   xintercept = ex; yintercept = ey; wh_exit = CalcHeight(); if(wh_exit <= 0) wh_exit = wh;
   xintercept = old_x; yintercept = old_y;
   ceil_occ_wh = at_cam ? 32000 : wh;
   if(out_occ_wh) *out_occ_wh = ceil_occ_wh;

   y_top_f = horiz_y - (int)(((long)(eff_top - cur_viewz) * (long)wh) / 256L);
   y_bot_f = hide_rim
      ? (horiz_y - (int)(((long)(eff_bot - cur_viewz) * (long)wh + 128L) / 256L))
      : (horiz_y - (int)(((long)(eff_bot - cur_viewz) * (long)wh) / 256L));
   y_top_b = horiz_y - (int)(((long)(eff_top - cur_viewz) * (long)wh_exit) / 256L);
   y_bot_b = horiz_y - (int)(((long)(eff_bot - cur_viewz) * (long)wh_exit + 128L) / 256L);

   if(!hide_rim)
   {
      int r0 = (y_top_f > col_ytop) ? y_top_f : col_ytop;
      int r1 = (y_bot_f - 1 < col_ybot) ? (y_bot_f - 1) : col_ybot;
      col_br_drawing = true;
      col_no_span_mark = true;
      col_dark_room = IsCellDark(tx, ty);
      col_blend_level = bl;
      if(bl > 0)
         col_blend_tex = Pages + (opic << 12) + ((tc & 63) << 6);
      col_dbg_face = dbg_face;
      DrawWallSlice(pixx, eff_bot, eff_top, wh, Pages + (wpic << 12) + ((tc & 63) << 6), col_ytop, col_ybot);
      col_dbg_face = -1;
      col_blend_level = 0;
      col_blend_tex = NULL;
      col_dark_room = false;
      col_no_span_mark = false;
      col_br_drawing = false;
      AddColBridgeOcc(r0, r1);
      PushColSolidOcc(pixx, wh, r0, r1 + 1);
   }

   if(at_cam && cur_viewz >= eff_bot && cur_viewz <= eff_top)
      return;

   b_y0 = (cur_viewz > eff_top && y_top_b < y_top_f) ? y_top_b : y_top_f;
   b_y1 = (cur_viewz < eff_bot && y_bot_b > y_bot_f) ? y_bot_b : y_bot_f;
   if(b_y0 < col_ytop) b_y0 = col_ytop;
   if(b_y1 - 1 > col_ybot) b_y1 = col_ybot + 1;

   if(opt_floors)
   {
      if(cur_viewz > eff_top)
      {
         int fy0 = (b_y0 > span_half_h) ? b_y0 : span_half_h;
         int fy1 = at_cam ? col_ybot : ((y_top_f - 1 < col_ybot) ? (y_top_f - 1) : col_ybot);
         if(fy0 <= fy1)
         {
            PushUncovFloorSpan(pixx, fy0, fy1, eff_top);
            AddColBridgeOcc(fy0, fy1);
            PushColSolidOcc(pixx, wh_exit, fy0, fy1 + 1);
         }
      }
      if(cur_viewz < eff_bot)
      {
         int cy0 = at_cam ? col_ytop : ((y_bot_f > col_ytop) ? y_bot_f : col_ytop);
         int cy1 = (b_y1 - 1 < span_half_h - 1) ? (b_y1 - 1) : (span_half_h - 1);
         if(cy0 <= cy1)
         {
            if(defer_bot_ceil)
            {
               if(out_cy0) *out_cy0 = cy0;
               if(out_cy1) *out_cy1 = cy1;
            }
            else
            {
               PushUncovCeilSpan(pixx, cy0, cy1, eff_bot);
               AddColBridgeOcc(cy0, cy1);
               PushColSolidOcc(pixx, ceil_occ_wh, cy0, cy1 + 1);
            }
         }
      }
   }
}

static void RenderFloatBoxOccluder(int tx, int ty, long ox, long oy, long ex, long ey,
                                   int wpic, int opic, int tc, int bl,
                                   boolean inside, boolean hide_rim,
                                   short eff_bot, short eff_top, byte dbg_face)
{
   RenderFloatBoxOccluderEx(tx, ty, ox, oy, ex, ey, wpic, opic, tc, bl,
                            inside, hide_rim, eff_bot, eff_top, dbg_face,
                            false, NULL, NULL, NULL);
}

static void ApplyPillarTex(int wx, int wy, long ox, long oy, int *wallpic, int *other_pic, int *tex_col);

static void GetOpenSpecialZSpan(int tx, int ty, short t_floorz, short t_ceilz,
                                short *out_bot, short *out_top, boolean *out_vault_qcol)
{
   byte sp = tileheight[tx][ty].special;
   boolean is_hanging = opt_high_ceil && ((tileheight[tx][ty].flags2 & TH2_HANGING) != 0);
   boolean is_offset32 = opt_high_ceil && !is_hanging && ((tileheight[tx][ty].flags2 & TH2_OFFSET32) != 0);
   boolean is_offset64 = is_offset32 && (sp != CELL_BRIDGE) && ((tileheight[tx][ty].flags2 & TH2_OFFSET64) != 0);
   short off_z = is_offset64 ? TILE_UNIT_HEIGHT : (is_offset32 ? (TILE_UNIT_HEIGHT / 2) : 0);
   short sp_z = opt_high_ceil ? tileheight[tx][ty].sp_topz : TILE_UNIT_HEIGHT;
   short ceil_cap = ((tileheight[tx][ty].flags & TH_ARCH_CUTOUT) && opt_arc && opt_high_ceil)
                    ? (short)(t_ceilz + (TILE_UNIT_HEIGHT / 2)) : t_ceilz;
   short eff_bot, eff_top;
   boolean is_vault_qcol = false;

   if(sp == CELL_FLOOR_SPRITE)
   {
      short thick = (tileheight[tx][ty].flags2 & TH2_FSPR_THICK) ? 4 : 0;
      if(is_hanging)
      {
         eff_top = (tileheight[tx][ty].flags & TH_SKY) ? (short)(sp_z + thick) : t_ceilz;
         eff_bot = (short)(eff_top - thick);
         if(eff_bot < t_floorz) eff_bot = t_floorz;
      }
      else
      {
         eff_top = sp_z;
         if(eff_top > ceil_cap) eff_top = ceil_cap;
         eff_bot = (short)(eff_top - thick);
         if(eff_bot < t_floorz) eff_bot = t_floorz;
      }
   }
   else if(sp == CELL_BRIDGE || sp == CELL_TRAPDOOR)
   {
      eff_top = sp_z;
      eff_bot = (short)(sp_z - 8);
      if(eff_bot < t_floorz) eff_bot = t_floorz;
   }
   else if(is_hanging)
   {
      eff_bot = sp_z;
      if(eff_bot < t_floorz) eff_bot = t_floorz;
      if(eff_bot > t_ceilz) eff_bot = t_ceilz;
      eff_top = t_ceilz;
   }
   else
   {
      if(sp_z > ceil_cap) sp_z = ceil_cap;
      if(sp == CELL_QUARTERBOX && (tilefillet[tx][ty] & 0x60))
      {
         eff_top = sp_z;
         eff_bot = (short)(eff_top - (TILE_UNIT_HEIGHT / 2));
         if(eff_bot < t_floorz) eff_bot = t_floorz;
      }
      else
      {
         is_vault_qcol = (sp == CELL_QUARTERCOL &&
                          opt_high_ceil && opt_vault != 0 &&
                          t_ceilz >= VaultMinCeilZ() &&
                          !(tileheight[tx][ty].flags & (TH_SKY | TH_ARCH_CUTOUT | TH_NO_VAULT)) &&
                          sp_z >= t_ceilz);
         eff_bot = (short)(t_floorz + off_z);
         if(eff_bot > sp_z) eff_bot = sp_z;
         eff_top = is_vault_qcol ? (short)(t_ceilz - 32) : sp_z;
      }
   }
   *out_bot = eff_bot;
   *out_top = eff_top;
   if(out_vault_qcol) *out_vault_qcol = is_vault_qcol;
}

static int GetTileAABBSubBoxes(int tx, int ty, int base_vpic, int base_hpic, int custom_aw,
                               double *bx0, double *bx1, double *by0, double *by1,
                               int *vpics, int *hpics)
{
   byte sp, mask;
   double x0, y0;
   int cnt = 0, c;
   if(tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return 0;
   if(tilemap[tx][ty] != 0)
      return 0;
   sp = tileheight[tx][ty].special;
   mask = tilefillet[tx][ty];
   x0 = (double)((long)tx << TILESHIFT);
   y0 = (double)((long)ty << TILESHIFT);

   if(sp == CELL_BRIDGE)
   {
      bx0[0] = (mask & 0x20) ? (x0 + 16384.0) : x0;
      bx1[0] = (mask & 0x20) ? (x0 + 49152.0) : (x0 + 65536.0);
      by0[0] = (mask & 0x40) ? (y0 + 16384.0) : y0;
      by1[0] = (mask & 0x40) ? (y0 + 49152.0) : (y0 + 65536.0);
      vpics[0] = base_vpic; hpics[0] = base_hpic;
      return 1;
   }
   if(sp == CELL_TRAPDOOR)
   {
      long lx0[2], lx1[2], ly0[2], ly1[2];
      int tcnt = GetTrapdoorTileBoxes(tx, ty, lx0, lx1, ly0, ly1);
      int i;
      for(i = 0; i < tcnt && i < 4; i++)
      {
         bx0[i] = (double)lx0[i]; bx1[i] = (double)lx1[i];
         by0[i] = (double)ly0[i]; by1[i] = (double)ly1[i];
         vpics[i] = base_vpic; hpics[i] = base_hpic;
      }
      return tcnt;
   }
   if(sp == CELL_QUARTERBOX && (mask & 0x70))
   {
      CalcQuarterCrossBox(mask, x0, y0, &bx0[0], &bx1[0], &by0[0], &by1[0]);
      vpics[0] = base_vpic; hpics[0] = base_hpic;
      return 1;
   }
   if(sp == CELL_SMALLBOX && (mask & 0x10))
   {
      bx0[0] = x0 + 24576.0; bx1[0] = x0 + 40960.0;
      by0[0] = y0 + 24576.0; by1[0] = y0 + 40960.0;
      vpics[0] = base_vpic; hpics[0] = base_hpic;
      return 1;
   }
   if(sp == CELL_QUARTERBOX || sp == CELL_SMALLBOX)
   {
      double side = (sp == CELL_SMALLBOX) ? 16384.0 : 32768.0;
      for(c = 0; c < 4; c++)
      {
         byte bit = (byte)(1 << c);
         int hx, vy, vp = -1, hp = -1;
         byte wt;
         if(!(mask & bit)) continue;
         bx0[cnt] = (c == 0 || c == 2) ? x0 : (x0 + 65536.0 - side);
         bx1[cnt] = bx0[cnt] + side;
         by0[cnt] = (c == 0 || c == 1) ? y0 : (y0 + 65536.0 - side);
         by1[cnt] = by0[cnt] + side;
         hx = tx + ((c == 0 || c == 2) ? -1 : 1);
         vy = ty + ((c == 0 || c == 1) ? -1 : 1);
         if(custom_aw == 0 && hx >= 0 && hx < mapwidth)
         {
            wt = tilemap[hx][ty];
            if(wt != 0 && !(wt & 0x80) && wt != 64)
            {
               int pw = PlainWallTile(wt & 63);
               vp = vertwall[pw]; hp = horizwall[pw];
            }
         }
         if(custom_aw == 0 && vp < 0 && vy >= 0 && vy < mapheight)
         {
            wt = tilemap[tx][vy];
            if(wt != 0 && !(wt & 0x80) && wt != 64)
            {
               int pw = PlainWallTile(wt & 63);
               vp = vertwall[pw]; hp = horizwall[pw];
            }
         }
         vpics[cnt] = (vp >= 0) ? vp : base_vpic;
         hpics[cnt] = (hp >= 0) ? hp : base_hpic;
         cnt++;
      }
   }
   return cnt;
}

static boolean BoxCoversUpwindSeam(double px, double py, boolean is_vert, double rdx, double rdy,
                                   double bx0, double bx1, double by0, double by1)
{
   double rlen = fabs(rdx) + fabs(rdy);
   double eps, upx, upy;
   if(rlen < 1e-6)
      return false;
   eps = 4.0 / rlen;
   upx = px - eps * rdx;
   upy = py - eps * rdy;
   if(is_vert)
   {
      if(upy < by0 || upy > by1) return false;
      if(rdx > 0.0) return (bx1 >= px - 1.5 && bx0 <= upx);
      if(rdx < 0.0) return (bx0 <= px + 1.5 && bx1 >= upx);
      return false;
   }
   if(upx < bx0 || upx > bx1) return false;
   if(rdy > 0.0) return (by1 >= py - 1.5 && by0 <= upy);
   if(rdy < 0.0) return (by0 <= py + 1.5 && by1 >= upy);
   return false;
}

static boolean NeighborCoversUpwindSeam(int nx, int ny, double px, double py,
                                        boolean is_vert, double rdx, double rdy,
                                        short req_bot, short req_top)
{
   double nbx0[4], nbx1[4], nby0[4], nby1[4];
   int nvp[4], nhp[4], ncnt, j;
   short nbot, ntop;
   if(nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
      return false;
   if(tilemap[nx][ny] != 0)
   {
      byte t = tilemap[nx][ny];
      if(!(t & 0x80) && t != 64 && tileheight[nx][ny].special == CELL_NORMAL &&
         !(tileheight[nx][ny].flags & TH_ARCH_CUTOUT) &&
         !(tileheight[nx][ny].flags2 & TH2_HANGING))
      {
         short nw_top = opt_high_ceil
                        ? ((tileheight[nx][ny].sp_topz < tileheight[nx][ny].ceilz)
                           ? tileheight[nx][ny].sp_topz : tileheight[nx][ny].ceilz)
                        : TILE_UNIT_HEIGHT;
         short nw_bot = opt_high_ceil ? tileheight[nx][ny].floorz : 0;
         if(nw_bot <= req_bot && nw_top >= req_top)
            return true;
      }
      return false;
   }
   GetOpenSpecialZSpan(nx, ny, tileheight[nx][ny].floorz, tileheight[nx][ny].ceilz, &nbot, &ntop, NULL);
   if(nbot > req_bot || ntop < req_top)
      return false;
   ncnt = GetTileAABBSubBoxes(nx, ny, 0, 0, 0, nbx0, nbx1, nby0, nby1, nvp, nhp);
   for(j = 0; j < ncnt; j++)
   {
      if(BoxCoversUpwindSeam(px, py, is_vert, rdx, rdy, nbx0[j], nbx1[j], nby0[j], nby1[j]))
         return true;
   }
   return false;
}

static void ApplyPillarTex(int wx, int wy, long ox, long oy, int *wallpic, int *other_pic, int *tex_col);

static boolean BoxRayTestWH(int tx, int ty, double cx_off, double cy_off, double hx, double hy,
                          long ent_x, long ent_y,
                          double rdx, double rdy, double t_min,
                          int base_vpic, int base_hpic,
                          long *outx, long *outy, long *out_ex, long *out_ey,
                          double *out_enter_t, double *out_exit_t,
                          int *out_texcol, boolean *out_vert,
                          int *out_wpic, int *out_opic, boolean *out_inside)
{
   double ccx = (double)((long)tx << TILESHIFT) + cx_off;
   double ccy = (double)((long)ty << TILESHIFT) + cy_off;
   double bx0 = ccx - hx, bx1 = ccx + hx;
   double by0 = ccy - hy, by1 = ccy + hy;
   double sx = (double)ent_x, sy = (double)ent_y;
   double tx0, tx1, t_xmin, t_xmax, ty0, ty1, t_ymin, t_ymax, t_enter, t_exit, t_eff;
   boolean is_v, strictly_in;

   *out_inside = false;
   if(rdx != 0.0)
   {
      tx0 = (bx0 - sx) / rdx; tx1 = (bx1 - sx) / rdx;
      if(tx0 < tx1) { t_xmin = tx0; t_xmax = tx1; } else { t_xmin = tx1; t_xmax = tx0; }
   }
   else
   {
      if(sx < bx0 - 0.5 || sx > bx1 + 0.5) return false;
      t_xmin = -1e30; t_xmax = 1e30;
   }
   if(rdy != 0.0)
   {
      ty0 = (by0 - sy) / rdy; ty1 = (by1 - sy) / rdy;
      if(ty0 < ty1) { t_ymin = ty0; t_ymax = ty1; } else { t_ymin = ty1; t_ymax = ty0; }
   }
   else
   {
      if(sy < by0 - 0.5 || sy > by1 + 0.5) return false;
      t_ymin = -1e30; t_ymax = 1e30;
   }
   t_enter = (t_xmin > t_ymin) ? t_xmin : t_ymin;
   t_exit  = (t_xmax < t_ymax) ? t_xmax : t_ymax;
   if(t_exit <= t_min + 1e-5 || t_exit <= t_enter + 1e-5)
      return false;
   strictly_in = (sx > bx0 + 2.0 && sx < bx1 - 2.0 && sy > by0 + 2.0 && sy < by1 - 2.0);
   if(t_min <= 0.0 && strictly_in && t_enter <= 5e-5)
   {
      *out_inside = true;
      *outx = ent_x; *outy = ent_y;
      *out_ex = (long)(sx + t_exit * rdx);
      *out_ey = (long)(sy + t_exit * rdy);
      *out_enter_t = t_enter;
      *out_exit_t = t_exit;
      return true;
   }
   if(t_enter < t_min - 5e-5 && (t_min > 0.0 || t_enter < -0.02))
      return false;
   is_v = (t_xmin >= t_ymin);
   t_eff = (t_enter < t_min && t_min <= 0.0) ? 0.0 : t_enter;
   *outx = is_v ? (long)((rdx > 0.0) ? bx0 : bx1) : (long)(sx + t_eff * rdx);
   *outy = is_v ? (long)(sy + t_eff * rdy) : (long)((rdy > 0.0) ? by0 : by1);
   *out_ex = (long)(sx + t_exit * rdx);
   *out_ey = (long)(sy + t_exit * rdy);
   *out_enter_t = t_eff;
   *out_exit_t = t_exit;
   *out_vert = is_v;
   *out_wpic = is_v ? base_vpic : base_hpic;
   *out_opic = is_v ? base_hpic : base_vpic;
   *out_texcol = is_v ? (int)((*outy >> 10) & 63) : (int)((*outx >> 10) & 63);
   if(is_v ? (rdx < 0.0) : (rdy > 0.0))
      *out_texcol = 63 - *out_texcol;
   return true;
}

static boolean CenteredBoxRayTest(int tx, int ty, double cx_off, double cy_off, double half,
                                  long ent_x, long ent_y,
                                  double rdx, double rdy, double t_min,
                                  int base_vpic, int base_hpic,
                                  long *outx, long *outy, long *out_ex, long *out_ey,
                                  double *out_enter_t, double *out_exit_t,
                                  int *out_texcol, boolean *out_vert,
                                  int *out_wpic, int *out_opic, boolean *out_inside)
{
   return BoxRayTestWH(tx, ty, cx_off, cy_off, half, half, ent_x, ent_y, rdx, rdy, t_min,
                       base_vpic, base_hpic, outx, outy, out_ex, out_ey,
                       out_enter_t, out_exit_t, out_texcol, out_vert, out_wpic, out_opic, out_inside);
}

static boolean NeighborPostCoversSeam(int tx, int ty, int b_idx, boolean is_v,
                                      double rdx, double rdy, short req_floor, short req_bot)
{
   static const int opp_x[9] = {  2, -1,  0,  4,  3,  7, -1,  5, -1 };
   static const int opp_y[9] = {  5,  6,  7, -1, -1,  0,  1,  2, -1 };
   int anx = tx, any = ty, nb = -1;
   short nbot, ntop;
   if(b_idx < 0 || b_idx >= 9)
      return false;
   if(is_v)
   {
      if(rdx > 0.0 && (b_idx == 0 || b_idx == 3 || b_idx == 5)) { anx = tx - 1; nb = opp_x[b_idx]; }
      else if(rdx < 0.0 && (b_idx == 2 || b_idx == 4 || b_idx == 7)) { anx = tx + 1; nb = opp_x[b_idx]; }
   }
   else
   {
      if(rdy > 0.0 && (b_idx == 0 || b_idx == 1 || b_idx == 2)) { any = ty - 1; nb = opp_y[b_idx]; }
      else if(rdy < 0.0 && (b_idx == 5 || b_idx == 6 || b_idx == 7)) { any = ty + 1; nb = opp_y[b_idx]; }
   }
   if(nb < 0 || anx < 0 || anx >= mapwidth || any < 0 || any >= mapheight)
      return false;
   if(tilemap[anx][any] != 0 || tileheight[anx][any].special != CELL_BRIDGE)
      return false;
   if(!(bridge_posts[anx][any] & (word)(1 << nb)))
      return false;
   GetOpenSpecialZSpan(anx, any, tileheight[anx][any].floorz, tileheight[anx][any].ceilz, &nbot, &ntop, NULL);
   (void)ntop;
   return (tileheight[anx][any].floorz <= req_floor && nbot >= req_bot);
}

static boolean CylinderRayTest(int tx, int ty, double rad, long ent_x, long ent_y,
                               double rdx, double rdy, double t_min,
                               int base_vpic, int base_hpic,
                               long *outx, long *outy, long *out_ex, long *out_ey, double *out_exit_t,
                               int *out_texcol, boolean *out_vert,
                               int *out_wpic, int *out_opic, boolean *out_inside)
{
   double x0 = (double)((long)tx << TILESHIFT);
   double y0 = (double)((long)ty << TILESHIFT);
   double sx = (double)ent_x, sy = (double)ent_y;
   double ccx = x0 + 32768.0, ccy = y0 + 32768.0;
   double px = sx - ccx, py = sy - ccy;
   double a = rdx * rdx + rdy * rdy;
   double b = px * rdx + py * rdy;
   double cc = px * px + py * py - rad * rad;
   double disc = b * b - a * cc;
   *out_inside = false;
   if(t_min < 0.0 && cc < -1.0 && a > 0.0 && disc >= 0.0)
   {
      double tc2 = (-b + sqrt(disc)) / a;
      if(tc2 > 1e-4)
      {
         *out_inside = true;
         *outx = ent_x; *outy = ent_y;
         *out_ex = (long)(sx + tc2 * rdx);
         *out_ey = (long)(sy + tc2 * rdy);
         *out_exit_t = tc2;
         return true;
      }
   }
   if(cc > 0.0 && a > 0.0 && disc >= 0.0)
   {
      double t = (-b - sqrt(disc)) / a;
      double tc2 = (-b + sqrt(disc)) / a;
      if(t >= t_min)
      {
         double ix = sx + t * rdx, iy = sy + t * rdy;
         int p_wp = base_vpic, p_op = base_hpic, p_tc = 0;
         *outx = (long)ix; *outy = (long)iy;
         ApplyPillarTex(tx, ty, *outx, *outy, &p_wp, &p_op, &p_tc);
         if(p_wp <= 0) p_wp = base_vpic;
         if(p_op <= 0) p_op = base_hpic;
         *out_wpic = p_wp; *out_opic = p_op;
         *out_texcol = (p_tc >> 6) & 63;
         *out_vert = (fabs(ix - ccx) >= fabs(iy - ccy));
         if(tc2 < t) tc2 = t;
         *out_ex = (long)(sx + tc2 * rdx);
         *out_ey = (long)(sy + tc2 * rdy);
         *out_exit_t = tc2;
         return true;
      }
   }
   return false;
}

typedef struct
{
   double ta, tb;
   int    c;
   boolean is_arc;
   boolean b_vert;
} r_interval_t;

static void SortIntervals(r_interval_t *iv, int cnt)
{
   int i, j;
   for(i = 1; i < cnt; i++)
   {
      r_interval_t tmp = iv[i];
      j = i - 1;
      while(j >= 0 && iv[j].ta > tmp.ta)
      {
         iv[j + 1] = iv[j];
         j--;
      }
      iv[j + 1] = tmp;
   }
}

static boolean Concave32RayTest(int tx, int ty, byte mask, long ent_x, long ent_y,
                                double rdx, double rdy, double t_min,
                                int custom_aw, int base_vpic, int base_hpic,
                                long *outx, long *outy, long *out_ex, long *out_ey,
                                double *out_exit_t, int *out_texcol, boolean *out_vert,
                                int *out_blend, int *out_wpic, int *out_opic, boolean *out_inside)
{
   r_interval_t iv[8];
   int cnt = 0, c, k, best_c;
   double x0 = (double)((long)tx << TILESHIFT), y0 = (double)((long)ty << TILESHIFT);
   double sx = (double)ent_x, sy = (double)ent_y;
   double ray_t = (t_min > 0.0) ? t_min : 0.0;
   double a = rdx * rdx + rdy * rdy;
   double ent_t, best_exit, ix, iy, ccx, ccy;
   boolean best_arc, best_vert, inside_hit = false;
   int vp = -1, hp = -1, hx, vy;

   *out_inside = false;
   if(a <= 0.0)
      return false;

   for(c = 0; c < 4; c++)
   {
      double qx0, qx1, qy0, qy1, tx0, tx1, t_xmin, t_xmax, ty0, ty1, t_ymin, t_ymax;
      double t_b0, t_b1, px, py, b, cc, disc;
      boolean b_vert;
      if(!(mask & (1 << c)))
         continue;
      qx0 = (c == 0 || c == 2) ? x0 : (x0 + 32768.0);
      qx1 = qx0 + 32768.0;
      qy0 = (c == 0 || c == 1) ? y0 : (y0 + 32768.0);
      qy1 = qy0 + 32768.0;
      if(rdx != 0.0)
      {
         tx0 = (qx0 - sx) / rdx; tx1 = (qx1 - sx) / rdx;
         if(tx0 < tx1) { t_xmin = tx0; t_xmax = tx1; } else { t_xmin = tx1; t_xmax = tx0; }
      }
      else
      {
         if(sx < qx0 - 0.5 || sx > qx1 + 0.5) continue;
         t_xmin = -1e30; t_xmax = 1e30;
      }
      if(rdy != 0.0)
      {
         ty0 = (qy0 - sy) / rdy; ty1 = (qy1 - sy) / rdy;
         if(ty0 < ty1) { t_ymin = ty0; t_ymax = ty1; } else { t_ymin = ty1; t_ymax = ty0; }
      }
      else
      {
         if(sy < qy0 - 0.5 || sy > qy1 + 0.5) continue;
         t_ymin = -1e30; t_ymax = 1e30;
      }
      t_b0 = (t_xmin > t_ymin) ? t_xmin : t_ymin;
      t_b1 = (t_xmax < t_ymax) ? t_xmax : t_ymax;
      if(t_b1 <= ray_t + 1e-4 || t_b1 <= t_b0 + 1e-5)
         continue;
      b_vert = (t_xmin >= t_ymin);

      ccx = (c == 0 || c == 2) ? x0 : (x0 + 65536.0);
      ccy = (c == 0 || c == 1) ? y0 : (y0 + 65536.0);
      px = sx - ccx; py = sy - ccy;
      b = px * rdx + py * rdy;
      cc = px * px + py * py - 32768.0 * 32768.0;
      disc = b * b - a * cc;
      if(disc <= 0.0)
      {
         if(cnt < 8)
         {
            iv[cnt].ta = t_b0; iv[cnt].tb = t_b1;
            iv[cnt].c = c; iv[cnt].is_arc = false; iv[cnt].b_vert = b_vert;
            cnt++;
         }
      }
      else
      {
         double sq = sqrt(disc);
         double t_c0 = (-b - sq) / a;
         double t_c1 = (-b + sq) / a;
         double tb1 = (t_b1 < t_c0) ? t_b1 : t_c0;
         double ta2 = (t_b0 > t_c1) ? t_b0 : t_c1;
         if(tb1 > t_b0 + 1e-5 && tb1 > ray_t + 1e-4 && cnt < 8)
         {
            iv[cnt].ta = t_b0; iv[cnt].tb = tb1;
            iv[cnt].c = c; iv[cnt].is_arc = false; iv[cnt].b_vert = b_vert;
            cnt++;
         }
         if(t_b1 > ta2 + 1e-5 && t_b1 > ray_t + 1e-4 && cnt < 8)
         {
            iv[cnt].ta = ta2; iv[cnt].tb = t_b1;
            iv[cnt].c = c; iv[cnt].is_arc = (t_c1 > t_b0 + 1e-5); iv[cnt].b_vert = b_vert;
            cnt++;
         }
      }
   }
   if(cnt == 0)
      return false;

   SortIntervals(iv, cnt);
   ent_t = iv[0].ta;
   best_exit = iv[0].tb;
   best_c = iv[0].c;
   best_arc = iv[0].is_arc;
   best_vert = iv[0].b_vert;
   for(k = 1; k < cnt; k++)
   {
      if(iv[k].ta <= best_exit + 1e-3 && iv[k].tb > best_exit)
         best_exit = iv[k].tb;
   }

   if(ent_t <= ray_t + 1e-3)
   {
      if(ent_t < ray_t - 1e-3)
         inside_hit = true;
      else if(!best_arc)
      {
         double seam_px = sx + ent_t * rdx, seam_py = sy + ent_t * rdy;
         int anx = tx, any = ty;
         short req_bot, req_top;
         if(best_vert)
         {
            if(rdx > 0.0 && seam_px <= x0 + 1.5) anx = tx - 1;
            else if(rdx < 0.0 && seam_px >= x0 + 65534.5) anx = tx + 1;
         }
         else
         {
            if(rdy > 0.0 && seam_py <= y0 + 1.5) any = ty - 1;
            else if(rdy < 0.0 && seam_py >= y0 + 65534.5) any = ty + 1;
         }
         if(anx != tx || any != ty)
         {
            GetOpenSpecialZSpan(tx, ty, cur_floorz, cur_ceilz, &req_bot, &req_top, NULL);
            if(NeighborCoversUpwindSeam(anx, any, seam_px, seam_py, best_vert, rdx, rdy, req_bot, req_top))
               inside_hit = true;
         }
      }
      if(inside_hit)
      {
         *out_inside = true;
         *outx = (long)(sx + ray_t * rdx);
         *outy = (long)(sy + ray_t * rdy);
         *out_ex = (long)(sx + best_exit * rdx);
         *out_ey = (long)(sy + best_exit * rdy);
         *out_exit_t = best_exit;
         return true;
      }
      if(ent_t < 0.0) ent_t = 0.0;
   }

   ix = sx + ent_t * rdx;
   iy = sy + ent_t * rdy;
   *outx = (long)ix;
   *outy = (long)iy;
   *out_ex = (long)(sx + best_exit * rdx);
   *out_ey = (long)(sy + best_exit * rdy);
   *out_exit_t = best_exit;

   hx = tx + ((best_c == 0 || best_c == 2) ? -1 : 1);
   vy = ty + ((best_c == 0 || best_c == 1) ? -1 : 1);
   if(custom_aw == 0 && hx >= 0 && hx < mapwidth && tilemap[hx][ty] != 0 && !(tilemap[hx][ty] & 0x80) && tilemap[hx][ty] != 64)
   {
      int pw = PlainWallTile(GetCellWallIdx(hx, ty, 1));
      vp = vertwall[pw]; hp = horizwall[pw];
   }
   if(custom_aw == 0 && vp < 0 && vy >= 0 && vy < mapheight && tilemap[tx][vy] != 0 && !(tilemap[tx][vy] & 0x80) && tilemap[tx][vy] != 64)
   {
      int pw = PlainWallTile(GetCellWallIdx(tx, vy, 1));
      vp = vertwall[pw]; hp = horizwall[pw];
   }
   if(vp < 0) vp = base_vpic;
   if(hp < 0) hp = base_hpic;

   if(best_arc)
   {
      double adx, ady, ang;
      int tc, bl;
      ccx = (best_c == 0 || best_c == 2) ? x0 : (x0 + 65536.0);
      ccy = (best_c == 0 || best_c == 1) ? y0 : (y0 + 65536.0);
      adx = fabs(ix - ccx);
      ady = fabs(iy - ccy);
      ang = atan2(ady, adx);
      tc = (int)(ang * (64.0 / 1.5707963267948966));
      if(tc < 0) tc = 0; else if(tc > 63) tc = 63;
      bl = 4 - (int)((4.0 * fabs(ang - 0.7853981633974483)) / 0.7853981633974483);
      if(bl < 0) bl = 0; else if(bl > 4) bl = 4;
      *out_texcol = tc;
      *out_blend = bl;
      if(adx >= ady) { *out_vert = true; *out_wpic = vp; *out_opic = hp; }
      else           { *out_vert = false; *out_wpic = hp; *out_opic = vp; }
   }
   else
   {
      *out_blend = 0;
      *out_vert = best_vert;
      if(best_vert)
      {
         int tcu = ((int)((iy - y0) / 1024.0)) & 63;
         *out_wpic = vp; *out_opic = hp;
         *out_texcol = (rdx < 0.0) ? (63 - tcu) : tcu;
      }
      else
      {
         int tcu = ((int)((ix - x0) / 1024.0)) & 63;
         *out_wpic = hp; *out_opic = vp;
         *out_texcol = (rdy < 0.0) ? (63 - tcu) : tcu;
      }
   }
   return true;
}

static boolean QuarterShapeRayTest(int tx, int ty, long ent_x, long ent_y, double rdx, double rdy,
                                 double t_min,
                                 long *outx, long *outy, long *out_ex, long *out_ey, double *out_exit_t,
                                 int *out_texcol, boolean *out_vert,
                                 int *out_blend, int *out_wpic, int *out_opic, boolean *out_inside)
{
   byte sp, mask;
   double x0, y0, sx, sy, best_t;
   boolean hit;
   int c, best_c, base_vpic, base_hpic, custom_aw;

   *out_inside = false;
   if(tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return false;
   if(tilemap[tx][ty] != 0)
      return false;
   sp = tileheight[tx][ty].special;
   mask = tilefillet[tx][ty];
   if(sp != CELL_OPEN_PILLAR && sp != CELL_PANEL && sp != CELL_BRIDGE && sp != CELL_TRAPDOOR && !mask)
      return false;
   if(sp != CELL_QUARTERCOL && sp != CELL_CONCAVE32 && sp != CELL_QUARTERBOX &&
      sp != CELL_OPEN_PILLAR && sp != CELL_SMALLBOX && sp != CELL_PANEL && sp != CELL_BRIDGE && sp != CELL_TRAPDOOR)
      return false;
   if(sp == CELL_QUARTERCOL && !opt_edge_control)
   {
      word p1 = MAPSPOT(tx, ty, 1);
      if(!((p1 & 0x8000) && (p1 & 0x01FF) >= 351 && (p1 & 0x01FF) <= 365))
         return false;
   }

   x0 = (double)((long)tx << TILESHIFT);
   y0 = (double)((long)ty << TILESHIFT);
   sx = (double)ent_x;
   sy = (double)ent_y;
   best_t = 1e30;
   hit = false;
   best_c = 0;
   custom_aw = (sp != CELL_PANEL) ? tileheight[tx][ty].archtex : 0;
   if(custom_aw > 0)
   {
      int pw = PlainWallTile(custom_aw);
      base_vpic = vertwall[pw];
      base_hpic = horizwall[pw];
   }
   else
   {
      base_vpic = PickArchTextureVert(tx, ty);
      base_hpic = PickArchTextureHoriz(tx, ty);
   }

   if(sp == CELL_BRIDGE || sp == CELL_TRAPDOOR || sp == CELL_QUARTERBOX || sp == CELL_SMALLBOX)
   {
      double bx0[4], bx1[4], by0[4], by1[4];
      int vp[4], hp[4], cnt, i, j;
      short req_bot, req_top;
      double ray_t = (t_min > 0.0) ? t_min : 0.0;
      double best_exit = 0.0;

      GetOpenSpecialZSpan(tx, ty, cur_floorz, cur_ceilz, &req_bot, &req_top, NULL);
      cnt = GetTileAABBSubBoxes(tx, ty, base_vpic, base_hpic, custom_aw, bx0, bx1, by0, by1, vp, hp);
      for(i = 0; i < cnt; i++)
      {
         double tx0, tx1, t_xmin, t_xmax, ty0, ty1, t_ymin, t_ymax, t_enter, t_exit;
         boolean is_vert_e;
         if(rdx != 0.0)
         {
            tx0 = (bx0[i] - sx) / rdx; tx1 = (bx1[i] - sx) / rdx;
            if(tx0 < tx1) { t_xmin = tx0; t_xmax = tx1; } else { t_xmin = tx1; t_xmax = tx0; }
         }
         else
         {
            if(sx < bx0[i] - 0.5 || sx > bx1[i] + 0.5) continue;
            t_xmin = -1e30; t_xmax = 1e30;
         }
         if(rdy != 0.0)
         {
            ty0 = (by0[i] - sy) / rdy; ty1 = (by1[i] - sy) / rdy;
            if(ty0 < ty1) { t_ymin = ty0; t_ymax = ty1; } else { t_ymin = ty1; t_ymax = ty0; }
         }
         else
         {
            if(sy < by0[i] - 0.5 || sy > by1[i] + 0.5) continue;
            t_ymin = -1e30; t_ymax = 1e30;
         }
         t_enter = (t_xmin > t_ymin) ? t_xmin : t_ymin;
         t_exit  = (t_xmax < t_ymax) ? t_xmax : t_ymax;
         if(t_exit <= ray_t + 1e-4 || t_exit <= t_enter + 1e-5)
            continue;
         is_vert_e = (t_xmin >= t_ymin);

         if(t_enter <= ray_t + 1e-3)
         {
            double px = sx + ray_t * rdx, py = sy + ray_t * rdy;
            double t_seam = (t_enter > 0.0) ? t_enter : 0.0;
            double seam_px = is_vert_e ? ((rdx > 0.0) ? bx0[i] : bx1[i]) : (sx + t_seam * rdx);
            double seam_py = !is_vert_e ? ((rdy > 0.0) ? by0[i] : by1[i]) : (sy + t_seam * rdy);
            boolean seam_cov = (t_enter < ray_t - 1e-3);
            if(!seam_cov)
            {
               for(j = 0; j < cnt; j++)
               {
                  if(j == i) continue;
                  if(BoxCoversUpwindSeam(seam_px, seam_py, is_vert_e, rdx, rdy, bx0[j], bx1[j], by0[j], by1[j]))
                  {
                     seam_cov = true;
                     break;
                  }
               }
            }
            if(!seam_cov)
            {
               int anx = tx, any = ty;
               if(is_vert_e)
               {
                  if(rdx > 0.0 && seam_px <= x0 + 1.5) anx = tx - 1;
                  else if(rdx < 0.0 && seam_px >= x0 + 65534.5) anx = tx + 1;
               }
               else
               {
                  if(rdy > 0.0 && seam_py <= y0 + 1.5) any = ty - 1;
                  else if(rdy < 0.0 && seam_py >= y0 + 65534.5) any = ty + 1;
               }
               if(anx != tx || any != ty)
                  seam_cov = NeighborCoversUpwindSeam(anx, any, seam_px, seam_py, is_vert_e, rdx, rdy, req_bot, req_top);
            }
            if(seam_cov)
            {
               *out_inside = true;
               *outx = (long)px;
               *outy = (long)py;
               *out_ex = (long)(sx + t_exit * rdx);
               *out_ey = (long)(sy + t_exit * rdy);
               *out_exit_t = t_exit;
               return true;
            }
         }

         if(t_enter < best_t)
         {
            double hx = sx + t_enter * rdx, hy = sy + t_enter * rdy;
            long udx = 0, udy = 0;
            if(sp == CELL_TRAPDOOR)
               GetTrapdoorTileUVOffset(tx, ty, (long)hx, (long)hy, &udx, &udy);
            best_t = t_enter;
            best_exit = t_exit;
            hit = true;
            *outx = (long)hx;
            *outy = (long)hy;
            *out_vert = is_vert_e;
            *out_blend = 0;
            if(is_vert_e)
            {
               int tcu = ((int)((hy + (double)udy - y0) / 1024.0)) & 63;
               *out_wpic = vp[i];
               *out_opic = hp[i];
               *out_texcol = (rdx < 0.0) ? (63 - tcu) : tcu;
            }
            else
            {
               int tcu = ((int)((hx + (double)udx - x0) / 1024.0)) & 63;
               *out_wpic = hp[i];
               *out_opic = vp[i];
               *out_texcol = (rdy < 0.0) ? (63 - tcu) : tcu;
            }
         }
      }
      if(!hit)
         return false;
      *out_ex = (long)(sx + best_exit * rdx);
      *out_ey = (long)(sy + best_exit * rdy);
      *out_exit_t = best_exit;
      return true;
   }

   if(sp == CELL_OPEN_PILLAR)
   {
      double rad = (mask == 1) ? 16384.0 : ((mask == 2) ? 8192.0 : 32768.0);
      *out_blend = 0;
      return CylinderRayTest(tx, ty, rad, ent_x, ent_y, rdx, rdy, t_min,
                             base_vpic, base_hpic,
                             outx, outy, out_ex, out_ey, out_exit_t,
                             out_texcol, out_vert, out_wpic, out_opic, out_inside);
   }

   if(sp == CELL_PANEL)
   {
      static const double pcx[6] = { 32768.0, 63488.0, 32768.0,  2048.0, 32768.0, 32768.0 };
      static const double pcy[6] = {  2048.0, 32768.0, 63488.0, 32768.0, 32768.0, 32768.0 };
      static const double phx[6] = { 32784.0,  2048.0, 32784.0,  2048.0, 32784.0,  2048.0 };
      static const double phy[6] = {  2048.0, 32784.0,  2048.0, 32784.0,  2048.0, 32784.0 };
      int aw = tileheight[tx][ty].archtex ? PlainWallTile(tileheight[tx][ty].archtex) : 1;
      int vp = vertwall[aw], hp = horizwall[aw];
      int m = (mask < 6) ? mask : 0;
      double ent_t = 0.0;
      boolean hit_p;
      *out_blend = 0;
      hit_p = BoxRayTestWH(tx, ty, pcx[m], pcy[m], phx[m], phy[m], ent_x, ent_y, rdx, rdy, t_min,
                           vp, hp, outx, outy, out_ex, out_ey, &ent_t, out_exit_t,
                           out_texcol, out_vert, out_wpic, out_opic, out_inside);
      if(hit_p && *out_inside && (labs(ent_x - viewx) > 2L || labs(ent_y - viewy) > 2L))
      {
         boolean end_v = (m == 0 || m == 2 || m == 4);
         *out_inside = false;
         *out_vert = end_v;
         *out_wpic = end_v ? vp : hp;
         *out_opic = end_v ? hp : vp;
         *out_texcol = end_v ? (int)((*outy >> 10) & 63) : (int)((*outx >> 10) & 63);
         if(end_v ? (rdx < 0.0) : (rdy > 0.0))
            *out_texcol = 63 - *out_texcol;
      }
      return hit_p;
   }

   if(sp == CELL_CONCAVE32)
   {
      return Concave32RayTest(tx, ty, mask, ent_x, ent_y, rdx, rdy, t_min,
                              custom_aw, base_vpic, base_hpic,
                              outx, outy, out_ex, out_ey, out_exit_t,
                              out_texcol, out_vert, out_blend, out_wpic, out_opic, out_inside);
   }

   if(sp == CELL_QUARTERCOL)
   {
      for(c = 0; c < 4; c++)
      {
         byte bit = (byte)(1 << c);
         double qx0, qx1, qy0, qy1, ccx, ccy;
         int hx, vy, vpic = -1, hpic = -1;
         boolean wall_x_adj, wall_y_adj;
         double px, py, a, b, cc, disc, t, ix, iy, R;
         if(!(mask & bit))
            continue;
         qx0 = (c == 0 || c == 2) ? x0 : (x0 + 32768.0);
         qx1 = qx0 + 32768.0;
         qy0 = (c == 0 || c == 1) ? y0 : (y0 + 32768.0);
         qy1 = qy0 + 32768.0;
         ccx = (c == 0 || c == 2) ? x0 : (x0 + 65536.0);
         ccy = (c == 0 || c == 1) ? y0 : (y0 + 65536.0);
         hx = tx + ((c == 0 || c == 2) ? -1 : 1);
         vy = ty + ((c == 0 || c == 1) ? -1 : 1);
         wall_x_adj = (hx >= 0 && hx < mapwidth && tilemap[hx][ty] != 0 && !(tilemap[hx][ty] & 0x80) && tilemap[hx][ty] != 64);
         wall_y_adj = (vy >= 0 && vy < mapheight && tilemap[tx][vy] != 0 && !(tilemap[tx][vy] & 0x80) && tilemap[tx][vy] != 64);

         if(t_min < 0.0)
         {
            boolean in_x = wall_x_adj ? (sx >= qx0 - 0.5 && sx <= qx1 + 0.5)
                                      : ((c == 0 || c == 2) ? (sx > ccx + 0.5 && sx <= qx1 + 0.5)
                                                            : (sx >= qx0 - 0.5 && sx < ccx - 0.5));
            boolean in_y = wall_y_adj ? (sy >= qy0 - 0.5 && sy <= qy1 + 0.5)
                                      : ((c == 0 || c == 1) ? (sy > ccy + 0.5 && sy <= qy1 + 0.5)
                                                            : (sy >= qy0 - 0.5 && sy < ccy - 0.5));
            double px_i = sx - ccx, py_i = sy - ccy;
            double cc_i = px_i * px_i + py_i * py_i - 32768.0 * 32768.0;
            if(in_x && in_y && cc_i < -1.0)
            {
               double a_i = rdx * rdx + rdy * rdy;
               double b_i = px_i * rdx + py_i * rdy;
               double disc_i = b_i * b_i - a_i * cc_i;
               double cand = 1e30;
               if((c == 0 || c == 2) ? (rdx < 0.0) : (rdx > 0.0))
               {
                  double ex_t = (ccx - sx) / rdx;
                  if(ex_t > 1e-4 && ex_t < cand) cand = ex_t;
               }
               if((c == 0 || c == 1) ? (rdy < 0.0) : (rdy > 0.0))
               {
                  double ey_t = (ccy - sy) / rdy;
                  if(ey_t > 1e-4 && ey_t < cand) cand = ey_t;
               }
               if(a_i > 0.0 && disc_i >= 0.0)
               {
                  double tc2 = (-b_i + sqrt(disc_i)) / a_i;
                  if(tc2 > 1e-4 && tc2 < cand) cand = tc2;
               }
               if(cand > 1e-4 && cand < 1e29)
               {
                  *out_inside = true;
                  *outx = ent_x; *outy = ent_y;
                  *out_ex = (long)(sx + cand * rdx);
                  *out_ey = (long)(sy + cand * rdy);
                  *out_exit_t = cand;
                  return true;
               }
            }
         }

         if(custom_aw == 0 && wall_x_adj)
         {
            int pw = PlainWallTile(tilemap[hx][ty] & 63);
            vpic = vertwall[pw]; hpic = horizwall[pw];
         }
         if(custom_aw == 0 && vpic < 0 && wall_y_adj)
         {
            int pw = PlainWallTile(tilemap[tx][vy] & 63);
            vpic = vertwall[pw]; hpic = horizwall[pw];
         }
         if(vpic < 0) vpic = base_vpic;
         if(hpic < 0) hpic = base_hpic;

         R = 32768.0;
         px = sx - ccx; py = sy - ccy;
         a = rdx * rdx + rdy * rdy;
         b = px * rdx + py * rdy;
         cc = px * px + py * py - R * R;
         if(cc > 0.0 && a > 0.0)
         {
            disc = b * b - a * cc;
            if(disc >= 0.0)
            {
               t = (-b - sqrt(disc)) / a;
               if(t >= t_min && t < best_t)
               {
                  ix = sx + t * rdx; iy = sy + t * rdy;
                  if(ix >= qx0 - 1.0 && ix <= qx1 + 1.0 && iy >= qy0 - 1.0 && iy <= qy1 + 1.0)
                  {
                     double adx = fabs(ix - ccx);
                     double ady = fabs(iy - ccy);
                     double ang = atan2(ady, adx);
                     int tc = (int)(ang * (64.0 / 1.5707963267948966));
                     int bl;
                     if(tc < 0) tc = 0; else if(tc > 63) tc = 63;
                     bl = (int)((4.0 * fabs(ang - 0.7853981633974483)) / 0.7853981633974483);
                     bl = 4 - bl;
                     if(bl < 0) bl = 0; else if(bl > 4) bl = 4;
                     best_t = t; hit = true; best_c = c;
                     *outx = (long)ix; *outy = (long)iy;
                     *out_texcol = tc;
                     if(adx >= ady) { *out_vert = true; *out_wpic = vpic; *out_opic = hpic; }
                     else           { *out_vert = false; *out_wpic = hpic; *out_opic = vpic; }
                     *out_blend = bl;
                  }
               }
            }
         }
         if(!wall_x_adj && ((c == 0 || c == 2) ? (rdx > 0.0) : (rdx < 0.0)))
         {
            double fx = ccx;
            t = (fx - sx) / rdx;
            if(t >= t_min && t < best_t)
            {
               iy = sy + t * rdy;
               if(iy >= qy0 - 0.5 && iy <= qy1 + 0.5)
               {
                  int tcu = ((int)((iy - y0) / 1024.0)) & 63;
                  best_t = t; hit = true; best_c = c;
                  *outx = (long)fx; *outy = (long)iy;
                  *out_vert = true; *out_blend = 0;
                  *out_wpic = vpic; *out_opic = hpic;
                  *out_texcol = (rdx < 0.0) ? (63 - tcu) : tcu;
               }
            }
         }
         if(!wall_y_adj && ((c == 0 || c == 1) ? (rdy > 0.0) : (rdy < 0.0)))
         {
            double fy = ccy;
            t = (fy - sy) / rdy;
            if(t >= t_min && t < best_t)
            {
               ix = sx + t * rdx;
               if(ix >= qx0 - 0.5 && ix <= qx1 + 0.5)
               {
                  int tcu = ((int)((ix - x0) / 1024.0)) & 63;
                  best_t = t; hit = true; best_c = c;
                  *outx = (long)ix; *outy = (long)fy;
                  *out_vert = false; *out_blend = 0;
                  *out_wpic = hpic; *out_opic = vpic;
                  *out_texcol = (rdy < 0.0) ? (63 - tcu) : tcu;
               }
            }
         }
      }
   }

   if(!hit)
      return false;

   {
      double exit_t = best_t;
      {
         double ccx = (best_c == 0 || best_c == 2) ? x0 : (x0 + 65536.0);
         double ccy = (best_c == 0 || best_c == 1) ? y0 : (y0 + 65536.0);
         double px = sx - ccx, py = sy - ccy;
         double a = rdx * rdx + rdy * rdy, b = px * rdx + py * rdy, cc = px * px + py * py - 32768.0 * 32768.0;
         double disc = b * b - a * cc;
         double cand = 1e30;
         if((best_c == 0 || best_c == 2) ? (rdx < 0.0) : (rdx > 0.0))
         {
            double ex_t = (ccx - sx) / rdx;
            if(ex_t > best_t + 1e-4 && ex_t < cand) cand = ex_t;
         }
         if((best_c == 0 || best_c == 1) ? (rdy < 0.0) : (rdy > 0.0))
         {
            double ey_t = (ccy - sy) / rdy;
            if(ey_t > best_t + 1e-4 && ey_t < cand) cand = ey_t;
         }
         if(a > 0.0 && disc >= 0.0)
         {
            double tc2 = (-b + sqrt(disc)) / a;
            if(tc2 > best_t + 1e-4 && tc2 < cand) cand = tc2;
         }
         exit_t = (cand < 1e29) ? cand : best_t;
      }
      *out_ex = (long)(sx + exit_t * rdx);
      *out_ey = (long)(sy + exit_t * rdy);
      *out_exit_t = exit_t;
   }
   return true;
}

static boolean am_ray_blocked_col = false;
static inline void AM_MarkExploredBits(int tx, int ty, byte bits)
{
   if(!am_ray_blocked_col && (unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight)
      explored[tx][ty] |= bits;
}
static inline void AM_MarkExploredRayCell(int tx, int ty)
{
   AM_MarkExploredBits(tx, ty, EXP_FLOOR);
}

#define MAX_P2_VAULT_RUNS 1024

typedef struct {
   byte dir;          /* 0=W(+X), 1=E(-X), 2=N(+Y), 3=S(-Y) */
   byte area;
   byte tx0, ty0;
   byte len;
   byte dark;
   byte is_slate;
   byte miter_flags;  /* bit 0 = miter_start, bit 1 = miter_end */
   short ceilz;
   short wpic;
} p2_vault_run_t;

static p2_vault_run_t p2_vault_runs[MAX_P2_VAULT_RUNS];
static int p2_vault_run_cnt = 0;
static int p2_vault_cache_map = -1;
static int p2_vault_cache_opt = -1;
static boolean p2_vault_cache_hc = false;
static boolean p2_vault_cache_arc = false;
static boolean p2_vault_cache_edge = false;
static boolean p2_vault_cache_rlight = false;
static boolean p2_vault_cache_plights = false;
static int p2_vault_cache_fmode = -1;

static void EnsurePass2VaultCatalog(void)
{
   int tx, ty, dir;
   int cur_map = gamestate.episode * 10 + mapon;
   EnsureVaultTileCache();
   if(p2_vault_cache_valid &&
      p2_vault_cache_map == cur_map &&
      p2_vault_cache_opt == opt_vault &&
      p2_vault_cache_hc == opt_high_ceil &&
      p2_vault_cache_arc == opt_arc &&
      p2_vault_cache_edge == opt_edge_control &&
      p2_vault_cache_rlight == opt_room_light &&
      p2_vault_cache_plights == opt_lights &&
      p2_vault_cache_fmode == opt_floor_mode)
      return;

   memset(p2_vault_tile, 0, sizeof(p2_vault_tile));
   p2_vault_run_cnt = 0;

   if(opt_vault && opt_arc && opt_high_ceil && opt_floor_mode != 0)
   {
      short min_cz = VaultMinCeilZ();
      for(tx = 0; tx < mapwidth; tx++)
      {
         for(ty = 0; ty < mapheight; ty++)
         {
            const tileheight_t *th = &tileheight[tx][ty];
            byte mask;
            if(tilemap[tx][ty] != 0 || th->special != CELL_NORMAL)
               continue;
            if(th->flags & (TH_ARCH_CUTOUT | TH_SLOPE_CEIL | TH_SKY | TH_NO_VAULT))
               continue;
            if(th->ceilz < min_cz)
               continue;
            if(vault_flags_cache[tx][ty] != 0)
               continue;
            mask = vault_mask_cache[tx][ty];
            if((mask & 0x0F) == 0 || (mask & 0xF0) != 0)
               continue;
            if(opt_lights && tile_light_cnt[tx][ty] > 0)
               continue;
            p2_vault_tile[tx][ty] = 1;
         }
      }

      /* Merge contiguous wall runs for each cardinal direction (0=W,1=E along Y; 2=N,3=S along X) */
      for(dir = 0; dir < 4; dir++)
      {
         byte bit = (byte)(1 << dir);
         byte m_start_bit = (dir < 2) ? 0x04 : 0x01;
         byte m_end_bit   = (dir < 2) ? 0x08 : 0x02;
         if(dir < 2)
         {
            for(tx = 0; tx < mapwidth; tx++)
            {
               ty = 0;
               while(ty < mapheight)
               {
                  byte mask0, dark0, slate0, area0;
                  short cz0, wp0;
                  word atile;
                  int len = 1;
                  byte last_mask;
                  if(!p2_vault_tile[tx][ty] || !(vault_mask_cache[tx][ty] & bit))
                  {
                     ty++;
                     continue;
                  }
                  mask0 = vault_mask_cache[tx][ty];
                  cz0 = tileheight[tx][ty].ceilz;
                  wp0 = vault_wpic_cache[tx][ty][dir];
                  dark0 = vault_dark_cache[tx][ty];
                  slate0 = IsTileSlate(tx, ty) ? 1 : 0;
                  atile = MAPSPOT(tx, ty, 0);
                  area0 = (atile >= AREATILE && atile < AREATILE + NUMAREAS) ? (byte)(atile - AREATILE) : (byte)254;
                  last_mask = mask0;
                  while(ty + len < mapheight && len < 8 && !(last_mask & m_end_bit))
                  {
                     int ny = ty + len;
                     byte nm;
                     word nat;
                     byte na;
                     if(!p2_vault_tile[tx][ny]) break;
                     nm = vault_mask_cache[tx][ny];
                     if(!(nm & bit) || (nm & m_start_bit)) break;
                     if(tileheight[tx][ny].ceilz != cz0 || vault_wpic_cache[tx][ny][dir] != wp0 ||
                        vault_dark_cache[tx][ny] != dark0 || (IsTileSlate(tx, ny) ? 1 : 0) != slate0)
                        break;
                     nat = MAPSPOT(tx, ny, 0);
                     na = (nat >= AREATILE && nat < AREATILE + NUMAREAS) ? (byte)(nat - AREATILE) : (byte)254;
                     if(na != area0) break;
                     last_mask = nm;
                     len++;
                  }
                  if(wp0 >= 0 && p2_vault_run_cnt < MAX_P2_VAULT_RUNS)
                  {
                     p2_vault_run_t *r = &p2_vault_runs[p2_vault_run_cnt++];
                     r->dir = (byte)dir;
                     r->area = area0;
                     r->tx0 = (byte)tx;
                     r->ty0 = (byte)ty;
                     r->len = (byte)len;
                     r->dark = dark0;
                     r->is_slate = slate0;
                     r->miter_flags = (byte)(((mask0 & m_start_bit) ? 1 : 0) | ((last_mask & m_end_bit) ? 2 : 0));
                     r->ceilz = cz0;
                     r->wpic = wp0;
                  }
                  else if(wp0 >= 0)
                  {
                     int k;
                     for(k = 0; k < len; k++) p2_vault_tile[tx][ty + k] = 0;
                  }
                  ty += len;
               }
            }
         }
         else
         {
            for(ty = 0; ty < mapheight; ty++)
            {
               tx = 0;
               while(tx < mapwidth)
               {
                  byte mask0, dark0, slate0, area0;
                  short cz0, wp0;
                  word atile;
                  int len = 1;
                  byte last_mask;
                  if(!p2_vault_tile[tx][ty] || !(vault_mask_cache[tx][ty] & bit))
                  {
                     tx++;
                     continue;
                  }
                  mask0 = vault_mask_cache[tx][ty];
                  cz0 = tileheight[tx][ty].ceilz;
                  wp0 = vault_wpic_cache[tx][ty][dir];
                  dark0 = vault_dark_cache[tx][ty];
                  slate0 = IsTileSlate(tx, ty) ? 1 : 0;
                  atile = MAPSPOT(tx, ty, 0);
                  area0 = (atile >= AREATILE && atile < AREATILE + NUMAREAS) ? (byte)(atile - AREATILE) : (byte)254;
                  last_mask = mask0;
                  while(tx + len < mapwidth && len < 8 && !(last_mask & m_end_bit))
                  {
                     int nx = tx + len;
                     byte nm;
                     word nat;
                     byte na;
                     if(!p2_vault_tile[nx][ty]) break;
                     nm = vault_mask_cache[nx][ty];
                     if(!(nm & bit) || (nm & m_start_bit)) break;
                     if(tileheight[nx][ty].ceilz != cz0 || vault_wpic_cache[nx][ty][dir] != wp0 ||
                        vault_dark_cache[nx][ty] != dark0 || (IsTileSlate(nx, ty) ? 1 : 0) != slate0)
                        break;
                     nat = MAPSPOT(nx, ty, 0);
                     na = (nat >= AREATILE && nat < AREATILE + NUMAREAS) ? (byte)(nat - AREATILE) : (byte)254;
                     if(na != area0) break;
                     last_mask = nm;
                     len++;
                  }
                  if(wp0 >= 0 && p2_vault_run_cnt < MAX_P2_VAULT_RUNS)
                  {
                     p2_vault_run_t *r = &p2_vault_runs[p2_vault_run_cnt++];
                     r->dir = (byte)dir;
                     r->area = area0;
                     r->tx0 = (byte)tx;
                     r->ty0 = (byte)ty;
                     r->len = (byte)len;
                     r->dark = dark0;
                     r->is_slate = slate0;
                     r->miter_flags = (byte)(((mask0 & m_start_bit) ? 1 : 0) | ((last_mask & m_end_bit) ? 2 : 0));
                     r->ceilz = cz0;
                     r->wpic = wp0;
                  }
                  else if(wp0 >= 0)
                  {
                     int k;
                     for(k = 0; k < len; k++) p2_vault_tile[tx + k][ty] = 0;
                  }
                  tx += len;
               }
            }
         }
      }
   }

   p2_vault_cache_valid = true;
   p2_vault_cache_map = cur_map;
   p2_vault_cache_opt = opt_vault;
   p2_vault_cache_hc = opt_high_ceil;
   p2_vault_cache_arc = opt_arc;
   p2_vault_cache_edge = opt_edge_control;
   p2_vault_cache_rlight = opt_room_light;
   p2_vault_cache_plights = opt_lights;
   p2_vault_cache_fmode = opt_floor_mode;
}

typedef struct {
   double cx, cz;
   double z, z_tex, v_tex;
} vq_vert_t;

typedef struct {
   double sx, sy;
   double wh, vw, ztw;
} vq_scr_t;

static unsigned short vq_seen[MAXVIEWWIDTH];
static unsigned short vq_seq = 0;
static double vq_yt[MAXVIEWWIDTH], vq_yb[MAXVIEWWIDTH];
static double vq_wht[MAXVIEWWIDTH], vq_whb[MAXVIEWWIDTH];
static double vq_vwt[MAXVIEWWIDTH], vq_vwb[MAXVIEWWIDTH];
static double vq_zwt[MAXVIEWWIDTH], vq_zwb[MAXVIEWWIDTH];

static void ProjectAndDrawVaultQuad(const vq_vert_t in_v[4], int wpic, boolean vault_dark, short ceilz)
{
   vq_vert_t poly[6];
   vq_scr_t scr[6];
   int nout = 0, i, x, min_x = viewwidth, max_x = -1;
   double z_near = 4096.0;
   double hn256 = (double)heightnumerator * 256.0;
   double d_hv = (double)(viewwidth >> 1);
   double d_cx = d_hv;
   double d_scale = (d_hv > 1.0)
                    ? ((d_hv * (double)(focallength + MINDIST) / 32768.0) * (d_hv - 0.5) / (d_hv - 1.0))
                    : (double)scale;
   double d_hy = (double)horiz_y;
   double d_vz = (double)cur_viewz;
   byte *tex_base;

   for(i = 0; i < 4; i++)
   {
      const vq_vert_t *a = &in_v[i];
      const vq_vert_t *b = &in_v[(i + 1) & 3];
      boolean a_in = (a->cz >= z_near);
      boolean b_in = (b->cz >= z_near);
      if(a_in)
         poly[nout++] = *a;
      if(a_in != b_in)
      {
         double t = (z_near - a->cz) / (b->cz - a->cz);
         vq_vert_t *c = &poly[nout++];
         c->cx = a->cx + t * (b->cx - a->cx);
         c->cz = z_near;
         c->z = a->z + t * (b->z - a->z);
         c->z_tex = a->z_tex + t * (b->z_tex - a->z_tex);
         c->v_tex = a->v_tex + t * (b->v_tex - a->v_tex);
      }
   }
   if(nout < 3)
      return;

   for(i = 0; i < nout; i++)
   {
      double inv_cz = 1.0 / poly[i].cz;
      double wh = hn256 * inv_cz;
      scr[i].sx = d_cx + poly[i].cx * d_scale * inv_cz;
      scr[i].sy = d_hy - ((poly[i].z - d_vz) * wh) * (1.0 / 256.0);
      scr[i].wh = wh;
      scr[i].vw = poly[i].v_tex * wh;
      scr[i].ztw = poly[i].z_tex * wh;
   }

   vq_seq++;
   if(vq_seq == 0)
   {
      memset(vq_seen, 0, sizeof(vq_seen));
      vq_seq = 1;
   }

   for(i = 0; i < nout; i++)
   {
      const vq_scr_t *a = &scr[i];
      const vq_scr_t *b = &scr[(i + 1 < nout) ? (i + 1) : 0];
      double dx, inv_dx;
      int xs, xe;
      if(a->sx > b->sx)
      {
         const vq_scr_t *tmp = a;
         a = b;
         b = tmp;
      }
      dx = b->sx - a->sx;
      if(dx < 1e-4)
         continue;
      xs = FastFloorDouble(a->sx + 0.5);
      xe = FastFloorDouble(b->sx + 0.5) - 1;
      if(xe < 0 || xs >= viewwidth || xs > xe)
         continue;
      if(xs < 0) xs = 0;
      if(xe >= viewwidth) xe = viewwidth - 1;
      if(xs < min_x) min_x = xs;
      if(xe > max_x) max_x = xe;
      inv_dx = 1.0 / dx;
      for(x = xs; x <= xe; x++)
      {
         double t = ((double)x + 0.5 - a->sx) * inv_dx;
         double sy = a->sy + t * (b->sy - a->sy);
         double wh = a->wh + t * (b->wh - a->wh);
         double vw = a->vw + t * (b->vw - a->vw);
         double ztw = a->ztw + t * (b->ztw - a->ztw);
         if(vq_seen[x] != vq_seq)
         {
            vq_seen[x] = vq_seq;
            vq_yt[x] = sy; vq_yb[x] = sy;
            vq_wht[x] = wh; vq_whb[x] = wh;
            vq_vwt[x] = vw; vq_vwb[x] = vw;
            vq_zwt[x] = ztw; vq_zwb[x] = ztw;
         }
         else
         {
            if(sy < vq_yt[x])
            {
               vq_yt[x] = sy; vq_wht[x] = wh; vq_vwt[x] = vw; vq_zwt[x] = ztw;
            }
            if(sy > vq_yb[x])
            {
               vq_yb[x] = sy; vq_whb[x] = wh; vq_vwb[x] = vw; vq_zwb[x] = ztw;
            }
         }
      }
   }

   if(min_x > max_x)
      return;

   if(vault_dark && !wall_shade_built)
      BuildWallShadeLUT();
   tex_base = Pages + (wpic << 12);

   for(x = min_x; x <= max_x; x++)
   {
      int y0_raw, y1_raw, y0, y1, yc_top, yc_bot, pc, k, scnt;
      int seg_a[16], seg_b[16];
      int wh_t, wh_b, wh_mid, wh_max, fog_s;
      double span_d, v_top, v_bot, zt_top, zt_bot;
      byte *slut;

      if(vq_seen[x] != vq_seq)
         continue;
      y0_raw = FastFloorDouble(vq_yt[x] + 0.5);
      y1_raw = FastFloorDouble(vq_yb[x] + 0.5) - 1;
      if(y1_raw < 0 || y0_raw >= viewheight || y0_raw > y1_raw)
         continue;

      wh_t = (int)vq_wht[x];
      wh_b = (int)vq_whb[x];
      wh_max = (wh_t > wh_b) ? wh_t : wh_b;
      wh_mid = (wh_t + wh_b) >> 1;
      if(wh_max + 2 < wallheight[x])
         continue;

      yc_top = 0;
      yc_bot = viewheight - 1;
      if(col_topdoor_wh[x] > wh_mid + 2 && col_topdoor_y[x] > yc_top)
         yc_top = col_topdoor_y[x];
      if(col_botdoor_wh[x] > wh_mid + 2 && col_botdoor_y[x] - 1 < yc_bot)
         yc_bot = col_botdoor_y[x] - 1;
      for(pc = 0; pc < col_clip_cnt[x]; pc++)
      {
         if(col_clip[x][pc].wh > wh_mid + 2)
         {
            if(col_clip[x][pc].ytop > yc_top)
               yc_top = col_clip[x][pc].ytop;
            if(col_clip[x][pc].ybot - 1 < yc_bot)
               yc_bot = col_clip[x][pc].ybot - 1;
         }
      }
      y0 = (y0_raw < yc_top) ? yc_top : y0_raw;
      y1 = (y1_raw > yc_bot) ? yc_bot : y1_raw;
      if(y0 > y1)
         continue;

      seg_a[0] = y0;
      seg_b[0] = y1;
      scnt = 1;
      for(k = 0; k < col_socc_cnt[x] && scnt > 0; k++)
      {
         int oy0, oy1, si;
         if(col_socc[x][k].wh <= wh_mid + 2)
            continue;
         oy0 = (int)col_socc[x][k].ytop;
         oy1 = (int)col_socc[x][k].ybot - 1;
         if(oy1 < y0 || oy0 > y1)
            continue;
         for(si = 0; si < scnt; )
         {
            int a = seg_a[si], b = seg_b[si];
            if(oy1 < a || oy0 > b) { si++; continue; }
            if(oy0 <= a && oy1 >= b)
            {
               seg_a[si] = seg_a[scnt - 1];
               seg_b[si] = seg_b[scnt - 1];
               scnt--;
               continue;
            }
            if(oy0 <= a) { seg_a[si] = oy1 + 1; si++; }
            else if(oy1 >= b) { seg_b[si] = oy0 - 1; si++; }
            else
            {
               seg_b[si] = oy0 - 1;
               if(scnt < 16)
               {
                  seg_a[scnt] = oy1 + 1;
                  seg_b[scnt] = b;
                  scnt++;
               }
               si++;
            }
         }
      }
      if(scnt == 0)
         continue;

      fog_s = CalcFogShadeLevel(wh_mid);
      if(fog_s >= 0)
      {
         if(!wall_shade_built)
            BuildWallShadeLUT();
         slut = vault_dark ? dark_wall_shade_lut[fog_s] : wall_shade_lut[fog_s];
      }
      else
      {
         slut = vault_dark ? half_bright_lut : ident_lut;
      }

      if(opt_notex)
      {
         byte flat_col;
         if(opt_notex == 1)
         {
            if(!dbg_cols_built) BuildDbgCols();
            flat_col = dbg_col[DBG_ROOM_VAULT];
         }
         else
         {
            if(!tex_avg_built) BuildTexAvgColors();
            flat_col = (wpic >= 0 && wpic < MAXWALLTILES * 2) ? tex_avg_color[wpic] : 0;
         }
         flat_col = slut[flat_col];
         for(k = 0; k < scnt; k++)
         {
            int yy = seg_a[k], ye = seg_b[k];
            byte *vmem = vbuf + yy * 320 + x;
            while(yy <= ye) { *vmem = flat_col; vmem += 320; yy++; }
         }
         continue;
      }

      v_top = (vq_wht[x] > 1e-6) ? (vq_vwt[x] / vq_wht[x]) : 0.0;
      v_bot = (vq_whb[x] > 1e-6) ? (vq_vwb[x] / vq_whb[x]) : v_top;
      zt_top = (vq_wht[x] > 1e-6) ? (vq_zwt[x] / vq_wht[x]) : (double)(ceilz - 3);
      zt_bot = (vq_whb[x] > 1e-6) ? (vq_zwb[x] / vq_whb[x]) : zt_top;
      span_d = vq_yb[x] - vq_yt[x];
      if(span_d < 1.0) span_d = 1.0;

      {
         long z_step = (long)(((zt_bot - zt_top) / span_d) * 65536.0);
         long v_step = (long)(((v_bot - v_top) / span_d) * 65536.0);
         long z_base_fp = (long)(zt_top * 65536.0);
         long v_base_fp = (long)(v_top * 65536.0);
         for(k = 0; k < scnt; k++)
         {
            int yy = seg_a[k], ye = seg_b[k];
            int cnt = ye - yy + 1;
            double off_y = ((double)yy + 0.5) - vq_yt[x];
            long z_fp = z_base_fp + (long)(off_y * (double)z_step);
            long v_fp = v_base_fp + (long)(off_y * (double)v_step);
            byte *vmem = vbuf + yy * 320 + x;
#ifdef USE_ASM
            AsmDrawVaultSpan(vmem, cnt, z_fp, z_step, v_fp, v_step, tex_base, slut, 1);
#else
            while(cnt-- > 0)
            {
               int z_interp = (int)(z_fp >> 16);
               int v_interp = (int)(v_fp >> 16);
               byte pcol = (tex_base + ((v_interp & 63) << 6))[WallTexRow(z_interp, ceilz)];
               *vmem = slut[pcol];
               vmem += 320;
               z_fp += z_step;
               v_fp += v_step;
            }
#endif
         }
      }
   }
}

static boolean IsTileAreaConnected (int tx, int ty);

static void RenderPass2VaultQuads(void)
{
   static const int volta_d[5]  = {  0,  3,  8, 16, 26 };
   static const int volta_z[5]  = {  0, 13, 21, 28, 32 };
   static const int volta_zt[5] = {  0,  9, 16, 24, 31 };
   static const int slate_d[3]  = {  0, 16, 32 };
   static const int slate_z[3]  = {  0, 16, 32 };
   static const int slate_zt[3] = {  0, 16, 31 };
   int i, s;

   if(automap_mode == 3 || p2_vault_run_cnt == 0 || !opt_vault)
      return;

   for(i = 0; i < p2_vault_run_cnt; i++)
   {
      const p2_vault_run_t *r = &p2_vault_runs[i];
      long wx = 0, wy = 0, a0, a1, mid_x, mid_y, half_len;
      fixed gx, gy, m_nx, m_ny;
      int n_strips;
      const int *d_arr, *z_arr, *zt_arr;
      int m0 = (r->miter_flags & 1) ? 1 : 0;
      int m1 = (r->miter_flags & 2) ? 1 : 0;

      if(r->area < NUMAREAS)
      {
         if(!vis_area[r->area])
            continue;
      }
      else if(!IsTileAreaConnected(r->tx0, r->ty0))
         continue;

      /* Back-face cull against wall plane */
      if(r->dir == 0)
      {
         wx = (long)r->tx0 << TILESHIFT;
         if(viewx < wx) continue;
         a0 = (long)r->ty0 << 6;
         a1 = (long)(r->ty0 + r->len) << 6;
         mid_x = wx + 16384L;
         mid_y = ((a0 + a1) >> 1) << 10;
      }
      else if(r->dir == 1)
      {
         wx = (long)(r->tx0 + 1) << TILESHIFT;
         if(viewx > wx) continue;
         a0 = (long)r->ty0 << 6;
         a1 = (long)(r->ty0 + r->len) << 6;
         mid_x = wx - 16384L;
         mid_y = ((a0 + a1) >> 1) << 10;
      }
      else if(r->dir == 2)
      {
         wy = (long)r->ty0 << TILESHIFT;
         if(viewy < wy) continue;
         a0 = (long)r->tx0 << 6;
         a1 = (long)(r->tx0 + r->len) << 6;
         mid_x = ((a0 + a1) >> 1) << 10;
         mid_y = wy + 16384L;
      }
      else
      {
         wy = (long)(r->ty0 + 1) << TILESHIFT;
         if(viewy > wy) continue;
         a0 = (long)r->tx0 << 6;
         a1 = (long)(r->tx0 + r->len) << 6;
         mid_x = ((a0 + a1) >> 1) << 10;
         mid_y = wy - 16384L;
      }

      /* Quick bounding-sphere frustum cull */
      half_len = ((long)r->len << 15) + 32768L;
      gx = mid_x - viewx;
      gy = mid_y - viewy;
      m_nx = FixedMul(gx, viewcos) - FixedMul(gy, viewsin);
      if(m_nx + half_len < 4096L)
         continue;
      m_ny = FixedMul(gx, viewsin) + FixedMul(gy, viewcos);
      if(m_ny < 0) m_ny = -m_ny;
      if(m_ny - half_len > m_nx + half_len)
         continue;

      if(r->is_slate)
      {
         n_strips = 2;
         d_arr = slate_d; z_arr = slate_z; zt_arr = slate_zt;
      }
      else
      {
         n_strips = 4;
         d_arr = volta_d; z_arr = volta_z; zt_arr = volta_zt;
      }

      {
         long pad_lo, pad_hi;
         byte dbit = (byte)(1 << r->dir);
         boolean cont_lo = false, cont_hi = false;
         if(r->dir < 2)
         {
            if(r->ty0 > 0)
            {
               int ay = (int)r->ty0 - 1;
               if((vault_mask_cache[r->tx0][ay] & dbit) || tileheight[r->tx0][ay].special == CELL_QUARTERCOL)
                  cont_lo = true;
            }
            if((int)r->ty0 + (int)r->len < mapheight)
            {
               int ay = (int)r->ty0 + (int)r->len;
               if((vault_mask_cache[r->tx0][ay] & dbit) || tileheight[r->tx0][ay].special == CELL_QUARTERCOL)
                  cont_hi = true;
            }
         }
         else
         {
            if(r->tx0 > 0)
            {
               int ax = (int)r->tx0 - 1;
               if((vault_mask_cache[ax][r->ty0] & dbit) || tileheight[ax][r->ty0].special == CELL_QUARTERCOL)
                  cont_lo = true;
            }
            if((int)r->tx0 + (int)r->len < mapwidth)
            {
               int ax = (int)r->tx0 + (int)r->len;
               if((vault_mask_cache[ax][r->ty0] & dbit) || tileheight[ax][r->ty0].special == CELL_QUARTERCOL)
                  cont_hi = true;
            }
         }
         pad_lo = m0 ? 256L : (cont_lo ? 1536L : 128L);
         pad_hi = m1 ? 256L : (cont_hi ? 1536L : 128L);
      for(s = 0; s < n_strips; s++)
      {
         int d0 = d_arr[s], d1 = d_arr[s + 1];
         double zlo = (double)(r->ceilz - 32 + z_arr[s]);
         double zhi = (double)(r->ceilz - 32 + z_arr[s + 1]);
         double ztlo = (double)(r->ceilz - 32 + zt_arr[s]);
         double zthi = (double)(r->ceilz - 32 + zt_arr[s + 1]);
         long p0_x, p0_y, p1_x, p1_y, p2_x, p2_y, p3_x, p3_y;
         double v0, v1, v2, v3;
         vq_vert_t qv[4];
         int k;

         {
            if(r->dir == 0)
            {
               long y0_lo = a0 + (long)(m0 * d0), y1_lo = a1 - (long)(m1 * d0);
               long y0_hi = a0 + (long)(m0 * d1), y1_hi = a1 - (long)(m1 * d1);
               if(y1_lo <= y0_lo && y1_hi <= y0_hi) continue;
               p0_x = wx + ((long)d0 << 10); p0_y = (y0_lo << 10) - pad_lo; v0 = 63.998 - ((double)p0_y * (1.0 / 1024.0));
               p1_x = wx + ((long)d0 << 10); p1_y = (y1_lo << 10) + pad_hi; v1 = 63.998 - ((double)p1_y * (1.0 / 1024.0));
               p2_x = wx + ((long)d1 << 10); p2_y = (y1_hi << 10) + pad_hi; v2 = 63.998 - ((double)p2_y * (1.0 / 1024.0));
               p3_x = wx + ((long)d1 << 10); p3_y = (y0_hi << 10) - pad_lo; v3 = 63.998 - ((double)p3_y * (1.0 / 1024.0));
            }
            else if(r->dir == 1)
            {
               long y0_lo = a0 + (long)(m0 * d0), y1_lo = a1 - (long)(m1 * d0);
               long y0_hi = a0 + (long)(m0 * d1), y1_hi = a1 - (long)(m1 * d1);
               if(y1_lo <= y0_lo && y1_hi <= y0_hi) continue;
               p0_x = wx - ((long)d0 << 10); p0_y = (y0_lo << 10) - pad_lo; v0 = (double)p0_y * (1.0 / 1024.0);
               p1_x = wx - ((long)d0 << 10); p1_y = (y1_lo << 10) + pad_hi; v1 = (double)p1_y * (1.0 / 1024.0);
               p2_x = wx - ((long)d1 << 10); p2_y = (y1_hi << 10) + pad_hi; v2 = (double)p2_y * (1.0 / 1024.0);
               p3_x = wx - ((long)d1 << 10); p3_y = (y0_hi << 10) - pad_lo; v3 = (double)p3_y * (1.0 / 1024.0);
            }
            else if(r->dir == 2)
            {
               long x0_lo = a0 + (long)(m0 * d0), x1_lo = a1 - (long)(m1 * d0);
               long x0_hi = a0 + (long)(m0 * d1), x1_hi = a1 - (long)(m1 * d1);
               if(x1_lo <= x0_lo && x1_hi <= x0_hi) continue;
               p0_x = (x0_lo << 10) - pad_lo; p0_y = wy + ((long)d0 << 10); v0 = (double)p0_x * (1.0 / 1024.0);
               p1_x = (x1_lo << 10) + pad_hi; p1_y = wy + ((long)d0 << 10); v1 = (double)p1_x * (1.0 / 1024.0);
               p2_x = (x1_hi << 10) + pad_hi; p2_y = wy + ((long)d1 << 10); v2 = (double)p2_x * (1.0 / 1024.0);
               p3_x = (x0_hi << 10) - pad_lo; p3_y = wy + ((long)d1 << 10); v3 = (double)p3_x * (1.0 / 1024.0);
            }
            else
            {
               long x0_lo = a0 + (long)(m0 * d0), x1_lo = a1 - (long)(m1 * d0);
               long x0_hi = a0 + (long)(m0 * d1), x1_hi = a1 - (long)(m1 * d1);
               if(x1_lo <= x0_lo && x1_hi <= x0_hi) continue;
               p0_x = (x0_lo << 10) - pad_lo; p0_y = wy - ((long)d0 << 10); v0 = 63.998 - ((double)p0_x * (1.0 / 1024.0));
               p1_x = (x1_lo << 10) + pad_hi; p1_y = wy - ((long)d0 << 10); v1 = 63.998 - ((double)p1_x * (1.0 / 1024.0));
               p2_x = (x1_hi << 10) + pad_hi; p2_y = wy - ((long)d1 << 10); v2 = 63.998 - ((double)p2_x * (1.0 / 1024.0));
               p3_x = (x0_hi << 10) - pad_lo; p3_y = wy - ((long)d1 << 10); v3 = 63.998 - ((double)p3_x * (1.0 / 1024.0));
            }
         }

         {
            long px_a[4], py_a[4];
            double pz_a[4], pzt_a[4], pv_a[4];
            px_a[0] = p0_x; py_a[0] = p0_y; pz_a[0] = zlo; pzt_a[0] = ztlo; pv_a[0] = v0;
            px_a[1] = p1_x; py_a[1] = p1_y; pz_a[1] = zlo; pzt_a[1] = ztlo; pv_a[1] = v1;
            px_a[2] = p2_x; py_a[2] = p2_y; pz_a[2] = zhi; pzt_a[2] = zthi; pv_a[2] = v2;
            px_a[3] = p3_x; py_a[3] = p3_y; pz_a[3] = zhi; pzt_a[3] = zthi; pv_a[3] = v3;
            for(k = 0; k < 4; k++)
            {
               fixed vgx = px_a[k] - viewx;
               fixed vgy = py_a[k] - viewy;
               qv[k].cz = (double)(FixedMul(vgx, viewcos) - FixedMul(vgy, viewsin));
               qv[k].cx = (double)(FixedMul(vgx, viewsin) + FixedMul(vgy, viewcos));
               qv[k].z = pz_a[k];
               qv[k].z_tex = pzt_a[k];
               qv[k].v_tex = pv_a[k];
            }
         }
         ProjectAndDrawVaultQuad(qv, (int)r->wpic, r->dark != 0, r->ceilz);
      }
      }
   }
}

#define MAX_P2_SPEC_CELLS 512

typedef struct {
   byte tx, ty;
   byte area;
   byte sp;
   short floorz, ceilz;
   fixed cx, cy;
   fixed rad;
} p2_spec_cell_t;

static p2_spec_cell_t p2_spec_list[MAX_P2_SPEC_CELLS];
static int p2_spec_cnt = 0;
static byte p2_skip_cell[MAPSIZE][MAPSIZE];
static int p2_spec_cache_map = -1;
static boolean p2_spec_cache_hc = false;
static int p2_spec_cache_vault = -1;
static boolean p2_spec_cache_edge = false;

static void EnsurePass2SpecCatalog(void)
{
   int tx, ty;
   int cur_map = gamestate.episode * 10 + mapon;
   if(p2_spec_cache_valid &&
      p2_spec_cache_map == cur_map &&
      p2_spec_cache_hc == opt_high_ceil &&
      p2_spec_cache_vault == opt_vault &&
      p2_spec_cache_edge == opt_edge_control)
      return;

   memset(p2_skip_cell, 0, sizeof(p2_skip_cell));
   p2_spec_cnt = 0;
   for(tx = 0; tx < mapwidth; tx++)
   {
      for(ty = 0; ty < mapheight; ty++)
      {
         const tileheight_t *th = &tileheight[tx][ty];
         byte sp = th->special;
         short fz, cz, eff_bot, eff_top;
         boolean is_vq = false;
         word atile;
         p2_spec_cell_t *it;

         if(tilemap[tx][ty] != 0)
            continue;
         if(sp != CELL_OPEN_PILLAR && sp != CELL_QUARTERBOX &&
            sp != CELL_SMALLBOX && sp != CELL_QUARTERCOL && sp != CELL_CONCAVE32)
            continue;
         if(th->flags & (TH_SKY | TH_ARCH_CUTOUT | TH_SLOPE_CEIL))
            continue;
         if(th->flags2 & (TH2_HANGING | TH2_OFFSET32 | TH2_OFFSET64))
            continue;
         if(sp == CELL_QUARTERBOX && (tilefillet[tx][ty] & 0x60))
            continue;

         fz = th->floorz;
         cz = opt_high_ceil ? th->ceilz : (short)(fz + TILE_UNIT_HEIGHT);
         GetOpenSpecialZSpan(tx, ty, fz, cz, &eff_bot, &eff_top, &is_vq);
         if(is_vq || eff_bot > fz || eff_top < cz || eff_top <= eff_bot)
            continue;
         if(p2_spec_cnt >= MAX_P2_SPEC_CELLS)
            continue;

         it = &p2_spec_list[p2_spec_cnt++];
         it->tx = (byte)tx;
         it->ty = (byte)ty;
         atile = MAPSPOT(tx, ty, 0);
         it->area = (atile >= AREATILE && atile < AREATILE + NUMAREAS)
                    ? (byte)(atile - AREATILE) : (byte)254;
         it->sp = sp;
         it->floorz = fz;
         it->ceilz = cz;
         it->cx = ((long)tx << TILESHIFT) + 0x8000L;
         it->cy = ((long)ty << TILESHIFT) + 0x8000L;
         if(sp == CELL_OPEN_PILLAR)
         {
            byte m = tilefillet[tx][ty];
            it->rad = (m == 1) ? 18500L : ((m == 2) ? 10500L : 35000L);
         }
         else
         {
            it->rad = 48000L;
         }
         p2_skip_cell[tx][ty] = 1;
      }
   }
   p2_spec_cache_valid = true;
   p2_spec_cache_map = cur_map;
   p2_spec_cache_hc = opt_high_ceil;
   p2_spec_cache_vault = opt_vault;
   p2_spec_cache_edge = opt_edge_control;
}

typedef struct {
   short idx;
   short sx0, sx1;
   int max_wh;
   fixed nx;
} p2_vis_item_t;

static boolean IsTileAreaConnected (int tx, int ty);
static p2_vis_item_t p2_vis_buf[MAX_P2_SPEC_CELLS];

static void RenderPass2OpenSpecials(void)
{
   int i, j, n_vis = 0;
   long save_x, save_y;
   short save_fz, save_cz;

   if(automap_mode == 3 || p2_spec_cnt == 0)
      return;
   if(!ray_angle_luts_built || ray_cosp_vw != viewwidth)
      BuildRayAngleLUTs();

   for(i = 0; i < p2_spec_cnt; i++)
   {
      const p2_spec_cell_t *it = &p2_spec_list[i];
      fixed gx, gy, nx, ny, rad, nx_near;
      int sx0, sx1, max_wh, x;
      boolean any_vis = false;

      if((int)it->tx == focaltx && (int)it->ty == focalty)
         continue;
      if(it->area < NUMAREAS)
      {
         if(!vis_area[it->area])
            continue;
      }
      else if(!IsTileAreaConnected(it->tx, it->ty))
         continue;

      gx = it->cx - viewx;
      gy = it->cy - viewy;
      nx = FixedMul(gx, viewcos) - FixedMul(gy, viewsin);
      rad = it->rad;
      if(nx + rad < mindist)
         continue;
      ny = FixedMul(gx, viewsin) + FixedMul(gy, viewcos);
      nx_near = nx - rad;

      if(nx_near <= mindist)
      {
         sx0 = 0;
         sx1 = viewwidth - 1;
         max_wh = 32000;
      }
      else
      {
         fixed nx_l = (ny - rad < 0) ? nx_near : (nx + rad);
         fixed nx_r = (ny + rad > 0) ? nx_near : (nx + rad);
         long dl = (nx_l >> 8);
         long dr = (nx_r >> 8);
         if(dl < 1L) dl = 1L;
         if(dr < 1L) dr = 1L;
         sx0 = centerx + (int)((((ny - rad) >> 8) * (long)scale) / dl) - 2;
         sx1 = centerx + (int)((((ny + rad) >> 8) * (long)scale) / dr) + 2;
         if(sx1 < 0 || sx0 >= viewwidth)
            continue;
         if(sx0 < 0) sx0 = 0;
         if(sx1 >= viewwidth) sx1 = viewwidth - 1;
         max_wh = (int)(heightnumerator / (nx_near >> 8));
         if(max_wh <= 0) max_wh = 32000;
      }

      for(x = sx0; x <= sx1; x++)
      {
         if(wallheight[x] <= max_wh)
         {
            any_vis = true;
            break;
         }
      }
      if(!any_vis)
         continue;

      p2_vis_buf[n_vis].idx = (short)i;
      p2_vis_buf[n_vis].sx0 = (short)sx0;
      p2_vis_buf[n_vis].sx1 = (short)sx1;
      p2_vis_buf[n_vis].max_wh = max_wh;
      p2_vis_buf[n_vis].nx = nx;
      n_vis++;
   }

   if(n_vis == 0)
      return;

   /* Insertion sort front-to-back so closer Pass 2 pillars occlude farther ones & sprites */
   for(i = 1; i < n_vis; i++)
   {
      p2_vis_item_t key = p2_vis_buf[i];
      j = i - 1;
      while(j >= 0 && p2_vis_buf[j].nx > key.nx)
      {
         p2_vis_buf[j + 1] = p2_vis_buf[j];
         j--;
      }
      p2_vis_buf[j + 1] = key;
   }

   save_x = xintercept;
   save_y = yintercept;
   save_fz = cur_floorz;
   save_cz = cur_ceilz;
   col_br_cnt = 0;
   col_shade_level = -1;
   col_z_tex_shift = 0;
   col_z_tex_double = false;
   col_mirror_top = false;

   for(i = 0; i < n_vis; i++)
   {
      const p2_spec_cell_t *it = &p2_spec_list[p2_vis_buf[i].idx];
      int sx0 = p2_vis_buf[i].sx0, sx1 = p2_vis_buf[i].sx1;
      int max_wh = p2_vis_buf[i].max_wh;
      int tx = (int)it->tx, ty = (int)it->ty;
      byte sp = it->sp;
      short fz = it->floorz, cz = it->ceilz;
      boolean is_dark = IsCellDark(tx, ty);
      boolean marked_am = false;
      int x;

      cur_floorz = fz;
      cur_ceilz = cz;

      for(x = sx0; x <= sx1; x++)
      {
         short angl;
         double rdx, rdy, exit_t = 0.0;
         long ox = 0, oy = 0, ex = 0, ey = 0;
         int tc = 0, bl = 0, wpic = 0, opic = 0, wh;
         boolean is_vert = false, inside = false;
         int yc_top, yc_bot, pc, k, scnt;
         int seg_a[16], seg_b[16];
         boolean had_socc = false;
         byte dbg;

         if(wallheight[x] > max_wh)
            continue;

         angl = (short)(midangle + pixelangle[x]);
         if(angl < 0) angl += FINEANGLES;
         if(angl >= FINEANGLES) angl -= FINEANGLES;
         rdx = (double)ray_cos_fp[angl];
         rdy = -(double)ray_sin_fp[angl];

         if(!QuarterShapeRayTest(tx, ty, viewx, viewy, rdx, rdy, 0.0,
                                 &ox, &oy, &ex, &ey, &exit_t,
                                 &tc, &is_vert, &bl, &wpic, &opic, &inside))
            continue;
         if(inside)
            continue;

         xintercept = ox;
         yintercept = oy;
         wh = CalcHeight();
         if(wh <= 0) wh = 800;
         if(wh < wallheight[x])
            continue;

         yc_top = 0;
         yc_bot = viewheight - 1;
         if(col_topdoor_wh[x] > wh && col_topdoor_y[x] > yc_top)
            yc_top = col_topdoor_y[x];
         if(col_botdoor_wh[x] > wh && col_botdoor_y[x] - 1 < yc_bot)
            yc_bot = col_botdoor_y[x] - 1;
         for(pc = 0; pc < col_clip_cnt[x]; pc++)
         {
            if(col_clip[x][pc].wh > wh)
            {
               if(col_clip[x][pc].ytop > yc_top)
                  yc_top = col_clip[x][pc].ytop;
               if(col_clip[x][pc].ybot - 1 < yc_bot)
                  yc_bot = col_clip[x][pc].ybot - 1;
            }
         }
         if(yc_top > yc_bot)
            continue;

         seg_a[0] = yc_top;
         seg_b[0] = yc_bot;
         scnt = 1;
         for(k = 0; k < col_socc_cnt[x] && scnt > 0; k++)
         {
            int oy0, oy1, si;
            if(col_socc[x][k].wh <= wh)
               continue;
            oy0 = (int)col_socc[x][k].ytop;
            oy1 = (int)col_socc[x][k].ybot - 1;
            if(oy1 < yc_top || oy0 > yc_bot)
               continue;
            had_socc = true;
            for(si = 0; si < scnt; )
            {
               int a = seg_a[si], b = seg_b[si];
               if(oy1 < a || oy0 > b)
               {
                  si++;
                  continue;
               }
               if(oy0 <= a && oy1 >= b)
               {
                  seg_a[si] = seg_a[scnt - 1];
                  seg_b[si] = seg_b[scnt - 1];
                  scnt--;
                  continue;
               }
               if(oy0 <= a)
               {
                  seg_a[si] = oy1 + 1;
                  si++;
               }
               else if(oy1 >= b)
               {
                  seg_b[si] = oy0 - 1;
                  si++;
               }
               else
               {
                  seg_b[si] = oy0 - 1;
                  if(scnt < 16)
                  {
                     seg_a[scnt] = oy1 + 1;
                     seg_b[scnt] = b;
                     scnt++;
                  }
                  si++;
               }
            }
         }
         if(scnt == 0)
            continue;

         dbg = (sp == CELL_QUARTERCOL || sp == CELL_OPEN_PILLAR || (sp == CELL_CONCAVE32 && bl > 0))
               ? DBG_EDGE_CURVE : (is_vert ? DBG_WALL_E : DBG_WALL_N);
         pixx = x;
         col_ray_angl = angl;
         col_ray_k_ready = false;
         col_no_span_mark = true;
         col_dark_room = is_dark;
         col_blend_level = bl;
         if(bl > 0)
            col_blend_tex = Pages + (opic << 12) + ((tc & 63) << 6);
         col_dbg_face = dbg;
         SetColExactHit(ox, oy, 0, 0);
         for(k = 0; k < scnt; k++)
            DrawWallSlice(x, fz, cz, wh, Pages + (wpic << 12) + ((tc & 63) << 6), seg_a[k], seg_b[k]);
         col_exact_hit_active = false;
         col_dbg_face = -1;
         col_blend_level = 0;
         col_blend_tex = NULL;
         col_dark_room = false;
         col_no_span_mark = false;

         if(!had_socc && yc_top == 0 && yc_bot == viewheight - 1)
         {
            wallheight[x] = wh;
         }
         else
         {
            int y1 = horiz_y - (int)(((long)(cz - cur_viewz) * (long)wh) / 256L);
            int y2 = horiz_y - (int)(((long)(fz - cur_viewz) * (long)wh) / 256L);
            if(y1 < yc_top) y1 = yc_top;
            if(y2 > yc_bot + 1) y2 = yc_bot + 1;
            if(y1 < y2)
               PushColSolidOcc(x, wh, y1, y2);
         }

         if(!marked_am)
         {
            AM_MarkExploredBits(tx, ty, EXP_FLOOR | EXP_FEATURE);
            marked_am = true;
         }
      }
   }

   xintercept = save_x;
   yintercept = save_y;
   cur_floorz = save_fz;
   cur_ceilz = save_cz;
}

static boolean IsOpenSpecialCell(byte sp)
{
   return (sp == CELL_QUARTERCOL || sp == CELL_CONCAVE32 || sp == CELL_QUARTERBOX ||
           sp == CELL_OPEN_PILLAR || sp == CELL_SMALLBOX || sp == CELL_PANEL ||
           sp == CELL_BRIDGE || sp == CELL_TRAPDOOR || sp == CELL_FLOOR_SPRITE);
}

static boolean CheckOpenQuarterCell(int tx, int ty, long ent_x, long ent_y,
                                    int rtx, int rty, long rx, long ry,
                                    double rdx, double rdy)
{
   long save_x = xintercept, save_y = yintercept;
   double t_min = -1e-6;
   byte sp = tileheight[tx][ty].special;
   boolean is_hanging = opt_high_ceil && ((tileheight[tx][ty].flags2 & TH2_HANGING) != 0);
   boolean is_offset32 = opt_high_ceil && !is_hanging && ((tileheight[tx][ty].flags2 & TH2_OFFSET32) != 0);
   boolean is_offset64 = is_offset32 && (sp != CELL_BRIDGE) && ((tileheight[tx][ty].flags2 & TH2_OFFSET64) != 0);
   short off_z = is_offset64 ? TILE_UNIT_HEIGHT : (is_offset32 ? (TILE_UNIT_HEIGHT / 2) : 0);
   sr_ray_dirty = true;
   short sp_z = opt_high_ceil ? tileheight[tx][ty].sp_topz : TILE_UNIT_HEIGHT;
   short ceil_cap = ((tileheight[tx][ty].flags & TH_ARCH_CUTOUT) && opt_arc && opt_high_ceil)
                    ? (short)(cur_ceilz + (TILE_UNIT_HEIGHT / 2)) : cur_ceilz;
   boolean is_vault_qcol, is_float_occ;
   short eff_bot, eff_top;
   is_vault_qcol = false;
   GetOpenSpecialZSpan(tx, ty, cur_floorz, cur_ceilz, &eff_bot, &eff_top, &is_vault_qcol);

   if(sp == CELL_FLOOR_SPRITE)
   {
      boolean need_3d = opt_high_ceil && (panel_sprite_map[tx][ty] > 0) &&
                        ((eff_top > eff_bot) ||
                         (!is_hanging && eff_bot != cur_floorz) ||
                         (is_hanging && eff_top != cur_ceilz));
      if(need_3d && panel_spr_cnt < MAX_PANEL_SPR_COLS && col_ytop <= col_ybot)
      {
         double x0 = (double)((long)tx << TILESHIFT);
         double y0 = (double)((long)ty << TILESHIFT);
         double rx0 = (double)ent_x, ry0 = (double)ent_y;
         double tx0 = (rdx != 0.0) ? ((x0 - rx0) / rdx) : ((rx0 >= x0 && rx0 <= x0 + 65536.0) ? -1e30 : 1e30);
         double tx1 = (rdx != 0.0) ? ((x0 + 65536.0 - rx0) / rdx) : ((rx0 >= x0 && rx0 <= x0 + 65536.0) ? 1e30 : -1e30);
         double ty0 = (rdy != 0.0) ? ((y0 - ry0) / rdy) : ((ry0 >= y0 && ry0 <= y0 + 65536.0) ? -1e30 : 1e30);
         double ty1 = (rdy != 0.0) ? ((y0 + 65536.0 - ry0) / rdy) : ((ry0 >= y0 && ry0 <= y0 + 65536.0) ? 1e30 : -1e30);
         double tx_min = (tx0 < tx1) ? tx0 : tx1;
         double tx_max = (tx0 > tx1) ? tx0 : tx1;
         double ty_min = (ty0 < ty1) ? ty0 : ty1;
         double ty_max = (ty0 > ty1) ? ty0 : ty1;
         double t_ent = (tx_min > ty_min) ? tx_min : ty_min;
         double t_ext = (tx_max < ty_max) ? tx_max : ty_max;
         if(t_ent < 0.0) t_ent = 0.0;
         if(t_ext > t_ent + 1e-4)
         {
            long h_ox = (long)(rx0 + t_ent * rdx);
            long h_oy = (long)(ry0 + t_ent * rdy);
            long h_ex = (long)(rx0 + t_ext * rdx);
            long h_ey = (long)(ry0 + t_ext * rdy);
            short snum = GetPanelSpritePic(panel_sprite_map[tx][ty], tx * 7 + ty * 13);
            if(snum >= 0)
            {
               int wh_in, wh_exit;
               panel_spr_col_t *ps = &panel_spr_cols[panel_spr_cnt++];
               xintercept = h_ox; yintercept = h_oy;
               wh_in = CalcHeight();
               xintercept = h_ex; yintercept = h_ey;
               wh_exit = CalcHeight();
               xintercept = save_x; yintercept = save_y;
               if(wh_in <= 0) wh_in = 800;
               if(wh_exit <= 0) wh_exit = wh_in;

               ps->pixx = (short)pixx;
               ps->tx = (byte)tx;
               ps->ty = (byte)ty;
               ps->wh = wh_in;
               ps->wh_out = wh_exit;
               ps->eff_bot = eff_bot;
               ps->eff_top = eff_top;
               ps->ytop = (short)col_ytop;
               ps->ybot = (short)col_ybot;
               ps->tc = (byte)((tileheight[tx][ty].flags & TH_DIR_MASK) >> 1);
               ps->tc_out = (byte)(is_hanging ? 1 : 0);
               ps->is_side = 0;
               ps->is_horiz = 1;
               ps->ox = h_ox;
               ps->oy = h_oy;
               ps->ex = h_ex;
               ps->ey = h_ey;
               ps->drawn = 0;
               ps->shapenum = snum;
               AM_MarkExploredBits(tx, ty, EXP_FLOOR | EXP_FEATURE);
            }
         }
      }
      xintercept = save_x;
      yintercept = save_y;
      return false;
   }

   is_float_occ = (eff_top > eff_bot) &&
                  ((is_hanging && (cur_ceil_sky || eff_top < cur_ceilz)) ||
                   (!is_hanging && eff_bot > cur_floorz && (eff_top < ceil_cap || cur_ceil_sky)));

   while(1)
   {
      long ox = 0, oy = 0, ex = 0, ey = 0;
      double exit_t = 0.0;
      int tc = 0, bl = 0, wpic = 0, opic = 0, wh;
      boolean is_vert = false, inside = false, hit_shape;
      byte dbg;

      hit_shape = QuarterShapeRayTest(tx, ty, ent_x, ent_y, rdx, rdy, t_min,
                                      &ox, &oy, &ex, &ey, &exit_t, &tc, &is_vert, &bl, &wpic, &opic, &inside);
      if(!hit_shape && sp != CELL_BRIDGE)
      {
         xintercept = save_x;
         yintercept = save_y;
         return false;
      }
      if(hit_shape && !inside)
         AM_MarkExploredBits(tx, ty, EXP_FLOOR | EXP_FEATURE);

      if(sp == CELL_TRAPDOOR)
      {
         if(eff_top > eff_bot)
         {
            RenderFloatBoxOccluder(tx, ty, ox, oy, ex, ey, wpic, opic, tc, 0,
                                   inside, inside, eff_bot, eff_top, is_vert ? DBG_WALL_E : DBG_WALL_N);
         }
         if(col_ytop > col_ybot)
         {
            xintercept = save_x;
            yintercept = save_y;
            return true;
         }
         t_min = exit_t + 1e-4;
         continue;
      }

      if(sp == CELL_BRIDGE)
      {
         int br_front_y1 = -1;
         int def_cy0 = 1, def_cy1 = 0, def_occ_wh = 800;
         boolean has_def_ceil = false;
         word bposts = bridge_posts[tx][ty] & 0x1FF;
         boolean has_br_col = ((tileheight[tx][ty].flags2 & (TH2_BRIDGE_COL32 | TH2_BRIDGE_COL16 | TH2_BRIDGE_SQ32 | TH2_BRIDGE_SQ16)) != 0) || (bposts != 0);
         if(!hit_shape && !has_br_col)
         {
            xintercept = save_x;
            yintercept = save_y;
            return false;
         }
         if(hit_shape && eff_top > eff_bot)
         {
            if(has_br_col && !inside)
            {
               int wh_br;
               xintercept = ox; yintercept = oy;
               wh_br = CalcHeight();
               xintercept = save_x; yintercept = save_y;
               if(wh_br <= 0) wh_br = 800;
               br_front_y1 = horiz_y - (int)(((long)(eff_bot - cur_viewz) * (long)wh_br) / 256L);
            }
            if(has_br_col && eff_bot > cur_floorz && cur_viewz < eff_bot)
            {
               RenderFloatBoxOccluderEx(tx, ty, ox, oy, ex, ey, wpic, opic, tc, 0,
                                        inside, inside, eff_bot, eff_top, is_vert ? DBG_WALL_E : DBG_WALL_N,
                                        true, &def_cy0, &def_cy1, &def_occ_wh);
               has_def_ceil = (def_cy0 <= def_cy1);
            }
            else
            {
               RenderFloatBoxOccluder(tx, ty, ox, oy, ex, ey, wpic, opic, tc, 0,
                                      inside, inside, eff_bot, eff_top, is_vert ? DBG_WALL_E : DBG_WALL_N);
            }
         }
         if(has_br_col && eff_bot > cur_floorz)
         {
            byte fl2 = tileheight[tx][ty].flags2;
            boolean is_cyl_col = ((fl2 & (TH2_BRIDGE_COL32 | TH2_BRIDGE_COL16)) != 0);
            int cw = tileheight[tx][ty].archtex;
            int cvpic = (cw > 0) ? vertwall[PlainWallTile(cw)] : PickArchTextureVert(tx, ty);
            int chpic = (cw > 0) ? horizwall[PlainWallTile(cw)] : PickArchTextureHoriz(tx, ty);
            if(is_cyl_col || (fl2 & TH2_BRIDGE_SQ32))
            {
               double crad = (fl2 & (TH2_BRIDGE_COL32 | TH2_BRIDGE_SQ32)) ? 16384.0 : 8192.0;
               long cx_h, cy_h, cex, cey;
               double cent_t, cexit_t;
               int ctc = 0, cwp = 0, cop = 0;
               boolean cvert = false, cinside = false, chit = false;
               col_blend_level = 0;
               col_blend_tex = NULL;
               chit = is_cyl_col
                  ? CylinderRayTest(tx, ty, crad, ent_x, ent_y, rdx, rdy, -1e-6,
                                    cvpic, chpic, &cx_h, &cy_h, &cex, &cey, &cexit_t,
                                    &ctc, &cvert, &cwp, &cop, &cinside)
                  : CenteredBoxRayTest(tx, ty, 32768.0, 32768.0, crad, ent_x, ent_y, rdx, rdy, -1e-6,
                                       cvpic, chpic, &cx_h, &cy_h, &cex, &cey, &cent_t, &cexit_t,
                                       &ctc, &cvert, &cwp, &cop, &cinside);
               if(chit && !cinside)
               {
                  int wh_cyl, old_ytop = col_ytop, cyl_ytop;
                  AM_MarkExploredBits(tx, ty, EXP_FLOOR | EXP_FEATURE);
                  int y_top_cyl, y_bot_cyl;
                  int save_bl = col_blend_level;
                  xintercept = cx_h; yintercept = cy_h;
                  wh_cyl = CalcHeight();
                  xintercept = save_x; yintercept = save_y;
                  if(wh_cyl <= 0) wh_cyl = 800;
                  y_top_cyl = horiz_y - (int)(((long)(eff_bot - cur_viewz) * (long)wh_cyl) / 256L);
                  y_bot_cyl = horiz_y - (int)(((long)(cur_floorz - cur_viewz) * (long)wh_cyl) / 256L) - 1;
                  cyl_ytop = old_ytop;
                  if(cur_viewz >= eff_bot && br_front_y1 >= 0 && br_front_y1 > cyl_ytop)
                     cyl_ytop = br_front_y1;
                  if(cyl_ytop <= col_ybot)
                  {
                     col_dark_room = IsCellDark(tx, ty);
                     col_skip_ceil_span = true;
                     col_blend_level = save_bl;
                     col_blend_tex = (save_bl > 0) ? (Pages + (cop << 12) + ((ctc & 63) << 6)) : NULL;
                     col_dbg_face = is_cyl_col ? DBG_EDGE_CURVE : (cvert ? DBG_WALL_E : DBG_WALL_N);
                     if(cur_viewz >= eff_bot)
                     {
                        int r0 = (y_top_cyl > cyl_ytop) ? y_top_cyl : cyl_ytop;
                        int r1 = (y_bot_cyl < col_ybot) ? y_bot_cyl : col_ybot;
                        col_br_drawing = true;
                        col_no_span_mark = true;
                        DrawWallSlice(pixx, cur_floorz, eff_bot, wh_cyl,
                                      Pages + (cwp << 12) + ((ctc & 63) << 6), cyl_ytop, col_ybot);
                        col_no_span_mark = false;
                        col_br_drawing = false;
                        AddColBridgeOcc(r0, r1);
                        PushColSolidOcc(pixx, wh_cyl, r0, r1 + 1);
                     }
                     else
                     {
                        DrawWallSlice(pixx, cur_floorz, eff_bot, wh_cyl,
                                      Pages + (cwp << 12) + ((ctc & 63) << 6), cyl_ytop, col_ybot);
                        if((((long)(eff_bot - cur_viewz) * (long)wh_cyl) & 255L) >= 128L &&
                           y_top_cyl > cyl_ytop && y_top_cyl <= col_ybot && y_top_cyl <= y_bot_cyl)
                        {
                           vbuf[(y_top_cyl - 1) * 320 + pixx] = vbuf[y_top_cyl * 320 + pixx];
                           MarkColDrawnSpan(pixx, y_top_cyl - 1, y_top_cyl - 1);
                           y_top_cyl--;
                        }
                        if(y_top_cyl - 1 < col_ybot)
                        {
                           col_ybot = y_top_cyl - 1;
                           if(col_ybot + 1 < (int)col_ceil_cap[pixx])
                              col_ceil_cap[pixx] = (short)(col_ybot + 1);
                        }
                        if(opt_floors && y_top_cyl - 1 < col_uncov_bot)
                           col_uncov_bot = y_top_cyl - 1;
                        if(col_ytop > col_ybot)
                           wallheight[pixx] = wh_cyl;
                        else
                           PushColPortalClip(pixx, wh_cyl, col_ytop, col_ybot + 1);
                     }
                     col_dbg_face = -1;
                     col_blend_level = 0;
                     col_blend_tex = NULL;
                     col_skip_ceil_span = false;
                     col_dark_room = false;
                  }
                  if(col_ytop > col_ybot)
                  {
                     if(has_def_ceil) EmitDeferredBridgeCeil(def_cy0, def_cy1, eff_bot, def_occ_wh);
                     xintercept = save_x; yintercept = save_y;
                     return true;
                  }
               }
               col_blend_level = 0;
               col_blend_tex = NULL;
            }
            if(bposts != 0)
            {
               static const double bpx[9] = { 8192.0, 32768.0, 57344.0, 8192.0, 57344.0, 8192.0, 32768.0, 57344.0, 32768.0 };
               static const double bpy[9] = { 8192.0, 8192.0, 8192.0, 32768.0, 32768.0, 57344.0, 57344.0, 57344.0, 32768.0 };
               double cur_tmin = -1e-6;
               int step;
               for(step = 0; step < 9 && col_ytop <= col_ybot; step++)
               {
                  double best_ent = 1e30, best_exit = 0.0;
                  long best_x = 0, best_y = 0, best_ex = 0, best_ey = 0;
                  int best_tc = 0, best_wp = 0, best_op = 0, best_b = -1;
                  boolean best_vert = false, best_in = false, found_p = false;
                  int b;
                  for(b = 0; b < 9; b++)
                  {
                     long cx_h, cy_h, cex, cey;
                     double cent_t, cexit_t;
                     int ctc = 0, cwp = 0, cop = 0;
                     boolean cvert = false, cinside = false;
                     if(!(bposts & (1 << b))) continue;
                     if(CenteredBoxRayTest(tx, ty, bpx[b], bpy[b], 8192.0, ent_x, ent_y, rdx, rdy, cur_tmin,
                                           cvpic, chpic, &cx_h, &cy_h, &cex, &cey, &cent_t, &cexit_t,
                                           &ctc, &cvert, &cwp, &cop, &cinside))
                     {
                        if(!cinside && cur_tmin <= 0.0 && cent_t <= 5e-5 &&
                           NeighborPostCoversSeam(tx, ty, b, cvert, rdx, rdy, cur_floorz, eff_bot))
                           cinside = true;
                        if(!found_p || cent_t < best_ent)
                        {
                           found_p = true;
                           best_ent = cent_t; best_exit = cexit_t;
                           best_x = cx_h; best_y = cy_h; best_ex = cex; best_ey = cey;
                           best_tc = ctc; best_wp = cwp; best_op = cop; best_b = b;
                           best_vert = cvert; best_in = cinside;
                        }
                     }
                  }
                  (void)best_b;
                  if(!found_p) break;
                  if(!best_in)
                  {
                     int wh_p, p_ytop, y_top_p, y_bot_p;
                     AM_MarkExploredBits(tx, ty, EXP_FLOOR | EXP_FEATURE);
                     xintercept = best_x; yintercept = best_y;
                     wh_p = CalcHeight();
                     xintercept = save_x; yintercept = save_y;
                     if(wh_p <= 0) wh_p = 800;
                     y_top_p = horiz_y - (int)(((long)(eff_bot - cur_viewz) * (long)wh_p) / 256L);
                     y_bot_p = horiz_y - (int)(((long)(cur_floorz - cur_viewz) * (long)wh_p) / 256L) - 1;
                     p_ytop = col_ytop;
                     if(cur_viewz >= eff_bot && br_front_y1 >= 0 && br_front_y1 > p_ytop)
                        p_ytop = br_front_y1;
                     if(p_ytop <= col_ybot)
                     {
                        col_dark_room = IsCellDark(tx, ty);
                        col_skip_ceil_span = true;
                        col_dbg_face = best_vert ? DBG_WALL_E : DBG_WALL_N;
                        if(cur_viewz >= eff_bot)
                        {
                           int r0 = (y_top_p > p_ytop) ? y_top_p : p_ytop;
                           int r1 = (y_bot_p < col_ybot) ? y_bot_p : col_ybot;
                           col_br_drawing = true;
                           col_no_span_mark = true;
                           DrawWallSlice(pixx, cur_floorz, eff_bot, wh_p,
                                         Pages + (best_wp << 12) + ((best_tc & 63) << 6), p_ytop, col_ybot);
                           col_no_span_mark = false;
                           col_br_drawing = false;
                           AddColBridgeOcc(r0, r1);
                           PushColSolidOcc(pixx, wh_p, r0, r1 + 1);
                        }
                        else
                        {
                           DrawWallSlice(pixx, cur_floorz, eff_bot, wh_p,
                                         Pages + (best_wp << 12) + ((best_tc & 63) << 6), p_ytop, col_ybot);
                           if((((long)(eff_bot - cur_viewz) * (long)wh_p) & 255L) >= 128L &&
                              y_top_p > p_ytop && y_top_p <= col_ybot && y_top_p <= y_bot_p)
                           {
                              vbuf[(y_top_p - 1) * 320 + pixx] = vbuf[y_top_p * 320 + pixx];
                              MarkColDrawnSpan(pixx, y_top_p - 1, y_top_p - 1);
                              y_top_p--;
                           }
                           if(y_top_p - 1 < col_ybot)
                           {
                              col_ybot = y_top_p - 1;
                              if(col_ybot + 1 < (int)col_ceil_cap[pixx])
                                 col_ceil_cap[pixx] = (short)(col_ybot + 1);
                           }
                           if(opt_floors && y_top_p - 1 < col_uncov_bot)
                              col_uncov_bot = y_top_p - 1;
                           if(col_ytop > col_ybot)
                              wallheight[pixx] = wh_p;
                           else
                              PushColPortalClip(pixx, wh_p, col_ytop, col_ybot + 1);
                        }
                        col_dbg_face = -1;
                        col_skip_ceil_span = false;
                        col_dark_room = false;
                     }
                     if(col_ytop > col_ybot)
                     {
                        if(has_def_ceil) EmitDeferredBridgeCeil(def_cy0, def_cy1, eff_bot, def_occ_wh);
                        xintercept = save_x; yintercept = save_y;
                        return true;
                     }
                  }
                  cur_tmin = best_exit + 1e-4;
               }
            }
            if(has_def_ceil)
               EmitDeferredBridgeCeil(def_cy0, def_cy1, eff_bot, def_occ_wh);
         }
         xintercept = save_x; yintercept = save_y;
         return false;
      }

      if(sp == CELL_PANEL && panel_sprite_map[tx][ty] > 0)
      {
         if(t_min < 0.0)
            DrawArchVault(rtx, rty, rx, ry, ox, oy);
         if(eff_top > eff_bot && !inside)
         {
            short snum = GetPanelSpritePic(panel_sprite_map[tx][ty], tx * 7 + ty * 13);
            if(snum >= 0 && col_ytop <= col_ybot && panel_spr_cnt < MAX_PANEL_SPR_COLS)
            {
               int pm = (tilefillet[tx][ty] < 6) ? (int)tilefillet[tx][ty] : 0;
               boolean wide_x = (pm == 0 || pm == 2 || pm == 4);
               byte is_side = (byte)((wide_x ? is_vert : !is_vert) ? 1 : 0);
               long base_p = (long)(wide_x ? tx : ty) << TILESHIFT;
               int u0 = (int)(((wide_x ? ox : oy) - base_p) >> 10);
               int u1 = (int)(((wide_x ? ex : ey) - base_p) >> 10);
               int wh_exit;
               panel_spr_col_t *ps = &panel_spr_cols[panel_spr_cnt++];

               if(u0 < 0) u0 = 0; else if(u0 > 63) u0 = 63;
               if(u1 < 0) u1 = 0; else if(u1 > 63) u1 = 63;

               xintercept = ox; yintercept = oy;
               wh = CalcHeight();
               xintercept = ex; yintercept = ey;
               wh_exit = CalcHeight();
               xintercept = save_x; yintercept = save_y;
               if(wh <= 0) wh = 800;
               if(wh_exit <= 0) wh_exit = wh;

               ps->pixx = (short)pixx;
               ps->tx = (byte)tx;
               ps->ty = (byte)ty;
               ps->wh = wh;
               ps->wh_out = wh_exit;
               ps->eff_bot = eff_bot;
               ps->eff_top = eff_top;
               ps->ytop = (short)col_ytop;
               ps->ybot = (short)col_ybot;
               ps->tc = (byte)u0;
               ps->tc_out = (byte)u1;
               ps->is_side = is_side;
               ps->is_horiz = 0;
               ps->drawn = 0;
               ps->shapenum = snum;
               AM_MarkExploredBits(tx, ty, EXP_FLOOR | EXP_FEATURE);
            }
         }
         t_min = exit_t + 1e-4;
         continue;
      }

      if(is_float_occ)
      {
         if(t_min < 0.0)
            DrawArchVault(rtx, rty, rx, ry, ox, oy);
         if(eff_bot >= eff_top)
         {
            t_min = exit_t + 1e-4;
            continue;
         }
         dbg = (sp == CELL_QUARTERCOL || sp == CELL_OPEN_PILLAR || (sp == CELL_CONCAVE32 && bl > 0)) ? DBG_EDGE_CURVE : (is_vert ? DBG_WALL_E : DBG_WALL_N);
         RenderFloatBoxOccluder(tx, ty, ox, oy, ex, ey, wpic, opic, tc, bl,
                                inside, inside, eff_bot, eff_top, dbg);
         t_min = exit_t + 1e-4;
         continue;
      }

      if(inside)
      {
         if(!is_vault_qcol && !is_hanging && eff_top < cur_ceilz && cur_viewz > eff_top)
         {
            int wh_exit, y_back;
            xintercept = ex;
            yintercept = ey;
            wh_exit = CalcHeight();
            xintercept = save_x;
            yintercept = save_y;
            if(wh_exit <= 0) wh_exit = 800;
            y_back = horiz_y - (int)(((long)(eff_top - cur_viewz) * (long)wh_exit) / 256L);
            {
               int cap_y0 = (y_back > col_ytop) ? y_back : col_ytop;
               int cap_y1 = (col_ybot < col_uncov_bot) ? col_ybot : col_uncov_bot;
               if(opt_floors && cap_y0 <= cap_y1)
                  PushUncovFloorSpan(pixx, cap_y0, cap_y1, eff_top);
            }
            if(y_back - 1 < col_ybot)
            {
               col_ybot = y_back - 1;
               if(col_ybot + 1 < (int)col_ceil_cap[pixx])
                  col_ceil_cap[pixx] = (short)(col_ybot + 1);
            }
            if(opt_floors && y_back - 1 < col_uncov_bot)
               col_uncov_bot = y_back - 1;
            if(col_ytop > col_ybot)
            {
               wallheight[pixx] = wh_exit;
               return true;
            }
            PushColPortalClip(pixx, wh_exit, col_ytop, col_ybot + 1);
         }
         else if((is_hanging || is_offset32) && eff_bot > cur_floorz && cur_viewz < eff_bot)
         {
            int wh_exit, y_back;
            xintercept = ex;
            yintercept = ey;
            wh_exit = CalcHeight();
            xintercept = save_x;
            yintercept = save_y;
            if(wh_exit <= 0) wh_exit = 800;
            y_back = horiz_y - (int)(((long)(eff_bot - cur_viewz) * (long)wh_exit) / 256L);
            if(y_back > col_ytop)
            {
               int cap_y1 = (y_back - 1 < col_ybot) ? (y_back - 1) : col_ybot;
               if(opt_floors && col_ytop <= cap_y1)
               {
                  PushUncovCeilSpan(pixx, col_ytop, cap_y1, eff_bot);
                  PushColSolidOcc(pixx, 32000, col_ytop, cap_y1 + 1);
               }
               col_ytop = (y_back <= col_ybot + 1) ? y_back : (col_ybot + 1);
               if(col_ytop > (int)col_floor_cap[pixx])
                  col_floor_cap[pixx] = (short)col_ytop;
               if(col_ytop > col_uncov_top)
                  col_uncov_top = col_ytop;
               if(col_ytop > col_ybot)
               {
                  wallheight[pixx] = wh_exit;
                  return true;
               }
               PushColPortalClip(pixx, wh_exit, col_ytop, col_ybot + 1);
            }
         }
         t_min = exit_t + 1e-4;
         continue;
      }

      if(t_min < 0.0)
      {
         if(is_vault_qcol)
            DrawArchVault(tx, ty, ent_x, ent_y, ox, oy);
         else
            DrawArchVault(rtx, rty, rx, ry, ox, oy);
      }
      xintercept = ox;
      yintercept = oy;
      wh = CalcHeight();
      xintercept = save_x;
      yintercept = save_y;
      if(wh <= 0) wh = 800;

      if(eff_bot >= eff_top)
      {
         t_min = exit_t + 1e-4;
         continue;
      }

      dbg = (sp == CELL_QUARTERCOL || sp == CELL_OPEN_PILLAR || (sp == CELL_CONCAVE32 && bl > 0)) ? DBG_EDGE_CURVE : (is_vert ? DBG_WALL_E : DBG_WALL_N);

      if(!is_vault_qcol && eff_bot <= cur_floorz && eff_top >= ceil_cap && !cur_ceil_sky)
      {
         wallheight[pixx] = wh;
         col_dark_room = IsCellDark(tx, ty);
         col_blend_level = bl;
         if(bl > 0)
            col_blend_tex = Pages + (opic << 12) + ((tc & 63) << 6);
         col_dbg_face = dbg;
         DrawWallSlice(pixx, cur_floorz, eff_top, wh, Pages + (wpic << 12) + ((tc & 63) << 6), col_ytop, col_ybot);
         col_dbg_face = -1;
         col_blend_level = 0;
         col_blend_tex = NULL;
         col_dark_room = false;
         return true;
      }

      if(is_vault_qcol)
      {
         if(eff_top > cur_floorz)
         {
            int y_ceil_q = horiz_y - (int)(((long)(cur_ceilz - cur_viewz) * (long)wh) / 256L);
            int y_front = horiz_y - (int)(((long)(eff_top - cur_viewz) * (long)wh) / 256L);
            if(y_ceil_q > col_ytop)
            {
               col_ytop = (y_ceil_q <= col_ybot + 1) ? y_ceil_q : (col_ybot + 1);
               if(col_ytop > (int)col_floor_cap[pixx])
                  col_floor_cap[pixx] = (short)col_ytop;
            }
            if(col_ytop < y_front)
            {
               int y_q0 = col_ytop;
               int fog_q = CalcFogShadeLevel(wh);
               SetVaultBandLight(tx, ty, ox >> 10, oy >> 10, ox >> 10, oy >> 10, 0, fog_q);
               DrawVaultSpan(y_front, wpic, tc, tc, cur_ceilz, eff_top, IsCellDark(tx, ty), fog_q);
               if(col_ytop > y_q0)
                  PushColSolidOcc(pixx, wh, y_q0, col_ytop);
            }
            wallheight[pixx] = wh;
            col_dark_room = IsCellDark(tx, ty);
            col_blend_level = bl;
            if(bl > 0)
               col_blend_tex = Pages + (opic << 12) + ((tc & 63) << 6);
            col_skip_ceil_span = true;
            col_dbg_face = DBG_EDGE_CURVE;
            DrawWallSlice(pixx, cur_floorz, eff_top, wh, Pages + (wpic << 12) + ((tc & 63) << 6), col_ytop, col_ybot);
            col_dbg_face = -1;
            col_skip_ceil_span = false;
            col_blend_level = 0;
            col_blend_tex = NULL;
            col_dark_room = false;
            if(opt_floors && y_front <= col_uncov_bot)
            {
               int bot_beg = (y_front > span_half_h) ? y_front : span_half_h;
               if(bot_beg <= col_uncov_bot)
                  PushUncovFloorSpan(pixx, bot_beg, col_uncov_bot, cur_floorz);
            }
            if(y_front - 1 < col_ybot)
            {
               col_ybot = y_front - 1;
               if(col_ybot + 1 < (int)col_ceil_cap[pixx])
                  col_ceil_cap[pixx] = (short)(col_ybot + 1);
            }
            if(opt_floors && y_front - 1 < col_uncov_bot)
               col_uncov_bot = y_front - 1;
            return true;
         }
      }
      else if(is_hanging || (is_offset32 && cur_viewz < eff_bot))
      {
         RenderHangingWallSliceWithBotCap(ex, ey, wh, wpic, opic, tc, bl,
                                          eff_bot, eff_top, IsCellDark(tx, ty), dbg);
         if(col_ytop > col_ybot)
            return true;
      }
      else
      {
         RenderShortWallSliceWithTopCap(ex, ey, wh, wpic, opic, tc, bl,
                                        eff_bot, eff_top, IsCellDark(tx, ty), dbg);
         if(col_ytop > col_ybot)
            return true;
      }
      t_min = exit_t + 1e-4;
   }
}

static void ApplyEdgeControlVert(int tx, int ty, int wx, int wy);
static void ApplyEdgeControlHoriz(int tx, int ty, int wx, int wy);
static void ApplyBisectorWallTex(int tx, int ty, long adj_x, long adj_y, boolean was_vert, int *wallpic, int *other_pic, int *tex_col);

static boolean CheckShortSolidTile(int tx, int ty, long ox, long oy, double rdx, double rdy, boolean is_vert, byte tile_val)
{
   long save_x = xintercept, save_y = yintercept;
   short top_z = tileheight[tx][ty].sp_topz;
   double x0 = (double)((long)tx << TILESHIFT);
   double y0 = (double)((long)ty << TILESHIFT);
   double sx = (double)ox, sy = (double)oy;
   double tx_e = (rdx > 0.0) ? ((x0 + 65536.0 - sx) / rdx) : ((rdx < 0.0) ? ((x0 - sx) / rdx) : 1e30);
   double ty_e = (rdy > 0.0) ? ((y0 + 65536.0 - sy) / rdy) : ((rdy < 0.0) ? ((y0 - sy) / rdy) : 1e30);
   double exit_t = (tx_e < ty_e) ? tx_e : ty_e;
   long adj_ox = ox, adj_oy = oy, ex, ey;
   int pw, wpic, opic, tc, tex_col, bl = 0, wh;
   int ptx = is_vert ? (tx - xtilestep) : tx;
   int pty = is_vert ? ty : (ty - ytilestep);
   byte dbg = is_vert ? DBG_WALL_E : DBG_WALL_N;

   if(!opt_high_ceil || top_z >= cur_ceilz || top_z <= cur_floorz ||
      IsBevelCell(tileheight[tx][ty].special))
      return false;

   spotvis[tx][ty] = 1;
   AM_MarkExploredBits(tx, ty, is_vert ? ((xtilestep == 1) ? EXP_W : EXP_E) : ((ytilestep == 1) ? EXP_N : EXP_S));

   pw = PlainWallTile(GetCellWallIdx(tx, ty, (word)(tile_val & 63)));
   if(pw <= 0) pw = 1;
   wpic = is_vert ? vertwall[pw] : horizwall[pw];
   opic = is_vert ? horizwall[pw] : vertwall[pw];
   tc = is_vert ? (int)(((oy - (long)y0) >> 10) & 63) : (int)(((ox - (long)x0) >> 10) & 63);
   if(is_vert ? (xtilestep == -1) : (ytilestep != -1))
      tc = 63 - tc;
   tex_col = tc << 6;

   if(opt_edge_control)
   {
      xintercept = ox;
      yintercept = oy;
      if(is_vert) ApplyEdgeControlVert(ptx, pty, tx, ty);
      else        ApplyEdgeControlHoriz(ptx, pty, tx, ty);
      adj_ox = xintercept;
      adj_oy = yintercept;
      col_blend_level = 0;
      col_blend_tex = NULL;
      ApplyBisectorWallTex(ptx, pty, adj_ox, adj_oy, is_vert, &wpic, &opic, &tex_col);
      bl = col_blend_level;
      col_blend_level = 0;
      col_blend_tex = NULL;
      tc = (tex_col >> 6) & 63;
      if(adj_ox != ox || adj_oy != oy || bl > 0)
         dbg = DBG_EDGE_CURVE;
   }

   if(tileheight[tx][ty].special == CELL_PILLAR)
   {
      double ccx = x0 + 32768.0, ccy = y0 + 32768.0;
      double px = sx - ccx, py = sy - ccy;
      double a = rdx * rdx + rdy * rdy;
      double b = px * rdx + py * rdy;
      double cc = px * px + py * py - 32768.0 * 32768.0;
      double disc = b * b - a * cc;
      if(a > 0.0 && disc >= 0.0)
      {
         double tc2 = (-b + sqrt(disc)) / a;
         if(tc2 > 0.0) exit_t = tc2;
      }
   }
   if(exit_t < 0.0) exit_t = 0.0;
   ex = (long)(sx + exit_t * rdx);
   ey = (long)(sy + exit_t * rdy);

   xintercept = adj_ox;
   yintercept = adj_oy;
   wh = CalcHeight();
   xintercept = save_x;
   yintercept = save_y;
   if(wh <= 0) wh = 800;

   RenderShortWallSliceWithTopCap(ex, ey, wh, wpic, opic, tc, bl,
                                  cur_floorz, top_z, IsCellDark(tx, ty), dbg);
   return (col_ytop > col_ybot);
}

static boolean Bevel90RayTest(int wx, int wy, byte corner, long hitx, long hity, long *outx, long *outy)
{
   PROF_SCOPE(PROF_BEVEL90);
   if(!no_fpu)
   {
      double x0 = (double)((long)wx << TILESHIFT);
      double y0 = (double)((long)wy << TILESHIFT);
      double q = (tileheight[wx][wy].special == CELL_BEVEL50) ? 32768.0 : 16384.0;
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
   else
   {
      long x0 = (long)wx << TILESHIFT;
      long y0 = (long)wy << TILESHIFT;
      long q = (tileheight[wx][wy].special == CELL_BEVEL50) ? 32768L : 16384L;
      long full = 65536L;
      long rx = hitx - x0;
      long ry = hity - y0;
      long vx = hitx - viewx;
      long vy = hity - viewy;
      long ax, ay, rhs, denom, rhs_diff, nx, ny;
      long xmin, xmax, ymin, ymax;

      if(corner == FILLET_NW)      { ax = 1;  ay = 1;  rhs = q;              xmin = 0;        xmax = q;    ymin = 0;        ymax = q; }
      else if(corner == FILLET_NE) { ax = 1;  ay = -1; rhs = full - q;       xmin = full - q; xmax = full; ymin = 0;        ymax = q; }
      else if(corner == FILLET_SW) { ax = -1; ay = 1;  rhs = full - q;       xmin = 0;        xmax = q;    ymin = full - q; ymax = full; }
      else                         { ax = 1;  ay = 1;  rhs = 2 * full - q;   xmin = full - q; xmax = full; ymin = full - q; ymax = full; }

      denom = ax * vx + ay * vy;
      rhs_diff = rhs - (ax * rx + ay * ry);
      if(corner == FILLET_NW)
      {
         if(denom <= 0) return false;
         if(rhs_diff < -(denom / 10000L)) return false;
      }
      else
      {
         if(denom >= 0) return false;
         if(rhs_diff > -(denom / 10000L)) return false;
      }

      if((corner == FILLET_NW && rhs_diff < 0) || (corner != FILLET_NW && rhs_diff > 0))
      {
         nx = rx;
         ny = ry;
      }
      else
      {
         nx = rx + (long)(((__int64)rhs_diff * vx) / denom);
         ny = ry + (long)(((__int64)rhs_diff * vy) / denom);
      }
      if(nx < xmin - 1 || nx > xmax + 1 || ny < ymin - 1 || ny > ymax + 1)
         return false;

      if(nx < xmin) nx = xmin;
      if(nx > xmax) nx = xmax;
      ny = (rhs - ax * nx) * ay;
      *outx = x0 + nx;
      *outy = y0 + ny;
      return true;
   }
}

static int CalcBevelTexCol(int wx, int wy, byte corner, long ox, long oy)
{
   long rx = ox - ((long)wx << TILESHIFT);
   long ry = oy - ((long)wy << TILESHIFT);
   long ax = (corner == FILLET_NE || corner == FILLET_SE) ? (65536L - rx) : rx;
   long ay = (corner == FILLET_SW || corner == FILLET_SE) ? (65536L - ry) : ry;
   long s = (corner == FILLET_NE || corner == FILLET_SW) ? (ax - ay) : (ay - ax);
   int tc = 32 + (int)((s * 181L) >> 18);
   if(tc < 0) tc = 0; else if(tc > 63) tc = 63;
   return tc;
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

static boolean HandleLoweredBevel90(int wx, int wy, int prev_tx, int prev_ty,
                                    long prev_rx, long prev_ry,
                                    long bnd_x, long bnd_y,
                                    byte corner, boolean is_vert, byte tile_val,
                                    double rdx, double rdy)
{
   short b_top = tileheight[wx][wy].sp_topz;
   int pw, wpic, opic, tc_bnd, wh_bnd;
   long ox, oy, back_x, back_y;
   boolean hit_bev;
   int wh_back, y_front, y_back;
   short upper_bot;

   DrawArchVault(prev_tx, prev_ty, prev_rx, prev_ry, bnd_x, bnd_y);
   AM_MarkExploredBits(wx, wy, is_vert ? ((xtilestep == 1) ? EXP_W : EXP_E) : ((ytilestep == 1) ? EXP_N : EXP_S));

   pw = PlainWallTile(GetCellWallIdx(wx, wy, (word)(tile_val & 63)));
   if(pw <= 0) pw = 1;
   wpic = is_vert ? vertwall[pw] : horizwall[pw];
   opic = is_vert ? horizwall[pw] : vertwall[pw];
   tc_bnd = is_vert ? (int)(((bnd_y - ((long)wy << TILESHIFT)) >> 10) & 63)
                    : (int)(((bnd_x - ((long)wx << TILESHIFT)) >> 10) & 63);
   if(is_vert ? (xtilestep == -1) : (ytilestep == 1))
      tc_bnd = 63 - tc_bnd;
   wh_bnd = CalcHeightAtPoint(bnd_x, bnd_y);
   upper_bot = (b_top > cur_floorz) ? b_top : cur_floorz;

   col_dark_room = IsCellDark(wx, wy);
   col_skip_floor_span = true;
   col_dbg_face = is_vert ? ((xtilestep == -1) ? DBG_WALL_E : DBG_WALL_W)
                          : ((ytilestep == -1) ? DBG_WALL_S : DBG_WALL_N);
   DrawWallSliceWithUpper(pixx, upper_bot, cur_ceilz, wh_bnd, wpic, tc_bnd << 6, -1, cur_floorz, col_ytop, col_ybot);
   col_dbg_face = -1;
   col_skip_floor_span = false;
   col_dark_room = false;

   y_front = horiz_y - (int)(((long)(upper_bot - cur_viewz) * (long)wh_bnd) / 256L);
   if(y_front > col_ytop)
   {
      col_ytop = (y_front <= col_ybot + 1) ? y_front : (col_ybot + 1);
      if(col_ytop > (int)col_floor_cap[pixx])
         col_floor_cap[pixx] = (short)col_ytop;
      if(col_ytop > col_uncov_top)
         col_uncov_top = col_ytop;
      if(col_ytop <= col_ybot)
         PushColPortalClip(pixx, wh_bnd, col_ytop, col_ybot + 1);
   }
   if(col_ytop > col_ybot || b_top <= cur_floorz)
   {
      if(col_ytop > col_ybot)
         wallheight[pixx] = wh_bnd;
      return true;
   }

   hit_bev = Bevel90RayTest(wx, wy, corner, bnd_x, bnd_y, &ox, &oy);
   if(hit_bev)
   {
      AM_MarkExploredBits(wx, wy, EXP_FEATURE);
      back_x = ox;
      back_y = oy;
   }
   else
   {
      double x0 = (double)((long)wx << TILESHIFT);
      double y0 = (double)((long)wy << TILESHIFT);
      double sx = (double)bnd_x, sy = (double)bnd_y;
      double tx_e = (rdx > 0.0) ? ((x0 + 65536.0 - sx) / rdx) : ((rdx < 0.0) ? ((x0 - sx) / rdx) : 1e30);
      double ty_e = (rdy > 0.0) ? ((y0 + 65536.0 - sy) / rdy) : ((rdy < 0.0) ? ((y0 - sy) / rdy) : 1e30);
      double exit_t = (tx_e < ty_e) ? tx_e : ty_e;
      if(exit_t < 0.0) exit_t = 0.0;
      back_x = (long)(sx + exit_t * rdx);
      back_y = (long)(sy + exit_t * rdy);
   }

   if(cur_viewz < b_top)
   {
      wh_back = CalcHeightAtPoint(back_x, back_y);
      y_back = horiz_y - (int)(((long)(b_top - cur_viewz) * (long)wh_back) / 256L);
      if(y_back > col_ytop)
      {
         int top_end = (y_back - 1 < col_ybot) ? (y_back - 1) : col_ybot;
         if(opt_floors && col_ytop <= top_end)
            PushUncovCeilSpan(pixx, col_ytop, top_end, b_top);
         col_ytop = (y_back <= col_ybot + 1) ? y_back : (col_ybot + 1);
         if(col_ytop > (int)col_floor_cap[pixx])
            col_floor_cap[pixx] = (short)col_ytop;
         if(col_ytop > col_uncov_top)
            col_uncov_top = col_ytop;
         if(col_ytop > col_ybot)
         {
            wallheight[pixx] = wh_back;
            return true;
         }
         PushColPortalClip(pixx, wh_back, col_ytop, col_ybot + 1);
      }
   }

   if(!hit_bev)
      return false;

   {
      int btc = CalcBevelTexCol(wx, wy, corner, ox, oy);
      int wh_bev = CalcHeightAtPoint(ox, oy);
      wallheight[pixx] = wh_bev;
      col_dark_room = IsCellDark(wx, wy);
      col_blend_level = 4;
      col_blend_tex = Pages + (opic << 12) + (btc << 6);
      col_dbg_face = DBG_EDGE_CURVE;
      DrawWallSlice(pixx, cur_floorz, b_top, wh_bev, Pages + (wpic << 12) + (btc << 6), col_ytop, col_ybot);
      col_dbg_face = -1;
      col_blend_level = 0;
      col_blend_tex = NULL;
      col_dark_room = false;
   }
   return true;
}

static boolean BevelCurveRayTest(int wx, int wy, long ent_x, long ent_y,
                                 double rdx, double rdy, byte tile_val,
                                 long *outx, long *outy, long *out_ex, long *out_ey,
                                 int *out_tc, int *out_wpic, int *out_opic,
                                 boolean *out_vert, int *out_bl, boolean *out_is_arc)
{
   byte mask = tilefillet[wx][wy];
   double x0 = (double)((long)wx << TILESHIFT), y0 = (double)((long)wy << TILESHIFT);
   double cx = x0 + 32768.0, cy = y0 + 32768.0;
   double sx = (double)ent_x, sy = (double)ent_y;
   double a = rdx * rdx + rdy * rdy;
   r_interval_t iv[6];
   int cnt = 0, c, k, pw;
   double tx0, tx1, ty0, ty1, t_xmin, t_xmax, t_ymin, t_ymax, t_b0, t_b1;
   double px, py, b, cc, disc, ent_t, best_exit, ix, iy;
   boolean is_arc, b_vert;
   int vp, hp;

   if(a <= 0.0)
      return false;

   if(rdx != 0.0)
   {
      tx0 = (x0 - sx) / rdx; tx1 = (x0 + 65536.0 - sx) / rdx;
      if(tx0 < tx1) { t_xmin = tx0; t_xmax = tx1; } else { t_xmin = tx1; t_xmax = tx0; }
   }
   else
   {
      if(sx < x0 - 0.5 || sx > x0 + 65536.5) return false;
      t_xmin = -1e30; t_xmax = 1e30;
   }
   if(rdy != 0.0)
   {
      ty0 = (y0 - sy) / rdy; ty1 = (y0 + 65536.0 - sy) / rdy;
      if(ty0 < ty1) { t_ymin = ty0; t_ymax = ty1; } else { t_ymin = ty1; t_ymax = ty0; }
   }
   else
   {
      if(sy < y0 - 0.5 || sy > y0 + 65536.5) return false;
      t_ymin = -1e30; t_ymax = 1e30;
   }
   t_b0 = (t_xmin > t_ymin) ? t_xmin : t_ymin;
   t_b1 = (t_xmax < t_ymax) ? t_xmax : t_ymax;
   if(t_b0 < 0.0) t_b0 = 0.0;
   if(t_b1 <= t_b0 + 1e-5)
      return false;

   px = sx - cx; py = sy - cy;
   b = px * rdx + py * rdy;
   cc = px * px + py * py - 32768.0 * 32768.0;
   disc = b * b - a * cc;
   if(disc >= 0.0)
   {
      double sq = sqrt(disc);
      double td0 = (-b - sq) / a;
      double td1 = (-b + sq) / a;
      double ta = (td0 > t_b0) ? td0 : t_b0;
      double tb = (td1 < t_b1) ? td1 : t_b1;
      if(tb > ta + 1e-5 && tb > 1e-4)
      {
         iv[cnt].ta = ta; iv[cnt].tb = tb;
         iv[cnt].c = 0; iv[cnt].is_arc = (td0 > t_b0 + 1e-4);
         iv[cnt].b_vert = (t_xmin >= t_ymin);
         cnt++;
      }
   }

   for(c = 0; c < 4; c++)
   {
      double qx0, qx1, qy0, qy1, qtx0, qtx1, qt_xmin, qt_xmax, qty0, qty1, qt_ymin, qt_ymax, qtb0, qtb1;
      if(mask & (1 << c))
         continue;
      qx0 = (c == 0 || c == 2) ? x0 : (x0 + 32768.0);
      qx1 = qx0 + 32768.0;
      qy0 = (c == 0 || c == 1) ? y0 : (y0 + 32768.0);
      qy1 = qy0 + 32768.0;
      if(rdx != 0.0)
      {
         qtx0 = (qx0 - sx) / rdx; qtx1 = (qx1 - sx) / rdx;
         if(qtx0 < qtx1) { qt_xmin = qtx0; qt_xmax = qtx1; } else { qt_xmin = qtx1; qt_xmax = qtx0; }
      }
      else
      {
         if(sx < qx0 - 0.5 || sx > qx1 + 0.5) continue;
         qt_xmin = -1e30; qt_xmax = 1e30;
      }
      if(rdy != 0.0)
      {
         qty0 = (qy0 - sy) / rdy; qty1 = (qy1 - sy) / rdy;
         if(qty0 < qty1) { qt_ymin = qty0; qt_ymax = qty1; } else { qt_ymin = qty1; qt_ymax = qty0; }
      }
      else
      {
         if(sy < qy0 - 0.5 || sy > qy1 + 0.5) continue;
         qt_ymin = -1e30; qt_ymax = 1e30;
      }
      qtb0 = (qt_xmin > qt_ymin) ? qt_xmin : qt_ymin;
      qtb1 = (qt_xmax < qt_ymax) ? qt_xmax : qt_ymax;
      if(qtb0 < 0.0) qtb0 = 0.0;
      if(qtb1 > qtb0 + 1e-5 && qtb1 > 1e-4 && cnt < 6)
      {
         iv[cnt].ta = qtb0; iv[cnt].tb = qtb1;
         iv[cnt].c = c; iv[cnt].is_arc = false; iv[cnt].b_vert = (qt_xmin >= qt_ymin);
         cnt++;
      }
   }
   if(cnt == 0)
      return false;

   SortIntervals(iv, cnt);
   ent_t = iv[0].ta;
   best_exit = iv[0].tb;
   is_arc = iv[0].is_arc;
   b_vert = iv[0].b_vert;
   for(k = 1; k < cnt; k++)
   {
      if(iv[k].ta <= best_exit + 1e-3 && iv[k].tb > best_exit)
         best_exit = iv[k].tb;
   }

   ix = sx + ent_t * rdx;
   iy = sy + ent_t * rdy;
   *outx = (long)ix;
   *outy = (long)iy;
   *out_ex = (long)(sx + best_exit * rdx);
   *out_ey = (long)(sy + best_exit * rdy);
   *out_is_arc = is_arc;

   pw = PlainWallTile(GetCellWallIdx(wx, wy, (word)(tile_val & 63)));
   if(pw <= 0) pw = 1;
   vp = vertwall[pw];
   hp = horizwall[pw];

   if(is_arc)
   {
      double dx = ix - cx, dy = iy - cy;
      double adx = fabs(dx), ady = fabs(dy);
      double ang = atan2(dy, dx) + 3.1415926535897932;
      double ratio;
      int t = ((int)((ang / 6.2831853071795865) * 256.0) + 32) & 63;
      int bl;
      if(adx >= ady) { *out_vert = true;  *out_wpic = vp; *out_opic = hp; ratio = (adx > 0.0) ? (ady / adx) : 0.0; }
      else           { *out_vert = false; *out_wpic = hp; *out_opic = vp; ratio = (ady > 0.0) ? (adx / ady) : 0.0; }
      bl = (int)(ratio * 4.0 + 0.5);
      if(bl > 4) bl = 4;
      *out_bl = bl;
      *out_tc = t;
   }
   else
   {
      *out_bl = 0;
      *out_vert = b_vert;
      if(b_vert)
      {
         int tcu = ((int)((iy - y0) / 1024.0)) & 63;
         *out_wpic = vp; *out_opic = hp;
         *out_tc = (rdx < 0.0) ? (63 - tcu) : tcu;
      }
      else
      {
         int tcu = ((int)((ix - x0) / 1024.0)) & 63;
         *out_wpic = hp; *out_opic = vp;
         *out_tc = (rdy < 0.0) ? (63 - tcu) : tcu;
      }
   }
   return true;
}

static int HandleBevelCurveHit(int wx, int wy, long ent_x, long ent_y,
                               double rdx, double rdy, byte tile_val,
                               int prev_tx, int prev_ty, long prev_rx, long prev_ry)
{
   long ox, oy, ex, ey, save_x, save_y;
   int tc, wpic, opic, bl, wh;
   boolean is_vert, is_arc;
   short top_z = opt_high_ceil ? tileheight[wx][wy].sp_topz : TILE_UNIT_HEIGHT;

   if(!BevelCurveRayTest(wx, wy, ent_x, ent_y, rdx, rdy, tile_val,
                         &ox, &oy, &ex, &ey, &tc, &wpic, &opic, &is_vert, &bl, &is_arc))
      return -1;

   spotvis[wx][wy] = 1;
   AM_MarkExploredBits(wx, wy, is_arc ? EXP_FEATURE
                                      : (is_vert ? ((ox < (((long)wx << TILESHIFT) + 0x8000L)) ? EXP_W : EXP_E)
                                                 : ((oy < (((long)wy << TILESHIFT) + 0x8000L)) ? EXP_N : EXP_S)));
   if(!is_arc && (!opt_high_ceil || top_z >= cur_ceilz))
      return 0;

   DrawArchVault(prev_tx, prev_ty, prev_rx, prev_ry, ox, oy);
   if(opt_high_ceil && top_z <= cur_floorz)
      return -1;

   save_x = xintercept; save_y = yintercept;
   xintercept = ox; yintercept = oy;
   wh = CalcHeight();
   xintercept = save_x; yintercept = save_y;
   if(wh <= 0) wh = 800;

   if(opt_high_ceil && top_z < cur_ceilz)
   {
      RenderShortWallSliceWithTopCap(ex, ey, wh, wpic, opic, tc, bl,
                                     cur_floorz, top_z, IsCellDark(wx, wy),
                                     is_arc ? DBG_EDGE_CURVE : (is_vert ? DBG_WALL_E : DBG_WALL_N));
      return (col_ytop <= col_ybot) ? -1 : 1;
   }

   wallheight[pixx] = wh;
   col_dark_room = IsCellDark(wx, wy);
   col_blend_level = bl;
   if(bl > 0)
      col_blend_tex = Pages + (opic << 12) + ((tc & 63) << 6);
   col_dbg_face = is_arc ? DBG_EDGE_CURVE : (is_vert ? DBG_WALL_E : DBG_WALL_N);
   SetColExactHit(ox, oy, 0, 0);
   if(col_br_cnt == 0 && col_clip_cnt[pixx] == 0 && col_socc_cnt[pixx] == 0 &&
      col_topdoor_wh[pixx] == 0 && col_botdoor_wh[pixx] == 0)
      last_col_half_ok = true;
   DrawWallSliceWithUpper(pixx, cur_floorz, cur_ceilz, wh, wpic, ((tc & 63) << 6), (bl > 0) ? opic : -1, cur_floorz, col_ytop, col_ybot);
   col_exact_hit_active = false;
   col_dbg_face = -1;
   col_blend_level = 0;
   col_blend_tex = NULL;
   col_dark_room = false;
   return 1;
}

static boolean PillarRayTest(int wx, int wy, long hitx, long hity, long *outx, long *outy)
{
   long cx = ((long)wx << TILESHIFT) + 0x8000L;
   long cy = ((long)wy << TILESHIFT) + 0x8000L;
   PROF_SCOPE(PROF_PILLAR_RAY);

   if(!no_fpu)
   {
      double R = 32768.0;
      double vx = (double)(hitx - viewx);
      double vy = (double)(hity - viewy);
      double px = (double)(viewx - cx);
      double py = (double)(viewy - cy);
      double a = vx * vx + vy * vy;
      double b = px * vx + py * vy;
      double c = px * px + py * py - R * R;
      double disc, u;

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
   else
   {
      long orig_vx = hitx - viewx;
      long orig_vy = hity - viewy;
      long vx = orig_vx >> 7;
      long vy = orig_vy >> 7;
      long px = (viewx - cx) >> 7;
      long py = (viewy - cy) >> 7;
      __int64 a = (__int64)vx * vx + (__int64)vy * vy;
      __int64 b = (__int64)px * vx + (__int64)py * vy;
      __int64 c = (__int64)px * px + (__int64)py * py - (256L * 256L);
      __int64 disc, sq, num;

      if(c <= 0)
      {
         *outx = hitx;
         *outy = hity;
         return true;
      }
      if(a <= 0)
         return false;
      disc = b * b - a * c;
      if(disc < 0)
         return false;
      sq = (__int64)isqrt64((unsigned __int64)disc);
      num = -b - sq;
      if(num < 0)
         return false;
      *outx = viewx + (long)((num * orig_vx) / a);
      *outy = viewy + (long)((num * orig_vy) / a);
      return true;
   }
}

static boolean IsDiag45EnterOpenVert(int tx, int ty, int step_x)
{
   byte f = tilefillet[tx][ty];
   return (step_x == 1) ? ((f & (FILLET_NE | FILLET_SE)) != 0)
                        : ((f & (FILLET_NW | FILLET_SW)) != 0);
}

static boolean IsDiag45EnterOpenHoriz(int tx, int ty, int step_y)
{
   byte f = tilefillet[tx][ty];
   return (step_y == 1) ? ((f & (FILLET_SW | FILLET_SE)) != 0)
                        : ((f & (FILLET_NW | FILLET_NE)) != 0);
}

static boolean IsNicheEnterOpenVert(int tx, int ty, int step_x)
{
   int dir = (tileheight[tx][ty].flags & TH_DIR_MASK) >> 1;
   return (step_x == 1) ? (dir == 3) : (dir == 1);
}

static boolean IsNicheEnterOpenHoriz(int tx, int ty, int step_y)
{
   int dir = (tileheight[tx][ty].flags & TH_DIR_MASK) >> 1;
   return (step_y == 1) ? (dir == 0) : (dir == 2);
}

/* True when crossing from an open-half CELL_WALL_NICHE laterally into an adjacent same-facing open half. */
static boolean IsNicheLateralCross(int prev_tx, int prev_ty, int nx, int ny, long bx, long by)
{
   byte dmask;
   int dir;
   long lx, ly;
   if(prev_tx < 0 || prev_tx >= mapwidth || prev_ty < 0 || prev_ty >= mapheight)
      return false;
   if(nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
      return false;
   if(tileheight[prev_tx][prev_ty].special != CELL_WALL_NICHE ||
      tileheight[nx][ny].special != CELL_WALL_NICHE)
      return false;
   dmask = tileheight[nx][ny].flags & TH_DIR_MASK;
   if((tileheight[prev_tx][prev_ty].flags & TH_DIR_MASK) != dmask)
      return false;
   dir = dmask >> 1;
   lx = bx - ((long)nx << TILESHIFT);
   ly = by - ((long)ny << TILESHIFT);
   if(dir == 0) return (prev_ty == ny && ly < 0x8000L);
   if(dir == 2) return (prev_ty == ny && ly >= 0x8000L);
   if(dir == 1) return (prev_tx == nx && lx >= 0x8000L);
   return (prev_tx == nx && lx < 0x8000L);
}

static boolean Diag45RayTestDir(int wx, int wy, byte corner, long hitx, long hity,
                                double vx, double vy, long *outx, long *outy, int *out_texcol)
{
   double x0 = (double)((long)wx << TILESHIFT);
   double y0 = (double)((long)wy << TILESHIFT);
   double rx = (double)hitx - x0;
   double ry = (double)hity - y0;
   double ax, ay, rhs, denom, u, nx, ny;
   int tc;

   if(corner == FILLET_NW)      { ax =  1.0; ay =  1.0; rhs =  65536.0; }
   else if(corner == FILLET_NE) { ax = -1.0; ay =  1.0; rhs =      0.0; }
   else if(corner == FILLET_SW) { ax =  1.0; ay = -1.0; rhs =      0.0; }
   else                         { ax = -1.0; ay = -1.0; rhs = -65536.0; }

   denom = ax * vx + ay * vy;
   if(denom >= -1e-6)
      return false;

   u = (rhs - (ax * rx + ay * ry)) / denom;
   if(u < -0.0005)
      return false;
   if(u < 0.0)
      u = 0.0;

   nx = rx + u * vx;
   ny = ry + u * vy;
   if(nx < -1.0 || nx > 65537.0 || ny < -1.0 || ny > 65537.0)
      return false;

   if(nx < 0.0) nx = 0.0; else if(nx > 65536.0) nx = 65536.0;
   if(ny < 0.0) ny = 0.0; else if(ny > 65536.0) ny = 65536.0;

   tc = (int)(((long)nx) >> 10);
   if(tc < 0) tc = 0; else if(tc > 63) tc = 63;
   if(corner == FILLET_SE || corner == FILLET_SW)
      tc = 63 - tc;

   *out_texcol = tc;
   *outx = (long)(x0 + nx);
   *outy = (long)(y0 + ny);
   return true;
}

static void DrawDiag45Slice(int tx, int ty, long hit_x, long hit_y, int tex_col, byte wtile)
{
   long old_x = xintercept, old_y = yintercept;
   int w = wtile & 63;
   int wh, vpic, hpic, tex_off;
   short wall_top;

   xintercept = hit_x;
   yintercept = hit_y;
   wh = CalcHeight();
   xintercept = old_x;
   yintercept = old_y;
   wallheight[pixx] = wh;

   vpic = vertwall[w ? w : 1];
   hpic = horizwall[w ? w : 1];
   tex_off = (tex_col & 63) << 6;
   wall_top = cur_ceilz;

   col_dark_room = IsCellDark(tx, ty);
   col_blend_level = 4;
   col_blend_tex = Pages + (hpic << 12) + tex_off;
   col_dbg_face = DBG_EDGE_CURVE;
   if(col_br_cnt == 0 && col_clip_cnt[pixx] == 0 && col_socc_cnt[pixx] == 0 &&
      col_topdoor_wh[pixx] == 0 && col_botdoor_wh[pixx] == 0)
      last_col_half_ok = true;
   DrawWallSliceWithUpper(pixx, cur_floorz, wall_top, wh, vpic, tex_off, hpic, cur_floorz, col_ytop, col_ybot);
   col_dbg_face = -1;
   col_blend_level = 0;
   col_blend_tex = NULL;
   col_dark_room = false;
}

static void DrawNicheBackSlice(int tx, int ty, boolean is_vert)
{
   int wh, w, wallpic, texture;
   short wall_top;

   wh = CalcHeight();
   wallheight[pixx] = wh;
   w = GetCellWallIdx(tx, ty, 0);
   if(w == 0 || tilemap[tx][ty] == 64)
      w = tileheight[tx][ty].archtex ? tileheight[tx][ty].archtex : 1;

   if(is_vert)
   {
      wallpic = vertwall[w];
      texture = ((yintercept + texdelta) >> 4) & 0xfc0;
      if(xtilestep == -1)
         texture = 0xfc0 - texture;
   }
   else
   {
      wallpic = horizwall[w];
      texture = ((xintercept + texdelta) >> 4) & 0xfc0;
      if(ytilestep == -1)
         texture = 0xfc0 - texture;
   }

   wall_top = cur_ceilz;
   if(opt_arc && opt_high_ceil && (tileheight[tx][ty].flags & TH_ARCH_CUTOUT))
   {
      int u = (int)((is_vert ? ((yintercept + texdelta) >> 10) : ((xintercept + texdelta) >> 10)) & 63);
      wall_top = cur_ceilz + NicheArchOffset(tx, ty, u);
   }

   col_dark_room = IsCellDark(tx, ty);
   col_dbg_face = is_vert ? ((xtilestep == -1) ? DBG_WALL_E : DBG_WALL_W)
                          : ((ytilestep == -1) ? DBG_WALL_S : DBG_WALL_N);
   DrawWallSliceWithUpper(pixx, cur_floorz, wall_top, wh, wallpic, texture, -1, cur_floorz, col_ytop, col_ybot);
   col_dbg_face = -1;
   col_dark_room = false;
}

/* Intersect lateral niche mid-plane inside (nx, ny); returns false if ray exits tile first. */
static boolean NicheLateralBackHit(int nx, int ny, boolean is_vert_entry,
                                   long ray_x, long ray_y, long xstep, long ystep,
                                   int xtilestep, int ytilestep,
                                   long *out_x, long *out_y)
{
   int ndir = (tileheight[nx][ny].flags & TH_DIR_MASK) >> 1;
   long ay = (ystep < 0) ? -ystep : ystep;
   double rdx = (ay <= 65536L) ? (double)xtilestep * 65536.0 : (double)xstep;
   double rdy = (ay <= 65536L) ? (double)ystep : (double)ytilestep * 65536.0;
   double t, hit_f, dmin, dmax;
   long mid, hit_c, min_c, max_c;
   int par_step;

   if(is_vert_entry)
   {
      if(!((ndir == 0 && ystep > 0) || (ndir == 2 && ystep < 0)))
         return false;
      mid = ((long)ny << TILESHIFT) | 0x8000L;
      t = (double)(mid - ray_y) / rdy;
      hit_f = (double)ray_x + t * rdx;
      min_c = (long)nx << TILESHIFT;
      par_step = xtilestep;
   }
   else
   {
      if(!((ndir == 3 && xstep > 0) || (ndir == 1 && xstep < 0)))
         return false;
      mid = ((long)nx << TILESHIFT) | 0x8000L;
      t = (double)(mid - ray_x) / rdx;
      hit_f = (double)ray_y + t * rdy;
      min_c = (long)ny << TILESHIFT;
      par_step = ytilestep;
   }
   max_c = min_c + 65535L;
   dmin = (double)min_c;
   dmax = (double)max_c;
   if(hit_f < dmin - 2.5 || hit_f > dmax + 2.5)
      return false;
   hit_c = FastRoundDouble(hit_f);
   if(hit_c < min_c)
   {
      if(par_step == 1 && min_c - hit_c <= 2) hit_c = min_c;
      else return false;
   }
   if(hit_c > max_c)
   {
      if(par_step == -1 && hit_c - max_c <= 2) hit_c = max_c;
      else return false;
   }
   *out_x = is_vert_entry ? hit_c : mid;
   *out_y = is_vert_entry ? mid : hit_c;
   return true;
}

static void ApplyPillarTex(int wx, int wy, long ox, long oy, int *wallpic, int *other_pic, int *tex_col)
{
   long dx = ox - (((long)wx << TILESHIFT) + 0x8000L);
   long dy = oy - (((long)wy << TILESHIFT) + 0x8000L);
   long adx = (dx < 0) ? -dx : dx;
   long ady = (dy < 0) ? -dy : dy;
   int t = (FastAtan256(dx, dy) + 32) & 63;
   byte raw_t = tilemap[wx][wy];
   word wt = (raw_t != 0 && !(raw_t & 0x80) && raw_t != 64)
             ? GetCellWallIdx(wx, wy, 1)
             : (tileheight[wx][wy].archtex ? PlainWallTile(tileheight[wx][wy].archtex) : 0);
   PROF_SCOPE(PROF_PILLAR_TEX);
   if(adx >= ady)
   {
      if(wt > 0) { *wallpic = vertwall[wt]; *other_pic = horizwall[wt]; }
      col_blend_level = (adx > 0) ? (int)((ady * 4L + (adx >> 1)) / adx) : 0;
   }
   else
   {
      if(wt > 0) { *wallpic = horizwall[wt]; *other_pic = vertwall[wt]; }
      col_blend_level = (int)((adx * 4L + (ady >> 1)) / ady);
   }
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

static byte CurveOppCornerMask(int tx, int ty)
{
   byte f;
   int k, c = 0;
   if(automap_mode == 3 || tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return 0;
   if(tileheight[tx][ty].special != CELL_STAIR_CURVE ||
      !(tileheight[tx][ty].flags2 & TH2_CURVE_WALLFILLET))
      return 0;
   f = tilefillet[tx][ty];
   for(k = 0; k < 4; k++) if(f & (1 << k)) { c = k; break; }
   return (byte)(1 << (c ^ 3));
}

static int CalcFilletBlendLevel(int tx, int ty, long frac, byte c1, byte c2)
{
   byte sp, f;
   long d;
   boolean is_full90;
   PROF_SCOPE(PROF_FILLET_BLEND);
   if(!opt_edge_control || tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return 0;
   sp = tileheight[tx][ty].special;
   is_full90 = (sp == CELL_FULL90) || (CurveOppCornerMask(tx, ty) != 0);
   if(sp != CELL_FILL90 && !is_full90 && sp != CELL_FILL180)
      return 0;
   f = (sp == CELL_STAIR_CURVE) ? CurveOppCornerMask(tx, ty) : tilefillet[tx][ty];
   if(!f)
      return 0;
   if(is_full90)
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
   if(sp != CELL_FILL90 && sp != CELL_FULL90 && sp != CELL_FILL180 && sp != CELL_QUARTERCOL &&
      CurveOppCornerMask(tx, ty) == 0)
      return;
   if(sp == CELL_QUARTERCOL && opt_high_ceil && tileheight[tx][ty].sp_topz < cur_ceilz)
      return;

   f = (sp == CELL_STAIR_CURVE) ? CurveOppCornerMask(tx, ty) : tilefillet[tx][ty];
   if(!f)
      return;

   rx = adj_x - ((long)tx << TILESHIFT);
   ry = adj_y - ((long)ty << TILESHIFT);

   if(sp == CELL_FULL90 || sp == CELL_STAIR_CURVE)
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
      word wt16;
      if(w_tx < 0 || w_tx >= mapwidth) return;
      wt = tilemap[w_tx][ty];
      if(wt == 0 || (wt & 0x80)) return;
      wt16 = ResolveSideWallTex(tx, ty, w_tx, ty, GetCellWallIdx(w_tx, ty, (word)(wt & 63)));
      *wallpic = vertwall[wt16];
      *other_pic = horizwall[wt16];
      if((!was_vert || sp == CELL_FULL90 || sp == CELL_FILL90 || sp == CELL_STAIR_CURVE) && sp != CELL_QUARTERCOL && sp != CELL_FILL180)
      {
         *tex_col = (int)(((adj_y + texdelta) >> 4) & 0xfc0);
         if(w_tx < tx)
            *tex_col = 0xfc0 - *tex_col;
      }
   }
   else
   {
      word wt16;
      if(h_ty < 0 || h_ty >= mapheight) return;
      wt = tilemap[tx][h_ty];
      if(wt == 0 || (wt & 0x80)) return;
      wt16 = ResolveSideWallTex(tx, ty, tx, h_ty, GetCellWallIdx(tx, h_ty, (word)(wt & 63)));
      *wallpic = horizwall[wt16];
      *other_pic = vertwall[wt16];
      if((was_vert || sp == CELL_FULL90 || sp == CELL_FILL90 || sp == CELL_STAIR_CURVE) && sp != CELL_QUARTERCOL && sp != CELL_FILL180)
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
      if(f && tileheight[tx][ty].special != CELL_GROIN_VAULT)
      {
         byte sp = tileheight[tx][ty].special;
         byte c1 = (xtilestep == -1) ? FILLET_NW : FILLET_NE;
         byte c2 = (xtilestep == -1) ? FILLET_SW : FILLET_SE;
         if(sp == CELL_FULL90 || CurveOppCornerMask(tx, ty) != 0)
         {
            byte cf = (sp == CELL_STAIR_CURVE) ? CurveOppCornerMask(tx, ty) : f;
            if(cf & c1) { ApplyFullCornerFillet(tx, ty, c1); AM_MarkExploredBits(tx, ty, EXP_FEATURE); }
            else if(cf & c2) { ApplyFullCornerFillet(tx, ty, c2); AM_MarkExploredBits(tx, ty, EXP_FEATURE); }
         }
         else if(sp == CELL_QUARTERCOL)
         {
            if(!opt_high_ceil || tileheight[tx][ty].sp_topz >= cur_ceilz)
            {
               if(f & c1) { ApplyQuarterCol(tx, ty, c1); AM_MarkExploredBits(tx, ty, EXP_FEATURE); }
               if(f & c2) { ApplyQuarterCol(tx, ty, c2); AM_MarkExploredBits(tx, ty, EXP_FEATURE); }
            }
         }
         else
         {
            if((frac < 0x8000L && (f & c1)) || (frac >= 0x8000L && (f & c2)))
            {
               ApplyCornerFillet(tx, ty);
               AM_MarkExploredBits(tx, ty, EXP_FEATURE);
            }
         }
      }
   }
   if(wx >= 0 && wx < mapwidth && wy >= 0 && wy < mapheight &&
      IsBevelCell(tileheight[wx][wy].special))
   {
      byte bc = BevelPickCorner(wx, wy, frac,
                                (xtilestep == -1) ? FILLET_NE : FILLET_NW,
                                (xtilestep == -1) ? FILLET_SE : FILLET_SW);
      if(bc) ApplyBevel90(wx, wy, bc);
   }
}

static void ApplyEdgeControlHoriz(int tx, int ty, int wx, int wy)
{
   long frac = xintercept & 0xffffL;
   if(tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight)
   {
      byte f = tilefillet[tx][ty];
      if(f && tileheight[tx][ty].special != CELL_GROIN_VAULT)
      {
         byte sp = tileheight[tx][ty].special;
         byte c1 = (ytilestep == -1) ? FILLET_NW : FILLET_SW;
         byte c2 = (ytilestep == -1) ? FILLET_NE : FILLET_SE;
         if(sp == CELL_FULL90 || CurveOppCornerMask(tx, ty) != 0)
         {
            byte cf = (sp == CELL_STAIR_CURVE) ? CurveOppCornerMask(tx, ty) : f;
            if(cf & c1) { ApplyFullCornerFillet(tx, ty, c1); AM_MarkExploredBits(tx, ty, EXP_FEATURE); }
            else if(cf & c2) { ApplyFullCornerFillet(tx, ty, c2); AM_MarkExploredBits(tx, ty, EXP_FEATURE); }
         }
         else if(sp == CELL_QUARTERCOL)
         {
            if(!opt_high_ceil || tileheight[tx][ty].sp_topz >= cur_ceilz)
            {
               if(f & c1) { ApplyQuarterCol(tx, ty, c1); AM_MarkExploredBits(tx, ty, EXP_FEATURE); }
               if(f & c2) { ApplyQuarterCol(tx, ty, c2); AM_MarkExploredBits(tx, ty, EXP_FEATURE); }
            }
         }
         else
         {
            if((frac < 0x8000L && (f & c1)) || (frac >= 0x8000L && (f & c2)))
            {
               ApplyCornerFillet(tx, ty);
               AM_MarkExploredBits(tx, ty, EXP_FEATURE);
            }
         }
      }
   }
   if(wx >= 0 && wx < mapwidth && wy >= 0 && wy < mapheight &&
      IsBevelCell(tileheight[wx][wy].special))
   {
      byte bc = BevelPickCorner(wx, wy, frac,
                                (ytilestep == -1) ? FILLET_SW : FILLET_NW,
                                (ytilestep == -1) ? FILLET_SE : FILLET_NE);
      if(bc) ApplyBevel90(wx, wy, bc);
   }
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
                int adj_x = xtile - xtilestep;
                int hit_ty = (int)(yintercept>>TILESHIFT);
                int wall_idx = GetCellWallIdx(xtile, hit_ty, (word)(tilehit & ~0x40));
                ytile = (short)hit_ty;
                if (adj_x >= 0 && adj_x < mapwidth && ytile >= 0 && ytile < mapheight &&
                    (tilemap[adj_x][ytile]&0x80))
                {
                        byte asp = tileheight[adj_x][ytile].special;
                        byte adm = tilemap[adj_x][ytile] & 0x7f;
                        if (IsPivotDoor(asp) || walltex_map[adj_x][ytile] > 0 || dooredge[adm] != 0)
                        {
                                int dw = tileheight[adj_x][ytile].archtex;
                                if (dw > 0 && dw < MAXWALLTILES)
                                        wallpic = vertwall[dw];
                                else
                                        wallpic = vertwall[(wall_idx >= 0 && wall_idx < MAXWALLTILES) ? wall_idx : 1];
                        }
                        else
                                wallpic = DOORWALL+3;
                }
                else
                        wallpic = vertwall[(wall_idx >= 0 && wall_idx < MAXWALLTILES) ? wall_idx : 1];
        }
        else
        {
                int hit_ty = (int)(yintercept>>TILESHIFT);
                int wall_idx = GetCellWallIdx(xtile, hit_ty, (word)tilehit);
                if (wall_idx < 0 || wall_idx >= MAXWALLTILES)
                        wall_idx = 1;
                wallpic = vertwall[wall_idx];
        }

        old_xint = xintercept;
        old_yint = yintercept;
        tx = xtile - xtilestep;
        ty = (int)(yintercept >> TILESHIFT);
        if ((unsigned)xtile < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight)
        {
                byte hsp = tileheight[xtile][ty].special;
                if (hsp == CELL_PILLAR)
                        AM_MarkExploredBits(xtile, ty, EXP_FEATURE);
                else if (opt_edge_control && IsBevelCell(hsp) &&
                         BevelPickCorner(xtile, ty, old_yint & 0xffffL,
                                         (xtilestep == -1) ? FILLET_NE : FILLET_NW,
                                         (xtilestep == -1) ? FILLET_SE : FILLET_SW) != 0)
                        AM_MarkExploredBits(xtile, ty, EXP_FEATURE);
                else
                        AM_MarkExploredBits(xtile, ty, (xtilestep == 1) ? EXP_W : EXP_E);
        }
        if (tilehit != 64 &&
            !((tilehit & 0x40) && (unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight &&
              (tilemap[tx][ty] & 0x80)))
        {
                word rw = ResolveSideWallTex(tx, ty, xtile, ty, GetCellWallIdx(xtile, ty, (word)(tilehit & ~0x40)));
                wallpic = vertwall[(rw > 0 && rw < MAXWALLTILES) ? rw : 1];
        }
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
                boolean is_door_jamb = ((tilehit & 0x40) &&
                                        (xtile - xtilestep >= 0 && xtile - xtilestep < mapwidth &&
                                         ytile >= 0 && ytile < mapheight &&
                                         (tilemap[xtile - xtilestep][ytile] & 0x80)));
                int base_idx = (!is_door_jamb && tilehit != 64)
                               ? (int)ResolveSideWallTex(tx, ty, xtile, ty, GetCellWallIdx(xtile, ty, (word)(tilehit & ~0x40)))
                               : GetCellWallIdx(xtile, ty, (word)(tilehit & ~0x40));
                int other_pic = (pillar_other_pic >= 0) ? pillar_other_pic
                                                        : horizwall[(base_idx >= 0 && base_idx < MAXWALLTILES) ? base_idx : 1];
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
                        int arch_u = (int)(((adj_yint + texdelta) >> 10) & 63);
                        if (tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                            tileheight[tx][ty].special == CELL_FILL180)
                        {
                                byte ff = tilefillet[tx][ty];
                                arch_u = (ff == (FILLET_NW | FILLET_NE) || ff == (FILLET_SW | FILLET_SE))
                                         ? (int)((adj_xint >> 10) & 63)
                                         : (int)((adj_yint >> 10) & 63);
                        }
                        wall_top = cur_ceilz + NicheArchOffset(arch_niche_tx, arch_niche_ty, arch_u);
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
                        {
                                byte bev_c = opt_edge_control
                                             ? BevelPickCorner(xtile, ty, old_yint & 0xffffL,
                                                               (xtilestep == -1) ? FILLET_NE : FILLET_NW,
                                                               (xtilestep == -1) ? FILLET_SE : FILLET_SW)
                                             : 0;
                                if (bev_c)
                                {
                                        texture = CalcBevelTexCol(xtile, ty, bev_c, adj_xint, adj_yint) << 6;
                                        if (col_blend_level == 0)
                                                col_blend_level = 4;
                                }
                        }
                        if (col_blend_level > 0)
                        {
                                if (tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                                    (tileheight[tx][ty].special == CELL_FILL90 ||
                                     tileheight[tx][ty].special == CELL_FULL90 ||
                                     CurveOppCornerMask(tx, ty) != 0))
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
                      CurveOppCornerMask(tx, ty) != 0 ||
                      (tileheight[tx][ty].special == CELL_QUARTERCOL &&
                       (!opt_high_ceil || tileheight[tx][ty].sp_topz >= cur_ceilz)))))
                        col_dbg_face = DBG_EDGE_CURVE;
                else
                        col_dbg_face = (xtilestep == -1) ? DBG_WALL_E : DBG_WALL_W;
                if (tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                    (tileheight[tx][ty].flags & TH_SLOPE_CEIL))
                        col_z_tex_shift = GetPointTileFloorZ(tx, ty, adj_xint, adj_yint);
                SetColExactHit(adj_xint, adj_yint, (adj_xint > viewx) ? -2 : 2, 0);
                if (sr_cur_probe != NULL && !sr_ray_dirty && col_br_cnt == 0 && !is_door_jamb && !is_niche_back &&
                    col_blend_level == 0 && col_shade_level < 0 && col_z_tex_shift == 0 &&
                    col_ytop == 0 && col_ybot == viewheight - 1 &&
                    col_clip_cnt[pixx] == 0 && col_socc_cnt[pixx] == 0 &&
                    col_topdoor_wh[pixx] == 0 && col_botdoor_wh[pixx] == 0 &&
                    col_dbg_face != DBG_EDGE_CURVE && wall_top == cur_ceilz &&
                    !hit_door_arch && pillar_other_pic < 0 &&
                    tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                    xtile >= 0 && xtile < mapwidth &&
                    tileheight[xtile][ty].special == CELL_NORMAL &&
                    tileheight[tx][ty].special == CELL_NORMAL &&
                    !(tileheight[tx][ty].flags & (TH_ARCH_CUTOUT | TH_SLOPE_CEIL)) &&
                    !(opt_lights && frame_any_near_light && tile_light_cnt[tx][ty] > 0) &&
                    !(opt_shadows && frame_any_near_wshadow && wall_shadow_tile[tx][ty]))
                {
                        sr_cur_probe->mergeable = true;
                        sr_cur_probe->side = 0;
                        sr_cur_probe->step_sign = (signed char)xtilestep;
                        sr_cur_probe->plane_coord = xtile;
                        sr_cur_probe->wallpic = (short)wallpic;
                        sr_cur_probe->hit_tile = tilemap[xtile][ty];
                        sr_cur_probe->hit_wtex = walltex_map[xtile][ty];
                        sr_cur_probe->floorz = cur_floorz;
                        sr_cur_probe->ceilz = cur_ceilz;
                        sr_cur_probe->ceil_sky = cur_ceil_sky ? 1 : 0;
                        sr_cur_probe->dark = col_dark_room ? 1 : 0;
                        sr_cur_probe->dbg_face = (byte)col_dbg_face;
                        sr_cur_probe->wh = wh;
                        sr_cur_probe->u_cont = (adj_yint + texdelta) >> 10;
                }
                if (!is_door_jamb && !is_niche_back && col_br_cnt == 0 && !hit_door_arch &&
                    pillar_other_pic < 0 &&
                    col_clip_cnt[pixx] == 0 && col_socc_cnt[pixx] == 0 &&
                    col_topdoor_wh[pixx] == 0 && col_botdoor_wh[pixx] == 0 &&
                    tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                    xtile >= 0 && xtile < mapwidth)
                {
                        byte sp_o = tileheight[tx][ty].special;
                        byte sp_w = tileheight[xtile][ty].special;
                        if (sp_w != CELL_OPEN_PILLAR && sp_w != CELL_BRIDGE && sp_w != CELL_PANEL &&
                            sp_w != CELL_SMALLBOX && sp_w != CELL_QUARTERBOX &&
                            sp_o != CELL_OPEN_PILLAR && sp_o != CELL_BRIDGE && sp_o != CELL_PANEL &&
                            sp_o != CELL_SMALLBOX && sp_o != CELL_QUARTERBOX)
                                last_col_half_ok = true;
                }
                DrawWallSliceWithUpper(pixx, cur_floorz, wall_top, wh, wallpic, texture, (col_blend_level > 0) ? other_pic : -1, cur_floorz, col_ytop, col_ybot);
                col_exact_hit_active = false;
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
                int adj_y = ytile - ytilestep;
                int hit_tx = (int)(xintercept>>TILESHIFT);
                int wall_idx = GetCellWallIdx(hit_tx, ytile, (word)(tilehit & ~0x40));
                xtile = (short)hit_tx;
                if (xtile >= 0 && xtile < mapwidth && adj_y >= 0 && adj_y < mapheight &&
                    (tilemap[xtile][adj_y]&0x80))
                {
                        byte asp = tileheight[xtile][adj_y].special;
                        byte adm = tilemap[xtile][adj_y] & 0x7f;
                        if (IsPivotDoor(asp) || walltex_map[xtile][adj_y] > 0 || dooredge[adm] != 0)
                        {
                                int dw = tileheight[xtile][adj_y].archtex;
                                if (dw > 0 && dw < MAXWALLTILES)
                                        wallpic = horizwall[dw];
                                else
                                        wallpic = horizwall[(wall_idx >= 0 && wall_idx < MAXWALLTILES) ? wall_idx : 1];
                        }
                        else
                                wallpic = DOORWALL+2;
                }
                else
                        wallpic = horizwall[(wall_idx >= 0 && wall_idx < MAXWALLTILES) ? wall_idx : 1];
        }
        else
        {
                int hit_tx = (int)(xintercept>>TILESHIFT);
                int wall_idx = GetCellWallIdx(hit_tx, ytile, (word)tilehit);
                if (wall_idx < 0 || wall_idx >= MAXWALLTILES)
                        wall_idx = 1;
                wallpic = horizwall[wall_idx];
        }

        old_xint = xintercept;
        old_yint = yintercept;
        tx = (int)(xintercept >> TILESHIFT);
        ty = ytile - ytilestep;
        if ((unsigned)tx < (unsigned)mapwidth && (unsigned)ytile < (unsigned)mapheight)
        {
                byte hsp = tileheight[tx][ytile].special;
                if (hsp == CELL_PILLAR)
                        AM_MarkExploredBits(tx, ytile, EXP_FEATURE);
                else if (opt_edge_control && IsBevelCell(hsp) &&
                         BevelPickCorner(tx, ytile, old_xint & 0xffffL,
                                         (ytilestep == -1) ? FILLET_SW : FILLET_NW,
                                         (ytilestep == -1) ? FILLET_SE : FILLET_NE) != 0)
                        AM_MarkExploredBits(tx, ytile, EXP_FEATURE);
                else
                        AM_MarkExploredBits(tx, ytile, (ytilestep == 1) ? EXP_N : EXP_S);
        }
        if (tilehit != 64 &&
            !((tilehit & 0x40) && (unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight &&
              (tilemap[tx][ty] & 0x80)))
        {
                word rw = ResolveSideWallTex(tx, ty, tx, ytile, GetCellWallIdx(tx, ytile, (word)(tilehit & ~0x40)));
                wallpic = horizwall[(rw > 0 && rw < MAXWALLTILES) ? rw : 1];
        }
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
                boolean is_door_jamb = ((tilehit & 0x40) &&
                                        (xtile >= 0 && xtile < mapwidth &&
                                         ytile - ytilestep >= 0 && ytile - ytilestep < mapheight &&
                                         (tilemap[xtile][ytile - ytilestep] & 0x80)));
                int base_idx = (!is_door_jamb && tilehit != 64)
                               ? (int)ResolveSideWallTex(tx, ty, tx, ytile, GetCellWallIdx(tx, ytile, (word)(tilehit & ~0x40)))
                               : GetCellWallIdx(tx, ytile, (word)(tilehit & ~0x40));
                int other_pic = (pillar_other_pic >= 0) ? pillar_other_pic
                                                        : vertwall[(base_idx >= 0 && base_idx < MAXWALLTILES) ? base_idx : 1];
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
                        int arch_u = (int)(((adj_xint + texdelta) >> 10) & 63);
                        if (tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                            tileheight[tx][ty].special == CELL_FILL180)
                        {
                                byte ff = tilefillet[tx][ty];
                                arch_u = (ff == (FILLET_NW | FILLET_NE) || ff == (FILLET_SW | FILLET_SE))
                                         ? (int)((adj_xint >> 10) & 63)
                                         : (int)((adj_yint >> 10) & 63);
                        }
                        wall_top = cur_ceilz + NicheArchOffset(arch_niche_tx, arch_niche_ty, arch_u);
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
                        {
                                byte bev_c = opt_edge_control
                                             ? BevelPickCorner(tx, ytile, old_xint & 0xffffL,
                                                               (ytilestep == -1) ? FILLET_SW : FILLET_NW,
                                                               (ytilestep == -1) ? FILLET_SE : FILLET_NE)
                                             : 0;
                                if (bev_c)
                                {
                                        texture = CalcBevelTexCol(tx, ytile, bev_c, adj_xint, adj_yint) << 6;
                                        if (col_blend_level == 0)
                                                col_blend_level = 4;
                                }
                        }
                        if (col_blend_level > 0)
                        {
                                if (tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                                    (tileheight[tx][ty].special == CELL_FILL90 ||
                                     tileheight[tx][ty].special == CELL_FULL90 ||
                                     CurveOppCornerMask(tx, ty) != 0))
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
                      CurveOppCornerMask(tx, ty) != 0 ||
                      (tileheight[tx][ty].special == CELL_QUARTERCOL &&
                       (!opt_high_ceil || tileheight[tx][ty].sp_topz >= cur_ceilz)))))
                        col_dbg_face = DBG_EDGE_CURVE;
                else
                        col_dbg_face = (ytilestep == -1) ? DBG_WALL_S : DBG_WALL_N;
                if (tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                    (tileheight[tx][ty].flags & TH_SLOPE_CEIL))
                        col_z_tex_shift = GetPointTileFloorZ(tx, ty, adj_xint, adj_yint);
                SetColExactHit(adj_xint, adj_yint, 0, (adj_yint > viewy) ? -2 : 2);
                if (sr_cur_probe != NULL && !sr_ray_dirty && col_br_cnt == 0 && !is_door_jamb && !is_niche_back &&
                    col_blend_level == 0 && col_shade_level < 0 && col_z_tex_shift == 0 &&
                    col_ytop == 0 && col_ybot == viewheight - 1 &&
                    col_clip_cnt[pixx] == 0 && col_socc_cnt[pixx] == 0 &&
                    col_topdoor_wh[pixx] == 0 && col_botdoor_wh[pixx] == 0 &&
                    col_dbg_face != DBG_EDGE_CURVE && wall_top == cur_ceilz &&
                    !hit_door_arch && pillar_other_pic < 0 &&
                    tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                    ytile >= 0 && ytile < mapheight &&
                    tileheight[tx][ytile].special == CELL_NORMAL &&
                    tileheight[tx][ty].special == CELL_NORMAL &&
                    !(tileheight[tx][ty].flags & (TH_ARCH_CUTOUT | TH_SLOPE_CEIL)) &&
                    !(opt_lights && frame_any_near_light && tile_light_cnt[tx][ty] > 0) &&
                    !(opt_shadows && frame_any_near_wshadow && wall_shadow_tile[tx][ty]))
                {
                        sr_cur_probe->mergeable = true;
                        sr_cur_probe->side = 1;
                        sr_cur_probe->step_sign = (signed char)ytilestep;
                        sr_cur_probe->plane_coord = ytile;
                        sr_cur_probe->wallpic = (short)wallpic;
                        sr_cur_probe->hit_tile = tilemap[tx][ytile];
                        sr_cur_probe->hit_wtex = walltex_map[tx][ytile];
                        sr_cur_probe->floorz = cur_floorz;
                        sr_cur_probe->ceilz = cur_ceilz;
                        sr_cur_probe->ceil_sky = cur_ceil_sky ? 1 : 0;
                        sr_cur_probe->dark = col_dark_room ? 1 : 0;
                        sr_cur_probe->dbg_face = (byte)col_dbg_face;
                        sr_cur_probe->wh = wh;
                        sr_cur_probe->u_cont = (adj_xint + texdelta) >> 10;
                }
                if (!is_door_jamb && !is_niche_back && col_br_cnt == 0 && !hit_door_arch &&
                    pillar_other_pic < 0 &&
                    col_clip_cnt[pixx] == 0 && col_socc_cnt[pixx] == 0 &&
                    col_topdoor_wh[pixx] == 0 && col_botdoor_wh[pixx] == 0 &&
                    tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                    ytile >= 0 && ytile < mapheight)
                {
                        byte sp_o = tileheight[tx][ty].special;
                        byte sp_w = tileheight[tx][ytile].special;
                        if (sp_w != CELL_OPEN_PILLAR && sp_w != CELL_BRIDGE && sp_w != CELL_PANEL &&
                            sp_w != CELL_SMALLBOX && sp_w != CELL_QUARTERBOX &&
                            sp_o != CELL_OPEN_PILLAR && sp_o != CELL_BRIDGE && sp_o != CELL_PANEL &&
                            sp_o != CELL_SMALLBOX && sp_o != CELL_QUARTERBOX)
                                last_col_half_ok = true;
                }
                DrawWallSliceWithUpper(pixx, cur_floorz, wall_top, wh, wallpic, texture, (col_blend_level > 0) ? other_pic : -1, cur_floorz, col_ytop, col_ybot);
                col_exact_hit_active = false;
                col_z_tex_shift = 0;
                col_dbg_face = -1;
                col_dark_room = false;
                col_shade_level = -1;
                col_blend_level = 0;
                col_blend_tex = NULL;
        }
}

//==========================================================================

typedef struct
{
        double  t_hit;
        double  front_px, front_py;
        double  back_px, back_py;
        double  u_f, u_b;
        long    x, y;
        long    bx, by;
        int     tex_u, back_u;
        boolean hit_edge, vshade;
} doorblade_hit_t;

static doorblade_hit_t swing_last_hit;
static byte door_has_back = 0;
static long door_back_x = 0, door_back_y = 0;

static boolean DoorBladeOBBRayTest (double hx, double hy, double ux, double uy, double nx, double ny,
                                    double u_min, double u_max, double v_min, double v_max,
                                    double px, double py, double rx, double ry,
                                    double cx0, double cy0, boolean face_vert,
                                    doorblade_hit_t *out_hit)
{
        double dx0 = px - hx, dy0 = py - hy;
        double u0 = dx0 * ux + dy0 * uy, v0 = dx0 * nx + dy0 * ny;
        double du = rx * ux + ry * uy, dv = rx * nx + ry * ny;
        double tu0, tu1, tv0, tv1, t_enter, t_exit, t_use, u_hit, u_exit, u_span;
        double hx_f, hy_f, bx_f, by_f, map_lim_x, map_lim_y;
        boolean hit_u_edge;

        if (du > -1e-6 && du < 1e-6)
        {
                if (u0 < u_min || u0 > u_max) return false;
                tu0 = -1e30; tu1 = 1e30;
        }
        else
        {
                double a = (u_min - u0) / du, b = (u_max - u0) / du;
                if (a < b) { tu0 = a; tu1 = b; } else { tu0 = b; tu1 = a; }
        }
        if (dv > -1e-6 && dv < 1e-6)
        {
                if (v0 < v_min || v0 > v_max) return false;
                tv0 = -1e30; tv1 = 1e30;
        }
        else
        {
                double a = (v_min - v0) / dv, b = (v_max - v0) / dv;
                if (a < b) { tv0 = a; tv1 = b; } else { tv0 = b; tv1 = a; }
        }
        t_enter = (tu0 > tv0) ? tu0 : tv0;
        t_exit = (tu1 < tv1) ? tu1 : tv1;
        if (t_exit < t_enter || t_exit < 0.0 || t_enter < -0.001)
                return false;

        t_use = (t_enter < 0.0) ? 0.0 : t_enter;
        hx_f = px + t_use * rx;
        hy_f = py + t_use * ry;
        if (hx_f < cx0 - 2.0 || hx_f > cx0 + 65538.0 ||
            hy_f < cy0 - 2.0 || hy_f > cy0 + 65538.0)
                return false;
        out_hit->front_px = hx_f;
        out_hit->front_py = hy_f;
        if (hx_f < cx0) hx_f = cx0;
        else if (hx_f > cx0 + 65535.0) hx_f = cx0 + 65535.0;
        if (hy_f < cy0) hy_f = cy0;
        else if (hy_f > cy0 + 65535.0) hy_f = cy0 + 65535.0;

        bx_f = px + t_exit * rx;
        by_f = py + t_exit * ry;
        out_hit->back_px = bx_f;
        out_hit->back_py = by_f;
        map_lim_x = (double)((long)mapwidth << TILESHIFT) - 1.0;
        map_lim_y = (double)((long)mapheight << TILESHIFT) - 1.0;
        if (bx_f < 0.0) bx_f = 0.0; else if (bx_f > map_lim_x) bx_f = map_lim_x;
        if (by_f < 0.0) by_f = 0.0; else if (by_f > map_lim_y) by_f = map_lim_y;

        u_span = u_max - u_min;
        u_hit = u0 + t_use * du;
        if (u_hit < u_min) u_hit = u_min;
        else if (u_hit > u_max) u_hit = u_max;
        u_exit = u0 + t_exit * du;
        if (u_exit < u_min) u_exit = u_min;
        else if (u_exit > u_max) u_exit = u_max;

        hit_u_edge = (tu0 >= tv0);
        out_hit->t_hit = t_use;
        out_hit->x = (long)(hx_f + 0.5);
        out_hit->y = (long)(hy_f + 0.5);
        out_hit->u_f = ((u_hit - u_min) / u_span) * 63.999;
        out_hit->u_b = ((u_exit - u_min) / u_span) * 63.999;
        out_hit->tex_u = hit_u_edge ? ((u_hit < (u_min + u_max) * 0.5) ? 0 : 63)
                                    : (int)out_hit->u_f;
        out_hit->bx = (long)(bx_f + 0.5);
        out_hit->by = (long)(by_f + 0.5);
        out_hit->back_u = (int)out_hit->u_b;
        out_hit->hit_edge = hit_u_edge;
        out_hit->vshade = hit_u_edge ? !face_vert : face_vert;
        return true;
}

static boolean DoorSingleLeafRayTestDir (int cur_tx, int cur_ty, int doornum, long entry_x, long entry_y,
                                         double rx, double ry,
                                         long *out_x, long *out_y, int *out_tex_u, boolean *out_use_vert_shade)
{
        int dtx = doorobjlist[doornum].tilex;
        int dty = doorobjlist[doornum].tiley;
        boolean is_pivot = (tileheight[dtx][dty].special == CELL_DOOR_PIVOT);
        byte edge = dooredge[doornum];
        int sdir = is_pivot ? ((edge == 0) ? -1 : 1)
                            : (doorswingdir[doornum] ? (int)doorswingdir[doornum] : ((edge == 0) ? -1 : 1));
        double edge_ofs = is_pivot ? ((edge == 0) ? 2048.0 : ((edge == 1) ? 63488.0 : 32768.0))
                                   : ((edge == 0) ? 1024.0 : 64512.0);
        double vmin = is_pivot ? -2048.0 : ((edge == 0) ? -1024.0 : -3072.0);
        double vmax = is_pivot ?  2048.0 : ((edge == 0) ? 3072.0 : 1024.0);
        double umin = is_pivot ? -32768.0 : 0.0;
        double umax = is_pivot ?  32768.0 : 63488.0;
        double u_cen = is_pivot ? 32768.0 : 64512.0;
        double theta, cs, sn, hx, hy, ux, uy, nx, ny;
        boolean face_vert;

        theta = ((double)doorposition[doornum] / 65535.0) * (3.14159265358979323846 * 0.5);
        cs = cos(theta);
        sn = sin(theta);
        if (doorobjlist[doornum].vertical)
        {
                hx = (double)((long)dtx << TILESHIFT) + edge_ofs;
                hy = (double)((long)dty << TILESHIFT) + u_cen;
                ux = (double)sdir * sn;
                uy = -cs;
                nx = cs;
                ny = (double)sdir * sn;
                face_vert = (cs >= sn);
        }
        else
        {
                hx = (double)((long)dtx << TILESHIFT) + u_cen;
                hy = (double)((long)dty << TILESHIFT) + edge_ofs;
                ux = -cs;
                uy = (double)sdir * sn;
                nx = (double)sdir * sn;
                ny = cs;
                face_vert = (sn > cs);
        }
        if (!DoorBladeOBBRayTest(hx, hy, ux, uy, nx, ny, umin, umax, vmin, vmax,
                                 (double)entry_x, (double)entry_y, rx, ry,
                                 (double)((long)cur_tx << TILESHIFT), (double)((long)cur_ty << TILESHIFT),
                                 face_vert, &swing_last_hit))
                return false;
        *out_x = swing_last_hit.x;
        *out_y = swing_last_hit.y;
        *out_tex_u = swing_last_hit.tex_u;
        *out_use_vert_shade = swing_last_hit.vshade;
        return true;
}

static boolean DoorSingleLeafRayTest (int cur_tx, int cur_ty, int doornum, long entry_x, long entry_y,
                                      long *out_x, long *out_y, int *out_tex_u, boolean *out_use_vert_shade)
{
        double rx = (double)(entry_x - viewx);
        double ry = (double)(entry_y - viewy);
        if (rx == 0.0 && ry == 0.0)
        {
                rx = (double)xtilestep * 65536.0;
                ry = (double)ystep;
        }
        return DoorSingleLeafRayTestDir(cur_tx, cur_ty, doornum, entry_x, entry_y, rx, ry,
                                         out_x, out_y, out_tex_u, out_use_vert_shade);
}

static int DoorRevolveCollectHitsDir (int cur_tx, int cur_ty, int doornum, long entry_x, long entry_y,
                                      double rx, double ry, doorblade_hit_t *out_hits)
{
        int dtx = doorobjlist[doornum].tilex;
        int dty = doorobjlist[doornum].tiley;
        double hx = (double)((long)dtx << TILESHIFT) + 32768.0;
        double hy = (double)((long)dty << TILESHIFT) + 32768.0;
        double cx0 = (double)((long)cur_tx << TILESHIFT);
        double cy0 = (double)((long)cur_ty << TILESHIFT);
        double theta = ((double)doorposition[doornum] / 65536.0) * (2.0 * 3.14159265358979323846);
        double cs = cos(theta), sn = sin(theta);
        double ux[2], uy[2], nx[2], ny[2];
        boolean fvert[2];
        int k, cnt = 0;

        if (doorobjlist[doornum].vertical)
        {
                ux[0] = -sn; uy[0] = cs;  nx[0] = cs;  ny[0] = sn;
                ux[1] = cs;  uy[1] = sn;  nx[1] = -sn; ny[1] = cs;
        }
        else
        {
                ux[0] = cs;  uy[0] = sn;  nx[0] = -sn; ny[0] = cs;
                ux[1] = -sn; uy[1] = cs;  nx[1] = cs;  ny[1] = sn;
        }
        fvert[0] = (fabs(nx[0]) >= fabs(ny[0]));
        fvert[1] = (fabs(nx[1]) >= fabs(ny[1]));

        for (k = 0; k < 2; k++)
        {
                if (DoorBladeOBBRayTest(hx, hy, ux[k], uy[k], nx[k], ny[k],
                                        -32768.0, 32768.0, -2048.0, 2048.0,
                                        (double)entry_x, (double)entry_y, rx, ry,
                                        cx0, cy0, fvert[k], &out_hits[cnt]))
                        cnt++;
        }
        if (cnt == 2 && out_hits[1].t_hit < out_hits[0].t_hit)
        {
                doorblade_hit_t tmp = out_hits[0];
                out_hits[0] = out_hits[1];
                out_hits[1] = tmp;
        }
        return cnt;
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
                col_skip_floor_span = (door_bot < TILE_UNIT_HEIGHT);
                DrawWallSlice(pixx, TILE_UNIT_HEIGHT, door_top, wh,
                              GetRotatedDoorTex(doorpage, (texture >> 6) & 63), col_ytop, col_ybot);
                col_skip_floor_span = false;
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

static void CalcSlidingDoorRayPlanes (boolean is_pos_step, byte edge,
                                      long base_int, long step,
                                      long *f_frac, long *b_frac,
                                      long *int_f, long *int_b)
{
        if (edge == 1)
        {
                if (is_pos_step)
                {
                        *f_frac = 0x1000L; *b_frac = 0x2000L;
                        *int_f = base_int + (step >> 4);
                        *int_b = base_int + (step >> 3);
                }
                else
                {
                        *f_frac = 0x2000L; *b_frac = 0x1000L;
                        *int_f = base_int + step - (step >> 3);
                        *int_b = base_int + step - (step >> 4);
                }
        }
        else if (edge == 2)
        {
                if (is_pos_step)
                {
                        *f_frac = 0xE000L; *b_frac = 0xF000L;
                        *int_f = base_int + step - (step >> 3);
                        *int_b = base_int + step - (step >> 4);
                }
                else
                {
                        *f_frac = 0xF000L; *b_frac = 0xE000L;
                        *int_f = base_int + (step >> 4);
                        *int_b = base_int + (step >> 3);
                }
        }
        else
        {
                *f_frac = is_pos_step ? 0x7800L : 0x8800L;
                *b_frac = is_pos_step ? 0x8800L : 0x7800L;
                *int_f = base_int + (step >> 1) - (step >> 5);
                *int_b = base_int + (step >> 1) + (step >> 5);
        }
}

static boolean DrawCurvedDoorTopRim (byte dsp, int doorpage, long back_x, long back_y,
                                     int back_tex, int d_floorz, int d_top_b, int lift,
                                     int y_top_f, boolean is_dark, boolean use_double_z,
                                     boolean has_cutout)
{
        long old_x = xintercept, old_y = yintercept;
        int wh_b, y_top_b, rim0, rim1, save_ytop, save_ybot;
        xintercept = back_x;
        yintercept = back_y;
        wh_b = CalcHeight();
        xintercept = old_x;
        yintercept = old_y;
        if (wh_b <= 0) wh_b = 800;
        y_top_b = horiz_y - (int)(((long)(d_top_b - cur_viewz) * (long)wh_b) / 256L);
        if (y_top_b >= y_top_f)
                return false;
        rim0 = (col_ytop > y_top_b) ? col_ytop : y_top_b;
        rim1 = (col_ybot < y_top_f - 1) ? col_ybot : (y_top_f - 1);
        if (rim0 > rim1)
                return false;
        save_ytop = col_ytop;
        save_ybot = col_ybot;
        col_ytop = rim0;
        col_ybot = rim1;
        col_dark_room = is_dark;
        col_shade_level = 6;
        col_force_shade = true;
        if (use_double_z)
        {
                col_z_tex_double = true;
                col_skip_ceil_span = has_cutout || (d_top_b < cur_ceilz);
                col_skip_floor_span = (cur_viewz > d_top_b);
                DrawWallSlice(pixx, d_floorz, d_top_b, wh_b, Pages + (doorpage << 12) + back_tex, col_ytop, col_ybot);
                col_skip_floor_span = false;
                col_skip_ceil_span = false;
                col_z_tex_double = false;
        }
        else
        {
                boolean save_skip_f = col_skip_floor_span;
                boolean save_skip_c = col_skip_ceil_span;
                col_skip_ceil_span = has_cutout || (d_top_b < cur_ceilz);
                col_skip_floor_span = (cur_viewz > d_top_b) || (lift > 0);
                DrawDoorLeafSlice(dsp, doorpage, back_tex, d_floorz, d_top_b, wh_b, lift);
                col_skip_floor_span = save_skip_f;
                col_skip_ceil_span = save_skip_c;
        }
        col_force_shade = false;
        col_shade_level = -1;
        col_dark_room = false;
        col_ytop = save_ytop;
        col_ybot = save_ybot;
        if (lift == 0)
        {
                if (y_top_b <= col_ytop)
                        return true;
                if (y_top_b - 1 < col_ybot)
                        col_ybot = y_top_b - 1;
        }
        return false;
}

static int GetDoorPage (byte dsp, int doornum, boolean is_vert)
{
        int dtx = doorobjlist[doornum].tilex;
        int dty = doorobjlist[doornum].tiley;
        word wt = walltex_map[dtx][dty];
        if (wt > 0)
        {
                int pw = PlainWallTile(wt);
                return is_vert ? vertwall[pw] : horizwall[pw];
        }
        if (IsPivotDoor(dsp))
        {
                if (doorobjlist[doornum].lock == dr_normal)
                        return is_vert ? vertwall[12] : horizwall[12];
        }
        switch (doorobjlist[doornum].lock)
        {
                case dr_normal:   return is_vert ? (DOORWALL + 1) : DOORWALL;
                case dr_lock1:
                case dr_lock2:
                case dr_lock3:
                case dr_lock4:    return is_vert ? (DOORWALL + 7) : (DOORWALL + 6);
                case dr_elevator: return is_vert ? (DOORWALL + 5) : (DOORWALL + 4);
                default:          return is_vert ? (DOORWALL + 1) : DOORWALL;
        }
}

static short ResolveDoorPanelSprite (int tx, int ty)
{
        if ((unsigned)tx >= (unsigned)mapwidth || (unsigned)ty >= (unsigned)mapheight)
                return -1;
        if (panel_sprite_map[tx][ty] == 0)
                return -1;
        return GetPanelSpritePic(panel_sprite_map[tx][ty], tx * 7 + ty * 13);
}

static void EnqueueDoorPanelSlice (int dtx, int dty, short snum,
                                   long fx, long fy, long bx, long by,
                                   int u0, int u1, int eff_bot, int eff_top,
                                   int clip_top, int clip_bot, byte is_side)
{
        long save_x = xintercept, save_y = yintercept;
        int wh_in, wh_out, ctop, cbot;
        panel_spr_col_t *ps;

        if (snum < 0 || eff_top <= eff_bot || panel_spr_cnt >= MAX_PANEL_SPR_COLS)
                return;
        ctop = (clip_top < 0) ? 0 : clip_top;
        cbot = (clip_bot >= viewheight) ? (viewheight - 1) : clip_bot;
        if (ctop > cbot)
                return;

        xintercept = fx; yintercept = fy;
        wh_in = CalcHeight();
        xintercept = bx; yintercept = by;
        wh_out = CalcHeight();
        xintercept = save_x; yintercept = save_y;
        if (wh_in <= 0) wh_in = 800;
        if (wh_out <= 0) wh_out = wh_in;

        if (u0 < 0) u0 = 0; else if (u0 > 63) u0 = 63;
        if (u1 < 0) u1 = 0; else if (u1 > 63) u1 = 63;

        ps = &panel_spr_cols[panel_spr_cnt++];
        ps->pixx = (short)pixx;
        ps->tx = (byte)dtx;
        ps->ty = (byte)dty;
        ps->wh = wh_in;
        ps->wh_out = wh_out;
        ps->eff_bot = (short)eff_bot;
        ps->eff_top = (short)eff_top;
        ps->ytop = (short)ctop;
        ps->ybot = (short)cbot;
        ps->tc = (byte)u0;
        ps->tc_out = (byte)u1;
        ps->is_side = is_side;
        ps->is_horiz = 0;
        ps->drawn = 0;
        ps->shapenum = snum;
        ps->ox = fx;
        ps->oy = fy;
        ps->ex = bx;
        ps->ey = by;
}

static boolean DrawSwingDoorHit (int doornum, int prev_x, int prev_y, const doorblade_hit_t *hit)
{
        long old_x = xintercept, old_y = yintercept;
        int wh, wood_pic, texture, y_top_door, y_top_rim;
        int dtx = doorobjlist[doornum].tilex;
        int dty = doorobjlist[doornum].tiley;
        byte dsp = tileheight[dtx][dty].special;
        short d_floorz = opt_high_ceil ? tileheight[dtx][dty].floorz : 0;
        short d_base_top = opt_high_ceil ? tileheight[dtx][dty].ceilz : TILE_UNIT_HEIGHT;
        short d_top = d_base_top, d_top_b = d_base_top;
        boolean has_cutout = (opt_arc && opt_high_ceil && (tileheight[dtx][dty].flags & TH_ARCH_CUTOUT));
        boolean is_edge = hit->hit_edge;
        boolean dark_rm = IsCellDark(prev_x, prev_y);
        boolean closed_col = false;
        int orig_ytop = col_ytop, orig_ybot = col_ybot;
        boolean save_nosm = col_no_span_mark;
        double du_abs;
        xintercept = hit->x;
        yintercept = hit->y;
        wh = CalcHeight();
        xintercept = old_x;
        yintercept = old_y;
        if (has_cutout)
        {
                d_top += arch_offset[hit->tex_u & 63];
                d_top_b += arch_offset[hit->back_u & 63];
        }
        else
        {
                if (d_top > cur_ceilz) d_top = cur_ceilz;
                if (d_top_b > cur_ceilz) d_top_b = cur_ceilz;
        }
        {
                short dsnum = ResolveDoorPanelSprite(dtx, dty);
                if (dsnum >= 0)
                {
                        EnqueueDoorPanelSlice(dtx, dty, dsnum,
                                              hit->x, hit->y, hit->bx, hit->by,
                                              hit->tex_u & 63, hit->back_u & 63,
                                              d_floorz, d_top, col_ytop, col_ybot,
                                              hit->hit_edge ? 1 : 0);
                        return false;
                }
        }
        wood_pic = is_edge ? GetDoorPage(dsp, doornum, false) : GetDoorPage(dsp, doornum, hit->vshade);
        texture = (hit->tex_u & 63) << 6;
        col_no_span_mark = true;
        col_dark_room = dark_rm;
        col_shade_level = is_edge ? 5 : -1;
        col_force_shade = is_edge;
        col_z_tex_double = true;
        DrawWallSlice(pixx, d_floorz, d_top, wh, Pages + (wood_pic << 12) + texture, col_ytop, col_ybot);
        col_z_tex_double = false;
        col_force_shade = false;
        col_shade_level = -1;
        col_dark_room = false;
        y_top_door = horiz_y - (int)(((long)(d_top - cur_viewz) * (long)wh) / 256L);
        y_top_rim = y_top_door;
        du_abs = fabs(hit->u_b - hit->u_f);
        if ((has_cutout || cur_viewz > d_top) && du_abs > 0.05)
        {
                int steps = (int)(du_abs + 0.5);
                int s, cur_top_y = y_top_door;
                double mx_lim = (double)((long)mapwidth << TILESHIFT) - 1.0;
                double my_lim = (double)((long)mapheight << TILESHIFT) - 1.0;
                if (steps < 4) steps = 4;
                if (steps > 32) steps = 32;
                for (s = 1; s <= steps; s++)
                {
                        double f = (double)s / (double)steps;
                        short d_top_s = d_base_top;
                        long sx_l, sy_l;
                        int su, wh_s, y_s, rim0, rim1, save_yt, save_yb;
                        if (s == steps)
                        {
                                sx_l = hit->bx;
                                sy_l = hit->by;
                                su = hit->back_u & 63;
                        }
                        else
                        {
                                double fx_s = hit->front_px + f * (hit->back_px - hit->front_px);
                                double fy_s = hit->front_py + f * (hit->back_py - hit->front_py);
                                if (fx_s < 0.0) fx_s = 0.0; else if (fx_s > mx_lim) fx_s = mx_lim;
                                if (fy_s < 0.0) fy_s = 0.0; else if (fy_s > my_lim) fy_s = my_lim;
                                su = (int)(hit->u_f + f * (hit->u_b - hit->u_f));
                                if (su < 0) su = 0; else if (su > 63) su = 63;
                                sx_l = (long)(fx_s + 0.5);
                                sy_l = (long)(fy_s + 0.5);
                        }
                        if (has_cutout) d_top_s += arch_offset[su];
                        else if (d_top_s > cur_ceilz) d_top_s = cur_ceilz;
                        wh_s = CalcHeightAtPoint(sx_l, sy_l);
                        if (wh_s <= 0) wh_s = 800;
                        y_s = horiz_y - (int)(((long)(d_top_s - cur_viewz) * (long)wh_s) / 256L);
                        if (y_s < cur_top_y)
                        {
                                rim0 = (col_ytop > y_s) ? col_ytop : y_s;
                                rim1 = (col_ybot < cur_top_y - 1) ? col_ybot : (cur_top_y - 1);
                                if (rim0 <= rim1)
                                {
                                        int rim_pic = GetDoorPage(dsp, doornum, false);
                                        save_yt = col_ytop; save_yb = col_ybot;
                                        col_ytop = rim0; col_ybot = rim1;
                                        col_dark_room = dark_rm;
                                        col_shade_level = 5;
                                        col_force_shade = true;
                                        col_z_tex_double = true;
                                        DrawWallSlice(pixx, d_floorz, d_top_s, wh_s,
                                                      Pages + (rim_pic << 12) + (su << 6), col_ytop, col_ybot);
                                        col_z_tex_double = false;
                                        col_force_shade = false;
                                        col_shade_level = -1;
                                        col_dark_room = false;
                                        col_ytop = save_yt; col_ybot = save_yb;
                                }
                                cur_top_y = y_s;
                                if (cur_top_y <= col_ytop)
                                {
                                        y_top_rim = orig_ytop;
                                        closed_col = true;
                                        break;
                                }
                        }
                }
                if (!closed_col && cur_top_y - 1 < col_ybot)
                {
                        y_top_rim = cur_top_y;
                        col_ybot = cur_top_y - 1;
                }
        }
        else if (DrawCurvedDoorTopRim(dsp, GetDoorPage(dsp, doornum, false), hit->bx, hit->by,
                                      (hit->back_u & 63) << 6, d_floorz, d_top_b, 0,
                                      y_top_door, dark_rm, true, has_cutout))
        {
                y_top_rim = orig_ytop;
                closed_col = true;
        }
        else if (y_top_door - 1 < col_ybot)
        {
                y_top_rim = y_top_door;
                col_ybot = y_top_door - 1;
        }
        if (col_ybot + 1 < y_top_rim && col_ybot + 1 > 0)
                y_top_rim = col_ybot + 1;
        col_no_span_mark = save_nosm;
        {
                int y_bot_door = horiz_y - (int)(((long)(d_floorz - cur_viewz) * (long)wh) / 256L) - 1;
                int span0 = (orig_ytop > y_top_rim) ? orig_ytop : y_top_rim;
                int span1 = (orig_ybot < y_bot_door) ? orig_ybot : y_bot_door;
                if (span0 <= span1)
                {
                        col_skip_ceil_span = (has_cutout || cur_viewz > d_top) && !closed_col && (y_top_rim > orig_ytop);
                        col_skip_floor_span = false;
                        MarkColDrawnSpan(pixx, span0, span1);
                        col_skip_ceil_span = false;
                }
        }
        if (closed_col || y_top_door <= col_ytop || col_ytop > col_ybot)
        {
                wallheight[pixx] = wh;
                return true;
        }
        col_botdoor_wh[pixx] = wh;
        col_botdoor_y[pixx] = (short)((y_top_rim > viewheight) ? viewheight : y_top_rim);
        return false;
}

static boolean DrawSwingDoorSlice (int doornum, int prev_x, int prev_y,
                                   long hit_x, long hit_y, int tex_u, boolean use_vert_shade)
{
        (void)hit_x; (void)hit_y; (void)tex_u; (void)use_vert_shade;
        return DrawSwingDoorHit(doornum, prev_x, prev_y, &swing_last_hit);
}

static int DrawRevolveDoorRay (int cur_tx, int cur_ty, int doornum, int prev_x, int prev_y,
                               long entry_x, long entry_y,
                               boolean do_vault, int vprev_tx, int vprev_ty, long ray_x, long ray_y)
{
        doorblade_hit_t hits[2];
        double rx = (double)(entry_x - viewx);
        double ry = (double)(entry_y - viewy);
        int cnt;
        if (rx == 0.0 && ry == 0.0)
        {
                rx = (double)xtilestep * 65536.0;
                ry = (double)ystep;
        }
        cnt = DoorRevolveCollectHitsDir(cur_tx, cur_ty, doornum, entry_x, entry_y, rx, ry, hits);
        if (cnt <= 0)
                return -1;
        if (do_vault)
                DrawArchVault(vprev_tx, vprev_ty, ray_x, ray_y, hits[0].x, hits[0].y);
        if (DrawSwingDoorHit(doornum, prev_x, prev_y, &hits[0]))
                return 1;
        if (cnt > 1 && col_ytop <= col_ybot)
        {
                if (DrawSwingDoorHit(doornum, prev_x, prev_y, &hits[1]))
                        return 1;
        }
        return 0;
}

static void DrawDoorThicknessEdge (boolean is_vert, int dnum, int dtx, int dty, byte dsp,
                                   long hit_x, long hit_y, int edge_u)
{
        long old_x = xintercept, old_y = yintercept;
        int wh, doorpage, door_top = cur_ceilz, door_bot = cur_floorz, lift = 0;
        int dark_x = is_vert ? (xtile - xtilestep) : dtx;
        int dark_y = is_vert ? dty : (ytile - ytilestep);
        int world_u = (int)(((is_vert ? hit_y : hit_x) >> 10) & 63);
        short dsnum = ResolveDoorPanelSprite(dtx, dty);
        xintercept = hit_x;
        yintercept = hit_y;
        wh = CalcHeight();
        xintercept = old_x;
        yintercept = old_y;
        if (wh <= 0) wh = 800;
        if (dsnum < 0 && !hit_door_arch && !(dsp == CELL_DOOR_TOP && doorposition[dnum] > 0))
                wallheight[pixx] = wh;
        doorpage = GetDoorPage(dsp, dnum, is_vert);
        if (opt_arc && opt_high_ceil && dtx >= 0 && dtx < mapwidth && dty >= 0 && dty < mapheight &&
            (tileheight[dtx][dty].flags & TH_ARCH_CUTOUT))
                door_top = cur_ceilz + arch_offset[world_u & 63];
        if (dsp == CELL_DOOR_TOP)
        {
                lift = (int)(((long)(doorposition[dnum] + 1L) * (long)TILE_UNIT_HEIGHT) >> 16);
                door_bot = cur_floorz + lift;
        }
        if (dsnum >= 0)
        {
                int eff_top_s = (dsp == CELL_DOOR_TOP) ? (door_bot + (cur_ceilz - cur_floorz)) : door_top;
                int y_lintel = horiz_y - (int)(((long)(door_top - cur_viewz) * (long)wh) / 256L);
                int ctop = (col_ytop > y_lintel) ? col_ytop : y_lintel;
                EnqueueDoorPanelSlice(dtx, dty, dsnum, hit_x, hit_y, hit_x, hit_y,
                                      edge_u & 63, edge_u & 63, door_bot, eff_top_s, ctop, col_ybot, 1);
                return;
        }
        col_dark_room = IsCellDark(dark_x, dark_y);
        col_shade_level = 5;
        col_force_shade = true;
        DrawDoorLeafSlice(dsp, doorpage, (edge_u & 63) << 6, door_bot, door_top, wh, lift);
        col_force_shade = false;
        col_shade_level = -1;
        col_dark_room = false;
}

static void DrawSolidDoorUnderside (int x, int y0, int y1, int doorpage, int tex_u, boolean is_dark,
                                    long hit_x, long hit_y, int door_bot, int reach_tx, int reach_ty)
{
        byte col;
        int seg_y0[32], seg_y1[32], cnt, p;
        if (y0 > y1) return;
        if (!wall_shade_built)
                BuildWallShadeLUT();
        col = Pages[(doorpage << 12) + ((tex_u & 63) << 6) + 63];
        if (opt_notex == 1)
        {
                if (!dbg_cols_built) BuildDbgCols();
                col = dbg_col[DBG_WALL_N];
        }
        else if (!opt_notex)
        {
                long px64 = hit_x >> 10;
                long py64 = hit_y >> 10;
                long lx64 = ((long)reach_tx << 6) + 32L;
                long ly64 = ((long)reach_ty << 6) + 32L;
                int boost = (opt_lights && point_light_cnt > 0)
                            ? EvalPointLightBoost(px64, py64, (long)door_bot, reach_tx, reach_ty) : 0;
                byte *slut = GetPointLightLUT(5, is_dark, boost);
                if (slut) col = slut[col];
                if (opt_shadows && wall_shadow_cnt > 0)
                {
                        int sh = EvalWallShadowAtPoint(px64, py64, (long)door_bot, reach_tx, reach_ty, lx64, ly64);
                        if (sh >= 0) col = shadow_lut[sh][col];
                }
        }
        else
        {
                col = (is_dark ? dark_wall_shade_lut[5] : wall_shade_lut[5])[col];
        }
        if (col_br_cnt == 0 || col_br_drawing)
        {
                seg_y0[0] = y0; seg_y1[0] = y1; cnt = 1;
        }
        else
                cnt = SubtractBridgeIntervals(y0, y1, seg_y0, seg_y1, 32);
        col_skip_floor_span = true;
        for (p = 0; p < cnt; p++)
        {
                int sy0 = seg_y0[p], sy1 = seg_y1[p];
                byte *vmem;
                int c;
                if (sy0 > sy1) continue;
                MarkColDrawnSpan(x, sy0, sy1);
                vmem = vbuf + sy0 * 320 + x;
                c = sy1 - sy0 + 1;
                while (c-- > 0)
                {
                        *vmem = col;
                        vmem += 320;
                }
        }
        col_skip_floor_span = false;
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
        if (doornum >= 0 && doornum < MAXDOORS &&
            doorobjlist[doornum].action == dr_closed && doorposition[doornum] == 0)
        {
                AM_MarkExploredBits(dtx, ytile, EXP_FEATURE);
                am_ray_blocked_col = true;
        }
        else
                AM_MarkExploredBits(dtx, ytile, EXP_FEATURE | EXP_FLOOR);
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
        {
                short dsnum = ResolveDoorPanelSprite(dtx, ytile);
                if (dsnum >= 0)
                {
                        int door_top = cur_ceilz, door_bot = cur_floorz, lift = 0;
                        int u0, u1, eff_top_s, y_lintel, ctop;
                        boolean has_cutout = (opt_arc && opt_high_ceil && dtx >= 0 && dtx < mapwidth && ytile >= 0 && ytile < mapheight &&
                                              (tileheight[dtx][ytile].flags & TH_ARCH_CUTOUT));
                        if (has_cutout)
                        {
                                int u = (int)((xintercept >> 10) & 63);
                                door_top = cur_ceilz + arch_offset[u];
                        }
                        if (dsp == CELL_DOOR_TOP)
                        {
                                lift = (int)(((long)(doorposition[doornum] + 1L) * (long)TILE_UNIT_HEIGHT) >> 16);
                                door_bot = cur_floorz + lift;
                        }
                        if (dsp == CELL_DOOR_SPLIT)
                        {
                                word half_open = doorposition[doornum] >> 1;
                                word uf = (word)xintercept;
                                word ub = (word)door_back_x;
                                word ut_f = (uf < 0x8000u) ? (word)(uf + half_open) : (word)(uf - half_open);
                                word ut_b = (ub < 0x8000u) ? (word)(ub + half_open) : (word)(ub - half_open);
                                u0 = (int)((ut_f >> 10) & 63);
                                u1 = door_has_back ? (int)((ut_b >> 10) & 63) : u0;
                        }
                        else if (dsp == CELL_DOOR_TOP)
                        {
                                u0 = (int)((xintercept >> 10) & 63);
                                u1 = door_has_back ? (int)((door_back_x >> 10) & 63) : u0;
                        }
                        else
                        {
                                u0 = (int)(((xintercept - doorposition[doornum]) >> 10) & 63);
                                u1 = door_has_back ? (int)(((door_back_x - doorposition[doornum]) >> 10) & 63) : u0;
                        }
                        eff_top_s = (dsp == CELL_DOOR_TOP) ? (door_bot + (cur_ceilz - cur_floorz)) : door_top;
                        y_lintel = horiz_y - (int)(((long)(door_top - cur_viewz) * (long)wh) / 256L);
                        ctop = (col_ytop > y_lintel) ? col_ytop : y_lintel;
                        EnqueueDoorPanelSlice(dtx, ytile, dsnum, xintercept, yintercept,
                                              door_has_back ? door_back_x : xintercept,
                                              door_has_back ? door_back_y : yintercept,
                                              u0, u1, door_bot, eff_top_s, ctop, col_ybot, 0);
                        return wh;
                }
        }
        if (!hit_door_arch && !(dsp == CELL_DOOR_TOP && doorposition[doornum] > 0))
                wallheight[pixx] = wh;

        doorpage = GetDoorPage(dsp, doornum, false);

        {
                int door_top = cur_ceilz, door_top_b = cur_ceilz;
                int door_bot = cur_floorz;
                int lift = 0;
                int orig_ytop = col_ytop, orig_ybot = col_ybot;
                boolean save_nosm = col_no_span_mark;
                boolean has_cutout = (opt_arc && opt_high_ceil && dtx >= 0 && dtx < mapwidth && ytile >= 0 && ytile < mapheight &&
                                      (tileheight[dtx][ytile].flags & TH_ARCH_CUTOUT));
                if (has_cutout)
                {
                        int u = (int)((xintercept >> 10) & 63);
                        door_top = cur_ceilz + arch_offset[u];
                }
                if (dsp == CELL_DOOR_TOP)
                {
                        lift = (int)(((long)(doorposition[doornum] + 1L) * (long)TILE_UNIT_HEIGHT) >> 16);
                        door_bot = cur_floorz + lift;
                }
                col_no_span_mark = true;
                col_dark_room = IsCellDark(dtx, ytile - ytilestep);
                DrawDoorLeafSlice(dsp, doorpage, texture, door_bot, door_top, wh, lift);
                col_dark_room = false;
                {
                        int y_top_door = horiz_y - (int)(((long)(door_top - cur_viewz) * (long)wh) / 256L);
                        int y_bot_door_s = horiz_y - (int)(((long)(door_bot - cur_viewz) * (long)wh) / 256L) - 1;
                        int y_top_all = y_top_door;
                        if (door_has_back && (has_cutout || cur_viewz > door_top))
                        {
                                int u_b = (int)((door_back_x >> 10) & 63);
                                int tex_b, wh_b, y_top_b;
                                long sx_s = xintercept, sy_s = yintercept;
                                door_top_b = has_cutout ? (cur_ceilz + arch_offset[u_b]) : cur_ceilz;
                                if (dsp == CELL_DOOR_SPLIT)
                                {
                                        word half_open = doorposition[doornum] >> 1;
                                        word ub = (word)door_back_x;
                                        word u_tex = (ub < 0x8000u) ? (word)(ub + half_open) : (word)(ub - half_open);
                                        u_tex = (word)(u_tex + 0x8000u);
                                        tex_b = (u_tex >> 4) & 0xfc0;
                                }
                                else if (dsp == CELL_DOOR_TOP)
                                        tex_b = (door_back_x >> 4) & 0xfc0;
                                else
                                        tex_b = ((door_back_x - doorposition[doornum]) >> 4) & 0xfc0;
                                DrawCurvedDoorTopRim(dsp, doorpage, door_back_x, door_back_y, tex_b,
                                                     door_bot, door_top_b, lift, y_top_door,
                                                     IsCellDark(dtx, ytile - ytilestep), false, has_cutout);
                                xintercept = door_back_x; yintercept = door_back_y;
                                wh_b = CalcHeight();
                                xintercept = sx_s; yintercept = sy_s;
                                if (wh_b <= 0) wh_b = 800;
                                y_top_b = horiz_y - (int)(((long)(door_top_b - cur_viewz) * (long)wh_b) / 256L);
                                if (y_top_b < y_top_all)
                                        y_top_all = y_top_b;
                        }
                        col_no_span_mark = save_nosm;
                        {
                                int span0 = (orig_ytop > y_top_all) ? orig_ytop : y_top_all;
                                int span1 = (orig_ybot < y_bot_door_s) ? orig_ybot : y_bot_door_s;
                                if (door_top > door_bot && span0 <= span1)
                                {
                                        col_skip_floor_span = (lift > 0);
                                        col_skip_ceil_span = false;
                                        MarkColDrawnSpan(pixx, span0, span1);
                                        col_skip_floor_span = false;
                                }
                        }
                }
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
        if (doornum >= 0 && doornum < MAXDOORS &&
            doorobjlist[doornum].action == dr_closed && doorposition[doornum] == 0)
        {
                AM_MarkExploredBits(xtile, dty, EXP_FEATURE);
                am_ray_blocked_col = true;
        }
        else
                AM_MarkExploredBits(xtile, dty, EXP_FEATURE | EXP_FLOOR);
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
        {
                short dsnum = ResolveDoorPanelSprite(xtile, dty);
                if (dsnum >= 0)
                {
                        int door_top = cur_ceilz, door_bot = cur_floorz, lift = 0;
                        int u0, u1, eff_top_s, y_lintel, ctop;
                        boolean has_cutout = (opt_arc && opt_high_ceil && xtile >= 0 && xtile < mapwidth && dty >= 0 && dty < mapheight &&
                                              (tileheight[xtile][dty].flags & TH_ARCH_CUTOUT));
                        if (has_cutout)
                        {
                                int u = (int)((yintercept >> 10) & 63);
                                door_top = cur_ceilz + arch_offset[u];
                        }
                        if (dsp == CELL_DOOR_TOP)
                        {
                                lift = (int)(((long)(doorposition[doornum] + 1L) * (long)TILE_UNIT_HEIGHT) >> 16);
                                door_bot = cur_floorz + lift;
                        }
                        if (dsp == CELL_DOOR_SPLIT)
                        {
                                word half_open = doorposition[doornum] >> 1;
                                word uf = (word)yintercept;
                                word ub = (word)door_back_y;
                                word ut_f = (uf < 0x8000u) ? (word)(uf + half_open) : (word)(uf - half_open);
                                word ut_b = (ub < 0x8000u) ? (word)(ub + half_open) : (word)(ub - half_open);
                                u0 = (int)((ut_f >> 10) & 63);
                                u1 = door_has_back ? (int)((ut_b >> 10) & 63) : u0;
                        }
                        else if (dsp == CELL_DOOR_TOP)
                        {
                                u0 = (int)((yintercept >> 10) & 63);
                                u1 = door_has_back ? (int)((door_back_y >> 10) & 63) : u0;
                        }
                        else
                        {
                                u0 = (int)(((yintercept - doorposition[doornum]) >> 10) & 63);
                                u1 = door_has_back ? (int)(((door_back_y - doorposition[doornum]) >> 10) & 63) : u0;
                        }
                        eff_top_s = (dsp == CELL_DOOR_TOP) ? (door_bot + (cur_ceilz - cur_floorz)) : door_top;
                        y_lintel = horiz_y - (int)(((long)(door_top - cur_viewz) * (long)wh) / 256L);
                        ctop = (col_ytop > y_lintel) ? col_ytop : y_lintel;
                        EnqueueDoorPanelSlice(xtile, dty, dsnum, xintercept, yintercept,
                                              door_has_back ? door_back_x : xintercept,
                                              door_has_back ? door_back_y : yintercept,
                                              u0, u1, door_bot, eff_top_s, ctop, col_ybot, 0);
                        return wh;
                }
        }
        if (!hit_door_arch && !(dsp == CELL_DOOR_TOP && doorposition[doornum] > 0))
                wallheight[pixx] = wh;

        doorpage = GetDoorPage(dsp, doornum, true);

        {
                int door_top = cur_ceilz, door_top_b = cur_ceilz;
                int door_bot = cur_floorz;
                int lift = 0;
                int orig_ytop = col_ytop, orig_ybot = col_ybot;
                boolean save_nosm = col_no_span_mark;
                boolean has_cutout = (opt_arc && opt_high_ceil && xtile >= 0 && xtile < mapwidth && dty >= 0 && dty < mapheight &&
                                      (tileheight[xtile][dty].flags & TH_ARCH_CUTOUT));
                if (has_cutout)
                {
                        int u = (int)((yintercept >> 10) & 63);
                        door_top = cur_ceilz + arch_offset[u];
                }
                if (dsp == CELL_DOOR_TOP)
                {
                        lift = (int)(((long)(doorposition[doornum] + 1L) * (long)TILE_UNIT_HEIGHT) >> 16);
                        door_bot = cur_floorz + lift;
                }
                col_no_span_mark = true;
                col_dark_room = IsCellDark(xtile - xtilestep, dty);
                DrawDoorLeafSlice(dsp, doorpage, texture, door_bot, door_top, wh, lift);
                col_dark_room = false;
                {
                        int y_top_door = horiz_y - (int)(((long)(door_top - cur_viewz) * (long)wh) / 256L);
                        int y_bot_door_s = horiz_y - (int)(((long)(door_bot - cur_viewz) * (long)wh) / 256L) - 1;
                        int y_top_all = y_top_door;
                        if (door_has_back && (has_cutout || cur_viewz > door_top))
                        {
                                int u_b = (int)((door_back_y >> 10) & 63);
                                int tex_b, wh_b, y_top_b;
                                long sx_s = xintercept, sy_s = yintercept;
                                door_top_b = has_cutout ? (cur_ceilz + arch_offset[u_b]) : cur_ceilz;
                                if (dsp == CELL_DOOR_SPLIT)
                                {
                                        word half_open = doorposition[doornum] >> 1;
                                        word ub = (word)door_back_y;
                                        word u_tex = (ub < 0x8000u) ? (word)(ub + half_open) : (word)(ub - half_open);
                                        u_tex = (word)(u_tex + 0x8000u);
                                        tex_b = (u_tex >> 4) & 0xfc0;
                                }
                                else if (dsp == CELL_DOOR_TOP)
                                        tex_b = (door_back_y >> 4) & 0xfc0;
                                else
                                        tex_b = ((door_back_y - doorposition[doornum]) >> 4) & 0xfc0;
                                DrawCurvedDoorTopRim(dsp, doorpage, door_back_x, door_back_y, tex_b,
                                                     door_bot, door_top_b, lift, y_top_door,
                                                     IsCellDark(xtile - xtilestep, dty), false, has_cutout);
                                xintercept = door_back_x; yintercept = door_back_y;
                                wh_b = CalcHeight();
                                xintercept = sx_s; yintercept = sy_s;
                                if (wh_b <= 0) wh_b = 800;
                                y_top_b = horiz_y - (int)(((long)(door_top_b - cur_viewz) * (long)wh_b) / 256L);
                                if (y_top_b < y_top_all)
                                        y_top_all = y_top_b;
                        }
                        col_no_span_mark = save_nosm;
                        {
                                int span0 = (orig_ytop > y_top_all) ? orig_ytop : y_top_all;
                                int span1 = (orig_ybot < y_bot_door_s) ? orig_ybot : y_bot_door_s;
                                if (door_top > door_bot && span0 <= span1)
                                {
                                        col_skip_floor_span = (lift > 0);
                                        col_skip_ceil_span = false;
                                        MarkColDrawnSpan(pixx, span0, span1);
                                        col_skip_floor_span = false;
                                }
                        }
                }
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
                        wall_top = cur_ceilz + NicheArchOffset(arch_niche_tx, arch_niche_ty, (int)(((xintercept + texdelta) >> 10) & 63));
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
                        wall_top = cur_ceilz + NicheArchOffset(arch_niche_tx, arch_niche_ty, (int)(((yintercept + texdelta) >> 10) & 63));
                        if (wall_top > arch_niche_ceilz)
                                wall_top = arch_niche_ceilz;
                }
                col_dark_room = IsCellDark(xtile - xtilestep, (int)(yintercept >> TILESHIFT));
                DrawWallSlice(pixx, cur_floorz, wall_top, wh, Pages+(wallpic<<12)+texture, col_ytop, col_ybot);
                col_dark_room = false;
        }
}

void HitHorizBorder (void)
{
        tilehit = 1;
        HitHorizWall();
}

void HitVertBorder (void)
{
        tilehit = 1;
        HitVertWall();
}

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
static word sky_u_lut[MAXVIEWWIDTH];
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
                int r = (i * 2) / 31;
                int g = (i * 2) / 31;
                int b = 10 + (i * 16) / 31;
                sky_ramp[i] = FindClosestPaletteColor(r, g, b);
        }
        for (i = 0; i < 16; i++)
        {
                int r = 14 + (i * 45) / 15;
                int g = r;
                int b = r;
                moon_ramp[i] = FindClosestPaletteColor(r, g, b);
        }
        star_bright = FindClosestPaletteColor(54, 56, 61);
        star_dim = FindClosestPaletteColor(24, 24, 36);
        moon_mare = FindClosestPaletteColor(38, 38, 44);
        sky_flat_col = FindClosestPaletteColor(0, 0, 14);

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
        max_pg = (PMSpriteStart < MAXWALLTILES * 2) ? PMSpriteStart : (MAXWALLTILES * 2);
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
                if ((sr | sg | sb) == 0)
                {
                        int n = 0;
                        for (u = 0; u < 64; u++)
                        {
                                for (r = 0; r < 64; r++)
                                {
                                        byte c = p[(u << 6) + r];
                                        int cr = (int)gamepal[c * 3];
                                        int cg = (int)gamepal[c * 3 + 1];
                                        int cb = (int)gamepal[c * 3 + 2];
                                        if ((cr | cg | cb) != 0)
                                        {
                                                sr += cr; sg += cg; sb += cb;
                                                n++;
                                        }
                                }
                        }
                        if (n > 0)
                                tex_avg_color[pg] = FindClosestPaletteColor(sr / n, sg / n, sb / n);
                        else
                                tex_avg_color[pg] = 0;
                }
                else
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
                if (pg >= 0 && pg < MAXWALLTILES * 2)
                        return tex_avg_color[pg];
        }
        if (tex >= &doortop_rot_tex[0][0] && tex < (&doortop_rot_tex[0][0] + 8 * 4096))
        {
                int idx = (int)((tex - &doortop_rot_tex[0][0]) >> 12);
                int pg = DOORWALL + idx;
                if (pg >= 0 && pg < MAXWALLTILES * 2)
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
        {
                static const double g_mul[3] = { 1.12, 1.25, 1.42 };
                static const int g_add_r[3]  = { 3, 6, 10 };
                static const int g_add_g[3]  = { 2, 5, 9 };
                static const int g_add_b[3]  = { 1, 3, 6 };
                int l;
                for (l = 0; l < 3; l++)
                {
                        for (i = 0; i < 256; i++)
                        {
                                int r = (int)((double)gamepal[i * 3] * g_mul[l]) + g_add_r[l];
                                int g = (int)((double)gamepal[i * 3 + 1] * g_mul[l]) + g_add_g[l];
                                int b = (int)((double)gamepal[i * 3 + 2] * g_mul[l]) + g_add_b[l];
                                if (r > 63) r = 63;
                                if (g > 63) g = 63;
                                if (b > 63) b = 63;
                                light_glow_lut[l][i] = FindClosestPaletteColor(r, g, b);
                        }
                }
        }
        {
                static const int sh_pct[SHADOW_LEVELS] = { 34, 42, 51, 60, 69, 78, 86, 93 };
                int sl;
                for (sl = 0; sl < SHADOW_LEVELS; sl++)
                {
                        for (i = 0; i < 256; i++)
                        {
                                shadow_lut[sl][i] = FindClosestPaletteColor(
                                        ((int)gamepal[i * 3] * sh_pct[sl]) / 100,
                                        ((int)gamepal[i * 3 + 1] * sh_pct[sl]) / 100,
                                        ((int)gamepal[i * 3 + 2] * sh_pct[sl]) / 100);
                        }
                }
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

#ifdef USE_ASM
static unsigned long blend_hash_keys[65536];
static byte blend_hash_vals[65536];

static void BuildFullBlend50LUT(void)
{
        static int pal_r[256], pal_g[256], pal_b[256];
        int sorted_idx[256];
        int r_start[65];
        int i, j, k;
        if (blend50_full_built)
                return;
        for (i = 0; i < 256; i++)
        {
                pal_r[i] = (int)gamepal[i * 3];
                pal_g[i] = (int)gamepal[i * 3 + 1];
                pal_b[i] = (int)gamepal[i * 3 + 2];
                sorted_idx[i] = i;
        }
        for (i = 0; i < 255; i++)
        {
                for (j = i + 1; j < 256; j++)
                {
                        if (pal_r[sorted_idx[j]] < pal_r[sorted_idx[i]])
                        {
                                int t = sorted_idx[i];
                                sorted_idx[i] = sorted_idx[j];
                                sorted_idx[j] = t;
                        }
                }
        }
        k = 0;
        for (i = 0; i <= 64; i++)
        {
                while (k < 256 && pal_r[sorted_idx[k]] < i)
                        k++;
                r_start[i] = k;
        }
        memset(blend_hash_keys, 0, sizeof(blend_hash_keys));
        for (i = 0; i < 256; i++)
        {
                int ri = pal_r[i], gi = pal_g[i], bi = pal_b[i];
                blend50_lut[i][i] = (byte)i;
                for (j = i + 1; j < 256; j++)
                {
                        byte res;
                        if (blend50_valid[i][j >> 3] & (1 << (j & 7)))
                                res = blend50_lut[i][j];
                        else
                        {
                                int rm = (ri + pal_r[j]) >> 1;
                                int gm = (gi + pal_g[j]) >> 1;
                                int bm = (bi + pal_b[j]) >> 1;
                                unsigned long key = (unsigned long)(((rm & 63) << 12) | ((gm & 63) << 6) | (bm & 63)) + 1UL;
                                unsigned int h = (unsigned int)((rm * 4099 + gm * 67 + bm) & 65535);
                                while (blend_hash_keys[h] != 0UL && blend_hash_keys[h] != key)
                                        h = (h + 1U) & 65535U;
                                if (blend_hash_keys[h] == key)
                                {
                                        res = blend_hash_vals[h];
                                }
                                else
                                {
                                        int best_dist = 0x7fffffff;
                                        byte best = 0;
                                        int mid = r_start[(rm < 64) ? rm : 63];
                                        int lo = mid - 1, hi = mid;
                                        while (lo >= 0 || hi < 256)
                                        {
                                                if (hi < 256)
                                                {
                                                        int idx = sorted_idx[hi];
                                                        int dr = rm - pal_r[idx];
                                                        if (dr * dr > best_dist)
                                                                hi = 256;
                                                        else
                                                        {
                                                                int dg = gm - pal_g[idx];
                                                                int db = bm - pal_b[idx];
                                                                int d = dr * dr + dg * dg + db * db;
                                                                if (d < best_dist || (d == best_dist && idx < (int)best))
                                                                {
                                                                        best_dist = d;
                                                                        best = (byte)idx;
                                                                }
                                                                hi++;
                                                        }
                                                }
                                                if (lo >= 0)
                                                {
                                                        int idx = sorted_idx[lo];
                                                        int dr = rm - pal_r[idx];
                                                        if (dr * dr > best_dist)
                                                                lo = -1;
                                                        else
                                                        {
                                                                int dg = gm - pal_g[idx];
                                                                int db = bm - pal_b[idx];
                                                                int d = dr * dr + dg * dg + db * db;
                                                                if (d < best_dist || (d == best_dist && idx < (int)best))
                                                                {
                                                                        best_dist = d;
                                                                        best = (byte)idx;
                                                                }
                                                                lo--;
                                                        }
                                                }
                                        }
                                        res = best;
                                        blend_hash_keys[h] = key;
                                        blend_hash_vals[h] = res;
                                }
                        }
                        blend50_lut[i][j] = res;
                        blend50_lut[j][i] = res;
                }
                memset(blend50_valid[i], 0xFF, 32);
        }
        blend50_full_built = true;
}
#endif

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
        int row_bytes = viewwidth;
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
                                dst += 320;
                        }
                        for (y = half_h; y < viewheight; y++)
                        {
                                memset(dst, floor_col, row_bytes);
                                dst += 320;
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
                        dst += 320;
                }
                for (y = half_h; y < viewheight; y++)
                {
                        int sy = base_half + (y - half_h);
                        if (sy >= viewheight) sy = viewheight - 1;
                        memset(dst, floor_row_col[sy], row_bytes);
                        dst += 320;
                }
        }
}

static long unit_plane_dist16[MAXSCANLINES];
static long unit_plane_step1024[MAXSCANLINES];
static byte *eq_ceil_lit[MAXSCANLINES];
static byte *eq_ceil_dark[MAXSCANLINES];
static byte *eq_floor_lit[MAXSCANLINES];
static byte *eq_floor_dark[MAXSCANLINES];
static signed char eq_ceil_shade[MAXSCANLINES];
static signed char eq_floor_shade[MAXSCANLINES];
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
                eq_ceil_shade[dy] = 1;
                eq_floor_shade[dy] = -1;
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
                        eq_ceil_shade[dy] = (signed char)sc;
                        eq_floor_shade[dy] = (signed char)sf;
                }
        }

        plane_lut_vh = viewheight;
        plane_lut_vw = viewwidth;
        plane_lut_hn = heightnumerator;
        plane_lut_sc = scale;
        plane_lut_opt = opt_planes;
}

static inline int IsCeilSpanUncov(int x, int y, int ci_req)
{
        int cnt = col_ceil_cnt[x];
        int k;
        for (k = 0; k < cnt; k++)
                if ((ci_req < 0 || col_ceil_ci[x][k] == (byte)ci_req) &&
                    y >= col_ceil_y0[x][k] && y <= col_ceil_y1[x][k])
                        return 1;
        return 0;
}

static inline int IsFloorSpanUncov(int x, int y, int fi_req)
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
                           byte *const *tile_ftex, const byte *area_dark,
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
                                int t_idx = (ty << mapshift) + tx;
                                word atile = *(mapsegs[0] + t_idx);
                                if (atile >= AREATILE && atile < AREATILE + NUMAREAS)
                                {
                                        int a = atile - AREATILE;
                                        cur_ftex = tile_ftex[t_idx];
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

static int EvalFloorShadowAt(long fx64, long fy64, short fz64, int tx, int ty)
{
        int i, best = -1;
        boolean dark_cell = IsDarkShadowCell(tx, ty);
        for (i = 0; i < floor_shadow_cnt; i++)
        {
                const floor_shadow_t *fs = &floor_shadows[i];
                if (fs->floor_z != fz64)
                        continue;
                if (tx < fs->min_tx || tx > fs->max_tx || ty < fs->min_ty || ty > fs->max_ty)
                        continue;

                if (fs->is_contact)
                {
                        long dx, dy, r2;
                        if (fs->is_contact == 1 && IsCellDark(tx, ty) && !(tileheight[tx][ty].flags & TH_SKY) &&
                            *(mapsegs[0] + (ty << mapshift) + tx) != (word)(AREATILE + 2))
                                continue;
                        if (fs->is_contact == 2 && !dark_cell)
                                continue;
                        dx = fx64 - fs->lx64;
                        dy = fy64 - fs->ly64;
                        if (dx < -32L || dx > 32L || dy < -32L || dy > 32L)
                                continue;
                        r2 = dx * dx + dy * dy;
                        if (r2 <= fs->contact_r2_i)
                        {
                                boolean inner = (boolean)(r2 <= fs->contact_r2_half_i);
                                int s = inner ? 3 : 6;
                                s += (int)fs->fade_shift;
                                if (fs->is_contact == 2 && inner && s >= SHADOW_LEVELS)
                                        s = SHADOW_LEVELS - 1;
                                if (s < SHADOW_LEVELS && (best < 0 || s < best))
                                        best = s;
                        }
                        continue;
                }

                if (!dark_cell)
                        continue;
                {
                        long dx = fx64 - fs->lx64;
                        long dy = fy64 - fs->ly64;
                        long fwd14, t_fp, side14, sv, zc13, dz13, dz9, vv, r2;
                        int u, v, idx, bot_r;
                        if (dx < -640L || dx > 640L || dy < -640L || dy > 640L)
                                continue;
                        fwd14 = dx * fs->ux_fp + dy * fs->uy_fp;
                        if (fwd14 < fs->d_xy_min_fp || fwd14 > fs->max_fwd_fp)
                                continue;
                        if (fwd14 > fs->d_xy_fp)
                        {
                                long fden = fwd14 >> 6;
                                if (fden <= 0L) continue;
                                t_fp = fs->d_xy_num / fden;
                                if (t_fp > 8192L) t_fp = 8192L;
                        }
                        else
                                t_fp = 8192L;
                        side14 = dx * fs->rx_fp + dy * fs->ry_fp;
                        sv = (side14 >> 7) * t_fp;
                        u = 32 + ((sv >= 0L) ? (int)((sv + 524288L) >> 20) : -(int)((-sv + 524288L) >> 20));
                        if (u < (int)fs->fc->sh_min_u || u > (int)fs->fc->sh_max_u)
                                continue;
                        bot_r = (fs->fc->sh_bot_row > 0) ? (int)fs->fc->sh_bot_row : 63;
                        zc13 = ((long)fs->lz << 13) + ((long)fz64 - (long)fs->lz) * t_fp;
                        dz13 = zc13 - ((long)fs->cz64 << 13);
                        if (dz13 < -((long)fs->h_spr << 14) || dz13 > ((long)fs->h_spr << 15))
                                continue;
                        dz9 = dz13 >> 4;
                        vv = dz9 * fs->bot_r_inv_h_fp;
                        v = bot_r - ((vv >= 0L) ? (int)((vv + 1048576L) >> 21) : -(int)((-vv + 1048576L) >> 21));
                        if (v < (int)fs->fc->sh_top_row || v > bot_r)
                                continue;
                        idx = (v << 6) + u;
                        if (fs->fc->sh_mask[idx >> 3] & (1 << (idx & 7)))
                        {
                                int s;
                                if (!fs->solid_src)
                                {
                                        if (!CachedShadowLOS(0, i, fs->lx64, fs->ly64, (long)fs->lz, fx64, fy64, (long)fz64))
                                                continue;
                                }
                                else
                                {
                                        if (!CachedShadowLOS(0, i, fs->src_x64, fs->src_y64, (long)fs->cz64 + 8L, fx64, fy64, (long)fz64))
                                                continue;
                                }
                                r2 = dx * dx + dy * dy;
                                s = ShadowStrengthAtR2(r2, fs->sh_r2_thresh);
                                if (s >= 0)
                                {
                                        s += (int)fs->fade_shift;
                                        if (s < SHADOW_LEVELS && (best < 0 || s < best))
                                                best = s;
                                        if (best == 0)
                                                return 0;
                                }
                        }
                }
        }
        return best;
}

static boolean IsPlaneTileDark(int t_idx, const byte *area_dark)
{
        word atile = *(mapsegs[0] + t_idx);
        if (atile >= AREATILE && atile < AREATILE + NUMAREAS)
                return (area_dark[atile - AREATILE] != 0);
        if (player && player->areanumber < NUMAREAS)
                return (area_dark[player->areanumber] != 0);
        return false;
}

static void PatchFloorShadowSpan(byte *dst, int count, long wx, long wy,
                                 long step4_x, long step4_y, long z_plane,
                                 byte *const *tile_ptrs, const byte *area_dark,
                                 int base_shade)
{
        int xb, prev_tx = -1, prev_ty = -1;
        boolean cur_has_sh = false;
        if (count <= 0 || !opt_shadows || floor_shadow_cnt <= 0)
                return;
        {
                long wx_end = wx + (long)(count - 1) * step4_x;
                long wy_end = wy + (long)(count - 1) * step4_y;
                int span_tx0 = (int)(((wx < wx_end) ? wx : wx_end) >> 16);
                int span_tx1 = (int)(((wx > wx_end) ? wx : wx_end) >> 16);
                int span_ty0 = (int)(((wy < wy_end) ? wy : wy_end) >> 16);
                int span_ty1 = (int)(((wy > wy_end) ? wy : wy_end) >> 16);
                boolean any_fs = false;
                int si;
                for (si = 0; si < floor_shadow_cnt; si++)
                {
                        const floor_shadow_t *fs;
                        if (!frame_fs_vis[si])
                                continue;
                        fs = &floor_shadows[si];
                        if (fs->max_tx < span_tx0 || fs->min_tx > span_tx1 ||
                            fs->max_ty < span_ty0 || fs->min_ty > span_ty1)
                                continue;
                        if (fs->floor_z != (short)z_plane &&
                            (fs->is_contact ||
                             (short)z_plane < fs->floor_z - 16 ||
                             z_plane >= (long)fs->lz ||
                             z_plane >= (long)fs->cz64 + (long)fs->h_spr))
                                continue;
                        any_fs = true;
                        break;
                }
                if (!any_fs)
                        return;
        }
        for (xb = 0; xb < count; xb++)
        {
                int tx = (int)(wx >> 16);
                int ty = (int)(wy >> 16);
                if (tx != prev_tx || ty != prev_ty)
                {
                        prev_tx = tx;
                        prev_ty = ty;
                        cur_has_sh = ((unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight &&
                                      floor_shadow_tile[tx][ty] != 0);
                }
                if (cur_has_sh)
                {
                        long fx64 = wx >> 10;
                        long fy64 = wy >> 10;
                        int sh_str = EvalFloorShadowAt(fx64, fy64, (short)z_plane, tx, ty);
                        if (sh_str >= 0)
                        {
                                int t_idx = (ty << mapshift) + tx;
                                byte *ftex = tile_ptrs[t_idx];
                                byte col = ftex[((wx >> 4) & 0xfc0) + ((wy >> 10) & 63)];
                                boolean is_d = IsPlaneTileDark(t_idx, area_dark);
                                int boost = (frame_pl_vis_any && light_tile_mask[tx][ty])
                                          ? EvalPointLightBoost(fx64, fy64, z_plane, tx, ty) : 0;
                                byte *slut = GetPointLightLUT(base_shade, is_d, boost);
                                if (slut)
                                        col = slut[col];
                                dst[xb] = shadow_lut[sh_str][col];
                        }
                }
                wx += step4_x;
                wy += step4_y;
        }
}


static void PatchCeilShadowSpan(byte *dst, int count, long wx, long wy,
                                long step4_x, long step4_y, long z_plane)
{
        int xb, prev_tx = -1, prev_ty = -1;
        boolean cur_has_sh = false;
        if (count <= 0 || !opt_shadows || wall_shadow_cnt <= 0)
                return;
        {
                long wx_end = wx + (long)(count - 1) * step4_x;
                long wy_end = wy + (long)(count - 1) * step4_y;
                int span_tx0 = (int)(((wx < wx_end) ? wx : wx_end) >> 16);
                int span_tx1 = (int)(((wx > wx_end) ? wx : wx_end) >> 16);
                int span_ty0 = (int)(((wy < wy_end) ? wy : wy_end) >> 16);
                int span_ty1 = (int)(((wy > wy_end) ? wy : wy_end) >> 16);
                boolean any_ws = false;
                int wi;
                for (wi = 0; wi < wall_shadow_cnt; wi++)
                {
                        const wall_shadow_t *ws;
                        if (!frame_ws_vis[wi])
                                continue;
                        ws = &wall_shadows[wi];
                        if (ws->max_tx < span_tx0 || ws->min_tx > span_tx1 ||
                            ws->max_ty < span_ty0 || ws->min_ty > span_ty1)
                                continue;
                        if (ws->skip_above || (long)ws->lz >= z_plane)
                                continue;
                        any_ws = true;
                        break;
                }
                if (!any_ws)
                        return;
        }
        for (xb = 0; xb < count; xb++)
        {
                int tx = (int)(wx >> 16);
                int ty = (int)(wy >> 16);
                if (tx != prev_tx || ty != prev_ty)
                {
                        prev_tx = tx;
                        prev_ty = ty;
                        cur_has_sh = ((unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight &&
                                      ceil_shadow_tile[tx][ty] != 0);
                }
                if (cur_has_sh)
                {
                        long cx64 = wx >> 10;
                        long cy64 = wy >> 10;
                        int sh_str = EvalWallShadowAtPoint(cx64, cy64, z_plane, tx, ty, cx64, cy64);
                        if (sh_str >= 0)
                                dst[xb] = shadow_lut[sh_str][dst[xb]];
                }
                wx += step4_x;
                wy += step4_y;
        }
}


static void UpdateLayerPLCache(long z_plane)
{
        int i;
        if (layer_pl_z_cached == z_plane)
                return;
        layer_pl_z_cached = z_plane;
        for (i = 0; i < point_light_cnt; i++)
        {
                long dz;
                if (!frame_pl_vis[i])
                {
                        layer_pl_ok[i] = 0;
                        layer_pl_r2[i] = -1L;
                        continue;
                }
                dz = z_plane - (long)point_lights[i].wz;
                if (dz >= -160L && dz <= 160L)
                {
                        long dz2 = (dz >> 1) * (dz >> 1);
                        if (dz2 <= 9216L)
                        {
                                layer_pl_ok[i] = 1;
                                layer_pl_r2[i] = 9216L - dz2;
                                layer_asm_pl[i].x64 = point_lights[i].x64;
                                layer_asm_pl[i].y64 = point_lights[i].y64;
                                layer_asm_pl[i].r2  = 9216L - dz2;
                                layer_asm_pl[i].dz2 = dz2;
                                continue;
                        }
                }
                layer_pl_ok[i] = 0;
                layer_pl_r2[i] = -1L;
        }
}

static void PatchPointLightPlaneSpan(byte *dst, int count, long wx, long wy,
                                     long step4_x, long step4_y, long z_plane,
                                     byte *const *tile_ptrs, const byte *area_dark,
                                     int base_shade)
{
        int xb, i;
        long wx_end, wy_end, span_x0, span_x1, span_y0, span_y1;
        boolean any_overlap = false;
        int prev_tx = -1, prev_ty = -1;
        int active_cnt = 0;
        byte overflow_mode = 0;
        byte active_ids[MAX_TILE_LIGHTS];
        byte active_rval[MAX_TILE_LIGHTS];
        long active_r2[MAX_TILE_LIGHTS];
        long active_dz2[MAX_TILE_LIGHTS];
        byte *cur_ftex = NULL;
        boolean cur_is_d = false;
        byte cur_sp = 0;

        if (count <= 0)
        {
                (void)z_plane;
                return;
        }
        (void)z_plane;

        wx_end = wx + (long)(count - 1) * step4_x;
        wy_end = wy + (long)(count - 1) * step4_y;
        span_x0 = ((wx < wx_end) ? wx : wx_end) >> 10;
        span_x1 = (((wx > wx_end) ? wx : wx_end) >> 10) + 1L;
        span_y0 = ((wy < wy_end) ? wy : wy_end) >> 10;
        span_y1 = (((wy > wy_end) ? wy : wy_end) >> 10) + 1L;

        for (i = 0; i < point_light_cnt; i++)
        {
                const pointlight_t *pl;
                if (!frame_pl_vis[i] || !layer_pl_ok[i])
                        continue;
                pl = &point_lights[i];
                if (pl->x64 + 96L >= span_x0 && pl->x64 - 96L <= span_x1 &&
                    pl->y64 + 96L >= span_y0 && pl->y64 - 96L <= span_y1)
                {
                        any_overlap = true;
                        break;
                }
        }
        if (!any_overlap)
                return;

#ifdef USE_ASM
        {
                const byte *luts6[6];
                int p_dark = (player && player->areanumber < NUMAREAS && area_dark[player->areanumber]) ? 1 : 0;
                luts6[0] = GetPointLightLUT(base_shade, false, 1);
                luts6[1] = GetPointLightLUT(base_shade, false, 2);
                luts6[2] = GetPointLightLUT(base_shade, false, 3);
                luts6[3] = GetPointLightLUT(base_shade, true, 1);
                luts6[4] = GetPointLightLUT(base_shade, true, 2);
                luts6[5] = GetPointLightLUT(base_shade, true, 3);
                if (AsmPatchPointLightSpan(dst, count, wx, wy, step4_x, step4_y,
                                           tile_ptrs, mapsegs[0], area_dark, luts6,
                                           layer_asm_pl, layer_pl_ok,
                                           &tile_light_cnt[0][0], &tile_light_ids[0][0][0],
                                           &tile_light_rval2[0][0], p_dark))
                        return;
        }
#endif

        for (xb = 0; xb < count; xb++)
        {
                int tx = (int)(wx >> 16);
                int ty = (int)(wy >> 16);
                if (tx != prev_tx || ty != prev_ty)
                {
                        prev_tx = tx;
                        prev_ty = ty;
                        active_cnt = 0;
                        overflow_mode = 0;
                        if ((unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight)
                        {
                                byte tcnt = tile_light_cnt[tx][ty];
                                if (tcnt == 255)
                                {
                                        int t_idx = (ty << mapshift) + tx;
                                        overflow_mode = 1;
                                        cur_ftex = tile_ptrs[t_idx];
                                        cur_is_d = IsPlaneTileDark(t_idx, area_dark);
                                }
                                else if (tcnt > 0)
                                {
                                        int k;
                                        for (k = 0; k < (int)tcnt; k++)
                                        {
                                                byte li = tile_light_ids[tx][ty][k];
                                                if (layer_pl_ok[li])
                                                {
                                                        const pointlight_t *pl = &point_lights[li];
                                                        int dx_t = tx - (int)pl->tx;
                                                        int dy_t = ty - (int)pl->ty;
                                                        active_ids[active_cnt] = li;
                                                        active_rval[active_cnt] = pl->reach[dy_t + 2][dx_t + 2];
                                                        active_r2[active_cnt] = layer_pl_r2[li];
                                                        active_dz2[active_cnt] = 9216L - layer_pl_r2[li];
                                                        active_cnt++;
                                                }
                                        }
                                        if (active_cnt > 0)
                                        {
                                                int t_idx = (ty << mapshift) + tx;
                                                cur_ftex = tile_ptrs[t_idx];
                                                cur_is_d = IsPlaneTileDark(t_idx, area_dark);
                                                cur_sp = tileheight[tx][ty].special;
                                        }
                                }
                        }
                }
                if (overflow_mode)
                {
                        int boost = EvalPointLightBoost(wx >> 10, wy >> 10, z_plane, tx, ty);
                        if (boost > 0)
                        {
                                byte col = cur_ftex[((wx >> 4) & 0xfc0) + ((wy >> 10) & 63)];
                                byte *slut = GetPointLightLUT(base_shade, cur_is_d, boost);
                                if (slut) col = slut[col];
                                dst[xb] = col;
                        }
                }
                else if (active_cnt > 0)
                {
                        long x64 = wx >> 10;
                        long y64 = wy >> 10;
                        int k, best = 0;
                        for (k = 0; k < active_cnt; k++)
                        {
                                const pointlight_t *pl = &point_lights[active_ids[k]];
                                long dx = x64 - pl->x64;
                                long dy, r2;
                                if (dx < -96L || dx > 96L) continue;
                                dy = y64 - pl->y64;
                                if (dy < -96L || dy > 96L) continue;
                                r2 = dx * dx + dy * dy;
                                if (r2 <= active_r2[k])
                                {
                                        long d2 = r2 + active_dz2[k];
                                        int nb = (d2 <= 1024L) ? 3 : ((d2 <= 4096L) ? 2 : 1);
                                        if (nb <= best)
                                                continue;
                                        if (active_rval[k] == 2 &&
                                            (tx != (int)pl->tx || ty != (int)pl->ty ||
                                             cur_sp == CELL_WALL_NICHE || cur_sp == CELL_DIAG45))
                                        {
                                                if (!IsPointLightVisible2D((int)pl->tx, (int)pl->ty, pl->x64, pl->y64, x64, y64))
                                                        continue;
                                        }
                                        if (pl_has_bridge[active_ids[k]] &&
                                            IsPointLightBridgeBlocked((int)active_ids[k], x64, y64, z_plane))
                                                continue;
                                        best = nb;
                                        if (best == 3) break;
                                }
                        }
                        if (best > 0)
                        {
                                byte col = cur_ftex[((wx >> 4) & 0xfc0) + ((wy >> 10) & 63)];
                                byte *slut = GetPointLightLUT(base_shade, cur_is_d, best);
                                if (slut)
                                        col = slut[col];
                                dst[xb] = col;
                        }
                }
                wx += step4_x;
                wy += step4_y;
        }
}


static void PatchMovingTrapdoorSpan(byte *dst, int count, long wx, long wy,
                                    long step4_x, long step4_y, long z_plane,
                                    byte **tile_ptrs, const byte *tile_avg,
                                    const byte *area_dark, byte *lit_slut, byte *dark_slut,
                                    int base_shade, boolean allow_shadow, byte dbg_c)
{
        int xb;
        for (xb = 0; xb < count; xb++)
        {
                int tx = (int)(wx >> 16);
                int ty = (int)(wy >> 16);
                if ((unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight &&
                    tileheight[tx][ty].special == CELL_TRAPDOOR)
                {
                        byte tdid = trapdoor_map[tx][ty];
                        if (tdid > 0 && tdid <= (byte)trapdoornum &&
                            trapdoorlist[tdid - 1].frac > 0 && trapdoorlist[tdid - 1].frac < 65535)
                        {
                                int t_idx = (ty << mapshift) + tx;
                                word atile = *(mapsegs[0] + t_idx);
                                if (atile >= AREATILE && atile < AREATILE + NUMAREAS)
                                {
                                        if (opt_notex)
                                        {
                                                dst[xb] = dbg_c ? dbg_c : tile_avg[t_idx];
                                        }
                                        else
                                        {
                                                long udx = 0, udy = 0;
                                                long swx, swy;
                                                long px64 = wx >> 10, py64 = wy >> 10;
                                                boolean is_d = (area_dark[atile - AREATILE] != 0);
                                                byte *ftex = tile_ptrs[t_idx];
                                                int boost = (opt_lights && light_tile_mask[tx][ty])
                                                            ? EvalPointLightBoost(px64, py64, z_plane, tx, ty) : 0;
                                                byte *slut = (boost > 0)
                                                             ? GetPointLightLUT(base_shade, is_d, boost)
                                                             : (is_d ? dark_slut : lit_slut);
                                                byte col;
                                                GetTrapdoorTileUVOffset(tx, ty, wx, wy, &udx, &udy);
                                                swx = wx + udx;
                                                swy = wy + udy;
                                                col = ftex[((swx >> 4) & 0xfc0) + ((swy >> 10) & 63)];
                                                if (slut) col = slut[col];
                                                if (allow_shadow && opt_shadows && floor_shadow_tile[tx][ty])
                                                {
                                                        int sh = EvalFloorShadowAt(px64, py64, (short)z_plane, tx, ty);
                                                        if (sh >= 0) col = shadow_lut[sh][col];
                                                }
                                                dst[xb] = col;
                                        }
                                }
                        }
                }
                wx += step4_x;
                wy += step4_y;
        }
}


static const floorspr_cache_t *GetFloorSpriteBitmap(short shapenum)
{
        int i;
        t_compshape *shape;
        floorspr_cache_t *fc;
        if (shapenum < 0)
                return NULL;
        if (Pages != floorspr_pages_ptr)
        {
                floorspr_cache_cnt = 0;
                floorspr_pages_ptr = Pages;
        }
        for (i = 0; i < floorspr_cache_cnt; i++)
        {
                if (floorspr_cache[i].shapenum == shapenum)
                        return &floorspr_cache[i];
        }
        if (floorspr_cache_cnt >= MAX_FSPR_CACHE)
                return NULL;
        fc = &floorspr_cache[floorspr_cache_cnt++];
        fc->shapenum = shapenum;
        fc->top_row = 64;
        fc->bot_row = 0;
        fc->min_u = 64;
        fc->max_u = 0;
        memset(fc->pix, 0, sizeof(fc->pix));
        memset(fc->mask, 0, sizeof(fc->mask));

        shape = (t_compshape *)(Pages + ((PMSpriteStart + shapenum) << 12));
        for (i = (int)shape->leftpix; i <= (int)shape->rightpix; i++)
        {
                word *line;
                if ((unsigned)i >= 64U)
                        continue;
                line = (word *)((byte *)shape + shape->dataofs[i - shape->leftpix]);
                while (*line)
                {
                        int starty = (*(line + 2)) >> 1;
                        int endy = (*line) >> 1;
                        short newstart = (short)(*(line + 1));
                        int j;
                        for (j = starty; j < endy; j++)
                        {
                                int idx;
                                if ((unsigned)j >= 64U)
                                        continue;
                                if (j < (int)fc->top_row) fc->top_row = (byte)j;
                                if (j > (int)fc->bot_row) fc->bot_row = (byte)j;
                                if (i < (int)fc->min_u)   fc->min_u = (byte)i;
                                if (i > (int)fc->max_u)   fc->max_u = (byte)i;
                                idx = (j << 6) + i;
                                fc->pix[idx] = ((byte *)shape)[newstart + j];
                                fc->mask[idx >> 3] |= (byte)(1 << (idx & 7));
                        }
                        line += 3;
                }
        }
        memcpy(fc->sh_mask, fc->mask, sizeof(fc->sh_mask));
        {
                int r, c, had_sym_shadow = 0;
                for (r = (int)fc->top_row; r <= (int)fc->bot_row; r++)
                {
                        int row_base = r << 6;
                        for (c = (int)fc->min_u; c <= (int)fc->max_u; c++)
                        {
                                int idx = row_base + c;
                                if ((fc->sh_mask[idx >> 3] & (1 << (idx & 7))) && fc->pix[idx] == SPR_SHADOW_IDX)
                                {
                                        fc->sh_mask[idx >> 3] &= (byte)~(1 << (idx & 7));
                                        had_sym_shadow = 1;
                                }
                        }
                }
                if (had_sym_shadow)
                {
                        int smin_u = 64, smax_u = 0, stop_r = 64, sbot_r = 0;
                        for (r = (int)fc->top_row; r <= (int)fc->bot_row; r++)
                        {
                                int row_base = r << 6;
                                for (c = (int)fc->min_u; c <= (int)fc->max_u; c++)
                                {
                                        int idx = row_base + c;
                                        if (fc->sh_mask[idx >> 3] & (1 << (idx & 7)))
                                        {
                                                if (r < stop_r) stop_r = r;
                                                if (r > sbot_r) sbot_r = r;
                                                if (c < smin_u) smin_u = c;
                                                if (c > smax_u) smax_u = c;
                                        }
                                }
                        }
                        if (stop_r <= sbot_r && smin_u <= smax_u)
                        {
                                fc->sh_top_row = (byte)stop_r;
                                fc->sh_bot_row = (byte)sbot_r;
                                fc->sh_min_u = (byte)smin_u;
                                fc->sh_max_u = (byte)smax_u;
                        }
                        else
                        {
                                fc->sh_top_row = 64; fc->sh_bot_row = 0;
                                fc->sh_min_u = 64;   fc->sh_max_u = 0;
                        }
                }
                else
                {
                        fc->sh_top_row = fc->top_row;
                        fc->sh_bot_row = fc->bot_row;
                        fc->sh_min_u = fc->min_u;
                        fc->sh_max_u = fc->max_u;
                }
        }
        if (fc->top_row < 55 && fc->bot_row >= 58 && fc->min_u <= fc->max_u)
        {
                int r, c, bmin_u = 64, bmax_u = -1;
                int r_start = ((int)fc->top_row > 50) ? (int)fc->top_row : 50;
                for (r = r_start; r <= 57; r++)
                {
                        int row_base = r << 6;
                        for (c = (int)fc->min_u; c <= (int)fc->max_u; c++)
                        {
                                int idx = row_base + c;
                                if (fc->mask[idx >> 3] & (1 << (idx & 7)))
                                {
                                        if (c < bmin_u) bmin_u = c;
                                        if (c > bmax_u) bmax_u = c;
                                }
                        }
                }
                if (bmin_u <= bmax_u)
                {
                        int smin_u = 64, smax_u = 0, stop_r = 64, sbot_r = 0;
                        for (r = 58; r <= (int)fc->bot_row; r++)
                        {
                                int row_base = r << 6;
                                for (c = (int)fc->min_u; c <= (int)fc->max_u; c++)
                                {
                                        int idx = row_base + c;
                                        if ((fc->sh_mask[idx >> 3] & (1 << (idx & 7))) && (c < bmin_u || c > bmax_u))
                                        {
                                                byte pcol = fc->pix[idx];
                                                if (pcol == 0 || (pcol >= 24 && pcol <= 31))
                                                        fc->sh_mask[idx >> 3] &= (byte)~(1 << (idx & 7));
                                        }
                                }
                        }
                        for (r = (int)fc->top_row; r <= (int)fc->bot_row; r++)
                        {
                                int row_base = r << 6;
                                for (c = (int)fc->min_u; c <= (int)fc->max_u; c++)
                                {
                                        int idx = row_base + c;
                                        if (fc->sh_mask[idx >> 3] & (1 << (idx & 7)))
                                        {
                                                if (r < stop_r) stop_r = r;
                                                if (r > sbot_r) sbot_r = r;
                                                if (c < smin_u) smin_u = c;
                                                if (c > smax_u) smax_u = c;
                                        }
                                }
                        }
                        if (stop_r <= sbot_r && smin_u <= smax_u)
                        {
                                int foot_start = sbot_r - 12;
                                int fmin_u = 64, fmax_u = -1;
                                double hw, fw;
                                fc->sh_top_row = (byte)stop_r;
                                fc->sh_bot_row = (byte)sbot_r;
                                fc->sh_min_u = (byte)smin_u;
                                fc->sh_max_u = (byte)smax_u;
                                if (foot_start < stop_r) foot_start = stop_r;
                                for (r = foot_start; r <= sbot_r; r++)
                                {
                                        int rb = r << 6;
                                        for (c = smin_u; c <= smax_u; c++)
                                        {
                                                int idx = rb + c;
                                                if (fc->sh_mask[idx >> 3] & (1 << (idx & 7)))
                                                {
                                                        if (c < fmin_u) fmin_u = c;
                                                        if (c > fmax_u) fmax_u = c;
                                                }
                                        }
                                }
                                if (fmin_u > fmax_u) { fmin_u = smin_u; fmax_u = smax_u; }
                                hw = 0.85 * (0.5 * (double)(smax_u - smin_u + 1)) + 4.0;
                                fw = 0.70 * (double)(fmax_u - fmin_u + 1) + 4.0;
                                if (fw > hw) hw = fw;
                                if (hw < 15.0) hw = 15.0;
                                if (hw > 28.0) hw = 28.0;
                                fc->contact_rad = hw;
                        }
                }
        }
        return fc;
}

static boolean LightHasLOS3D(long lx64, long ly64, long lz64, long tx64, long ty64, long tz64)
{
        long dx = tx64 - lx64, dy = ty64 - ly64, dz = tz64 - lz64;
        long adx = (dx < 0) ? -dx : dx, ady = (dy < 0) ? -dy : dy;
        long dmax = (adx > ady) ? adx : ady;
        int steps = (int)(dmax >> 4) + 1;
        long inv_fp, step_x, step_y, step_z, sx_fp, sy_fp, sz_fp;
        int s;
        int ltx = (int)(lx64 >> 6), lty = (int)(ly64 >> 6);
        int ctx = (int)(tx64 >> 6), cty = (int)(ty64 >> 6);
        if (steps < 2) return true;
        if (steps > 48) steps = 48;
        inv_fp = 65536L / (long)steps;
        step_x = dx * inv_fp;
        step_y = dy * inv_fp;
        step_z = dz * inv_fp;
        sx_fp = (lx64 << 16) + 0x8000L;
        sy_fp = (ly64 << 16) + 0x8000L;
        sz_fp = (lz64 << 16) + 0x8000L;
        for (s = 1; s < steps; s++)
        {
                int tx, ty;
                long sz;
                sx_fp += step_x;
                sy_fp += step_y;
                sz_fp += step_z;
                tx = (int)(sx_fp >> 22);
                ty = (int)(sy_fp >> 22);
                sz = sz_fp >> 16;
                if ((unsigned)tx >= (unsigned)mapwidth || (unsigned)ty >= (unsigned)mapheight)
                        return false;
                if (tilemap[tx][ty] != 0 && !(tilemap[tx][ty] & 0x80))
                {
                        if ((tx != ltx || ty != lty) && (tx != ctx || ty != cty))
                                return false;
                }
                else
                {
                        if (!(tileheight[tx][ty].flags & TH_SKY) &&
                            sz > (long)tileheight[tx][ty].ceilz + 2L)
                                return false;
                        if (sz < (long)tileheight[tx][ty].floorz - 2L)
                                return false;
                }
        }
        return true;
}

static void AddContactFloorShadowEx(long cx64, long cy64, short cz64, short floorz, short sh_base,
                                    byte mode, byte fade_shift)
{
        const floorspr_cache_t *fc;
        double rad;
        int tx0, tx1, ty0, ty1, px, py;
        floor_shadow_t *fs;
        if (floor_shadow_cnt >= MAX_FLOOR_SHADOWS)
                return;
        if (cz64 > floorz + 8)
                return;
        fc = GetFloorSpriteBitmap(sh_base);
        if (!fc || fc->sh_top_row >= 60 || fc->sh_bot_row <= fc->sh_top_row || fc->sh_min_u > fc->sh_max_u)
                return;
        rad = (fc->contact_rad > 0.0) ? fc->contact_rad : 18.0;
        tx0 = ((int)((double)cx64 - rad - 1.0)) >> 6;
        tx1 = ((int)((double)cx64 + rad + 1.0)) >> 6;
        ty0 = ((int)((double)cy64 - rad - 1.0)) >> 6;
        ty1 = ((int)((double)cy64 + rad + 1.0)) >> 6;
        if (tx0 < 0) tx0 = 0; if (tx1 >= mapwidth) tx1 = mapwidth - 1;
        if (ty0 < 0) ty0 = 0; if (ty1 >= mapheight) ty1 = mapheight - 1;

        fs = &floor_shadows[floor_shadow_cnt++];
        fs->is_contact = mode;
        fs->strength = 1;
        fs->is_enclosed = 0;
        fs->fade_shift = fade_shift;
        fs->solid_src = 0;
        fs->floor_z = floorz;
        fs->cz64 = cz64;
        fs->h_spr = 64;
        fs->lx64 = cx64;
        fs->ly64 = cy64;
        fs->src_x64 = cx64;
        fs->src_y64 = cy64;
        fs->lz = 0;
        fs->ux = 1.0; fs->uy = 0.0; fs->rx = 0.0; fs->ry = 1.0;
        fs->d_xy = 0.0; fs->max_fwd = 0.0; fs->zero_dist = 0.0;
        fs->contact_r2 = rad * rad;
        fs->contact_r2_i = (long)fs->contact_r2;
        fs->contact_r2_half_i = (long)(fs->contact_r2 * 0.55);
        fs->ux_fp = 16384L; fs->uy_fp = 0L; fs->rx_fp = 0L; fs->ry_fp = 16384L;
        fs->d_xy_min_fp = 0L; fs->d_xy_fp = 0L; fs->d_xy_num = 0L; fs->max_fwd_fp = 0L; fs->bot_r_inv_h_fp = 0L;
        memset(fs->sh_r2_thresh, 0, sizeof(fs->sh_r2_thresh));
        fs->fc = fc;
        fs->min_tx = tx0; fs->max_tx = tx1;
        fs->min_ty = ty0; fs->max_ty = ty1;

        for (py = ty0; py <= ty1; py++)
                for (px = tx0; px <= tx1; px++)
                        floor_shadow_tile[px][py] = 1;
}

static void AddContactFloorShadow(long cx64, long cy64, short cz64, short floorz, short sh_base)
{
        AddContactFloorShadowEx(cx64, cy64, cz64, floorz, sh_base, 1, 0);
}

static short near_cam_pl_idx[MAX_POINT_LIGHTS];
static int near_cam_pl_cnt = 0;
static byte panel_cache_x[256];
static byte panel_cache_y[256];
static int panel_cache_cnt = 0;

static void AddCasterShadows(long cx64, long cy64, short cz64, short floorz, short h_spr,
                             short sh_base, boolean is_actor, int actor_ang_deg)
{
        int i;
        int ctx = (int)(cx64 >> 6), cty = (int)(cy64 >> 6);
        int rtx = ctx, rty = cty;
        int vtx = (int)(viewx >> 16), vty = (int)(viewy >> 16);
        int dtx, dty;
        boolean dark_cell, added_proj = false;
        if ((unsigned)ctx >= (unsigned)mapwidth || (unsigned)cty >= (unsigned)mapheight)
                return;
        if (h_spr <= 0)
                return;
        if (tilemap[rtx][rty] != 0 &&
            tileheight[rtx][rty].special != CELL_WALL_NICHE &&
            tileheight[rtx][rty].special != CELL_DIAG45)
        {
                int ox, oy;
                for (ox = -1; ox <= 1; ox++)
                {
                        for (oy = -1; oy <= 1; oy++)
                        {
                                int nx = ctx + ox, ny = cty + oy;
                                if ((unsigned)nx < (unsigned)mapwidth && (unsigned)ny < (unsigned)mapheight &&
                                    tilemap[nx][ny] == 0)
                                {
                                        rtx = nx;
                                        rty = ny;
                                        ox = 2;
                                        break;
                                }
                        }
                }
        }
        dtx = rtx - vtx; if (dtx < 0) dtx = -dtx;
        dty = rty - vty; if (dty < 0) dty = -dty;

        dark_cell = IsDarkShadowCell(rtx, rty);
        if (opt_shadows && opt_lights && dark_cell && has_near_cam_light)
        {
                short base_floorz = tileheight[rtx][rty].floorz;
                int light_cnt = 0;
                double sum_w = 0.0, sum_lx = 0.0, sum_ly = 0.0, sum_lz = 0.0;
                double max_zero_dist = 0.0;
                boolean all_low_light = true;
                byte any_enclosed = 0;

                if (base_floorz > floorz) base_floorz = floorz;

                for (i = 0; i < near_cam_pl_cnt; i++)
                {
                        int pli = near_cam_pl_idx[i];
                        const pointlight_t *pl = &point_lights[pli];
                        long ldx, ldy, l_r2, l_max_r2;
                        boolean l_low;
                        double l_zero_dist, ld_xy, w;
                        ldx = cx64 - pl->x64;
                        if (ldx <= -640L || ldx >= 640L)
                                continue;
                        ldy = cy64 - pl->y64;
                        if (ldy <= -640L || ldy >= 640L)
                                continue;
                        l_low = (pl->wz <= (long)base_floorz + TILE_UNIT_HEIGHT);
                        l_max_r2 = l_low ? 102400L : 409600L;
                        l_r2 = ldx * ldx + ldy * ldy;
                        if (l_r2 >= l_max_r2)
                                continue;
                        l_zero_dist = l_low ? 320.0 : 640.0;
                        ld_xy = sqrt((double)l_r2);
                        if (!LightHasLOS3D(pl->x64, pl->y64, (long)pl->wz, cx64, cy64, (long)cz64 + (long)(h_spr >> 1)) &&
                            !LightHasLOS3D(pl->x64, pl->y64, (long)pl->wz, cx64, cy64, (long)cz64 + (long)h_spr - 4L))
                                continue;

                        w = (l_zero_dist - ld_xy) / l_zero_dist;
                        if (w < 0.05) w = 0.05;
                        sum_w += w;
                        sum_lx += (double)pl->x64 * w;
                        sum_ly += (double)pl->y64 * w;
                        sum_lz += (double)pl->wz * w;
                        if (l_zero_dist > max_zero_dist)
                                max_zero_dist = l_zero_dist;
                        if (!l_low)
                                all_low_light = false;
                        if (pl->is_enclosed)
                                any_enclosed = 1;
                        light_cnt++;
                }

                if (light_cnt > 0 && sum_w > 0.0)
                {
                        double vx64_d = sum_lx / sum_w;
                        double vy64_d = sum_ly / sum_w;
                        double vz_d = sum_lz / sum_w;
                        long virt_lx64 = (long)(vx64_d + ((vx64_d >= 0.0) ? 0.5 : -0.5));
                        long virt_ly64 = (long)(vy64_d + ((vy64_d >= 0.0) ? 0.5 : -0.5));
                        short virt_lz = (short)(vz_d + 0.5);
                        int fade_shift = (opt_shadow_diffuse > 0 && light_cnt > 1) ? ((light_cnt - 1) * opt_shadow_diffuse) : 0;
                        double dx = (double)cx64 - vx64_d;
                        double dy = (double)cy64 - vy64_d;
                        double d_xy = sqrt(dx * dx + dy * dy);
                        if (fade_shift > SHADOW_LEVELS - 3)
                                fade_shift = SHADOW_LEVELS - 3;

                        if (d_xy < 14.0)
                        {
                                if (dtx <= 12 && dty <= 12)
                                {
                                        AddContactFloorShadowEx(cx64 + (long)(dx * 0.25), cy64 + (long)(dy * 0.25),
                                                                cz64, floorz, sh_base, 2, (byte)fade_shift);
                                        added_proj = true;
                                }
                        }
                        else if (d_xy < max_zero_dist)
                        {
                                double zero_dist = max_zero_dist;
                                boolean is_low_light = all_low_light;
                                int s_base = ShadowStrengthAtDist(d_xy, zero_dist);
                                if (s_base >= 0)
                                {
                                        byte strength = (byte)s_base;
                                        double ux = dx / d_xy, uy = dy / d_xy;
                                        double rx = -uy, ry = ux;
                                        short sh;
                                        const floorspr_cache_t *fc;
                                        boolean has_wall_hit = false, has_open_ray = false, has_geom_hit = false;
                                        double d_hit = -1.0, d_hit_max = -1.0;
                                        int mn_wtx = mapwidth, mx_wtx = -1, mn_wty = mapheight, mx_wty = -1;
                                        double left_off, right_off, mid_off, max_cast_d, max_wall_span, z_top;
                                        int bot_r;
                                        int lvtx = (int)(virt_lx64 >> 6), lvty = (int)(virt_ly64 >> 6);
                                        byte solid_src = ((unsigned)lvtx >= (unsigned)mapwidth || (unsigned)lvty >= (unsigned)mapheight ||
                                                          (tilemap[lvtx][lvty] != 0 && !(tilemap[lvtx][lvty] & 0x80))) ? 1 : 0;

                                        if (is_actor)
                                        {
                                                double ang_l = atan2(-dy, dx) * (180.0 / 3.14159265358979323846);
                                                int ang_i = (int)(ang_l - 180.0 - (double)actor_ang_deg + 22.5 + 720.0);
                                                int rot = (ang_i % 360) / 45;
                                                sh = (short)(sh_base + rot);
                                        }
                                        else
                                        {
                                                sh = sh_base;
                                        }

                                        fc = GetFloorSpriteBitmap(sh);
                                        if (fc && fc->sh_top_row < 60 && fc->sh_bot_row > fc->sh_top_row && fc->sh_min_u <= fc->sh_max_u)
                                        {
                                                bot_r = (int)fc->sh_bot_row;
                                                left_off = (double)fc->sh_min_u - 33.0;
                                                right_off = (double)fc->sh_max_u - 31.0;
                                                mid_off = 0.5 * (left_off + right_off);
                                                z_top = (double)cz64 + (double)h_spr * (double)(bot_r - (int)fc->sh_top_row) / (double)bot_r;

                                                max_cast_d = zero_dist;
                                                max_wall_span = is_low_light ? 320.0 : (any_enclosed ? 448.0 : 384.0);
                                                if (d_xy <= max_cast_d)
                                                {
                                                        int r_idx;
                                                        for (r_idx = 0; r_idx < 3; r_idx++)
                                                        {
                                                                double off_s = (r_idx == 0) ? mid_off : ((r_idx == 1) ? left_off : right_off);
                                                                double rdx = dx + rx * off_s, rdy = dy + ry * off_s;
                                                                double rlen = sqrt(rdx * rdx + rdy * rdy);
                                                                double rux, ruy, t, t_end = d_xy + max_wall_span;
                                                                boolean ray_hit = false;
                                                                if (rlen < 1.0) continue;
                                                                rux = rdx / rlen; ruy = rdy / rlen;
                                                                if (t_end > zero_dist + 64.0) t_end = zero_dist + 64.0;
                                                                for (t = rlen + 2.0; t <= t_end; t += 4.0)
                                                                {
                                                                        int stx = ((int)(vx64_d + t * rux)) >> 6;
                                                                        int sty = ((int)(vy64_d + t * ruy)) >> 6;
                                                                        if ((unsigned)stx >= (unsigned)mapwidth || (unsigned)sty >= (unsigned)mapheight)
                                                                                break;
                                                                        if (tilemap[stx][sty] != 0 && !(tilemap[stx][sty] & 0x80))
                                                                        {
                                                                                double fwd_w = t * (rux * ux + ruy * uy);
                                                                                if (r_idx == 0) d_hit = fwd_w;
                                                                                if (fwd_w > d_hit_max) d_hit_max = fwd_w;
                                                                                if (stx < mn_wtx) mn_wtx = stx; if (stx > mx_wtx) mx_wtx = stx;
                                                                                if (sty < mn_wty) mn_wty = sty; if (sty > mx_wty) mx_wty = sty;
                                                                                has_wall_hit = true;
                                                                                ray_hit = true;
                                                                                break;
                                                                        }
                                                                        else if (tileheight[stx][sty].special != CELL_NORMAL ||
                                                                                 (tilemap[stx][sty] & 0x80) ||
                                                                                 (opt_vault && tileheight[stx][sty].ceilz >= VaultMinCeilZ()))
                                                                        {
                                                                                double fwd_w = t * (rux * ux + ruy * uy);
                                                                                if (r_idx == 0 && d_hit < 0.0) d_hit = fwd_w;
                                                                                if (fwd_w > d_hit_max) d_hit_max = fwd_w;
                                                                                if (stx < mn_wtx) mn_wtx = stx; if (stx > mx_wtx) mx_wtx = stx;
                                                                                if (sty < mn_wty) mn_wty = sty; if (sty > mx_wty) mx_wty = sty;
                                                                                has_geom_hit = true;
                                                                        }
                                                                }
                                                                if (!ray_hit)
                                                                        has_open_ray = true;
                                                        }
                                                        if ((has_wall_hit || has_geom_hit) && d_hit < 0.0) d_hit = d_hit_max;
                                                }
                                                else
                                                        has_open_ray = true;

                                                // 1) Floor shadow: single 3D light-POV silhouette from intensity-weighted centroid
                                                if (virt_lz > base_floorz + 1 && floor_shadow_cnt < MAX_FLOOR_SHADOWS)
                                                {
                                                        double max_fwd, max_reach, scale_f, xs[4], ys[4], mn_x, mx_x, mn_y, mx_y;
                                                        int k, tx0, tx1, ty0, ty1, px, py;
                                                        floor_shadow_t *fs;

                                                        max_reach = is_low_light ? 320.0 : (any_enclosed ? 448.0 : 384.0);
                                                        if ((double)virt_lz > z_top + 4.0)
                                                                max_fwd = d_xy * (((double)virt_lz - (double)base_floorz) / ((double)virt_lz - z_top)) + 2.0;
                                                        else
                                                                max_fwd = zero_dist;
                                                        if (max_fwd > d_xy + max_reach)
                                                                max_fwd = d_xy + max_reach;
                                                        if (max_fwd > zero_dist)
                                                                max_fwd = zero_dist;
                                                        if (has_wall_hit && !has_open_ray && d_hit_max + 8.0 < max_fwd)
                                                                max_fwd = d_hit_max + 8.0;
                                                        if (max_fwd < d_xy + 2.0)
                                                                max_fwd = d_xy + 2.0;
                                                        if (max_fwd > zero_dist)
                                                                max_fwd = zero_dist;

                                                        scale_f = max_fwd / d_xy;
                                                        xs[0] = vx64_d + ux * (d_xy - 1.0) + rx * left_off;
                                                        ys[0] = vy64_d + uy * (d_xy - 1.0) + ry * left_off;
                                                        xs[1] = vx64_d + ux * (d_xy - 1.0) + rx * right_off;
                                                        ys[1] = vy64_d + uy * (d_xy - 1.0) + ry * right_off;
                                                        xs[2] = vx64_d + ux * max_fwd + rx * (left_off * scale_f);
                                                        ys[2] = vy64_d + uy * max_fwd + ry * (left_off * scale_f);
                                                        xs[3] = vx64_d + ux * max_fwd + rx * (right_off * scale_f);
                                                        ys[3] = vy64_d + uy * max_fwd + ry * (right_off * scale_f);

                                                        mn_x = mx_x = xs[0];
                                                        mn_y = mx_y = ys[0];
                                                        for (k = 1; k < 4; k++)
                                                        {
                                                                if (xs[k] < mn_x) mn_x = xs[k]; if (xs[k] > mx_x) mx_x = xs[k];
                                                                if (ys[k] < mn_y) mn_y = ys[k]; if (ys[k] > mx_y) mx_y = ys[k];
                                                        }

                                                        tx0 = ((int)(mn_x - 2.0)) >> 6;
                                                        tx1 = ((int)(mx_x + 2.0)) >> 6;
                                                        ty0 = ((int)(mn_y - 2.0)) >> 6;
                                                        ty1 = ((int)(mx_y + 2.0)) >> 6;
                                                        if (tx0 < 0) tx0 = 0; if (tx1 >= mapwidth) tx1 = mapwidth - 1;
                                                        if (ty0 < 0) ty0 = 0; if (ty1 >= mapheight) ty1 = mapheight - 1;

                                                        fs = &floor_shadows[floor_shadow_cnt++];
                                                        added_proj = true;
                                                        fs->is_contact = 0;
                                                        fs->strength = strength;
                                                        fs->is_enclosed = any_enclosed;
                                                        fs->fade_shift = (byte)fade_shift;
                                                        fs->solid_src = solid_src;
                                                        fs->floor_z = base_floorz;
                                                        fs->cz64 = cz64;
                                                        fs->h_spr = h_spr;
                                                        fs->lx64 = virt_lx64;
                                                        fs->ly64 = virt_ly64;
                                                        fs->src_x64 = cx64;
                                                        fs->src_y64 = cy64;
                                                        fs->lz = virt_lz;
                                                        fs->ux = ux; fs->uy = uy;
                                                        fs->rx = rx; fs->ry = ry;
                                                        fs->d_xy = d_xy;
                                                        fs->max_fwd = max_fwd;
                                                        fs->zero_dist = zero_dist;
                                                        fs->contact_r2 = 0.0;
                                                        fs->ux_fp = (long)(ux * 16384.0 + ((ux >= 0.0) ? 0.5 : -0.5));
                                                        fs->uy_fp = (long)(uy * 16384.0 + ((uy >= 0.0) ? 0.5 : -0.5));
                                                        fs->rx_fp = (long)(rx * 16384.0 + ((rx >= 0.0) ? 0.5 : -0.5));
                                                        fs->ry_fp = (long)(ry * 16384.0 + ((ry >= 0.0) ? 0.5 : -0.5));
                                                        fs->d_xy_min_fp = (long)((d_xy - 0.5) * 16384.0);
                                                        fs->d_xy_fp = (long)(d_xy * 16384.0);
                                                        fs->d_xy_num = (long)(d_xy * 2097152.0);
                                                        fs->max_fwd_fp = (long)(max_fwd * 16384.0);
                                                        fs->bot_r_inv_h_fp = (long)(((double)((fc->sh_bot_row > 0) ? (int)fc->sh_bot_row : 63) / (double)h_spr) * 4096.0 + 0.5);
                                                        fs->contact_r2_i = 0L;
                                                        fs->contact_r2_half_i = 0L;
                                                        FillShadowR2Thresh(fs->sh_r2_thresh, zero_dist);
                                                        fs->fc = fc;
                                                        fs->min_tx = tx0; fs->max_tx = tx1;
                                                        fs->min_ty = ty0; fs->max_ty = ty1;

                                                        for (py = ty0; py <= ty1; py++)
                                                                for (px = tx0; px <= tx1; px++)
                                                                        floor_shadow_tile[px][py] = 1;
                                                }

                                                // 2) Wall/special-geometry shadow from intensity-weighted centroid
                                                if ((has_wall_hit || has_geom_hit) && mx_wtx >= 0 && wall_shadow_cnt < MAX_WALL_SHADOWS)
                                                {
                                                        double t_w = (has_wall_hit && d_hit > 0.0) ? (d_hit / d_xy) : 1.0;
                                                        double z_wb = vz_d + ((double)cz64 - vz_d) * t_w;
                                                        double z_wt = vz_d + (z_top - vz_d) * t_w;
                                                        if (z_wt > (double)base_floorz - 2.0 && z_wb < 256.0)
                                                        {
                                                                int tx0 = mn_wtx - 2, tx1 = mx_wtx + 2, ty0 = mn_wty - 2, ty1 = mx_wty + 2;
                                                                int px, py;
                                                                wall_shadow_t *ws = &wall_shadows[wall_shadow_cnt++];
                                                                added_proj = true;
                                                                if (tx0 < 0) tx0 = 0; if (tx1 >= mapwidth) tx1 = mapwidth - 1;
                                                                if (ty0 < 0) ty0 = 0; if (ty1 >= mapheight) ty1 = mapheight - 1;
                                                                ws->lx64 = virt_lx64;
                                                                ws->ly64 = virt_ly64;
                                                                ws->src_x64 = cx64;
                                                                ws->src_y64 = cy64;
                                                                ws->lz = virt_lz;
                                                                ws->cz64 = cz64;
                                                                ws->h_spr = h_spr;
                                                                ws->strength = strength;
                                                                ws->is_enclosed = any_enclosed;
                                                                ws->fade_shift = (byte)fade_shift;
                                                                ws->solid_src = solid_src;
                                                                ws->skip_above = (z_top <= vz_d + 0.5) ? 1 : 0;
                                                                ws->skip_below = ((double)cz64 >= vz_d - 0.5) ? 1 : 0;
                                                                ws->ux = ux; ws->uy = uy;
                                                                ws->rx = rx; ws->ry = ry;
                                                                ws->d_xy = d_xy;
                                                                ws->zero_dist = zero_dist;
                                                                ws->max_fwd = (d_hit_max + 64.0 < zero_dist) ? (d_hit_max + 64.0) : zero_dist;
                                                                ws->ux_fp = (long)(ux * 16384.0 + ((ux >= 0.0) ? 0.5 : -0.5));
                                                                ws->uy_fp = (long)(uy * 16384.0 + ((uy >= 0.0) ? 0.5 : -0.5));
                                                                ws->rx_fp = (long)(rx * 16384.0 + ((rx >= 0.0) ? 0.5 : -0.5));
                                                                ws->ry_fp = (long)(ry * 16384.0 + ((ry >= 0.0) ? 0.5 : -0.5));
                                                                ws->d_xy_min_fp = (long)((d_xy + 0.5) * 16384.0);
                                                                ws->d_xy_num = (long)(d_xy * 2097152.0);
                                                                ws->max_fwd_fp = (long)(ws->max_fwd * 16384.0);
                                                                ws->bot_r_inv_h_fp = (long)(((double)((fc->sh_bot_row > 0) ? (int)fc->sh_bot_row : 63) / (double)h_spr) * 4096.0 + 0.5);
                                                                FillShadowR2Thresh(ws->sh_r2_thresh, zero_dist);
                                                                ws->fc = fc;
                                                                ws->min_tx = tx0; ws->max_tx = tx1;
                                                                ws->min_ty = ty0; ws->max_ty = ty1;
                                                                ws->z_top = z_top;
                                                                for (py = ty0; py <= ty1; py++)
                                                                        for (px = tx0; px <= tx1; px++)
                                                                                wall_shadow_tile[px][py] = 1;
                                                                if (z_top > vz_d + 0.5)
                                                                {
                                                                        for (py = ty0; py <= ty1; py++)
                                                                                for (px = tx0; px <= tx1; px++)
                                                                                        ceil_shadow_tile[px][py] = 1;
                                                                }
                                                        }
                                                }
                                        }
                                }
                        }
                }
        }
        if (!added_proj && (!opt_shadows || !opt_lights || !IsCellDark(rtx, rty) || (tileheight[rtx][rty].flags & TH_SKY)))
        {
                if (dtx <= 12 && dty <= 12)
                        AddContactFloorShadow(cx64, cy64, cz64, floorz, sh_base);
        }
}

static boolean IsTileActiveArea(int tx, int ty, int vtx, int vty)
{
        int dx = tx - vtx, dy = ty - vty;
        word t;
        if (dx < 0) dx = -dx;
        if (dy < 0) dy = -dy;
        if (dx <= 2 && dy <= 2)
                return true;
        if ((unsigned)tx >= (unsigned)mapwidth || (unsigned)ty >= (unsigned)mapheight)
                return false;
        t = *(mapsegs[0] + (ty << mapshift) + tx);
        if (t >= AREATILE && t < AREATILE + NUMAREAS)
                return areabyplayer[t - AREATILE] != 0;
        return true;
}

static boolean IsCasterNearActiveLight(long cx64, long cy64)
{
        int i;
        if (!has_near_cam_light || near_cam_pl_cnt <= 0)
                return false;
        for (i = 0; i < near_cam_pl_cnt; i++)
        {
                int li = near_cam_pl_idx[i];
                long dx = cx64 - point_lights[li].x64;
                long dy;
                if (dx <= -640L || dx >= 640L) continue;
                dy = cy64 - point_lights[li].y64;
                if (dy <= -640L || dy >= 640L) continue;
                return true;
        }
        return false;
}

static void UpdateFrameVisEffects(void)
{
        int i;
        frame_pl_vis_any = 0;
        if (opt_lights && frame_any_near_light && point_light_cnt > 0)
        {
                for (i = 0; i < point_light_cnt; i++)
                {
                        const pointlight_t *pl = &point_lights[i];
                        int dx_t, dy_t;
                        byte vis = 0;
                        if (!pl_near_cam[i])
                        {
                                frame_pl_vis[i] = 0;
                                continue;
                        }
                        for (dy_t = -2; dy_t <= 2 && !vis; dy_t++)
                        {
                                int ty = (int)pl->ty + dy_t;
                                if ((unsigned)ty >= (unsigned)mapheight) continue;
                                for (dx_t = -2; dx_t <= 2; dx_t++)
                                {
                                        int tx = (int)pl->tx + dx_t;
                                        int cf_dx, cf_dy;
                                        if ((unsigned)tx >= (unsigned)mapwidth) continue;
                                        if (!pl->reach[dy_t + 2][dx_t + 2]) continue;
                                        cf_dx = tx - focaltx; if (cf_dx < 0) cf_dx = -cf_dx;
                                        cf_dy = ty - focalty; if (cf_dy < 0) cf_dy = -cf_dy;
                                        if (spotvis[tx][ty] || (cf_dx <= 1 && cf_dy <= 1))
                                        {
                                                vis = 1;
                                                break;
                                        }
                                }
                        }
                        frame_pl_vis[i] = vis;
                        if (vis)
                                frame_pl_vis_any = 1;
                }
        }
        else if (point_light_cnt > 0)
        {
                memset(frame_pl_vis, 0, (size_t)point_light_cnt);
        }

        if (opt_shadows && floor_shadow_cnt > 0)
        {
                for (i = 0; i < floor_shadow_cnt; i++)
                {
                        const floor_shadow_t *fs = &floor_shadows[i];
                        int tx, ty;
                        byte vis = 0;
                        for (ty = fs->min_ty; ty <= fs->max_ty && !vis; ty++)
                        {
                                for (tx = fs->min_tx; tx <= fs->max_tx; tx++)
                                {
                                        int cf_dx = tx - focaltx; if (cf_dx < 0) cf_dx = -cf_dx;
                                        int cf_dy = ty - focalty; if (cf_dy < 0) cf_dy = -cf_dy;
                                        if (spotvis[tx][ty] || (cf_dx <= 1 && cf_dy <= 1))
                                        {
                                                vis = 1;
                                                break;
                                        }
                                }
                        }
                        frame_fs_vis[i] = vis;
                }
        }

        if (opt_shadows && wall_shadow_cnt > 0)
        {
                for (i = 0; i < wall_shadow_cnt; i++)
                {
                        const wall_shadow_t *ws = &wall_shadows[i];
                        int tx, ty;
                        byte vis = 0;
                        for (ty = ws->min_ty; ty <= ws->max_ty && !vis; ty++)
                        {
                                for (tx = ws->min_tx; tx <= ws->max_tx; tx++)
                                {
                                        int cf_dx = tx - focaltx; if (cf_dx < 0) cf_dx = -cf_dx;
                                        int cf_dy = ty - focalty; if (cf_dy < 0) cf_dy = -cf_dy;
                                        if (spotvis[tx][ty] || (cf_dx <= 1 && cf_dy <= 1))
                                        {
                                                vis = 1;
                                                break;
                                        }
                                }
                        }
                        frame_ws_vis[i] = vis;
                }
        }
}

static boolean IsCamHeroVisible (void);

static void BuildFrameShadows(void)
{
        static const short sh_dir_ang[9] = { 90, 45, 0, 315, 270, 225, 180, 135, 0 };
        static boolean sh_tiles_dirty = false;
        statobj_t *statptr;
        objtype *obj;
        int px, py;
        int vtx = (int)(viewx >> 16), vty = (int)(viewy >> 16);
        int li;

        floor_shadow_cnt = 0;
        wall_shadow_cnt = 0;
        has_near_cam_light = 0;
        near_cam_pl_cnt = 0;
        InitPointLightBridges();

        if (opt_lights && point_light_cnt > 0)
        {
                for (li = 0; li < point_light_cnt; li++)
                {
                        int dtx = (int)point_lights[li].tx - vtx;
                        int dty = (int)point_lights[li].ty - vty;
                        if (dtx < 0) dtx = -dtx;
                        if (dty < 0) dty = -dty;
                        if (dtx <= 24 && dty <= 24 && IsTileActiveArea((int)point_lights[li].tx, (int)point_lights[li].ty, vtx, vty))
                        {
                                pl_near_cam[li] = 1;
                                near_cam_pl_idx[near_cam_pl_cnt++] = (short)li;
                                has_near_cam_light = 1;
                        }
                        else
                                pl_near_cam[li] = 0;
                }
        }

        if (!opt_shadows)
        {
                if (sh_tiles_dirty)
                {
                        memset(floor_shadow_tile, 0, sizeof(floor_shadow_tile));
                        memset(wall_shadow_tile, 0, sizeof(wall_shadow_tile));
                        memset(ceil_shadow_tile, 0, sizeof(ceil_shadow_tile));
                        sh_tiles_dirty = false;
                }
                return;
        }

        sh_tiles_dirty = true;
        memset(floor_shadow_tile, 0, sizeof(floor_shadow_tile));
        memset(wall_shadow_tile, 0, sizeof(wall_shadow_tile));
        memset(ceil_shadow_tile, 0, sizeof(ceil_shadow_tile));
        memset(sh_los_key, 0xff, sizeof(sh_los_key));
        if (!wall_shade_built)
                BuildWallShadeLUT();

        // 1) Player shadow (skipped in 1st-person when directional Shadows are OFF)
        if ((opt_shadows || IsCamHeroVisible()) &&
            player && (unsigned)player->tilex < (unsigned)mapwidth &&
            (unsigned)player->tiley < (unsigned)mapheight)
        {
                int sh;
                if (gamestate.attackframe > 0)
                        sh = SPR_GRD_SHOOT1 + (gamestate.attackframe % 3);
                else if (controlx || controly)
                        sh = SPR_GRD_W1_1 + (((int)(TimeCount >> 3) & 3) << 3);
                else
                        sh = SPR_GRD_S_1;
                short p_fz = GetPointTileFloorZ(player->tilex, player->tiley, player->x, player->y);
                if (p_fz > (short)player->z) p_fz = (short)player->z;
                AddCasterShadows(player->x >> 10, player->y >> 10, (short)player->z,
                                 p_fz, TILE_UNIT_HEIGHT, (short)sh, (gamestate.attackframe == 0),
                                 (int)player->angle);
        }

        // 2) Living enemies / actors (only in active connected areas near camera or near a visible light)
        for (obj = player ? player->next : NULL; obj; obj = obj->next)
        {
                int sh, dtx, dty;
                boolean is_rot;
                int ang;
                if (!(obj->flags & FL_SHOOTABLE) || !obj->state)
                        continue;
                sh = obj->state->shapenum;
                if (sh <= 0)
                        continue;
                if ((unsigned)obj->tilex >= (unsigned)mapwidth || (unsigned)obj->tiley >= (unsigned)mapheight)
                        continue;
                dtx = (int)obj->tilex - vtx; if (dtx < 0) dtx = -dtx;
                dty = (int)obj->tiley - vty; if (dty < 0) dty = -dty;
                if (dtx > 18 || dty > 18 || (!has_near_cam_light && (dtx > 12 || dty > 12)))
                        continue;
                if (!IsTileActiveArea((int)obj->tilex, (int)obj->tiley, vtx, vty))
                        continue;
                if ((dtx > 12 || dty > 12) && !IsCasterNearActiveLight(obj->x >> 10, obj->y >> 10))
                        continue;
                is_rot = (obj->state->rotate == 1);
                ang = (obj->dir < 9) ? (int)sh_dir_ang[obj->dir] : 0;
                {
                        short o_fz = GetPointTileFloorZ(obj->tilex, obj->tiley, obj->x, obj->y);
                        if (o_fz > (short)obj->z) o_fz = (short)obj->z;
                        AddCasterShadows(obj->x >> 10, obj->y >> 10, (short)obj->z,
                                         o_fz, TILE_UNIT_HEIGHT, (short)sh, is_rot, ang);
                }
        }

        // 3) Static standing props (only in active connected areas near camera or near a visible light)
        for (statptr = &statobjlist[0]; statptr < laststatobj; statptr++)
        {
                int dtx, dty;
                if (statptr->shapenum < 0 || (statptr->flags & FL_BONUS))
                        continue;
                if (statptr->shapenum == 5 || statptr->shapenum == 6 ||
                    statptr->shapenum == 16 || statptr->shapenum == 437 ||
                    statptr->shapenum == SPR_STAT_3 || statptr->shapenum == SPR_STAT_4 ||
                    statptr->shapenum == SPR_STAT_14 ||
                    (GetCustomSpriteFlags(statptr->shapenum) & SPR_ANIM_LIGHT)
#ifdef SPEAR
                    || statptr->shapenum == SPR_STAT_40
#endif
                   )
                        continue;
                if ((unsigned)statptr->tilex >= (unsigned)mapwidth || (unsigned)statptr->tiley >= (unsigned)mapheight)
                        continue;
                dtx = (int)statptr->tilex - vtx; if (dtx < 0) dtx = -dtx;
                dty = (int)statptr->tiley - vty; if (dty < 0) dty = -dty;
                if (dtx > 18 || dty > 18 || (!has_near_cam_light && (dtx > 10 || dty > 10)))
                        continue;
                if (!has_near_cam_light && IsCellDark((int)statptr->tilex, (int)statptr->tiley))
                        continue;
                if (!IsTileActiveArea((int)statptr->tilex, (int)statptr->tiley, vtx, vty))
                        continue;
                if ((dtx > 10 || dty > 10) && !IsCasterNearActiveLight(statptr->wx >> 10, statptr->wy >> 10))
                        continue;
                {
                        short eff_sh = ResolveAnimatedShape(statptr->shapenum, ((int)statptr->tilex * 7 + (int)statptr->tiley * 13));
                        short sz = GetSpriteSupportZ(statptr->wx, statptr->wy, statptr->z_mode, false);
                        int stx = (int)(statptr->wx >> TILESHIFT);
                        int sty = (int)(statptr->wy >> TILESHIFT);
                        short fz_s;
                        if (stx < 0) stx = 0; else if (stx >= mapwidth) stx = mapwidth - 1;
                        if (sty < 0) sty = 0; else if (sty >= mapheight) sty = mapheight - 1;
                        fz_s = GetPointTileFloorZ(stx, sty, statptr->wx, statptr->wy);
                        AddCasterShadows(statptr->wx >> 10, statptr->wy >> 10,
                                         sz, (fz_s < sz ? fz_s : sz),
                                         TILE_UNIT_HEIGHT, eff_sh, false, 0);
                }
        }

        // 4) Decoration sprites mounted on open CELL_PANEL cells near camera (cached per level)
        if (!panel_cache_valid)
        {
                panel_cache_cnt = 0;
                for (py = 0; py < mapheight; py++)
                {
                        for (px = 0; px < mapwidth; px++)
                        {
                                if (tilemap[px][py] == 0 && tileheight[px][py].special == CELL_PANEL &&
                                    panel_sprite_map[px][py] > 0 && panel_cache_cnt < 256)
                                {
                                        panel_cache_x[panel_cache_cnt] = (byte)px;
                                        panel_cache_y[panel_cache_cnt] = (byte)py;
                                        panel_cache_cnt++;
                                }
                        }
                }
                panel_cache_valid = true;
        }
        for (li = 0; li < panel_cache_cnt; li++)
        {
                int dtx_p, dty_p;
                px = (int)panel_cache_x[li];
                py = (int)panel_cache_y[li];
                dtx_p = px - vtx; if (dtx_p < 0) dtx_p = -dtx_p;
                dty_p = py - vty; if (dty_p < 0) dty_p = -dty_p;
                if (dtx_p > 12 || dty_p > 12)
                        continue;
                if (!has_near_cam_light && IsCellDark(px, py))
                        continue;
                {
                        short snum = GetPanelSpritePic(panel_sprite_map[px][py], px * 7 + py * 13);
                        short pbot, ptop;
                        long pcx64 = ((long)px << 6) + 32L, pcy64 = ((long)py << 6) + 32L;
                        byte pm = tilefillet[px][py];
                        if (pm == 0)      pcy64 = ((long)py << 6) + 2L;
                        else if (pm == 1) pcx64 = ((long)px << 6) + 62L;
                        else if (pm == 2) pcy64 = ((long)py << 6) + 62L;
                        else if (pm == 3) pcx64 = ((long)px << 6) + 2L;
                        GetOpenSpecialZSpan(px, py, tileheight[px][py].floorz, tileheight[px][py].ceilz,
                                            &pbot, &ptop, NULL);
                        if (snum >= 0 && ptop > pbot)
                        {
                                AddCasterShadows(pcx64, pcy64, pbot, tileheight[px][py].floorz,
                                                 (short)(ptop - pbot), snum, false, 0);
                        }
                }
        }
}

static void OverlayFloorSpriteSpan(byte *dst, int count, long wx, long wy,
                                   long step4_x, long step4_y, long z_plane,
                                   const byte *area_dark,
                                   byte *lit_slut, byte *dark_slut,
                                   int base_shade, boolean want_hang)
{
        int xb;
        int cached_tx = -1, cached_ty = -1;
        const floorspr_cache_t *cached_fc = NULL;
        byte cached_dir = 0;
        byte *cached_slut = NULL;
        boolean cached_dark = false, cached_lamp = false;
        for (xb = 0; xb < count; xb++)
        {
                int tx = (int)(wx >> 16);
                int ty = (int)(wy >> 16);
                if (tx != cached_tx || ty != cached_ty)
                {
                        cached_tx = tx;
                        cached_ty = ty;
                        cached_fc = NULL;
                        cached_dark = false;
                        cached_lamp = false;
                        if ((unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight &&
                            tileheight[tx][ty].special == CELL_FLOOR_SPRITE && panel_sprite_map[tx][ty] > 0)
                        {
                                byte f2 = tileheight[tx][ty].flags2;
                                boolean is_h = ((f2 & TH2_HANGING) != 0);
                                boolean is_th = ((f2 & TH2_FSPR_THICK) != 0);
                                boolean is_flat_match = want_hang
                                   ? (is_h && !is_th && tileheight[tx][ty].sp_topz == tileheight[tx][ty].ceilz)
                                   : (!is_h && !is_th && tileheight[tx][ty].sp_topz == tileheight[tx][ty].floorz);
                                if (is_flat_match)
                                {
                                        short snum = GetPanelSpritePic(panel_sprite_map[tx][ty], tx * 7 + ty * 13);
                                        cached_fc = GetFloorSpriteBitmap(snum);
                                        if (cached_fc)
                                        {
                                                cached_lamp = (snum == 5 || snum == 6 || snum == 16 || snum == 437);
                                                cached_dir = (byte)((tileheight[tx][ty].flags & TH_DIR_MASK) >> 1);
                                                if (!cached_lamp)
                                                {
                                                        int t_idx = (ty << mapshift) + tx;
                                                        cached_dark = IsPlaneTileDark(t_idx, area_dark);
                                                        cached_slut = cached_dark ? dark_slut : lit_slut;
                                                }
                                                else
                                                        cached_slut = NULL;
                                        }
                                }
                        }
                }
                if (cached_fc)
                {
                        int lx = (int)((wx >> 10) & 63);
                        int ly = (int)((wy >> 10) & 63);
                        int u, v, idx;
                        switch (cached_dir)
                        {
                                case 1:  u = ly;      v = 63 - lx; break;
                                case 2:  u = 63 - lx; v = 63 - ly; break;
                                case 3:  u = 63 - ly; v = lx;      break;
                                default: u = lx;      v = ly;      break;
                        }
                        idx = (v << 6) + u;
                        if (cached_fc->mask[idx >> 3] & (1 << (idx & 7)))
                        {
                                byte col = cached_fc->pix[idx];
                                if (col != SPR_SHADOW_IDX)
                                {
                                        if (!cached_lamp)
                                        {
                                                long px64 = wx >> 10, py64 = wy >> 10;
                                                int boost = (opt_lights && light_tile_mask[tx][ty])
                                                            ? EvalPointLightBoost(px64, py64, z_plane, tx, ty) : 0;
                                                byte *use_slut = (boost > 0)
                                                                 ? GetPointLightLUT(base_shade, cached_dark, boost)
                                                                 : cached_slut;
                                                if (use_slut)
                                                        col = use_slut[col];
                                                if (opt_shadows && !want_hang && floor_shadow_tile[tx][ty])
                                                {
                                                        int sh = EvalFloorShadowAt(px64, py64, (short)z_plane, tx, ty);
                                                        if (sh >= 0) col = shadow_lut[sh][col];
                                                }
                                        }
                                        dst[xb] = col;
                                }
                        }
                }
                wx += step4_x;
                wy += step4_y;
        }
}


static void SetupPlaneScanlines(int is_ceil, int horiz,
                                int dz, int y_beg, int y_end, long base_x_off_fp,
                                long *out_wx0, long *out_wy0,
                                long *out_sx, long *out_sy)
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
                out_wx0[y] = viewx + FixedMul(rdist, viewcos) + FixedMul(base_x_off_fp, sx);
                out_wy0[y] = viewy - FixedMul(rdist, viewsin) + FixedMul(base_x_off_fp, sy);
        }
}

static void DrawSolidPlaneSpan(byte *dst, int count, long wx, long wy,
                               long step4_x, long step4_y,
                               const byte *tile_avg, const byte *area_dark,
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
                                int t_idx = (ty << mapshift) + tx;
                                word atile = *(mapsegs[0] + t_idx);
                                if (atile >= AREATILE && atile < AREATILE + NUMAREAS)
                                {
                                        int a = atile - AREATILE;
                                        cur_col = tile_avg[t_idx];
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


#define MAX_PLANE_MIP_SLOTS 128
static byte plane_mip16_pool[MAX_PLANE_MIP_SLOTS][256];
static byte plane_mip8_pool[MAX_PLANE_MIP_SLOTS][64];
static short plane_page_mip_slot[MAXWALLTILES * 2];
static int plane_mip_slot_cnt = 0;
static byte rgb444_pal_lut[4096];
static boolean rgb444_lut_built = false;

static void BuildRgb444PalLUT(void)
{
        int r, g, b;
        if (rgb444_lut_built)
                return;
        for (r = 0; r < 16; r++)
        {
                int rv = (r << 2) + 2;
                for (g = 0; g < 16; g++)
                {
                        int gv = (g << 2) + 2;
                        for (b = 0; b < 16; b++)
                        {
                                int bv = (b << 2) + 2;
                                rgb444_pal_lut[(r << 8) | (g << 4) | b] = FindClosestPaletteColor(rv, gv, bv);
                        }
                }
        }
        rgb444_lut_built = true;
}

static void ResetPlaneMipPool(void)
{
        int i;
        for (i = 0; i < MAXWALLTILES * 2; i++)
                plane_page_mip_slot[i] = -1;
        plane_mip_slot_cnt = 0;
}

static void GetOrBuildPlaneMip(word page_idx, byte **out16, byte **out8)
{
        int slot;
        byte *src, *m16, *m8;
        int u, v, du, dv;

        if (page_idx >= MAXWALLTILES * 2)
        {
                *out16 = plane_mip16_pool[0];
                *out8 = plane_mip8_pool[0];
                return;
        }
        slot = plane_page_mip_slot[page_idx];
        if (slot >= 0)
        {
                *out16 = plane_mip16_pool[slot];
                *out8 = plane_mip8_pool[slot];
                return;
        }
        if (plane_mip_slot_cnt >= MAX_PLANE_MIP_SLOTS)
        {
                *out16 = plane_mip16_pool[0];
                *out8 = plane_mip8_pool[0];
                return;
        }
        BuildRgb444PalLUT();
        slot = plane_mip_slot_cnt++;
        plane_page_mip_slot[page_idx] = (short)slot;
        src = Pages + (page_idx << 12);
        m16 = plane_mip16_pool[slot];
        m8 = plane_mip8_pool[slot];

        for (u = 0; u < 16; u++)
        {
                for (v = 0; v < 16; v++)
                {
                        int sr = 0, sg = 0, sb = 0;
                        int u0 = u << 2, v0 = v << 2;
                        for (du = 0; du < 4; du++)
                        {
                                const byte *col = src + ((u0 + du) << 6) + v0;
                                for (dv = 0; dv < 4; dv++)
                                {
                                        int c = col[dv] * 3;
                                        sr += gamepal[c];
                                        sg += gamepal[c + 1];
                                        sb += gamepal[c + 2];
                                }
                        }
                        m16[(u << 4) | v] = rgb444_pal_lut[((sr >> 6) << 8) | ((sg >> 6) << 4) | (sb >> 6)];
                }
        }
        for (u = 0; u < 8; u++)
        {
                for (v = 0; v < 8; v++)
                {
                        int sr = 0, sg = 0, sb = 0;
                        int u0 = u << 1, v0 = v << 1;
                        for (du = 0; du < 2; du++)
                        {
                                for (dv = 0; dv < 2; dv++)
                                {
                                        int c = m16[((u0 + du) << 4) | (v0 + dv)] * 3;
                                        sr += gamepal[c];
                                        sg += gamepal[c + 1];
                                        sb += gamepal[c + 2];
                                }
                        }
                        m8[(u << 3) | v] = rgb444_pal_lut[((sr >> 4) << 8) | ((sg >> 4) << 4) | (sb >> 4)];
                }
        }
        *out16 = m16;
        *out8 = m8;
}

#ifndef USE_ASM
static void DrawPlaneSpanMipC(byte *dst, int count, long wx, long wy,
                              long step4_x, long step4_y,
                              byte *const *tile_ftex, const byte *area_dark,
                              byte *lit_slut, byte *dark_slut,
                              byte *cur_ftex, byte *cur_slut, int mip_lvl)
{
        int prev_tx = -1, prev_ty = -1;
        int xb;
        for (xb = 0; xb < count; xb++)
        {
                int tx = (int)(wx >> 16);
                int ty = (int)(wy >> 16);
                byte col;
                int off;

                if (tx != prev_tx || ty != prev_ty)
                {
                        prev_tx = tx;
                        prev_ty = ty;
                        if ((unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight)
                        {
                                int t_idx = (ty << mapshift) + tx;
                                word atile = *(mapsegs[0] + t_idx);
                                if (atile >= AREATILE && atile < AREATILE + NUMAREAS)
                                {
                                        int a = atile - AREATILE;
                                        cur_ftex = tile_ftex[t_idx];
                                        cur_slut = area_dark[a] ? dark_slut : lit_slut;
                                }
                        }
                }

                if (mip_lvl == 1)
                        off = (int)(((wx >> 8) & 0xF0L) | ((wy >> 12) & 15L));
                else
                        off = (int)(((wx >> 10) & 0x38L) | ((wy >> 13) & 7L));
                col = cur_ftex[off];
                if (cur_slut)
                        col = cur_slut[col];
                *dst++ = col;
                wx += step4_x;
                wy += step4_y;
        }
}
#endif

#ifdef USE_ASM
#define EMIT_PLANE_SPAN(dst_ptr, span_len, wx_val, wy_val, t_ptrs, t_m16, t_m8, t_avgs, r_mip, c_m16, c_m8) \
        do { \
                if (opt_notex == 1) \
                        memset((dst_ptr), cur_slut ? cur_slut[plane_dbg_col] : plane_dbg_col, (span_len)); \
                else if (opt_notex) \
                        DrawSolidPlaneSpan((dst_ptr), (span_len), (wx_val), (wy_val), step4_x, step4_y, \
                                           (t_avgs), area_dark, lit_slut, dark_slut, \
                                           area_avg[def_area], cur_slut); \
                else if ((r_mip) == 2) \
                        AsmDrawPlaneRowMip8((dst_ptr), (span_len), (wx_val), (wy_val), step4_x, step4_y, mapsegs[0], \
                                            area_ftex, area_dark, \
                                            lit_slut ? lit_slut : ident_lut, dark_slut, \
                                            (c_m8), cur_slut ? cur_slut : ident_lut, (t_m8)); \
                else if ((r_mip) == 1) \
                        AsmDrawPlaneRowMip16((dst_ptr), (span_len), (wx_val), (wy_val), step4_x, step4_y, mapsegs[0], \
                                             area_ftex, area_dark, \
                                             lit_slut ? lit_slut : ident_lut, dark_slut, \
                                             (c_m16), cur_slut ? cur_slut : ident_lut, (t_m16)); \
                else \
                        AsmDrawPlaneRow((dst_ptr), (span_len), (wx_val), (wy_val), step4_x, step4_y, mapsegs[0], \
                                        area_ftex, area_dark, \
                                        lit_slut ? lit_slut : ident_lut, dark_slut, \
                                        cur_ftex, cur_slut ? cur_slut : ident_lut, (t_ptrs)); \
        } while(0)
#else
#define EMIT_PLANE_SPAN(dst_ptr, span_len, wx_val, wy_val, t_ptrs, t_m16, t_m8, t_avgs, r_mip, c_m16, c_m8) \
        do { \
                if (opt_notex == 1) \
                        memset((dst_ptr), cur_slut ? cur_slut[plane_dbg_col] : plane_dbg_col, (span_len)); \
                else if (opt_notex) \
                        DrawSolidPlaneSpan((dst_ptr), (span_len), (wx_val), (wy_val), step4_x, step4_y, \
                                           (t_avgs), area_dark, lit_slut, dark_slut, \
                                           area_avg[def_area], cur_slut); \
                else if ((r_mip) == 2) \
                        DrawPlaneSpanMipC((dst_ptr), (span_len), (wx_val), (wy_val), step4_x, step4_y, \
                                          (t_m8), area_dark, lit_slut, dark_slut, (c_m8), cur_slut, 2); \
                else if ((r_mip) == 1) \
                        DrawPlaneSpanMipC((dst_ptr), (span_len), (wx_val), (wy_val), step4_x, step4_y, \
                                          (t_m16), area_dark, lit_slut, dark_slut, (c_m16), cur_slut, 1); \
                else \
                        DrawPlaneSpanC((dst_ptr), (span_len), (wx_val), (wy_val), step4_x, step4_y, \
                                       (t_ptrs), area_dark, lit_slut, dark_slut, \
                                       cur_ftex, cur_slut); \
        } while(0)
#endif

static void ShadeBridgeSpan(byte *dst, int count, long wx, long wy,
                            long step4_x, long step4_y, long z_plane,
                            boolean is_floor)
{
        int xb, prev_tx = -1, prev_ty = -1;
        boolean cur_br = false;
        byte cur_mask = 0;
        if (count <= 0)
                return;
        if (!wall_shade_built)
                BuildWallShadeLUT();
        for (xb = 0; xb < count; xb++)
        {
                int tx = (int)(wx >> 16);
                int ty = (int)(wy >> 16);
                if (tx != prev_tx || ty != prev_ty)
                {
                        prev_tx = tx;
                        prev_ty = ty;
                        cur_br = false;
                        if ((unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight &&
                            tileheight[tx][ty].special == CELL_BRIDGE)
                        {
                                short eb, et;
                                BridgeDeckZ(tx, ty, &eb, &et);
                                (void)et;
                                if (is_floor ? (z_plane <= (long)eb) : (z_plane == (long)eb))
                                {
                                        cur_br = true;
                                        cur_mask = tilefillet[tx][ty];
                                }
                        }
                }
                if (cur_br)
                {
                        boolean in_deck = true;
                        if (cur_mask & 0x20)
                        {
                                long rx = wx & 0xffffL;
                                if (rx < 16384L || rx > 49152L) in_deck = false;
                        }
                        if (in_deck && (cur_mask & 0x40))
                        {
                                long ry = wy & 0xffffL;
                                if (ry < 16384L || ry > 49152L) in_deck = false;
                        }
                        if (in_deck)
                                dst[xb] = shadow_lut[3][dst[xb]];
                }
                wx += step4_x;
                wy += step4_y;
        }
}

static void DrawTexturedFloor(void)
{
        int half_h = horiz_y;
        int row_bytes = viewwidth;
        int half_w = viewwidth >> 1;
        int ceil_end_y = (span_max_ceil_y < half_h) ? span_max_ceil_y : (half_h - 1);
        int floor_beg_y = (span_min_floor_y >= half_h) ? span_min_floor_y : half_h;
        int y, a, px;
        int def_area = 0;
        byte *area_ftex[NUMAREAS];
        byte area_avg[NUMAREAS];
        byte area_dark[NUMAREAS];
        static byte *tile_floor_ptrs[maparea];
        static byte *tile_ceil_ptrs[maparea];
        static byte *tile_floor_mip16[maparea];
        static byte *tile_floor_mip8[maparea];
        static byte *tile_ceil_mip16[maparea];
        static byte *tile_ceil_mip8[maparea];
        static byte *area_ftex_m16[NUMAREAS];
        static byte *area_ftex_m8[NUMAREAS];
        static byte tile_floor_avg[maparea];
        static byte tile_ceil_avg[maparea];
        static short float_cell_idx[512];
        static short float_cell_topz[512];
        static short float_cell_botz[512];
        static word  float_cell_pic[512];
        static int   cached_float_cnt = 0;
        static short fspr_hang_z[64];
        static int   fspr_hang_cnt = 0;
        static short fspr_ground_z[64];
        static int   fspr_ground_cnt = 0;
        int float_cnt;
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
                area_avg[a] = (opt_notex && ft >= 0 && ft < MAXWALLTILES * 2) ? tex_avg_color[ft] : 0;
                area_dark[a] = opt_room_light && !area_has_lamp[a];
        }

        if (!tf_cache_valid || tf_cache_notex != opt_notex || tf_cache_fmode != opt_floor_mode ||
            tf_cache_hceil != opt_high_ceil || tf_cache_pages != Pages)
        {
                int fx, fy;
                ResetPlaneMipPool();
                for (a = 0; a < NUMAREAS; a++)
                {
                        word ft = (word)area_floor_tex[a];
                        GetOrBuildPlaneMip(ft, &area_ftex_m16[a], &area_ftex_m8[a]);
                }
                for (a = 0; a < maparea; a++)
                {
                        word fp = tile_floor_pic[a];
                        word cp = tile_ceil_pic[a];
                        tile_floor_ptrs[a] = Pages + (fp << 12);
                        tile_ceil_ptrs[a] = Pages + (cp << 12);
                        GetOrBuildPlaneMip(fp, &tile_floor_mip16[a], &tile_floor_mip8[a]);
                        GetOrBuildPlaneMip(cp, &tile_ceil_mip16[a], &tile_ceil_mip8[a]);
                        if (opt_notex)
                        {
                                tile_floor_avg[a] = (fp < MAXWALLTILES * 2) ? tex_avg_color[fp] : 0;
                                tile_ceil_avg[a] = (cp < MAXWALLTILES * 2) ? tex_avg_color[cp] : 0;
                        }
                }
                cached_float_cnt = 0;
                fspr_hang_cnt = 0;
                fspr_ground_cnt = 0;
                for (fy = 0; fy < mapheight; fy++)
                {
                        for (fx = 0; fx < mapwidth; fx++)
                        {
                                byte fsp = tileheight[fx][fy].special;
                                if (cached_float_cnt < 512)
                                {
                                        word faw = tileheight[fx][fy].archtex;
                                        boolean is_hang_f = ((tileheight[fx][fy].flags2 & TH2_HANGING) != 0);
                                        boolean is_short_custom = (!is_hang_f && fsp != CELL_BRIDGE && fsp != CELL_TRAPDOOR &&
                                                                   fsp != CELL_PANEL && fsp != CELL_FLOOR_SPRITE &&
                                                                   !(fsp == CELL_QUARTERBOX && (tilefillet[fx][fy] & 0x60)) &&
                                                                   IsOpenSpecialCell(fsp) &&
                                                                   (faw > 0 || (tileheight[fx][fy].sp_topz > tileheight[fx][fy].floorz &&
                                                                                tileheight[fx][fy].sp_topz < tileheight[fx][fy].ceilz)));
                                        boolean is_float_cell = (fsp == CELL_BRIDGE || fsp == CELL_TRAPDOOR) ||
                                                                (fsp == CELL_QUARTERBOX && (tilefillet[fx][fy] & 0x60) && !is_hang_f) ||
                                                                (is_hang_f && IsOpenSpecialCell(fsp)) ||
                                                                is_short_custom;
                                        if (tilemap[fx][fy] == 0 && is_float_cell &&
                                            !(fsp == CELL_PANEL && panel_sprite_map[fx][fy] > 0) &&
                                            (faw > 0 || is_hang_f || is_short_custom || fsp == CELL_BRIDGE || fsp == CELL_TRAPDOOR))
                                        {
                                                short ftop = opt_high_ceil ? (is_hang_f ? tileheight[fx][fy].ceilz : tileheight[fx][fy].sp_topz) : TILE_UNIT_HEIGHT;
                                                short fbot = is_hang_f ? (opt_high_ceil ? tileheight[fx][fy].sp_topz : TILE_UNIT_HEIGHT)
                                                                       : ((fsp == CELL_BRIDGE || fsp == CELL_TRAPDOOR) ? (short)(ftop - 8)
                                                                       : (is_short_custom ? tileheight[fx][fy].floorz
                                                                       : (short)(ftop - (TILE_UNIT_HEIGHT / 2))));
                                                if (fbot < tileheight[fx][fy].floorz)
                                                        fbot = tileheight[fx][fy].floorz;
                                                if (ftop > fbot)
                                                {
                                                        float_cell_idx[cached_float_cnt] = (short)((fy << mapshift) + fx);
                                                        float_cell_topz[cached_float_cnt] = ftop;
                                                        float_cell_botz[cached_float_cnt] = fbot;
                                                        float_cell_pic[cached_float_cnt] = (faw > 0) ? (word)horizwall[PlainWallTile(faw)]
                                                                                                     : (word)PickArchTextureHoriz(fx, fy);
                                                        cached_float_cnt++;
                                                }
                                        }
                                }
                                if (any_floor_sprites && fsp == CELL_FLOOR_SPRITE &&
                                    panel_sprite_map[fx][fy] > 0 &&
                                    !(tileheight[fx][fy].flags2 & TH2_FSPR_THICK))
                                {
                                        if (tileheight[fx][fy].flags2 & TH2_HANGING)
                                        {
                                                short cz = tileheight[fx][fy].ceilz;
                                                if (tileheight[fx][fy].sp_topz == cz && fspr_hang_cnt < 64)
                                                {
                                                        int k;
                                                        boolean dup = false;
                                                        for (k = 0; k < fspr_hang_cnt; k++) if (fspr_hang_z[k] == cz) { dup = true; break; }
                                                        if (!dup) fspr_hang_z[fspr_hang_cnt++] = cz;
                                                }
                                        }
                                        else
                                        {
                                                short fz = tileheight[fx][fy].floorz;
                                                if (tileheight[fx][fy].sp_topz == fz && fspr_ground_cnt < 64)
                                                {
                                                        int k;
                                                        boolean dup = false;
                                                        for (k = 0; k < fspr_ground_cnt; k++) if (fspr_ground_z[k] == fz) { dup = true; break; }
                                                        if (!dup) fspr_ground_z[fspr_ground_cnt++] = fz;
                                                }
                                        }
                                }
                        }
                }
                tf_cache_valid = true;
                tf_cache_notex = opt_notex;
                tf_cache_fmode = opt_floor_mode;
                tf_cache_hceil = opt_high_ceil;
                tf_cache_pages = Pages;
        }
        float_cnt = cached_float_cnt;

        base_x_off_fp = ((long)(-half_w) * 65536L) + 0x8000L;
        {
                static long row_cwx0[MAX_FRAME_PLANES][MAXSCANLINES], row_cwy0[MAX_FRAME_PLANES][MAXSCANLINES];
                static long row_csx[MAX_FRAME_PLANES][MAXSCANLINES], row_csy[MAX_FRAME_PLANES][MAXSCANLINES];
                static long row_fwx0[MAX_FRAME_PLANES][MAXSCANLINES], row_fwy0[MAX_FRAME_PLANES][MAXSCANLINES];
                static long row_fsx[MAX_FRAME_PLANES][MAXSCANLINES], row_fsy[MAX_FRAME_PLANES][MAXSCANLINES];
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
                                                            row_csx[c_idx], row_csy[c_idx]);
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
                                        sky_u_lut[px] = (word)(((long)ang * 512L / FINEANGLES) & 511);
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
                                                            row_fsx[f_idx], row_fsy[f_idx]);
                                else
                                        row_max_fy[f_idx] = -1;
                        }
                }

        {
        byte layer_has_fspr[64];
        byte layer_has_cspr[64];
        byte layer_has_flight[64];
        byte layer_has_clight[64];
        byte layer_has_fshadow[64];
        byte layer_has_cshadow[64];
        memset(layer_has_fspr, 0, sizeof(layer_has_fspr));
        memset(layer_has_cspr, 0, sizeof(layer_has_cspr));
        memset(layer_has_flight, 0, sizeof(layer_has_flight));
        memset(layer_has_clight, 0, sizeof(layer_has_clight));
        memset(layer_has_fshadow, 0, sizeof(layer_has_fshadow));
        memset(layer_has_cshadow, 0, sizeof(layer_has_cshadow));
        if (opt_shadows && floor_shadow_cnt > 0 && !opt_notex && floor_beg_y < viewheight && frame_floor_cnt > 0)
        {
                int si, fi;
                for (si = 0; si < floor_shadow_cnt; si++)
                {
                        if (!frame_fs_vis[si])
                                continue;
                        for (fi = 0; fi < frame_floor_cnt && fi < 64; fi++)
                        {
                                if (frame_floor_z[fi] == floor_shadows[si].floor_z ||
                                    (!floor_shadows[si].is_contact &&
                                     frame_floor_z[fi] >= floor_shadows[si].floor_z - 16 &&
                                     (long)frame_floor_z[fi] < (long)floor_shadows[si].lz &&
                                     (long)frame_floor_z[fi] < (long)floor_shadows[si].cz64 + (long)floor_shadows[si].h_spr))
                                        layer_has_fshadow[fi] = 1;
                        }
                }
        }
        if (opt_shadows && wall_shadow_cnt > 0 && !opt_notex && ceil_end_y >= 0 && frame_ceil_cnt > 0)
        {
                int wi, ci;
                for (wi = 0; wi < wall_shadow_cnt; wi++)
                {
                        if (!frame_ws_vis[wi] || wall_shadows[wi].skip_above)
                                continue;
                        for (ci = 0; ci < frame_ceil_cnt && ci < 64; ci++)
                        {
                                if (frame_ceil_z[ci] != SKY_PLANE_Z &&
                                    (long)wall_shadows[wi].lz < (long)frame_ceil_z[ci])
                                        layer_has_cshadow[ci] = 1;
                        }
                }
        }
        if (opt_lights && frame_pl_vis_any && !opt_notex)
        {
                int li, ci, fi;
                for (li = 0; li < point_light_cnt; li++)
                {
                        short lz;
                        if (!frame_pl_vis[li])
                                continue;
                        lz = point_lights[li].wz;
                        for (ci = 0; ci < frame_ceil_cnt && ci < 64; ci++)
                        {
                                long dz = (long)frame_ceil_z[ci] - (long)lz;
                                if (frame_ceil_z[ci] != SKY_PLANE_Z && dz >= -160L && dz <= 160L &&
                                    ((dz >> 1) * (dz >> 1)) <= 9216L)
                                        layer_has_clight[ci] = 1;
                        }
                        for (fi = 0; fi < frame_floor_cnt && fi < 64; fi++)
                        {
                                long dz = (long)frame_floor_z[fi] - (long)lz;
                                if (dz >= -160L && dz <= 160L &&
                                    ((dz >> 1) * (dz >> 1)) <= 9216L)
                                        layer_has_flight[fi] = 1;
                        }
                }
        }
        if (!opt_notex)
        {
                int k, ci, fi;
                if (ceil_end_y >= 0 && frame_ceil_cnt > 0)
                {
                        for (k = 0; k < fspr_hang_cnt; k++)
                        {
                                short cz = fspr_hang_z[k];
                                for (ci = 0; ci < frame_ceil_cnt && ci < 64; ci++)
                                {
                                        if (frame_ceil_z[ci] == cz)
                                                layer_has_cspr[ci] = 1;
                                }
                        }
                }
                if (floor_beg_y < viewheight && frame_floor_cnt > 0)
                {
                        for (k = 0; k < fspr_ground_cnt; k++)
                        {
                                short fz = fspr_ground_z[k];
                                for (fi = 0; fi < frame_floor_cnt && fi < 64; fi++)
                                {
                                        if (frame_floor_z[fi] == fz)
                                                layer_has_fspr[fi] = 1;
                                }
                        }
                }
        }

        layer_pl_z_cached = -999999L;
        {
                if (ceil_end_y >= 0 && frame_ceil_cnt > 0)
                {
                PROF_SCOPE(PROF_TEX_CEIL);
                for (c_idx = 0; c_idx < frame_ceil_cnt; c_idx++)
                {
                        int max_cy = row_max_cy[c_idx];
                        boolean is_sky = (frame_ceil_z[c_idx] == SKY_PLANE_Z);
                        int dz = (int)frame_ceil_z[c_idx] - (int)cur_viewz;
                        int ci_req = multi_ci ? c_idx : -1;
                        int fc_i;
                        boolean layer_has_moving_td = false;
                        boolean layer_has_bridge_ceil = false;
                        boolean layer_has_cspr_cur = (c_idx < 64 && layer_has_cspr[c_idx] != 0);
                        boolean layer_has_clight_cur = (!opt_notex && c_idx < 64 && layer_has_clight[c_idx] != 0);
                        boolean layer_has_cshadow_cur = (!opt_notex && c_idx < 64 && layer_has_cshadow[c_idx] != 0);
                        if (max_cy < 0 || (!is_sky && dz <= 0))
                                continue;
                        if (layer_has_clight_cur)
                                UpdateLayerPLCache((long)frame_ceil_z[c_idx]);
                        if (!is_sky)
                        {
                                for (fc_i = 0; fc_i < float_cnt; fc_i++)
                                {
                                        if (float_cell_botz[fc_i] == frame_ceil_z[c_idx])
                                        {
                                                int ta = float_cell_idx[fc_i];
                                                int fx = ta & (MAPSIZE - 1), fy = ta >> mapshift;
                                                word wp = float_cell_pic[fc_i];
                                                tile_ceil_ptrs[ta] = Pages + (wp << 12);
                                                if (opt_notex && wp < MAXWALLTILES * 2)
                                                        tile_ceil_avg[ta] = tex_avg_color[wp];
                                                if (tileheight[fx][fy].special == CELL_TRAPDOOR &&
                                                    trapdoor_map[fx][fy] > 0 &&
                                                    trapdoorlist[trapdoor_map[fx][fy] - 1].frac > 0)
                                                        layer_has_moving_td = true;
                                                if (!opt_notex && tileheight[fx][fy].special == CELL_BRIDGE)
                                                        layer_has_bridge_ceil = true;
                                        }
                                }
                        }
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
                                        byte *dst = vbuf + y * 320;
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
                                                        int si;
                                                        for (si = 0; si < row_bytes; si++)
                                                                *sdst++ = srow[sky_u_lut[si]];
                                                }
                                        }
                                        else
                                        {
                                                int xcur = (ci_req >= 0) ? frame_ceil_min_x[c_idx] : 0;
                                                int xend = (ci_req >= 0) ? (frame_ceil_max_x[c_idx] + 1) : row_bytes;
                                                int x0, len;
                                                if (xcur < 0) xcur = 0;
                                                if (xend > row_bytes) xend = row_bytes;
                                                while (xcur < xend)
                                                {
                                                        while (xcur < xend && !IsCeilSpanUncov(xcur, y, ci_req))
                                                                xcur++;
                                                        if (xcur >= xend)
                                                                break;
                                                        x0 = xcur;
                                                        while (xcur < xend && IsCeilSpanUncov(xcur, y, ci_req))
                                                                xcur++;
                                                        len = xcur - x0;
                                                        if (opt_notex)
                                                                memset(dst + x0, s_dbg, len);
                                                        else
                                                        {
                                                                byte *sdst = dst + x0;
                                                                int si;
                                                                for (si = x0; si < xcur; si++)
                                                                        *sdst++ = srow[sky_u_lut[si]];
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
                                long step4_x = row_csx[c_idx][y];
                                long step4_y = row_csy[c_idx][y];
                                byte *dst = vbuf + y * 320;
                                int dy = half_h - 1 - y;
                                int dy_eq = (dy * 32) / dz;
                                byte *lit_slut;
                                byte *dark_slut;
                                byte *cur_ftex = area_ftex[def_area];
                                byte *cur_m16 = area_ftex_m16[def_area];
                                byte *cur_m8 = area_ftex_m8[def_area];
                                byte *cur_slut;
                                long asx = (step4_x < 0) ? -step4_x : step4_x;
                                long asy = (step4_y < 0) ? -step4_y : step4_y;
                                long ms = (asx > asy) ? asx : asy;
                                int row_mip = (ms >= 8192L) ? 2 : ((ms >= 3072L) ? 1 : 0);
                                if (dy_eq < 0) dy_eq = 0;
                                else if (dy_eq >= viewheight) dy_eq = viewheight - 1;
                                lit_slut = eq_ceil_lit[dy_eq];
                                dark_slut = eq_ceil_dark[dy_eq];
                                cur_slut = area_dark[def_area] ? dark_slut : lit_slut;

                                if (!multi_ci && y < span_min_ceil_cov_y)
                                {
                                        EMIT_PLANE_SPAN(dst, row_bytes, wx, wy, tile_ceil_ptrs, tile_ceil_mip16, tile_ceil_mip8, tile_ceil_avg, row_mip, cur_m16, cur_m8);
                                        if (layer_has_clight_cur)
                                                PatchPointLightPlaneSpan(dst, row_bytes, wx, wy, step4_x, step4_y,
                                                                         (long)frame_ceil_z[c_idx], tile_ceil_ptrs, area_dark, eq_ceil_shade[dy_eq]);
                                        if (layer_has_moving_td)
                                                PatchMovingTrapdoorSpan(dst, row_bytes, wx, wy, step4_x, step4_y,
                                                                        (long)frame_ceil_z[c_idx], tile_ceil_ptrs, tile_ceil_avg, area_dark, lit_slut, dark_slut,
                                                                        eq_ceil_shade[dy_eq], false, plane_dbg_col);
                                        if (layer_has_cspr_cur)
                                                OverlayFloorSpriteSpan(dst, row_bytes, wx, wy, step4_x, step4_y,
                                                                       (long)frame_ceil_z[c_idx], area_dark, lit_slut, dark_slut, eq_ceil_shade[dy_eq], true);
                                        if (layer_has_cshadow_cur)
                                                PatchCeilShadowSpan(dst, row_bytes, wx, wy, step4_x, step4_y, (long)frame_ceil_z[c_idx]);
                                        if (layer_has_bridge_ceil)
                                                ShadeBridgeSpan(dst, row_bytes, wx, wy, step4_x, step4_y, (long)frame_ceil_z[c_idx], false);
                                }
                                else
                                {
                                        int xcur = (ci_req >= 0) ? frame_ceil_min_x[c_idx] : 0;
                                        int xend = (ci_req >= 0) ? (frame_ceil_max_x[c_idx] + 1) : row_bytes;
                                        int x0, len;
                                        if (xcur < 0) xcur = 0;
                                        if (xend > row_bytes) xend = row_bytes;
                                        while (xcur < xend)
                                        {
                                                while (xcur < xend && !IsCeilSpanUncov(xcur, y, ci_req))
                                                        xcur++;
                                                if (xcur >= xend)
                                                        break;
                                                x0 = xcur;
                                                while (xcur < xend && IsCeilSpanUncov(xcur, y, ci_req))
                                                        xcur++;
                                                len = xcur - x0;
                                                EMIT_PLANE_SPAN(dst + x0, len,
                                                                wx + (long)x0 * step4_x, wy + (long)x0 * step4_y,
                                                                tile_ceil_ptrs, tile_ceil_mip16, tile_ceil_mip8, tile_ceil_avg, row_mip, cur_m16, cur_m8);
                                                if (layer_has_clight_cur)
                                                        PatchPointLightPlaneSpan(dst + x0, len,
                                                                                 wx + (long)x0 * step4_x, wy + (long)x0 * step4_y,
                                                                                 step4_x, step4_y, (long)frame_ceil_z[c_idx],
                                                                                 tile_ceil_ptrs, area_dark, eq_ceil_shade[dy_eq]);
                                                if (layer_has_moving_td)
                                                        PatchMovingTrapdoorSpan(dst + x0, len,
                                                                                wx + (long)x0 * step4_x, wy + (long)x0 * step4_y,
                                                                                step4_x, step4_y, (long)frame_ceil_z[c_idx],
                                                                                tile_ceil_ptrs, tile_ceil_avg, area_dark, lit_slut, dark_slut,
                                                                                eq_ceil_shade[dy_eq], false, plane_dbg_col);
                                                if (layer_has_cspr_cur)
                                                        OverlayFloorSpriteSpan(dst + x0, len,
                                                                               wx + (long)x0 * step4_x, wy + (long)x0 * step4_y,
                                                                               step4_x, step4_y, (long)frame_ceil_z[c_idx],
                                                                               area_dark, lit_slut, dark_slut, eq_ceil_shade[dy_eq], true);
                                                if (layer_has_cshadow_cur)
                                                        PatchCeilShadowSpan(dst + x0, len,
                                                                            wx + (long)x0 * step4_x, wy + (long)x0 * step4_y,
                                                                            step4_x, step4_y, (long)frame_ceil_z[c_idx]);
                                                if (layer_has_bridge_ceil)
                                                        ShadeBridgeSpan(dst + x0, len,
                                                                        wx + (long)x0 * step4_x, wy + (long)x0 * step4_y,
                                                                        step4_x, step4_y, (long)frame_ceil_z[c_idx], false);
                                        }
                                }
                        }
                        {
                                int fc_i;
                                for (fc_i = 0; fc_i < float_cnt; fc_i++)
                                {
                                        if (float_cell_botz[fc_i] == frame_ceil_z[c_idx])
                                        {
                                                int ta = float_cell_idx[fc_i];
                                                word cp = tile_ceil_pic[ta];
                                                tile_ceil_ptrs[ta] = Pages + (cp << 12);
                                                if (opt_notex && cp < MAXWALLTILES * 2)
                                                        tile_ceil_avg[ta] = tex_avg_color[cp];
                                        }
                                }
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
                        int fc_i;
                        boolean layer_has_moving_td = false;
                        boolean layer_has_bridge_floor = false;
                        boolean layer_has_fspr_cur = (f_idx < 64 && layer_has_fspr[f_idx] != 0);
                        boolean layer_has_flight_cur = (!opt_notex && f_idx < 64 && layer_has_flight[f_idx] != 0);
                        boolean layer_has_fshadow_cur = (!opt_notex && f_idx < 64 && layer_has_fshadow[f_idx] != 0);
                        if (max_fy < min_fy || dz <= 0)
                                continue;
                        if (layer_has_flight_cur)
                                UpdateLayerPLCache((long)frame_floor_z[f_idx]);
                        for (fc_i = 0; fc_i < float_cnt; fc_i++)
                        {
                                if (!opt_notex && !layer_has_bridge_floor &&
                                    frame_floor_z[f_idx] <= float_cell_botz[fc_i])
                                {
                                        int ta_b = float_cell_idx[fc_i];
                                        int bx_b = ta_b & (MAPSIZE - 1), by_b = ta_b >> mapshift;
                                        if (tileheight[bx_b][by_b].special == CELL_BRIDGE)
                                                layer_has_bridge_floor = true;
                                }
                                if (float_cell_topz[fc_i] == frame_floor_z[f_idx])
                                {
                                        int ta = float_cell_idx[fc_i];
                                        int fx = ta & (MAPSIZE - 1), fy = ta >> mapshift;
                                        word wp = float_cell_pic[fc_i];
                                        tile_floor_ptrs[ta] = Pages + (wp << 12);
                                        if (opt_notex && wp < MAXWALLTILES * 2)
                                                tile_floor_avg[ta] = tex_avg_color[wp];
                                        if (tileheight[fx][fy].special == CELL_TRAPDOOR &&
                                            trapdoor_map[fx][fy] > 0 &&
                                            trapdoorlist[trapdoor_map[fx][fy] - 1].frac > 0)
                                                layer_has_moving_td = true;
                                }
                        }
                        if (opt_notex == 1)
                        {
                                short fz = frame_floor_z[f_idx];
                                plane_dbg_col = dbg_col[(fz < 0) ? DBG_FLOOR_LOW : ((fz > 0) ? DBG_FLOOR_HIGH : DBG_FLOOR_0)];
                        }
                        for (y = min_fy; y <= max_fy; y++)
                        {
                                long wx = row_fwx0[f_idx][y];
                                long wy = row_fwy0[f_idx][y];
                                long step4_x = row_fsx[f_idx][y];
                                long step4_y = row_fsy[f_idx][y];
                                byte *dst = vbuf + y * 320;
                                int dy = y - half_h;
                                int dy_eq = (dy * 32) / dz;
                                byte *lit_slut;
                                byte *dark_slut;
                                byte *cur_ftex = area_ftex[def_area];
                                byte *cur_m16 = area_ftex_m16[def_area];
                                byte *cur_m8 = area_ftex_m8[def_area];
                                byte *cur_slut;
                                long asx = (step4_x < 0) ? -step4_x : step4_x;
                                long asy = (step4_y < 0) ? -step4_y : step4_y;
                                long ms = (asx > asy) ? asx : asy;
                                int row_mip = (ms >= 8192L) ? 2 : ((ms >= 3072L) ? 1 : 0);
                                if (dy_eq < 0) dy_eq = 0;
                                else if (dy_eq >= viewheight) dy_eq = viewheight - 1;
                                lit_slut = eq_floor_lit[dy_eq];
                                dark_slut = eq_floor_dark[dy_eq];
                                cur_slut = area_dark[def_area] ? dark_slut : lit_slut;

                                if (!multi_fi && y >= span_max_floor_y && y <= span_min_floor_bot)
                                {
                                        EMIT_PLANE_SPAN(dst, row_bytes, wx, wy, tile_floor_ptrs, tile_floor_mip16, tile_floor_mip8, tile_floor_avg, row_mip, cur_m16, cur_m8);
                                        if (layer_has_flight_cur)
                                                PatchPointLightPlaneSpan(dst, row_bytes, wx, wy, step4_x, step4_y,
                                                                         (long)frame_floor_z[f_idx], tile_floor_ptrs, area_dark, eq_floor_shade[dy_eq]);
                                        if (layer_has_moving_td)
                                                PatchMovingTrapdoorSpan(dst, row_bytes, wx, wy, step4_x, step4_y,
                                                                        (long)frame_floor_z[f_idx], tile_floor_ptrs, tile_floor_avg, area_dark, lit_slut, dark_slut,
                                                                        eq_floor_shade[dy_eq], true, plane_dbg_col);
                                        if (layer_has_fspr_cur)
                                                OverlayFloorSpriteSpan(dst, row_bytes, wx, wy, step4_x, step4_y,
                                                                       (long)frame_floor_z[f_idx], area_dark, lit_slut, dark_slut, eq_floor_shade[dy_eq], false);
                                        if (layer_has_fshadow_cur)
                                                PatchFloorShadowSpan(dst, row_bytes, wx, wy, step4_x, step4_y,
                                                                     (long)frame_floor_z[f_idx], tile_floor_ptrs, area_dark, eq_floor_shade[dy_eq]);
                                        if (layer_has_bridge_floor)
                                                ShadeBridgeSpan(dst, row_bytes, wx, wy, step4_x, step4_y,
                                                                (long)frame_floor_z[f_idx], true);
                                }
                                else
                                {
                                        int xcur = (fi_req >= 0) ? frame_floor_min_x[f_idx] : 0;
                                        int xend = (fi_req >= 0) ? (frame_floor_max_x[f_idx] + 1) : row_bytes;
                                        int x0, len;
                                        if (xcur < 0) xcur = 0;
                                        if (xend > row_bytes) xend = row_bytes;
                                        while (xcur < xend)
                                        {
                                                while (xcur < xend && !IsFloorSpanUncov(xcur, y, fi_req))
                                                        xcur++;
                                                if (xcur >= xend)
                                                        break;
                                                x0 = xcur;
                                                while (xcur < xend && IsFloorSpanUncov(xcur, y, fi_req))
                                                        xcur++;
                                                len = xcur - x0;
                                                EMIT_PLANE_SPAN(dst + x0, len,
                                                                wx + (long)x0 * step4_x, wy + (long)x0 * step4_y,
                                                                tile_floor_ptrs, tile_floor_mip16, tile_floor_mip8, tile_floor_avg, row_mip, cur_m16, cur_m8);
                                                if (layer_has_flight_cur)
                                                        PatchPointLightPlaneSpan(dst + x0, len,
                                                                                 wx + (long)x0 * step4_x, wy + (long)x0 * step4_y,
                                                                                 step4_x, step4_y, (long)frame_floor_z[f_idx],
                                                                                 tile_floor_ptrs, area_dark, eq_floor_shade[dy_eq]);
                                                if (layer_has_moving_td)
                                                        PatchMovingTrapdoorSpan(dst + x0, len,
                                                                                wx + (long)x0 * step4_x, wy + (long)x0 * step4_y,
                                                                                step4_x, step4_y, (long)frame_floor_z[f_idx],
                                                                                tile_floor_ptrs, tile_floor_avg, area_dark, lit_slut, dark_slut,
                                                                                eq_floor_shade[dy_eq], true, plane_dbg_col);
                                                if (layer_has_fspr_cur)
                                                        OverlayFloorSpriteSpan(dst + x0, len,
                                                                               wx + (long)x0 * step4_x, wy + (long)x0 * step4_y,
                                                                               step4_x, step4_y, (long)frame_floor_z[f_idx],
                                                                               area_dark, lit_slut, dark_slut, eq_floor_shade[dy_eq], false);
                                                if (layer_has_fshadow_cur)
                                                        PatchFloorShadowSpan(dst + x0, len,
                                                                             wx + (long)x0 * step4_x, wy + (long)x0 * step4_y,
                                                                             step4_x, step4_y, (long)frame_floor_z[f_idx],
                                                                             tile_floor_ptrs, area_dark, eq_floor_shade[dy_eq]);
                                                if (layer_has_bridge_floor)
                                                        ShadeBridgeSpan(dst + x0, len,
                                                                        wx + (long)x0 * step4_x, wy + (long)x0 * step4_y,
                                                                        step4_x, step4_y, (long)frame_floor_z[f_idx], true);
                                        }
                                }
                        }
                        {
                                int fc_i;
                                for (fc_i = 0; fc_i < float_cnt; fc_i++)
                                {
                                        if (float_cell_topz[fc_i] == frame_floor_z[f_idx])
                                        {
                                                int ta = float_cell_idx[fc_i];
                                                word fp = tile_floor_pic[ta];
                                                tile_floor_ptrs[ta] = Pages + (fp << 12);
                                                if (opt_notex && fp < MAXWALLTILES * 2)
                                                        tile_floor_avg[ta] = tex_avg_color[fp];
                                        }
                                }
                        }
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


static byte sprite_flip_x = 0;
static long cur_sprite_wx = 0, cur_sprite_wy = 0;
static boolean cur_sprite_has_wpos = false;

#define COL_SPR_TOP_H   12
#define COL_SPR_MID_Y0  20
#define COL_SPR_MID_H   13
#define COL_SPR_BOT_Y0  52
#define COL_SPR_BOT_H   12

static void DecodeSpriteColumn64 (const t_compshape *shape, const word *cline, short col_tex[64])
{
        const word *line = cline;
        int y;
        for (y = 0; y < 64; y++)
                col_tex[y] = -1;
        while (*line)
        {
                unsigned starty = (*(line + 2)) >> 1;
                unsigned endy = (*line) >> 1;
                short newstart = (short)(*(line + 1));
                unsigned j;
                if (endy > 64) endy = 64;
                for (j = starty; j < endy; j++)
                {
                        byte rawcol = ((const byte *)shape)[newstart + (int)j];
                        if (rawcol != SPR_SHADOW_IDX)
                                col_tex[j] = (short)rawcol;
                }
                line += 3;
        }
}

static void EmitTallColumnSlice (int lpix, int col_wh, const short col_tex[64],
                                 int col_h, int top_y, int bot_y,
                                 int pclip_top, int pclip_bot, const byte *curshades)
{
        int span_y = bot_y - top_y;
        int k_start, k_end, k, prev_y;
        int bot_start_k = col_h - COL_SPR_BOT_H;

        if (col_h <= 0 || span_y <= 0 || bot_y <= pclip_top || top_y >= pclip_bot)
                return;

        k_start = 0;
        if (top_y < pclip_top)
        {
                k_start = (int)(((long)(pclip_top - top_y) * (long)col_h) / (long)span_y);
                if (k_start > 0) k_start--;
        }
        k_end = col_h;
        if (bot_y > pclip_bot)
        {
                k_end = (int)(((long)(pclip_bot - top_y) * (long)col_h) / (long)span_y) + 2;
                if (k_end > col_h) k_end = col_h;
        }
        if (k_start >= k_end)
                return;

        prev_y = top_y + (int)(((long)k_start * (long)span_y) / (long)col_h);
        for (k = k_start; k < k_end; k++)
        {
                int scrstarty = prev_y;
                int screndy = top_y + (int)(((long)(k + 1) * (long)span_y) / (long)col_h);
                int src_j;
                short rawcol;
                prev_y = screndy;
                if (screndy <= pclip_top) continue;
                if (scrstarty >= pclip_bot) break;
                if (scrstarty < pclip_top) scrstarty = pclip_top;
                if (screndy > pclip_bot) screndy = pclip_bot;
                if (scrstarty >= screndy) continue;

                if (k < COL_SPR_TOP_H)
                        src_j = k;
                else if (k >= bot_start_k)
                        src_j = COL_SPR_BOT_Y0 + (k - bot_start_k);
                else
                        src_j = COL_SPR_MID_Y0 + ((k - COL_SPR_TOP_H) % COL_SPR_MID_H);

                rawcol = col_tex[src_j];
                if (rawcol >= 0)
                {
#ifdef SHADE_COUNT
                        byte col = curshades[rawcol];
#else
                        byte col = (byte)rawcol;
                        (void)curshades;
#endif
                        EmitClippedSpriteRun(lpix, col_wh, col, scrstarty, screndy);
                }
        }
}

#if 0
static void EmitClippedSpriteShadowRun(int lpix, int spr_wh, int y0, int y1)
{
        byte *vmem = vbuf + y0 * 320 + lpix;
        if (!wall_shade_built)
                BuildWallShadeLUT();
        if (col_socc_cnt[lpix] == 0)
        {
                while (y0 < y1)
                {
                        *vmem = shadow_lut[2][*vmem];
                        vmem += 320;
                        y0++;
                }
                return;
        }
        while (y0 < y1)
        {
                if (!IsPixOccludedByColSocc(lpix, spr_wh, y0))
                        *vmem = shadow_lut[2][*vmem];
                vmem += 320;
                y0++;
        }
}
#endif

static int spr_clip_ymin = 0;
static int spr_clip_ymax = 64;
static signed char lamp_split_cache[1024];
static boolean lamp_split_cache_init = false;

static int FindLampSpriteSplitRow (int shapenum)
{
        t_compshape *shape;
        word *cmdptr, *line;
        byte row_pix[64];
        int i, y, first_on = -1, last_on = -1;
        int best_gap_start = -1, best_gap_end = -1, best_gap_len = 0;
        int cur_gs = -1;

        if (shapenum < 0 || shapenum >= 1024)
                return 0;
        if (!lamp_split_cache_init)
        {
                memset(lamp_split_cache, -1, sizeof(lamp_split_cache));
                lamp_split_cache_init = true;
        }
        if (lamp_split_cache[shapenum] >= 0)
                return (int)lamp_split_cache[shapenum];

        shape = (t_compshape *)(Pages + ((PMSpriteStart + shapenum) << 12));
        if (shape->leftpix > shape->rightpix || shape->rightpix >= 64)
        {
                lamp_split_cache[shapenum] = 0;
                return 0;
        }

        memset(row_pix, 0, sizeof(row_pix));
        cmdptr = (word *)shape->dataofs;
        for (i = shape->leftpix; i <= shape->rightpix; i++, cmdptr++)
        {
                int guard = 0;
                line = (word *)((byte *)shape + *cmdptr);
                while (*line && guard++ < 32)
                {
                        int sy = (*(line + 2)) >> 1;
                        int ey = (*line) >> 1;
                        if (sy < 0) sy = 0;
                        if (ey > 64) ey = 64;
                        for (y = sy; y < ey; y++)
                                row_pix[y] = 1;
                        line += 3;
                }
        }

        for (y = 0; y < 64; y++)
        {
                if (row_pix[y])
                {
                        if (first_on < 0) first_on = y;
                        last_on = y;
                }
        }
        if (first_on < 0 || last_on <= first_on + 8)
        {
                lamp_split_cache[shapenum] = 0;
                return 0;
        }

        for (y = first_on; y <= last_on; y++)
        {
                if (!row_pix[y])
                {
                        if (cur_gs < 0)
                                cur_gs = y;
                }
                else if (cur_gs >= 0)
                {
                        int glen = y - cur_gs;
                        if (glen > best_gap_len)
                        {
                                best_gap_len = glen;
                                best_gap_start = cur_gs;
                                best_gap_end = y;
                        }
                        cur_gs = -1;
                }
        }

        /* Require at least 8 completely transparent rows between ceiling body and floor light pool */
        if (best_gap_len >= 8 && best_gap_start > first_on && best_gap_end <= last_on)
        {
                lamp_split_cache[shapenum] = (signed char)best_gap_end;
                return best_gap_end;
        }
        lamp_split_cache[shapenum] = 0;
        return 0;
}

void ScaleShape (int xcenter, int shapenum, unsigned height)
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
        byte col;
#ifdef SHADE_COUNT
        byte shade;
        byte *curshades;
#endif

        shape=(t_compshape *)(Pages+((PMSpriteStart+shapenum)<<12));

        scale=height>>3;                 // low three bits are fractional
        if(!scale/* || scale>maxscale*/) return;   // too close or far away

#ifdef SHADE_COUNT
        if (IsAnimatedLampFrame((short)shapenum))
                shade=0;
        else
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
                        if(opt_lights && frame_pl_vis_any && height > 0)
                        {
                                long sx64, sy64;
                                int boost;
                                if(cur_sprite_has_wpos)
                                {
                                        sx64 = cur_sprite_wx >> 10;
                                        sy64 = cur_sprite_wy >> 10;
                                }
                                else
                                {
                                        long dist64 = (heightnumerator >> 2) / (long)height;
                                        long tx_fp = (((long)(xcenter - (viewwidth >> 1))) << 10) / (long)scale;
                                        long dir_x = (viewcos >> 6) + ((tx_fp * (viewsin >> 6)) >> 10);
                                        long dir_y = -(viewsin >> 6) + ((tx_fp * (viewcos >> 6)) >> 10);
                                        sx64 = (viewx >> 10) + ((dist64 * dir_x) >> 10);
                                        sy64 = (viewy >> 10) + ((dist64 * dir_y) >> 10);
                                }
                                boost = EvalPointLightBoost(sx64, sy64, (long)(cur_sprite_z + 32), (int)(sx64 >> 6), (int)(sy64 >> 6));
                                if(boost > 0)
                                {
                                        int ns = (int)shade - boost * 9;
                                        shade = (byte)((ns > 0) ? ns : 0);
                                }
                        }
                        break;
        }
        curshades=shadetable[shade];
#endif

        pixheight=scale*2;
        actx=xcenter-scale;
        upperedge=horiz_y-(int)(((long)(cur_sprite_z+64-cur_viewz)*(long)height)/256L);

        {
                int start_i, end_i, cmd_step;
                if (sprite_flip_x)
                {
                        start_i = 63 - (int)shape->rightpix;
                        end_i = 63 - (int)shape->leftpix;
                        cmdptr = (word *)shape->dataofs + (shape->rightpix - shape->leftpix);
                        cmd_step = -1;
                }
                else
                {
                        start_i = (int)shape->leftpix;
                        end_i = (int)shape->rightpix;
                        cmdptr = (word *)shape->dataofs;
                        cmd_step = 1;
                }

        for(i=start_i,pixcnt=i*pixheight,rpix=(pixcnt>>6)+actx;i<=end_i;i++,cmdptr+=cmd_step)
        {
                lpix=rpix;
                if(lpix>=viewwidth) break;
                pixcnt+=pixheight;
                rpix=(pixcnt>>6)+actx;
                if(lpix!=rpix && rpix>0)
                {
                        if(lpix<0) lpix=0;
                        if(rpix>viewwidth) rpix=viewwidth,i=end_i+1;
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
                                        line=cline;
                                        while(*line)
                                        {
                                                starty=(*(line+2))>>1;
                                                endy=(*line)>>1;
                                                newstart=(*(line+1));
                                                if((int)starty<spr_clip_ymin) starty=(unsigned)spr_clip_ymin;
                                                if((int)endy>spr_clip_ymax) endy=(unsigned)spr_clip_ymax;
                                                if(starty>=endy)
                                                {
                                                        line+=3;
                                                        continue;
                                                }
                                                j=starty;
                                                ycnt=j*pixheight;
                                                screndy=(ycnt>>6)+upperedge;
                                                for(;j<endy;j++)
                                                {
                                                        scrstarty=screndy;
                                                        ycnt+=pixheight;
                                                        screndy=(ycnt>>6)+upperedge;
                                                        if(scrstarty!=screndy && screndy>0)
                                                        {
                                                                byte rawcol = ((byte *)shape)[newstart+j];
                                                                if(scrstarty<0) scrstarty=0;
                                                                if(screndy>viewheight) screndy=viewheight,j=endy;
                                                                {
                                                                        int draw_end = (screndy < pclip_bot) ? screndy : pclip_bot;
                                                                        int draw_start = (scrstarty > pclip_top) ? scrstarty : pclip_top;
                                                                        if(draw_start < draw_end)
                                                                        {
                                                                                if (rawcol != SPR_SHADOW_IDX)
                                                                                {
#ifdef SHADE_COUNT
                                                                                        col=curshades[rawcol];
#else
                                                                                        col=rawcol;
#endif
                                                                                        EmitClippedSpriteRun(lpix, (int)height, col, draw_start, draw_end);
                                                                                }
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
}

static void ScaleTallColumnShape (int xcenter, int shapenum, unsigned height, short base_z, short top_z)
{
        t_compshape *shape;
        unsigned scale, pixheight;
        word *cmdptr;
        word *cline;
        int actx, i, lpix, rpix, pixcnt;
        int top_y, bot_y, col_h;
        short col_tex[64];
#ifdef SHADE_COUNT
        byte shade;
        byte *curshades;
#else
        const byte *curshades = NULL;
#endif

        col_h = (int)(top_z - base_z);
        if (col_h <= TILE_UNIT_HEIGHT)
        {
                cur_sprite_z = base_z;
                ScaleShape(xcenter, shapenum, height);
                return;
        }

        shape = (t_compshape *)(Pages + ((PMSpriteStart + shapenum) << 12));
        scale = height >> 3;
        if (!scale) return;

#ifdef SHADE_COUNT
        shade = (byte)((scale << 2) / ((maxscaleshl2 >> 8) + 1 + LSHADE_flag));
        if (shade > 32) shade = 32;
        else if (shade < 1) shade = 1;
        shade = (byte)(32 - shade);
        if (opt_lights && frame_pl_vis_any && height > 0)
        {
                long sx64, sy64;
                int boost;
                if (cur_sprite_has_wpos)
                {
                        sx64 = cur_sprite_wx >> 10;
                        sy64 = cur_sprite_wy >> 10;
                }
                else
                {
                        long dist64 = (heightnumerator >> 2) / (long)height;
                        long tx_fp = (((long)(xcenter - (viewwidth >> 1))) << 10) / (long)scale;
                        long dir_x = (viewcos >> 6) + ((tx_fp * (viewsin >> 6)) >> 10);
                        long dir_y = -(viewsin >> 6) + ((tx_fp * (viewcos >> 6)) >> 10);
                        sx64 = (viewx >> 10) + ((dist64 * dir_x) >> 10);
                        sy64 = (viewy >> 10) + ((dist64 * dir_y) >> 10);
                }
                boost = EvalPointLightBoost(sx64, sy64, (long)(base_z + 32), (int)(sx64 >> 6), (int)(sy64 >> 6));
                if (boost > 0)
                {
                        int ns = (int)shade - boost * 9;
                        shade = (byte)((ns > 0) ? ns : 0);
                }
        }
        curshades = shadetable[shade];
#endif

        pixheight = scale * 2;
        actx = xcenter - (int)scale;
        top_y = horiz_y - (int)(((long)(top_z - cur_viewz) * (long)height) / 256L);
        bot_y = horiz_y - (int)(((long)(base_z - cur_viewz) * (long)height) / 256L);
        if (bot_y <= top_y || bot_y <= 0 || top_y >= viewheight)
                return;

        {
                int start_i, end_i, cmd_step;
                if (sprite_flip_x)
                {
                        start_i = 63 - (int)shape->rightpix;
                        end_i = 63 - (int)shape->leftpix;
                        cmdptr = (word *)shape->dataofs + (shape->rightpix - shape->leftpix);
                        cmd_step = -1;
                }
                else
                {
                        start_i = (int)shape->leftpix;
                        end_i = (int)shape->rightpix;
                        cmdptr = (word *)shape->dataofs;
                        cmd_step = 1;
                }
        for (i = start_i, pixcnt = i * (int)pixheight, rpix = (pixcnt >> 6) + actx;
             i <= end_i; i++, cmdptr += cmd_step)
        {
                lpix = rpix;
                if (lpix >= viewwidth) break;
                pixcnt += (int)pixheight;
                rpix = (pixcnt >> 6) + actx;
                if (lpix != rpix && rpix > 0)
                {
                        boolean decoded = false;
                        if (lpix < 0) lpix = 0;
                        if (rpix > viewwidth) { rpix = viewwidth; i = end_i + 1; }
                        cline = (word *)((byte *)shape + *cmdptr);
                        while (lpix < rpix)
                        {
                                if (wallheight[lpix] <= height)
                                {
                                        int pclip_top = 0, pclip_bot = viewheight;
                                        if (col_topdoor_wh[lpix] > (int)height && col_topdoor_y[lpix] > pclip_top)
                                                pclip_top = col_topdoor_y[lpix];
                                        if (col_botdoor_wh[lpix] > (int)height && col_botdoor_y[lpix] < pclip_bot)
                                                pclip_bot = col_botdoor_y[lpix];
                                        if (col_clip_cnt[lpix] > 0)
                                        {
                                                int pc;
                                                for (pc = 0; pc < col_clip_cnt[lpix]; pc++)
                                                {
                                                        if (col_clip[lpix][pc].wh > (int)height)
                                                        {
                                                                if (col_clip[lpix][pc].ytop > pclip_top)
                                                                        pclip_top = col_clip[lpix][pc].ytop;
                                                                if (col_clip[lpix][pc].ybot < pclip_bot)
                                                                        pclip_bot = col_clip[lpix][pc].ybot;
                                                        }
                                                }
                                        }
                                        if (!decoded)
                                        {
                                                DecodeSpriteColumn64(shape, cline, col_tex);
                                                decoded = true;
                                        }
                                        EmitTallColumnSlice(lpix, (int)height, col_tex, col_h,
                                                            top_y, bot_y, pclip_top, pclip_bot, curshades);
                                }
                                lpix++;
                        }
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
        byte col;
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
                                line=cline;
                                while(*line)
                                {
                                        starty=(*(line+2))>>1;
                                        endy=(*line)>>1;
                                        newstart=(*(line+1));
                                        j=starty;
                                        ycnt=j*pixheight;
                                        screndy=(ycnt>>6)+upperedge;
                                        if(screndy<0) vmem=vbuf+lpix;
                                        else vmem=vbuf+screndy*320+lpix;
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

                                                        if(col != SPR_SHADOW_IDX)
                                                        {
                                                                while(scrstarty<screndy)
                                                                {
                                                                        *vmem=col;
                                                                        vmem+=320;
                                                                        scrstarty++;
                                                                }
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
        short   split_fz;
        short   col_top_z;
        byte    split_y;
        fixed   wx, wy;
        byte    rot_lock;
        byte    flip_x;
} visobj_t;

visobj_t        vislist[MAXVISABLE];
visobj_t *visptr,*visstep,*farthest;

static boolean IsTileAreaConnected (int tx, int ty)
{
        word atile;
        if (tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
                return false;
        atile = MAPSPOT(tx, ty, 0);
        if (atile >= AREATILE && atile < AREATILE + NUMAREAS)
                return vis_area[atile - AREATILE] != 0;
        if (tx > 0)
        {
                atile = MAPSPOT(tx - 1, ty, 0);
                if (atile >= AREATILE && atile < AREATILE + NUMAREAS && vis_area[atile - AREATILE])
                        return true;
        }
        if (tx < mapwidth - 1)
        {
                atile = MAPSPOT(tx + 1, ty, 0);
                if (atile >= AREATILE && atile < AREATILE + NUMAREAS && vis_area[atile - AREATILE])
                        return true;
        }
        if (ty > 0)
        {
                atile = MAPSPOT(tx, ty - 1, 0);
                if (atile >= AREATILE && atile < AREATILE + NUMAREAS && vis_area[atile - AREATILE])
                        return true;
        }
        if (ty < mapheight - 1)
        {
                atile = MAPSPOT(tx, ty + 1, 0);
                if (atile >= AREATILE && atile < AREATILE + NUMAREAS && vis_area[atile - AREATILE])
                        return true;
        }
        return false;
}

static boolean IsSpriteSpanVisible (int vx, unsigned vh, int extra_half_w)
{
        int sc, x0, x1, x;
        if (vh == 0)
                return false;
        sc = (int)(vh >> 3) + extra_half_w;
        if (sc < 2) sc = 2;
        x0 = vx - sc;
        x1 = vx + sc;
        if (x1 < 0 || x0 >= viewwidth)
                return false;
        if (x0 < 0) x0 = 0;
        if (x1 >= viewwidth) x1 = viewwidth - 1;
        for (x = x0; x <= x1; x++)
        {
                if (wallheight[x] <= (int)vh)
                        return true;
        }
        return false;
}

static byte stat_area_idx[MAXSTATS];

static void DrawLockedRotShape (fixed wx, fixed wy, short wz, int shapenum, byte rot_lock, short col_top_z)
{
        t_compshape *shape;
        int ang, lpix, sx_min, sx_max;
        fixed rx, ry, gx0, gy0, gx1, gy1;
        double nx0, ny0, nx1, ny1, u0, u1, fmind;
        double inv_z0, inv_z1, u_z0, u_z1, wx_z0, wx_z1, wy_z0, wy_z1;
        double sx0, sx1, denom;
        double wx0_64, wy0_64, wx1_64, wy1_64;

        shape = (t_compshape *)(Pages + ((PMSpriteStart + shapenum) << 12));
        ang = ((int)(rot_lock - 1) & 7) * (ANGLES / 8);
        rx = FixedMul(0x8000L, sintable[ang]);
        ry = FixedMul(0x8000L, costable[ang]);

        wx0_64 = (double)(wx + rx) / 1024.0;
        wy0_64 = (double)(wy + ry) / 1024.0;
        wx1_64 = (double)(wx - rx) / 1024.0;
        wy1_64 = (double)(wy - ry) / 1024.0;

        gx0 = (wx + rx) - viewx;
        gy0 = (wy + ry) - viewy;
        gx1 = (wx - rx) - viewx;
        gy1 = (wy - ry) - viewy;

        nx0 = (double)(FixedMul(gx0, viewcos) - FixedMul(gy0, viewsin));
        ny0 = (double)(FixedMul(gx0, viewsin) + FixedMul(gy0, viewcos));
        nx1 = (double)(FixedMul(gx1, viewcos) - FixedMul(gy1, viewsin));
        ny1 = (double)(FixedMul(gx1, viewsin) + FixedMul(gy1, viewcos));
        u0 = 0.0;
        u1 = 64.0;
        fmind = (double)mindist;
        if (fmind < 1024.0) fmind = 1024.0;

        if (nx0 < fmind && nx1 < fmind)
                return;
        if (nx0 < fmind)
        {
                double t = (fmind - nx0) / (nx1 - nx0);
                ny0 = ny0 + t * (ny1 - ny0);
                u0 = u0 + t * (u1 - u0);
                wx0_64 = wx0_64 + t * (wx1_64 - wx0_64);
                wy0_64 = wy0_64 + t * (wy1_64 - wy0_64);
                nx0 = fmind;
        }
        else if (nx1 < fmind)
        {
                double t = (fmind - nx1) / (nx0 - nx1);
                ny1 = ny1 + t * (ny0 - ny1);
                u1 = u1 + t * (u0 - u1);
                wx1_64 = wx1_64 + t * (wx0_64 - wx1_64);
                wy1_64 = wy1_64 + t * (wy0_64 - wy1_64);
                nx1 = fmind;
        }

        sx0 = (double)centerx + ny0 * (double)scale / nx0;
        sx1 = (double)centerx + ny1 * (double)scale / nx1;
        inv_z0 = 1.0 / nx0;
        inv_z1 = 1.0 / nx1;
        u_z0 = u0 * inv_z0;
        u_z1 = u1 * inv_z1;
        wx_z0 = wx0_64 * inv_z0;
        wx_z1 = wx1_64 * inv_z1;
        wy_z0 = wy0_64 * inv_z0;
        wy_z1 = wy1_64 * inv_z1;

        if (sx0 > sx1)
        {
                double tmp;
                tmp = sx0; sx0 = sx1; sx1 = tmp;
                tmp = inv_z0; inv_z0 = inv_z1; inv_z1 = tmp;
                tmp = u_z0; u_z0 = u_z1; u_z1 = tmp;
                tmp = wx_z0; wx_z0 = wx_z1; wx_z1 = tmp;
                tmp = wy_z0; wy_z0 = wy_z1; wy_z1 = tmp;
        }

        denom = sx1 - sx0;
        if (denom < 0.5)
                return;

        sx_min = (int)FastRoundDouble(sx0);
        sx_max = (int)FastFloorDouble(sx1 - 0.5);
        if (sx_min < 0) sx_min = 0;
        if (sx_max >= viewwidth) sx_max = viewwidth - 1;

        for (lpix = sx_min; lpix <= sx_max; lpix++)
        {
                double t = ((double)lpix + 0.5 - sx0) / denom;
                double inv_z, col_nx, d_wh;
                int u_tex;
                unsigned col_wh, col_scale, pixheight;
                int upperedge, pclip_top, pclip_bot;
                word *cline;
#ifdef SHADE_COUNT
                byte shade;
                byte *curshades;
#endif
                if (t < 0.0) t = 0.0; else if (t > 1.0) t = 1.0;
                inv_z = inv_z0 + t * (inv_z1 - inv_z0);
                if (inv_z <= 0.0) continue;
                u_tex = FastFloorDouble((u_z0 + t * (u_z1 - u_z0)) / inv_z);
                if (u_tex < (int)shape->leftpix || u_tex > (int)shape->rightpix)
                        continue;
                col_nx = 1.0 / inv_z;
                d_wh = (double)heightnumerator / (col_nx / 256.0);
                if (d_wh < 8.0) continue;
                if (d_wh > 16000.0) d_wh = 16000.0;
                col_wh = (unsigned)d_wh;
                if (wallheight[lpix] > col_wh)
                        continue;
                col_scale = col_wh >> 3;
                if (!col_scale) continue;
                pixheight = col_scale * 2;
                upperedge = horiz_y - (int)(((long)(wz + 64 - cur_viewz) * (long)col_wh) / 256L);

                pclip_top = 0;
                pclip_bot = viewheight;
                if (col_topdoor_wh[lpix] > (int)col_wh && col_topdoor_y[lpix] > pclip_top)
                        pclip_top = col_topdoor_y[lpix];
                if (col_botdoor_wh[lpix] > (int)col_wh && col_botdoor_y[lpix] < pclip_bot)
                        pclip_bot = col_botdoor_y[lpix];
                if (col_clip_cnt[lpix] > 0)
                {
                        int pc;
                        for (pc = 0; pc < (int)col_clip_cnt[lpix]; pc++)
                        {
                                if (col_clip[lpix][pc].wh > (int)col_wh)
                                {
                                        if (col_clip[lpix][pc].ytop > pclip_top)
                                                pclip_top = col_clip[lpix][pc].ytop;
                                        if (col_clip[lpix][pc].ybot < pclip_bot)
                                                pclip_bot = col_clip[lpix][pc].ybot;
                                }
                        }
                }

#ifdef SHADE_COUNT
                switch (shapenum)
                {
                case 5: case 6: case 16: case 437:
                        shade = 0;
                        break;
                default:
                        shade = (byte)((col_scale << 2) / ((maxscaleshl2 >> 8) + 1 + LSHADE_flag));
                        if (shade > 32) shade = 32;
                        else if (shade < 1) shade = 1;
                        shade = (byte)(32 - shade);
                        if (opt_lights && frame_pl_vis_any)
                        {
                                long cx64 = FastRoundDouble((wx_z0 + t * (wx_z1 - wx_z0)) / inv_z);
                                long cy64 = FastRoundDouble((wy_z0 + t * (wy_z1 - wy_z0)) / inv_z);
                                int boost = EvalPointLightBoost(cx64, cy64, (long)(wz + 32),
                                                                (int)(cx64 >> 6), (int)(cy64 >> 6));
                                if (boost > 0)
                                {
                                        int ns = (int)shade - boost * 9;
                                        shade = (byte)((ns > 0) ? ns : 0);
                                }
                        }
                        break;
                }
                curshades = shadetable[shade];
#endif

                cline = (word *)((byte *)shape + shape->dataofs[u_tex - shape->leftpix]);
                if (col_top_z > wz + TILE_UNIT_HEIGHT)
                {
                        short col_tex[64];
                        int top_y = horiz_y - (int)(((long)(col_top_z - cur_viewz) * (long)col_wh) / 256L);
                        int bot_y = horiz_y - (int)(((long)(wz - cur_viewz) * (long)col_wh) / 256L);
                        DecodeSpriteColumn64(shape, cline, col_tex);
#ifdef SHADE_COUNT
                        EmitTallColumnSlice(lpix, (int)col_wh, col_tex, (int)(col_top_z - wz),
                                            top_y, bot_y, pclip_top, pclip_bot, curshades);
#else
                        EmitTallColumnSlice(lpix, (int)col_wh, col_tex, (int)(col_top_z - wz),
                                            top_y, bot_y, pclip_top, pclip_bot, NULL);
#endif
                }
                else
                {
                        word *line = cline;
                        while (*line)
                        {
                                unsigned starty = (*(line + 2)) >> 1;
                                unsigned endy = (*line) >> 1;
                                short newstart = (short)(*(line + 1));
                                unsigned j = starty;
                                int ycnt = (int)(j * pixheight);
                                int scrstarty, screndy;
                                byte col;
                                screndy = (ycnt >> 6) + upperedge;
                                for (; j < endy; j++)
                                {
                                        scrstarty = screndy;
                                        ycnt += (int)pixheight;
                                        screndy = (ycnt >> 6) + upperedge;
                                        if (scrstarty != screndy && screndy > 0)
                                        {
                                                byte rawcol = ((byte *)shape)[newstart + j];
                                                if (scrstarty < 0) scrstarty = 0;
                                                if (screndy > viewheight) screndy = viewheight, j = endy;
                                                {
                                                        int draw_end = (screndy < pclip_bot) ? screndy : pclip_bot;
                                                        int draw_start = (scrstarty > pclip_top) ? scrstarty : pclip_top;
                                                        if (draw_start < draw_end)
                                                        {
                                                                if (rawcol != SPR_SHADOW_IDX)
                                                                {
#ifdef SHADE_COUNT
                                                                        col = curshades[rawcol];
#else
                                                                        col = rawcol;
#endif
                                                                        EmitClippedSpriteRun(lpix, (int)col_wh, col, draw_start, draw_end);
                                                                }
                                                        }
                                                }
                                        }
                                }
                                line += 3;
                        }
                }
        }
}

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

static void DrawPanelSpriteSlice (const panel_spr_col_t *ps)
{
        t_compshape *shape;
        word *line;
        int lpix, u0, u1, du, steps, step_dir, k;
        int pclip_top, pclip_bot;
        byte row_drawn[MAXSCANLINES];
        byte *front_shades, *side_shades;
#ifdef SHADE_COUNT
        int shade, side_shade;
#endif

        if (!ps || ps->shapenum < 0 || ps->eff_top <= ps->eff_bot)
                return;

        shape = (t_compshape *)(Pages + ((PMSpriteStart + ps->shapenum) << 12));

        lpix = ps->pixx;
        if (lpix < 0 || lpix >= viewwidth || wallheight[lpix] > ps->wh)
                return;

        pclip_top = ps->ytop;
        pclip_bot = ps->ybot + 1;
        if (pclip_top < 0) pclip_top = 0;
        if (pclip_bot > viewheight) pclip_bot = viewheight;
        if (pclip_bot > MAXSCANLINES) pclip_bot = MAXSCANLINES;

        if (col_topdoor_wh[lpix] > ps->wh && col_topdoor_y[lpix] > pclip_top)
                pclip_top = col_topdoor_y[lpix];
        if (col_botdoor_wh[lpix] > ps->wh && col_botdoor_y[lpix] < pclip_bot)
                pclip_bot = col_botdoor_y[lpix];
        if (col_clip_cnt[lpix] > 0)
        {
                int pc;
                for (pc = 0; pc < col_clip_cnt[lpix]; pc++)
                {
                        if (col_clip[lpix][pc].wh > ps->wh)
                        {
                                if (col_clip[lpix][pc].ytop > pclip_top)
                                        pclip_top = col_clip[lpix][pc].ytop;
                                if (col_clip[lpix][pc].ybot < pclip_bot)
                                        pclip_bot = col_clip[lpix][pc].ybot;
                        }
                }
        }
        if (pclip_top >= pclip_bot)
                return;

#ifdef SHADE_COUNT
        switch (ps->shapenum)
        {
                case 5:
                case 6:
                case 16:
                case 437:
                        shade = 0;
                        break;
                default:
                        shade = ((ps->wh >> 3) << 2) / ((maxscaleshl2 >> 8) + 1 + LSHADE_flag);
                        if (shade > 32) shade = 32;
                        else if (shade < 1) shade = 1;
                        shade = 32 - shade;
                        if (IsCellDark(ps->tx, ps->ty))
                        {
                                shade += 6;
                                if (shade > 32) shade = 32;
                        }
                        if (opt_lights && frame_pl_vis_any)
                        {
                                long px64 = ((long)ps->tx << 6) + 32L;
                                long py64 = ((long)ps->ty << 6) + 32L;
                                long pz64 = ((long)ps->eff_bot + (long)ps->eff_top) >> 1;
                                int boost = EvalPointLightBoost(px64, py64, pz64, (int)ps->tx, (int)ps->ty);
                                if (boost > 0)
                                {
                                        shade -= boost * 9;
                                        if (shade < 0) shade = 0;
                                }
                        }
                        break;
        }
        side_shade = shade + 8;
        if (side_shade > 32) side_shade = 32;
        front_shades = shadetable[shade];
        side_shades = shadetable[side_shade];
#else
        front_shades = NULL;
        side_shades = NULL;
#endif

        u0 = (int)ps->tc;
        u1 = (int)ps->tc_out;
        du = u1 - u0;
        steps = (du >= 0) ? du : -du;
        step_dir = (du >= 0) ? 1 : -1;

        memset(row_drawn + pclip_top, 0, pclip_bot - pclip_top);
        if (col_socc_cnt[lpix] > 0)
        {
                int sc_i;
                for (sc_i = 0; sc_i < (int)col_socc_cnt[lpix]; sc_i++)
                {
                        if (col_socc[lpix][sc_i].wh > ps->wh)
                        {
                                int sy0 = ((int)col_socc[lpix][sc_i].ytop > pclip_top) ? (int)col_socc[lpix][sc_i].ytop : pclip_top;
                                int sy1 = ((int)col_socc[lpix][sc_i].ybot < pclip_bot) ? (int)col_socc[lpix][sc_i].ybot : pclip_bot;
                                if (sy0 < sy1)
                                        memset(row_drawn + sy0, 1, sy1 - sy0);
                        }
                }
        }

        for (k = 0; k <= steps; k++)
        {
                int col_u = u0 + k * step_dir;
                int wh_s, y0_top, y1_bot, dy_span;
                byte *curshades;
                if (col_u < shape->leftpix || col_u > shape->rightpix)
                        continue;
                wh_s = (steps > 0) ? (ps->wh + (int)(((long)(ps->wh_out - ps->wh) * (long)k) / (long)steps)) : ps->wh;
                if (wh_s <= 0) continue;
                y0_top = horiz_y - (int)(((long)(ps->eff_top - cur_viewz) * (long)wh_s) / 256L);
                y1_bot = horiz_y - (int)(((long)(ps->eff_bot - cur_viewz) * (long)wh_s) / 256L);
                dy_span = y1_bot - y0_top;
                if (dy_span <= 0) continue;
                curshades = (k == 0 && !ps->is_side) ? front_shades : side_shades;

                line = (word *)((byte *)shape + shape->dataofs[col_u - shape->leftpix]);
                while (*line)
                {
                        int starty = (*(line + 2)) >> 1;
                        int endy = (*line) >> 1;
                        short newstart = (short)(*(line + 1));
                        int j;
                        for (j = starty; j < endy; j++)
                        {
                                int scrstarty = y0_top + (int)(((long)j * (long)dy_span) >> 6);
                                int screndy = y0_top + (int)(((long)(j + 1) * (long)dy_span) >> 6);
                                int y;
                                byte col;
                                if (screndy <= pclip_top || scrstarty >= pclip_bot)
                                        continue;
                                if (scrstarty < pclip_top) scrstarty = pclip_top;
                                if (screndy > pclip_bot) screndy = pclip_bot;
                                col = ((byte *)shape)[newstart + j];
                                if (col == SPR_SHADOW_IDX)
                                        continue;
                                if (curshades) col = curshades[col];
                                {
                                        byte *vmem = vbuf + scrstarty * 320 + lpix;
                                        for (y = scrstarty; y < screndy; y++)
                                        {
                                                if (!row_drawn[y])
                                                {
                                                        row_drawn[y] = 1;
                                                        *vmem = col;
                                                }
                                                vmem += 320;
                                        }
                                }
                        }
                        line += 3;
                }
        }
}

static void DrawHorizSpriteSlice (const panel_spr_col_t *ps)
{
        const floorspr_cache_t *fc;
        int lpix, pclip_top, pclip_bot, ys0, ys1, y;
        int y_t0, y_b0, y_t1, y_b1;
        double cos_v, sin_v, p0, p1, wx0, wy0, wx1, wy1, hn;
        byte *front_shades, *side_shades;
        byte dir;
#ifdef SHADE_COUNT
        int shade, side_shade;
#endif

        if (!ps || ps->shapenum < 0 || ps->eff_top < ps->eff_bot)
                return;

        lpix = ps->pixx;
        if (lpix < 0 || lpix >= viewwidth || wallheight[lpix] > ps->wh)
                return;

        fc = GetFloorSpriteBitmap(ps->shapenum);
        if (!fc)
                return;

        pclip_top = ps->ytop;
        pclip_bot = ps->ybot + 1;
        if (pclip_top < 0) pclip_top = 0;
        if (pclip_bot > viewheight) pclip_bot = viewheight;
        if (pclip_bot > MAXSCANLINES) pclip_bot = MAXSCANLINES;

        if (col_topdoor_wh[lpix] > ps->wh && col_topdoor_y[lpix] > pclip_top)
                pclip_top = col_topdoor_y[lpix];
        if (col_botdoor_wh[lpix] > ps->wh && col_botdoor_y[lpix] < pclip_bot)
                pclip_bot = col_botdoor_y[lpix];
        if (col_clip_cnt[lpix] > 0)
        {
                int pc;
                for (pc = 0; pc < col_clip_cnt[lpix]; pc++)
                {
                        if (col_clip[lpix][pc].wh > ps->wh)
                        {
                                if (col_clip[lpix][pc].ytop > pclip_top)
                                        pclip_top = col_clip[lpix][pc].ytop;
                                if (col_clip[lpix][pc].ybot < pclip_bot)
                                        pclip_bot = col_clip[lpix][pc].ybot;
                        }
                }
        }
        if (pclip_top >= pclip_bot)
                return;

        cos_v = (double)viewcos / 65536.0;
        sin_v = (double)viewsin / 65536.0;
        wx0 = (double)ps->ox; wy0 = (double)ps->oy;
        wx1 = (double)ps->ex; wy1 = (double)ps->ey;
        p0 = (wx0 - (double)viewx) * cos_v - (wy0 - (double)viewy) * sin_v;
        p1 = (wx1 - (double)viewx) * cos_v - (wy1 - (double)viewy) * sin_v;
        if (p0 < 1024.0 && p1 < 1024.0)
                return;
        if (p0 < 1024.0)
        {
                double f = (1024.0 - p0) / (p1 - p0);
                wx0 += f * (wx1 - wx0);
                wy0 += f * (wy1 - wy0);
                p0 = 1024.0;
        }

        hn = (double)heightnumerator;
        y_t0 = horiz_y - (int)(((double)(ps->eff_top - cur_viewz) * hn) / p0);
        y_b0 = horiz_y - (int)(((double)(ps->eff_bot - cur_viewz) * hn) / p0);
        y_t1 = horiz_y - (int)(((double)(ps->eff_top - cur_viewz) * hn) / p1);
        y_b1 = horiz_y - (int)(((double)(ps->eff_bot - cur_viewz) * hn) / p1);

        ys0 = (y_t0 < y_b0) ? y_t0 : y_b0;
        if (y_t1 < ys0) ys0 = y_t1;
        if (y_b1 < ys0) ys0 = y_b1;
        ys0 -= 1;

        ys1 = (y_t0 > y_b0) ? y_t0 : y_b0;
        if (y_t1 > ys1) ys1 = y_t1;
        if (y_b1 > ys1) ys1 = y_b1;
        ys1 += 1;

        if (ys0 < pclip_top) ys0 = pclip_top;
        if (ys1 >= pclip_bot) ys1 = pclip_bot - 1;
        if (ys0 > ys1)
                return;

#ifdef SHADE_COUNT
        switch (ps->shapenum)
        {
                case 5:
                case 6:
                case 16:
                case 437:
                        shade = 0;
                        break;
                default:
                        shade = ((ps->wh >> 3) << 2) / ((maxscaleshl2 >> 8) + 1 + LSHADE_flag);
                        if (shade > 32) shade = 32;
                        else if (shade < 1) shade = 1;
                        shade = 32 - shade;
                        if (IsCellDark(ps->tx, ps->ty))
                        {
                                shade += 6;
                                if (shade > 32) shade = 32;
                        }
                        if (opt_lights && frame_pl_vis_any)
                        {
                                long px64 = ((long)ps->tx << 6) + 32L;
                                long py64 = ((long)ps->ty << 6) + 32L;
                                long pz64 = ((long)ps->eff_bot + (long)ps->eff_top) >> 1;
                                int boost = EvalPointLightBoost(px64, py64, pz64, (int)ps->tx, (int)ps->ty);
                                if (boost > 0)
                                {
                                        shade -= boost * 9;
                                        if (shade < 0) shade = 0;
                                }
                        }
                        break;
        }
        side_shade = shade + 8;
        if (side_shade > 32) side_shade = 32;
        front_shades = shadetable[shade];
        side_shades = shadetable[side_shade];
#else
        front_shades = NULL;
        side_shades = NULL;
#endif

        dir = ps->tc;
        {
                double dx = wx1 - wx0, dy = wy1 - wy0;
                byte *vmem = vbuf + ys0 * 320 + lpix;
                for (y = ys0; y <= ys1; y++, vmem += 320)
                {
                        double dy_scr, z_in, z_out, dz, az;
                        if (col_socc_cnt[lpix] > 0 && IsPixOccludedByColSocc(lpix, ps->wh, y))
                                continue;
                        dy_scr = (double)(y - horiz_y);
                        z_in  = (double)cur_viewz - (dy_scr * p0) / hn;
                        z_out = (double)cur_viewz - (dy_scr * p1) / hn;
                        dz = z_out - z_in;
                        az = (dz < 0.0) ? -dz : dz;
                        if (ps->eff_top == ps->eff_bot)
                        {
                                double s, wx, wy;
                                int lx, ly, u, v, idx;
                                if (az < 1e-6) continue;
                                s = ((double)ps->eff_top - z_in) / dz;
                                if (s < 0.0 || s > 1.0) continue;
                                wx = wx0 + s * dx;
                                wy = wy0 + s * dy;
                                lx = ((int)(wx / 1024.0)) & 63;
                                ly = ((int)(wy / 1024.0)) & 63;
                                switch (dir)
                                {
                                        case 1:  u = ly;      v = 63 - lx; break;
                                        case 2:  u = 63 - lx; v = 63 - ly; break;
                                        case 3:  u = 63 - ly; v = lx;      break;
                                        default: u = lx;      v = ly;      break;
                                }
                                idx = (v << 6) + u;
                                if (fc->mask[idx >> 3] & (1 << (idx & 7)))
                                {
                                        byte col = fc->pix[idx];
                                        if (col == SPR_SHADOW_IDX)
                                                continue;
                                        if (front_shades) col = front_shades[col];
                                        if (opt_shadows && ps->shapenum != 5 && ps->shapenum != 6 &&
                                            ps->shapenum != 16 && ps->shapenum != 437 &&
                                            floor_shadow_tile[ps->tx][ps->ty])
                                        {
                                                int sh = EvalFloorShadowAt((long)(wx / 1024.0), (long)(wy / 1024.0), ps->eff_top, ps->tx, ps->ty);
                                                if (sh >= 0) col = shadow_lut[sh][col];
                                        }
                                        *vmem = col;
                                }
                        }
                        else
                        {
                                double s0 = 0.0, s1 = 1.0;
                                double swx0, swy0, swx1, swy1, dux, duy;
                                int steps, k;
                                if (dz > 1e-6)
                                {
                                        double sa = ((double)ps->eff_bot - z_in) / dz;
                                        double sb = ((double)ps->eff_top - z_in) / dz;
                                        if (sa > s0) s0 = sa;
                                        if (sb < s1) s1 = sb;
                                }
                                else if (dz < -1e-6)
                                {
                                        double sa = ((double)ps->eff_top - z_in) / dz;
                                        double sb = ((double)ps->eff_bot - z_in) / dz;
                                        if (sa > s0) s0 = sa;
                                        if (sb < s1) s1 = sb;
                                }
                                else
                                {
                                        if (cur_viewz < ps->eff_bot || cur_viewz > ps->eff_top)
                                                continue;
                                }
                                if (s1 < s0) continue;
                                swx0 = wx0 + s0 * dx; swy0 = wy0 + s0 * dy;
                                swx1 = wx0 + s1 * dx; swy1 = wy0 + s1 * dy;
                                dux = (swx1 - swx0) / 1024.0;
                                duy = (swy1 - swy0) / 1024.0;
                                if (dux < 0.0) dux = -dux;
                                if (duy < 0.0) duy = -duy;
                                steps = (int)(((dux > duy) ? dux : duy) * 1.5) + 1;
                                if (steps < 1) steps = 1;
                                if (steps > 96) steps = 96;
                                for (k = 0; k <= steps; k++)
                                {
                                        double f = (steps > 0) ? ((double)k / (double)steps) : 0.0;
                                        double wx = swx0 + f * (swx1 - swx0);
                                        double wy = swy0 + f * (swy1 - swy0);
                                        int lx = ((int)(wx / 1024.0)) & 63;
                                        int ly = ((int)(wy / 1024.0)) & 63;
                                        int u, v, idx;
                                        switch (dir)
                                        {
                                                case 1:  u = ly;      v = 63 - lx; break;
                                                case 2:  u = 63 - lx; v = 63 - ly; break;
                                                case 3:  u = 63 - ly; v = lx;      break;
                                                default: u = lx;      v = ly;      break;
                                        }
                                        idx = (v << 6) + u;
                                        if (fc->mask[idx >> 3] & (1 << (idx & 7)))
                                        {
                                                byte col = fc->pix[idx];
                                                byte *sh_lut;
                                                if (col == SPR_SHADOW_IDX)
                                                        continue;
                                                sh_lut = (k == 0 && s0 > 1e-4) ? front_shades : side_shades;
                                                if (sh_lut) col = sh_lut[col];
                                                if (opt_shadows && ps->shapenum != 5 && ps->shapenum != 6 &&
                                                    ps->shapenum != 16 && ps->shapenum != 437 &&
                                                    (wall_shadow_tile[ps->tx][ps->ty] || floor_shadow_tile[ps->tx][ps->ty]))
                                                {
                                                        long hx64 = (long)(wx / 1024.0), hy64 = (long)(wy / 1024.0);
                                                        int sh = floor_shadow_tile[ps->tx][ps->ty]
                                                                 ? EvalFloorShadowAt(hx64, hy64, ps->eff_top, ps->tx, ps->ty) : -1;
                                                        if (sh < 0 && wall_shadow_tile[ps->tx][ps->ty])
                                                                sh = EvalWallShadowAtPoint(hx64, hy64, ((long)ps->eff_bot + (long)ps->eff_top) >> 1,
                                                                                           ps->tx, ps->ty, hx64, hy64);
                                                        if (sh >= 0) col = shadow_lut[sh][col];
                                                }
                                                *vmem = col;
                                                break;
                                        }
                                }
                        }
                }
        }
}

static void DrawPanelSpritesUpToWH (int max_wh)
{
        int i;
        for (i = 0; i < panel_spr_cnt; i++)
        {
                if (!panel_spr_cols[i].drawn && panel_spr_cols[i].wh <= max_wh)
                {
                        panel_spr_cols[i].drawn = 1;
                        if (panel_spr_cols[i].is_horiz)
                                DrawHorizSpriteSlice(&panel_spr_cols[i]);
                        else
                                DrawPanelSpriteSlice(&panel_spr_cols[i]);
                }
        }
}

static short stat_ldx[MAXSTATS];
static short stat_ldy[MAXSTATS];
static byte  stat_lsrc[MAXSTATS]; /* 0=none, 1=point light, 2=sky moon */
static int   stat_lvec_ep = -1, stat_lvec_map = -1, stat_lvec_plcnt = -1, stat_lvec_cnt = 0;
static byte  stat_lvec_hc = 255;

static void ComputeOneStatLightVec (int idx)
{
        const statobj_t *so = &statobjlist[idx];
        int tx = (int)so->tilex, ty = (int)so->tiley;
        boolean is_lamp, is_sky;
        long sx64, sy64, sz64;
        long sum_dx = 0L, sum_dy = 0L;
        byte src = 0;

        stat_ldx[idx] = 0;
        stat_ldy[idx] = 0;
        stat_lsrc[idx] = 0;
        stat_area_idx[idx] = 254;
        if ((unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight)
        {
                word atile = MAPSPOT(tx, ty, 0);
                if (atile >= AREATILE && atile < AREATILE + NUMAREAS)
                        stat_area_idx[idx] = (byte)(atile - AREATILE);
        }

        if (so->shapenum == -1 || so->rot_lock != 0)
                return;
        is_lamp = (boolean)(so->shapenum == SPR_STAT_4 || so->shapenum == SPR_STAT_14 ||
                            (GetCustomSpriteFlags(so->shapenum) & SPR_ANIM_LIGHT));
        if (is_lamp)
                return;
        if ((unsigned)tx >= (unsigned)mapwidth || (unsigned)ty >= (unsigned)mapheight)
                return;

        sx64 = so->wx >> 10;
        sy64 = so->wy >> 10;
        sz64 = (long)GetSpriteSupportZ(so->wx, so->wy, so->z_mode, false) + 32L;
        is_sky = (boolean)(opt_high_ceil && ((tileheight[tx][ty].flags & TH_SKY) != 0));

        if (point_light_cnt > 0)
        {
                byte tcnt = tile_light_cnt[tx][ty];
                if (tcnt > 0)
                {
                        int k, n = (tcnt == 255) ? point_light_cnt : (int)tcnt;
                        for (k = 0; k < n; k++)
                        {
                                int i = (tcnt == 255) ? k : (int)tile_light_ids[tx][ty][k];
                                const pointlight_t *pl = &point_lights[i];
                                int dx_t = tx - (int)pl->tx;
                                int dy_t = ty - (int)pl->ty;
                                long dlx, dly, dz, d2, w;
                                if (dx_t < -2 || dx_t > 2 || dy_t < -2 || dy_t > 2)
                                        continue;
                                if (!pl->reach[dy_t + 2][dx_t + 2])
                                        continue;
                                dlx = pl->x64 - sx64;
                                dly = pl->y64 - sy64;
                                dz = (long)pl->wz - sz64;
                                if (dlx < -128L || dlx > 128L || dly < -128L || dly > 128L || dz < -192L || dz > 192L)
                                        continue;
                                d2 = dlx * dlx + dly * dly + ((dz >> 1) * (dz >> 1));
                                if (d2 > 16384L)
                                        continue;
                                if (pl->reach[dy_t + 2][dx_t + 2] == 2 &&
                                    !IsPointLightVisible2D((int)pl->tx, (int)pl->ty, pl->x64, pl->y64, sx64, sy64))
                                        continue;
                                if (pl_has_bridge[i] && IsPointLightBridgeBlocked(i, sx64, sy64, sz64))
                                        continue;
                                w = (16640L - d2) >> 7;
                                if (w < 1L) w = 1L;
                                sum_dx += dlx * w;
                                sum_dy += dly * w;
                                src = 1;
                        }
                }
                if (src == 0 && !is_sky)
                {
                        int i;
                        long best_d2 = 160000L;
                        for (i = 0; i < point_light_cnt; i++)
                        {
                                const pointlight_t *pl = &point_lights[i];
                                long dlx = pl->x64 - sx64;
                                long dly, dz, d2;
                                if (dlx < -384L || dlx > 384L) continue;
                                dly = pl->y64 - sy64;
                                if (dly < -384L || dly > 384L) continue;
                                dz = (long)pl->wz - sz64;
                                if (dz < -192L || dz > 192L) continue;
                                d2 = dlx * dlx + dly * dly + ((dz >> 1) * (dz >> 1));
                                if (d2 < best_d2 && IsPointLightVisible2D((int)pl->tx, (int)pl->ty, pl->x64, pl->y64, sx64, sy64))
                                {
                                        best_d2 = d2;
                                        sum_dx = dlx;
                                        sum_dy = dly;
                                        src = 1;
                                }
                        }
                }
        }

        if (src == 0 && is_sky)
        {
                /* Outdoor courtyard: fixed full moon direction (u=352 -> 247.5 deg, SSW) */
                stat_ldx[idx] = -24;
                stat_ldy[idx] = 59;
                stat_lsrc[idx] = 2;
                return;
        }

        if (src != 0)
        {
                double len = sqrt((double)sum_dx * (double)sum_dx + (double)sum_dy * (double)sum_dy);
                if (len > 1.0)
                {
                        stat_ldx[idx] = (short)((double)sum_dx * 64.0 / len);
                        stat_ldy[idx] = (short)((double)sum_dy * 64.0 / len);
                        stat_lsrc[idx] = src;
                }
        }
}

static void EnsureStatLightVecs (void)
{
        int cur_cnt = (int)(laststatobj - &statobjlist[0]);
        int i;
        if (cur_cnt > MAXSTATS) cur_cnt = MAXSTATS;
        if (stat_lvec_ep != (int)gamestate.episode ||
            stat_lvec_map != (int)gamestate.mapon ||
            stat_lvec_plcnt != point_light_cnt ||
            stat_lvec_hc != (byte)opt_high_ceil ||
            cur_cnt < stat_lvec_cnt)
        {
                for (i = 0; i < cur_cnt; i++)
                        ComputeOneStatLightVec(i);
                stat_lvec_ep = (int)gamestate.episode;
                stat_lvec_map = (int)gamestate.mapon;
                stat_lvec_plcnt = point_light_cnt;
                stat_lvec_hc = (byte)opt_high_ceil;
                stat_lvec_cnt = cur_cnt;
        }
        else if (cur_cnt > stat_lvec_cnt)
        {
                for (i = stat_lvec_cnt; i < cur_cnt; i++)
                        ComputeOneStatLightVec(i);
                stat_lvec_cnt = cur_cnt;
        }
}

static byte ShouldFlipStaticObj (int sidx, fixed wx, fixed wy)
{
        byte src = stat_lsrc[sidx];
        long vx, vy, cross;
        if (src == 0)
                return 0;
        if (src == 1 && !opt_lights)
                return 0;
        vx = (wx - viewx) >> 10;
        vy = (wy - viewy) >> 10;
        cross = vx * (long)stat_ldy[sidx] - vy * (long)stat_ldx[sidx];
        return (cross > 0L) ? 1 : 0;
}

void DrawScaleds (void)
{
        int             i,least,numvisable,height;

        statobj_t       *statptr;
        objtype         *obj;
        PROF_SCOPE(PROF_DRAW_SCALEDS);

        EnsureStatLightVecs ();
        visptr = &vislist[0];

//
// place static objects (Doom-style reverse projection: areabyplayer -> frustum -> wallheight)
//
        for (statptr = &statobjlist[0] ; statptr !=laststatobj ; statptr++)
        {
                int sidx = (int)(statptr - &statobjlist[0]);
                byte sarea = stat_area_idx[sidx];
                boolean is_lamp;
                short sz;
                short eff_shape;
                int extra_hw;
                if (statptr->shapenum == -1)
                        continue;                                               // object has been deleted

                if (sarea < NUMAREAS)
                {
                        if (!vis_area[sarea])
                                continue;
                }
                else if (!IsTileAreaConnected(statptr->tilex, statptr->tiley))
                        continue;

                if (TransformWorldPoint (statptr->wx, statptr->wy
                        ,&visptr->viewx,&visptr->viewheight) && (statptr->flags & FL_BONUS))
                {
                        is_lamp = (statptr->shapenum == SPR_STAT_4 || statptr->shapenum == SPR_STAT_14);
                        sz = GetSpriteSupportZ(statptr->wx, statptr->wy, statptr->z_mode, is_lamp);
                        {
                                int dz = (int)sz - (int)player->z;
                                if (dz >= -40 && dz <= 40)
                                {
                                        GetBonus (statptr);
                                        continue;
                                }
                        }
                }

                if (!visptr->viewheight)
                        continue;                                               // behind camera or too close

                extra_hw = (statptr->rot_lock > 0) ? ((int)(visptr->viewheight >> 3) + 8) : 2;
                if (!IsSpriteSpanVisible(visptr->viewx, (unsigned)visptr->viewheight, extra_hw))
                        continue;                                               // outside FOV or behind closer walls

                eff_shape = ResolveAnimatedShape(statptr->shapenum, ((int)statptr->tilex * 7 + (int)statptr->tiley * 13));
                visptr->shapenum = eff_shape;

                is_lamp = (statptr->shapenum == SPR_STAT_4 || statptr->shapenum == SPR_STAT_14);
                sz = GetSpriteSupportZ(statptr->wx, statptr->wy, statptr->z_mode, is_lamp);

                visptr->ent_z = sz;
                visptr->wx = statptr->wx;
                visptr->wy = statptr->wy;
                visptr->rot_lock = statptr->rot_lock;
                visptr->split_y = 0;
                visptr->split_fz = 0;
                if (statptr->z_mode != 1 &&
                    (is_lamp || statptr->z_mode == 3 ||
                     (GetCustomSpriteFlags(statptr->shapenum) & SPR_ANIM_LIGHT)))
                {
                        boolean lights_on = (opt_lights && point_light_cnt > 0);
                        if (opt_high_ceil || lights_on)
                        {
                                int spy = FindLampSpriteSplitRow(eff_shape);
                                if (spy > 0)
                                {
                                        short fz_bot = opt_high_ceil
                                                       ? GetSpriteSupportZ(statptr->wx, statptr->wy, 1, false)
                                                       : sz;
                                        if (opt_high_ceil && sz > fz_bot)
                                        {
                                                visptr->split_y = (byte)spy;
                                                visptr->split_fz = fz_bot;
                                        }
                                        else if (lights_on)
                                        {
                                                visptr->split_y = (byte)spy;
                                                visptr->split_fz = -32000;
                                        }
                                }
                        }
                }

                visptr->col_top_z = -32000;
                if (opt_high_ceil &&
                    (statptr->shapenum == SPR_STAT_7
#ifdef SPEAR
                     || statptr->shapenum == SPR_STAT_48
#endif
                    ) &&
                    statptr->tilex < (byte)mapwidth && statptr->tiley < (byte)mapheight &&
                    statptr->z_mode == 0)
                {
                        const tileheight_t *cth = &tileheight[statptr->tilex][statptr->tiley];
                        short ctop = (cth->flags & TH_SKY) ? (short)(sz + TILE_UNIT_HEIGHT * 2) : cth->ceilz;
                        if (ctop - sz > TILE_UNIT_HEIGHT)
                                visptr->col_top_z = ctop;
                }

                visptr->flip_x = ShouldFlipStaticObj((int)(statptr - &statobjlist[0]),
                                                     statptr->wx, statptr->wy);

                if (visptr < &vislist[MAXVISABLE-1])    // don't let it overflow
                        visptr++;
        }

//
// place active objects (Doom-style reverse projection: areabyplayer -> frustum -> wallheight)
//
        for (obj = player->next;obj;obj=obj->next)
        {
                boolean area_ok;
                if ((visptr->shapenum = obj->state->shapenum)==0)
                        continue;                                               // no shape

                area_ok = (obj->areanumber < NUMAREAS)
                        ? (vis_area[obj->areanumber] != 0)
                        : IsTileAreaConnected(obj->tilex, obj->tiley);
                if (!area_ok)
                {
                        obj->flags &= ~FL_VISABLE;
                        continue;
                }

                TransformActor (obj);
                if (!obj->viewheight)
                {
                        /* Keep FL_VISABLE untouched only if enemy is right in melee range ahead */
                        if (!(obj->transx > 0 && obj->transx < mindist))
                                obj->flags &= ~FL_VISABLE;
                        continue;
                }

                if (IsSpriteSpanVisible(obj->viewx, (unsigned)obj->viewheight, 2))
                {
                        obj->active = ac_yes;
                        visptr->viewx = obj->viewx;
                        visptr->viewheight = obj->viewheight;
                        visptr->ent_z = obj->z;
                        visptr->wx = obj->x;
                        visptr->wy = obj->y;
                        visptr->split_y = 0;
                        visptr->split_fz = 0;
                        visptr->col_top_z = -32000;
                        visptr->rot_lock = 0;
                        visptr->flip_x = 0;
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
                        visptr->wx = player->x;
                        visptr->wy = player->y;
                        visptr->split_y = 0;
                        visptr->split_fz = 0;
                        visptr->col_top_z = -32000;
                        visptr->rot_lock = 0;
                        visptr->flip_x = 0;
                        visptr->shapenum = sh;
                        visptr++;
                }
        }

//
// draw from back to front
//
        numvisable = visptr-&vislist[0];

        if (numvisable)
        {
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
                        if (panel_spr_cnt > 0)
                                DrawPanelSpritesUpToWH(least);
                        //
                        // draw farthest
                        //
                        cur_sprite_z = farthest->ent_z;
                        sprite_flip_x = farthest->flip_x;
                        cur_sprite_wx = farthest->wx;
                        cur_sprite_wy = farthest->wy;
                        cur_sprite_has_wpos = true;
                        if (farthest->rot_lock > 0)
                        {
                                DrawLockedRotShape(farthest->wx, farthest->wy, farthest->ent_z,
                                                   farthest->shapenum, farthest->rot_lock, farthest->col_top_z);
                        }
                        else if (farthest->split_y > 0)
                        {
                                spr_clip_ymin = 0;
                                spr_clip_ymax = (int)farthest->split_y;
                                cur_sprite_z = farthest->ent_z;
                                ScaleShape(farthest->viewx, farthest->shapenum, farthest->viewheight);

                                if (!(opt_lights && point_light_cnt > 0) && farthest->split_fz != -32000)
                                {
                                        spr_clip_ymin = (int)farthest->split_y;
                                        spr_clip_ymax = 64;
                                        cur_sprite_z = farthest->split_fz;
                                        ScaleShape(farthest->viewx, farthest->shapenum, farthest->viewheight);
                                }

                                spr_clip_ymin = 0;
                                spr_clip_ymax = 64;
                        }
                        else if (farthest->col_top_z > farthest->ent_z + TILE_UNIT_HEIGHT)
                        {
                                ScaleTallColumnShape(farthest->viewx, farthest->shapenum,
                                                     farthest->viewheight, farthest->ent_z, farthest->col_top_z);
                        }
                        else
                        {
                                ScaleShape(farthest->viewx,farthest->shapenum,farthest->viewheight);
                        }
                        cur_sprite_has_wpos = false;
                        sprite_flip_x = 0;
                        cur_sprite_z = 0;

                        farthest->viewheight = 32000;
                }
        }
        if (panel_spr_cnt > 0)
                DrawPanelSpritesUpToWH(0x7fffffffL);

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
        real_frame_tics = (unsigned long)tics;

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
        VW_ScreenToScreen (vdisp,vbuf,viewwidth,viewheight);
}


//==========================================================================

//#define DEBUGRAYTRACER

#ifdef DEBUGRAYTRACER
#define LOGF if(dolog) fprintf
#define MARKPIX(y,col) vbuf[pixx+(y)*320]=(col);
#else
#define LOGF 0 &&
#define MARKPIX(y,col)
#endif

static boolean TestStartTileSlidingDoor(int dnum, long xstep, long ystep, long *io_rx, long *io_ry)
{
   byte dsp = tileheight[focaltx][focalty].special;
   byte edge = dooredge[dnum];
   boolean vert = doorobjlist[dnum].vertical;
   boolean pos = vert ? (xtilestep == 1) : (ytilestep == 1);
   long f_frac, b_frac, p_f, p_b, v_c, df, db, int_f, int_b;
   long sv_xi, sv_yi;
   int sv_xt, sv_yt, o_tile;
   word sv_th;
   boolean spr_door = (ResolveDoorPanelSprite(focaltx, focalty) >= 0);

   if(edge == 1)      { f_frac = pos ? 0x1000L : 0x2000L; b_frac = pos ? 0x2000L : 0x1000L; }
   else if(edge == 2) { f_frac = pos ? 0xE000L : 0xF000L; b_frac = pos ? 0xF000L : 0xE000L; }
   else               { f_frac = pos ? 0x7800L : 0x8800L; b_frac = pos ? 0x8800L : 0x7800L; }

   p_f = ((long)(vert ? focaltx : focalty) << TILESHIFT) + f_frac;
   p_b = ((long)(vert ? focaltx : focalty) << TILESHIFT) + b_frac;
   v_c = vert ? viewx : viewy;
   if(pos ? (v_c >= p_f) : (v_c <= p_f))
      return false;

   df = pos ? (p_f - v_c) : (v_c - p_f);
   db = pos ? (p_b - v_c) : (v_c - p_b);
   int_f = (vert ? viewy : viewx) + FixedMul(vert ? ystep : xstep, df);
   int_b = (vert ? viewy : viewx) + FixedMul(vert ? ystep : xstep, db);
   o_tile = vert ? focalty : focaltx;
   if((int)(int_f >> TILESHIFT) != o_tile)
      return false;

   sv_xi = xintercept; sv_yi = yintercept;
   sv_xt = xtile; sv_yt = ytile;
   sv_th = tilehit;
   tilehit = tilemap[focaltx][focalty];
   if(vert) { xtile = focaltx; xintercept = p_f; yintercept = int_f; }
   else     { ytile = focalty; xintercept = int_f; yintercept = p_f; }

   if(dsp == CELL_DOOR_TOP)
   {
      DrawArchVault(focaltx, focalty, *io_rx, *io_ry, xintercept, yintercept);
      *io_rx = xintercept; *io_ry = yintercept;
      if(vert) HitVertDoor(); else HitHorizDoor();
      if(!spr_door && doorposition[dnum] > 0 && col_ytop <= col_ybot)
      {
         int lift = (int)(((long)(doorposition[dnum] + 1L) * (long)TILE_UNIT_HEIGHT) >> 16);
         int door_bot = cur_floorz + lift;
         if(cur_viewz < door_bot)
         {
            long sx_sv = xintercept, sy_sv = yintercept;
            int wh_b, y_bot_b;
            xintercept = vert ? p_b : int_b;
            yintercept = vert ? int_b : p_b;
            wh_b = CalcHeight();
            xintercept = sx_sv; yintercept = sy_sv;
            if(wh_b <= 0) wh_b = 800;
            y_bot_b = horiz_y - (int)(((long)(door_bot - cur_viewz) * (long)wh_b) / 256L);
            if(y_bot_b - 1 >= col_ytop)
            {
               int y1_u = (y_bot_b - 1 < col_ybot) ? (y_bot_b - 1) : col_ybot;
               int tex_u = (int)((int_f >> 10) & 63);
               int atx = vert ? (focaltx - xtilestep) : focaltx;
               int aty = vert ? focalty : (focalty - ytilestep);
               DrawSolidDoorUnderside(pixx, col_ytop, y1_u, GetDoorPage(dsp, dnum, vert),
                                      tex_u, IsCellDark(atx, aty), sx_sv, sy_sv, door_bot, atx, aty);
               col_ytop = (y_bot_b <= col_ybot + 1) ? y_bot_b : (col_ybot + 1);
               PushColPortalClip(pixx, wh_b, col_ytop, col_ybot + 1);
            }
         }
         if(col_ytop <= col_ybot)
         {
            xintercept = sv_xi; yintercept = sv_yi; xtile = sv_xt; ytile = sv_yt; tilehit = sv_th;
            return false;
         }
      }
      if(spr_door)
      {
         xintercept = sv_xi; yintercept = sv_yi; xtile = sv_xt; ytile = sv_yt; tilehit = sv_th;
         return false;
      }
      return true;
   }

   if(dsp == CELL_DOOR_SPLIT)
   {
      word half_open = doorposition[dnum] >> 1;
      word u_hit = (word)int_f;
      if(half_open > 0 && u_hit >= (word)(0x8000u - half_open) && u_hit < (word)(0x8000u + half_open))
      {
         long tile_o0 = (long)o_tile << TILESHIFT;
         long o_edgeL = tile_o0 + (long)(0x8000u - half_open);
         long o_edgeR = tile_o0 + (long)(0x8000u + half_open);
         if(int_b <= o_edgeL && int_f > o_edgeL)
         {
            double t_e = (double)(o_edgeL - int_f) / (double)(int_b - int_f);
            long ep = p_f + (long)(t_e * (double)(p_b - p_f));
            long ex = vert ? ep : o_edgeL, ey = vert ? o_edgeL : ep;
            DrawArchVault(focaltx, focalty, *io_rx, *io_ry, ex, ey);
            *io_rx = ex; *io_ry = ey;
            DrawDoorThicknessEdge(vert, dnum, focaltx, focalty, dsp, ex, ey, 63);
            if(spr_door) { xintercept = sv_xi; yintercept = sv_yi; xtile = sv_xt; ytile = sv_yt; tilehit = sv_th; return false; }
            return true;
         }
         if(int_b >= o_edgeR && int_f < o_edgeR)
         {
            double t_e = (double)(o_edgeR - int_f) / (double)(int_b - int_f);
            long ep = p_f + (long)(t_e * (double)(p_b - p_f));
            long ex = vert ? ep : o_edgeR, ey = vert ? o_edgeR : ep;
            DrawArchVault(focaltx, focalty, *io_rx, *io_ry, ex, ey);
            *io_rx = ex; *io_ry = ey;
            DrawDoorThicknessEdge(vert, dnum, focaltx, focalty, dsp, ex, ey, 0);
            if(spr_door) { xintercept = sv_xi; yintercept = sv_yi; xtile = sv_xt; ytile = sv_yt; tilehit = sv_th; return false; }
            return true;
         }
         xintercept = sv_xi; yintercept = sv_yi; xtile = sv_xt; ytile = sv_yt; tilehit = sv_th;
         return false;
      }
      DrawArchVault(focaltx, focalty, *io_rx, *io_ry, xintercept, yintercept);
      *io_rx = xintercept; *io_ry = yintercept;
      {
         word ub = (word)int_b;
         door_has_back = ((int)(int_b >> TILESHIFT) == o_tile &&
                          !(half_open > 0 && ub >= (word)(0x8000u - half_open) && ub < (word)(0x8000u + half_open))) ? 1 : 0;
         door_back_x = vert ? p_b : int_b;
         door_back_y = vert ? int_b : p_b;
         if(vert) HitVertDoor(); else HitHorizDoor();
         door_has_back = 0;
      }
      if(spr_door)
      {
         xintercept = sv_xi; yintercept = sv_yi; xtile = sv_xt; ytile = sv_yt; tilehit = sv_th;
         return false;
      }
      return true;
   }

   {
      word pos_d = doorposition[dnum];
      if((word)int_f < pos_d)
      {
         long o_edge = ((long)o_tile << TILESHIFT) + (long)pos_d;
         if(pos_d > 0 && int_b >= o_edge && int_f < o_edge)
         {
            double t_e = (double)(o_edge - int_f) / (double)(int_b - int_f);
            long ep = p_f + (long)(t_e * (double)(p_b - p_f));
            long ex = vert ? ep : o_edge, ey = vert ? o_edge : ep;
            DrawArchVault(focaltx, focalty, *io_rx, *io_ry, ex, ey);
            *io_rx = ex; *io_ry = ey;
            DrawDoorThicknessEdge(vert, dnum, focaltx, focalty, dsp, ex, ey, 0);
            if(spr_door) { xintercept = sv_xi; yintercept = sv_yi; xtile = sv_xt; ytile = sv_yt; tilehit = sv_th; return false; }
            return true;
         }
         xintercept = sv_xi; yintercept = sv_yi; xtile = sv_xt; ytile = sv_yt; tilehit = sv_th;
         return false;
      }
      DrawArchVault(focaltx, focalty, *io_rx, *io_ry, xintercept, yintercept);
      *io_rx = xintercept; *io_ry = yintercept;
      door_has_back = ((int)(int_b >> TILESHIFT) == o_tile && (word)int_b >= pos_d) ? 1 : 0;
      door_back_x = vert ? p_b : int_b;
      door_back_y = vert ? int_b : p_b;
      if(vert) HitVertDoor(); else HitHorizDoor();
      door_has_back = 0;
      if(spr_door)
      {
         xintercept = sv_xi; yintercept = sv_yi; xtile = sv_xt; ytile = sv_yt; tilehit = sv_th;
         return false;
      }
      return true;
   }
}

static void TraceAndRenderColumn(int col_x, sr_probe_t *out_probe)
{
    long xstep, ystep;
    longword xpartial, ypartial;
    short angl;
    long ray_x = viewx, ray_y = viewy;
    int ray_tx = focaltx, ray_ty = focalty;
    boolean niche_open_v, niche_lat_v, niche_open_h, niche_lat_h;

#ifdef DEBUGRAYTRACER
    static int logpressed=0;
    int dolog=0;
    FILE *log=NULL;
#endif

    pixx = col_x;
    sr_cur_probe = out_probe;
    last_col_half_ok = false;
    if (out_probe)
    {
        out_probe->mergeable = false;
        out_probe->half_ok = false;
    }
    sr_ray_dirty = false;
    col_prev_p2_vault = false;
    col_ceil_enter_wh = 32000;

    angl = (short)(midangle + pixelangle[pixx]);
    while (angl < 0) angl += FINEANGLES;
    while (angl >= FINEANGLES) angl -= FINEANGLES;

    col_ray_angl = angl;
    col_ray_k_ready = false;

        col_uncov_top = 0;
        col_uncov_bot = viewheight - 1;
        col_br_cnt = 0;
        cv_active = false;
        cv_run_tiles = 0;
        cv_drawing_batch = false;
        col_ceil_cnt[pixx] = 0;
        col_floor_sp_cnt[pixx] = 0;
        col_clip_cnt[pixx] = 0;
        col_socc_cnt[pixx] = 0;
        wallheight[pixx] = 0;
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
        arch_niche_tx = -1;
        arch_niche_ty = -1;
        col_ytop   = 0;
        col_ybot   = viewheight - 1;
        hit_door_arch = 0;
        col_topdoor_wh[pixx] = 0;
        col_topdoor_y[pixx] = 0;
        col_botdoor_wh[pixx] = 0;
        col_botdoor_y[pixx] = viewheight;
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
        xintercept=FixedMul(xstep,ypartial)+viewx;
        ytile=focalty+ytilestep;
        texdelta=0;

        if(xintercept<0) xintercept=0;
        if(xintercept>mapwidth*65536-1) xintercept=mapwidth*65536-1;
        if(yintercept<0) yintercept=0;
        if(yintercept>mapheight*65536-1) yintercept=mapheight*65536-1;

        xspot=(xtile<<mapshift)+*((word *)&yintercept+1);
        yspot=(*((word *)&xintercept+1)<<mapshift)+ytile;

        am_ray_blocked_col = false;
        AM_MarkExploredRayCell(focaltx, focalty);

#ifdef DEBUGRAYTRACER
		  if(pixx==93)
		  {
			  vbuf[pixx+320]=14;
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
                     (tileheight[focaltx][focalty].special == CELL_DOOR_SWING ||
                      tileheight[focaltx][focalty].special == CELL_DOOR_REVOLVE ||
                      tileheight[focaltx][focalty].special == CELL_DOOR_PIVOT))
                start_d = tilemap[focaltx][focalty] & 0x7f;
            if (start_d >= 0)
            {
                long ox, oy;
                int tex_u;
                boolean use_vert_s;
                long ay = (ystep < 0) ? -ystep : ystep;
                double rdx = (ay <= 65536L) ? (double)xtilestep * 65536.0 : (double)xstep;
                double rdy = (ay <= 65536L) ? (double)ystep : (double)ytilestep * 65536.0;
                boolean is_rev = (tileheight[doorobjlist[start_d].tilex][doorobjlist[start_d].tiley].special == CELL_DOOR_REVOLVE);
                if (is_rev)
                {
                    if (DrawRevolveDoorRay(focaltx, focalty, start_d, focaltx, focalty,
                                           viewx, viewy, false, focaltx, focalty, ray_x, ray_y) == 1)
                    {
                        FinalizeColSpan(pixx);
                        return;
                    }
                }
                else if (DoorSingleLeafRayTestDir(focaltx, focalty, start_d, viewx, viewy, rdx, rdy, &ox, &oy, &tex_u, &use_vert_s))
                {
                    DrawArchVault(focaltx, focalty, ray_x, ray_y, ox, oy);
                    if (DrawSwingDoorSlice(start_d, focaltx, focalty, ox, oy, tex_u, use_vert_s))
                    {
                        FinalizeColSpan(pixx);
                        return;
                    }
                }
            }
            else if ((tilemap[focaltx][focalty] & 0x80) &&
                     TestStartTileSlidingDoor(tilemap[focaltx][focalty] & 0x7f, xstep, ystep, &ray_x, &ray_y))
            {
                FinalizeColSpan(pixx);
                return;
            }
            if (tileheight[focaltx][focalty].special == CELL_DIAG45 &&
                tilemap[focaltx][focalty] != 0 && !(tilemap[focaltx][focalty] & 0x80))
            {
                long ox, oy;
                int tc;
                long ay = (ystep < 0) ? -ystep : ystep;
                double rdx = (ay <= 65536L) ? (double)xtilestep * 65536.0 : (double)xstep;
                double rdy = (ay <= 65536L) ? (double)ystep : (double)ytilestep * 65536.0;
                if (Diag45RayTestDir(focaltx, focalty, tilefillet[focaltx][focalty],
                                     viewx, viewy, rdx, rdy, &ox, &oy, &tc))
                {
                    AM_MarkExploredBits(focaltx, focalty, EXP_FLOOR | EXP_FEATURE);
                    DrawArchVault(focaltx, focalty, ray_x, ray_y, ox, oy);
                    DrawDiag45Slice(focaltx, focalty, ox, oy, tc, tilemap[focaltx][focalty]);
                    FinalizeColSpan(pixx);
                    return;
                }
            }
            if (tileheight[focaltx][focalty].special == CELL_BEVEL_CURVE &&
                tilemap[focaltx][focalty] != 0 && !(tilemap[focaltx][focalty] & 0x80))
            {
                long ay_c = (ystep < 0) ? -ystep : ystep;
                double crdx = (ay_c <= 65536L) ? (double)xtilestep * 65536.0 : (double)xstep;
                double crdy = (ay_c <= 65536L) ? (double)ystep : (double)ytilestep * 65536.0;
                if (HandleBevelCurveHit(focaltx, focalty, viewx, viewy, crdx, crdy,
                                        tilemap[focaltx][focalty], focaltx, focalty, ray_x, ray_y) == 1)
                {
                    FinalizeColSpan(pixx);
                    return;
                }
            }
            if (IsOpenSpecialCell(tileheight[focaltx][focalty].special))
            {
                long ay_q = (ystep < 0) ? -ystep : ystep;
                double qrdx = (ay_q <= 65536L) ? (double)xtilestep * 65536.0 : (double)xstep;
                double qrdy = (ay_q <= 65536L) ? (double)ystep : (double)ytilestep * 65536.0;
                if (CheckOpenQuarterCell(focaltx, focalty, viewx, viewy, focaltx, focalty, ray_x, ray_y, qrdx, qrdy))
                {
                    FinalizeColSpan(pixx);
                    return;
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
                int wy_ent = *((word *)&yintercept + 1);
                boolean open_geom_v = false;
                niche_open_v = false;
                niche_lat_v = false;
                if (tilehit != 0 && !(tilehit & 0x80) && tilehit != 64 &&
                    xtile >= 0 && xtile < mapwidth && wy_ent >= 0 && wy_ent < mapheight)
                {
                    byte esp = tileheight[xtile][wy_ent].special;
                    if (esp == CELL_WALL_NICHE)
                    {
                        if (IsNicheEnterOpenVert(xtile, wy_ent, xtilestep))
                            niche_open_v = true;
                        else if (IsNicheLateralCross(ray_tx, ray_ty, xtile, wy_ent, bnd_x, bnd_y))
                            niche_lat_v = true;
                    }
                    if (niche_open_v || niche_lat_v ||
                        (esp == CELL_DIAG45 && IsDiag45EnterOpenVert(xtile, wy_ent, xtilestep)))
                        open_geom_v = true;
                }
                if(tilehit==0 || (tilehit&0x80) || open_geom_v)
                {
                    int prev_tx = ray_tx, prev_ty = ray_ty;
                    DrawOpenTileArchVault(ray_tx, ray_ty, ray_x, ray_y, bnd_x, bnd_y);
                    if (col_ytop > col_ybot)
                        break;
                    if ((col_ybot < span_half_h && !cur_ceil_sky && cur_ceilz > cur_viewz &&
                         !(tileheight[ray_tx][ray_ty].flags & TH_SLOPE_CEIL)) ||
                        (col_ytop >= span_half_h && cur_floorz < cur_viewz))
                    {
                        long sv_bx = xintercept, sv_by = yintercept;
                        int wh_bnd;
                        xintercept = bnd_x; yintercept = bnd_y;
                        wh_bnd = CalcHeight();
                        xintercept = sv_bx; yintercept = sv_by;
                        if (wh_bnd <= 0) wh_bnd = 800;
                        if (col_ybot < span_half_h && !cur_ceil_sky && cur_ceilz > cur_viewz &&
                            !(tileheight[ray_tx][ray_ty].flags & TH_SLOPE_CEIL))
                        {
                            int y_c_bnd = horiz_y - (int)(((long)(cur_ceilz - cur_viewz) * (long)wh_bnd) / 256L);
                            if (y_c_bnd > col_ybot)
                            {
                                if (cv_active) FlushCorrVaultRun();
                                wallheight[pixx] = wh_bnd;
                                col_ytop = col_ybot + 1;
                                break;
                            }
                        }
                        if (col_ytop >= span_half_h && cur_floorz < cur_viewz)
                        {
                            int y_f_bnd = horiz_y - (int)(((long)(cur_floorz - cur_viewz) * (long)wh_bnd) / 256L);
                            if (y_f_bnd <= col_ytop)
                            {
                                if (cv_active) FlushCorrVaultRun();
                                wallheight[pixx] = wh_bnd;
                                col_ytop = col_ybot + 1;
                                break;
                            }
                        }
                    }
                    ray_x = bnd_x;
                    ray_y = bnd_y;
                    ray_tx = xtile;
                    ray_ty = wy_ent;
                    {
                        int ht_px = (prev_ty == ray_ty) ? (xtile - xtilestep) : prev_tx;
                        int ht_py = (prev_ty == ray_ty) ? ray_ty : prev_ty;
                        if ((unsigned)xtile < (unsigned)mapwidth && (unsigned)ray_ty < (unsigned)mapheight &&
                            (unsigned)ht_px < (unsigned)mapwidth && (unsigned)ht_py < (unsigned)mapheight)
                        {
                            const tileheight_t *nh = &tileheight[xtile][ray_ty];
                            const tileheight_t *ph = &tileheight[ht_px][ht_py];
                            if (nh->floorz != cur_floorz || nh->ceilz != cur_ceilz ||
                                cur_ceil_sky || (nh->special | ph->special) != 0 ||
                                ((nh->flags | ph->flags) & (TH_SLOPE_CEIL | TH_SLOPE_FULL | TH_SKY | TH_ARCH_CUTOUT)))
                            {
                                if (cv_active) FlushCorrVaultRun();
                                CheckHeightTransitionVert(xtile, ray_ty, ht_px, ht_py);
                            }
                        }
                    }
                    if (!am_ray_blocked_col && (tilehit == 0 || niche_open_v || niche_lat_v) && cur_floorz >= cur_viewz)
                        AM_MarkExploredBits(xtile, ray_ty, (byte)(EXP_FEATURE | ((xtilestep == 1) ? EXP_W : EXP_E)));
                    if (col_ytop > col_ybot || cur_ceilz <= cur_floorz)
                        break;
                    if (cur_floorz >= cur_viewz || col_ybot < span_half_h - 1)
                        am_ray_blocked_col = true;
                }
                else if(tilehit != 64)
                {
                    if (opt_edge_control)
                    {
                        int wy = (int)(bnd_y >> TILESHIFT);
                        if (xtile >= 0 && xtile < mapwidth && wy >= 0 && wy < mapheight &&
                            IsBevelCell(tileheight[xtile][wy].special) &&
                            (!opt_high_ceil || tileheight[xtile][wy].sp_topz >= cur_ceilz))
                        {
                            byte bc = BevelPickCorner(xtile, wy, bnd_y & 0xffffL,
                                                      (xtilestep == -1) ? FILLET_NE : FILLET_NW,
                                                      (xtilestep == -1) ? FILLET_SE : FILLET_SW);
                            long ox, oy;
                            if (bc && Bevel90RayTest(xtile, wy, bc, bnd_x, bnd_y, &ox, &oy))
                            {
                                bnd_x = ox;
                                bnd_y = oy;
                            }
                        }
                        if (xtile >= 0 && xtile < mapwidth && wy >= 0 && wy < mapheight &&
                            tileheight[xtile][wy].special == CELL_BEVEL_CURVE &&
                            (!opt_high_ceil || tileheight[xtile][wy].sp_topz >= cur_ceilz))
                        {
                            long ay_c = (ystep < 0) ? -ystep : ystep;
                            double crdx = (ay_c <= 65536L) ? (double)xtilestep * 65536.0 : (double)xstep;
                            double crdy = (ay_c <= 65536L) ? (double)ystep : (double)ytilestep * 65536.0;
                            long ox, oy, ex, ey;
                            int tc, wp, op, bl;
                            boolean iv_b, ia_b;
                            if (BevelCurveRayTest(xtile, wy, bnd_x, bnd_y, crdx, crdy, (byte)tilehit,
                                                  &ox, &oy, &ex, &ey, &tc, &wp, &op, &iv_b, &bl, &ia_b))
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
                    if (cv_active) FlushCorrVaultRun();
                    if (DoorSingleLeafRayTest(xtile, ray_ty, sd, ray_x, ray_y, &ox, &oy, &tex_u, &use_vert_s))
                    {
                        if (DrawSwingDoorSlice(sd, xtile - xtilestep, ray_ty, ox, oy, tex_u, use_vert_s))
                            break;
                    }
                }
                if (tilehit == 0 && xtile >= 0 && xtile < mapwidth && ray_ty >= 0 && ray_ty < mapheight &&
                    IsOpenSpecialCell(tileheight[xtile][ray_ty].special) && !p2_skip_cell[xtile][ray_ty])
                {
                    long ay_q = (ystep < 0) ? -ystep : ystep;
                    double qrdx = (ay_q <= 65536L) ? (double)xtilestep * 65536.0 : (double)xstep;
                    double qrdy = (ay_q <= 65536L) ? (double)ystep : (double)ytilestep * 65536.0;
                    if (cv_active) FlushCorrVaultRun();
                    if (CheckOpenQuarterCell(xtile, ray_ty, ray_x, ray_y, ray_tx, ray_ty, ray_x, ray_y, qrdx, qrdy))
                        break;
                    if (col_ybot < span_half_h - 1)
                        am_ray_blocked_col = true;
                }
                if (tilehit == 64 && cv_active)
                    FlushCorrVaultRun();
            }
            if(tilehit)
            {
                if(tilehit&0x80)
                {
                    int dnum = tilehit & 0x7f;
                    int dty_hit = *((word *)&yintercept + 1);
                    byte dsp = (xtile >= 0 && xtile < mapwidth && dty_hit >= 0 && dty_hit < mapheight)
                               ? tileheight[xtile][dty_hit].special : (byte)CELL_ARCHWAY;
                    if (!IsPivotDoor(dsp) && !doorobjlist[dnum].vertical)
                        goto passvert;
                    if (dsp == CELL_DOOR_REVOLVE)
                    {
                        if (DrawRevolveDoorRay(xtile, dty_hit, dnum, xtile - xtilestep, dty_hit,
                                               ray_x, ray_y, true, ray_tx, ray_ty, ray_x, ray_y) != 1)
                            goto passvert;
                        if (dnum < MAXDOORS && doorobjlist[dnum].action == dr_closed && doorposition[dnum] == 0)
                        {
                            AM_MarkExploredBits(xtile, dty_hit, EXP_FEATURE);
                            am_ray_blocked_col = true;
                        }
                        else
                            AM_MarkExploredBits(xtile, dty_hit, EXP_FEATURE | EXP_FLOOR);
                    }
                    else if (dsp == CELL_DOOR_SWING || dsp == CELL_DOOR_PIVOT)
                    {
                        long ox, oy;
                        int tex_u;
                        boolean use_vert_s;
                        if (!DoorSingleLeafRayTest(xtile, dty_hit, dnum, ray_x, ray_y, &ox, &oy, &tex_u, &use_vert_s))
                            goto passvert;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, ox, oy);
                        if (!DrawSwingDoorSlice(dnum, xtile - xtilestep, dty_hit, ox, oy, tex_u, use_vert_s))
                            goto passvert;
                        if (dnum < MAXDOORS && doorobjlist[dnum].action == dr_closed && doorposition[dnum] == 0)
                        {
                            AM_MarkExploredBits(xtile, dty_hit, EXP_FEATURE);
                            am_ray_blocked_col = true;
                        }
                        else
                            AM_MarkExploredBits(xtile, dty_hit, EXP_FEATURE | EXP_FLOOR);
                    }
                    else if (dsp == CELL_DOOR_TOP)
                    {
                        long x_f_frac, x_b_frac, yint_f, yint_b;
                        long old_x = xintercept, old_y = yintercept;
                        boolean spr_door = (ResolveDoorPanelSprite(xtile, dty_hit) >= 0);
                        CalcSlidingDoorRayPlanes((xtilestep == 1), dooredge[dnum], yintercept, ystep,
                                                 &x_f_frac, &x_b_frac, &yint_f, &yint_b);
                        if (*((word *)&yint_f + 1) != *((word *)&yintercept + 1))
                            goto passvert;
                        yintercept = yint_f;
                        xintercept = (xtile << TILESHIFT) | x_f_frac;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                        ray_x = xintercept;
                        ray_y = yintercept;
                        HitVertDoor();
                        if (spr_door)
                        {
                            xintercept = old_x;
                            yintercept = old_y;
                            goto passvert;
                        }
                        if (doorposition[dnum] > 0 && col_ytop <= col_ybot)
                        {
                            int lift = (int)(((long)(doorposition[dnum] + 1L) * (long)TILE_UNIT_HEIGHT) >> 16);
                            int door_bot = cur_floorz + lift;
                            if (cur_viewz < door_bot)
                            {
                                long sx_sv = xintercept, sy_sv = yintercept;
                                int wh_b, y_bot_b;
                                xintercept = (xtile << TILESHIFT) | x_b_frac;
                                yintercept = yint_b;
                                wh_b = CalcHeight();
                                xintercept = sx_sv;
                                yintercept = sy_sv;
                                if (wh_b <= 0) wh_b = 800;
                                y_bot_b = horiz_y - (int)(((long)(door_bot - cur_viewz) * (long)wh_b) / 256L);
                                if (y_bot_b - 1 >= col_ytop)
                                {
                                    int y1_u = (y_bot_b - 1 < col_ybot) ? (y_bot_b - 1) : col_ybot;
                                    int tex_u = (int)((yint_f >> 10) & 63);
                                    DrawSolidDoorUnderside(pixx, col_ytop, y1_u,
                                                           GetDoorPage(dsp, dnum, true), tex_u,
                                                           IsCellDark(xtile - xtilestep, dty_hit),
                                                           sx_sv, sy_sv, door_bot, xtile - xtilestep, dty_hit);
                                    col_ytop = (y_bot_b <= col_ybot + 1) ? y_bot_b : (col_ybot + 1);
                                    PushColPortalClip(pixx, wh_b, col_ytop, col_ybot + 1);
                                }
                            }
                            if (col_ytop <= col_ybot)
                            {
                                xintercept = old_x;
                                yintercept = old_y;
                                goto passvert;
                            }
                        }
                    }
                    else if (dsp == CELL_DOOR_SPLIT)
                    {
                        long x_f_frac, x_b_frac, yint_f, yint_b;
                        long old_x = xintercept, old_y = yintercept;
                        boolean spr_door = (ResolveDoorPanelSprite(xtile, dty_hit) >= 0);
                        word half_open = doorposition[dnum] >> 1;
                        word u_hit;
                        CalcSlidingDoorRayPlanes((xtilestep == 1), dooredge[dnum], yintercept, ystep,
                                                 &x_f_frac, &x_b_frac, &yint_f, &yint_b);
                        u_hit = (word)yint_f;
                        if (*((word *)&yint_f + 1) != *((word *)&yintercept + 1))
                            goto passvert;
                        if (half_open > 0 && u_hit >= (word)(0x8000u - half_open) && u_hit < (word)(0x8000u + half_open))
                        {
                            long tile_y0 = (long)dty_hit << TILESHIFT;
                            long y_edgeL = tile_y0 + (long)(0x8000u - half_open);
                            long y_edgeR = tile_y0 + (long)(0x8000u + half_open);
                            if (yint_b <= y_edgeL && yint_f > y_edgeL)
                            {
                                double t_e = (double)(y_edgeL - yint_f) / (double)(yint_b - yint_f);
                                long ex = ((long)xtile << TILESHIFT) + x_f_frac + (long)(t_e * (double)(x_b_frac - x_f_frac));
                                DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, ex, y_edgeL);
                                ray_x = ex; ray_y = y_edgeL;
                                DrawDoorThicknessEdge(true, dnum, xtile, dty_hit, dsp, ex, y_edgeL, 63);
                                if (spr_door) { xintercept = old_x; yintercept = old_y; goto passvert; }
                                break;
                            }
                            if (yint_b >= y_edgeR && yint_f < y_edgeR)
                            {
                                double t_e = (double)(y_edgeR - yint_f) / (double)(yint_b - yint_f);
                                long ex = ((long)xtile << TILESHIFT) + x_f_frac + (long)(t_e * (double)(x_b_frac - x_f_frac));
                                DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, ex, y_edgeR);
                                ray_x = ex; ray_y = y_edgeR;
                                DrawDoorThicknessEdge(true, dnum, xtile, dty_hit, dsp, ex, y_edgeR, 0);
                                if (spr_door) { xintercept = old_x; yintercept = old_y; goto passvert; }
                                break;
                            }
                            goto passvert;
                        }
                        yintercept = yint_f;
                        xintercept = (xtile << TILESHIFT) | x_f_frac;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                        ray_x = xintercept;
                        ray_y = yintercept;
                        {
                            word u_b = (word)yint_b;
                            door_has_back = (*((word *)&yint_b + 1) == (word)dty_hit &&
                                             !(half_open > 0 && u_b >= (word)(0x8000u - half_open) && u_b < (word)(0x8000u + half_open))) ? 1 : 0;
                            door_back_x = ((long)xtile << TILESHIFT) | x_b_frac;
                            door_back_y = yint_b;
                            HitVertDoor();
                            door_has_back = 0;
                        }
                        if (spr_door)
                        {
                            xintercept = old_x;
                            yintercept = old_y;
                            goto passvert;
                        }
                    }
                    else
                    {
                        long x_f_frac, x_b_frac, yint_f, yint_b;
                        long old_x = xintercept, old_y = yintercept;
                        boolean spr_door = (ResolveDoorPanelSprite(xtile, dty_hit) >= 0);
                        word pos = doorposition[dnum];
                        CalcSlidingDoorRayPlanes((xtilestep == 1), dooredge[dnum], yintercept, ystep,
                                                 &x_f_frac, &x_b_frac, &yint_f, &yint_b);
                        if (*((word *)&yint_f + 1) != *((word *)&yintercept + 1))
                            goto passvert;
                        if ((word)yint_f < pos)
                        {
                            long y_edge = ((long)dty_hit << TILESHIFT) + (long)pos;
                            if (pos > 0 && yint_b >= y_edge && yint_f < y_edge)
                            {
                                double t_e = (double)(y_edge - yint_f) / (double)(yint_b - yint_f);
                                long ex = ((long)xtile << TILESHIFT) + x_f_frac + (long)(t_e * (double)(x_b_frac - x_f_frac));
                                DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, ex, y_edge);
                                ray_x = ex; ray_y = y_edge;
                                DrawDoorThicknessEdge(true, dnum, xtile, dty_hit, dsp, ex, y_edge, 0);
                                if (spr_door) { xintercept = old_x; yintercept = old_y; goto passvert; }
                                break;
                            }
                            goto passvert;
                        }
                        yintercept = yint_f;
                        xintercept = (xtile << TILESHIFT) | x_f_frac;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                        ray_x = xintercept;
                        ray_y = yintercept;
                        {
                            door_has_back = (*((word *)&yint_b + 1) == (word)dty_hit && (word)yint_b >= pos) ? 1 : 0;
                            door_back_x = ((long)xtile << TILESHIFT) | x_b_frac;
                            door_back_y = yint_b;
                            HitVertDoor();
                            door_has_back = 0;
                        }
                        if (spr_door)
                        {
                            xintercept = old_x;
                            yintercept = old_y;
                            goto passvert;
                        }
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
                        {
                                int wy = (int)(yintercept >> TILESHIFT);
                                if (xtile >= 0 && xtile < mapwidth && wy >= 0 && wy < mapheight)
                                {
                                    byte wsp = tileheight[xtile][wy].special;
                                    if (wsp == CELL_DIAG45 && IsDiag45EnterOpenVert(xtile, wy, xtilestep))
                                    {
                                        long ox, oy;
                                        int tc;
                                        long ay = (ystep < 0) ? -ystep : ystep;
                                        double rdx = (ay <= 65536L) ? (double)xtilestep * 65536.0 : (double)xstep;
                                        double rdy = (ay <= 65536L) ? (double)ystep : (double)ytilestep * 65536.0;
                                        if (!Diag45RayTestDir(xtile, wy, tilefillet[xtile][wy], ray_x, ray_y, rdx, rdy, &ox, &oy, &tc))
                                            goto passvert;
                                        spotvis[xtile][wy] = 1;
                                        AM_MarkExploredBits(xtile, wy, EXP_FLOOR | EXP_FEATURE);
                                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, ox, oy);
                                        DrawDiag45Slice(xtile, wy, ox, oy, tc, (byte)tilehit);
                                        break;
                                    }
                                    if (wsp == CELL_WALL_NICHE && niche_open_v)
                                    {
                                        long yintbuf = yintercept + (ystep >> 1);
                                        if (*((word *)&yintbuf + 1) != *((word *)&yintercept + 1))
                                            goto passvert;
                                        spotvis[xtile][wy] = 1;
                                        AM_MarkExploredBits(xtile, wy, EXP_FLOOR | EXP_FEATURE);
                                        xintercept = (xtile << TILESHIFT) | 0x8000;
                                        yintercept = yintbuf;
                                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                                        ray_x = xintercept;
                                        ray_y = yintercept;
                                        DrawNicheBackSlice(xtile, wy, true);
                                        break;
                                    }
                                    else if (wsp == CELL_WALL_NICHE && niche_lat_v)
                                    {
                                        long hx, hy;
                                        if (!NicheLateralBackHit(xtile, wy, true, ray_x, ray_y, xstep, ystep,
                                                                 xtilestep, ytilestep, &hx, &hy))
                                            goto passvert;
                                        spotvis[xtile][wy] = 1;
                                        AM_MarkExploredBits(xtile, wy, EXP_FLOOR | EXP_FEATURE);
                                        xintercept = hx;
                                        yintercept = hy;
                                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                                        ray_x = xintercept;
                                        ray_y = yintercept;
                                        DrawNicheBackSlice(xtile, wy, false);
                                        break;
                                    }
                                }
                        }
                        {
                            int wy_bc = (int)(yintercept >> TILESHIFT);
                            if (xtile >= 0 && xtile < mapwidth && wy_bc >= 0 && wy_bc < mapheight &&
                                tileheight[xtile][wy_bc].special == CELL_BEVEL_CURVE)
                            {
                                long ay_c = (ystep < 0) ? -ystep : ystep;
                                double crdx = (ay_c <= 65536L) ? (double)xtilestep * 65536.0 : (double)xstep;
                                double crdy = (ay_c <= 65536L) ? (double)ystep : (double)ytilestep * 65536.0;
                                long hx_c = (xtilestep == -1) ? (((long)xtile + 1) << TILESHIFT) : ((long)xtile << TILESHIFT);
                                int bc_rc = HandleBevelCurveHit(xtile, wy_bc, hx_c, yintercept, crdx, crdy, (byte)tilehit,
                                                                ray_tx, ray_ty, ray_x, ray_y);
                                if (bc_rc < 0) goto passvert;
                                if (bc_rc > 0) break;
                            }
                        }
                        if (opt_edge_control)
                        {
                                int wy = (int)(yintercept >> TILESHIFT);
                                if (xtile >= 0 && xtile < mapwidth && wy >= 0 && wy < mapheight)
                                {
                                    long hx = (xtilestep == -1) ? (((long)xtile + 1) << TILESHIFT) : ((long)xtile << TILESHIFT);
                                    if (IsBevelCell(tileheight[xtile][wy].special))
                                    {
                                        byte bc = BevelPickCorner(xtile, wy, yintercept & 0xffffL,
                                                                  (xtilestep == -1) ? FILLET_NE : FILLET_NW,
                                                                  (xtilestep == -1) ? FILLET_SE : FILLET_SW);
                                        if (bc)
                                        {
                                            if (opt_high_ceil && tileheight[xtile][wy].sp_topz < cur_ceilz)
                                            {
                                                long ay_b = (ystep < 0) ? -ystep : ystep;
                                                double brdx = (ay_b <= 65536L) ? (double)xtilestep * 65536.0 : (double)xstep;
                                                double brdy = (ay_b <= 65536L) ? (double)ystep : (double)ytilestep * 65536.0;
                                                if (!HandleLoweredBevel90(xtile, wy, ray_tx, ray_ty, ray_x, ray_y,
                                                                          hx, yintercept, bc, true, (byte)tilehit, brdx, brdy))
                                                    goto passvert;
                                                break;
                                            }
                                            {
                                                long ox, oy;
                                                if (!Bevel90RayTest(xtile, wy, bc, hx, yintercept, &ox, &oy))
                                                    goto passvert;
                                            }
                                        }
                                    }
                                    else if (tileheight[xtile][wy].special == CELL_PILLAR)
                                    {
                                        long ox, oy;
                                        if (!PillarRayTest(xtile, wy, hx, yintercept, &ox, &oy))
                                                goto passvert;
                                        if (opt_high_ceil && tileheight[xtile][wy].sp_topz < cur_ceilz && tileheight[xtile][wy].sp_topz > cur_floorz)
                                        {
                                            long ay_s = (ystep < 0) ? -ystep : ystep;
                                            double srdx = (ay_s <= 65536L) ? (double)xtilestep * 65536.0 : (double)xstep;
                                            double srdy = (ay_s <= 65536L) ? (double)ystep : (double)ytilestep * 65536.0;
                                            if (!CheckShortSolidTile(xtile, wy, ox, oy, srdx, srdy, true, (byte)tilehit))
                                                goto passvert;
                                            break;
                                        }
                                    }
                                }
                        }
                        {
                            int wy_s = (int)(yintercept >> TILESHIFT);
                            if (opt_high_ceil && xtile >= 0 && xtile < mapwidth && wy_s >= 0 && wy_s < mapheight &&
                                tileheight[xtile][wy_s].sp_topz < cur_ceilz && tileheight[xtile][wy_s].sp_topz > cur_floorz)
                            {
                                long ay_s = (ystep < 0) ? -ystep : ystep;
                                double srdx = (ay_s <= 65536L) ? (double)xtilestep * 65536.0 : (double)xstep;
                                double srdy = (ay_s <= 65536L) ? (double)ystep : (double)ytilestep * 65536.0;
                                if (!CheckShortSolidTile(xtile, wy_s, ray_x, ray_y, srdx, srdy, true, (byte)tilehit))
                                    goto passvert;
                                break;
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
            if (!am_ray_blocked_col)
            {
                int px_v = xtile;
                int py_v = (int)(*((word *)&yintercept + 1));
                if ((unsigned)px_v < (unsigned)mapwidth && (unsigned)py_v < (unsigned)mapheight)
                {
                    byte pt_v = tilemap[px_v][py_v];
                    if (pt_v & 0x80)
                    {
                        int dn_v = pt_v & 0x7f;
                        if (dn_v < MAXDOORS && doorobjlist[dn_v].action == dr_closed && doorposition[dn_v] == 0 &&
                            (IsPivotDoor(tileheight[px_v][py_v].special) || doorobjlist[dn_v].vertical))
                        {
                            AM_MarkExploredBits(px_v, py_v, EXP_FEATURE);
                            am_ray_blocked_col = true;
                        }
                        else
                        {
                            AM_MarkExploredBits(px_v, py_v, EXP_FLOOR);
                        }
                    }
                    else if (pt_v == 0 ||
                             tileheight[px_v][py_v].special == CELL_DIAG45 ||
                             tileheight[px_v][py_v].special == CELL_WALL_NICHE)
                    {
                        AM_MarkExploredBits(px_v, py_v, EXP_FLOOR);
                    }
                }
            }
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
        return;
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
                int wx_ent = *((word *)&xintercept + 1);
                boolean open_geom_h = false;
                niche_open_h = false;
                niche_lat_h = false;
                if (tilehit != 0 && !(tilehit & 0x80) && tilehit != 64 &&
                    wx_ent >= 0 && wx_ent < mapwidth && ytile >= 0 && ytile < mapheight)
                {
                    byte esp = tileheight[wx_ent][ytile].special;
                    if (esp == CELL_WALL_NICHE)
                    {
                        if (IsNicheEnterOpenHoriz(wx_ent, ytile, ytilestep))
                            niche_open_h = true;
                        else if (IsNicheLateralCross(ray_tx, ray_ty, wx_ent, ytile, bnd_x, bnd_y))
                            niche_lat_h = true;
                    }
                    if (niche_open_h || niche_lat_h ||
                        (esp == CELL_DIAG45 && IsDiag45EnterOpenHoriz(wx_ent, ytile, ytilestep)))
                        open_geom_h = true;
                }
                if(tilehit==0 || (tilehit&0x80) || open_geom_h)
                {
                    int prev_tx = ray_tx, prev_ty = ray_ty;
                    DrawOpenTileArchVault(ray_tx, ray_ty, ray_x, ray_y, bnd_x, bnd_y);
                    if (col_ytop > col_ybot)
                        break;
                    if ((col_ybot < span_half_h && !cur_ceil_sky && cur_ceilz > cur_viewz &&
                         !(tileheight[ray_tx][ray_ty].flags & TH_SLOPE_CEIL)) ||
                        (col_ytop >= span_half_h && cur_floorz < cur_viewz))
                    {
                        long sv_bx = xintercept, sv_by = yintercept;
                        int wh_bnd;
                        xintercept = bnd_x; yintercept = bnd_y;
                        wh_bnd = CalcHeight();
                        xintercept = sv_bx; yintercept = sv_by;
                        if (wh_bnd <= 0) wh_bnd = 800;
                        if (col_ybot < span_half_h && !cur_ceil_sky && cur_ceilz > cur_viewz &&
                            !(tileheight[ray_tx][ray_ty].flags & TH_SLOPE_CEIL))
                        {
                            int y_c_bnd = horiz_y - (int)(((long)(cur_ceilz - cur_viewz) * (long)wh_bnd) / 256L);
                            if (y_c_bnd > col_ybot)
                            {
                                if (cv_active) FlushCorrVaultRun();
                                wallheight[pixx] = wh_bnd;
                                col_ytop = col_ybot + 1;
                                break;
                            }
                        }
                        if (col_ytop >= span_half_h && cur_floorz < cur_viewz)
                        {
                            int y_f_bnd = horiz_y - (int)(((long)(cur_floorz - cur_viewz) * (long)wh_bnd) / 256L);
                            if (y_f_bnd <= col_ytop)
                            {
                                if (cv_active) FlushCorrVaultRun();
                                wallheight[pixx] = wh_bnd;
                                col_ytop = col_ybot + 1;
                                break;
                            }
                        }
                    }
                    ray_x = bnd_x;
                    ray_y = bnd_y;
                    ray_tx = wx_ent;
                    ray_ty = ytile;
                    {
                        int ht_px = (prev_tx == ray_tx) ? ray_tx : prev_tx;
                        int ht_py = (prev_tx == ray_tx) ? (ytile - ytilestep) : prev_ty;
                        if ((unsigned)ray_tx < (unsigned)mapwidth && (unsigned)ytile < (unsigned)mapheight &&
                            (unsigned)ht_px < (unsigned)mapwidth && (unsigned)ht_py < (unsigned)mapheight)
                        {
                            const tileheight_t *nh = &tileheight[ray_tx][ytile];
                            const tileheight_t *ph = &tileheight[ht_px][ht_py];
                            if (nh->floorz != cur_floorz || nh->ceilz != cur_ceilz ||
                                cur_ceil_sky || (nh->special | ph->special) != 0 ||
                                ((nh->flags | ph->flags) & (TH_SLOPE_CEIL | TH_SLOPE_FULL | TH_SKY | TH_ARCH_CUTOUT)))
                            {
                                if (cv_active) FlushCorrVaultRun();
                                CheckHeightTransitionHoriz(ray_tx, ytile, ht_px, ht_py);
                            }
                        }
                    }
                    if (!am_ray_blocked_col && (tilehit == 0 || niche_open_h || niche_lat_h) && cur_floorz >= cur_viewz)
                        AM_MarkExploredBits(ray_tx, ytile, (byte)(EXP_FEATURE | ((ytilestep == 1) ? EXP_N : EXP_S)));
                    if (col_ytop > col_ybot || cur_ceilz <= cur_floorz)
                        break;
                    if (cur_floorz >= cur_viewz || col_ybot < span_half_h - 1)
                        am_ray_blocked_col = true;
                }
                else if(tilehit != 64)
                {
                    if (opt_edge_control)
                    {
                        int wx = (int)(bnd_x >> TILESHIFT);
                        if (wx >= 0 && wx < mapwidth && ytile >= 0 && ytile < mapheight &&
                            IsBevelCell(tileheight[wx][ytile].special) &&
                            (!opt_high_ceil || tileheight[wx][ytile].sp_topz >= cur_ceilz))
                        {
                            byte bc = BevelPickCorner(wx, ytile, bnd_x & 0xffffL,
                                                      (ytilestep == -1) ? FILLET_SW : FILLET_NW,
                                                      (ytilestep == -1) ? FILLET_SE : FILLET_NE);
                            long ox, oy;
                            if (bc && Bevel90RayTest(wx, ytile, bc, bnd_x, bnd_y, &ox, &oy))
                            {
                                bnd_x = ox;
                                bnd_y = oy;
                            }
                        }
                        if (wx >= 0 && wx < mapwidth && ytile >= 0 && ytile < mapheight &&
                            tileheight[wx][ytile].special == CELL_BEVEL_CURVE &&
                            (!opt_high_ceil || tileheight[wx][ytile].sp_topz >= cur_ceilz))
                        {
                            long ay_c = (ystep < 0) ? -ystep : ystep;
                            double crdx = (ay_c <= 65536L) ? (double)xtilestep * 65536.0 : (double)xstep;
                            double crdy = (ay_c <= 65536L) ? (double)ystep : (double)ytilestep * 65536.0;
                            long ox, oy, ex, ey;
                            int tc, wp, op, bl;
                            boolean iv_b, ia_b;
                            if (BevelCurveRayTest(wx, ytile, bnd_x, bnd_y, crdx, crdy, (byte)tilehit,
                                                  &ox, &oy, &ex, &ey, &tc, &wp, &op, &iv_b, &bl, &ia_b))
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
                    if (cv_active) FlushCorrVaultRun();
                    if (DoorSingleLeafRayTest(ray_tx, ytile, sd, ray_x, ray_y, &ox, &oy, &tex_u, &use_vert_s))
                    {
                        if (DrawSwingDoorSlice(sd, ray_tx, ytile - ytilestep, ox, oy, tex_u, use_vert_s))
                            break;
                    }
                }
                if (tilehit == 0 && ray_tx >= 0 && ray_tx < mapwidth && ytile >= 0 && ytile < mapheight &&
                    IsOpenSpecialCell(tileheight[ray_tx][ytile].special) && !p2_skip_cell[ray_tx][ytile])
                {
                    long ay_q = (ystep < 0) ? -ystep : ystep;
                    double qrdx = (ay_q <= 65536L) ? (double)xtilestep * 65536.0 : (double)xstep;
                    double qrdy = (ay_q <= 65536L) ? (double)ystep : (double)ytilestep * 65536.0;
                    if (cv_active) FlushCorrVaultRun();
                    if (CheckOpenQuarterCell(ray_tx, ytile, ray_x, ray_y, ray_tx, ray_ty, ray_x, ray_y, qrdx, qrdy))
                        break;
                    if (col_ybot < span_half_h - 1)
                        am_ray_blocked_col = true;
                }
                if (tilehit == 64 && cv_active)
                    FlushCorrVaultRun();
            }
            if(tilehit)
            {
                if(tilehit&0x80)
                {
                    int dnum = tilehit & 0x7f;
                    int dtx_hit = *((word *)&xintercept + 1);
                    byte dsp = (dtx_hit >= 0 && dtx_hit < mapwidth && ytile >= 0 && ytile < mapheight)
                               ? tileheight[dtx_hit][ytile].special : (byte)CELL_ARCHWAY;
                    if (!IsPivotDoor(dsp) && doorobjlist[dnum].vertical)
                        goto passhoriz;
                    if (dsp == CELL_DOOR_REVOLVE)
                    {
                        if (DrawRevolveDoorRay(dtx_hit, ytile, dnum, dtx_hit, ytile - ytilestep,
                                               ray_x, ray_y, true, ray_tx, ray_ty, ray_x, ray_y) != 1)
                            goto passhoriz;
                        if (dnum < MAXDOORS && doorobjlist[dnum].action == dr_closed && doorposition[dnum] == 0)
                        {
                            AM_MarkExploredBits(dtx_hit, ytile, EXP_FEATURE);
                            am_ray_blocked_col = true;
                        }
                        else
                            AM_MarkExploredBits(dtx_hit, ytile, EXP_FEATURE | EXP_FLOOR);
                    }
                    else if (dsp == CELL_DOOR_SWING || dsp == CELL_DOOR_PIVOT)
                    {
                        long ox, oy;
                        int tex_u;
                        boolean use_vert_s;
                        if (!DoorSingleLeafRayTest(dtx_hit, ytile, dnum, ray_x, ray_y, &ox, &oy, &tex_u, &use_vert_s))
                            goto passhoriz;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, ox, oy);
                        if (!DrawSwingDoorSlice(dnum, dtx_hit, ytile - ytilestep, ox, oy, tex_u, use_vert_s))
                            goto passhoriz;
                        if (dnum < MAXDOORS && doorobjlist[dnum].action == dr_closed && doorposition[dnum] == 0)
                        {
                            AM_MarkExploredBits(dtx_hit, ytile, EXP_FEATURE);
                            am_ray_blocked_col = true;
                        }
                        else
                            AM_MarkExploredBits(dtx_hit, ytile, EXP_FEATURE | EXP_FLOOR);
                    }
                    else if (dsp == CELL_DOOR_TOP)
                    {
                        long y_f_frac, y_b_frac, xint_f, xint_b;
                        long old_x = xintercept, old_y = yintercept;
                        boolean spr_door = (ResolveDoorPanelSprite(dtx_hit, ytile) >= 0);
                        CalcSlidingDoorRayPlanes((ytilestep == 1), dooredge[dnum], xintercept, xstep,
                                                 &y_f_frac, &y_b_frac, &xint_f, &xint_b);
                        if (*((word *)&xint_f + 1) != *((word *)&xintercept + 1))
                            goto passhoriz;
                        xintercept = xint_f;
                        yintercept = (ytile << TILESHIFT) | y_f_frac;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                        ray_x = xintercept;
                        ray_y = yintercept;
                        HitHorizDoor();
                        if (spr_door)
                        {
                            xintercept = old_x;
                            yintercept = old_y;
                            goto passhoriz;
                        }
                        if (doorposition[dnum] > 0 && col_ytop <= col_ybot)
                        {
                            int lift = (int)(((long)(doorposition[dnum] + 1L) * (long)TILE_UNIT_HEIGHT) >> 16);
                            int door_bot = cur_floorz + lift;
                            if (cur_viewz < door_bot)
                            {
                                long sx_sv = xintercept, sy_sv = yintercept;
                                int wh_b, y_bot_b;
                                xintercept = xint_b;
                                yintercept = (ytile << TILESHIFT) | y_b_frac;
                                wh_b = CalcHeight();
                                xintercept = sx_sv;
                                yintercept = sy_sv;
                                if (wh_b <= 0) wh_b = 800;
                                y_bot_b = horiz_y - (int)(((long)(door_bot - cur_viewz) * (long)wh_b) / 256L);
                                if (y_bot_b - 1 >= col_ytop)
                                {
                                    int y1_u = (y_bot_b - 1 < col_ybot) ? (y_bot_b - 1) : col_ybot;
                                    int tex_u = (int)((xint_f >> 10) & 63);
                                    DrawSolidDoorUnderside(pixx, col_ytop, y1_u,
                                                           GetDoorPage(dsp, dnum, false), tex_u,
                                                           IsCellDark(dtx_hit, ytile - ytilestep),
                                                           sx_sv, sy_sv, door_bot, dtx_hit, ytile - ytilestep);
                                    col_ytop = (y_bot_b <= col_ybot + 1) ? y_bot_b : (col_ybot + 1);
                                    PushColPortalClip(pixx, wh_b, col_ytop, col_ybot + 1);
                                }
                            }
                            if (col_ytop <= col_ybot)
                            {
                                xintercept = old_x;
                                yintercept = old_y;
                                goto passhoriz;
                            }
                        }
                    }
                    else if (dsp == CELL_DOOR_SPLIT)
                    {
                        long y_f_frac, y_b_frac, xint_f, xint_b;
                        long old_x = xintercept, old_y = yintercept;
                        boolean spr_door = (ResolveDoorPanelSprite(dtx_hit, ytile) >= 0);
                        word half_open = doorposition[dnum] >> 1;
                        word u_hit;
                        CalcSlidingDoorRayPlanes((ytilestep == 1), dooredge[dnum], xintercept, xstep,
                                                 &y_f_frac, &y_b_frac, &xint_f, &xint_b);
                        u_hit = (word)xint_f;
                        if (*((word *)&xint_f + 1) != *((word *)&xintercept + 1))
                            goto passhoriz;
                        if (half_open > 0 && u_hit >= (word)(0x8000u - half_open) && u_hit < (word)(0x8000u + half_open))
                        {
                            long tile_x0 = (long)dtx_hit << TILESHIFT;
                            long x_edgeL = tile_x0 + (long)(0x8000u - half_open);
                            long x_edgeR = tile_x0 + (long)(0x8000u + half_open);
                            if (xint_b <= x_edgeL && xint_f > x_edgeL)
                            {
                                double t_e = (double)(x_edgeL - xint_f) / (double)(xint_b - xint_f);
                                long ey = ((long)ytile << TILESHIFT) + y_f_frac + (long)(t_e * (double)(y_b_frac - y_f_frac));
                                DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, x_edgeL, ey);
                                ray_x = x_edgeL; ray_y = ey;
                                DrawDoorThicknessEdge(false, dnum, dtx_hit, ytile, dsp, x_edgeL, ey, 63);
                                if (spr_door) { xintercept = old_x; yintercept = old_y; goto passhoriz; }
                                break;
                            }
                            if (xint_b >= x_edgeR && xint_f < x_edgeR)
                            {
                                double t_e = (double)(x_edgeR - xint_f) / (double)(xint_b - xint_f);
                                long ey = ((long)ytile << TILESHIFT) + y_f_frac + (long)(t_e * (double)(y_b_frac - y_f_frac));
                                DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, x_edgeR, ey);
                                ray_x = x_edgeR; ray_y = ey;
                                DrawDoorThicknessEdge(false, dnum, dtx_hit, ytile, dsp, x_edgeR, ey, 0);
                                if (spr_door) { xintercept = old_x; yintercept = old_y; goto passhoriz; }
                                break;
                            }
                            goto passhoriz;
                        }
                        xintercept = xint_f;
                        yintercept = (ytile << TILESHIFT) | y_f_frac;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                        ray_x = xintercept;
                        ray_y = yintercept;
                        {
                            word u_b = (word)xint_b;
                            door_has_back = (*((word *)&xint_b + 1) == (word)dtx_hit &&
                                             !(half_open > 0 && u_b >= (word)(0x8000u - half_open) && u_b < (word)(0x8000u + half_open))) ? 1 : 0;
                            door_back_x = xint_b;
                            door_back_y = ((long)ytile << TILESHIFT) | y_b_frac;
                            HitHorizDoor();
                            door_has_back = 0;
                        }
                        if (spr_door)
                        {
                            xintercept = old_x;
                            yintercept = old_y;
                            goto passhoriz;
                        }
                    }
                    else
                    {
                        long y_f_frac, y_b_frac, xint_f, xint_b;
                        long old_x = xintercept, old_y = yintercept;
                        boolean spr_door = (ResolveDoorPanelSprite(dtx_hit, ytile) >= 0);
                        word pos = doorposition[dnum];
                        CalcSlidingDoorRayPlanes((ytilestep == 1), dooredge[dnum], xintercept, xstep,
                                                 &y_f_frac, &y_b_frac, &xint_f, &xint_b);
                        if (*((word *)&xint_f + 1) != *((word *)&xintercept + 1))
                            goto passhoriz;
                        if ((word)xint_f < pos)
                        {
                            long x_edge = ((long)dtx_hit << TILESHIFT) + (long)pos;
                            if (pos > 0 && xint_b >= x_edge && xint_f < x_edge)
                            {
                                double t_e = (double)(x_edge - xint_f) / (double)(xint_b - xint_f);
                                long ey = ((long)ytile << TILESHIFT) + y_f_frac + (long)(t_e * (double)(y_b_frac - y_f_frac));
                                DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, x_edge, ey);
                                ray_x = x_edge; ray_y = ey;
                                DrawDoorThicknessEdge(false, dnum, dtx_hit, ytile, dsp, x_edge, ey, 0);
                                if (spr_door) { xintercept = old_x; yintercept = old_y; goto passhoriz; }
                                break;
                            }
                            goto passhoriz;
                        }
                        xintercept = xint_f;
                        yintercept = (ytile << TILESHIFT) | y_f_frac;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                        ray_x = xintercept;
                        ray_y = yintercept;
                        {
                            door_has_back = (*((word *)&xint_b + 1) == (word)dtx_hit && (word)xint_b >= pos) ? 1 : 0;
                            door_back_x = xint_b;
                            door_back_y = ((long)ytile << TILESHIFT) | y_b_frac;
                            HitHorizDoor();
                            door_has_back = 0;
                        }
                        if (spr_door)
                        {
                            xintercept = old_x;
                            yintercept = old_y;
                            goto passhoriz;
                        }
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
                        {
                                int wx = (int)(xintercept >> TILESHIFT);
                                if (wx >= 0 && wx < mapwidth && ytile >= 0 && ytile < mapheight)
                                {
                                    byte wsp = tileheight[wx][ytile].special;
                                    if (wsp == CELL_DIAG45 && IsDiag45EnterOpenHoriz(wx, ytile, ytilestep))
                                    {
                                        long ox, oy;
                                        int tc;
                                        long ay = (ystep < 0) ? -ystep : ystep;
                                        double rdx = (ay <= 65536L) ? (double)xtilestep * 65536.0 : (double)xstep;
                                        double rdy = (ay <= 65536L) ? (double)ystep : (double)ytilestep * 65536.0;
                                        if (!Diag45RayTestDir(wx, ytile, tilefillet[wx][ytile], ray_x, ray_y, rdx, rdy, &ox, &oy, &tc))
                                            goto passhoriz;
                                        spotvis[wx][ytile] = 1;
                                        AM_MarkExploredBits(wx, ytile, EXP_FLOOR | EXP_FEATURE);
                                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, ox, oy);
                                        DrawDiag45Slice(wx, ytile, ox, oy, tc, (byte)tilehit);
                                        break;
                                    }
                                    if (wsp == CELL_WALL_NICHE && niche_open_h)
                                    {
                                        long xintbuf = xintercept + (xstep >> 1);
                                        if (*((word *)&xintbuf + 1) != *((word *)&xintercept + 1))
                                            goto passhoriz;
                                        spotvis[wx][ytile] = 1;
                                        AM_MarkExploredBits(wx, ytile, EXP_FLOOR | EXP_FEATURE);
                                        xintercept = xintbuf;
                                        yintercept = (ytile << TILESHIFT) | 0x8000;
                                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                                        ray_x = xintercept;
                                        ray_y = yintercept;
                                        DrawNicheBackSlice(wx, ytile, false);
                                        break;
                                    }
                                    else if (wsp == CELL_WALL_NICHE && niche_lat_h)
                                    {
                                        long hx, hy;
                                        if (!NicheLateralBackHit(wx, ytile, false, ray_x, ray_y, xstep, ystep,
                                                                 xtilestep, ytilestep, &hx, &hy))
                                            goto passhoriz;
                                        spotvis[wx][ytile] = 1;
                                        AM_MarkExploredBits(wx, ytile, EXP_FLOOR | EXP_FEATURE);
                                        xintercept = hx;
                                        yintercept = hy;
                                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                                        ray_x = xintercept;
                                        ray_y = yintercept;
                                        DrawNicheBackSlice(wx, ytile, true);
                                        break;
                                    }
                                }
                        }
                        {
                            int wx_bc = (int)(xintercept >> TILESHIFT);
                            if (wx_bc >= 0 && wx_bc < mapwidth && ytile >= 0 && ytile < mapheight &&
                                tileheight[wx_bc][ytile].special == CELL_BEVEL_CURVE)
                            {
                                long ay_c = (ystep < 0) ? -ystep : ystep;
                                double crdx = (ay_c <= 65536L) ? (double)xtilestep * 65536.0 : (double)xstep;
                                double crdy = (ay_c <= 65536L) ? (double)ystep : (double)ytilestep * 65536.0;
                                long hy_c = (ytilestep == -1) ? (((long)ytile + 1) << TILESHIFT) : ((long)ytile << TILESHIFT);
                                int bc_rc = HandleBevelCurveHit(wx_bc, ytile, xintercept, hy_c, crdx, crdy, (byte)tilehit,
                                                                ray_tx, ray_ty, ray_x, ray_y);
                                if (bc_rc < 0) goto passhoriz;
                                if (bc_rc > 0) break;
                            }
                        }
                        if (opt_edge_control)
                        {
                                int wx = (int)(xintercept >> TILESHIFT);
                                if (wx >= 0 && wx < mapwidth && ytile >= 0 && ytile < mapheight)
                                {
                                    long hy = (ytilestep == -1) ? (((long)ytile + 1) << TILESHIFT) : ((long)ytile << TILESHIFT);
                                    if (IsBevelCell(tileheight[wx][ytile].special))
                                    {
                                        byte bc = BevelPickCorner(wx, ytile, xintercept & 0xffffL,
                                                                  (ytilestep == -1) ? FILLET_SW : FILLET_NW,
                                                                  (ytilestep == -1) ? FILLET_SE : FILLET_NE);
                                        if (bc)
                                        {
                                            if (opt_high_ceil && tileheight[wx][ytile].sp_topz < cur_ceilz)
                                            {
                                                long ay_b = (ystep < 0) ? -ystep : ystep;
                                                double brdx = (ay_b <= 65536L) ? (double)xtilestep * 65536.0 : (double)xstep;
                                                double brdy = (ay_b <= 65536L) ? (double)ystep : (double)ytilestep * 65536.0;
                                                if (!HandleLoweredBevel90(wx, ytile, ray_tx, ray_ty, ray_x, ray_y,
                                                                          xintercept, hy, bc, false, (byte)tilehit, brdx, brdy))
                                                    goto passhoriz;
                                                break;
                                            }
                                            {
                                                long ox, oy;
                                                if (!Bevel90RayTest(wx, ytile, bc, xintercept, hy, &ox, &oy))
                                                    goto passhoriz;
                                            }
                                        }
                                    }
                                    else if (tileheight[wx][ytile].special == CELL_PILLAR)
                                    {
                                        long ox, oy;
                                        if (!PillarRayTest(wx, ytile, xintercept, hy, &ox, &oy))
                                                goto passhoriz;
                                        if (opt_high_ceil && tileheight[wx][ytile].sp_topz < cur_ceilz && tileheight[wx][ytile].sp_topz > cur_floorz)
                                        {
                                            long ay_s = (ystep < 0) ? -ystep : ystep;
                                            double srdx = (ay_s <= 65536L) ? (double)xtilestep * 65536.0 : (double)xstep;
                                            double srdy = (ay_s <= 65536L) ? (double)ystep : (double)ytilestep * 65536.0;
                                            if (!CheckShortSolidTile(wx, ytile, ox, oy, srdx, srdy, false, (byte)tilehit))
                                                goto passhoriz;
                                            break;
                                        }
                                    }
                                }
                        }
                        {
                            int wx_s = (int)(xintercept >> TILESHIFT);
                            if (opt_high_ceil && wx_s >= 0 && wx_s < mapwidth && ytile >= 0 && ytile < mapheight &&
                                tileheight[wx_s][ytile].sp_topz < cur_ceilz && tileheight[wx_s][ytile].sp_topz > cur_floorz)
                            {
                                long ay_s = (ystep < 0) ? -ystep : ystep;
                                double srdx = (ay_s <= 65536L) ? (double)xtilestep * 65536.0 : (double)xstep;
                                double srdy = (ay_s <= 65536L) ? (double)ystep : (double)ytilestep * 65536.0;
                                if (!CheckShortSolidTile(wx_s, ytile, ray_x, ray_y, srdx, srdy, false, (byte)tilehit))
                                    goto passhoriz;
                                break;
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
            if (!am_ray_blocked_col)
            {
                int px_h = (int)(*((word *)&xintercept + 1));
                int py_h = ytile;
                if ((unsigned)px_h < (unsigned)mapwidth && (unsigned)py_h < (unsigned)mapheight)
                {
                    byte pt_h = tilemap[px_h][py_h];
                    if (pt_h & 0x80)
                    {
                        int dn_h = pt_h & 0x7f;
                        if (dn_h < MAXDOORS && doorobjlist[dn_h].action == dr_closed && doorposition[dn_h] == 0 &&
                            (IsPivotDoor(tileheight[px_h][py_h].special) || !doorobjlist[dn_h].vertical))
                        {
                            AM_MarkExploredBits(px_h, py_h, EXP_FEATURE);
                            am_ray_blocked_col = true;
                        }
                        else
                        {
                            AM_MarkExploredBits(px_h, py_h, EXP_FLOOR);
                        }
                    }
                    else if (pt_h == 0 ||
                             tileheight[px_h][py_h].special == CELL_DIAG45 ||
                             tileheight[px_h][py_h].special == CELL_WALL_NICHE)
                    {
                        AM_MarkExploredBits(px_h, py_h, EXP_FLOOR);
                    }
                }
            }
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
    if (out_probe)
        out_probe->half_ok = last_col_half_ok;
}

static boolean CanMergeThreeProbes(const sr_probe_t *pL, const sr_probe_t *pM, const sr_probe_t *pR)
{
    int wh_pred, wh_diff, wh_tol;
    long u_num, u_den, u_pred, u_diff, du;
    int t0, t1, t, plane, open_p;

    if (!pL->mergeable || !pM->mergeable || !pR->mergeable) return false;
    if (pL->side != pM->side || pL->side != pR->side) return false;
    if (pL->step_sign != pM->step_sign || pL->step_sign != pR->step_sign) return false;
    if (pL->plane_coord != pM->plane_coord || pL->plane_coord != pR->plane_coord) return false;
    if (pL->wallpic != pM->wallpic || pL->wallpic != pR->wallpic) return false;
    if (pL->hit_tile != pM->hit_tile || pL->hit_tile != pR->hit_tile) return false;
    if (pL->hit_wtex != pM->hit_wtex || pL->hit_wtex != pR->hit_wtex) return false;
    if (pL->floorz != pM->floorz || pL->floorz != pR->floorz) return false;
    if (pL->ceilz != pM->ceilz || pL->ceilz != pR->ceilz) return false;
    if (pL->ceil_sky != pM->ceil_sky || pL->ceil_sky != pR->ceil_sky) return false;
    if (pL->dark != pM->dark || pL->dark != pR->dark) return false;

    du = pR->u_cont - pL->u_cont;
    if (du < 0L) du = -du;
    if (du > 512L) return false;

    wh_pred = (pL->wh + pR->wh) >> 1;
    wh_diff = pM->wh - wh_pred;
    if (wh_diff < 0) wh_diff = -wh_diff;
    wh_tol = (wh_pred >> 5) + 4;
    if (wh_diff > wh_tol) return false;

    u_den = (long)pL->wh + (long)pR->wh;
    if (u_den <= 0L) return false;
    u_num = pL->u_cont * (long)pL->wh + pR->u_cont * (long)pR->wh;
    u_pred = u_num / u_den;
    u_diff = pM->u_cont - u_pred;
    if (u_diff < 0L) u_diff = -u_diff;
    if (u_diff > 3L) return false;

    /* Verify every wall tile & adjacent open tile along [t0..t1] is homogeneous */
    t0 = (int)((pL->u_cont < pR->u_cont ? pL->u_cont : pR->u_cont) >> 6);
    t1 = (int)((pL->u_cont > pR->u_cont ? pL->u_cont : pR->u_cont) >> 6);
    plane = (int)pL->plane_coord;
    open_p = plane - (int)pL->step_sign;
    if (t0 < 0 || t1 >= ((pL->side == 0) ? mapheight : mapwidth)) return false;
    if (open_p < 0 || open_p >= ((pL->side == 0) ? mapwidth : mapheight)) return false;

    for (t = t0; t <= t1; t++)
    {
        int wx = (pL->side == 0) ? plane : t;
        int wy = (pL->side == 0) ? t : plane;
        int ox = (pL->side == 0) ? open_p : t;
        int oy = (pL->side == 0) ? t : open_p;
        if (tilemap[wx][wy] != pL->hit_tile || walltex_map[wx][wy] != pL->hit_wtex ||
            tileheight[wx][wy].special != CELL_NORMAL)
            return false;
        if (tilemap[ox][oy] != 0 || tileheight[ox][oy].special != CELL_NORMAL ||
            tileheight[ox][oy].floorz != pL->floorz ||
            (opt_high_ceil ? tileheight[ox][oy].ceilz : TILE_UNIT_HEIGHT) != pL->ceilz ||
            (tileheight[ox][oy].flags & (TH_ARCH_CUTOUT | TH_SLOPE_CEIL)))
            return false;
        if (opt_lights && frame_any_near_light && tile_light_cnt[ox][oy] > 0)
            return false;
        if (opt_shadows && frame_any_near_wshadow && wall_shadow_tile[ox][oy])
            return false;
    }
    return true;
}

static void RasterizeMergedWallSpan(int x_L, int x_R, const sr_probe_t *pL, const sr_probe_t *pR)
{
    static const double k_inv_n[9] = {
        0.0, 1.0, 0.5, 0.3333333333, 0.25, 0.2, 0.1666666667, 0.1428571429, 0.125
    };
    int dx = x_R - x_L;
    int col = x_L + 1, x_end = x_R - 1;
    double inv_dx, wL, wR, uwL, uwR, dw, duw, w, uw;
    boolean flip_u = (pL->side == 0) ? (pL->step_sign == -1) : (pL->step_sign != -1);

    if (col > x_end || dx <= 1)
        return;

    inv_dx = 1.0 / (double)dx;
    wL = (double)pL->wh;
    wR = (double)pR->wh;
    uwL = (double)pL->u_cont * wL;
    uwR = (double)pR->u_cont * wR;
    dw = (wR - wL) * inv_dx;
    duw = (uwR - uwL) * inv_dx;
    w = wL + dw;
    uw = uwL + duw;

    cur_floorz = pL->floorz;
    cur_ceilz = pL->ceilz;
    cur_ceil_sky = (pL->ceil_sky != 0);
    col_dark_room = (pL->dark != 0);
    col_dbg_face = (int)pL->dbg_face;
    col_shade_level = -1;
    col_blend_level = 0;
    col_blend_tex = NULL;
    col_exact_hit_active = false;
    col_z_tex_shift = 0;

    while (col <= x_end)
    {
        int rem = x_end - col + 1;
        int n_sub = (rem > 8) ? 8 : rem;
        double w1 = w + (double)n_sub * dw;
        double w_abs_diff = w1 - w;
        if (w_abs_diff < 0.0) w_abs_diff = -w_abs_diff;

        if (n_sub >= 4 && w > 1.0 && w1 > 1.0 && w_abs_diff < w * 0.04)
        {
            double inv_n = k_inv_n[n_sub];
            double u0 = uw / w;
            double u1 = (uw + (double)n_sub * duw) / w1;
            long u_fp = (long)(u0 * 65536.0);
            long du_fp = (long)(((u1 - u0) * inv_n) * 65536.0);
            long wh_fp = (long)(w * 65536.0) + 0x8000L;
            long dwh_fp = (long)(dw * 65536.0);
            int c_end = col + n_sub;
            while (col < c_end)
            {
                int wh_c = (int)(wh_fp >> 16);
                int tc = ((int)(u_fp >> 16)) & 63;
                boolean do_pair = (half_active_now && ((col & 1) == 0) && (col + 1 < c_end));
                if (wh_c <= 0) wh_c = 1;
                if (flip_u) tc = 63 - tc;

                pixx = col;
                wallheight[col] = wh_c;
                col_uncov_top = 0;
                col_uncov_bot = viewheight - 1;
                col_br_cnt = 0;
                cv_active = false;
                cv_run_tiles = 0;
                col_ceil_cnt[col] = 0;
                col_floor_sp_cnt[col] = 0;
                col_clip_cnt[col] = 0;
                col_socc_cnt[col] = 0;
                col_topdoor_wh[col] = 0;
                col_topdoor_y[col] = 0;
                col_botdoor_wh[col] = 0;
                col_botdoor_y[col] = viewheight;
                col_ceil_cap[col] = (short)span_half_h;
                col_floor_cap[col] = (short)span_half_h;

                DrawWallSliceWithUpper(col, pL->floorz, pL->ceilz, wh_c, pL->wallpic,
                                       tc << 6, -1, pL->floorz, 0, viewheight - 1);
                FinalizeColSpan(col);

                if (do_pair)
                {
                    int c2 = col + 1;
                    int yy, k_c;
                    byte *vp = vbuf + col;
                    if (dbg_half_cols)
                    {
                        for (yy = 0; yy < viewheight; yy++, vp += 320)
                            vp[1] = 0x2C;
                    }
                    else
                    {
                        for (yy = 0; yy < viewheight; yy++, vp += 320)
                            vp[1] = vp[0];
                    }
                    wallheight[c2] = wh_c;
                    col_ceil_cnt[c2] = col_ceil_cnt[col];
                    for (k_c = 0; k_c < (int)col_ceil_cnt[col]; k_c++)
                    {
                        col_ceil_y0[c2][k_c] = col_ceil_y0[col][k_c];
                        col_ceil_y1[c2][k_c] = col_ceil_y1[col][k_c];
                        col_ceil_ci[c2][k_c] = col_ceil_ci[col][k_c];
                    }
                    col_floor_sp_cnt[c2] = col_floor_sp_cnt[col];
                    for (k_c = 0; k_c < (int)col_floor_sp_cnt[col]; k_c++)
                    {
                        col_floor_sp_y0[c2][k_c] = col_floor_sp_y0[col][k_c];
                        col_floor_sp_y1[c2][k_c] = col_floor_sp_y1[col][k_c];
                        col_floor_sp_fi[c2][k_c] = col_floor_sp_fi[col][k_c];
                    }
                    col_clip_cnt[c2] = 0;
                    col_socc_cnt[c2] = 0;
                    col_topdoor_wh[c2] = 0;
                    col_topdoor_y[c2] = 0;
                    col_botdoor_wh[c2] = 0;
                    col_botdoor_y[c2] = viewheight;
                    col_ceil_cap[c2] = col_ceil_cap[col];
                    col_floor_cap[c2] = col_floor_cap[col];
                    u_fp += du_fp * 2;
                    wh_fp += dwh_fp * 2;
                    col += 2;
                }
                else
                {
                    u_fp += du_fp;
                    wh_fp += dwh_fp;
                    col++;
                }
            }
            w = w1;
            uw += (double)n_sub * duw;
        }
        else
        {
            int wh_c = (int)(w + 0.5);
            int tc = ((int)((w > 1e-4) ? (uw / w) : (double)pL->u_cont)) & 63;
            boolean do_pair = (half_active_now && ((col & 1) == 0) && (col + 1 <= x_end));
            if (wh_c <= 0) wh_c = 1;
            if (flip_u) tc = 63 - tc;

            pixx = col;
            wallheight[col] = wh_c;
            col_uncov_top = 0;
            col_uncov_bot = viewheight - 1;
            col_br_cnt = 0;
            cv_active = false;
            cv_run_tiles = 0;
            col_ceil_cnt[col] = 0;
            col_floor_sp_cnt[col] = 0;
            col_clip_cnt[col] = 0;
            col_socc_cnt[col] = 0;
            col_topdoor_wh[col] = 0;
            col_topdoor_y[col] = 0;
            col_botdoor_wh[col] = 0;
            col_botdoor_y[col] = viewheight;
            col_ceil_cap[col] = (short)span_half_h;
            col_floor_cap[col] = (short)span_half_h;

            DrawWallSliceWithUpper(col, pL->floorz, pL->ceilz, wh_c, pL->wallpic,
                                   tc << 6, -1, pL->floorz, 0, viewheight - 1);
            FinalizeColSpan(col);

            if (do_pair)
            {
                int c2 = col + 1;
                int yy, k_c;
                byte *vp = vbuf + col;
                if (dbg_half_cols)
                {
                    for (yy = 0; yy < viewheight; yy++, vp += 320)
                        vp[1] = 0x2C;
                }
                else
                {
                    for (yy = 0; yy < viewheight; yy++, vp += 320)
                        vp[1] = vp[0];
                }
                wallheight[c2] = wh_c;
                col_ceil_cnt[c2] = col_ceil_cnt[col];
                for (k_c = 0; k_c < (int)col_ceil_cnt[col]; k_c++)
                {
                    col_ceil_y0[c2][k_c] = col_ceil_y0[col][k_c];
                    col_ceil_y1[c2][k_c] = col_ceil_y1[col][k_c];
                    col_ceil_ci[c2][k_c] = col_ceil_ci[col][k_c];
                }
                col_floor_sp_cnt[c2] = col_floor_sp_cnt[col];
                for (k_c = 0; k_c < (int)col_floor_sp_cnt[col]; k_c++)
                {
                    col_floor_sp_y0[c2][k_c] = col_floor_sp_y0[col][k_c];
                    col_floor_sp_y1[c2][k_c] = col_floor_sp_y1[col][k_c];
                    col_floor_sp_fi[c2][k_c] = col_floor_sp_fi[col][k_c];
                }
                col_clip_cnt[c2] = 0;
                col_socc_cnt[c2] = 0;
                col_topdoor_wh[c2] = 0;
                col_topdoor_y[c2] = 0;
                col_botdoor_wh[c2] = 0;
                col_botdoor_y[c2] = viewheight;
                col_ceil_cap[c2] = col_ceil_cap[col];
                col_floor_cap[c2] = col_floor_cap[col];
                w += dw * 2.0;
                uw += duw * 2.0;
                col += 2;
            }
            else
            {
                w += dw;
                uw += duw;
                col++;
            }
        }
    }

    col_dbg_face = -1;
    col_dark_room = false;

    /* Mark automap wall face along merged span */
    {
        int t0 = (int)((pL->u_cont < pR->u_cont ? pL->u_cont : pR->u_cont) >> 6);
        int t1 = (int)((pL->u_cont > pR->u_cont ? pL->u_cont : pR->u_cont) >> 6);
        int plane = (int)pL->plane_coord;
        int open_p = plane - (int)pL->step_sign;
        byte wbit = (pL->side == 0)
                  ? ((pL->step_sign == -1) ? EXP_E : EXP_W)
                  : ((pL->step_sign == -1) ? EXP_S : EXP_N);
        int t;
        for (t = t0; t <= t1; t++)
        {
            if (pL->side == 0)
            {
                AM_MarkExploredBits(plane, t, wbit);
                AM_MarkExploredBits(open_p, t, EXP_FLOOR);
            }
            else
            {
                AM_MarkExploredBits(t, plane, wbit);
                AM_MarkExploredBits(t, open_p, EXP_FLOOR);
            }
        }
    }
}

static void CopyHalfColFromPrev(int src_col, int dst_col)
{
    int yy, k_c;
    byte *vp = vbuf + src_col;
    if (dbg_half_cols)
    {
        for (yy = 0; yy < viewheight; yy++, vp += 320)
            vp[1] = 0x2C;
    }
    else
    {
        for (yy = 0; yy < viewheight; yy++, vp += 320)
            vp[1] = vp[0];
    }
    wallheight[dst_col] = wallheight[src_col];
    col_ceil_cnt[dst_col] = col_ceil_cnt[src_col];
    for (k_c = 0; k_c < (int)col_ceil_cnt[src_col]; k_c++)
    {
        col_ceil_y0[dst_col][k_c] = col_ceil_y0[src_col][k_c];
        col_ceil_y1[dst_col][k_c] = col_ceil_y1[src_col][k_c];
        col_ceil_ci[dst_col][k_c] = col_ceil_ci[src_col][k_c];
    }
    col_floor_sp_cnt[dst_col] = col_floor_sp_cnt[src_col];
    for (k_c = 0; k_c < (int)col_floor_sp_cnt[src_col]; k_c++)
    {
        col_floor_sp_y0[dst_col][k_c] = col_floor_sp_y0[src_col][k_c];
        col_floor_sp_y1[dst_col][k_c] = col_floor_sp_y1[src_col][k_c];
        col_floor_sp_fi[dst_col][k_c] = col_floor_sp_fi[src_col][k_c];
    }
    col_clip_cnt[dst_col] = 0;
    col_socc_cnt[dst_col] = 0;
    col_topdoor_wh[dst_col] = 0;
    col_topdoor_y[dst_col] = 0;
    col_botdoor_wh[dst_col] = 0;
    col_botdoor_y[dst_col] = viewheight;
    col_ceil_cap[dst_col] = col_ceil_cap[src_col];
    col_floor_cap[dst_col] = col_floor_cap[src_col];
}

static void ProcessSparseInterval(int x_L, int x_R, const sr_probe_t *pL, const sr_probe_t *pR)
{
    int x_M;
    sr_probe_t pM;

    if (x_R - x_L <= 1)
        return;

    if (half_active_now && x_R - x_L == 2 && ((x_L + 1) & 1) == 1 && pL->half_ok)
    {
        CopyHalfColFromPrev(x_L, x_L + 1);
        return;
    }

    if ((x_R - x_L) <= 6 &&
        ((!pL->mergeable && !pR->mergeable) || (half_active_now && !(pL->mergeable && pR->mergeable))))
    {
        int c;
        boolean prev_ok = pL->half_ok;
        for (c = x_L + 1; c < x_R; c++)
        {
            if (half_active_now && ((c & 1) == 1) && prev_ok)
            {
                CopyHalfColFromPrev(c - 1, c);
                prev_ok = false;
                continue;
            }
            TraceAndRenderColumn(c, NULL);
            prev_ok = last_col_half_ok;
        }
        return;
    }

    x_M = (x_L + x_R) >> 1;
    TraceAndRenderColumn(x_M, &pM);

    if (CanMergeThreeProbes(pL, &pM, pR))
    {
        RasterizeMergedWallSpan(x_L, x_M, pL, &pM);
        RasterizeMergedWallSpan(x_M, x_R, &pM, pR);
        return;
    }

    ProcessSparseInterval(x_L, x_M, pL, &pM);
    ProcessSparseInterval(x_M, x_R, &pM, pR);
}

#define SR_COARSE_DIVS 24

static void AsmRefreshRange(int x_lo, int x_hi)
{
    int xs[SR_COARSE_DIVS + 1];
    sr_probe_t probes[SR_COARSE_DIVS + 1];
    int i;

    frame_ceil_cnt = 0;
    frame_floor_cnt = 0;
    span_half_h = horiz_y;
    span_max_ceil_y = -1;
    span_min_ceil_cov_y = span_half_h;
    span_min_floor_y = viewheight;
    span_max_floor_y = span_half_h;
    span_min_floor_bot = viewheight - 1;
    panel_spr_cnt = 0;
    BuildFrameShadows();
    frame_any_near_light = has_near_cam_light;
    frame_any_near_wshadow = (opt_shadows && wall_shadow_cnt > 0) ? 1 : 0;

    if (frame_any_near_light || frame_any_near_wshadow)
        BuildRayAngleLUTs();
    EnsureVaultTileCache();
    UpdateVisAreas();

    if (x_lo > 0 || x_hi < viewwidth - 1)
    {
        for (i = 0; i < viewwidth; i++)
        {
            if (i < x_lo || i > x_hi)
            {
                col_ceil_cnt[i] = 0;
                col_floor_sp_cnt[i] = 0;
                col_clip_cnt[i] = 0;
                col_socc_cnt[i] = 0;
                col_ceil_cap[i] = (short)span_half_h;
                col_floor_cap[i] = (short)span_half_h;
            }
        }
    }

    if (x_hi - x_lo <= SR_COARSE_DIVS + 2)
    {
        boolean prev_ok = false;
        for (i = x_lo; i <= x_hi; i++)
        {
            if (half_active_now && ((i & 1) == 1) && prev_ok && i > x_lo)
            {
                CopyHalfColFromPrev(i - 1, i);
                prev_ok = false;
                continue;
            }
            TraceAndRenderColumn(i, NULL);
            prev_ok = last_col_half_ok;
        }
        sr_cur_probe = NULL;
        col_br_cnt = 0;
        return;
    }

    for (i = 0; i <= SR_COARSE_DIVS; i++)
    {
        xs[i] = x_lo + (i * (x_hi - x_lo)) / SR_COARSE_DIVS;
        TraceAndRenderColumn(xs[i], &probes[i]);
    }

    i = 0;
    while (i < SR_COARSE_DIVS)
    {
        if (i + 2 <= SR_COARSE_DIVS &&
            CanMergeThreeProbes(&probes[i], &probes[i + 1], &probes[i + 2]))
        {
            int j = i + 2;
            int k;
            while (j + 1 <= SR_COARSE_DIVS &&
                   CanMergeThreeProbes(&probes[j - 1], &probes[j], &probes[j + 1]))
                j++;
            for (k = i; k < j; k++)
                RasterizeMergedWallSpan(xs[k], xs[k + 1], &probes[k], &probes[k + 1]);
            i = j;
        }
        else
        {
            ProcessSparseInterval(xs[i], xs[i + 1], &probes[i], &probes[i + 1]);
            i++;
        }
    }
    sr_cur_probe = NULL;
    col_br_cnt = 0;
}

void AsmRefresh()
{
    AsmRefreshRange(0, viewwidth - 1);
}

#define PANO_COLS (MAXVIEWWIDTH * 3 / 2)
#define PANO_H    248
static byte pano_tall_buf[320 * PANO_H];
static byte pano_pix[PANO_COLS * PANO_H];
static int pano_tall_h = 200, pano_extra_top = 0, pano_extra_bot = 0;
static int pano_horiz_override = -1;
static word pano_angle[PANO_COLS];
static short pano_drawn_x[PANO_COLS];
static short pano_wh[PANO_COLS];
static byte pano_socc_cnt[PANO_COLS];
static portalclip_t pano_socc[PANO_COLS][MAX_COL_SOCC];
static byte pano_clip_cnt[PANO_COLS];
static portalclip_t pano_clip[PANO_COLS][MAX_PORTAL_CLIPS];
static int pano_topdoor_wh[PANO_COLS];
static short pano_topdoor_y[PANO_COLS];
static int pano_botdoor_wh[PANO_COLS];
static short pano_botdoor_y[PANO_COLS];
static int pano_first = 0, pano_count = 0, pano_limit = 0;
static int pano_vw = -1, pano_vh = -1;
static long pano_px = -1, pano_py = -1;
static short pano_vz = -1;
static int pano_va = -1;
static int pano_hy = -1;
static int pano_idle_tics = 0;
static boolean pano_dirty_exact = false;
static word pano_turn[MAXVIEWWIDTH];
static long pano_cos[MAXVIEWWIDTH];

static void PanoCalcTallLayout(int hy)
{
    int vh = viewheight;
    int need_t, need_b, et, eb;
    if (hy < 0) hy = 0;
    else if (hy > vh) hy = vh;
    need_t = (hy * 24) / 100 + 2;
    need_b = ((vh - hy) * 24) / 100 + 2;
    et = need_t;
    eb = need_b;
    if (vh + et + eb > PANO_H)
    {
        int avail = PANO_H - vh;
        if (avail < 0) avail = 0;
        et = (avail * need_t) / (need_t + need_b);
        eb = avail - et;
    }
    pano_extra_top = et;
    pano_extra_bot = eb;
    pano_tall_h = vh + et + eb;
}

static void PanoReset(void)
{
    int x;
    if (pano_vw == viewwidth && pano_vh == viewheight)
        return;
    pano_first = pano_count = 0;
    pano_vw = viewwidth;
    pano_vh = viewheight;
    pano_hy = -1;
    pano_limit = (viewwidth * 3) >> 1;
    if (pano_limit > PANO_COLS) pano_limit = PANO_COLS;
    PanoCalcTallLayout(horiz_y);
    for (x = 0; x < viewwidth; x++)
    {
        double ang_rad = (double)pixelangle[x] * (6.2831853071795865 / (double)FINEANGLES);
        double ang = -(double)pixelangle[x] * (65536.0 / (double)FINEANGLES);
        long turn_v = (long)((ang >= 0.0) ? (ang + 0.5) : (ang - 0.5));
        pano_turn[x] = (word)(turn_v & 0xFFFFL);
        pano_cos[x] = (long)(16384.0 * cos(ang_rad) + 0.5);
    }
}

static int PanoSlot(int k)
{
    k += pano_first;
    return (k >= pano_limit) ? (k - pano_limit) : k;
}

static int PanoBeyond(word a, word b)
{
    return (int)(short)(word)(a - b);
}

static word PanoAngleOf(int x)
{
    word base = (word)(((long)(ANGLES - 1 - viewangle) * 65536L) / ANGLES);
    return (word)(base + pano_turn[x]);
}

static void PanoMissing(int *left, int *right)
{
    int l = 0, r = viewwidth;
    if (pano_count > 0)
    {
        word lo = pano_angle[PanoSlot(0)];
        word hi = pano_angle[PanoSlot(pano_count - 1)];
        while (l < viewwidth && PanoBeyond(PanoAngleOf(l), lo) < 0) l++;
        while (r > 0 && PanoBeyond(PanoAngleOf(r - 1), hi) > 0) r--;
    }
    if (!pano_count || l >= r) { pano_first = pano_count = 0; l = r = 0; }
    *left = l;
    *right = r;
}

static int PanoClampWH(int wh)
{
    if (wh < 0) return 0;
    if (wh > 0x7FFFL) return 0x7FFFL;
    return wh;
}

static int PanoScaleWH(int wh_src, long there, long here)
{
    long nw = ((long)wh_src * there + (here >> 1)) / here;
    if (nw < 0) return 0;
    if (nw > 0x7FFFL) return 0x7FFFL;
    return (int)nw;
}

static int PanoScaleY(int y_src, int half_h, int src_half_h, long there, long here)
{
    int y = half_h + (int)(((long)(y_src - src_half_h) * there) / here);
    if (y < 0) return 0;
    if (y > viewheight) return viewheight;
    return y;
}

static void PanoApplySlotOcc(int x, int slot, boolean scale_it, int half_h, int src_half_h, long there, long here)
{
    int k, out = 0, cnt = (int)pano_socc_cnt[slot];
    for (k = 0; k < cnt && out < MAX_COL_SOCC; k++)
    {
        int y0, y1, wh;
        if (scale_it)
        {
            y0 = PanoScaleY(pano_socc[slot][k].ytop, half_h, src_half_h, there, here);
            y1 = PanoScaleY(pano_socc[slot][k].ybot, half_h, src_half_h, there, here);
            wh = PanoScaleWH(pano_socc[slot][k].wh, there, here);
        }
        else
        {
            y0 = (int)pano_socc[slot][k].ytop - pano_extra_top;
            y1 = (int)pano_socc[slot][k].ybot - pano_extra_top;
            if (y0 < 0) y0 = 0;
            if (y1 > viewheight) y1 = viewheight;
            wh = pano_socc[slot][k].wh;
        }
        if (y0 < y1)
        {
            col_socc[x][out].wh = wh;
            col_socc[x][out].ytop = (short)y0;
            col_socc[x][out].ybot = (short)y1;
            out++;
        }
    }
    col_socc_cnt[x] = (byte)out;

    out = 0;
    cnt = (int)pano_clip_cnt[slot];
    for (k = 0; k < cnt && out < MAX_PORTAL_CLIPS; k++)
    {
        int y0, y1, wh;
        if (scale_it)
        {
            y0 = PanoScaleY(pano_clip[slot][k].ytop, half_h, src_half_h, there, here);
            y1 = PanoScaleY(pano_clip[slot][k].ybot, half_h, src_half_h, there, here);
            wh = PanoScaleWH(pano_clip[slot][k].wh, there, here);
        }
        else
        {
            y0 = (int)pano_clip[slot][k].ytop - pano_extra_top;
            y1 = (int)pano_clip[slot][k].ybot - pano_extra_top;
            if (y0 < 0) y0 = 0;
            if (y1 > viewheight) y1 = viewheight;
            wh = pano_clip[slot][k].wh;
        }
        if (y0 < y1)
        {
            col_clip[x][out].wh = wh;
            col_clip[x][out].ytop = (short)y0;
            col_clip[x][out].ybot = (short)y1;
            out++;
        }
    }
    col_clip_cnt[x] = (byte)out;

    if (pano_topdoor_wh[slot] > 0)
    {
        int dy;
        if (scale_it)
        {
            col_topdoor_wh[x] = PanoScaleWH(pano_topdoor_wh[slot], there, here);
            dy = PanoScaleY(pano_topdoor_y[slot], half_h, src_half_h, there, here);
        }
        else
        {
            col_topdoor_wh[x] = pano_topdoor_wh[slot];
            dy = (int)pano_topdoor_y[slot] - pano_extra_top;
            if (dy < 0) dy = 0;
            else if (dy > viewheight) dy = viewheight;
        }
        col_topdoor_y[x] = (short)dy;
    }
    else
    {
        col_topdoor_wh[x] = 0;
        col_topdoor_y[x] = 0;
    }

    if (pano_botdoor_wh[slot] > 0)
    {
        int dy;
        if (scale_it)
        {
            col_botdoor_wh[x] = PanoScaleWH(pano_botdoor_wh[slot], there, here);
            dy = PanoScaleY(pano_botdoor_y[slot], half_h, src_half_h, there, here);
        }
        else
        {
            col_botdoor_wh[x] = pano_botdoor_wh[slot];
            dy = (int)pano_botdoor_y[slot] - pano_extra_top;
            if (dy < 0) dy = 0;
            else if (dy > viewheight) dy = viewheight;
        }
        col_botdoor_y[x] = (short)dy;
    }
    else
    {
        col_botdoor_wh[x] = 0;
        col_botdoor_y[x] = (short)viewheight;
    }
}

static void PanoRestoreOccRange(int x_lo, int x_hi)
{
    int k = 0, x;
    int at, after;
    if (pano_count <= 0 || x_lo >= x_hi) return;
    at = PanoSlot(0);
    after = (pano_count > 1) ? PanoSlot(1) : at;
    for (x = x_lo; x < x_hi; x++)
    {
        word a = PanoAngleOf(x);
        while (k + 1 < pano_count && PanoBeyond(a, pano_angle[at]) > PanoBeyond(pano_angle[after], a))
        {
            k++;
            at = after;
            after = (at + 1 == pano_limit) ? 0 : (at + 1);
        }
        wallheight[x] = pano_wh[at];
        PanoApplySlotOcc(x, at, false, horiz_y, horiz_y + pano_extra_top, 1, 1);
    }
}

static void PanoCaptureRange(int x0, int x1, boolean to_left)
{
    while (x0 < x1)
    {
        int n = x1 - x0;
        int extra, at, i, cur_x0 = x0;
        if (pano_limit <= 0) return;
        extra = pano_count + n - pano_limit;
        if (extra > 0)
        {
            pano_count -= extra;
            if (!to_left) pano_first = PanoSlot(extra);
        }
        if (to_left)
        {
            if (pano_first == 0) pano_first = pano_limit;
            if (n > pano_first) n = pano_first;
            pano_first -= n;
            at = pano_first;
            cur_x0 = x1 - n;
            x1 -= n;
        }
        else
        {
            at = PanoSlot(pano_count);
            if (n > pano_limit - at) n = pano_limit - at;
            x0 += n;
        }
        pano_count += n;
        for (i = 0; i < n; i++)
        {
            int sx = cur_x0 + i;
            int slot = at + i;
            int sc, cc, k;
            byte *src = pano_tall_buf + sx;
            byte *dst = pano_pix + (long)slot * PANO_H;
            byte *scr = vbuf + sx;
            int y;
            pano_angle[slot] = PanoAngleOf(sx);
            pano_drawn_x[slot] = (short)sx;
            pano_wh[slot] = (short)PanoClampWH(wallheight[sx]);
            sc = (int)col_socc_cnt[sx];
            if (sc > MAX_COL_SOCC) sc = MAX_COL_SOCC;
            pano_socc_cnt[slot] = (byte)sc;
            for (k = 0; k < sc; k++)
                pano_socc[slot][k] = col_socc[sx][k];
            cc = (int)col_clip_cnt[sx];
            if (cc > MAX_PORTAL_CLIPS) cc = MAX_PORTAL_CLIPS;
            pano_clip_cnt[slot] = (byte)cc;
            for (k = 0; k < cc; k++)
                pano_clip[slot][k] = col_clip[sx][k];
            pano_topdoor_wh[slot] = PanoClampWH(col_topdoor_wh[sx]);
            pano_topdoor_y[slot] = col_topdoor_y[sx];
            pano_botdoor_wh[slot] = PanoClampWH(col_botdoor_wh[sx]);
            pano_botdoor_y[slot] = col_botdoor_y[sx];
            for (y = 0; y < pano_tall_h; y++, src += 320)
                dst[y] = *src;
            for (y = 0; y < viewheight; y++, scr += 320)
                *scr = dst[y + pano_extra_top];
        }
    }
}

static void PanoShowRange(int x_lo, int x_hi)
{
    int k = 0, x;
    int at = PanoSlot(0);
    int after = (pano_count > 1) ? PanoSlot(1) : at;
    int half_h = horiz_y;
    int src_half_h = half_h + pano_extra_top;

    for (x = x_lo; x < x_hi; x++)
    {
        word a = PanoAngleOf(x);
        const byte *from;
        byte *to;
        long here = pano_cos[x], there;
        int y;

        while (k + 1 < pano_count && PanoBeyond(a, pano_angle[at]) > PanoBeyond(pano_angle[after], a))
        {
            k++;
            at = after;
            after = (at + 1 == pano_limit) ? 0 : (at + 1);
        }
        from = pano_pix + (long)at * PANO_H;
        to = vbuf + x;
        there = pano_cos[pano_drawn_x[at]];
        if (pano_drawn_x[at] == x || here == there)
        {
            const byte *f = from + pano_extra_top;
            wallheight[x] = pano_wh[at];
            PanoApplySlotOcc(x, at, false, half_h, src_half_h, there, here);
            for (y = 0; y < viewheight; y++, to += 320)
                *to = f[y];
        }
        else
        {
            long step_fp = (here << 16) / there;
            long src_fp, src_fp0;
            byte *col_ptr;
            int y_bot_lim, y_top_lim;
            wallheight[x] = (short)PanoScaleWH(pano_wh[at], there, here);
            PanoApplySlotOcc(x, at, true, half_h, src_half_h, there, here);
            y_bot_lim = viewheight;
            src_fp0 = ((long)src_half_h << 16) + (step_fp >> 1);
            if (step_fp > 0x10000L)
            {
                long rem = ((long)pano_tall_h << 16) - 1 - src_fp0;
                if (rem < 0)
                    y_bot_lim = half_h;
                else
                {
                    y_bot_lim = half_h + (int)(rem / step_fp) + 1;
                    if (y_bot_lim > viewheight) y_bot_lim = viewheight;
                }
            }
            src_fp = src_fp0;
            col_ptr = to + half_h * 320;
            for (y = half_h; y < y_bot_lim; y++, col_ptr += 320)
            {
                *col_ptr = from[src_fp >> 16];
                src_fp += step_fp;
            }
            if (y_bot_lim < viewheight)
            {
                byte c = from[pano_tall_h - 1];
                for (y = y_bot_lim; y < viewheight; y++, col_ptr += 320)
                    *col_ptr = c;
            }
            y_top_lim = 0;
            src_fp0 = ((long)src_half_h << 16) - (step_fp >> 1);
            if (step_fp > 0x10000L)
            {
                if (src_fp0 < 0)
                    y_top_lim = half_h;
                else
                {
                    y_top_lim = half_h - 1 - (int)(src_fp0 / step_fp);
                    if (y_top_lim < 0) y_top_lim = 0;
                }
            }
            src_fp = src_fp0;
            col_ptr = to + (half_h - 1) * 320;
            for (y = half_h - 1; y >= y_top_lim; y--, col_ptr -= 320)
            {
                *col_ptr = from[src_fp >> 16];
                src_fp -= step_fp;
            }
            if (y_top_lim > 0)
            {
                byte c = from[0];
                for (y = y_top_lim - 1; y >= 0; y--, col_ptr -= 320)
                    *col_ptr = c;
            }
        }
        if (dbg_pano_cols)
        {
            if ((x == x_lo && x_lo > 0) || (x == x_hi - 1 && x_hi < viewwidth))
            {
                byte *dp = vbuf + x;
                for (y = 0; y < viewheight; y++, dp += 320)
                    *dp = 0x6C;
            }
            else
            {
                int band = (viewheight >= 16) ? 5 : 2;
                byte *dp = vbuf + x;
                for (y = 0; y < band; y++, dp += 320)
                    *dp = 0x6C;
                dp = vbuf + (viewheight - band) * 320 + x;
                for (y = viewheight - band; y < viewheight; y++, dp += 320)
                    *dp = 0x6C;
            }
        }
    }
}

static boolean PanoAnyDoorMoving(void)
{
    int i;
    for (i = 0; i < MAXDOORS; i++)
    {
        if (doorobjlist[i].ticcount && doorobjlist[i].action != dr_open && doorobjlist[i].action != dr_closed)
            return true;
    }
    return false;
}

static int wr_x_lo = 0, wr_x_hi = -1;
void WallRefresh (void);

static void WallRefreshRange (int x_lo, int x_hi)
{
        wr_x_lo = x_lo;
        wr_x_hi = x_hi;
        WallRefresh ();
        wr_x_lo = 0;
        wr_x_hi = -1;
}

static void UpdateHorizY (void);

/*===========================================================================
 * Cave Voxel Space (NovaLogic-style dual-layer heightfield floor + ceiling)
 *=========================================================================*/
#define CAVE_HM_SIZE    64
#define CAVE_HM_MASK    63
#define CAVE_HM_AREA    (CAVE_HM_SIZE * CAVE_HM_SIZE)

static boolean cave_lut_built = false;
static byte cave_h_floor[CAVE_HM_AREA];
static byte cave_h_ceil[CAVE_HM_AREA];
static signed char cave_sh_floor[CAVE_HM_AREA];
static signed char cave_sh_ceil[CAVE_HM_AREA];
static byte cave_max_f_16[16 * 16];
static byte cave_max_c_16[16 * 16];
static byte cave_edge_fade[MAPSIZE][MAPSIZE];
static byte cave_ceil_fade[MAPSIZE][MAPSIZE];
static int  cave_edge_map = -1;
static int  cave_edge_vault = -1;
static boolean cave_edge_arc = false;
static boolean cave_edge_high_ceil = false;
static int  cave_edge_floor_mode = -1;

static boolean CaveIsRotDoor(int tx, int ty)
{
        byte sp = tileheight[tx][ty].special;
        return (sp == CELL_DOOR_SWING || sp == CELL_DOOR_REVOLVE || sp == CELL_DOOR_PIVOT);
}

static boolean CaveIsVaultCeilTile(int tx, int ty)
{
        byte sp = tileheight[tx][ty].special;
        byte fl = tileheight[tx][ty].flags;
        return ((fl & (TH_ARCH_CUTOUT | TH_SLOPE_CEIL | TH_SKY)) != 0) ||
               (sp == CELL_GROIN_VAULT || sp == CELL_ARCHWAY ||
                sp == CELL_FULL90 || sp == CELL_FILL90 || sp == CELL_FILL180) ||
               (opt_vault && opt_arc && opt_high_ceil && opt_floor_mode != 0 &&
                !(fl & TH_NO_VAULT) && vault_mask_cache[tx][ty] != 0);
}

static boolean CaveIsCeilEdgeTrigger(int nx, int ny, short ref_cz)
{
        byte nt;
        if ((unsigned)nx >= (unsigned)mapwidth || (unsigned)ny >= (unsigned)mapheight)
                return false;
        nt = tilemap[nx][ny];
        if (nt & 0x80)
                return true;
        if (nt != 0)
                return false;
        if (CaveIsVaultCeilTile(nx, ny))
                return true;
        if (tileheight[nx][ny].ceilz > ref_cz)
                return true;
        return false;
}

static boolean CaveIsCarvedWallSpec(byte sp)
{
        return (sp == CELL_QUARTERCOL || sp == CELL_CONCAVE32 ||
                sp == CELL_BEVEL90 || sp == CELL_BEVEL50 || sp == CELL_BEVEL_CURVE ||
                sp == CELL_FILL90 || sp == CELL_FULL90 || sp == CELL_FILL180 ||
                sp == CELL_DIAG45 || sp == CELL_WALL_NICHE || sp == CELL_PILLAR);
}

static boolean CaveIsEdgeTrigger(int nx, int ny, short ref_fz, boolean ref_is_slope)
{
        byte nt, nsp;
        if ((unsigned)nx >= (unsigned)mapwidth || (unsigned)ny >= (unsigned)mapheight)
                return false;
        nt = tilemap[nx][ny];
        if (nt & 0x80)
                return CaveIsRotDoor(nx, ny);
        if (nt != 0)
        {
                if (!CaveIsCarvedWallSpec(tileheight[nx][ny].special))
                        return false;
        }
        nsp = tileheight[nx][ny].special;
        if (nsp == CELL_TRAPDOOR || nsp == CELL_STAIRS ||
            nsp == CELL_STAIR1_4 || nsp == CELL_STAIR_STEEP32 ||
            nsp == CELL_STAIR_8 || nsp == CELL_STAIR_CURVE ||
            nsp == CELL_STAIR_SQ_CURVE || nsp == CELL_PANEL)
                return true;
        if (ref_is_slope && nsp == CELL_SLOPE)
                return false;
        if (tileheight[nx][ny].floorz < ref_fz)
                return true;
        return false;
}

static void EnsureCaveEdgeFadeCache(void)
{
        int cur_map = gamestate.episode * 10 + mapon;
        int tx, ty;
        if (cave_edge_map == cur_map &&
            cave_edge_vault == opt_vault &&
            cave_edge_arc == opt_arc &&
            cave_edge_high_ceil == opt_high_ceil &&
            cave_edge_floor_mode == opt_floor_mode)
                return;
        for (ty = 0; ty < mapheight; ty++)
        {
                for (tx = 0; tx < mapwidth; tx++)
                {
                        byte m = 0;
                        byte mc = 0;
                        byte t = tilemap[tx][ty];
                        byte sp = tileheight[tx][ty].special;
                        if (t == 0 || ((t & 0x80) && !CaveIsRotDoor(tx, ty)) ||
                            ((t != 0 && !(t & 0x80)) && CaveIsCarvedWallSpec(sp)))
                        {
                                short fz = tileheight[tx][ty].floorz;
                                boolean is_sl = (sp == CELL_SLOPE);
                                if (CaveIsEdgeTrigger(tx - 1, ty, fz, is_sl)) m |= 0x01;
                                if (CaveIsEdgeTrigger(tx + 1, ty, fz, is_sl)) m |= 0x02;
                                if (CaveIsEdgeTrigger(tx, ty - 1, fz, is_sl)) m |= 0x04;
                                if (CaveIsEdgeTrigger(tx, ty + 1, fz, is_sl)) m |= 0x08;
                                if (CaveIsEdgeTrigger(tx - 1, ty - 1, fz, is_sl)) m |= 0x10;
                                if (CaveIsEdgeTrigger(tx + 1, ty - 1, fz, is_sl)) m |= 0x20;
                                if (CaveIsEdgeTrigger(tx - 1, ty + 1, fz, is_sl)) m |= 0x40;
                                if (CaveIsEdgeTrigger(tx + 1, ty + 1, fz, is_sl)) m |= 0x80;
                                if (is_sl)
                                {
                                        int sdir = (tileheight[tx][ty].flags >> 1) & 3;
                                        if (sdir == 0 || sdir == 2)
                                        {
                                                if (tx > 0 && tilemap[tx - 1][ty] == 0 &&
                                                    tileheight[tx - 1][ty].special != CELL_SLOPE &&
                                                    tileheight[tx - 1][ty].floorz <= fz)
                                                        m |= 0x01;
                                                if (tx + 1 < mapwidth && tilemap[tx + 1][ty] == 0 &&
                                                    tileheight[tx + 1][ty].special != CELL_SLOPE &&
                                                    tileheight[tx + 1][ty].floorz <= fz)
                                                        m |= 0x02;
                                        }
                                        else
                                        {
                                                if (ty > 0 && tilemap[tx][ty - 1] == 0 &&
                                                    tileheight[tx][ty - 1].special != CELL_SLOPE &&
                                                    tileheight[tx][ty - 1].floorz <= fz)
                                                        m |= 0x04;
                                                if (ty + 1 < mapheight && tilemap[tx][ty + 1] == 0 &&
                                                    tileheight[tx][ty + 1].special != CELL_SLOPE &&
                                                    tileheight[tx][ty + 1].floorz <= fz)
                                                        m |= 0x08;
                                        }
                                }
                        }
                        if (t == 0 && sp == CELL_NORMAL && !CaveIsVaultCeilTile(tx, ty))
                        {
                                short cz = tileheight[tx][ty].ceilz;
                                if (CaveIsCeilEdgeTrigger(tx - 1, ty, cz)) mc |= 0x01;
                                if (CaveIsCeilEdgeTrigger(tx + 1, ty, cz)) mc |= 0x02;
                                if (CaveIsCeilEdgeTrigger(tx, ty - 1, cz)) mc |= 0x04;
                                if (CaveIsCeilEdgeTrigger(tx, ty + 1, cz)) mc |= 0x08;
                                if (CaveIsCeilEdgeTrigger(tx - 1, ty - 1, cz)) mc |= 0x10;
                                if (CaveIsCeilEdgeTrigger(tx + 1, ty - 1, cz)) mc |= 0x20;
                                if (CaveIsCeilEdgeTrigger(tx - 1, ty + 1, cz)) mc |= 0x40;
                                if (CaveIsCeilEdgeTrigger(tx + 1, ty + 1, cz)) mc |= 0x80;
                        }
                        cave_edge_fade[tx][ty] = m;
                        cave_ceil_fade[tx][ty] = mc;
                }
        }
        cave_edge_map = cur_map;
        cave_edge_vault = opt_vault;
        cave_edge_arc = opt_arc;
        cave_edge_high_ceil = opt_high_ceil;
        cave_edge_floor_mode = opt_floor_mode;
}

static double CaveHash01(int ix, int iy, int period, int seed)
{
        unsigned long h;
        ix &= (period - 1);
        iy &= (period - 1);
        h = (unsigned long)(ix * 374761393L + iy * 668265263L + seed * 1442695041L);
        h = (h ^ (h >> 13)) * 1274126177UL;
        h = h ^ (h >> 16);
        return (double)(h & 0xFFFFUL) / 65535.0;
}

static double CaveSmoothNoise(int u, int v, int period, int seed)
{
        double fx = ((double)u * (double)period) / (double)CAVE_HM_SIZE;
        double fy = ((double)v * (double)period) / (double)CAVE_HM_SIZE;
        int x0 = (int)fx;
        int y0 = (int)fy;
        double tx = fx - (double)x0;
        double ty = fy - (double)y0;
        double sx = tx * tx * (3.0 - 2.0 * tx);
        double sy = ty * ty * (3.0 - 2.0 * ty);
        double n00 = CaveHash01(x0,     y0,     period, seed);
        double n10 = CaveHash01(x0 + 1, y0,     period, seed);
        double n01 = CaveHash01(x0,     y0 + 1, period, seed);
        double n11 = CaveHash01(x0 + 1, y0 + 1, period, seed);
        double nx0 = n00 + (n10 - n00) * sx;
        double nx1 = n01 + (n11 - n01) * sx;
        return nx0 + (nx1 - nx0) * sy;
}

static void BuildCaveVoxelLUT(void)
{
        static const short stalag_cx[12] = {  8, 22, 37, 51, 14, 44, 58, 29,  4, 34, 18, 53 };
        static const short stalag_cy[12] = { 10, 26, 12, 22, 46, 40, 52, 56, 32, 34,  4,  8 };
        static const short stalag_r[12]  = {  9, 10,  8,  9, 11,  8,  9,  7,  8, 10,  7,  8 };
        static const short stalag_a[12]  = { 175, 195, 145, 165, 200, 155, 170, 130, 150, 185, 120, 140 };

        static const short stalac_cx[14] = { 16, 40, 56,  6, 28, 48, 12, 36, 54, 24,  2, 42, 20, 60 };
        static const short stalac_cy[14] = { 18,  8, 30, 50, 38, 58, 28, 48, 14,  6, 12, 26, 58, 44 };
        static const short stalac_r[14]  = {  9,  8, 10,  8,  9, 10,  7,  8,  9,  7,  8,  9,  8,  7 };
        static const short stalac_a[14]  = { 190, 160, 205, 155, 180, 195, 135, 165, 175, 140, 150, 185, 160, 130 };

        int u, v, i, bx, by;

        if (cave_lut_built)
                return;

        for (v = 0; v < CAVE_HM_SIZE; v++)
        {
                for (u = 0; u < CAVE_HM_SIZE; u++)
                {
                        int idx = (v << 6) | u;
                        double base_f = 0.52 * CaveSmoothNoise(u, v, 8, 11) +
                                        0.30 * CaveSmoothNoise(u, v, 16, 29) +
                                        0.18 * CaveSmoothNoise(u, v, 32, 47);
                        double base_c = 0.52 * CaveSmoothNoise(u, v, 8, 83) +
                                        0.30 * CaveSmoothNoise(u, v, 16, 107) +
                                        0.18 * CaveSmoothNoise(u, v, 32, 131);
                        double hf = base_f * 92.0;
                        double hc = base_c * 96.0;
                        double jagged_f = 0.78 + 0.44 * CaveSmoothNoise(u, v, 32, 173);
                        double jagged_c = 0.78 + 0.44 * CaveSmoothNoise(u, v, 32, 211);

                        for (i = 0; i < 12; i++)
                        {
                                int dx = u - (int)stalag_cx[i];
                                int dy = v - (int)stalag_cy[i];
                                int rad = (int)stalag_r[i];
                                double d, t, pk;
                                if (dx > 32) dx -= 64; else if (dx < -32) dx += 64;
                                if (dy > 32) dy -= 64; else if (dy < -32) dy += 64;
                                if (dx > rad || dx < -rad || dy > rad || dy < -rad)
                                        continue;
                                d = sqrt((double)(dx * dx + dy * dy));
                                if (d < (double)rad)
                                {
                                        double comb;
                                        t = 1.0 - d / (double)rad;
                                        pk = (double)stalag_a[i] * t * sqrt(t) * jagged_f;
                                        comb = hf * 0.35 + pk;
                                        if (comb > hf) hf = comb;
                                }
                        }

                        for (i = 0; i < 14; i++)
                        {
                                int dx = u - (int)stalac_cx[i];
                                int dy = v - (int)stalac_cy[i];
                                int rad = (int)stalac_r[i];
                                double d, t, pk;
                                if (dx > 32) dx -= 64; else if (dx < -32) dx += 64;
                                if (dy > 32) dy -= 64; else if (dy < -32) dy += 64;
                                if (dx > rad || dx < -rad || dy > rad || dy < -rad)
                                        continue;
                                d = sqrt((double)(dx * dx + dy * dy));
                                if (d < (double)rad)
                                {
                                        t = 1.0 - d / (double)rad;
                                        pk = (double)stalac_a[i] * t * t * jagged_c;
                                        {
                                                double comb = hc * 0.35 + pk;
                                                if (comb > hc) hc = comb;
                                        }
                                }
                        }

                        if (hf < 0.0) hf = 0.0; else if (hf > 255.0) hf = 255.0;
                        if (hc < 0.0) hc = 0.0; else if (hc > 255.0) hc = 255.0;
                        cave_h_floor[idx] = (byte)(hf + 0.5);
                        cave_h_ceil[idx]  = (byte)(hc + 0.5);
                }
        }

        /* Baked directional slope shading + cavity AO (-2 brighter .. +4 darker) */
        for (v = 0; v < CAVE_HM_SIZE; v++)
        {
                int vp = ((v + 1) & CAVE_HM_MASK) << 6;
                int vm = ((v - 1) & CAVE_HM_MASK) << 6;
                int vc = v << 6;
                for (u = 0; u < CAVE_HM_SIZE; u++)
                {
                        int up = (u + 1) & CAVE_HM_MASK;
                        int um = (u - 1) & CAVE_HM_MASK;
                        int idx = vc | u;
                        int dfx = (int)cave_h_floor[vc | up] - (int)cave_h_floor[vc | um];
                        int dfy = (int)cave_h_floor[vp | u]  - (int)cave_h_floor[vm | u];
                        int dcx = (int)cave_h_ceil[vc | up]  - (int)cave_h_ceil[vc | um];
                        int dcy = (int)cave_h_ceil[vp | u]   - (int)cave_h_ceil[vm | u];
                        int avg_f = ((int)cave_h_floor[vc | up] + (int)cave_h_floor[vc | um] +
                                     (int)cave_h_floor[vp | u]  + (int)cave_h_floor[vm | u]) >> 2;
                        int avg_c = ((int)cave_h_ceil[vc | up]  + (int)cave_h_ceil[vc | um] +
                                     (int)cave_h_ceil[vp | u]   + (int)cave_h_ceil[vm | u]) >> 2;
                        int sf = ((dfx + dfy) / 28) + ((avg_f - (int)cave_h_floor[idx]) / 12);
                        int sc = ((dcx + dcy) / 28) + ((avg_c - (int)cave_h_ceil[idx]) / 12) + 1;
                        if (sf < -2) sf = -2; else if (sf > 4) sf = 4;
                        if (sc < -1) sc = -1; else if (sc > 4) sc = 4;
                        cave_sh_floor[idx] = (signed char)sf;
                        cave_sh_ceil[idx]  = (signed char)sc;
                }
        }

        /* 16x16 max mipmap (4x4 texel blocks) */
        for (by = 0; by < 16; by++)
        {
                for (bx = 0; bx < 16; bx++)
                {
                        byte mf = 0, mc = 0;
                        int dy, dx;
                        for (dy = 0; dy < 4; dy++)
                        {
                                int row = ((by << 2) + dy) << 6;
                                for (dx = 0; dx < 4; dx++)
                                {
                                        int id = row | ((bx << 2) + dx);
                                        if (cave_h_floor[id] > mf) mf = cave_h_floor[id];
                                        if (cave_h_ceil[id] > mc)  mc = cave_h_ceil[id];
                                }
                        }
                        cave_max_f_16[(by << 4) | bx] = mf;
                        cave_max_c_16[(by << 4) | bx] = mc;
                }
        }

        cave_lut_built = true;
}

static void CaveWriteColSpan(int x, int y0, int y1_excl, int wh, byte base_col,
                             int base_shade, boolean is_dark, int orig_socc_cnt)
{
        byte *lut_top = is_dark ? dark_wall_shade_lut[base_shade] : wall_shade_lut[base_shade];
        int bot_s = (base_shade < 7) ? (base_shade + 1) : 7;
        byte *lut_bot = is_dark ? dark_wall_shade_lut[bot_s] : wall_shade_lut[bot_s];
        byte c_top = lut_top[base_col];
        byte c_bot = lut_bot[base_col];
        int seg_a[16], seg_b[16];
        int scnt = 1, k, i, s;

        if (y0 >= y1_excl)
                return;

        if (orig_socc_cnt == 0)
        {
                int span = y1_excl - y0;
                byte *vp = vbuf + y0 * 320 + x;
                if (span >= 4)
                {
                        int split = span >> 1;
                        for (i = 0; i < split; i++, vp += 320)
                                *vp = c_top;
                        for (; i < span; i++, vp += 320)
                                *vp = c_bot;
                }
                else
                {
                        for (i = 0; i < span; i++, vp += 320)
                                *vp = c_top;
                }
                return;
        }

        seg_a[0] = y0;
        seg_b[0] = y1_excl;
        for (k = 0; k < orig_socc_cnt && scnt > 0; k++)
        {
                int oy0, oy1;
                if (col_socc[x][k].wh <= wh)
                        continue;
                oy0 = (int)col_socc[x][k].ytop;
                oy1 = (int)col_socc[x][k].ybot;
                for (i = 0; i < scnt; )
                {
                        int a = seg_a[i], b = seg_b[i];
                        if (oy1 <= a || oy0 >= b) { i++; continue; }
                        if (oy0 <= a && oy1 >= b)
                        {
                                seg_a[i] = seg_a[scnt - 1];
                                seg_b[i] = seg_b[scnt - 1];
                                scnt--;
                                continue;
                        }
                        if (oy0 <= a) { seg_a[i] = oy1; i++; }
                        else if (oy1 >= b) { seg_b[i] = oy0; i++; }
                        else
                        {
                                seg_b[i] = oy0;
                                if (scnt < 16)
                                {
                                        seg_a[scnt] = oy1;
                                        seg_b[scnt] = b;
                                        scnt++;
                                }
                                i++;
                        }
                }
        }
        for (s = 0; s < scnt; s++)
        {
                int a = seg_a[s], b = seg_b[s];
                byte *vp = vbuf + a * 320 + x;
                int y;
                for (y = a; y < b; y++, vp += 320)
                        *vp = c_top;
        }
}

static boolean CaveEvalPlatEdge(int tx, int ty, long wx, long wy, short base_fz,
                                short *out_fz, int *out_d_edge, word *out_pic, boolean *out_on_rim)
{
        byte sp = tileheight[tx][ty].special;
        byte pf = plat_fillet[tx][ty];
        byte pb = plat_bevel[tx][ty];
        long rx, ry;
        boolean hit = false;

        *out_fz = base_fz;
        *out_d_edge = 16;
        *out_pic = 0;
        *out_on_rim = false;

        if (!opt_edge_control || (pf == 0 && pb == 0))
                return false;

        rx = wx - ((long)tx << TILESHIFT);
        ry = wy - ((long)ty << TILESHIFT);

        if (pf != 0)
        {
                boolean is_full = (sp == CELL_FULL90 || sp == CELL_STAIR_CURVE);
                byte fc = 0;
                long cx = 32768L, cy = 32768L, r8 = 128L;
                long dx8, dy8, d2, r2, r_hi;

                if (is_full)
                {
                        if (pf & FILLET_NW)      { fc = FILLET_NW; cx = 65536L; cy = 65536L; }
                        else if (pf & FILLET_NE) { fc = FILLET_NE; cx = 0L;     cy = 65536L; }
                        else if (pf & FILLET_SW) { fc = FILLET_SW; cx = 65536L; cy = 0L; }
                        else if (pf & FILLET_SE) { fc = FILLET_SE; cx = 0L;     cy = 0L; }
                        r8 = 256L;
                }
                else
                {
                        if (rx < 32768L && ry < 32768L && (pf & FILLET_NW))       fc = FILLET_NW;
                        else if (rx >= 32768L && ry < 32768L && (pf & FILLET_NE)) fc = FILLET_NE;
                        else if (rx < 32768L && ry >= 32768L && (pf & FILLET_SW)) fc = FILLET_SW;
                        else if (rx >= 32768L && ry >= 32768L && (pf & FILLET_SE)) fc = FILLET_SE;
                }

                if (fc != 0)
                {
                        dx8 = (rx - cx) >> 8;
                        dy8 = (ry - cy) >> 8;
                        d2 = dx8 * dx8 + dy8 * dy8;
                        r2 = r8 * r8;
                        r_hi = r8 + 64L;
                        hit = true;
                        if (d2 > r2)
                        {
                                int hx = tx + ((fc == FILLET_NE || fc == FILLET_SE) ? 1 : -1);
                                int vy = ty + ((fc == FILLET_SW || fc == FILLET_SE) ? 1 : -1);
                                short rim_fz = base_fz;
                                word rim_pic = 0;
                                boolean found = false;
                                if (d2 < r_hi * r_hi)
                                {
                                        long dist8 = (long)isqrt64((unsigned __int64)d2);
                                        int de = (int)((dist8 - r8) >> 2);
                                        if (de < 0) de = 0;
                                        if (de < 16) *out_d_edge = de;
                                }
                                if ((unsigned)hx < (unsigned)mapwidth && tilemap[hx][ty] == 0 &&
                                    tileheight[hx][ty].floorz > base_fz)
                                {
                                        rim_fz = tileheight[hx][ty].floorz;
                                        rim_pic = tile_floor_pic[(ty << mapshift) + hx];
                                        found = true;
                                }
                                if ((unsigned)vy < (unsigned)mapheight && tilemap[tx][vy] == 0 &&
                                    tileheight[tx][vy].floorz > base_fz)
                                {
                                        if (!found || tileheight[tx][vy].floorz < rim_fz)
                                        {
                                                rim_fz = tileheight[tx][vy].floorz;
                                                rim_pic = tile_floor_pic[(vy << mapshift) + tx];
                                        }
                                        found = true;
                                }
                                if (found)
                                {
                                        *out_fz = rim_fz;
                                        *out_pic = rim_pic;
                                        *out_on_rim = true;
                                }
                        }
                }
        }

        if (pb != 0)
        {
                long q = (sp == CELL_BEVEL50) ? 32768L : 16384L;
                int c;
                for (c = 0; c < 4; c++)
                {
                        byte bc = (byte)(1 << c);
                        long s;
                        if (!(pb & bc))
                                continue;
                        if (bc == FILLET_NW)      s = rx + ry - q;
                        else if (bc == FILLET_NE) s = (65536L - rx) + ry - q;
                        else if (bc == FILLET_SW) s = rx + (65536L - ry) - q;
                        else                      s = (65536L - rx) + (65536L - ry) - q;
                        if (s < 0)
                        {
                                int hx = tx + ((bc == FILLET_NE || bc == FILLET_SE) ? 1 : -1);
                                int vy = ty + ((bc == FILLET_SW || bc == FILLET_SE) ? 1 : -1);
                                short lo_fz = base_fz;
                                word lo_pic = 0;
                                boolean found = false;
                                hit = true;
                                if ((unsigned)hx < (unsigned)mapwidth && tilemap[hx][ty] == 0 &&
                                    tileheight[hx][ty].floorz < base_fz)
                                {
                                        lo_fz = tileheight[hx][ty].floorz;
                                        lo_pic = tile_floor_pic[(ty << mapshift) + hx];
                                        found = true;
                                }
                                if ((unsigned)vy < (unsigned)mapheight && tilemap[tx][vy] == 0 &&
                                    tileheight[tx][vy].floorz < base_fz)
                                {
                                        if (!found || tileheight[tx][vy].floorz > lo_fz)
                                        {
                                                lo_fz = tileheight[tx][vy].floorz;
                                                lo_pic = tile_floor_pic[(vy << mapshift) + tx];
                                        }
                                        found = true;
                                }
                                if (found)
                                {
                                        *out_fz = lo_fz;
                                        *out_pic = lo_pic;
                                        *out_on_rim = true;
                                }
                        }
                        else if (s < 23170L)
                        {
                                int de = (int)((s * 181L) >> 18);
                                if (de < *out_d_edge) *out_d_edge = de;
                                hit = true;
                        }
                }
        }

        return hit;
}

static void RenderCaveVoxelPass(int x_lo, int x_hi)
{
        int x, max_hf, max_hc, hn_half;
        int vh = viewheight;
        int hy = horiz_y;

        if (opt_cave_voxel <= 0)
                return;

        if (!cave_lut_built)
                BuildCaveVoxelLUT();
        if (!wall_shade_built)
                BuildWallShadeLUT();
        if (!ray_angle_luts_built || ray_cosp_vw != viewwidth || ray_cosp_sc != scale)
                BuildRayAngleLUTs();
        if (wh_lut_hn != heightnumerator)
                BuildWhLUT();
        EnsureVaultTileCache();
        EnsureCaveEdgeFadeCache();

        if (x_lo < 0) x_lo = 0;
        if (x_hi >= viewwidth) x_hi = viewwidth - 1;
        if (x_lo > x_hi)
                return;

        max_hf = (opt_cave_voxel >= 2) ? 30 : 14;
        max_hc = (opt_cave_voxel >= 2) ? 36 : 16;
        hn_half = (int)(heightnumerator >> 1);

        for (x = x_lo; x <= x_hi; )
        {
                int angl = midangle + pixelangle[x];
                long inv_cp, kx, ky;
                int d9_wall, d9_max, d9, dd9;
                int y_floor_lim = vh;
                int y_ceil_lim = 0;
                int prev_tx = -1, prev_ty = -1;
                short prev_fz = 0;
                word last_floor_pic = 0;
                boolean have_floor_pic = false;
                boolean crossed_edge = false;
                int orig_socc_cnt = (int)col_socc_cnt[x];
                int orig_clip_cnt = (int)col_clip_cnt[x];
                boolean do_pair = (half_active_now && (x + 1 <= x_hi) &&
                                   orig_socc_cnt == 0 && orig_clip_cnt == 0 &&
                                   col_topdoor_wh[x] == 0 && col_botdoor_wh[x] == 0);

                while (angl < 0) angl += FINEANGLES;
                while (angl >= FINEANGLES) angl -= FINEANGLES;

                inv_cp = ray_inv_cosp_fp[x];
                kx = (ray_cos_fp[angl] * inv_cp) >> 12;
                ky = -((ray_sin_fp[angl] * inv_cp) >> 12);

                d9_wall = (wallheight[x] > 0) ? (hn_half / wallheight[x]) : CAVE_MAX_D9;
                d9_max = (d9_wall < CAVE_MAX_D9) ? d9_wall : CAVE_MAX_D9;

                d9 = 16;
                while (d9 < d9_max && y_floor_lim > y_ceil_lim)
                {
                        long wx = viewx + ((d9 * kx) >> 3);
                        long wy = viewy + ((d9 * ky) >> 3);
                        int tx = (int)(wx >> TILESHIFT);
                        int ty = (int)(wy >> TILESHIFT);
                        int ta, hu, hv, hidx, tu, tv, wh, fog_s, pc;
                        int yc_lo, yc_hi;
                        long atten, atten_f, atten_c;
                        short fz, cz;
                        byte t, sp, fl, ef, ef_c;
                        boolean is_dark, allow_floor, allow_ceil, has_vault_ceil, is_p2_spec;
                        boolean has_plat_edge = false, plat_on_rim = false;
                        int plat_d_edge = 16;
                        word plat_pic = 0;
                        int hf, hc;

                        if (d9 < 160)      dd9 = 2;
                        else if (d9 < 320) dd9 = 4;
                        else if (d9 < 576) dd9 = 8;
                        else               dd9 = 16;

                        if ((unsigned)tx >= (unsigned)mapwidth || (unsigned)ty >= (unsigned)mapheight)
                                break;

                        wh = (d9 < 4096) ? wh_lut[d9] : (hn_half / d9);
                        if (wh < 1) wh = 1;

                        t = tilemap[tx][ty];
                        sp = tileheight[tx][ty].special;
                        fl = tileheight[tx][ty].flags;
                        if ((sp == CELL_SLOPE || (t == 0 && (plat_fillet[tx][ty] || plat_bevel[tx][ty]))) &&
                            d9 < 320 && dd9 > 2)
                                dd9 = 2;
                        if (t != 0)
                        {
                                if (t & 0x80)
                                {
                                        int dn = t & 0x7f;
                                        boolean is_rot_d = CaveIsRotDoor(tx, ty);
                                        if (is_rot_d)
                                        {
                                                if (dn < MAXDOORS && doorobjlist[dn].action != dr_closed)
                                                {
                                                        short dfz = tileheight[tx][ty].floorz;
                                                        short dcz = opt_high_ceil ? tileheight[tx][ty].ceilz : TILE_UNIT_HEIGHT;
                                                        if (dfz < cur_viewz)
                                                        {
                                                                int yf_d = hy - (int)(((long)(dfz - cur_viewz) * (long)wh) >> 8);
                                                                if (yf_d < y_ceil_lim) yf_d = y_ceil_lim;
                                                                if (yf_d < y_floor_lim) y_floor_lim = yf_d;
                                                        }
                                                        if (dcz > cur_viewz)
                                                        {
                                                                int yc_d = hy - (int)(((long)(dcz - cur_viewz) * (long)wh) >> 8);
                                                                if (yc_d >= y_floor_lim) yc_d = y_floor_lim - 1;
                                                                if (yc_d >= y_ceil_lim) y_ceil_lim = yc_d + 1;
                                                        }
                                                        prev_tx = tx;
                                                        prev_ty = ty;
                                                        prev_fz = dfz;
                                                        crossed_edge = true;
                                                        d9 += dd9;
                                                        continue;
                                                }
                                                break;
                                        }
                                        /* Non-rotating sliding door: allow rocky floor through threshold, skip ceiling */
                                }
                                else if (!CaveIsCarvedWallSpec(sp))
                                {
                                        break;
                                }
                        }

                        fz = (sp == CELL_SLOPE)
                             ? GetPointTileFloorZ(tx, ty, wx, wy)
                             : ((t != 0 && !(t & 0x80) && sp != CELL_WALL_NICHE && prev_tx >= 0)
                                ? prev_fz
                                : tileheight[tx][ty].floorz);
                        if (t == 0 && (plat_fillet[tx][ty] || plat_bevel[tx][ty]))
                        {
                                has_plat_edge = CaveEvalPlatEdge(tx, ty, wx, wy, fz,
                                                                 &fz, &plat_d_edge, &plat_pic, &plat_on_rim);
                                if (has_plat_edge && plat_d_edge < 16)
                                        crossed_edge = true;
                        }
                        cz = opt_high_ceil ? tileheight[tx][ty].ceilz : TILE_UNIT_HEIGHT;

                        /* Clamp floor horizon on elevation transitions so rocks never hang over risers or pit rims */
                        if (prev_tx >= 0 && (tx != prev_tx || ty != prev_ty || (sp != CELL_SLOPE && fz != prev_fz)))
                        {
                                if (fz < prev_fz - 8 && prev_fz < cur_viewz)
                                {
                                        int y_lip = hy - (int)(((long)(prev_fz - cur_viewz) * (long)wh) >> 8);
                                        if (y_lip < y_ceil_lim) y_lip = y_ceil_lim;
                                        if (y_lip < y_floor_lim) y_floor_lim = y_lip;
                                        crossed_edge = true;
                                }
                                else if (fz > prev_fz + 8 && (fz < cur_viewz || sp == CELL_SLOPE))
                                {
                                        int y_top_riser = hy - (int)(((long)(fz - cur_viewz) * (long)wh) >> 8);
                                        if (y_top_riser < y_ceil_lim) y_top_riser = y_ceil_lim;
                                        if (y_top_riser < y_floor_lim) y_floor_lim = y_top_riser;
                                        crossed_edge = true;
                                }
                        }

                        allow_floor = ((t & 0x80) != 0)
                                      ? (!CaveIsRotDoor(tx, ty))
                                      : ((sp == CELL_BRIDGE)
                                         ? (cur_viewz <= tileheight[tx][ty].sp_topz)
                                         : ((sp == CELL_STAIR_CURVE)
                                            ? (plat_on_rim && fz > tileheight[tx][ty].floorz)
                                            : (sp == CELL_NORMAL || sp == CELL_ARCHWAY || sp == CELL_GROIN_VAULT ||
                                               sp == CELL_SLOPE || sp == CELL_FULL90 || sp == CELL_FILL90 ||
                                               sp == CELL_FILL180 || sp == CELL_BEVEL90 || sp == CELL_BEVEL50 ||
                                               sp == CELL_BEVEL_CURVE || sp == CELL_DIAG45 || sp == CELL_WALL_NICHE ||
                                               sp == CELL_NICCHIA || sp == CELL_PILLAR ||
                                               sp == CELL_OPEN_PILLAR || sp == CELL_QUARTERCOL || sp == CELL_CONCAVE32 ||
                                               sp == CELL_QUARTERBOX || sp == CELL_SMALLBOX || sp == CELL_FLOOR_SPRITE)));
                        is_p2_spec = (sp == CELL_OPEN_PILLAR || sp == CELL_QUARTERCOL || sp == CELL_CONCAVE32 ||
                                      sp == CELL_QUARTERBOX || sp == CELL_SMALLBOX || sp == CELL_FLOOR_SPRITE ||
                                      sp == CELL_BRIDGE || sp == CELL_PILLAR ||
                                      (t == 0 && (plat_fillet[tx][ty] != 0 || plat_bevel[tx][ty] != 0)) ||
                                      (t != 0 && !(t & 0x80)));
                        has_vault_ceil = CaveIsVaultCeilTile(tx, ty);
                        allow_ceil = (t == 0) && (sp == CELL_NORMAL) && !has_vault_ceil;
                        (void)fl;

                        /* Clamp floor/ceil horizons when passing over/under skipped cells (bridge top/stairs/trapdoor) */
                        if (!allow_floor)
                        {
                                short skip_fz = (sp == CELL_STAIR_CURVE)
                                                ? GetPointTileFloorZ(tx, ty, wx, wy)
                                                : fz;
                                if (sp == CELL_BRIDGE && cur_viewz > tileheight[tx][ty].sp_topz)
                                        skip_fz = tileheight[tx][ty].sp_topz;
                                if (skip_fz < cur_viewz)
                                {
                                        int y_sf = hy - (int)(((long)(skip_fz - cur_viewz) * (long)wh) >> 8);
                                        if (y_sf < y_ceil_lim) y_sf = y_ceil_lim;
                                        if (y_sf < y_floor_lim) y_floor_lim = y_sf;
                                }
                                crossed_edge = true;
                        }

                        if (allow_floor || allow_ceil)
                        {
                                word fpic;
                                ta = (ty << mapshift) + tx;
                                is_dark = IsCellDark(tx, ty);
                                fpic = (plat_on_rim && plat_pic != 0) ? plat_pic : tile_floor_pic[ta];
                                if (t == 0 || fpic != 0)
                                {
                                        last_floor_pic = fpic;
                                        have_floor_pic = true;
                                }
                                else if (have_floor_pic)
                                {
                                        fpic = last_floor_pic;
                                }

                                hu = (int)((wx >> 11) & CAVE_HM_MASK);
                                hv = (int)((wy >> 11) & CAVE_HM_MASK);
                                hidx = (hv << 6) | hu;
                                tu = (int)((wx >> 10) & 63);
                                tv = (int)((wy >> 10) & 63);

                                atten = (d9 > CAVE_FADE_D9)
                                        ? (((long)(CAVE_MAX_D9 - d9) << 8) / (long)(CAVE_MAX_D9 - CAVE_FADE_D9))
                                        : 256L;
                                if (d9 < 32)
                                        atten = (atten * (long)(d9 - 12)) / 20L;
                                if (atten < 0L) atten = 0L;

                                atten_f = atten;
                                atten_c = atten;

                                ef = plat_on_rim ? 0 : cave_edge_fade[tx][ty];
                                if ((ef || plat_d_edge < 16) && atten_f > 0L)
                                {
                                        int d_edge = plat_d_edge;
                                        if ((ef & 0x01) && tu < d_edge)        d_edge = tu;
                                        if ((ef & 0x02) && (63 - tu) < d_edge) d_edge = 63 - tu;
                                        if ((ef & 0x04) && tv < d_edge)        d_edge = tv;
                                        if ((ef & 0x08) && (63 - tv) < d_edge) d_edge = 63 - tv;
                                        if (ef & 0xF0)
                                        {
                                                int dm;
                                                if (ef & 0x10) { dm = (tu > tv) ? tu : tv; if (dm < d_edge) d_edge = dm; }
                                                if (ef & 0x20) { dm = ((63 - tu) > tv) ? (63 - tu) : tv; if (dm < d_edge) d_edge = dm; }
                                                if (ef & 0x40) { dm = (tu > (63 - tv)) ? tu : (63 - tv); if (dm < d_edge) d_edge = dm; }
                                                if (ef & 0x80) { dm = ((63 - tu) > (63 - tv)) ? (63 - tu) : (63 - tv); if (dm < d_edge) d_edge = dm; }
                                        }
                                        if (d_edge < 16)
                                                atten_f = (atten_f * (long)d_edge) >> 4;
                                }

                                ef_c = allow_ceil ? cave_ceil_fade[tx][ty] : 0;
                                if (ef_c && atten_c > 0L)
                                {
                                        int d_edge_c = 32;
                                        if ((ef_c & 0x01) && tu < d_edge_c)        d_edge_c = tu;
                                        if ((ef_c & 0x02) && (63 - tu) < d_edge_c) d_edge_c = 63 - tu;
                                        if ((ef_c & 0x04) && tv < d_edge_c)        d_edge_c = tv;
                                        if ((ef_c & 0x08) && (63 - tv) < d_edge_c) d_edge_c = 63 - tv;
                                        if (ef_c & 0xF0)
                                        {
                                                int dm;
                                                if (ef_c & 0x10) { dm = (tu > tv) ? tu : tv; if (dm < d_edge_c) d_edge_c = dm; }
                                                if (ef_c & 0x20) { dm = ((63 - tu) > tv) ? (63 - tu) : tv; if (dm < d_edge_c) d_edge_c = dm; }
                                                if (ef_c & 0x40) { dm = (tu > (63 - tv)) ? tu : (63 - tv); if (dm < d_edge_c) d_edge_c = dm; }
                                                if (ef_c & 0x80) { dm = ((63 - tu) > (63 - tv)) ? (63 - tu) : (63 - tv); if (dm < d_edge_c) d_edge_c = dm; }
                                        }
                                        if (d_edge_c < 32)
                                                atten_c = (atten_c * (long)d_edge_c) >> 5;
                                }

                                if (d9 >= 320 && sp != CELL_SLOPE && !has_plat_edge)
                                {
                                        int bidx = ((hv >> 2) << 4) | (hu >> 2);
                                        int mf = allow_floor ? (int)(((long)cave_max_f_16[bidx] * (long)max_hf * atten_f) >> 16) : 0;
                                        int mc = allow_ceil  ? (int)(((long)cave_max_c_16[bidx] * (long)max_hc * atten_c) >> 16) : 0;
                                        int yf_max = (allow_floor && fz < cur_viewz) ? (hy - (int)(((long)(fz + mf - cur_viewz) * (long)wh) >> 8)) : vh;
                                        int yc_max = (allow_ceil  && cz > cur_viewz) ? (hy - (int)(((long)(cz - mc - cur_viewz) * (long)wh) >> 8)) : -1;
                                        if (yf_max >= y_floor_lim && yc_max < y_ceil_lim)
                                        {
                                                prev_tx = tx;
                                                prev_ty = ty;
                                                prev_fz = fz;
                                                d9 += 16;
                                                continue;
                                        }
                                }

                                yc_lo = 0;
                                yc_hi = vh;
                                if (col_topdoor_wh[x] > wh && col_topdoor_y[x] > yc_lo)
                                        yc_lo = col_topdoor_y[x];
                                if (col_botdoor_wh[x] > wh && col_botdoor_y[x] < yc_hi)
                                        yc_hi = col_botdoor_y[x];
                                for (pc = 0; pc < orig_clip_cnt; pc++)
                                {
                                        if (col_clip[x][pc].wh > wh)
                                        {
                                                if (col_clip[x][pc].ytop > yc_lo)
                                                        yc_lo = col_clip[x][pc].ytop;
                                                if (col_clip[x][pc].ybot < yc_hi)
                                                        yc_hi = col_clip[x][pc].ybot;
                                        }
                                }

                                fog_s = CalcFogShadeLevel(wh);
                                if (fog_s < 0) fog_s = 0;

                                /* Floor & stalagmites */
                                if (allow_floor && (fz < cur_viewz || sp == CELL_SLOPE))
                                {
                                        int y_f;
                                        hf = (int)(((long)cave_h_floor[hidx] * (long)max_hf * atten_f) >> 16);
                                        y_f = hy - (int)(((long)(fz + hf - cur_viewz) * (long)wh) >> 8);
                                        if (y_f < y_floor_lim)
                                        {
                                                int ys = (y_f < y_ceil_lim) ? y_ceil_lim : y_f;
                                                if (hf > 0 || sp == CELL_SLOPE)
                                                {
                                                        int ds = (ys < yc_lo) ? yc_lo : ys;
                                                        int de = (y_floor_lim > yc_hi) ? yc_hi : y_floor_lim;
                                                        if (ds < de)
                                                        {
                                                                int sh = fog_s + (int)cave_sh_floor[hidx];
                                                                byte col;
                                                                if (sh < 0) sh = 0; else if (sh > 7) sh = 7;
                                                                if (opt_notex)
                                                                        col = 0x15;
                                                                else
                                                                        col = Pages[((long)fpic << 12) + (tu << 6) + tv];
                                                                CaveWriteColSpan(x, ds, de, wh, col, sh, is_dark, orig_socc_cnt);
                                                                if (!is_p2_spec && hf >= 10 && d9 <= 512 && col_socc_cnt[x] < MAX_COL_SOCC)
                                                                        PushColSolidOcc(x, wh, ds, de);
                                                        }
                                                }
                                                y_floor_lim = ys;
                                        }
                                }

                                /* Ceiling & stalactites */
                                if (allow_ceil && cz > cur_viewz)
                                {
                                        int y_c;
                                        hc = (int)(((long)cave_h_ceil[hidx] * (long)max_hc * atten_c) >> 16);
                                        y_c = hy - (int)(((long)(cz - hc - cur_viewz) * (long)wh) >> 8);
                                        if (y_c >= y_ceil_lim)
                                        {
                                                int ye = (y_c >= y_floor_lim) ? (y_floor_lim - 1) : y_c;
                                                if (hc > 0)
                                                {
                                                        int ds = (y_ceil_lim < yc_lo) ? yc_lo : y_ceil_lim;
                                                        int de = ((ye + 1) > yc_hi) ? yc_hi : (ye + 1);
                                                        if (ds < de)
                                                        {
                                                                int sh = fog_s + (int)cave_sh_ceil[hidx];
                                                                byte col;
                                                                if (sh < 0) sh = 0; else if (sh > 7) sh = 7;
                                                                if (opt_notex)
                                                                        col = 0x13;
                                                                else
                                                                        col = Pages[((long)tile_ceil_pic[ta] << 12) + (tu << 6) + tv];
                                                                CaveWriteColSpan(x, ds, de, wh, col, sh, is_dark, orig_socc_cnt);
                                                                if (hc >= 12 && d9 <= 512 && col_socc_cnt[x] < MAX_COL_SOCC)
                                                                        PushColSolidOcc(x, wh, ds, de);
                                                        }
                                                }
                                                y_ceil_lim = ye + 1;
                                        }
                                }
                        }

                        prev_tx = tx;
                        prev_ty = ty;
                        prev_fz = fz;
                        d9 += dd9;
                }

                if (do_pair && !crossed_edge)
                {
                        int yy;
                        byte *vp = vbuf + x;
                        for (yy = 0; yy < y_ceil_lim; yy++, vp += 320)
                                vp[1] = vp[0];
                        vp = vbuf + y_floor_lim * 320 + x;
                        for (yy = y_floor_lim; yy < vh; yy++, vp += 320)
                                vp[1] = vp[0];
                        x += 2;
                }
                else
                {
                        x++;
                }
        }
}

static void RenderPanoSlice (int x_lo, int x_hi)
{
        byte *saved_vbuf = vbuf;
        int saved_vh = viewheight;
        int saved_sofs = screenofs;
        int target_hy = horiz_y + pano_extra_top;
        vbuf = pano_tall_buf;
        screenofs = 0;
        viewheight = pano_tall_h;
        pano_horiz_override = target_hy;
        UpdateHorizY ();
        if (!opt_floors)
                VGAClearScreen ();
        WallRefreshRange (x_lo, x_hi);
        pano_horiz_override = -1;
        viewheight = saved_vh;
        screenofs = saved_sofs;
        vbuf = saved_vbuf;
        UpdateHorizY ();
}

static void UpdateHorizY (void)
{
        if (pano_horiz_override >= 0)
                horiz_y = pano_horiz_override;
        else
                horiz_y = (viewheight >> 1) + player_pitch + cam_auto_pitch;
        if (horiz_y < 8) horiz_y = 8;
        else if (horiz_y > viewheight - 8) horiz_y = viewheight - 8;
}

static void Automap_SweepExplored2D (void)
{
        int pix;
        if (!player)
                return;
        if ((unsigned)focaltx < (unsigned)mapwidth && (unsigned)focalty < (unsigned)mapheight)
        {
                explored[focaltx][focalty] |= EXP_FLOOR;
                if (tileheight[focaltx][focalty].special != CELL_NORMAL)
                        explored[focaltx][focalty] |= EXP_FEATURE;
        }
        if ((unsigned)player->tilex < (unsigned)mapwidth && (unsigned)player->tiley < (unsigned)mapheight)
        {
                explored[player->tilex][player->tiley] |= EXP_FLOOR;
                if (tileheight[player->tilex][player->tiley].special != CELL_NORMAL)
                        explored[player->tilex][player->tiley] |= EXP_FEATURE;
        }

        for (pix = 0; pix < viewwidth; pix += 2)
        {
                short angl = midangle + pixelangle[pix];
                long r_xstep, r_ystep, r_xint, r_yint;
                int r_xstep_t, r_ystep_t, r_xtile, r_ytile;
                longword r_xpart, r_ypart;
                int ray_tx = focaltx, ray_ty = focalty;
                long ay_r;
                double rdx, rdy;
                int steps;
                short am_viewz = (cam_blend > 0) ? cam_eye_z : player_eye_z;
                short am_floorz = 0, am_ceilz = TILE_UNIT_HEIGHT;
                int am_ytop = 0, am_ybot = viewheight - 1;
                if ((unsigned)focaltx < (unsigned)mapwidth && (unsigned)focalty < (unsigned)mapheight &&
                    (tilemap[focaltx][focalty] == 0 || (tilemap[focaltx][focalty] & 0x80)))
                {
                        am_floorz = GetPointTileFloorZ(focaltx, focalty, viewx, viewy);
                        am_ceilz = GetPointTileCeilZ(focaltx, focalty, viewx, viewy);
                }
                else if ((unsigned)viewtx < (unsigned)mapwidth && (unsigned)viewty < (unsigned)mapheight)
                {
                        fixed ex_a = (cam_blend > 0) ? cam_eye_x : player->x;
                        fixed ey_a = (cam_blend > 0) ? cam_eye_y : player->y;
                        am_floorz = GetPointTileFloorZ(viewtx, viewty, ex_a, ey_a);
                        am_ceilz = GetPointTileCeilZ(viewtx, viewty, ex_a, ey_a);
                }

                while (angl < 0) angl += FINEANGLES;
                while (angl >= FINEANGLES) angl -= FINEANGLES;

                if (angl < 900)
                {
                        r_xstep_t = 1; r_ystep_t = -1;
                        r_xstep = finetangent[900 - 1 - angl]; r_ystep = -finetangent[angl];
                        r_xpart = xpartialup; r_ypart = ypartialdown;
                }
                else if (angl < 1800)
                {
                        r_xstep_t = -1; r_ystep_t = -1;
                        r_xstep = -finetangent[angl - 900]; r_ystep = -finetangent[1800 - 1 - angl];
                        r_xpart = xpartialdown; r_ypart = ypartialdown;
                }
                else if (angl < 2700)
                {
                        r_xstep_t = -1; r_ystep_t = 1;
                        r_xstep = -finetangent[2700 - 1 - angl]; r_ystep = finetangent[angl - 1800];
                        r_xpart = xpartialdown; r_ypart = ypartialup;
                }
                else
                {
                        r_xstep_t = 1; r_ystep_t = 1;
                        r_xstep = finetangent[angl - 2700]; r_ystep = finetangent[3600 - 1 - angl];
                        r_xpart = xpartialup; r_ypart = ypartialup;
                }

                ay_r = (r_ystep < 0) ? -r_ystep : r_ystep;
                rdx = (ay_r <= 65536L) ? (double)r_xstep_t * 65536.0 : (double)r_xstep;
                rdy = (ay_r <= 65536L) ? (double)r_ystep : (double)r_ystep_t * 65536.0;

                if ((unsigned)focaltx < (unsigned)mapwidth && (unsigned)focalty < (unsigned)mapheight)
                {
                        byte ft = tilemap[focaltx][focalty];
                        byte fsp = tileheight[focaltx][focalty].special;
                        if (ft != 0 && !(ft & 0x80) && fsp == CELL_DIAG45)
                        {
                                long ox, oy; int tc;
                                if (Diag45RayTestDir(focaltx, focalty, tilefillet[focaltx][focalty],
                                                     viewx, viewy, rdx, rdy, &ox, &oy, &tc))
                                {
                                        explored[focaltx][focalty] |= (EXP_FLOOR | EXP_FEATURE);
                                        continue;
                                }
                        }
                }

                r_yint = FixedMul(r_ystep, r_xpart) + viewy;
                r_xtile = focaltx + r_xstep_t;
                r_xint = FixedMul(r_xstep, r_ypart) + viewx;
                r_ytile = focalty + r_ystep_t;

                for (steps = 0; steps < 128; steps++)
                {
                        int y_cur = (int)(r_yint >> TILESHIFT);
                        int x_cur = (int)(r_xint >> TILESHIFT);
                        boolean step_vert = (r_xstep_t > 0) ? (r_xtile <= x_cur) : (r_xtile >= x_cur);
                        int tx = step_vert ? r_xtile : x_cur;
                        int ty = step_vert ? y_cur : r_ytile;
                        long bnd_x = step_vert ? ((r_xstep_t == -1) ? ((long)(r_xtile + 1) << TILESHIFT) : ((long)r_xtile << TILESHIFT)) : r_xint;
                        long bnd_y = step_vert ? r_yint : ((r_ystep_t == -1) ? ((long)(r_ytile + 1) << TILESHIFT) : ((long)r_ytile << TILESHIFT));
                        byte t, sp;
                        byte face_bit = step_vert ? ((r_xstep_t > 0) ? EXP_W : EXP_E) : ((r_ystep_t > 0) ? EXP_N : EXP_S);

                        if ((unsigned)tx >= (unsigned)mapwidth || (unsigned)ty >= (unsigned)mapheight)
                                break;

                        t = tilemap[tx][ty];
                        sp = tileheight[tx][ty].special;

                        if (t & 0x80)
                        {
                                int dn = t & ~0x80;
                                if (dn < MAXDOORS && doorposition[dn] == 0 && doorobjlist[dn].action == dr_closed)
                                {
                                        explored[tx][ty] |= EXP_FEATURE;
                                        if (IsPivotDoor(sp) || doorobjlist[dn].vertical == step_vert)
                                                break;
                                        // Crossed perpendicular into closed sliding door cell; stop if ray reaches midplane
                                        break;
                                }
                                if (sp == CELL_DOOR_SWING || sp == CELL_DOOR_PIVOT)
                                {
                                        long ox, oy; int tu; boolean uvs;
                                        if (DoorSingleLeafRayTestDir(tx, ty, dn, bnd_x, bnd_y, rdx, rdy, &ox, &oy, &tu, &uvs))
                                        {
                                                explored[tx][ty] |= EXP_FEATURE;
                                                break;
                                        }
                                }
                                explored[tx][ty] |= (EXP_FEATURE | EXP_FLOOR);
                        }
                        else if (t != 0 && t != 64)
                        {
                                boolean full_h = (!opt_high_ceil ||
                                                  ((tileheight[tx][ty].sp_topz >= tileheight[tx][ty].ceilz ||
                                                    tileheight[tx][ty].sp_topz <= tileheight[tx][ty].floorz) &&
                                                   (tileheight[tx][ty].sp_topz >= am_viewz ||
                                                    tileheight[tx][ty].sp_topz <= tileheight[tx][ty].floorz)));
                                if (sp == CELL_DIAG45)
                                {
                                        boolean open_ent = step_vert ? IsDiag45EnterOpenVert(tx, ty, r_xstep_t)
                                                                     : IsDiag45EnterOpenHoriz(tx, ty, r_ystep_t);
                                        if (!open_ent)
                                        {
                                                explored[tx][ty] |= face_bit;
                                                break;
                                        }
                                        if (tileheight[tx][ty].floorz >= am_viewz)
                                        {
                                                explored[tx][ty] |= (byte)(EXP_FEATURE | face_bit);
                                                break;
                                        }
                                        explored[tx][ty] |= EXP_FLOOR;
                                        {
                                                long ox, oy; int tc;
                                                if (Diag45RayTestDir(tx, ty, tilefillet[tx][ty], bnd_x, bnd_y, rdx, rdy, &ox, &oy, &tc))
                                                {
                                                        explored[tx][ty] |= EXP_FEATURE;
                                                        break;
                                                }
                                        }
                                }
                                else if (sp == CELL_WALL_NICHE)
                                {
                                        boolean open_ent = (step_vert ? IsNicheEnterOpenVert(tx, ty, r_xstep_t)
                                                                      : IsNicheEnterOpenHoriz(tx, ty, r_ystep_t)) ||
                                                           IsNicheLateralCross(ray_tx, ray_ty, tx, ty, bnd_x, bnd_y);
                                        if (!open_ent)
                                        {
                                                explored[tx][ty] |= face_bit;
                                                break;
                                        }
                                        if (tileheight[tx][ty].floorz >= am_viewz)
                                        {
                                                explored[tx][ty] |= (byte)(EXP_FEATURE | face_bit);
                                                break;
                                        }
                                        explored[tx][ty] |= EXP_FLOOR;
                                        if (step_vert)
                                        {
                                                if (IsNicheEnterOpenVert(tx, ty, r_xstep_t))
                                                {
                                                        long ybuf = r_yint + (r_ystep >> 1);
                                                        if (*((word *)&ybuf + 1) == *((word *)&r_yint + 1))
                                                        {
                                                                explored[tx][ty] |= EXP_FEATURE;
                                                                break;
                                                        }
                                                }
                                                else
                                                {
                                                        long hx, hy;
                                                        if (NicheLateralBackHit(tx, ty, true, bnd_x, bnd_y, r_xstep, r_ystep, r_xstep_t, r_ystep_t, &hx, &hy))
                                                        {
                                                                explored[tx][ty] |= EXP_FEATURE;
                                                                break;
                                                        }
                                                }
                                        }
                                        else
                                        {
                                                if (IsNicheEnterOpenHoriz(tx, ty, r_ystep_t))
                                                {
                                                        long xbuf = r_xint + (r_xstep >> 1);
                                                        if (*((word *)&xbuf + 1) == *((word *)&r_xint + 1))
                                                        {
                                                                explored[tx][ty] |= EXP_FEATURE;
                                                                break;
                                                        }
                                                }
                                                else
                                                {
                                                        long hx, hy;
                                                        if (NicheLateralBackHit(tx, ty, false, bnd_x, bnd_y, r_xstep, r_ystep, r_xstep_t, r_ystep_t, &hx, &hy))
                                                        {
                                                                explored[tx][ty] |= EXP_FEATURE;
                                                                break;
                                                        }
                                                }
                                        }
                                }
                                else if (sp == CELL_PILLAR)
                                {
                                        long ox, oy;
                                        if (PillarRayTest(tx, ty, bnd_x, bnd_y, &ox, &oy))
                                        {
                                                explored[tx][ty] |= EXP_FEATURE;
                                                if (full_h)
                                                        break;
                                        }
                                }
                                else if (sp == CELL_BEVEL_CURVE)
                                {
                                        long ox, oy, ex, ey; int tc, wp, op, bl; boolean iv_b, ia_b;
                                        if (BevelCurveRayTest(tx, ty, bnd_x, bnd_y, rdx, rdy, t, &ox, &oy, &ex, &ey, &tc, &wp, &op, &iv_b, &bl, &ia_b))
                                        {
                                                explored[tx][ty] |= ia_b ? EXP_FEATURE : face_bit;
                                                if (full_h)
                                                        break;
                                        }
                                }
                                else if (opt_edge_control && IsBevelCell(sp))
                                {
                                        long frac = step_vert ? (bnd_y & 0xffffL) : (bnd_x & 0xffffL);
                                        byte bc = step_vert ? BevelPickCorner(tx, ty, frac, (r_xstep_t == -1) ? FILLET_NE : FILLET_NW, (r_xstep_t == -1) ? FILLET_SE : FILLET_SW)
                                                            : BevelPickCorner(tx, ty, frac, (r_ystep_t == -1) ? FILLET_SW : FILLET_NW, (r_ystep_t == -1) ? FILLET_SE : FILLET_NE);
                                        if (bc)
                                        {
                                                long ox, oy;
                                                if (Bevel90RayTest(tx, ty, bc, bnd_x, bnd_y, &ox, &oy))
                                                {
                                                        explored[tx][ty] |= EXP_FEATURE;
                                                        if (full_h)
                                                                break;
                                                }
                                        }
                                        else
                                        {
                                                explored[tx][ty] |= face_bit;
                                                if (full_h)
                                                        break;
                                        }
                                }
                                else
                                {
                                        explored[tx][ty] |= face_bit;
                                        if ((unsigned)ray_tx < (unsigned)mapwidth && (unsigned)ray_ty < (unsigned)mapheight &&
                                            tilemap[ray_tx][ray_ty] == 0 && tilefillet[ray_tx][ray_ty] != 0)
                                                explored[ray_tx][ray_ty] |= EXP_FEATURE;
                                        if (full_h)
                                                break;
                                }
                        }
                        else
                        {
                                short nx_fz = GetPointTileFloorZ(tx, ty, bnd_x, bnd_y);
                                short nx_cz = GetPointTileCeilZ(tx, ty, bnd_x, bnd_y);
                                boolean nx_sky = opt_high_ceil && ((tileheight[tx][ty].flags & TH_SKY) != 0);
                                if (nx_fz != am_floorz || nx_cz != am_ceilz)
                                {
                                        long sv_x = xintercept, sv_y = yintercept;
                                        int wh_a, yb_f, yb_c;
                                        xintercept = bnd_x; yintercept = bnd_y;
                                        wh_a = CalcHeight();
                                        xintercept = sv_x; yintercept = sv_y;
                                        if (wh_a <= 0) wh_a = 800;
                                        if (nx_fz > am_floorz)
                                        {
                                                yb_f = horiz_y - (int)(((long)(nx_fz - am_viewz) * (long)wh_a) / 256L);
                                                if (yb_f - 1 < am_ybot) am_ybot = yb_f - 1;
                                        }
                                        if (nx_cz < am_ceilz && !nx_sky)
                                        {
                                                yb_c = horiz_y - (int)(((long)(nx_cz - am_viewz) * (long)wh_a) / 256L);
                                                if (yb_c > am_ytop) am_ytop = yb_c;
                                        }
                                        am_floorz = nx_fz;
                                        am_ceilz = nx_cz;
                                        if (am_ytop > am_ybot || am_ceilz <= am_floorz || am_floorz >= am_viewz || am_ybot < horiz_y - 1)
                                        {
                                                if (am_floorz >= am_viewz)
                                                        explored[tx][ty] |= (byte)(EXP_FEATURE | face_bit);
                                                break;
                                        }
                                }
                                explored[tx][ty] |= EXP_FLOOR;
                                if (sp != CELL_NORMAL)
                                {
                                        if (sp == CELL_BRIDGE || sp == CELL_TRAPDOOR || sp == CELL_FLOOR_SPRITE ||
                                            sp == CELL_PANEL || sp == CELL_TELEPORT || sp == CELL_SLOPE ||
                                            sp == CELL_FILL90 || sp == CELL_FILL180 || sp == CELL_FULL90 ||
                                            sp == CELL_STAIR1_4 || sp == CELL_STAIR_STEEP32 || sp == CELL_STAIR_8 ||
                                            sp == CELL_STAIR_CURVE || sp == CELL_STAIR_SQ_CURVE)
                                        {
                                                explored[tx][ty] |= EXP_FEATURE;
                                        }
                                        else if (IsOpenSpecialCell(sp))
                                        {
                                                long qx, qy, qex, qey; double qet; int qtc, qbl, qwp, qop;
                                                boolean qv = false, qin = false;
                                                int sv_bl = col_blend_level;
                                                byte *sv_bt = col_blend_tex;
                                                if (QuarterShapeRayTest(tx, ty, bnd_x, bnd_y, rdx, rdy, -1e-6,
                                                                        &qx, &qy, &qex, &qey, &qet, &qtc, &qv, &qbl, &qwp, &qop, &qin))
                                                {
                                                        short q_ebot = am_floorz, q_etop = am_ceilz;
                                                        GetOpenSpecialZSpan(tx, ty, am_floorz, am_ceilz, &q_ebot, &q_etop, NULL);
                                                        if (!qin)
                                                                explored[tx][ty] |= EXP_FEATURE;
                                                        if (q_etop > q_ebot && q_ebot <= am_viewz && q_etop >= am_viewz)
                                                        {
                                                                col_blend_level = sv_bl;
                                                                col_blend_tex = sv_bt;
                                                                break;
                                                        }
                                                }
                                                col_blend_level = sv_bl;
                                                col_blend_tex = sv_bt;
                                        }
                                }
                        }

                        ray_tx = tx;
                        ray_ty = ty;
                        if (step_vert)
                        {
                                r_xtile += r_xstep_t;
                                r_yint += r_ystep;
                        }
                        else
                        {
                                r_ytile += r_ystep_t;
                                r_xint += r_xstep;
                        }
                }
        }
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
        if (!(opt_pano && cam_blend == 0))
        for (k = 1; k <= 8; k++)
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
                if (ok && IsOpenSpecialCell(tileheight[ftx][fty].special) &&
                    !(tileheight[ftx][fty].flags2 & TH2_HANGING))
                {
                        short qtop = opt_high_ceil ? tileheight[ftx][fty].sp_topz : TILE_UNIT_HEIGHT;
                        byte qsp = tileheight[ftx][fty].special;
                        byte qm = tilefillet[ftx][fty];
                        short off_z = (qsp != CELL_BRIDGE && (tileheight[ftx][fty].flags2 & TH2_OFFSET64))
                                      ? TILE_UNIT_HEIGHT
                                      : ((tileheight[ftx][fty].flags2 & TH2_OFFSET32) ? (TILE_UNIT_HEIGHT / 2) : 0);
                        boolean off_ok = (off_z == 0) || (ez >= tileheight[ftx][fty].floorz + off_z - 4);
                        if (off_ok && qtop >= ez - 4 && (qm || qsp == CELL_OPEN_PILLAR || qsp == CELL_PANEL || qsp == CELL_BRIDGE || qsp == CELL_TRAPDOOR))
                        {
                                long x0 = (long)ftx << TILESHIFT, y0 = (long)fty << TILESHIFT;
                                long rx = txp - x0, ry = typ - y0;
                                if (qsp == CELL_TRAPDOOR)
                                {
                                        if (ez >= qtop - 12 && ez <= qtop + 4)
                                        {
                                                long lx0[2], lx1[2], ly0[2], ly1[2];
                                                int tcnt = GetTrapdoorTileBoxes(ftx, fty, lx0, lx1, ly0, ly1);
                                                int ti;
                                                for (ti = 0; ti < tcnt; ti++)
                                                {
                                                        if (txp >= lx0[ti] - 2048L && txp <= lx1[ti] + 2048L &&
                                                            typ >= ly0[ti] - 2048L && typ <= ly1[ti] + 2048L)
                                                        {
                                                                ok = false;
                                                                break;
                                                        }
                                                }
                                        }
                                }
                                else if (qsp == CELL_BRIDGE)
                                {
                                        if (ez >= qtop - 12 && ez <= qtop + 4)
                                        {
                                                if (!qm ||
                                                    ((qm & 0x20) && rx >= 16384L - 2048 && rx <= 49152L + 2048) ||
                                                    ((qm & 0x40) && ry >= 16384L - 2048 && ry <= 49152L + 2048))
                                                        ok = false;
                                        }
                                        if (ok && (tileheight[ftx][fty].flags2 & (TH2_BRIDGE_COL32 | TH2_BRIDGE_COL16)) &&
                                            ez <= qtop - 8)
                                        {
                                                double rlim = (tileheight[ftx][fty].flags2 & TH2_BRIDGE_COL32) ? 18432.0 : 10240.0;
                                                double dx = (double)rx - 32768.0;
                                                double dy = (double)ry - 32768.0;
                                                if (dx * dx + dy * dy <= rlim * rlim)
                                                        ok = false;
                                        }
                                        if (ok && (tileheight[ftx][fty].flags2 & TH2_BRIDGE_SQ32) && ez <= qtop - 8)
                                        {
                                                if (rx >= 32768L - 18432L && rx <= 32768L + 18432L &&
                                                    ry >= 32768L - 18432L && ry <= 32768L + 18432L)
                                                        ok = false;
                                        }
                                        if (ok && (bridge_posts[ftx][fty] & 0x1FF) && ez <= qtop - 8)
                                        {
                                                static const long bpx[9] = { 8192L, 32768L, 57344L, 8192L, 57344L, 8192L, 32768L, 57344L, 32768L };
                                                static const long bpy[9] = { 8192L, 8192L, 8192L, 32768L, 32768L, 57344L, 57344L, 57344L, 32768L };
                                                word bp = bridge_posts[ftx][fty];
                                                int b;
                                                for (b = 0; b < 9; b++)
                                                {
                                                        if (!(bp & (1 << b))) continue;
                                                        if (rx >= bpx[b] - 10240L && rx <= bpx[b] + 10240L &&
                                                            ry >= bpy[b] - 10240L && ry <= bpy[b] + 10240L)
                                                        {
                                                                ok = false;
                                                                break;
                                                        }
                                                }
                                        }
                                }
                                else if (qsp == CELL_OPEN_PILLAR)
                                {
                                        double rlim = (qm == 1) ? 18432.0 : ((qm == 2) ? 10240.0 : 34816.0);
                                        double dx = (double)rx - 32768.0;
                                        double dy = (double)ry - 32768.0;
                                        if (dx * dx + dy * dy <= rlim * rlim)
                                                ok = false;
                                }
                                else if (qsp == CELL_QUARTERBOX && (qm & 0x70))
                                {
                                        double bx0d, bx1d, by0d, by1d;
                                        long bx0, bx1, by0, by1;
                                        CalcQuarterCrossBox(qm, 0.0, 0.0, &bx0d, &bx1d, &by0d, &by1d);
                                        bx0 = (long)bx0d; bx1 = (long)bx1d; by0 = (long)by0d; by1 = (long)by1d;
                                        if (rx >= bx0 - 2048 && rx <= bx1 + 2048 && ry >= by0 - 2048 && ry <= by1 + 2048)
                                                ok = false;
                                }
                                else if (qsp == CELL_SMALLBOX && (qm & 0x10))
                                {
                                        if (rx >= 24576L - 2048 && rx <= 40960L + 2048 && ry >= 24576L - 2048 && ry <= 40960L + 2048)
                                                ok = false;
                                }
                                else if (qsp == CELL_PANEL)
                                {
                                        if (!(tileheight[ftx][fty].flags2 & TH2_PANEL_PASS))
                                        {
                                                static const long pcx[6] = { 32768L, 63488L, 32768L,  2048L, 32768L, 32768L };
                                                static const long pcy[6] = {  2048L, 32768L, 63488L, 32768L, 32768L, 32768L };
                                                static const long phx[6] = { 32768L,  2048L, 32768L,  2048L, 32768L,  2048L };
                                                static const long phy[6] = {  2048L, 32768L,  2048L, 32768L,  2048L, 32768L };
                                                int pm = (qm < 6) ? (int)qm : 0;
                                                if (rx >= pcx[pm] - phx[pm] - 2048L && rx <= pcx[pm] + phx[pm] + 2048L &&
                                                    ry >= pcy[pm] - phy[pm] - 2048L && ry <= pcy[pm] + phy[pm] + 2048L)
                                                        ok = false;
                                        }
                                }
                                else if (qsp != CELL_PANEL)
                                {
                                        int qc;
                                        long side = (qsp == CELL_SMALLBOX) ? 16384L : 32768L;
                                        for (qc = 0; qc < 4; qc++)
                                        {
                                                long qx0, qy0;
                                                if (!(qm & (1 << qc))) continue;
                                                qx0 = (qc == 0 || qc == 2) ? 0 : (65536L - side);
                                                qy0 = (qc == 0 || qc == 1) ? 0 : (65536L - side);
                                                if (rx >= qx0 - 2048 && rx <= qx0 + side + 2048 &&
                                                    ry >= qy0 - 2048 && ry <= qy0 + side + 2048)
                                                {
                                                        if (qsp == CELL_QUARTERBOX || qsp == CELL_SMALLBOX)
                                                        { ok = false; break; }
                                                        else if (qsp == CELL_CONCAVE32)
                                                        {
                                                                double dx = (double)rx - ((qc == 0 || qc == 2) ? 0.0 : 65536.0);
                                                                double dy = (double)ry - ((qc == 0 || qc == 1) ? 0.0 : 65536.0);
                                                                if (dx * dx + dy * dy >= 30720.0 * 30720.0)
                                                                { ok = false; break; }
                                                        }
                                                        else
                                                        {
                                                                double dx = (double)rx - ((qc == 0 || qc == 2) ? 0.0 : 65536.0);
                                                                double dy = (double)ry - ((qc == 0 || qc == 1) ? 0.0 : 65536.0);
                                                                if (dx * dx + dy * dy <= 34816.0 * 34816.0)
                                                                { ok = false; break; }
                                                        }
                                                }
                                        }
                                }
                        }
                }
                if (!ok)
                        break;
                viewx = txp;
                viewy = typ;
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
        if (automap_mode == 3)
        {
                Automap_SweepExplored2D ();
                return;
        }
        {
                boolean moved = (player->x != prev_half_vx || player->y != prev_half_vy);
                boolean turned = (player->angle != prev_half_va);
                prev_half_vx = player->x;
                prev_half_vy = player->y;
                prev_half_va = player->angle;
                if (moved || turned)
                        half_idle_tics = 0;
                else if (half_idle_tics < 100)
                        half_idle_tics += tics;
                half_active_now = (opt_half_cols == 1) ||
                                  (opt_half_cols == 2 && (turned || half_idle_tics < 7)) ||
                                  (opt_half_cols == 3 && (moved || turned || half_idle_tics < 7));
        }
        {
                PROF_SCOPE(PROF_WALLREFRESH);
                EnsurePass2VaultCatalog ();
                EnsurePass2SpecCatalog ();
                AsmRefreshRange (wr_x_lo, (wr_x_hi >= 0) ? wr_x_hi : (viewwidth - 1));
        }
        UpdateFrameVisEffects ();
        DrawTexturedFloor ();
        if (opt_cave_voxel > 0 && automap_mode != 3)
                RenderCaveVoxelPass (wr_x_lo, (wr_x_hi >= 0) ? wr_x_hi : (viewwidth - 1));
        RenderPass2VaultQuads ();
        RenderPass2OpenSpecials ();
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
        unsigned long frame_t0 = 0;
        {
        PROF_SCOPE(PROF_THREED);
        if (!no_fpu)
                frame_t0 = fps_rdtsc();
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
        {
                static byte am_m3_prev = 0;
                if (automap_mode == 3)
                {
                        static long am_m3_px = -1L, am_m3_py = -1L;
                        static int am_m3_ang = -1;
                        static short am_m3_ez = -32767;
                        boolean door_moving = false;
                        int di;
                        for (di = 0; di < MAXDOORS; di++)
                        {
                                if (doorobjlist[di].action == dr_opening || doorobjlist[di].action == dr_closing)
                                {
                                        door_moving = true;
                                        break;
                                }
                        }
                        if (am_m3_prev != 3 || player->x != am_m3_px || player->y != am_m3_py ||
                            player->angle != am_m3_ang || player_eye_z != am_m3_ez ||
                            door_moving || pwallstate)
                        {
                                WallRefresh ();
                                am_m3_px = player->x;
                                am_m3_py = player->y;
                                am_m3_ang = player->angle;
                                am_m3_ez = player_eye_z;
                        }
                        Automap_UpdateExplored ();
                        Automap_DrawFullView ();
                }
                else
                {
                        boolean pano_used = false;
                        PanoReset();
                        viewangle = player->angle;
                        if (opt_pano && !fizzlein && !pwallstate && !PanoAnyDoorMoving() &&
                            cam_blend == 0 &&
                            horiz_y == pano_hy &&
                            player->x == pano_px && player->y == pano_py && player_eye_z == pano_vz)
                        {
                                if (viewangle != pano_va)
                                {
                                        pano_idle_tics = 0;
                                        if (pano_count == 0)
                                        {
                                                RenderPanoSlice(0, viewwidth - 1);
                                                PanoCaptureRange(0, viewwidth, false);
                                                PanoRestoreOccRange(0, viewwidth);
                                                pano_dirty_exact = true;
                                        }
                                        else
                                        {
                                                int left = 0, right = 0;
                                                PanoMissing(&left, &right);
                                                if (left == 0 && right == 0)
                                                {
                                                        RenderPanoSlice(0, viewwidth - 1);
                                                        PanoCaptureRange(0, viewwidth, false);
                                                        PanoRestoreOccRange(0, viewwidth);
                                                }
                                                else
                                                {
                                                        if (left > 0)
                                                        {
                                                                RenderPanoSlice(0, left - 1);
                                                                PanoCaptureRange(0, left, true);
                                                        }
                                                        if (right < viewwidth)
                                                        {
                                                                RenderPanoSlice(right, viewwidth - 1);
                                                                PanoCaptureRange(right, viewwidth, false);
                                                        }
                                                        PanoShowRange(left, right);
                                                        if (left > 0)
                                                                PanoRestoreOccRange(0, left);
                                                        if (right < viewwidth)
                                                                PanoRestoreOccRange(right, viewwidth);
                                                }
                                                pano_dirty_exact = true;
                                        }
                                        pano_va = viewangle;
                                        pano_used = true;
                                }
                                else if (pano_dirty_exact && pano_idle_tics < 7)
                                {
                                        pano_idle_tics += tics;
                                        if (pano_idle_tics < 7 && pano_count > 0)
                                        {
                                                midangle = viewangle*(FINEANGLES/ANGLES);
                                                viewsin = sintable[viewangle];
                                                viewcos = costable[viewangle];
                                                viewx = player->x;
                                                viewy = player->y;
                                                focaltx = (short)(viewx>>TILESHIFT);
                                                focalty = (short)(viewy>>TILESHIFT);
                                                viewtx = (short)(player->x>>TILESHIFT);
                                                viewty = (short)(player->y>>TILESHIFT);
                                                PanoShowRange(0, viewwidth);
                                                pano_used = true;
                                        }
                                        else
                                        {
                                                pano_dirty_exact = false;
                                                pano_count = 0;
                                        }
                                }
                        }
                        else
                        {
                                pano_count = 0;
                                pano_dirty_exact = false;
                                pano_idle_tics = 0;
                                pano_px = player->x;
                                pano_py = player->y;
                                pano_vz = player_eye_z;
                                pano_va = viewangle;
                                pano_hy = horiz_y;
                                PanoCalcTallLayout(horiz_y);
                        }
                        if (!pano_used)
                        {
                                if (!opt_floors)
                                        VGAClearScreen ();
                                WallRefresh ();
                        }
                        Automap_UpdateExplored ();

//
// draw all the scaled images
//
                        DrawScaleds();                  // draw scaled stuff
                        DrawPlayerWeapon ();    // draw player's hands

                        if (automap_mode == 2)
                                Automap_DrawOverlay ();
                }
                am_m3_prev = automap_mode;
        }

//
// show screen and time last cycle
//

        if (fizzlein)
        {
                FizzleFade(screenofs,screenofs,viewwidth,viewheight,20,false);
                fizzlein = false;

                lasttimecount = TimeCount = 0;          // don't make a big tic count
                real_frame_tics = 1;
                fps_frames = 0;
                fps_time = 0;
                fps_tsc_init = false;
                fps_render_cyc = 0;
                vbuf-=screenofs;
                if (automap_mode == 1)
                        Automap_DrawHUD ();
        }
        else
        {
                vbuf-=screenofs;
                if (automap_mode == 1)
                        Automap_DrawHUD ();
#ifndef REMDEBUG
                if (fpscounter)
                {
                        boolean fps_redraw = vl_hud_dirty;
                        if (!no_fpu)
                        {
                                unsigned long now_tsc = fps_rdtsc();
                                unsigned long now_tc = TimeCount;
                                if (!fps_tsc_init || now_tc < fps_win_tc)
                                {
                                        fps_win_tsc = now_tsc;
                                        fps_win_tc = now_tc;
                                        fps_render_cyc = 0;
                                        fps_frames = 0;
                                        fps_tsc_init = true;
                                }
                                else
                                {
                                        unsigned long win_tics = now_tc - fps_win_tc;
                                        fps_render_cyc += (now_tsc - frame_t0);
                                        fps_frames++;
                                        if (win_tics >= 35UL)
                                        {
                                                unsigned long wall_dt = now_tsc - fps_win_tsc;
                                                if (wall_dt > 0UL && fps_render_cyc > 0UL)
                                                {
                                                        double cyc_per_sec = ((double)wall_dt * 70.0) / (double)win_tics;
                                                        double avg_cyc = (double)fps_render_cyc / (double)fps_frames;
                                                        fps = (avg_cyc > 1.0) ? (int)(cyc_per_sec / avg_cyc + 0.5) : 999;
                                                        fps_ms = (cyc_per_sec > 1.0) ? (int)(1000.0 * avg_cyc / cyc_per_sec + 0.5) : 0;
                                                        if (fps < 1) fps = 1;
                                                        if (fps > 9999) fps = 9999;
                                                }
                                                fps_win_tsc = now_tsc;
                                                fps_win_tc = now_tc;
                                                fps_render_cyc = 0;
                                                fps_frames = 0;
                                                fps_redraw = true;
                                        }
                                }
                        }
                        else
                        {
                                fps_frames++;
                                fps_time += (int)real_frame_tics;

                                if (fps_time >= 35)
                                {
                                        long ms_avg = ((long)fps_time * 1000L) / ((long)fps_frames * 70L);
                                        fps = (int)(((long)fps_frames * 70L + ((long)fps_time >> 1)) / (long)fps_time);
                                        if (fps < 1) fps = 1;
                                        fps_ms = (int)ms_avg;
                                        fps_frames = 0;
                                        fps_time = 0;
                                        fps_redraw = true;
                                }
                        }
                        if (fps_redraw)
                        {
                                boolean was_dirty = vl_hud_dirty;
                                fontnumber = 0;
                                SETFONTCOLOR(7,127);
                                PrintX=4; PrintY=190;
                                VWB_Bar(2,189,96,10,bordercol);
                                US_PrintSigned(fps);
                                US_Print("fps ");
                                US_PrintSigned(fps_ms);
                                US_Print("ms");
                                vl_hud_dirty = was_dirty;
                                if (!was_dirty)
                                        VL_PresentRect(2, 189, 96, 10);
                        }
                }
#endif
                if (vl_hud_dirty)
                        VL_PresentScreen();
                else
                {
                        VL_PresentView(screenofs, viewwidth, viewheight);
                        if (automap_mode == 1)
                                VL_PresentRect(240, 164, 68, 34);
                }
        }
        }
#if PROFILE_WOLF
        prof_frames++;
        if ((prof_frames % 70) == 0)
                ProfDumpToFile();
#endif

}


//===========================================================================

