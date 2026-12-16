// WL_ACT1.C

#include "WL_DEF.H"
#pragma hdrstop

/*
=============================================================================

                                                        STATICS

=============================================================================
*/


statobj_t       statobjlist[MAXSTATS];
statobj_t       *laststatobj;


struct
{
        short           picnum;
        stat_t  type;
} statinfo[] =
{
{SPR_STAT_0},                                   // puddle          spr1v
{SPR_STAT_1,block},                             // Green Barrel    "
{SPR_STAT_2,block},                             // Table/chairs    "
{SPR_STAT_3,block},                             // Floor lamp      "
{SPR_STAT_4},                                   // Chandelier      "
{SPR_STAT_5,block},                             // Hanged man      "
{SPR_STAT_6,bo_alpo},                   // Bad food        "
{SPR_STAT_7,block},                             // Red pillar      "
//
// NEW PAGE
//
{SPR_STAT_8,block},                             // Tree            spr2v
{SPR_STAT_9},                                   // Skeleton flat   "
{SPR_STAT_10,block},                    // Sink            " (SOD:gibs)
{SPR_STAT_11,block},                    // Potted plant    "
{SPR_STAT_12,block},                    // Urn             "
{SPR_STAT_13,block},                    // Bare table      "
{SPR_STAT_14},                                  // Ceiling light   "
#ifndef SPEAR
{SPR_STAT_15},                                  // Kitchen stuff   "
#else
{SPR_STAT_15,block},                    // Gibs!
#endif
//
// NEW PAGE
//
{SPR_STAT_16,block},                    // suit of armor   spr3v
{SPR_STAT_17,block},                    // Hanging cage    "
{SPR_STAT_18,block},                    // SkeletoninCage  "
{SPR_STAT_19},                                  // Skeleton relax  "
{SPR_STAT_20,bo_key1},                  // Key 1           "
{SPR_STAT_21,bo_key2},                  // Key 2           "
{SPR_STAT_22,block},                    // stuff                                (SOD:gibs)
{SPR_STAT_23},                                  // stuff
//
// NEW PAGE
//
{SPR_STAT_24,bo_food},                  // Good food       spr4v
{SPR_STAT_25,bo_firstaid},              // First aid       "
{SPR_STAT_26,bo_clip},                  // Clip            "
{SPR_STAT_27,bo_machinegun},    // Machine gun     "
{SPR_STAT_28,bo_chaingun},              // Gatling gun     "
{SPR_STAT_29,bo_cross},                 // Cross           "
{SPR_STAT_30,bo_chalice},               // Chalice         "
{SPR_STAT_31,bo_bible},                 // Bible           "
//
// NEW PAGE
//
{SPR_STAT_32,bo_crown},                 // crown           spr5v
{SPR_STAT_33,bo_fullheal},              // one up          "
{SPR_STAT_34,bo_gibs},                  // gibs            "
{SPR_STAT_35,block},                    // barrel          "
{SPR_STAT_36,block},                    // well            "
{SPR_STAT_37,block},                    // Empty well      "
{SPR_STAT_38,bo_gibs},                  // Gibs 2          "
{SPR_STAT_39,block},                    // flag                         "
//
// NEW PAGE
//
#ifndef SPEAR
{SPR_STAT_40,block},                    // Call Apogee          spr7v
#else
{SPR_STAT_40},                                  // Red light
#endif
//
// NEW PAGE
//
{SPR_STAT_41},                                  // junk            "
{SPR_STAT_42},                                  // junk                    "
{SPR_STAT_43},                                  // junk            "
#ifndef SPEAR
{SPR_STAT_44},                                  // pots            "
#else
{SPR_STAT_44,block},                    // Gibs!
#endif
{SPR_STAT_45,block},                    // stove           " (SOD:gibs)
{SPR_STAT_46,block},                    // spears          " (SOD:gibs)
{SPR_STAT_47},                                  // vines                        "
//
// NEW PAGE
//
#ifdef SPEAR
{SPR_STAT_48,block},                    // marble pillar
{SPR_STAT_49,bo_25clip},                // bonus 25 clip
{SPR_STAT_50,block},                    // truck
{SPR_STAT_51,bo_spear},                 // SPEAR OF DESTINY!
#endif

{SPR_STAT_26,bo_clip2},                 // Clip            "
{-1}                                                    // terminator
};

short GetStaticSpritePic (int stat_idx)
{
        int cnt = (int)(sizeof(statinfo) / sizeof(statinfo[0])) - 1;
        if (stat_idx < 0 || stat_idx >= cnt)
                return -1;
        return statinfo[stat_idx].picnum;
}

short GetPanelSpritePic (word pid, int phase)
{
        short base_sh;
        int max_spr;
        if (pid == 0)
                return -1;
        if (pid < 1000)
                base_sh = GetStaticSpritePic((int)pid - 1);
        else
                base_sh = (short)(pid - 1000);
        max_spr = PMSoundStart - PMSpriteStart;
        if (base_sh < 0 || (max_spr > 0 && base_sh >= max_spr))
                return -1;
        return ResolveAnimatedShape(base_sh, phase);
}

/*
===============
=
= InitStaticList
=
===============
*/

void InitStaticList (void)
{
        laststatobj = &statobjlist[0];
}



/*
===============
=
= SpawnStatic
=
===============
*/

static void InitBaseStatObj (fixed wx, fixed wy, short shapenum, byte z_mode, byte rot_lock, boolean is_custom, boolean is_blocking)
{
        int tilex = (int)(wx >> TILESHIFT);
        int tiley = (int)(wy >> TILESHIFT);
        boolean at_center;
        if (tilex < 0) tilex = 0; else if (tilex >= mapwidth) tilex = mapwidth - 1;
        if (tiley < 0) tiley = 0; else if (tiley >= mapheight) tiley = mapheight - 1;
        at_center = (((wx & 0xffffL) == 0x8000L) && ((wy & 0xffffL) == 0x8000L));

        laststatobj->shapenum = shapenum;
        laststatobj->tilex = (byte)tilex;
        laststatobj->tiley = (byte)tiley;
        laststatobj->visspot = &spotvis[tilex][tiley];
        laststatobj->wx = wx;
        laststatobj->wy = wy;
        laststatobj->wz = 0;
        laststatobj->rot_lock = rot_lock;
        laststatobj->z_mode = z_mode;
        laststatobj->custom_pos = (byte)((is_custom || !at_center || rot_lock != 0 || z_mode != 0) ? 1 : 0);
        if (z_mode != 0)
                laststatobj->custom_pos |= 2;
        if (is_blocking)
        {
                laststatobj->custom_pos |= 4;
                if (!(laststatobj->custom_pos & 1) && tilemap[tilex][tiley] == 0 &&
                    tileheight[tilex][tiley].special == CELL_NORMAL)
                        actorat[tilex][tiley] = (objtype *) 64;
        }
        laststatobj->flags = 0;
}

static void AdjustSpawnCenterForCell (int tilex, int tiley, fixed *pwx, fixed *pwy, boolean *pneed_custom)
{
        fixed wx = ((long)tilex << TILESHIFT) + 0x8000L;
        fixed wy = ((long)tiley << TILESHIFT) + 0x8000L;
        boolean need_custom = false;
        if ((unsigned)tilex < (unsigned)mapwidth && (unsigned)tiley < (unsigned)mapheight)
        {
                byte sp = tileheight[tilex][tiley].special;
                if (tilemap[tilex][tiley] != 0 || sp != CELL_NORMAL)
                        need_custom = true;
                if (sp == CELL_WALL_NICHE)
                {
                        int ndir = (tileheight[tilex][tiley].flags & TH_DIR_MASK) >> 1;
                        if (ndir == 0)      wy = ((long)tiley << TILESHIFT) + 0x4000L;
                        else if (ndir == 1) wx = ((long)tilex << TILESHIFT) + 0xC000L;
                        else if (ndir == 2) wy = ((long)tiley << TILESHIFT) + 0xC000L;
                        else                wx = ((long)tilex << TILESHIFT) + 0x4000L;
                }
                else if (sp == CELL_DIAG45)
                {
                        byte df = tilefillet[tilex][tiley];
                        if (df == FILLET_NW)      { wx = ((long)tilex << TILESHIFT) + 0xB800L; wy = ((long)tiley << TILESHIFT) + 0xB800L; }
                        else if (df == FILLET_NE) { wx = ((long)tilex << TILESHIFT) + 0x4800L; wy = ((long)tiley << TILESHIFT) + 0xB800L; }
                        else if (df == FILLET_SW) { wx = ((long)tilex << TILESHIFT) + 0xB800L; wy = ((long)tiley << TILESHIFT) + 0x4800L; }
                        else if (df == FILLET_SE) { wx = ((long)tilex << TILESHIFT) + 0x4800L; wy = ((long)tiley << TILESHIFT) + 0x4800L; }
                }
        }
        *pwx = wx;
        *pwy = wy;
        *pneed_custom = need_custom;
}

void SpawnCustomStaticAt (fixed wx, fixed wy, int shapenum, byte z_mode, byte rot_lock, boolean is_custom)
{
        int max_spr = PMSoundStart - PMSpriteStart;
        boolean is_block;
        if (shapenum < 0 || (max_spr > 0 && shapenum >= max_spr))
                return;
        is_block = (GetCustomSpriteFlags((short)shapenum) & SPR_ANIM_BLOCK) ? true : false;
        InitBaseStatObj (wx, wy, (short)shapenum, z_mode, rot_lock, is_custom, is_block);
        laststatobj++;
        if (laststatobj == &statobjlist[MAXSTATS])
                Quit ("Too many static objects!\n");
}

void SpawnCustomStatic (int tilex, int tiley, int shapenum)
{
        fixed wx, wy;
        boolean need_custom;
        AdjustSpawnCenterForCell (tilex, tiley, &wx, &wy, &need_custom);
        SpawnCustomStaticAt (wx, wy, shapenum, 0, 0, need_custom);
}

void SpawnStaticAt (fixed wx, fixed wy, int type, byte z_mode, byte rot_lock, boolean is_custom)
{
        boolean is_block = (statinfo[type].type == block) ? true : false;
        InitBaseStatObj (wx, wy, statinfo[type].picnum, z_mode, rot_lock, is_custom, is_block);

        switch (statinfo[type].type)
        {
        case block:
        case dressing:
                laststatobj->flags = 0;
                break;

        case    bo_cross:
        case    bo_chalice:
        case    bo_bible:
        case    bo_crown:
        case    bo_fullheal:
                if (!loadedgame)
                  gamestate.treasuretotal++;

        case    bo_firstaid:
        case    bo_key1:
        case    bo_key2:
        case    bo_key3:
        case    bo_key4:
        case    bo_clip:
        case    bo_25clip:
        case    bo_machinegun:
        case    bo_chaingun:
        case    bo_food:
        case    bo_alpo:
        case    bo_gibs:
        case    bo_spear:
                laststatobj->flags = FL_BONUS;
                laststatobj->itemnumber = statinfo[type].type;
                break;
        }

        laststatobj++;

        if (laststatobj == &statobjlist[MAXSTATS])
                Quit ("Too many static objects!\n");
}

void SpawnStatic (int tilex, int tiley, int type)
{
        fixed wx, wy;
        boolean need_custom;
        AdjustSpawnCenterForCell (tilex, tiley, &wx, &wy, &need_custom);
        SpawnStaticAt (wx, wy, type, 0, 0, need_custom);
}


/*
===============
=
= PlaceItemType
=
= Called during game play to drop actors' items.  It finds the proper
= item number based on the item type (bo_???).  If there are no free item
= spots, nothing is done.
=
===============
*/

void PlaceItemType (int itemtype, int tilex, int tiley)
{
        int                     type;
        statobj_t       *spot;

//
// find the item number
//
        for (type=0 ;  ; type++)
        {
                if (statinfo[type].picnum == -1)                // end of list
                        Quit ("PlaceItemType: couldn't find type!");
                if (statinfo[type].type == itemtype)
                        break;
        }

//
// find a spot in statobjlist to put it in
//
        for (spot=&statobjlist[0] ; ; spot++)
        {
                if (spot==laststatobj)
                {
                        if (spot == &statobjlist[MAXSTATS])
                                return;                                                 // no free spots
                        laststatobj++;                                          // space at end
                        break;
                }

                if (spot->shapenum == -1)                               // -1 is a free spot
                        break;
        }
//
// place it
//
        spot->shapenum = statinfo[type].picnum;
        spot->tilex = tilex;
        spot->tiley = tiley;
        spot->visspot = &spotvis[tilex][tiley];
        spot->wx = ((long)tilex << TILESHIFT) + 0x8000L;
        spot->wy = ((long)tiley << TILESHIFT) + 0x8000L;
        spot->wz = 0;
        spot->rot_lock = 0;
        spot->z_mode = 0;
        spot->custom_pos = 0;
        spot->flags = FL_BONUS;
        spot->itemnumber = statinfo[type].type;
}



/*
=============================================================================

                                                        DOORS

doorobjlist[] holds most of the information for the doors

doorposition[] holds the amount the door is open, ranging from 0 to 0xffff
        this is directly accessed by AsmRefresh during rendering

The number of doors is limited to 64 because a spot in tilemap holds the
        door number in the low 6 bits, with the high bit meaning a door center
        and bit 6 meaning a door side tile

Open doors conect two areas, so sounds will travel between them and sight
        will be checked when the player is in a connected area.

Areaconnect is incremented/decremented by each door. If >0 they connect

Every time a door opens or closes the areabyplayer matrix gets recalculated.
        An area is true if it connects with the player's current spor.

=============================================================================
*/

#define DOORWIDTH       0x7800
#define OPENTICS        300

doorobj_t       doorobjlist[MAXDOORS],*lastdoorobj;
short                   doornum;

word doorposition[MAXDOORS];            // leading edge of door 0=closed
                                                                                // 0xffff = fully open
signed char doorswingdir[MAXDOORS];
byte dooredge[MAXDOORS];
byte swing_adj[MAPSIZE][MAPSIZE];
byte door_unopenable[MAXDOORS];
byte door_hazard[MAXDOORS];
byte door_hazard_dmg[MAXDOORS];
byte door_trap_hold[MAXDOORS];
byte door_hazard_disarmed[MAXDOORS];

byte            areaconnect[NUMAREAS][NUMAREAS];

boolean         areabyplayer[NUMAREAS];


/*
==============
=
= ConnectAreas
=
= Scans outward from playerarea, marking all connected areas
=
==============
*/

void RecursiveConnect (int areanumber)
{
        int     i;

        for (i=0;i<NUMAREAS;i++)
        {
                if (areaconnect[areanumber][i] && !areabyplayer[i])
                {
                        areabyplayer[i] = true;
                        RecursiveConnect (i);
                }
        }
}


void ConnectAreas (void)
{
        memset (areabyplayer,0,sizeof(areabyplayer));
        areabyplayer[player->areanumber] = true;
        RecursiveConnect (player->areanumber);
}


void InitAreas (void)
{
        if (player->areanumber < NUMAREAS)
        {
                memset (areabyplayer,0,sizeof(areabyplayer));
                areabyplayer[player->areanumber] = true;
        }
}



/*
===============
=
= InitDoorList
=
===============
*/

void InitDoorList (void)
{
        memset (areabyplayer,0,sizeof(areabyplayer));
        memset (areaconnect,0,sizeof(areaconnect));
        memset (doorswingdir,0,sizeof(doorswingdir));
        memset (dooredge,0,sizeof(dooredge));
        memset (swing_adj,0,sizeof(swing_adj));
        memset (door_unopenable,0,sizeof(door_unopenable));
        memset (door_hazard,0,sizeof(door_hazard));
        memset (door_hazard_dmg,0,sizeof(door_hazard_dmg));
        memset (door_trap_hold,0,sizeof(door_trap_hold));
        memset (door_hazard_disarmed,0,sizeof(door_hazard_disarmed));

        lastdoorobj = &doorobjlist[0];
        doornum = 0;
}


/*
===============
=
= SpawnDoor
=
===============
*/

void SpawnDoor (int tilex, int tiley, boolean vertical, int lock)
{
        word *map;

        if (doornum==MAXDOORS)
                Quit ("64+ doors on level!");

        doorposition[doornum] = 0;              // doors start out fully closed
        lastdoorobj->tilex = tilex;
        lastdoorobj->tiley = tiley;
        lastdoorobj->vertical = vertical;
        lastdoorobj->lock = lock;
        lastdoorobj->action = dr_closed;
        doorswingdir[doornum] = 0;

        actorat[tilex][tiley] = (objtype *) (doornum | 0x80);   // consider it a solid wall

//
// make the door tile a special tile, and mark the adjacent tiles
// for door sides
//
        tilemap[tilex][tiley] = doornum | 0x80;
        map = mapsegs[0] + (tiley<<mapshift) +tilex;
        if (vertical)
        {
                *map = *(map-1);                        // set area number
                tilemap[tilex][tiley-1] |= 0x40;
                tilemap[tilex][tiley+1] |= 0x40;
        }
        else
        {
                *map = *(map-mapwidth);                                 // set area number
                tilemap[tilex-1][tiley] |= 0x40;
                tilemap[tilex+1][tiley] |= 0x40;
        }

        doornum++;
        lastdoorobj++;
}

//===========================================================================

/*
=====================
=
= OpenDoor
=
=====================
*/

void OpenDoor (int door)
{
        if (doorobjlist[door].action == dr_open)
                doorobjlist[door].ticcount = 0;                 // reset open time
        else
        {
                int dtx = doorobjlist[door].tilex;
                int dty = doorobjlist[door].tiley;
                byte dsp = tileheight[dtx][dty].special;
                if (dsp == CELL_DOOR_SWING || dsp == CELL_DOOR_PIVOT)
                {
                        doorswingdir[door] = (dsp == CELL_DOOR_PIVOT && dooredge[door] == 2)
                                             ? 0 : ((dooredge[door] == 0) ? -1 : 1);
                        if (doorswingdir[door] != 0)
                        {
                                int ax = doorobjlist[door].vertical ? (dtx + doorswingdir[door]) : dtx;
                                int ay = doorobjlist[door].vertical ? dty : (dty + doorswingdir[door]);
                                if (ax >= 0 && ax < mapwidth && ay >= 0 && ay < mapheight)
                                        swing_adj[ax][ay] = (byte)(door + 1);
                        }
                }
                doorobjlist[door].action = dr_opening;  // start it opening
        }
}


/*
=====================
=
= CloseDoor
=
=====================
*/

void CloseDoor (int door)
{
        int     tilex,tiley,area;
        objtype *check;

//
// don't close on anything solid
//
        tilex = doorobjlist[door].tilex;
        tiley = doorobjlist[door].tiley;

        if (!door_hazard[door])
        {
                if (actorat[tilex][tiley])
                        return;

                if (player->tilex == tilex && player->tiley == tiley)
                        return;

                if (doorobjlist[door].vertical)
                {
                        if ( player->tiley == tiley )
                        {
                                if ( ((player->x+MINDIST) >>TILESHIFT) == tilex )
                                        return;
                                if ( ((player->x-MINDIST) >>TILESHIFT) == tilex )
                                        return;
                        }
                        check = actorat[tilex-1][tiley];
                        if (check && ((check->x+MINDIST) >> TILESHIFT) == tilex )
                                return;
                        check = actorat[tilex+1][tiley];
                        if (check && ((check->x-MINDIST) >> TILESHIFT) == tilex )
                                return;
                }
                else if (!doorobjlist[door].vertical)
                {
                        if (player->tilex == tilex)
                        {
                                if ( ((player->y+MINDIST) >>TILESHIFT) == tiley )
                                        return;
                                if ( ((player->y-MINDIST) >>TILESHIFT) == tiley )
                                        return;
                        }
                        check = actorat[tilex][tiley-1];
                        if (check && ((check->y+MINDIST) >> TILESHIFT) == tiley )
                                return;
                        check = actorat[tilex][tiley+1];
                        if (check && ((check->y-MINDIST) >> TILESHIFT) == tiley )
                                return;
                }
        }


//
// play door sound if in a connected area
//
        area = *(mapsegs[0] + (doorobjlist[door].tiley<<mapshift)
                        +doorobjlist[door].tilex)-AREATILE;
        if (areabyplayer[area])
        {
                PlaySoundLocTile(CLOSEDOORSND,doorobjlist[door].tilex,doorobjlist[door].tiley); // JAB
        }

        doorobjlist[door].action = dr_closing;
//
// make the door space solid (unless hazard trap allows passing through)
//
        actorat[tilex][tiley] = door_hazard[door] ? 0 : (objtype *) (door | 0x80);
}



/*
=====================
=
= OperateDoor
=
= The player wants to change the door's direction
=
=====================
*/

void OperateDoor (int door)
{
        int     lock;

        if (door_unopenable[door])
        {
                SD_PlaySound (NOWAYSND);
                return;
        }

        lock = doorobjlist[door].lock;
        if (lock >= dr_lock1 && lock <= dr_lock4)
        {
                if ( ! (gamestate.keys & (1 << (lock-dr_lock1) ) ) )
                {
                        SD_PlaySound (NOWAYSND);                // locked
                        return;
                }
        }

        switch (doorobjlist[door].action)
        {
        case dr_closed:
        case dr_closing:
                {
                        int dtx = doorobjlist[door].tilex;
                        int dty = doorobjlist[door].tiley;
                        if (dtx >= 0 && dtx < mapwidth && dty >= 0 && dty < mapheight &&
                            teleport_map[dtx][dty].active && teleport_map[dtx][dty].on_open)
                        {
                                if (player && player->areanumber < NUMAREAS)
                                        PlaySoundLocTile(OPENDOORSND, dtx, dty);
                                TriggerDoorTeleport(dtx, dty);
                                return;
                        }
                }
                OpenDoor (door);
                break;
        case dr_open:
        case dr_opening:
                CloseDoor (door);
                break;
        }
}


//===========================================================================

/*
===============
=
= DoorOpen
=
= Close the door after three seconds
=
===============
*/

void DoorOpen (int door)
{
        int dtx = doorobjlist[door].tilex;
        int dty = doorobjlist[door].tiley;
        if (tileheight[dtx][dty].special == CELL_DOOR_REVOLVE)
                doorposition[door] = (word)(doorposition[door] + (tics << 8));
        if (!door_trap_hold[door] && (doorobjlist[door].ticcount += (short) tics) >= OPENTICS)
                CloseDoor (door);
}



/*
===============
=
= DoorOpening
=
===============
*/

void DoorOpening (int door)
{
        unsigned             area1,area2;
        word *map;
        long    position;

        position = doorposition[door];
        if (!position)
        {
        //
        // door is just starting to open, so connect the areas
        //
                map = mapsegs[0] + (doorobjlist[door].tiley<<mapshift)
                        +doorobjlist[door].tilex;

                if (doorobjlist[door].vertical)
                {
                        area1 = *(map+1);
                        area2 = *(map-1);
                }
                else
                {
                        area1 = *(map-mapwidth);
                        area2 = *(map+mapwidth);
                }
                area1 -= AREATILE;
                area2 -= AREATILE;

                if (area1 < NUMAREAS && area2 < NUMAREAS)
                {
                        areaconnect[area1][area2]++;
                        areaconnect[area2][area1]++;

                        if (player->areanumber < NUMAREAS)
                                ConnectAreas ();

                        if (areabyplayer[area1])
                                PlaySoundLocTile(OPENDOORSND,doorobjlist[door].tilex,doorobjlist[door].tiley);  // JAB
                }
        }

//
// slide the door by an adaptive amount
//
        {
                int dtx = doorobjlist[door].tilex;
                int dty = doorobjlist[door].tiley;
                byte dsp = tileheight[dtx][dty].special;
                if (dsp == CELL_DOOR_REVOLVE)
                {
                        position += tics << 9;
                        if (position >= 0x1000L)
                                actorat[dtx][dty] = 0;
                        if (position >= 0x4000L)
                        {
                                doorobjlist[door].ticcount = 0;
                                doorobjlist[door].action = dr_open;
                                actorat[dtx][dty] = 0;
                        }
                        doorposition[door] = (word)position;
                        return;
                }
                position += tics << 10;
                if ((dsp == CELL_DOOR_TOP && position >= 0xa000L) ||
                    ((dsp == CELL_DOOR_SWING || dsp == CELL_DOOR_PIVOT) && position >= 0xc000L))
                        actorat[dtx][dty] = 0;
        }
        if (position >= 0xffff)
        {
        //
        // door is all the way open
        //
                position = 0xffff;
                doorobjlist[door].ticcount = 0;
                doorobjlist[door].action = dr_open;
                actorat[doorobjlist[door].tilex][doorobjlist[door].tiley] = 0;
        }

        doorposition[door] = (word) position;
}


/*
===============
=
= DoorClosing
=
===============
*/

void DoorClosing (int door)
{
        unsigned             area1,area2;//,move;
        word *map;
        long    position;
        int             tilex,tiley;

        tilex = doorobjlist[door].tilex;
        tiley = doorobjlist[door].tiley;

        if (!door_hazard[door] &&
            (((unsigned)actorat[tilex][tiley] != (door | 0x80))
             || (player->tilex == tilex && player->tiley == tiley)))
        {                       // something got inside the door
                OpenDoor (door);
                return;
        };

        position = doorposition[door];

//
// slide the door by an adaptive amount
//
        if (tileheight[tilex][tiley].special == CELL_DOOR_REVOLVE)
        {
                word quad = (word)(position & 0x3fffL);
                long step = (long)tics << 9;
                if ((long)quad + step < 0x4000L)
                {
                        doorposition[door] = (word)(position + step);
                        return;
                }
                position = 0;
        }
        else
                position -= door_hazard[door] ? (tics<<11) : (tics<<10);
        if (position <= 0)
        {
        //
        // door is closed all the way, so disconnect the areas
        //
                position = 0;

                doorobjlist[door].action = dr_closed;
                if (doorswingdir[door] != 0)
                {
                        int ax = doorobjlist[door].vertical ? (tilex + doorswingdir[door]) : tilex;
                        int ay = doorobjlist[door].vertical ? tiley : (tiley + doorswingdir[door]);
                        if (ax >= 0 && ax < mapwidth && ay >= 0 && ay < mapheight &&
                            swing_adj[ax][ay] == (byte)(door + 1))
                                swing_adj[ax][ay] = 0;
                }

                map = mapsegs[0] + (doorobjlist[door].tiley<<mapshift) + doorobjlist[door].tilex;

                if (doorobjlist[door].vertical)
                {
                        area1 = *(map+1);
                        area2 = *(map-1);
                }
                else
                {
                        area1 = *(map-mapwidth);
                        area2 = *(map+mapwidth);
                }
                area1 -= AREATILE;
                area2 -= AREATILE;

                if (area1 < NUMAREAS && area2 < NUMAREAS)
                {
                        areaconnect[area1][area2]--;
                        areaconnect[area2][area1]--;

                        if (player->areanumber < NUMAREAS)
                                ConnectAreas ();
                }
        }

        doorposition[door] = (word) position;
}




/*
=====================
=
= MoveDoors
=
= Called from PlayLoop
=
=====================
*/

static int TrapdoorStepAmount (const trapdoorobj_t *td)
{
        int span = (td->is_split || td->dir == 0 || td->dir == 2)
                   ? (int)(td->y1 - td->y0 + 1)
                   : (int)(td->x1 - td->x0 + 1);
        long step;
        if (td->is_split) span = 1;
        if (span < 1) span = 1;
        step = ((long)tics * 1100L) / (long)span;
        if (step < (long)tics * 250L) step = (long)tics * 250L;
        if (step > 65535L) step = 65535L;
        return (int)step;
}

static void PlayTrapdoorSound (const trapdoorobj_t *td, soundnames snd)
{
        int mx = ((int)td->x0 + (int)td->x1) >> 1;
        int my = ((int)td->y0 + (int)td->y1) >> 1;
        word spot = *(mapsegs[0] + (my << mapshift) + mx);
        if (spot >= AREATILE && spot < AREATILE + NUMAREAS)
        {
                if (areabyplayer[spot - AREATILE])
                        PlaySoundLocTile(snd, mx, my);
        }
        else
                PlaySoundLocTile(snd, mx, my);
}

void TriggerTrapdoor (int idx, boolean immediate)
{
        trapdoorobj_t *td;
        if (idx < 0 || idx >= trapdoornum)
                return;
        td = &trapdoorlist[idx];
        if (immediate)
        {
                td->trigcount = 0;
                if (td->action == td_closed || td->action == td_closing)
                {
                        td->action = td_opening;
                        PlayTrapdoorSound(td, OPENDOORSND);
                }
                else
                {
                        td->action = td_closing;
                        PlayTrapdoorSound(td, CLOSEDOORSND);
                }
        }
        else if (td->action == td_closed && td->trigcount == 0)
        {
                td->trigcount = 16;
        }
}

void CheckPlayerTrapdoor (void)
{
        byte tm;
        trapdoorobj_t *td;
        if (!player || player->tilex >= mapwidth || player->tiley >= mapheight)
                return;
        tm = trapdoor_map[player->tilex][player->tiley];
        if (tm > 0)
        {
                td = &trapdoorlist[tm - 1];
                if (td->action == td_closed && td->trigcount == 0 && player->z >= td->topz - MAX_STEP_UP)
                        TriggerTrapdoor(tm - 1, false);
        }
}

void MoveTrapdoors (void)
{
        int i;
        for (i = 0; i < trapdoornum; i++)
        {
                trapdoorobj_t *td = &trapdoorlist[i];
                if (td->trigcount > 0)
                {
                        td->trigcount -= (short)tics;
                        if (td->trigcount <= 0)
                        {
                                td->trigcount = 0;
                                td->action = td_opening;
                                PlayTrapdoorSound(td, OPENDOORSND);
                        }
                }
                switch (td->action)
                {
                case td_opening:
                {
                        long f = (long)td->frac + TrapdoorStepAmount(td);
                        if (f >= 65535L)
                        {
                                td->frac = 65535;
                                td->action = td_open;
                                td->ticcount = 0;
                        }
                        else
                                td->frac = (word)f;
                        break;
                }
                case td_open:
                        td->ticcount += (short)tics;
                        if (td->ticcount >= OPENTICS)
                        {
                                td->action = td_closing;
                                PlayTrapdoorSound(td, CLOSEDOORSND);
                        }
                        break;
                case td_closing:
                        if (player &&
                            player->tilex >= td->x0 && player->tilex <= td->x1 &&
                            player->tiley >= td->y0 && player->tiley <= td->y1 &&
                            player->z < td->topz - MAX_STEP_UP &&
                            player->z + MIN_HEADROOM > td->topz - 8)
                        {
                                td->action = td_opening;
                                break;
                        }
                        {
                                long f = (long)td->frac - TrapdoorStepAmount(td);
                                if (f <= 0L)
                                {
                                        td->frac = 0;
                                        td->action = td_closed;
                                }
                                else
                                        td->frac = (word)f;
                        }
                        break;
                }
        }
}

void MoveDoors (void)
{
        int             door;

        if (gamestate.victoryflag)              // don't move door during victory sequence
                return;

        for (door = 0 ; door < doornum ; door++)
                switch (doorobjlist[door].action)
                {
                case dr_open:
                        DoorOpen (door);
                        break;

                case dr_opening:
                        DoorOpening(door);
                        break;

                case dr_closing:
                        DoorClosing(door);
                        break;
                }

        CheckPlayerTrapdoor();
        MoveTrapdoors();
}


/*
=============================================================================

                                                PUSHABLE WALLS

=============================================================================
*/

word pwallstate;
word pwallpos;                  // amount a pushable wall has been moved (0-63)
word pwallx,pwally;
byte pwalldir,pwalltile;
int dirs[4][2]={{0,-1},{1,0},{0,1},{-1,0}};

char PushwallSteps = 0;

/*
===============
=
= PushWall
=
===============
*/

void PushWall (int checkx, int checky, int dir)
{
        int oldtile, dx, dy;

        if (pwallstate)
           return;


        oldtile = tilemap[checkx][checky];
        if (!oldtile)
           return;

		  dx = dirs[dir][0];
		  dy = dirs[dir][1];

        if (actorat[checkx+dx][checky+dy])
        {
            SD_PlaySound (NOWAYSND);
            return;
        }
        actorat[checkx+dx][checky+dy] = (objtype *) (tilemap[checkx+dx][checky+dy] = oldtile);

        gamestate.secretcount++;
        Automap_MarkSecret (checkx, checky);
        pwallx = checkx;
        pwally = checky;
        pwalldir = dir;
        pwallstate = 1;
        pwallpos = 0;
        pwalltile = tilemap[pwallx][pwally];
        tilemap[pwallx][pwally] = 64;
		  tilemap[pwallx+dx][pwally+dy] = 64;
        *(mapsegs[1]+(pwally<<mapshift)+pwallx) = 0;   // remove P tile info
        *(mapsegs[0]+(pwally<<mapshift)+pwallx) = *(mapsegs[0]+(player->tiley<<mapshift)+player->tilex); // set correct floorcode (BrotherTank's fix)

        SD_PlaySound (PUSHWALLSND);
}



/*
=================
=
= MovePWalls
=
=================
*/

void MovePWalls (void)
{
        int             oldblock,oldtile;
		  static int ppressed = 0;
		  static long ptimecount = 0;

        if (!pwallstate)
                return;

        oldblock = pwallstate/128;

#ifdef DEBUGKEYS		  
		  if(PushwallSteps)
		  {
			  if(ppressed)
			  {
				  if(Keyboard[sc_P] && TimeCount-ptimecount<10) return;
				  ppressed=0;				  
				  return;
			  }
			  if(!Keyboard[sc_P]) return;
			  ppressed=1;
			  ptimecount = TimeCount;

			  pwallstate += 4;
		  }
		  else
#endif
		  	  pwallstate += (word)tics;

        if (pwallstate/128 != oldblock)
        {
                // block crossed into a new block
                oldtile = pwalltile; // tilemap[pwallx][pwally] & 63;

                //
                // the tile can now be walked into
                //
                tilemap[pwallx][pwally] = 0;
                actorat[pwallx][pwally] = 0;
                *(mapsegs[0]+(pwally<<mapshift)+pwallx) = player->areanumber+AREATILE;
                Automap_MarkSecret (pwallx, pwally);

			 		 int dx=dirs[pwalldir][0], dy=dirs[pwalldir][1];
                //
                // see if it should be pushed farther
                //
                if (pwallstate>=256)            // only move two tiles fix
                {
                //
                // the block has been pushed two tiles
                //
                        pwallstate = 0;
								tilemap[pwallx+dx][pwally+dy] = oldtile;
                        return;
                }
                else
                {
						 		int xl,yl,xh,yh;
						 		xl = (player->x-PLAYERSIZE) >> TILESHIFT;
						 		yl = (player->y-PLAYERSIZE) >> TILESHIFT;
						 		xh = (player->x+PLAYERSIZE) >> TILESHIFT;
						 		yh = (player->y+PLAYERSIZE) >> TILESHIFT;
								
						 		pwallx+=dx;
								pwally+=dy;
								
                        if (actorat[pwallx+dx][pwally+dy]
									|| xl<=pwallx+dx && pwallx+dx<=xh && yl<=pwally+dy && pwally+dy<=yh)
                        {
                           pwallstate = 0;
									tilemap[pwallx][pwally] = oldtile;
                           return;
                        }
                        actorat[pwallx+dx][pwally+dy] = (objtype *) (tilemap[pwallx+dx][pwally+dy] = oldtile);
								tilemap[pwallx+dx][pwally+dy] = 64;
                }
        }

        pwallpos = (pwallstate/2)&63;
}

