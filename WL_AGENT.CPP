// WL_AGENT.C

#include "WL_DEF.H"
#pragma hdrstop

/*
=============================================================================

                                                 LOCAL CONSTANTS

=============================================================================
*/

#define MAXMOUSETURN    10


#define MOVESCALE               150l
#define BACKMOVESCALE   100l
#define ANGLESCALE              20

/*
=============================================================================

                                                 GLOBAL VARIABLES

=============================================================================
*/



//
// player state info
//
boolean         running;
long            thrustspeed;

word plux,pluy;                 // player coordinates scaled to unsigned

short                   anglefrac;
short                   gotgatgun;      // JR

objtype         *LastAttacker;
short           player_eye_z = 32;

/*
=============================================================================

                                                 LOCAL VARIABLES

=============================================================================
*/


void    T_Player (objtype *ob);
void    T_Attack (objtype *ob);

statetype s_player = {false,0,0,(statefunc) T_Player,NULL,NULL};
statetype s_attack = {false,0,0,(statefunc) T_Attack,NULL,NULL};


long    playerxmove,playerymove;

struct atkinf
{
        char    tics,attack,frame;              // attack is 1 for gun, 2 for knife
} attackinfo[4][14] =

{
{ {6,0,1},{6,2,2},{6,0,3},{6,-1,4} },
{ {6,0,1},{6,1,2},{6,0,3},{6,-1,4} },
{ {6,0,1},{6,1,2},{6,3,3},{6,-1,4} },
{ {6,0,1},{6,1,2},{6,4,3},{6,-1,4} },
};


short strafeangle[9] = {0,90,180,270,45,135,225,315,0};

//===========================================================================

//----------

void Attack (void);
void Use (void);
void Search (objtype *ob);
void SelectWeapon (void);
void SelectItem (void);

//----------

boolean TryMove (objtype *ob);
void T_Player (objtype *ob);

void ClipMove (objtype *ob, long xmove, long ymove);

/*
=============================================================================

                                                CONTROL STUFF

=============================================================================
*/

/*
======================
=
= CheckWeaponChange
=
= Keys 1-4 change weapons
=
======================
*/

void CheckWeaponChange (void)
{
        int     i;//,buttons;

        if (!gamestate.ammo)            // must use knife with no ammo
                return;

        for (i=wp_knife ; i<=gamestate.bestweapon ; i++)
                if (buttonstate[bt_readyknife+i-wp_knife])
                {
                        gamestate.weapon = gamestate.chosenweapon = (weapontype) i;
                        DrawWeapon ();
                        return;
                }
}


/*
=======================
=
= ControlMovement
=
= Takes controlx,controly, and buttonstate[bt_strafe]
=
= Changes the player's angle and position
=
= There is an angle hack because when going 70 fps, the roundoff becomes
= significant
=
=======================
*/

void ControlMovement (objtype *ob)
{
        long    oldx,oldy;
        int             angle;//,maxxmove;
        int             angleunits;

        thrustspeed = 0;

        oldx = player->x;
        oldy = player->y;

//
// side to side move
//
        if (buttonstate[bt_strafe])
        {
        //
        // strafing
        //
        //
                if (controlx > 0)
                {
                        angle = ob->angle - ANGLES/4;
                        if (angle < 0)
                                angle += ANGLES;
                        Thrust (angle,controlx*MOVESCALE);      // move to left
                }
                else if (controlx < 0)
                {
                        angle = ob->angle + ANGLES/4;
                        if (angle >= ANGLES)
                                angle -= ANGLES;
                        Thrust (angle,-controlx*MOVESCALE);     // move to right
                }
        }
        else
        {
        //
        // not strafing
        //
                anglefrac += controlx;
                angleunits = anglefrac/ANGLESCALE;
                anglefrac -= angleunits*ANGLESCALE;
                ob->angle -= angleunits;

                if (ob->angle >= ANGLES)
                        ob->angle -= ANGLES;
                if (ob->angle < 0)
                        ob->angle += ANGLES;

        }

//
// forward/backwards move
//
        if (controly < 0)
        {
                Thrust (ob->angle,-controly*MOVESCALE); // move forwards
        }
        else if (controly > 0)
        {
                angle = ob->angle + ANGLES/2;
                if (angle >= ANGLES)
                        angle -= ANGLES;
                Thrust (angle,controly*BACKMOVESCALE);          // move backwards
        }

        if (gamestate.victoryflag)              // watching the BJ actor
                return;

//
// calculate total move
//
        playerxmove = player->x - oldx;
        playerymove = player->y - oldy;
}

/*
=============================================================================

                                        STATUS WINDOW STUFF

=============================================================================
*/


/*
==================
=
= StatusDrawPic
=
==================
*/

void StatusDrawPic (unsigned x, unsigned y, unsigned picnum)
{
        byte *temp;

        temp = vbuf;

        vbuf = vram_backbuf + (200-STATUSLINES)*SCREENWIDTH;
        LatchDrawPic (x,y,picnum);

        vbuf = temp;
}


/*
==================
=
= DrawFace
=
==================
*/

void DrawFace (void)
{
        if (gamestate.health)
        {
                #ifdef SPEAR
                if (godmode)
                        StatusDrawPic (17,4,GODMODEFACE1PIC+gamestate.faceframe);
                else
                #endif
                StatusDrawPic (17,4,FACE1APIC+3*((100-gamestate.health)/16)+gamestate.faceframe);
        }
        else
        {
#ifndef SPEAR
         if (LastAttacker->obclass == needleobj)
           StatusDrawPic (17,4,MUTANTBJPIC);
         else
#endif
           StatusDrawPic (17,4,FACE8APIC);
        }
}

/*
===============
=
= UpdateFace
=
= Calls draw face if time to change
=
===============
*/

#define FACETICS        70

int     facecount=0;

void    UpdateFace (void)
{
        if (SD_SoundPlaying() == GETGATLINGSND)
          return;

        facecount += tics;
        if (facecount > US_RndT())
        {
                gamestate.faceframe = (US_RndT()>>6);
                if (gamestate.faceframe==3)
                        gamestate.faceframe = 1;

                facecount = 0;
                DrawFace ();
        }
}



/*
===============
=
= LatchNumber
=
= right justifies and pads with blanks
=
===============
*/

void    LatchNumber (int x, int y, int width, long number)
{
        unsigned length,c;
        char    str[20];

        ltoa (number,str,10);

        length = strlen (str);

        while (length<width)
        {
                StatusDrawPic (x,y,N_BLANKPIC);
                x++;
                width--;
        }

        c= length <= width ? 0 : length-width;

        while (c<length)
        {
                StatusDrawPic (x,y,str[c]-'0'+ N_0PIC);
                x++;
                c++;
        }
}


/*
===============
=
= DrawHealth
=
===============
*/

void    DrawHealth (void)
{
        LatchNumber (21,16,3,gamestate.health);
}


/*
===============
=
= TakeDamage
=
===============
*/

void    TakeDamage (int points,objtype *attacker)
{
        LastAttacker = attacker;

        if (gamestate.victoryflag)
                return;
        if (gamestate.difficulty==gd_baby)
          points>>=2;

        if (!godmode)
                gamestate.health -= points;

        if (gamestate.health<=0)
        {
                gamestate.health = 0;
                playstate = ex_died;
                killerobj = attacker;
        }

        if (godmode != 2)
                StartDamageFlash (points);

        gotgatgun=0;

        DrawHealth ();
        DrawFace ();

        //
        // MAKE BJ'S EYES BUG IF MAJOR DAMAGE!
        //
        #ifdef SPEAR
        if (points > 30 && gamestate.health!=0 && !godmode)
        {
                StatusDrawPic (17,4,BJOUCHPIC);
                facecount = 0;
        }
        #endif

}

/*
===============
=
= HealSelf
=
===============
*/

void    HealSelf (int points)
{
        gamestate.health += points;
        if (gamestate.health>100)
                gamestate.health = 100;

        DrawHealth ();
        gotgatgun = 0;  // JR
        DrawFace ();
}


//===========================================================================


/*
===============
=
= DrawLevel
=
===============
*/

void    DrawLevel (void)
{
#ifdef SPEAR
        if (gamestate.mapon == 20)
                LatchNumber (2,16,2,18);
        else
#endif
        LatchNumber (2,16,2,gamestate.mapon+1);
}

//===========================================================================


/*
===============
=
= DrawLives
=
===============
*/

void    DrawLives (void)
{
        LatchNumber (14,16,1,gamestate.lives);
}


/*
===============
=
= GiveExtraMan
=
===============
*/

void    GiveExtraMan (void)
{
        if (gamestate.lives<9)
                gamestate.lives++;
        DrawLives ();
        SD_PlaySound (BONUS1UPSND);
}

//===========================================================================

/*
===============
=
= DrawScore
=
===============
*/

void    DrawScore (void)
{
        LatchNumber (6,16,6,gamestate.score);
}

/*
===============
=
= GivePoints
=
===============
*/

void    GivePoints (long points)
{
        gamestate.score += points;
        while (gamestate.score >= gamestate.nextextra)
        {
                gamestate.nextextra += EXTRAPOINTS;
                GiveExtraMan ();
        }
        DrawScore ();
}

//===========================================================================

/*
==================
=
= DrawWeapon
=
==================
*/

void DrawWeapon (void)
{
        if (automap_mode == 1)
                return;
        StatusDrawPic (32,8,KNIFEPIC+gamestate.weapon);
}


/*
==================
=
= DrawKeys
=
==================
*/

void DrawKeys (void)
{
        if (gamestate.keys & 1)
                StatusDrawPic (30,4,GOLDKEYPIC);
        else
                StatusDrawPic (30,4,NOKEYPIC);

        if (gamestate.keys & 2)
                StatusDrawPic (30,20,SILVERKEYPIC);
        else
                StatusDrawPic (30,20,NOKEYPIC);
}

/*
==================
=
= GiveWeapon
=
==================
*/

void GiveWeapon (int weapon)
{
        GiveAmmo (6);

        if (gamestate.bestweapon<weapon)
                gamestate.bestweapon = gamestate.weapon
                = gamestate.chosenweapon = (weapontype) weapon;

        DrawWeapon ();
}

//===========================================================================

/*
===============
=
= DrawAmmo
=
===============
*/

void    DrawAmmo (void)
{
        LatchNumber (27,16,2,gamestate.ammo);
}

/*
===============
=
= GiveAmmo
=
===============
*/

void    GiveAmmo (int ammo)
{
        if (!gamestate.ammo)                            // knife was out
        {
                if (!gamestate.attackframe)
                {
                        gamestate.weapon = gamestate.chosenweapon;
                        DrawWeapon ();
                }
        }
        gamestate.ammo += ammo;
        if (gamestate.ammo > 99)
                gamestate.ammo = 99;
        DrawAmmo ();
}

//===========================================================================

/*
==================
=
= GiveKey
=
==================
*/

void GiveKey (int key)
{
        gamestate.keys |= (1<<key);
        DrawKeys ();
}



/*
=============================================================================

                                                        MOVEMENT

=============================================================================
*/


/*
===================
=
= GetBonus
=
===================
*/
void GetBonus (statobj_t *check)
{
        switch (check->itemnumber)
        {
        case    bo_firstaid:
                if (gamestate.health == 100)
                        return;

                SD_PlaySound (HEALTH2SND);
                HealSelf (25);
                break;

        case    bo_key1:
        case    bo_key2:
        case    bo_key3:
        case    bo_key4:
                GiveKey (check->itemnumber - bo_key1);
                SD_PlaySound (GETKEYSND);
                break;

        case    bo_cross:
                SD_PlaySound (BONUS1SND);
                GivePoints (100);
                gamestate.treasurecount++;
                break;
        case    bo_chalice:
                SD_PlaySound (BONUS2SND);
                GivePoints (500);
                gamestate.treasurecount++;
                break;
        case    bo_bible:
                SD_PlaySound (BONUS3SND);
                GivePoints (1000);
                gamestate.treasurecount++;
                break;
        case    bo_crown:
                SD_PlaySound (BONUS4SND);
                GivePoints (5000);
                gamestate.treasurecount++;
                break;

        case    bo_clip:
                if (gamestate.ammo == 99)
                        return;

                SD_PlaySound (GETAMMOSND);
                GiveAmmo (8);
                break;
        case    bo_clip2:
                if (gamestate.ammo == 99)
                        return;

                SD_PlaySound (GETAMMOSND);
                GiveAmmo (4);
                break;

#ifdef SPEAR
        case    bo_25clip:
                if (gamestate.ammo == 99)
                  return;

                SD_PlaySound (GETAMMOBOXSND);
                GiveAmmo (25);
                break;
#endif

        case    bo_machinegun:
                SD_PlaySound (GETMACHINESND);
                GiveWeapon (wp_machinegun);
                break;
        case    bo_chaingun:
                SD_PlaySound (GETGATLINGSND);
                GiveWeapon (wp_chaingun);

                StatusDrawPic (17,4,GOTGATLINGPIC);
                facecount = 0;
                gotgatgun = 1;
                break;

        case    bo_fullheal:
                SD_PlaySound (BONUS1UPSND);
                HealSelf (99);
                GiveAmmo (25);
                GiveExtraMan ();
                gamestate.treasurecount++;
                break;

        case    bo_food:
                if (gamestate.health == 100)
                        return;

                SD_PlaySound (HEALTH1SND);
                HealSelf (10);
                break;

        case    bo_alpo:
                if (gamestate.health == 100)
                        return;

                SD_PlaySound (HEALTH1SND);
                HealSelf (4);
                break;

        case    bo_gibs:
                if (gamestate.health >10)
                        return;

                SD_PlaySound (SLURPIESND);
                HealSelf (1);
                break;

#ifdef SPEAR
        case    bo_spear:
                spearflag = true;
                spearx = player->x;
                speary = player->y;
                spearangle = player->angle;
                playstate = ex_completed;
#endif
        }

        StartBonusFlash ();
        check->shapenum = -1;                   // remove from list
}

/*
===================
=
= TryMove
=
= returns true if move ok
= debug: use pointers to optimize
===================
*/

static long clip_ref_x = 0, clip_ref_y = 0;
static boolean clip_has_ref = false;

static long DistSqToTileRect (long px, long py, int tx, int ty)
{
        long x0 = (long)tx << TILESHIFT;
        long y0 = (long)ty << TILESHIFT;
        long x1 = x0 + 0xffffL;
        long y1 = y0 + 0xffffL;
        long dx = (px < x0) ? (x0 - px) : ((px > x1) ? (px - x1) : 0);
        long dy = (py < y0) ? (y0 - py) : ((py > y1) ? (py - y1) : 0);
        dx >>= 8;
        dy >>= 8;
        return dx * dx + dy * dy;
}

static boolean IsInsideAABBFootprint (long px, long py, long bx0, long bx1, long by0, long by1, long pad)
{
        long cx = (px < bx0) ? bx0 : ((px > bx1) ? bx1 : px);
        long cy = (py < by0) ? by0 : ((py > by1) ? by1 : py);
        long dx = (px - cx) >> 8;
        long dy = (py - cy) >> 8;
        long pr = pad >> 8;
        return (dx * dx + dy * dy < pr * pr);
}

static boolean IsOpenSpecialType (byte sp)
{
        return (sp == CELL_QUARTERBOX || sp == CELL_QUARTERCOL || sp == CELL_CONCAVE32 ||
                sp == CELL_OPEN_PILLAR || sp == CELL_SMALLBOX || sp == CELL_PANEL ||
                sp == CELL_BRIDGE || sp == CELL_TRAPDOOR);
}

static boolean IsInsideQuarterFootprint (const objtype *ob, int tx, int ty)
{
        byte sp = tileheight[tx][ty].special;
        byte mask = tilefillet[tx][ty];
        long x0, y0, pad, side;
        int c;
        if (!IsOpenSpecialType(sp))
                return false;
        if (!mask && sp != CELL_OPEN_PILLAR && sp != CELL_PANEL && sp != CELL_BRIDGE && sp != CELL_TRAPDOOR)
                return false;
        x0 = (long)tx << TILESHIFT;
        y0 = (long)ty << TILESHIFT;
        pad = PLAYERSIZE;
        if (sp == CELL_BRIDGE)
        {
                long bx0 = (mask & 0x40) ? x0 : ((mask & 0x20) ? (x0 + 16384L) : x0);
                long bx1 = (mask & 0x40) ? (x0 + 65536L) : ((mask & 0x20) ? (x0 + 49152L) : (x0 + 65536L));
                long by0 = (mask & 0x40) ? (y0 + 16384L) : y0;
                long by1 = (mask & 0x40) ? (y0 + 49152L) : (y0 + 65536L);
                return IsInsideAABBFootprint(ob->x, ob->y, bx0, bx1, by0, by1, pad);
        }
        if (sp == CELL_TRAPDOOR)
        {
                long bx0[2], bx1[2], by0[2], by1[2];
                int cnt = GetTrapdoorTileBoxes(tx, ty, bx0, bx1, by0, by1);
                int i;
                for (i = 0; i < cnt; i++)
                {
                        if (IsInsideAABBFootprint(ob->x, ob->y, bx0[i], bx1[i], by0[i], by1[i], pad))
                                return true;
                }
                return false;
        }
        if (sp == CELL_OPEN_PILLAR)
        {
                long rad = (mask == 1) ? 16384L : ((mask == 2) ? 8192L : 32768L);
                long dx = (ob->x - (x0 + 32768L)) >> 8;
                long dy = (ob->y - (y0 + 32768L)) >> 8;
                long rlim = (rad + pad) >> 8;
                return (dx * dx + dy * dy < rlim * rlim);
        }
        if (sp == CELL_PANEL)
        {
                long bx0 = x0, bx1 = x0 + 65536L, by0 = y0, by1 = y0 + 65536L;
                if (tileheight[tx][ty].flags2 & TH2_PANEL_PASS)
                        return false;
                if (mask == 0)      { by0 = y0;          by1 = y0 + 4096L; }
                else if (mask == 1) { bx0 = x0 + 61440L; bx1 = x0 + 65536L; }
                else if (mask == 2) { by0 = y0 + 61440L; by1 = y0 + 65536L; }
                else if (mask == 3) { bx0 = x0;          bx1 = x0 + 4096L; }
                else if (mask == 4) { by0 = y0 + 30720L; by1 = y0 + 34816L; }
                else if (mask == 5) { bx0 = x0 + 30720L; bx1 = x0 + 34816L; }
                return IsInsideAABBFootprint(ob->x, ob->y, bx0, bx1, by0, by1, pad);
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
                return IsInsideAABBFootprint(ob->x, ob->y, bx0, bx1, by0, by1, pad);
        }
        if (sp == CELL_SMALLBOX && (mask & 0x10))
        {
                return IsInsideAABBFootprint(ob->x, ob->y,
                                             x0 + 24576L, x0 + 40960L,
                                             y0 + 24576L, y0 + 40960L, pad);
        }
        side = (sp == CELL_SMALLBOX) ? 16384L : 32768L;
        for (c = 0; c < 4; c++)
        {
                byte bit = (byte)(1 << c);
                long qx0, qy0, qx1, qy1, ccx, ccy, dx, dy;
                if (!(mask & bit))
                        continue;
                qx0 = (c == 0 || c == 2) ? x0 : (x0 + 65536L - side);
                qx1 = qx0 + side;
                qy0 = (c == 0 || c == 1) ? y0 : (y0 + 65536L - side);
                qy1 = qy0 + side;
                if (sp == CELL_QUARTERBOX || sp == CELL_SMALLBOX)
                {
                        if (IsInsideAABBFootprint(ob->x, ob->y, qx0, qx1, qy0, qy1, pad))
                                return true;
                }
                else if (sp == CELL_CONCAVE32)
                {
                        long ux = (c == 0 || c == 2) ? (ob->x - x0) : (x0 + 65536L - ob->x);
                        long uy = (c == 0 || c == 1) ? (ob->y - y0) : (y0 + 65536L - ob->y);
                        if (ux >= 0 && ux <= 32768L + pad && uy >= 0 && uy <= 32768L + pad)
                        {
                                long rlim = (32768L - pad) >> 8;
                                long rdx = ux >> 8, rdy = uy >> 8;
                                if (ux > 32768L && uy > 32768L)
                                {
                                        long odx = (ux - 32768L) >> 8, ody = (uy - 32768L) >> 8;
                                        long pr = pad >> 8;
                                        if (odx * odx + ody * ody < pr * pr)
                                                return true;
                                }
                                else if (rlim <= 0 || rdx * rdx + rdy * rdy > rlim * rlim)
                                        return true;
                        }
                        if (uy < 0 && uy >= -pad)
                        {
                                long tdx = (ux - 32768L) >> 8, tdy = uy >> 8, pr = pad >> 8;
                                if (tdx * tdx + tdy * tdy < pr * pr)
                                        return true;
                        }
                        if (ux < 0 && ux >= -pad)
                        {
                                long tdx = ux >> 8, tdy = (uy - 32768L) >> 8, pr = pad >> 8;
                                if (tdx * tdx + tdy * tdy < pr * pr)
                                        return true;
                        }
                }
                else
                {
                        ccx = (c == 0 || c == 2) ? x0 : (x0 + 65536L);
                        ccy = (c == 0 || c == 1) ? y0 : (y0 + 65536L);
                        if (ob->x >= qx0 - pad && ob->x <= qx1 + pad &&
                            ob->y >= qy0 - pad && ob->y <= qy1 + pad)
                        {
                                long rlim = (32768L + pad) >> 8;
                                dx = (ob->x - ccx) >> 8;
                                dy = (ob->y - ccy) >> 8;
                                if (dx * dx + dy * dy < rlim * rlim)
                                        return true;
                        }
                }
        }
        return false;
}

static boolean CanPassQuarterShape (const objtype *ob, int tx, int ty)
{
        if (tileheight[tx][ty].special == CELL_BRIDGE || tileheight[tx][ty].special == CELL_TRAPDOOR)
        {
                short top_z = opt_high_ceil ? tileheight[tx][ty].sp_topz : TILE_UNIT_HEIGHT;
                short bot_z = (short)(top_z - 8);
                if (opt_high_ceil && (tileheight[tx][ty].flags2 & (TH2_BRIDGE_COL32 | TH2_BRIDGE_COL16)) &&
                    ob->z + MIN_HEADROOM <= bot_z)
                {
                        long x0 = (long)tx << TILESHIFT, y0 = (long)ty << TILESHIFT;
                        long rad = (tileheight[tx][ty].flags2 & TH2_BRIDGE_COL32) ? 16384L : 8192L;
                        long rlim = (rad + PLAYERSIZE) >> 8;
                        long dx = (ob->x - (x0 + 32768L)) >> 8;
                        long dy = (ob->y - (y0 + 32768L)) >> 8;
                        if (dx * dx + dy * dy < rlim * rlim)
                                return false;
                }
                if (opt_high_ceil && (tileheight[tx][ty].flags2 & (TH2_BRIDGE_SQ32 | TH2_BRIDGE_SQ16)) &&
                    ob->z + MIN_HEADROOM <= bot_z)
                {
                        long x0 = (long)tx << TILESHIFT, y0 = (long)ty << TILESHIFT;
                        long half = (tileheight[tx][ty].flags2 & TH2_BRIDGE_SQ32) ? 16384L : 8192L;
                        long rx = ob->x - x0, ry = ob->y - y0;
                        if (rx >= 32768L - half - PLAYERSIZE && rx <= 32768L + half + PLAYERSIZE &&
                            ry >= 32768L - half - PLAYERSIZE && ry <= 32768L + half + PLAYERSIZE)
                                return false;
                }
                if (opt_high_ceil && (bridge_posts[tx][ty] & 0x1FF) && ob->z + MIN_HEADROOM <= bot_z)
                {
                        static const long bpx[9] = { 8192L, 32768L, 57344L, 8192L, 57344L, 8192L, 32768L, 57344L, 32768L };
                        static const long bpy[9] = { 8192L, 8192L, 8192L, 32768L, 32768L, 57344L, 57344L, 57344L, 32768L };
                        word bp = bridge_posts[tx][ty];
                        long x0 = (long)tx << TILESHIFT, y0 = (long)ty << TILESHIFT;
                        long rx = ob->x - x0, ry = ob->y - y0;
                        int b;
                        for (b = 0; b < 9; b++)
                        {
                                if (!(bp & (1 << b))) continue;
                                if (rx >= bpx[b] - 8192L - PLAYERSIZE && rx <= bpx[b] + 8192L + PLAYERSIZE &&
                                    ry >= bpy[b] - 8192L - PLAYERSIZE && ry <= bpy[b] + 8192L + PLAYERSIZE)
                                        return false;
                        }
                }
                if (!IsInsideQuarterFootprint(ob, tx, ty))
                        return true;
                return (ob->z + MIN_HEADROOM <= bot_z || ob->z >= top_z - MAX_STEP_UP);
        }
        if (opt_high_ceil && (tileheight[tx][ty].flags2 & TH2_HANGING))
        {
                if (!IsInsideQuarterFootprint(ob, tx, ty))
                        return true;
                return (ob->z + MIN_HEADROOM <= tileheight[tx][ty].sp_topz);
        }
        if (opt_high_ceil && (tileheight[tx][ty].flags2 & TH2_OFFSET32))
        {
                short off_z = (tileheight[tx][ty].special != CELL_BRIDGE && (tileheight[tx][ty].flags2 & TH2_OFFSET64))
                              ? TILE_UNIT_HEIGHT : (TILE_UNIT_HEIGHT / 2);
                short bot_z = (short)(tileheight[tx][ty].floorz + off_z);
                if (tileheight[tx][ty].special == CELL_QUARTERBOX && (tilefillet[tx][ty] & 0x60))
                {
                        short b32 = (short)(tileheight[tx][ty].sp_topz - (TILE_UNIT_HEIGHT / 2));
                        if (b32 > bot_z) bot_z = b32;
                }
                if (!IsInsideQuarterFootprint(ob, tx, ty))
                        return true;
                return (ob->z + MIN_HEADROOM <= bot_z ||
                        ((tileheight[tx][ty].ceilz - tileheight[tx][ty].sp_topz >= MIN_HEADROOM ||
                          (tileheight[tx][ty].flags & TH_SKY)) &&
                         ob->z >= tileheight[tx][ty].sp_topz - MAX_STEP_UP));
        }
        if (opt_high_ceil && tileheight[tx][ty].special == CELL_QUARTERBOX && (tilefillet[tx][ty] & 0x60))
        {
                short top_z = tileheight[tx][ty].sp_topz;
                short bot_z = (short)(top_z - (TILE_UNIT_HEIGHT / 2));
                if (bot_z > tileheight[tx][ty].floorz)
                {
                        if (!IsInsideQuarterFootprint(ob, tx, ty))
                                return true;
                        return (ob->z + MIN_HEADROOM <= bot_z ||
                                ((tileheight[tx][ty].ceilz - top_z >= MIN_HEADROOM ||
                                  (tileheight[tx][ty].flags & TH_SKY)) &&
                                 ob->z >= top_z - MAX_STEP_UP));
                }
        }
        if (opt_high_ceil && tileheight[tx][ty].sp_topz < tileheight[tx][ty].ceilz &&
            tileheight[tx][ty].ceilz - tileheight[tx][ty].sp_topz >= MIN_HEADROOM &&
            ob->z >= tileheight[tx][ty].sp_topz - MAX_STEP_UP)
                return true;
        return !IsInsideQuarterFootprint(ob, tx, ty);
}

static boolean CanPassDiag45 (const objtype *ob, int tx, int ty)
{
        byte f = tilefillet[tx][ty];
        long ox = ob->x - ((long)tx << TILESHIFT);
        long oy = ob->y - ((long)ty << TILESHIFT);
        long pad = TILEGLOBAL + ((long)(PLAYERSIZE * 362L) >> 8);
        if (f & FILLET_NE)
                ox = TILEGLOBAL - ox;
        else if (f & FILLET_SW)
                oy = TILEGLOBAL - oy;
        else if (f & FILLET_SE)
        {
                ox = TILEGLOBAL - ox;
                oy = TILEGLOBAL - oy;
        }
        return (ox + oy >= pad);
}

static boolean CanPassBevel50 (const objtype *ob, int tx, int ty)
{
        byte f = tilefillet[tx][ty];
        long ox = ob->x - ((long)tx << TILESHIFT);
        long oy = ob->y - ((long)ty << TILESHIFT);
        long pad = (long)(PLAYERSIZE * 362L) >> 8;
        int c;
        for (c = 0; c < 4; c++)
        {
                long ux, uy;
                if (!(f & (1 << c)))
                        continue;
                ux = (c == 1 || c == 3) ? (TILEGLOBAL - ox) : ox;
                uy = (c == 2 || c == 3) ? (TILEGLOBAL - oy) : oy;
                if (ux + uy <= 32768L - pad)
                        return true;
        }
        return false;
}

static boolean CanPassBevelCurve (const objtype *ob, int tx, int ty)
{
        byte f = tilefillet[tx][ty];
        long x0 = (long)tx << TILESHIFT, y0 = (long)ty << TILESHIFT;
        long pad = PLAYERSIZE;
        long cdx = (ob->x - (x0 + 32768L)) >> 8;
        long cdy = (ob->y - (y0 + 32768L)) >> 8;
        long crlim = (32768L + pad) >> 8;
        int c;
        if (cdx * cdx + cdy * cdy < crlim * crlim)
                return false;
        for (c = 0; c < 4; c++)
        {
                long qx0, qy0;
                if (f & (1 << c))
                        continue;
                qx0 = (c == 0 || c == 2) ? x0 : (x0 + 32768L);
                qy0 = (c == 0 || c == 1) ? y0 : (y0 + 32768L);
                if (IsInsideAABBFootprint(ob->x, ob->y, qx0, qx0 + 32768L, qy0, qy0 + 32768L, pad))
                        return false;
        }
        return true;
}

static boolean CanPassCurvedFillet (const objtype *ob, int tx, int ty)
{
        byte sp = tileheight[tx][ty].special;
        byte f = tilefillet[tx][ty];
        long x0 = (long)tx << TILESHIFT;
        long y0 = (long)ty << TILESHIFT;
        long cx, cy, dx, dy, rlim;
        boolean in_quad = false;

        if (!opt_edge_control || !f)
                return true;

        if (sp == CELL_FULL90)
        {
                cx = x0 + ((f & (FILLET_NW | FILLET_SW)) ? TILEGLOBAL : 0L);
                cy = y0 + ((f & (FILLET_NW | FILLET_NE)) ? TILEGLOBAL : 0L);
                if (f & FILLET_NW)      in_quad = (ob->x < cx && ob->y < cy);
                else if (f & FILLET_NE) in_quad = (ob->x > cx && ob->y < cy);
                else if (f & FILLET_SW) in_quad = (ob->x < cx && ob->y > cy);
                else if (f & FILLET_SE) in_quad = (ob->x > cx && ob->y > cy);
                if (!in_quad)
                        return true;
                rlim = (TILEGLOBAL - PLAYERSIZE) >> 8;
        }
        else if (sp == CELL_FILL90 || sp == CELL_FILL180)
        {
                cx = x0 + 32768L;
                cy = y0 + 32768L;
                if ((f & FILLET_NW) && ob->x < cx && ob->y < cy) in_quad = true;
                else if ((f & FILLET_NE) && ob->x > cx && ob->y < cy) in_quad = true;
                else if ((f & FILLET_SW) && ob->x < cx && ob->y > cy) in_quad = true;
                else if ((f & FILLET_SE) && ob->x > cx && ob->y > cy) in_quad = true;
                if (!in_quad)
                        return true;
                rlim = (32768L - PLAYERSIZE) >> 8;
        }
        else
                return true;

        dx = (ob->x - cx) >> 8;
        dy = (ob->y - cy) >> 8;
        if (dx * dx + dy * dy <= rlim * rlim)
                return true;

        if (clip_has_ref && ob == player)
        {
                long odx = (clip_ref_x - cx) >> 8;
                long ody = (clip_ref_y - cy) >> 8;
                if (odx * odx + ody * ody > rlim * rlim &&
                    dx * dx + dy * dy < odx * odx + ody * ody)
                        return true;
        }
        return false;
}

static boolean CanPassEdgeDoorSlab (const objtype *ob, int tx, int ty)
{
        int dnum;
        byte dsp, edge;
        boolean vert;
        long base, smin, smax, ppos;

        if (ob != player || (unsigned)tx >= (unsigned)mapwidth || (unsigned)ty >= (unsigned)mapheight)
                return false;
        dnum = tilemap[tx][ty] & 0x7f;
        dsp = tileheight[tx][ty].special;
        if (dsp == CELL_DOOR_REVOLVE)
                return false;
        edge = dooredge[dnum];
        if (dsp == CELL_DOOR_SWING || dsp == CELL_DOOR_PIVOT)
        {
                if (edge == 2)
                        return false;
                vert = doorobjlist[dnum].vertical;
                base = (long)(vert ? tx : ty) << TILESHIFT;
                if (edge == 0) { smin = base; smax = base + 0x1000L; }
                else           { smin = base + 0xF000L; smax = base + 0xFFFFL; }
        }
        else
        {
                if (edge == 0)
                        return false;
                vert = doorobjlist[dnum].vertical;
                base = (long)(vert ? tx : ty) << TILESHIFT;
                if (edge == 1) { smin = base + 0x1000L; smax = base + 0x2000L; }
                else           { smin = base + 0xE000L; smax = base + 0xF000L; }
        }
        ppos = vert ? ob->x : ob->y;
        return (ppos + PLAYERSIZE < smin || ppos - PLAYERSIZE > smax);
}

boolean TryMove (objtype *ob)
{
        int                     xl,yl,xh,yh,x,y;
        objtype         *check;
        long            deltax,deltay;

        xl = (ob->x-PLAYERSIZE) >>TILESHIFT;
        yl = (ob->y-PLAYERSIZE) >>TILESHIFT;

        xh = (ob->x+PLAYERSIZE) >>TILESHIFT;
        yh = (ob->y+PLAYERSIZE) >>TILESHIFT;

		  #define PUSHWALLMINDIST (0x9000)

//
// check for solid walls
//
        for (y=yl;y<=yh;y++)
				for (x=xl;x<=xh;x++)
				{
					boolean pass_door_slab = false;
					check = actorat[x][y];
					if (check && check<objlist)
					{
						if(tilemap[x][y]==64 && x==pwallx && y==pwally)	// front of moving pushwall?
						{
							switch(pwalldir)
							{
								case di_north:
									if(ob->y-PUSHWALLMINDIST<=(pwally<<TILESHIFT)+((63-pwallpos)<<10))
										return false;
									break;
								case di_west:
									if(ob->x-PUSHWALLMINDIST<=(pwallx<<TILESHIFT)+((63-pwallpos)<<10))
										return false;
									break;
								case di_east:
									if(ob->x+PUSHWALLMINDIST>=(pwallx<<TILESHIFT)+(pwallpos<<10))
										return false;
									break;
								case di_south:
									if(ob->y+PUSHWALLMINDIST>=(pwally<<TILESHIFT)+(pwallpos<<10))
										return false;
									break;
							}
						}
						else if ((tilemap[x][y] & 0x80) && CanPassEdgeDoorSlab(ob, x, y))
						{
							pass_door_slab = true;
						}
						else if (opt_high_ceil &&
						         !(tileheight[x][y].flags2 & TH2_HANGING) &&
						         tileheight[x][y].sp_topz < tileheight[x][y].ceilz &&
						         tileheight[x][y].ceilz - tileheight[x][y].sp_topz >= MIN_HEADROOM &&
						         ob->z >= tileheight[x][y].sp_topz - MAX_STEP_UP)
						{
							// Short special block/pillar (e.g. +32): jumpable top surface
						}
						else if (tileheight[x][y].special == CELL_DIAG45)
						{
							if (!CanPassDiag45(ob, x, y))
								return false;
						}
						else if (tileheight[x][y].special == CELL_BEVEL50)
						{
							if (!CanPassBevel50(ob, x, y))
								return false;
						}
						else if (tileheight[x][y].special == CELL_BEVEL_CURVE)
						{
							if (!CanPassBevelCurve(ob, x, y))
								return false;
						}
						else
							return false;
					}
					if (!check || check >= objlist || pass_door_slab)
					{
						byte sp = tileheight[x][y].special;
						long cx = ob->x, cy = ob->y;
						int cur_tx = (int)(ob->x >> TILESHIFT);
						int cur_ty = (int)(ob->y >> TILESHIFT);
						short fz, cz, eff_z = ob->z, max_step = MAX_STEP_UP;
						if (IsOpenSpecialType(sp) && !CanPassQuarterShape(ob, x, y))
							return false;
						if (ob == player && !CanPassCurvedFillet(ob, x, y))
							return false;
						if (opt_high_ceil &&
						    (sp == CELL_STAIR1_4 || sp == CELL_STAIR_STEEP32 ||
						     sp == CELL_STAIR_8 || sp == CELL_STAIR_CURVE ||
						     sp == CELL_STAIR_SQ_CURVE || sp == CELL_SLOPE ||
						     (tileheight[x][y].flags & TH_SLOPE_CEIL)))
						{
							long tx0 = (long)x << TILESHIFT, ty0 = (long)y << TILESHIFT;
							if (cx < tx0) cx = tx0; else if (cx > tx0 + 0xffffL) cx = tx0 + 0xffffL;
							if (cy < ty0) cy = ty0; else if (cy > ty0 + 0xffffL) cy = ty0 + 0xffffL;
						}
						cz = opt_high_ceil ? ((tileheight[x][y].flags & TH_SKY) ? 1000 : GetPointTileCeilZ(x, y, cx, cy))
						                   : TILE_UNIT_HEIGHT;
						if (opt_high_ceil && !(tileheight[x][y].flags & TH_SKY) && (tileheight[x][y].flags & TH_ARCH_CUTOUT))
							cz += 32;
						if ((sp == CELL_BRIDGE || sp == CELL_TRAPDOOR) && IsInsideQuarterFootprint(ob, x, y))
						{
							short top_z = opt_high_ceil ? tileheight[x][y].sp_topz : TILE_UNIT_HEIGHT;
							short bot_z = (short)(top_z - 8);
							if (ob->z >= top_z - MAX_STEP_UP)
								fz = top_z;
							else
							{
								fz = opt_high_ceil ? tileheight[x][y].floorz : 0;
								if (bot_z < cz) cz = bot_z;
							}
						}
						else if (opt_high_ceil && sp == CELL_QUARTERBOX && (tilefillet[x][y] & 0x60) &&
						         !(tileheight[x][y].flags2 & TH2_HANGING) && IsInsideQuarterFootprint(ob, x, y))
						{
							short base_fz = tileheight[x][y].floorz;
							short top_z = tileheight[x][y].sp_topz;
							short bot_z = (short)(top_z - (TILE_UNIT_HEIGHT / 2));
							if (bot_z < base_fz) bot_z = base_fz;
							if (bot_z > base_fz)
							{
								if (ob->z >= top_z - MAX_STEP_UP)
									fz = top_z;
								else
								{
									fz = base_fz;
									if (bot_z < cz) cz = bot_z;
								}
							}
							else if (ob->z >= top_z - MAX_STEP_UP)
								fz = top_z;
							else
								fz = base_fz;
						}
						else if (opt_high_ceil &&
						    (sp == CELL_STAIR1_4 || sp == CELL_STAIR_STEEP32 ||
						     sp == CELL_STAIR_8 || sp == CELL_STAIR_CURVE ||
						     sp == CELL_STAIR_SQ_CURVE || sp == CELL_SLOPE))
						{
							fz = GetPointTileFloorZ(x, y, cx, cy);
							if (sp == CELL_STAIR_CURVE && plat_fillet[x][y] &&
							    x == cur_tx && y == cur_ty)
							{
								int ci = 0, ck;
								byte cf = tilefillet[x][y];
								long tx0_c = (long)x << TILESHIFT, ty0_c = (long)y << TILESHIFT;
								long rdx_c, rdy_c, r2_c;
								for (ck = 0; ck < 4; ck++)
									if (cf & (1 << ck)) { ci = ck; break; }
								rdx_c = ((ci & 1) ? (65536L - (cx - tx0_c)) : (cx - tx0_c)) >> 4;
								rdy_c = ((ci & 2) ? (65536L - (cy - ty0_c)) : (cy - ty0_c)) >> 4;
								r2_c = rdx_c * rdx_c + rdy_c * rdy_c;
								/* Keep player body 1/8 tile inside curved pit wall when below rim */
								if (r2_c > 12845056L)
								{
									boolean moving_in = false;
									if (clip_has_ref && ob == player)
									{
										long ox_r = clip_ref_x - tx0_c, oy_r = clip_ref_y - ty0_c;
										long rdx_o = ((ci & 1) ? (65536L - ox_r) : ox_r) >> 4;
										long rdy_o = ((ci & 2) ? (65536L - oy_r) : oy_r) >> 4;
										if (r2_c < rdx_o * rdx_o + rdy_o * rdy_o)
											moving_in = true;
									}
									if (!moving_in)
									{
										long ox_out = tx0_c + ((ci & 1) ? 0L : 65535L);
										long oy_out = ty0_c + ((ci & 2) ? 0L : 65535L);
										short rim_z = GetPointTileFloorZ(x, y, ox_out, oy_out);
										if (rim_z > fz)
											fz = rim_z;
									}
								}
							}
						}
						else if (opt_high_ceil && tilemap[x][y] != 0 && !(tilemap[x][y] & 0x80) &&
						         !(tileheight[x][y].flags2 & TH2_HANGING) &&
						         tileheight[x][y].sp_topz < tileheight[x][y].ceilz)
							fz = tileheight[x][y].sp_topz;
						else if (opt_high_ceil && IsOpenSpecialType(sp) &&
						         !(tileheight[x][y].flags2 & TH2_HANGING) &&
						         tileheight[x][y].sp_topz < cz &&
						         tileheight[x][y].sp_topz > tileheight[x][y].floorz &&
						         tileheight[x][y].sp_topz <= ob->z + MAX_STEP_UP &&
						         IsInsideQuarterFootprint(ob, x, y))
							fz = tileheight[x][y].sp_topz;
						else
							fz = opt_high_ceil ? tileheight[x][y].floorz : 0;
						if (cur_tx >= 0 && cur_tx < mapwidth && cur_ty >= 0 && cur_ty < mapheight &&
						    (tileheight[cur_tx][cur_ty].special == CELL_SLOPE ||
						     tileheight[cur_tx][cur_ty].special == CELL_STAIR_8 ||
						     tileheight[cur_tx][cur_ty].special == CELL_STAIR_STEEP32))
						{
							long otx0 = (long)cur_tx << TILESHIFT, oty0 = (long)cur_ty << TILESHIFT;
							long px = (x > cur_tx) ? (otx0 + 0xffffL) : ((x < cur_tx) ? otx0 : ob->x);
							long py = (y > cur_ty) ? (oty0 + 0xffffL) : ((y < cur_ty) ? oty0 : ob->y);
							short ramp_z = GetPointTileFloorZ(cur_tx, cur_ty, px, py);
							if (ramp_z > eff_z && ramp_z - ob->z <= 32)
								eff_z = ramp_z;
						}
						if (sp == CELL_STAIR_STEEP32 || sp == CELL_STAIR_8 ||
						    (cur_tx >= 0 && cur_tx < mapwidth && cur_ty >= 0 && cur_ty < mapheight &&
						     (tileheight[cur_tx][cur_ty].special == CELL_STAIR_STEEP32 ||
						      tileheight[cur_tx][cur_ty].special == CELL_STAIR_8)))
							max_step = 32;
						{
							short chk_z = ob->z;
							if ((tileheight[x][y].flags & TH_SLOPE_CEIL) &&
							    ob->vz <= 0 && ob->z > fz && ob->z - fz <= 32)
								chk_z = fz;
							if (fz - eff_z > max_step || cz - fz < MIN_HEADROOM || cz - chk_z < MIN_HEADROOM)
							{
								if (clip_has_ref && ob == player)
								{
									long old_d2 = DistSqToTileRect(clip_ref_x, clip_ref_y, x, y);
									long new_d2 = DistSqToTileRect(ob->x, ob->y, x, y);
									long pad = (long)(PLAYERSIZE >> 8);
									if (old_d2 > 0L && old_d2 <= pad * pad * 2L && new_d2 >= old_d2)
										continue;
								}
								return false;
							}
						}
					}
				}

//
// check for actors
//
        if (yl>0)
                yl--;
        if (yh<MAPSIZE-1)
                yh++;
        if (xl>0)
                xl--;
        if (xh<MAPSIZE-1)
                xh++;

        for (y=yl;y<=yh;y++)
                for (x=xl;x<=xh;x++)
                {
                        check = actorat[x][y];
                        if (check > objlist && (check->flags & FL_SHOOTABLE) )
                        {
                                deltax = ob->x - check->x;
                                if (deltax < -MINACTORDIST || deltax > MINACTORDIST)
                                        continue;
                                deltay = ob->y - check->y;
                                if (deltay < -MINACTORDIST || deltay > MINACTORDIST)
                                        continue;

                                return false;
                        }
                }

        /* Custom-positioned / special-cell blocking static props */
        {
                statobj_t *st;
                for (st = &statobjlist[0]; st < laststatobj; st++)
                {
                        short sz;
                        long dx, dy;
                        if (st->shapenum < 0 || (st->custom_pos & 5) != 5)
                                continue;
                        dx = ob->x - st->wx;
                        dy = ob->y - st->wy;
                        if (dx < -0x7800L || dx > 0x7800L || dy < -0x7800L || dy > 0x7800L)
                                continue;
                        sz = GetSpriteSupportZ(st->wx, st->wy, st->z_mode, false);
                        if (ob->z >= sz + 56 || ob->z + MIN_HEADROOM <= sz)
                                continue;
                        if (clip_has_ref && ob == player)
                        {
                                long odx = (clip_ref_x - st->wx) >> 8;
                                long ody = (clip_ref_y - st->wy) >> 8;
                                long ndx = dx >> 8;
                                long ndy = dy >> 8;
                                if (ndx * ndx + ndy * ndy >= odx * odx + ody * ody)
                                        continue;
                        }
                        return false;
                }
        }

        return true;
}


/*
===================
=
= ClipMove
=
===================
*/

static short CalcGroundZ (const objtype *ob)
{
        int xl = (ob->x - PLAYERSIZE) >> TILESHIFT;
        int yl = (ob->y - PLAYERSIZE) >> TILESHIFT;
        int xh = (ob->x + PLAYERSIZE) >> TILESHIFT;
        int yh = (ob->y + PLAYERSIZE) >> TILESHIFT;
        int cur_tx = (int)(ob->x >> TILESHIFT);
        int cur_ty = (int)(ob->y >> TILESHIFT);
        int tx, ty;
        short ground_z = -32000;

        if (xl < 0) xl = 0;
        if (yl < 0) yl = 0;
        if (xh >= mapwidth) xh = mapwidth - 1;
        if (yh >= mapheight) yh = mapheight - 1;
        if (cur_tx < 0) cur_tx = 0; else if (cur_tx >= mapwidth) cur_tx = mapwidth - 1;
        if (cur_ty < 0) cur_ty = 0; else if (cur_ty >= mapheight) cur_ty = mapheight - 1;

        for (ty = yl; ty <= yh; ty++)
        {
                for (tx = xl; tx <= xh; tx++)
                {
                        byte sp = tileheight[tx][ty].special;
                        if (tilemap[tx][ty] == 0 || (tilemap[tx][ty] & 0x80))
                        {
                                short fz, max_g_up;
                                max_g_up = (sp == CELL_STAIR_STEEP32 || sp == CELL_STAIR_8) ? 32 : MAX_STEP_UP;
                                if (opt_high_ceil &&
                                    (sp == CELL_STAIR1_4 || sp == CELL_STAIR_STEEP32 ||
                                     sp == CELL_STAIR_8 || sp == CELL_STAIR_CURVE ||
                                     sp == CELL_STAIR_SQ_CURVE || sp == CELL_SLOPE))
                                {
                                        static const int sx_off[5] = { 0, -1, 1, -1, 1 };
                                        static const int sy_off[5] = { 0, -1, -1, 1, 1 };
                                        long tx0 = (long)tx << TILESHIFT, ty0 = (long)ty << TILESHIFT;
                                        long fhalf = PLAYERSIZE >> 1;
                                        int si;
                                        fz = -32000;
                                        for (si = 0; si < 5; si++)
                                        {
                                                long sx = ob->x + (long)sx_off[si] * fhalf;
                                                long sy = ob->y + (long)sy_off[si] * fhalf;
                                                short sfz;
                                                if (sx < tx0) sx = tx0; else if (sx > tx0 + 0xffffL) sx = tx0 + 0xffffL;
                                                if (sy < ty0) sy = ty0; else if (sy > ty0 + 0xffffL) sy = ty0 + 0xffffL;
                                                sfz = GetPointTileFloorZ(tx, ty, sx, sy);
                                                if (sfz <= ob->z + max_g_up && sfz > fz)
                                                        fz = sfz;
                                        }
                                }
                                else
                                        fz = opt_high_ceil ? tileheight[tx][ty].floorz : 0;

                                if (opt_high_ceil && IsOpenSpecialType(sp) &&
                                    !(tileheight[tx][ty].flags2 & TH2_HANGING) &&
                                    tileheight[tx][ty].sp_topz < tileheight[tx][ty].ceilz &&
                                    tileheight[tx][ty].sp_topz > fz &&
                                    tileheight[tx][ty].sp_topz <= ob->z + MAX_STEP_UP &&
                                    IsInsideQuarterFootprint(ob, tx, ty))
                                        fz = tileheight[tx][ty].sp_topz;

                                if (fz <= ob->z + max_g_up && fz > ground_z)
                                        ground_z = fz;
                        }
                        else if (opt_high_ceil && !(tilemap[tx][ty] & 0x80) && tilemap[tx][ty] != 64 &&
                                 !(tileheight[tx][ty].flags2 & TH2_HANGING) &&
                                 tileheight[tx][ty].sp_topz < tileheight[tx][ty].ceilz &&
                                 tileheight[tx][ty].sp_topz <= ob->z + MAX_STEP_UP &&
                                 tileheight[tx][ty].sp_topz > ground_z)
                        {
                                ground_z = tileheight[tx][ty].sp_topz;
                        }
                }
        }
        if (ground_z == -32000)
                ground_z = opt_high_ceil ? ob->z : 0;
        return ground_z;
}

static boolean ClipStep (objtype *ob, long xmove, long ymove, boolean *hit_wall)
{
        long    basex,basey;

        basex = ob->x;
        basey = ob->y;

        if (ob == player)
        {
                clip_ref_x = basex;
                clip_ref_y = basey;
                clip_has_ref = true;
        }

        ob->x = basex+xmove;
        ob->y = basey+ymove;
        if (TryMove (ob))
        {
                clip_has_ref = false;
                return true;
        }

#ifndef REMDEBUG
        if (noclip && ob->x > 2*TILEGLOBAL && ob->y > 2*TILEGLOBAL
                        && ob->x < (((long)(mapwidth-1))<<TILESHIFT)
                        && ob->y < (((long)(mapheight-1))<<TILESHIFT) )
        {
                clip_has_ref = false;
                return true;            // walk through walls
        }
#endif

        *hit_wall = true;

        ob->x = basex+xmove;
        ob->y = basey;
        if (TryMove (ob))
        {
                clip_has_ref = false;
                return true;
        }

        ob->x = basex;
        ob->y = basey+ymove;
        if (TryMove (ob))
        {
                clip_has_ref = false;
                return true;
        }

        ob->x = basex;
        ob->y = basey;
        clip_has_ref = false;
        return false;
}

void ClipMove (objtype *ob, long xmove, long ymove)
{
        long maxd = (xmove < 0 ? -xmove : xmove);
        long maxy = (ymove < 0 ? -ymove : ymove);
        int nsteps, i;
        long prevx = 0, prevy = 0;
        boolean hit_wall = false;
        boolean track_z = false;

        if (maxy > maxd) maxd = maxy;
        nsteps = (maxd > 0x3000L) ? (int)((maxd + 0x2FFFL) / 0x3000L) : 1;
        if (nsteps > 8) nsteps = 8;

        if (ob == player && ob->vz == 0)
        {
                short start_gz = CalcGroundZ(ob);
                if (ob->z <= start_gz + 2)
                        track_z = true;
        }

        for (i = 1; i <= nsteps; i++)
        {
                long tx = (xmove * (long)i) / (long)nsteps;
                long ty = (ymove * (long)i) / (long)nsteps;
                long sx = tx - prevx;
                long sy = ty - prevy;
                int old_tx, old_ty;
                prevx = tx;
                prevy = ty;
                old_tx = (int)(ob->x >> TILESHIFT);
                old_ty = (int)(ob->y >> TILESHIFT);

                if (!ClipStep(ob, sx, sy, &hit_wall))
                        break;

                if (track_z)
                {
                        short gz = CalcGroundZ(ob);
                        int new_tx = (int)(ob->x >> TILESHIFT);
                        int new_ty = (int)(ob->y >> TILESHIFT);
                        boolean on_slope =
                                ((unsigned)old_tx < (unsigned)mapwidth && (unsigned)old_ty < (unsigned)mapheight &&
                                 tileheight[old_tx][old_ty].special == CELL_SLOPE) ||
                                ((unsigned)new_tx < (unsigned)mapwidth && (unsigned)new_ty < (unsigned)mapheight &&
                                 tileheight[new_tx][new_ty].special == CELL_SLOPE);
                        if (gz > ob->z && gz <= ob->z + MAX_STEP_UP)
                                ob->z = gz;
                        else if (on_slope && gz < ob->z && ob->z - gz <= 32)
                                ob->z = gz;
                        else if (gz < ob->z)
                                track_z = false;
                }
        }

        if (hit_wall && !SD_SoundPlaying())
                SD_PlaySound (HITWALLSND);
}

//==========================================================================

/*
===================
=
= VictoryTile
=
===================
*/

void VictoryTile (void)
{
#ifndef SPEAR
        SpawnBJVictory ();
#endif

        gamestate.victoryflag = true;
}

/*
===================
=
= Thrust
=
===================
*/

void Thrust (int angle, long speed)
{
        long xmove,ymove;
        unsigned offset;


        //
        // ZERO FUNNY COUNTER IF MOVED!
        //
        #ifdef SPEAR
        if (speed)
                funnyticount = 0;
        #endif

        thrustspeed += speed;
//
// moving bounds speed
//
        if (speed >= (0x5800l*2))
                speed = (0x5800l*2)-1;

        xmove = FixedMul(speed,costable[angle]);
        ymove = -FixedMul(speed,sintable[angle]);

        ClipMove(player,xmove,ymove);

        player->tilex = (short)(player->x >> TILESHIFT);                // scale to tile values
        player->tiley = (short)(player->y >> TILESHIFT);

        offset = (player->tiley<<mapshift)+player->tilex;
        player->areanumber = *(mapsegs[0] + offset) -AREATILE;

        if (*(mapsegs[1] + offset) == EXITTILE)
                VictoryTile ();
}


/*
=============================================================================

                                                                ACTIONS

=============================================================================
*/


/*
===============
=
= Cmd_Fire
=
===============
*/

void Cmd_Fire (void)
{
        buttonheld[bt_attack] = true;

        gamestate.weaponframe = 0;

        player->state = &s_attack;

        gamestate.attackframe = 0;
        gamestate.attackcount =
                attackinfo[gamestate.weapon][gamestate.attackframe].tics;
        gamestate.weaponframe =
                attackinfo[gamestate.weapon][gamestate.attackframe].frame;
}

//===========================================================================

/*
===============
=
= Cmd_Use
=
===============
*/

void Cmd_Use (void)
{
        int                     checkx,checky,doornum,dir;
        boolean         elevatorok;

//
// find which cardinal direction the player is facing
//
        if (player->angle < ANGLES/8 || player->angle > 7*ANGLES/8)
        {
                checkx = player->tilex + 1;
                checky = player->tiley;
                dir = di_east;
                elevatorok = true;
        }
        else if (player->angle < 3*ANGLES/8)
        {
                checkx = player->tilex;
                checky = player->tiley-1;
                dir = di_north;
                elevatorok = false;
        }
        else if (player->angle < 5*ANGLES/8)
        {
                checkx = player->tilex - 1;
                checky = player->tiley;
                dir = di_west;
                elevatorok = true;
        }
        else
        {
                checkx = player->tilex;
                checky = player->tiley + 1;
                dir = di_south;
                elevatorok = false;
        }

        doornum = tilemap[checkx][checky];
        {
                int cur_door = ((unsigned)player->tilex < (unsigned)mapwidth &&
                                (unsigned)player->tiley < (unsigned)mapheight)
                               ? tilemap[player->tilex][player->tiley] : 0;
                if (!buttonheld[bt_use] && (cur_door & 0x80) &&
                    (doorobjlist[cur_door & 0x7f].action == dr_closed ||
                     doorobjlist[cur_door & 0x7f].action == dr_closing) &&
                    *(mapsegs[1]+(checky<<mapshift)+checkx) != PUSHABLETILE &&
                    doornum != ELEVATORTILE && !(doornum & 0x80) &&
                    !((unsigned)checkx < (unsigned)mapwidth && (unsigned)checky < (unsigned)mapheight &&
                      trapdoor_map[checkx][checky] > 0))
                {
                        buttonheld[bt_use] = true;
                        OperateDoor (cur_door & ~0x80);
                        return;
                }
        }
        if (*(mapsegs[1]+(checky<<mapshift)+checkx) == PUSHABLETILE)
        {
        //
        // pushable wall
        //

                PushWall (checkx,checky,dir);
                return;
        }
        if (!buttonheld[bt_use] && doornum == ELEVATORTILE && elevatorok)
        {
        //
        // use elevator
        //
                buttonheld[bt_use] = true;

                tilemap[checkx][checky]++;              // flip switch
                if (*(mapsegs[0]+(player->tiley<<mapshift)+player->tilex) == ALTELEVATORTILE)
                        playstate = ex_secretlevel;
                else
                        playstate = ex_completed;
                SD_PlaySound (LEVELDONESND);
                SD_WaitSoundDone();
        }
        else if (!buttonheld[bt_use] && doornum & 0x80)
        {
                buttonheld[bt_use] = true;
                OperateDoor (doornum & ~0x80);
        }
        else if (!buttonheld[bt_use] && checkx >= 0 && checkx < mapwidth &&
                 checky >= 0 && checky < mapheight && trapdoor_map[checkx][checky] > 0)
        {
                buttonheld[bt_use] = true;
                TriggerTrapdoor(trapdoor_map[checkx][checky] - 1, true);
        }
        else
                SD_PlaySound (DONOTHINGSND);
}

/*
=============================================================================

                                                   PLAYER CONTROL

=============================================================================
*/



/*
===============
=
= SpawnPlayer
=
===============
*/

void ResetTeleporterState (void)
{
        if (player)
        {
                int ptx = (int)player->tilex;
                int pty = (int)player->tiley;
                if (ptx >= 0 && ptx < mapwidth && pty >= 0 && pty < mapheight &&
                    teleport_map[ptx][pty].active)
                {
                        teleport_lock_tx = ptx;
                        teleport_lock_ty = pty;
                        return;
                }
        }
        teleport_lock_tx = -1;
        teleport_lock_ty = -1;
}

static void ExecuteTeleport (int dx, int dy, byte fizzle)
{
        word atile;
        if (dx < 0 || dx >= mapwidth || dy < 0 || dy >= mapheight)
                return;
        if (tilemap[dx][dy] != 0 && !(tilemap[dx][dy] & 0x80))
                return;

        if (fizzle == 1)
        {
                FinishPaletteShifts ();
                vbuf += screenofs;
                VW_Bar (0, 0, viewwidth, viewheight, 167);
                FizzleFade (screenofs, screenofs,
                            viewwidth, viewheight, 28, false);
                vbuf -= screenofs;
                fizzlein = true;
        }
        else if (fizzle == 2)
        {
                FinishPaletteShifts ();
                fizzlein = true;
        }

        player->x = ((long)dx << TILESHIFT) + 0x8000L;
        player->y = ((long)dy << TILESHIFT) + 0x8000L;
        player->tilex = (short)dx;
        player->tiley = (short)dy;
        player->z = opt_high_ceil ? tileheight[dx][dy].floorz : 0;
        player->vz = 0;
        player_eye_z = player->z + 32;
        cam_eye_x = player->x;
        cam_eye_y = player->y;
        cam_eye_z = player_eye_z;
        cam_blend = 0;
        plux = (word)(player->x >> UNSIGNEDSHIFT);
        pluy = (word)(player->y >> UNSIGNEDSHIFT);
        atile = *(mapsegs[0] + (dy << mapshift) + dx);
        if (atile >= AREATILE && atile < AREATILE + NUMAREAS)
                player->areanumber = (byte)(atile - AREATILE);

        teleport_lock_tx = dx;
        teleport_lock_ty = dy;
}

void TriggerDoorTeleport (int dtx, int dty)
{
        const teleport_t *tp;
        if (!player || (unsigned)dtx >= (unsigned)mapwidth || (unsigned)dty >= (unsigned)mapheight)
                return;
        tp = &teleport_map[dtx][dty];
        if (!tp->active)
                return;
        ExecuteTeleport (tp->dest_x, tp->dest_y, tp->fizzle);
}

static int trap_sw_lock_tx = -1;
static int trap_sw_lock_ty = -1;
static int trap_hurt_cd = 0;

void ResetFloorTrapState (void)
{
        trap_sw_lock_tx = -1;
        trap_sw_lock_ty = -1;
        trap_hurt_cd = 0;
}

static void TriggerTrapCell (int tx, int ty, byte mode, byte dmg)
{
        if ((unsigned)tx >= (unsigned)mapwidth || (unsigned)ty >= (unsigned)mapheight)
                return;
        if (tilemap[tx][ty] & 0x80)
        {
                int d = tilemap[tx][ty] & 0x7f;
                if (dmg > 0)
                        door_hazard_dmg[d] = dmg;
                if (mode == 1)
                {
                        door_hazard_disarmed[d] = 1;
                        if (doorobjlist[d].action == dr_closed || doorobjlist[d].action == dr_closing)
                                OpenDoor(d);
                }
                else
                {
                        door_hazard_disarmed[d] = 0;
                        if (doorobjlist[d].action == dr_open || doorobjlist[d].action == dr_opening)
                        {
                                if (door_hazard[d])
                                {
                                        doorobjlist[d].action = dr_closing;
                                        actorat[tx][ty] = 0;
                                        PlaySoundLocTile(CLOSEDOORSND, tx, ty);
                                }
                                else
                                        CloseDoor(d);
                        }
                        else if (!door_unopenable[d])
                                OpenDoor(d);
                }
        }
        else if (tilemap[tx][ty] == 0 && tileheight[tx][ty].special == CELL_PANEL)
        {
                if (dmg > 0)
                        panel_hazard_dmg[tx][ty] = dmg;
                if (mode == 1)
                        panel_hazard_map[tx][ty] |= 2;
                else
                {
                        panel_hazard_map[tx][ty] &= ~2;
                        if (panel_hazard_map[tx][ty] & 1)
                                PlaySoundLocTile(CLOSEDOORSND, tx, ty);
                }
        }
}

void CheckPlayerFloorTraps (void)
{
        int ptx, pty;

        if (!player)
                return;
        if (trap_hurt_cd > 0)
        {
                trap_hurt_cd -= (int)tics;
                if (trap_hurt_cd < 0) trap_hurt_cd = 0;
        }
        ptx = (int)player->tilex;
        pty = (int)player->tiley;
        if ((unsigned)ptx >= (unsigned)mapwidth || (unsigned)pty >= (unsigned)mapheight)
                return;

        if (trap_sw_lock_tx >= 0 && (ptx != trap_sw_lock_tx || pty != trap_sw_lock_ty))
        {
                trap_sw_lock_tx = -1;
                trap_sw_lock_ty = -1;
        }
        if (trap_switch_map[ptx][pty] > 0 && !(ptx == trap_sw_lock_tx && pty == trap_sw_lock_ty))
        {
                const trap_switch_t *sw = &trap_switches[trap_switch_map[ptx][pty] - 1];
                trap_sw_lock_tx = ptx;
                trap_sw_lock_ty = pty;
                if (sw->tgt_x < (byte)mapwidth && sw->tgt_y < (byte)mapheight)
                {
                        TriggerTrapCell((int)sw->tgt_x, (int)sw->tgt_y, sw->mode, sw->dmg);
                }
                else
                {
                        int tx, ty;
                        int x0 = (ptx >= 2) ? (ptx - 2) : 0;
                        int x1 = (ptx + 2 < mapwidth) ? (ptx + 2) : (mapwidth - 1);
                        int y0 = (pty >= 2) ? (pty - 2) : 0;
                        int y1 = (pty + 2 < mapheight) ? (pty + 2) : (mapheight - 1);
                        for (ty = y0; ty <= y1; ty++)
                                for (tx = x0; tx <= x1; tx++)
                                        TriggerTrapCell(tx, ty, sw->mode, sw->dmg);
                }
        }

        if (trap_hurt_cd == 0)
        {
                int x0 = (ptx > 0) ? (ptx - 1) : 0;
                int x1 = (ptx + 1 < mapwidth) ? (ptx + 1) : (mapwidth - 1);
                int y0 = (pty > 0) ? (pty - 1) : 0;
                int y1 = (pty + 1 < mapheight) ? (pty + 1) : (mapheight - 1);
                int tx, ty;
                for (ty = y0; ty <= y1 && trap_hurt_cd == 0; ty++)
                {
                        for (tx = x0; tx <= x1 && trap_hurt_cd == 0; tx++)
                        {
                                long cx = ((long)tx << TILESHIFT) + 0x8000L;
                                long cy = ((long)ty << TILESHIFT) + 0x8000L;
                                long dx = player->x - cx;
                                long dy = player->y - cy;
                                if (dx < 0) dx = -dx;
                                if (dy < 0) dy = -dy;
                                if (dx > 0xA000L || dy > 0xA000L)
                                        continue;

                                if (tilemap[tx][ty] & 0x80)
                                {
                                        int d = tilemap[tx][ty] & 0x7f;
                                        if (door_hazard[d] && !door_hazard_disarmed[d] && doorposition[d] < 0x8000u)
                                        {
                                                short d_fz = tileheight[tx][ty].floorz;
                                                short d_cz = tileheight[tx][ty].ceilz;
                                                if (player->z + 48 >= d_fz && player->z <= d_cz)
                                                {
                                                        int dmg = door_hazard_dmg[d] ? (int)door_hazard_dmg[d] : 15;
                                                        TakeDamage(dmg, NULL);
                                                        trap_hurt_cd = 28;
                                                }
                                        }
                                }
                                else if (tilemap[tx][ty] == 0 && tileheight[tx][ty].special == CELL_PANEL &&
                                         (panel_hazard_map[tx][ty] & 3) == 1)
                                {
                                        short fz = tileheight[tx][ty].floorz;
                                        short tz = tileheight[tx][ty].sp_topz;
                                        if (tz <= fz) tz = tileheight[tx][ty].ceilz;
                                        if (player->z + 48 >= fz && player->z <= tz)
                                        {
                                                int dmg = panel_hazard_dmg[tx][ty] ? (int)panel_hazard_dmg[tx][ty] : 15;
                                                TakeDamage(dmg, NULL);
                                                trap_hurt_cd = 28;
                                        }
                                }
                        }
                }
        }
}

void CheckPlayerTeleport (void)
{
        int ptx, pty;
        const teleport_t *tp;

        if (!player)
                return;
        ptx = (int)player->tilex;
        pty = (int)player->tiley;
        if (ptx < 0 || ptx >= mapwidth || pty < 0 || pty >= mapheight)
                return;

        if (teleport_lock_tx >= 0)
        {
                if (ptx == teleport_lock_tx && pty == teleport_lock_ty)
                        return;
                teleport_lock_tx = -1;
                teleport_lock_ty = -1;
        }

        tp = &teleport_map[ptx][pty];
        if (!tp->active || tp->on_open)
                return;
        if ((tilemap[ptx][pty] & 0x80) && actorat[ptx][pty] != NULL)
                return;

        ExecuteTeleport (tp->dest_x, tp->dest_y, tp->fizzle);
}

void SpawnPlayer (int tilex, int tiley, int dir)
{
        player->obclass = playerobj;
        player->active = ac_yes;
        player->tilex = tilex;
        player->tiley = tiley;
        player->areanumber = (byte) *(mapsegs[0]+(player->tiley<<mapshift)+player->tilex);
        player->x = ((long)tilex<<TILESHIFT)+TILEGLOBAL/2;
        player->y = ((long)tiley<<TILESHIFT)+TILEGLOBAL/2;
        player->state = &s_player;
        player->angle = (1-dir)*90;
        if (player->angle<0)
                player->angle += ANGLES;
        player->flags = FL_NEVERMARK;
        Thrust (0,0);                           // set some variables

        InitAreas ();
        ResetTeleporterState ();
}


//===========================================================================

/*
===============
=
= T_KnifeAttack
=
= Update player hands, and try to do damage when the proper frame is reached
=
===============
*/

void    KnifeAttack (objtype *ob)
{
        objtype *check,*closest;
        long    dist;

        SD_PlaySound (ATKKNIFESND);
// actually fire
        dist = 0x7fffffff;
        closest = NULL;
        for (check=ob->next ; check ; check=check->next)
                if ( (check->flags & FL_SHOOTABLE)
                && (check->flags & FL_VISABLE)
                && abs(check->viewx-centerx) < shootdelta
                )
                {
                        if (check->transx < dist)
                        {
                                dist = check->transx;
                                closest = check;
                        }
                }

        if (!closest || dist> 0x18000l)
        {
        // missed

                return;
        }

// hit something
        DamageActor (closest,US_RndT() >> 4);
}



void    GunAttack (objtype *ob)
{
        objtype *check,*closest,*oldclosest;
        int             damage;
        int             dx,dy,dist;
        long    viewdist;

        switch (gamestate.weapon)
        {
        case wp_pistol:
                SD_PlaySound (ATKPISTOLSND);
                break;
        case wp_machinegun:
                SD_PlaySound (ATKMACHINEGUNSND);
                break;
        case wp_chaingun:
                SD_PlaySound (ATKGATLINGSND);
                break;
        }

        madenoise = true;

//
// find potential targets
//
        viewdist = 0x7fffffffl;
        closest = NULL;

        while (1)
        {
                oldclosest = closest;

                for (check=ob->next ; check ; check=check->next)
                        if ((check->flags & FL_SHOOTABLE) && (check->flags & FL_VISABLE)
                                        && abs(check->viewx-centerx) < shootdelta)
                        {
                                if (check->transx < viewdist)
                                {
                                        viewdist = check->transx;
                                        closest = check;
                                }
                        }

                if (closest == oldclosest)
                        return;                                         // no more targets, all missed

        //
        // trace a line from player to enemey
        //
                if (CheckLine(closest))
                        break;
        }

//
// hit something
//
        dx = ABS(closest->tilex - player->tilex);
        dy = ABS(closest->tiley - player->tiley);
        dist = dx>dy ? dx:dy;
        if (dist<2)
                damage = US_RndT() / 4;
        else if (dist<4)
                damage = US_RndT() / 6;
        else
        {
                if ( (US_RndT() / 12) < dist)           // missed
                        return;
                damage = US_RndT() / 6;
        }
        DamageActor (closest,damage);
}

//===========================================================================

/*
===============
=
= VictorySpin
=
===============
*/

void VictorySpin (void)
{
        long    desty;

        if (player->angle > 270)
        {
                player->angle -= (short)(tics * 3);
                if (player->angle < 270)
                        player->angle = 270;
        }
        else if (player->angle < 270)
        {
                player->angle += (short)(tics * 3);
                if (player->angle > 270)
                        player->angle = 270;
        }

        desty = (((long)player->tiley-5)<<TILESHIFT)-0x3000;

        if (player->y > desty)
        {
                player->y -= tics*4096;
                if (player->y < desty)
                        player->y = desty;
        }
}


//===========================================================================

/*
===============
=
= T_Attack
=
===============
*/

void    T_Attack (objtype *ob)
{
        struct  atkinf  *cur;

        UpdateFace ();

        if (gamestate.victoryflag)              // watching the BJ actor
        {
                VictorySpin ();
                return;
        }

        if ( buttonstate[bt_use] && !buttonheld[bt_use] )
                buttonstate[bt_use] = false;

        if ( buttonstate[bt_attack] && !buttonheld[bt_attack])
                buttonstate[bt_attack] = false;

        ControlMovement (ob);
        if (gamestate.victoryflag)              // watching the BJ actor
                return;

        plux = (word) (player->x >> UNSIGNEDSHIFT);                     // scale to fit in unsigned
        pluy = (word) (player->y >> UNSIGNEDSHIFT);
        player->tilex = (short)(player->x >> TILESHIFT);                // scale to tile values
        player->tiley = (short)(player->y >> TILESHIFT);
        CheckPlayerTeleport ();
        CheckPlayerFloorTraps ();

//
// change frame and fire
//
        gamestate.attackcount -= (short) tics;
        while (gamestate.attackcount <= 0)
        {
                cur = &attackinfo[gamestate.weapon][gamestate.attackframe];
                switch (cur->attack)
                {
                case -1:
                        ob->state = &s_player;
                        if (!gamestate.ammo)
                        {
                                gamestate.weapon = wp_knife;
                                DrawWeapon ();
                        }
                        else
                        {
                                if (gamestate.weapon != gamestate.chosenweapon)
                                {
                                        gamestate.weapon = gamestate.chosenweapon;
                                        DrawWeapon ();
                                }
                        };
                        gamestate.attackframe = gamestate.weaponframe = 0;
                        return;

                case 4:
                        if (!gamestate.ammo)
                                break;
                        if (buttonstate[bt_attack])
                                gamestate.attackframe -= 2;
                case 1:
                        if (!gamestate.ammo)
                        {       // can only happen with chain gun
                                gamestate.attackframe++;
                                break;
                        }
                        GunAttack (ob);
                        if (!ammocheat)
                                gamestate.ammo--;
                        DrawAmmo ();
                        break;

                case 2:
                        KnifeAttack (ob);
                        break;

                case 3:
                        if (gamestate.ammo && buttonstate[bt_attack])
                                gamestate.attackframe -= 2;
                        break;
                }

                gamestate.attackcount += cur->tics;
                gamestate.attackframe++;
                gamestate.weaponframe =
                        attackinfo[gamestate.weapon][gamestate.attackframe].frame;
        }

}



//===========================================================================

static long cam_cur_dist = 0;

static boolean IsCamPosSafe (long x, long y, short eye_z, short *min_ceil, short *max_floor, boolean *hit_wall)
{
        static const long pad = 0x1800L;
        int ix, iy;

        *hit_wall = false;
        for (ix = -1; ix <= 1; ix += 2)
        {
                for (iy = -1; iy <= 1; iy += 2)
                {
                        long sx = x + ix * pad;
                        long sy = y + iy * pad;
                        int tx = (int)(sx >> TILESHIFT);
                        int ty = (int)(sy >> TILESHIFT);
                        byte t;
                        short fz;
                        if (tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
                        {
                                *hit_wall = true;
                                return false;
                        }
                        t = tilemap[tx][ty];
                        if (t != 0)
                        {
                                if (!(t & 0x80) || doorposition[t & 0x7f] < 0x8000)
                                {
                                        *hit_wall = true;
                                        return false;
                                }
                        }
                        fz = GetPointTileFloorZ(tx, ty, sx, sy);
                        if (fz > eye_z + 16)
                                return false;
                        if (fz > *max_floor)
                                *max_floor = fz;
                        if (!(tileheight[tx][ty].flags & TH_SKY))
                        {
                                short cz = GetPointTileCeilZ(tx, ty, sx, sy);
                                if (cz < eye_z + 16 || cz < *max_floor + 24)
                                        return false;
                                if (cz < *min_ceil)
                                        *min_ceil = cz;
                        }
                }
        }
        return true;
}

static boolean IsCamTileOpen (int cx, int cy, short ob_z)
{
        short n_cz;
        if (cx < 0 || cx >= mapwidth || cy < 0 || cy >= mapheight)
                return false;
        if (tilemap[cx][cy] != 0 &&
            (!(tilemap[cx][cy] & 0x80) || doorposition[tilemap[cx][cy] & 0x7f] < 0x8000))
                return false;
        if (tileheight[cx][cy].special == CELL_PILLAR)
                return false;
        if (opt_high_ceil && (tileheight[cx][cy].flags & TH_SKY))
                return true;
        n_cz = opt_high_ceil ? tileheight[cx][cy].ceilz : TILE_UNIT_HEIGHT;
        return (n_cz - ob_z >= 56);
}

static void UpdateThirdPersonCamera (objtype *ob)
{
        short dt = (short)(tics > 0 ? tics : 1);
        int tx = ob->tilex, ty = ob->tiley;
        boolean in_hall = false;
        short target_blend;
        long smooth_b;

        if (opt_thirdperson &&
            tx > 0 && tx < mapwidth - 1 && ty > 0 && ty < mapheight - 1 &&
            IsCamTileOpen(tx, ty, ob->z))
        {
                boolean pinched_x = !IsCamTileOpen(tx - 1, ty, ob->z) && !IsCamTileOpen(tx + 1, ty, ob->z);
                boolean pinched_y = !IsCamTileOpen(tx, ty - 1, ob->z) && !IsCamTileOpen(tx, ty + 1, ob->z);
                if (!pinched_x && !pinched_y)
                {
                        boolean has_room_2x2 = false;
                        int bx0, by0;
                        for (bx0 = tx - 1; bx0 <= tx && !has_room_2x2; bx0++)
                        {
                                for (by0 = ty - 1; by0 <= ty && !has_room_2x2; by0++)
                                {
                                        if (IsCamTileOpen(bx0, by0, ob->z) &&
                                            IsCamTileOpen(bx0 + 1, by0, ob->z) &&
                                            IsCamTileOpen(bx0, by0 + 1, ob->z) &&
                                            IsCamTileOpen(bx0 + 1, by0 + 1, ob->z))
                                                has_room_2x2 = true;
                                }
                        }
                        if (has_room_2x2)
                                in_hall = true;
                }
        }

        target_blend = in_hall ? 256 : 0;
        if (cam_blend < target_blend)
        {
                cam_blend += (short)(4 * dt);
                if (cam_blend > target_blend) cam_blend = target_blend;
        }
        else if (cam_blend > target_blend)
        {
                cam_blend -= (short)(6 * dt);
                if (cam_blend < target_blend) cam_blend = target_blend;
        }

        if (cam_blend <= 0)
        {
                cam_cur_dist = 0;
                cam_eye_x = ob->x;
                cam_eye_y = ob->y;
                cam_eye_z = player_eye_z;
                cam_auto_pitch = 0;
                return;
        }

        smooth_b = ((long)cam_blend * (long)cam_blend * (768L - 2L * (long)cam_blend)) >> 16;
        if (smooth_b < 0) smooth_b = 0;
        else if (smooth_b > 256) smooth_b = 256;

        {
                fixed c = costable[ob->angle];
                fixed s = sintable[ob->angle];
                long max_cap = (TILEGLOBAL * 9L) / 16L;
                long max_back = (max_cap * smooth_b) >> 8;
                long safe_d = 0, wall_d = max_back;
                int i;
                short target_z, cam_ceil = 256, cam_floor = ob->z, eff_blend;

                for (i = 1; i <= 12; i++)
                {
                        long d = (max_back * i) / 12;
                        long td = d + focallength;
                        long md = d + (focallength >> 1);
                        short step_ceil = 256, step_floor = ob->z;
                        boolean hw = false;
                        if (!IsCamPosSafe(ob->x - FixedMul(d, c), ob->y + FixedMul(d, s), player_eye_z, &step_ceil, &step_floor, &hw))
                        {
                                if (hw) wall_d = safe_d;
                                break;
                        }
                        if (!IsCamPosSafe(ob->x - FixedMul(md, c), ob->y + FixedMul(md, s), player_eye_z, &step_ceil, &step_floor, &hw))
                        {
                                if (hw) wall_d = safe_d;
                                break;
                        }
                        if (!IsCamPosSafe(ob->x - FixedMul(td, c), ob->y + FixedMul(td, s), player_eye_z, &step_ceil, &step_floor, &hw))
                        {
                                if (hw) wall_d = safe_d;
                                break;
                        }
                        safe_d = d;
                        cam_ceil = step_ceil;
                        cam_floor = step_floor;
                }

                if (wall_d < cam_cur_dist)
                        cam_cur_dist = wall_d;
                if (safe_d < cam_cur_dist)
                {
                        cam_cur_dist -= (TILEGLOBAL / 24L) * (long)dt;
                        if (cam_cur_dist < safe_d) cam_cur_dist = safe_d;
                }
                else if (safe_d > cam_cur_dist)
                {
                        cam_cur_dist += (TILEGLOBAL / 48L) * (long)dt;
                        if (cam_cur_dist > safe_d) cam_cur_dist = safe_d;
                }

                cam_eye_x = ob->x - FixedMul(cam_cur_dist, c);
                cam_eye_y = ob->y + FixedMul(cam_cur_dist, s);

                eff_blend = (max_cap > 0) ? (short)((cam_cur_dist * 256L) / max_cap) : 0;
                if (eff_blend > 256) eff_blend = 256;
                target_z = player_eye_z + (short)((12L * eff_blend) >> 8);
                if (target_z < cam_floor + 16)
                        target_z = cam_floor + 16;
                if (target_z > cam_ceil - 16)
                        target_z = cam_ceil - 16;
                if (target_z < player_eye_z)
                        target_z = player_eye_z;
                cam_eye_z = target_z;
                cam_auto_pitch = (short)((-6L * eff_blend) >> 8);
        }
}

/*
===============
=
= T_Player
=
===============
*/

void    T_Player (objtype *ob)
{
        if (gamestate.victoryflag)              // watching the BJ actor
        {
                VictorySpin ();
                return;
        }

        UpdateFace ();
        CheckWeaponChange ();

        if ( buttonstate[bt_use] )
                Cmd_Use ();

        if ( buttonstate[bt_attack] && !buttonheld[bt_attack])
                Cmd_Fire ();

        ControlMovement (ob);
        if (gamestate.victoryflag)              // watching the BJ actor
                return;

        plux = (word) (player->x >> UNSIGNEDSHIFT);                     // scale to fit in unsigned
        pluy = (word) (player->y >> UNSIGNEDSHIFT);
        player->tilex = (short)(player->x >> TILESHIFT);                // scale to tile values
        player->tiley = (short)(player->y >> TILESHIFT);
        CheckPlayerTeleport ();
        CheckPlayerFloorTraps ();

        {
                short ground_z = CalcGroundZ(ob);
                short target_eye;

                if (opt_floor_mode != 0 && (Keyboard[sc_J] || Keyboard[sc_E]) && ob->vz == 0 && ob->z <= ground_z)
                {
                        short head_cz = (tileheight[ob->tilex][ob->tiley].flags & TH_SKY)
                                        ? 1000 : GetPointTileCeilZ(ob->tilex, ob->tiley, ob->x, ob->y);
                        if (head_cz - ob->z >= 64)
                                ob->vz = 11; // peak +36 units in 12 tics: Run+Jump crosses 64-unit gap, lands on +32, cannot reach +64
                }

                if (ob->z > ground_z || ob->vz > 0)
                {
                        short dt = (short)(tics > 0 ? tics : 1);
                        short st;
                        for (st = 0; st < dt; st++)
                        {
                                ob->z += ob->vz;
                                ob->vz -= 2;
                                if (ob->vz < -14) ob->vz = -14;
                                if (ob->z <= ground_z && ob->vz <= 0)
                                {
                                        ob->z = ground_z;
                                        ob->vz = 0;
                                        break;
                                }
                        }
                }
                else if (ob->z < ground_z)
                {
                        ob->z = ground_z;
                        ob->vz = 0;
                }

                target_eye = ob->z + 32;
                if (player_eye_z < target_eye)
                {
                        player_eye_z += (short)(4 * (tics > 0 ? tics : 1));
                        if (player_eye_z > target_eye) player_eye_z = target_eye;
                }
                else if (player_eye_z > target_eye)
                {
                        player_eye_z -= (short)(6 * (tics > 0 ? tics : 1));
                        if (player_eye_z < target_eye) player_eye_z = target_eye;
                }
        }

        {
                short dt = (short)(tics > 0 ? tics : 1);
                if (Keyboard[sc_PgUp])
                {
                        player_pitch += (short)(4 * dt);
                        if (player_pitch > 88) player_pitch = 88;
                }
                if (Keyboard[sc_PgDn])
                {
                        player_pitch -= (short)(4 * dt);
                        if (player_pitch < -88) player_pitch = -88;
                }
                if (Keyboard[sc_Home])
                        player_pitch = 0;
        }

        UpdateThirdPersonCamera (ob);
}


