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

        vbuf = (byte *)(0xa0000 + PAGE1START+(200-STATUSLINES)*SCREENWIDTH);
        LatchDrawPic (x,y,picnum);
        vbuf = (byte *)(0xa0000 + PAGE2START+(200-STATUSLINES)*SCREENWIDTH);
        LatchDrawPic (x,y,picnum);
        vbuf = (byte *)(0xa0000 + PAGE3START+(200-STATUSLINES)*SCREENWIDTH);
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
						else return false;
					}
					if (!check || check >= objlist)
					{
						byte sp = tileheight[x][y].special;
						long cx = ob->x, cy = ob->y;
						int cur_tx = (int)(ob->x >> TILESHIFT);
						int cur_ty = (int)(ob->y >> TILESHIFT);
						short fz, cz, eff_z = ob->z;
						if (sp == CELL_STAIR1_4 || sp == CELL_STAIR5_8 || sp == CELL_SLOPE ||
						    (tileheight[x][y].flags & TH_SLOPE_CEIL))
						{
							long tx0 = (long)x << TILESHIFT, ty0 = (long)y << TILESHIFT;
							if (cx < tx0) cx = tx0; else if (cx > tx0 + 0xffffL) cx = tx0 + 0xffffL;
							if (cy < ty0) cy = ty0; else if (cy > ty0 + 0xffffL) cy = ty0 + 0xffffL;
						}
						cz = opt_high_ceil ? ((tileheight[x][y].flags & TH_SKY) ? 1000 : GetPointTileCeilZ(x, y, cx, cy)) : TILE_UNIT_HEIGHT;
						if (opt_high_ceil && !(tileheight[x][y].flags & TH_SKY) && (tileheight[x][y].flags & TH_ARCH_CUTOUT))
							cz += 32;
						if (sp == CELL_STAIR1_4 || sp == CELL_STAIR5_8 || sp == CELL_SLOPE)
							fz = GetPointTileFloorZ(x, y, cx, cy);
						else
							fz = tileheight[x][y].floorz;
						if (cur_tx >= 0 && cur_tx < mapwidth && cur_ty >= 0 && cur_ty < mapheight &&
						    tileheight[cur_tx][cur_ty].special == CELL_SLOPE)
						{
							long otx0 = (long)cur_tx << TILESHIFT, oty0 = (long)cur_ty << TILESHIFT;
							long px = (x > cur_tx) ? (otx0 + 0xffffL) : ((x < cur_tx) ? otx0 : ob->x);
							long py = (y > cur_ty) ? (oty0 + 0xffffL) : ((y < cur_ty) ? oty0 : ob->y);
							short ramp_z = GetPointTileFloorZ(cur_tx, cur_ty, px, py);
							if (ramp_z > eff_z && ramp_z - ob->z <= 32)
								eff_z = ramp_z;
						}
						if (fz - eff_z > MAX_STEP_UP || cz - fz < MIN_HEADROOM || cz - ob->z < MIN_HEADROOM)
						{
							if (clip_has_ref && ob == player)
							{
								long old_d2 = DistSqToTileRect(clip_ref_x, clip_ref_y, x, y);
								long new_d2 = DistSqToTileRect(ob->x, ob->y, x, y);
								long pad = (long)(PLAYERSIZE >> 8);
								if (old_d2 <= pad * pad * 2L && new_d2 >= old_d2)
									continue;
							}
							return false;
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

        return true;
}


/*
===================
=
= ClipMove
=
===================
*/

void ClipMove (objtype *ob, long xmove, long ymove)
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
                return;
        }

#ifndef REMDEBUG
        if (noclip && ob->x > 2*TILEGLOBAL && ob->y > 2*TILEGLOBAL
                        && ob->x < (((long)(mapwidth-1))<<TILESHIFT)
                        && ob->y < (((long)(mapheight-1))<<TILESHIFT) )
        {
                clip_has_ref = false;
                return;         // walk through walls
        }
#endif

        if (!SD_SoundPlaying())
                SD_PlaySound (HITWALLSND);

        ob->x = basex+xmove;
        ob->y = basey;
        if (TryMove (ob))
        {
                clip_has_ref = false;
                return;
        }

        ob->x = basex;
        ob->y = basey+ymove;
        if (TryMove (ob))
        {
                clip_has_ref = false;
                return;
        }

        ob->x = basex;
        ob->y = basey;
        clip_has_ref = false;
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
        if (speed >= MINDIST*2)
                speed = MINDIST*2-1;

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

static void UpdateThirdPersonCamera (objtype *ob)
{
        short dt = (short)(tics > 0 ? tics : 1);
        int tx = ob->tilex, ty = ob->tiley;
        boolean in_hall = false;
        short target_blend;
        long smooth_b;

        if (opt_thirdperson && opt_high_ceil &&
            tx > 0 && tx < mapwidth - 1 && ty > 0 && ty < mapheight - 1 &&
            tilemap[tx][ty] == 0 && !(tileheight[tx][ty].flags & TH_ARCH_CUTOUT))
        {
                boolean sky = ((tileheight[tx][ty].flags & TH_SKY) != 0);
                if (sky || (tileheight[tx][ty].ceilz - ob->z >= 88))
                {
                        boolean has_room_3x3 = false;
                        int bx0, by0;
                        for (bx0 = tx - 2; bx0 <= tx && !has_room_3x3; bx0++)
                        {
                                for (by0 = ty - 2; by0 <= ty && !has_room_3x3; by0++)
                                {
                                        int ix, iy, ok_cnt = 0;
                                        if (bx0 < 1 || by0 < 1 || bx0 + 2 >= mapwidth - 1 || by0 + 2 >= mapheight - 1)
                                                continue;
                                        for (ix = 0; ix < 3; ix++)
                                        {
                                                for (iy = 0; iy < 3; iy++)
                                                {
                                                        int cx = bx0 + ix, cy = by0 + iy;
                                                        if (tilemap[cx][cy] == 0 &&
                                                            !(tileheight[cx][cy].flags & TH_ARCH_CUTOUT) &&
                                                            ((tileheight[cx][cy].flags & TH_SKY) ||
                                                             (tileheight[cx][cy].ceilz - ob->z >= 88)))
                                                                ok_cnt++;
                                                }
                                        }
                                        if (ok_cnt >= 8)
                                                has_room_3x3 = true;
                                }
                        }
                        if (has_room_3x3)
                        {
                                boolean tight_adj = false;
                                int dx_n, dy_n;
                                for (dx_n = -1; dx_n <= 1 && !tight_adj; dx_n++)
                                {
                                        for (dy_n = -1; dy_n <= 1; dy_n++)
                                        {
                                                int ntx, nty;
                                                if ((dx_n && dy_n) || (!dx_n && !dy_n))
                                                        continue;
                                                ntx = tx + dx_n;
                                                nty = ty + dy_n;
                                                if (tilemap[ntx][nty] == 0 &&
                                                    !(tileheight[ntx][nty].flags & TH_SKY) &&
                                                    (tileheight[ntx][nty].ceilz - ob->z < 88))
                                                        tight_adj = true;
                                        }
                                }
                                if (!tight_adj)
                                        in_hall = true;
                        }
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

        {
                int xl = (ob->x - PLAYERSIZE) >> TILESHIFT;
                int yl = (ob->y - PLAYERSIZE) >> TILESHIFT;
                int xh = (ob->x + PLAYERSIZE) >> TILESHIFT;
                int yh = (ob->y + PLAYERSIZE) >> TILESHIFT;
                int tx, ty;
                short ground_z = -32000;
                short target_eye;

                if (xl < 0) xl = 0;
                if (yl < 0) yl = 0;
                if (xh >= mapwidth) xh = mapwidth - 1;
                if (yh >= mapheight) yh = mapheight - 1;

                for (ty = yl; ty <= yh; ty++)
                {
                        for (tx = xl; tx <= xh; tx++)
                        {
                                if (tilemap[tx][ty] == 0 || (tilemap[tx][ty] & 0x80))
                                {
                                        byte sp = tileheight[tx][ty].special;
                                        short fz;
                                        if (sp == CELL_STAIR1_4 || sp == CELL_STAIR5_8 || sp == CELL_SLOPE)
                                        {
                                                long cx = ob->x, cy = ob->y;
                                                long tx0 = (long)tx << TILESHIFT, ty0 = (long)ty << TILESHIFT;
                                                if (cx < tx0) cx = tx0; else if (cx > tx0 + 0xffffL) cx = tx0 + 0xffffL;
                                                if (cy < ty0) cy = ty0; else if (cy > ty0 + 0xffffL) cy = ty0 + 0xffffL;
                                                fz = GetPointTileFloorZ(tx, ty, cx, cy);
                                        }
                                        else
                                                fz = tileheight[tx][ty].floorz;
                                        if (fz <= ob->z + MAX_STEP_UP && fz > ground_z)
                                                ground_z = fz;
                                }
                        }
                }
                if (ground_z == -32000)
                        ground_z = tileheight[ob->tilex][ob->tiley].floorz;

                if (ob->z > ground_z)
                {
                        short dt = (short)(tics > 0 ? tics : 1);
                        ob->vz -= (short)(2 * dt);
                        if (ob->vz < -16) ob->vz = -16;
                        ob->z += (short)(ob->vz * dt);
                        if (ob->z <= ground_z)
                        {
                                ob->z = ground_z;
                                ob->vz = 0;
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


