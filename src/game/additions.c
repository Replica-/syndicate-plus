/* additions.c - what this version adds to the original game, as hooks on its functions (hooks.h).
 *
 * Auto saves: when the world map comes up after a mission, the game is saved in the first line of the Load/Save
 * screen, by the game's own save routine; the auto saves before it move down a line.  The first three lines hold
 * the auto saves ("AUTO dd/mm hh:mm"), newest first; only saves named so are moved or replaced, and a save of
 * the player found in those lines is first moved to a free line further down.  A save the player makes in one of
 * the auto save lines goes to the first free line from the fourth on instead (none free: not saved).  The newest
 * auto save is loaded when the main menu first comes up; the main menu shows the company, the Load/Save screen
 * each save's (logo, colour, completion, funds, countries held).  Every save is made through this file (the
 * game's save routine, then this version's part added at its end: the colour chosen, see save_ext_write).
 *
 * Keys in missions: the arrow keys and W, A, S, D (and the pointer at an edge of the screen) scroll the view at
 * once, at every frame shown: the view is this program's, and the game's camera follows it at its ticks (the
 * clicks on the city are moved by the difference, so they go where they are seen); 1 to 4 select an agent (the
 * game's own) and pressed twice within 0.4 s centre the view on it.  A double click on the city sets the selected
 * agents' speed drug (adrenaline) to the top.
 *
 * A hit sprays blood out of the person hit, away from the shooter.
 *
 * Agents wear hats in the colour of their company (the original draws every hat in the first company's red).
 *
 * The selected agents' boxes (top left of a mission) have a solid background instead of the checkerboard of orange
 * and olive; the agent's number and the frame stay.
 *
 * A move order shows a green diamond on the floor where the agents go, shrinking and fading out in 0.6 s.
 *
 * All of this is drawn over the frames in true colour (game_overlay), with any colour and transparency.
 *
 * The scanner (the map at the bottom left of a mission) shows more around the leader: 6 pixels a tile instead of
 * 8, and with a scanner (the weapon) 2 instead of 4.  With a scanner it also shows doors (cyan), criminals (orange)
 * and armed people (red).
 *
 * The MINIGUN SQUAD cheat, as the company or player name (Configure Company), like the game's own cheats: every
 * weapon and mod researched, and the 18 agents of the company with every mod at version 3 and a minigun in each
 * of their 8 weapon slots.  The research is completed as the game's COOPER TEAM cheat does it.
 *
 * --cheats "COMPANY:PLAYER" names the player's company and the player when the world map first comes up and runs
 * the game's cheat check, as Configure Company does: "MINIGUN SQUAD:TO THE TOP" gives every mod and miniguns,
 * every mission and $100 000 000. */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../rt/rt.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG /* the HD texture pack (render.c) */
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#include "../third_party/stb_image.h"
#include "../rt/vfs.h"
#include "game.h"
#include "hooks.h"
#include "menu_backdrop.h"
#include "menu_sides.h"
#include "drive.h"
#include "path.h"
#include "rnc.h"
#include "render.h"

/* where the functions and data of each program are: English Syndicate's found by following the game (the
 * SYND_CENSUS list, hooks.c), the others' with tools/find_equiv.py */
typedef struct GameAddrs {
    int game;
    /* auto saves */
    uint32_t mission_end; /* the mission is over (results counted), before the debriefing */
    uint32_t world_map;   /* the world map screen starts */
    uint32_t save_game;   /* save(name, slot): writes <save_dir>/<slot>.GAM */
    uint32_t save_dir;    /* the save folder (a C string, "c:/synd/save") */
    /* cheats */
    uint32_t cheat_check;  /* the cheats of the company and player names are applied */
    uint32_t companies;    /* the companies (the first 4 bytes of each: its funds) */
    uint32_t company_size;
    uint32_t player;       /* (16 bits) the player's company */
    uint32_t mod_research; /* 18 research entries of MOD_RESEARCH_SIZE bytes, the mods' */
    uint32_t weapon_research; /* 20 of WEAPON_RESEARCH_SIZE, the weapons' */
    uint32_t weapon_known; /* 20 bytes: what a researched weapon's entry holds at +0x1f4 */
    uint32_t ammo;         /* (16 bits, by weapon) the ammunition of a new weapon */
    /* missions */
    uint32_t mission_tick; /* called on every tick of a mission */
    uint32_t set_view;     /* set_view(x, y): the view's position (clamped to the map) */
    uint32_t peds;         /* the people of the mission, PED_SIZE bytes each */
    uint32_t draw_scanner; /* draw_scanner(leader ped, pixels a tile: 8, or 4 with a scanner) */
    uint32_t view;         /* (16 bits x, y) the view's position (world / 128) */
    uint32_t statics;      /* the objects of the mission (doors, ...): NB_STATICS of STATIC_SIZE bytes */
    uint32_t colours;      /* (bytes, by company colour) the colours of the companies in a mission's palette */
    uint32_t data;         /* the pointer to HSPR's table, followed by the pointers to HFRA, HELE, the map and HBLK
                            * (render.c) at data_offsets */
    /* the pace of a mission */
    uint32_t frame_wait;   /* the mission loop's wait for the next tick (the timer counted `speed` interrupts) */
    uint32_t speed;        /* (32 bits) the interrupts a tick waits for (7; the game's keys change it, 3..12) */
    uint32_t wait_count;   /* (8 bits) the interrupts counted since the last tick */
    uint32_t label_frames; /* (16 bits x 4) the frames of the squad's numbers, as the game draws them */
    uint32_t draw_logo;    /* draw_logo(logo, colour, x, y, w, h, logos): a company's logo */
    uint32_t logo_ret;     /* where Configure Company draws its own (the return address) */
    uint32_t logo_local;   /* there: the logo it edits, from the stack pointer */
    uint32_t colour_local; /* and the colour */
    int ar;                /* American Revolt: its pointers are further apart */
    /* cars */
    uint32_t drive_car;    /* drive_car(driver, car): a car driven on, one tick (its driver's target, the roads) */
    uint32_t set_place;    /* set_place(thing, x, y, z): a thing moved (and put in the list of its new tile) */
    uint32_t driver_state; /* driver_state(driver): the driver's state from what it does (drive_car calls it where
                            * the car stops) */
    uint32_t headings;     /* (16 bits x 256, then as many for y) a heading's step in x per 256 of speed */
    uint32_t car_place;    /* (16 bits x, y, z) where drive_car put the car (its driver is put there after it) */
    uint32_t thing_ahead;  /* thing_ahead(): the first person or car on the tile at ahead_place (its height's
                            * level), 0 for none (its address): what drive_car's look ahead finds */
    uint32_t ahead_place;  /* (16 bits z, y, x) the place thing_ahead looks at */
    /* the menus */
    uint32_t load_game;    /* load(slot): reads <save_dir>/<slot>.GAM */
    uint32_t menu_title;   /* menu_title(text): a menu screen's title drawn (once, as it comes up) */
    uint32_t texts;        /* the game's texts: 3 pointers (one a language) each, the countries' names first */
    uint32_t language;     /* (8 bits) which of the 3 */
    uint32_t countries;    /* the countries' state, COUNTRY_SIZE bytes each (as a save holds them) */
    uint32_t logos;        /* -> the logos (32 x 32 each, 254 the company's colour) */
    uint32_t save_line;    /* (8 bits) the line chosen on the Load/Save screen (10: none) */
    /* the mission being played (set as the world map's Brief is chosen) */
    uint32_t mission;      /* (16 bits) its number (GAMExx.DAT) */
    uint32_t region;       /* (8 bits) its region, the world map's */
    uint32_t regions;      /* the world map's regions, REGION_SIZE bytes each (+0x11 the mission, +0x12 the text of
                            * the name) */
    uint32_t squad;        /* (8 bits x 4) the team selection's agents (the company's), by box */
    /* the mission loop's drawing of the map's tiles into the game's own picture, after the tick's work (then come
     * what stands on them, the people, the cars, the trees ..., and the side panel) */
    uint32_t draw_tiles;
    /* the world map: its test of whether a country may be briefed (al), and the country chosen on it (8 bits) */
    uint32_t attackable;
    uint32_t map_region;
    /* the mission loop's step of the world (people, cars, shots), left out while the mission is paused */
    uint32_t world_tick;
} GameAddrs;

static const GameAddrs k_addrs[] = {
    {GAME_SYN, 0x427f80u, 0x417e00u, 0x428420u, 0x44b970u,
     0x413f10u, 0x44e49cu, 0x417u, 0x450b16u, 0x445780u, 0x447bf4u, 0x44b830u, 0x44a73au,
     0x41d380u, 0x40e300u, 0x478110u, 0x40bec0u, 0x470000u, 0x47e790u, 0x44b46au, 0x445314u,
     0x408810u, 0x445304u, 0x450b50u, 0x443ef8u, 0x4086f0u, 0x4077e7u, 0xF4u, 0xECu, 0,
     0x427110u, 0x419530u, 0x420250u, 0x44ab60u, 0x450b28u, 0x426940u, 0x450b5au,
     0x428350u, 0x428a60u, 0x4441a4u, 0x44a50du, 0x44539cu, 0x451be0u, 0x444d92u, 0x450b2eu, 0x450b36u, 0x44b060u, 0x450aa4u, 0x40df10u,
     0x418d60u, 0x445030u, 0x419250u},
    {GAME_SYN_S, 0x427e70u, 0x417d80u, 0x428310u, 0x449168u,
     0x413e90u, 0x44bc94u, 0x417u, 0x44e30eu, 0x442f78u, 0x4453ecu, 0x449028u, 0x447f32u,
     0x41d2c0u, 0x40e2f0u, 0x478110u, 0x40beb0u, 0x470000u, 0x47e790u, 0x448c62u, 0x442b0cu,
     0x408810u, 0x442afcu, 0x44e348u, 0x441e10u, 0x4086f0u, 0x4077e7u, 0xF4u, 0xECu, 0,
     0x427030u, 0x419490u, 0x420190u, 0x448358u, 0x44e320u, 0x426860u, 0x44e352u,
     0x428240u, 0x428950u, 0x4420bcu, 0x447d05u, 0x442b94u, 0x44f3d8u, 0x442592u, 0x44e326u, 0x44e32eu, 0x448858u, 0x44e29cu, 0x40df00u,
     0x418cc0u, 0x442830u, 0x4191b0u},
    {GAME_SYN_G, 0x427e70u, 0x417d80u, 0x428310u, 0x4491ccu,
     0x413e90u, 0x44bcf8u, 0x417u, 0x44e372u, 0x442fdcu, 0x445450u, 0x44908cu, 0x447f96u,
     0x41d2c0u, 0x40e2f0u, 0x478110u, 0x40beb0u, 0x470000u, 0x47e790u, 0x448cc6u, 0x442b70u,
     0x408810u, 0x442b60u, 0x44e3acu, 0x441e74u, 0x4086f0u, 0x4077e7u, 0xF4u, 0xECu, 0,
     0x427030u, 0x419490u, 0x420190u, 0x4483bcu, 0x44e384u, 0x426860u, 0x44e3b6u,
     0x428240u, 0x428950u, 0x442120u, 0x447d69u, 0x442bf8u, 0x44f43cu, 0x4425f6u, 0x44e38au, 0x44e392u, 0x4488bcu, 0x44e300u, 0x40df00u,
     0x418cc0u, 0x442894u, 0x4191b0u},
    {GAME_AR, 0x4295f0u, 0x418e20u, 0x429ae0u, 0x460958u,
     0x414960u, 0x463c1cu, 0x42du, 0x463bfeu, 0x455750u, 0x457bc4u, 0x460818u, 0x45f686u,
     0x41e9c0u, 0x40e270u, 0x488110u, 0x40bbe0u, 0x480000u, 0x48e790u, 0x4603e8u, 0x4552dcu,
     0x408700u, 0x4552ccu, 0x4662b1u, 0x453e5cu, 0x4085e0u, 0x4076e9u, 0xECu, 0xF0u, 1,
     0x428690u, 0x41a550u, 0x4217c0u, 0x45faacu, 0x463c12u, 0x427ec0u, 0x4662beu,
     0x429c30u, 0x42a190u, 0x45410cu, 0x45f459u, 0x45536cu, 0x467338u, 0x454d4eu, 0x463c14u, 0x466297u, 0x45ffacu, 0x463b88u, 0x40de90u,
     0x419d80u, 0x454fecu, 0x41a270u},
    {GAME_AR_S, 0x429570u, 0x418dd0u, 0x429a60u, 0x45e048u,
     0x414910u, 0x46130cu, 0x42du, 0x4612eeu, 0x452e40u, 0x4552b4u, 0x45df08u, 0x45cd76u,
     0x41e940u, 0x40e280u, 0x488110u, 0x40bbf0u, 0x480000u, 0x48e790u, 0x45dad8u, 0x4529ccu,
     0x408700u, 0x4529bcu, 0x4639a1u, 0x451c9cu, 0x4085e0u, 0x4076e9u, 0xECu, 0xF0u, 1,
     0x428610u, 0x41a4f0u, 0x421740u, 0x45d19cu, 0x461302u, 0x427e40u, 0x4639aeu,
     0x429bb0u, 0x42a110u, 0x451f4cu, 0x45cb49u, 0x452a5cu, 0x464a28u, 0x45243eu, 0x461304u, 0x463987u, 0x45d69cu, 0x461278u, 0x40dea0u,
     0x419d20u, 0x4526dcu, 0x41a210u},
    {GAME_AR_G, 0x429570u, 0x418dd0u, 0x429a60u, 0x45e0b0u,
     0x414910u, 0x461374u, 0x42du, 0x461356u, 0x452ea8u, 0x45531cu, 0x45df70u, 0x45cddeu,
     0x41e940u, 0x40e280u, 0x488110u, 0x40bbf0u, 0x480000u, 0x48e790u, 0x45db40u, 0x452a34u,
     0x408700u, 0x452a24u, 0x463a09u, 0x451d04u, 0x4085e0u, 0x4076e9u, 0xECu, 0xF0u, 1,
     0x428610u, 0x41a4f0u, 0x421740u, 0x45d204u, 0x46136au, 0x427e40u, 0x463a16u,
     0x429bb0u, 0x42a110u, 0x451fb4u, 0x45cbb1u, 0x452ac4u, 0x464a90u, 0x4524a6u, 0x46136cu, 0x4639efu, 0x45d704u, 0x4612e0u, 0x40dea0u,
     0x419d20u, 0x452744u, 0x41a210u},
};

static const GameAddrs *g_addrs; /* the running program's (NULL: the launcher, the intros) */

/* ---- calling the game's functions ---- */
#define GUEST_RET_MARK 0xFFFF0100u

/* calls the guest function at `fn` with the arguments (cdecl), leaving the registers as they were; returns what
 * it returned (eax) */
static uint32_t guest_call(uint32_t fn, const uint32_t *args, int nargs)
{
    Cpu saved = R;
    uint32_t ret;
    int i;
    for (i = nargs - 1; i >= 0; i--) PUSH32(args[i]);
    PUSH32(GUEST_RET_MARK);
    rt_call_ind(fn);
    ret = R.eax;
    R = saved;
    return ret;
}

/* ==== auto saves ============================================================================================ */
#define NB_SLOTS 10
#define NB_AUTO_SLOTS 3
#define SAVE_NAME_SIZE 20 /* the name at the start of a save file */

static int g_saving; /* in a save this file asked for (not the player's) */
static int g_mission_over;

static void slot_dos_path(int slot, char *out, size_t n)
{
    char dir[128];
    uint32_t a = g_addrs->save_dir;
    size_t i;
    for (i = 0; i + 1 < sizeof dir && M[a + i]; i++) dir[i] = (char)M[a + i];
    dir[i] = '\0';
    /* the game joins them with a '/' of its own */
    snprintf(out, n, "%s%s%02d.gam", dir, i > 0 && dir[i - 1] != '/' && dir[i - 1] != '\\' ? "/" : "", slot);
}

static void slot_host_path(int slot, char *out, size_t n)
{
    char dos[160];
    slot_dos_path(slot, dos, sizeof dos);
    dos_resolve_write(dos, out, n);
}

/* 0 no save in the slot, 1 a save of the player, 2 an auto save */
static int slot_kind(int slot)
{
    char path[1024], name[SAVE_NAME_SIZE];
    VFile *f;
    size_t got;
    slot_host_path(slot, path, sizeof path);
    f = vfs_open(path, "rb");
    if (f == NULL) return 0;
    got = vfs_read(f, name, sizeof name);
    vfs_close(f);
    return got >= 5 && memcmp(name, "AUTO ", 5) == 0 ? 2 : 1;
}

/* (the company on the menus, below) */
static void save_ext_write(int slot);
static void save_autoname(uint32_t name);

static int move_slot(int from, int to)
{
    char a[1024], b[1024];
    slot_host_path(from, a, sizeof a);
    slot_host_path(to, b, sizeof b);
    remove(b);
    if (rename(a, b) == 0) return 1;
    rt_log("auto save: cannot move %s to %s", a, b);
    return 0;
}

/* the save in `slot` gone, before one is made there (the game's routine writes over a file without shortening
 * it: this version's part of the save before would stay after its own) */
static void slot_clear(int slot)
{
    char path[1024];
    slot_host_path(slot, path, sizeof path);
    remove(path);
}

static int first_free_player_slot(void)
{
    int s;
    for (s = NB_AUTO_SLOTS; s < NB_SLOTS; s++)
        if (slot_kind(s) == 0) return s;
    return -1;
}

static void auto_save(void)
{
    char name[SAVE_NAME_SIZE];
    uint32_t args[2], buf;
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    int s;
    /* saves of the player in the auto save lines move down to free lines */
    for (s = 0; s < NB_AUTO_SLOTS; s++) {
        if (slot_kind(s) == 1) {
            int to = first_free_player_slot();
            if (to >= 0) move_slot(s, to);
        }
    }
    /* the auto saves move down one line, the oldest is dropped */
    for (s = NB_AUTO_SLOTS - 2; s >= 0; s--)
        if (slot_kind(s) == 2 && slot_kind(s + 1) != 1) move_slot(s, s + 1);
    if (slot_kind(0) == 1) {
        rt_log("auto save: the first line holds a save of the player and no line is free");
        return;
    }
    snprintf(name, sizeof name, "AUTO %02d/%02d %02d:%02d", tm->tm_mday, tm->tm_mon + 1, tm->tm_hour, tm->tm_min);
    /* the name on the guest's stack, below what the call uses */
    R.esp -= 0x40u;
    buf = R.esp;
    memset(M + buf, 0, 0x40u);
    memcpy(M + buf, name, strlen(name));
    args[0] = buf;
    args[1] = 0;
    slot_clear(0);
    g_saving = 1;
    guest_call(g_addrs->save_game, args, 2);
    g_saving = 0;
    R.esp += 0x40u;
    save_ext_write(0);
    rt_log("auto save: %s", name);
}

static int on_mission_end(uint32_t addr)
{
    (void)addr;
    g_mission_over = 1;
    return 0;
}

static void cheat_names(void);

static int g_menu_screen; /* the menu screen up (SCREEN_*, from the last title drawn: the company on the menus) */

static int g_on_map; /* the world map is up (until a screen draws its title) */

static int on_world_map(uint32_t addr)
{
    (void)addr;
    g_on_map = 1;
    g_menu_screen = 0; /* (not a menu of the company's) */
    cheat_names();
    if (g_mission_over) {
        g_mission_over = 0;
        auto_save();
    }
    return 0;
}

/* the player saves: made here (the game's routine, then this version's part), not over an auto save */
static int on_save_game(uint32_t addr)
{
    uint32_t slot = RD32(R.esp + 8u), args[2];
    int to = (int)slot;
    (void)addr;
    if (g_saving) return 0;
    save_autoname(RD32(R.esp + 4u));
    if (slot < NB_AUTO_SLOTS) {
        to = first_free_player_slot();
        if (to < 0) rt_log("save: line %u holds an auto save and no line is free, not saved", slot + 1);
        else rt_log("save: line %u holds an auto save, saved in line %d", slot + 1, to + 1);
    }
    if (to >= 0) {
        args[0] = RD32(R.esp + 4u);
        args[1] = (uint32_t)to;
        slot_clear(to);
        g_saving = 1;
        guest_call(g_addrs->save_game, args, 2);
        g_saving = 0;
        save_ext_write(to);
    }
    R.esp += 4u; /* the function's ret */
    return 1;
}

/* ==== cheats ================================================================================================ */
/* in a company: its name (what the game's CHANGE COMPANY NAME sets, and its cheats read) and the player's (C strings) */
#define COMPANY_NAME 0x23u
#define PLAYER_NAME 0x11u
#define COMPANY_AGENTS 0x11du  /* the company's agents, AGENT_SIZE bytes each */
#define NB_AGENTS 18
#define AGENT_SIZE 40u
#define AGENT_MODS 3u          /* (16 bits) bit 0: a woman; bits 1-12: the six mods, two bits each (3: version 3) */
#define AGENT_WEAPONS 8u       /* 8 x (16 bits ammunition, 16 bits weapon) */
#define NB_MODS 18             /* six mods in three versions */
#define MOD_RESEARCH_SIZE 0x1ebu
#define NB_WEAPONS 20
#define WEAPON_RESEARCH_SIZE 0x1f5u
#define RESEARCH_DONE 0x960u
#define WEAPON_MINIGUN 6u

static int name_is(uint32_t a, const char *name)
{
    size_t n = strlen(name);
    return memcmp(M + a, name, n) == 0 && M[a + n] == 0;
}

/* the research of every weapon and mod is done: as the game's COOPER TEAM cheat does it */
static void research_everything(void)
{
    const GameAddrs *g = g_addrs;
    uint32_t i, k;
    for (i = 0; i < NB_MODS; i++) {
        uint32_t e = g->mod_research + i * MOD_RESEARCH_SIZE;
        WR16(e + 8u, RESEARCH_DONE);
        for (k = 0; k < 10u * 24u; k++) WR16(e + 0xau + k * 2u, 0);
    }
    for (i = 0; i < NB_WEAPONS; i++) {
        uint32_t e = g->weapon_research + i * WEAPON_RESEARCH_SIZE;
        int32_t v;
        if (M[e] == 0xfe) continue; /* no such weapon */
        WR16(e + 0x11u, RESEARCH_DONE);
        for (k = 0; k < 10u * 24u; k++) WR16(e + 0x13u + k * 2u, 0);
        M[e + 0x1f4u] = M[g->weapon_known + i];
        v = (int32_t)RD32(e + 1u);
        if (v < 0) WR32(e + 1u, (uint32_t)-v);
    }
}

static void minigun_squad(uint32_t company)
{
    uint32_t a, k, ammo = RD16(g_addrs->ammo + WEAPON_MINIGUN * 2u);
    research_everything();
    for (a = 0; a < NB_AGENTS; a++) {
        uint32_t agent = company + COMPANY_AGENTS + a * AGENT_SIZE;
        WR16(agent + AGENT_MODS, (uint16_t)((RD16(agent + AGENT_MODS) & 1u) | 0x1ffeu));
        for (k = 0; k < 8u; k++) {
            WR16(agent + AGENT_WEAPONS + k * 4u, (uint16_t)ammo);
            WR16(agent + AGENT_WEAPONS + k * 4u + 2u, WEAPON_MINIGUN);
        }
    }
    rt_log("cheat: MINIGUN SQUAD");
}

static int on_cheat_check(uint32_t addr)
{
    uint32_t company = g_addrs->companies + (uint32_t)(int16_t)RD16(g_addrs->player) * g_addrs->company_size;
    (void)addr;
    if (name_is(company + COMPANY_NAME, "MINIGUN SQUAD") || name_is(company + PLAYER_NAME, "MINIGUN SQUAD"))
        minigun_squad(company);
    return 0;
}

/* names from --cheats, once in each run of a game program */
static int g_cheats_done;

static void cheat_names(void)
{
    const char *c = game_cheats(), *colon;
    uint32_t company;
    size_t n;
    if (g_cheats_done || c[0] == '\0') return;
    g_cheats_done = 1;
    company = g_addrs->companies + (uint32_t)(int16_t)RD16(g_addrs->player) * g_addrs->company_size;
    colon = strchr(c, ':');
    n = colon != NULL ? (size_t)(colon - c) : strlen(c);
    if (n > 16) n = 16;
    memset(M + company + PLAYER_NAME, 0, 17); /* (the first: the field before the company's name) */
    memcpy(M + company + PLAYER_NAME, c, n);
    if (colon != NULL) {
        n = strlen(colon + 1);
        if (n > 16) n = 16;
        memset(M + company + COMPANY_NAME, 0, 17);
        memcpy(M + company + COMPANY_NAME, colon + 1, n);
    }
    guest_call(g_addrs->cheat_check, NULL, 0);
    rt_log("cheats: %s", c);
}

/* ==== keys in missions ====================================================================================== */
#define COMPANY_SQUAD 0xb5u   /* in a company: (byte) the ped of its first agent in a mission */
#define PED_SIZE 0x5cu
#define PED_X 4u              /* (16 bits) where it is */
#define PED_Y 6u
#define PED_Z 8u
#define PED_FLAGS 0x1du       /* bit 2: there (an agent of the squad still in the mission) */
#define DOUBLE_PRESS_US 400000u
#define SC_1 0x02u            /* 1 to 4: 0x02 to 0x05 */
#define AGENT_BOX_X 32        /* the middle of agent 1's box in the side panel (the game's coordinates), 2 right of */
#define AGENT_BOX_Y 24        /* it, 3 under it */
#define AGENT_BOX_DX 64
#define AGENT_BOX_DY 98
#define SC_W 0x11u
#define SC_A 0x1eu
#define SC_S 0x1fu
#define SC_D 0x20u
#define SC_N 0x31u
#define SC_P 0x19u
#define SC_B 0x30u                /* held in a mission: see inside the buildings */
static volatile int g_see_inside;
static int g_click_sx, g_click_sy; /* where on the picture the last click was (B held: the order goes to the floor seen
                                    * there) */
/* the light editor (Ctrl+L in a mission): its keys, then what they do to the tile under the pointer */
#define SC_CTRL 0x1du
#define SC_L 0x26u
#define SC_G 0x22u
#define SC_C 0x2eu
#define SC_LBRACKET 0x1au
#define SC_RBRACKET 0x1bu
static volatile int g_editor;
static volatile int g_cells; /* Ctrl+N: each tile top one can stand on labelled with its cell (x,y,height) */
static volatile int g_debug_info; /* the debug readout at the top right: Ctrl+D shows it (and hides it again) */
static volatile uint64_t g_debug_until; /* P: shown until then, and a screenshot taken with it (g_debug_shot frames on) */
static volatile int g_debug_shot;
#define DEBUG_SHOWN_US 4000000u
static volatile int g_edit_key;

static volatile uint64_t g_tick_us;   /* the last tick of a mission */
static volatile int g_pan[4];         /* scroll keys held: left, right, up, down */
static volatile int g_centre_slot;    /* 1-4: centre the view on that agent at the next tick */
static uint64_t g_press_us[4];
static uint8_t g_down[256];               /* keys held */

static volatile int g_menu; /* the mission's menu (Escape) is open: the mission waits */
static volatile int g_pick_active, g_pick_click; /* the choice of game is on screen (game_pick), a click on it */
static volatile uint32_t g_pick_key;

/* each mission's palette (bytes, by mission: HPALnn), in each program; its time of day: 1 amber day, 2 the cool
 * grey-green night, 3 green day, 4 red dusk, 5 sand dusk (as dawn) */
static uint32_t palette_table(void)
{
    switch (g_addrs->game) {
    case GAME_SYN: return 0x444170u;
    case GAME_SYN_S: return 0x442088u;
    case GAME_SYN_G: return 0x4420ecu;
    case GAME_AR: return 0x4540d8u;
    case GAME_AR_S: return 0x451f18u;
    case GAME_AR_G: return 0x451f80u;
    default: return 0;
    }
}

static void mission_time(void)
{
    static const int times[6] = {0, 1, 3, 1, 2, 4};
    uint32_t t = palette_table();
    int id = t != 0 ? M[t + RD16(g_addrs->mission)] : 0;
    render_mission_time = id >= 1 && id <= 5 ? times[id] : 0;
}

/* a mission is on while its ticks come.  A tick may be late (the game's own work, a route found, the disk): only
 * after MISSION_GONE_US without one is the mission taken to be over; a menu's frame (200 lines: game_overlay) ends
 * it at once.  (It was 200 ms: a tick that late showed the game's own picture for a moment, then the city anew,
 * the view and the routes forgotten.) */
#define MISSION_GONE_US 1000000u
/* a mission starting: its images being made (render_loading), the mission waiting for them (on_frame_wait) and
 * the frames showing how far it is (loading_screen); at most LOADING_MAX_US */
static int g_loading;
static uint64_t g_loading_us;
#define LOADING_MAX_US 20000000u
static int in_mission(void)
{
    return g_tick_us != 0 && (g_menu || g_loading || host_time_us() - g_tick_us < MISSION_GONE_US);
}

static int renderer_on(void);

int game_canvas_width(int w, int h)
{
    if (h == 200) {
        /* a menu: as wide as the window shows it, the sides at most as wide as the photo's (menu_sides.h) */
        int mw = host_menu_width();
        if (g_addrs == NULL || w != 320) return w;
        return mw < 320 ? 320 : mw > 320 + 2 * MENU_SIDE_W ? 320 + 2 * MENU_SIDE_W : mw;
    }
    if (g_addrs == NULL || w != 640 || h != 480 || !in_mission() || !renderer_on() || getenv("SYND_RENDER_TEST") != NULL)
        return w;
    return host_canvas_width();
}

/* the menu's keys (a scancode, 0xE000 for the arrows), read on the game thread */
static volatile uint32_t g_menu_key;
static volatile int g_pass_esc; /* Abort mission: the game gets this Escape */
#define SC_ESC 0x01u

/* ---- this program's keys in a mission, changed on the KEYS page of the Escape menu and kept in the user's folder.
 * Tactical pause stops the world: the mission's loop goes on (the view scrolls, the squad is chosen and given its
 * orders, carried out when the key is pressed again).  Held keys see inside the buildings and scroll the view (the
 * arrows always scroll).  The game gets none of them in a mission ---- */
#define SC_SPACE 0x39u
#define KEYS_FILE "keys.txt"
enum { KEY_PAUSE, KEY_INSIDE, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, NB_KEYS };
static const char *const k_key_labels[NB_KEYS] = {"PAUSE", "SEE INSIDE", "SCROLL UP", "SCROLL DOWN", "SCROLL LEFT",
                                                  "SCROLL RIGHT"};
static const uint32_t k_key_defaults[NB_KEYS] = {SC_SPACE, SC_B, SC_W, SC_S, SC_A, SC_D};
static uint32_t g_key[NB_KEYS];
static volatile int g_paused;
static volatile int g_binding; /* the menu waits for a new key: the action's number + 1 */
static int g_keys_page;        /* the menu shows its KEYS page */

static void keys_file(int save)
{
    char path[1100];
    FILE *f;
    unsigned sc;
    int k;
    snprintf(path, sizeof path, "%s/%s", rt_user_dir, KEYS_FILE);
    f = fopen(path, save ? "w" : "r");
    if (f == NULL) return;
    for (k = 0; k < NB_KEYS; k++) {
        if (save) fprintf(f, "%x\n", (unsigned)g_key[k]);
        else if (fscanf(f, "%x", &sc) != 1) break;
        else if (sc != 0 && sc != 0x01u) g_key[k] = sc;
    }
    fclose(f);
}

/* the key `sc` for action `a`; an action that had it takes a's old one */
static void key_bind(int a, uint32_t sc)
{
    int k;
    for (k = 0; k < NB_KEYS; k++)
        if (k != a && g_key[k] == sc) g_key[k] = g_key[a];
    g_key[a] = sc;
    keys_file(1);
}

/* a key's name, of its scancode (0xE000 for the extended keys) */
static void key_name(uint32_t sc, char *out, size_t n)
{
    static const char *const names[0x3B] = {
        NULL, "ESC", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-", "=", "BACKSPACE", "TAB",
        "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "[", "]", "ENTER", "CTRL",
        "A", "S", "D", "F", "G", "H", "J", "K", "L", ";", "'", "`", "LEFT SHIFT", "\\",
        "Z", "X", "C", "V", "B", "N", "M", ",", ".", "/", "RIGHT SHIFT", "KEYPAD *", "ALT", "SPACE", "CAPS LOCK"};
    static const struct {
        uint32_t sc;
        const char *name;
    } more[] = {{0x57, "F11"}, {0x58, "F12"}, {0xE048, "UP"}, {0xE050, "DOWN"}, {0xE04B, "LEFT"},
                {0xE04D, "RIGHT"}, {0xE047, "HOME"}, {0xE04F, "END"}, {0xE049, "PAGE UP"}, {0xE051, "PAGE DOWN"},
                {0xE052, "INSERT"}, {0xE053, "DELETE"}, {0xE01D, "RIGHT CTRL"}, {0xE038, "ALT GR"},
                {0xE01C, "KEYPAD ENTER"}};
    size_t i;
    if (sc < 0x3Bu && names[sc] != NULL) {
        snprintf(out, n, "%s", names[sc]);
        return;
    }
    if (sc >= 0x3Bu && sc <= 0x44u) {
        snprintf(out, n, "F%u", (unsigned)(sc - 0x3Au));
        return;
    }
    for (i = 0; i < sizeof more / sizeof more[0]; i++)
        if (more[i].sc == sc) {
            snprintf(out, n, "%s", more[i].name);
            return;
        }
    snprintf(out, n, "KEY %X", (unsigned)sc);
}

uint32_t game_key_filter(uint32_t sc, int down)
{
    uint32_t k = sc & 0xFFu;
    int was_down;
    if (g_pick_active) { /* the choice of game has the keys */
        if (down) g_pick_key = sc;
        return 0;
    }
    if (g_binding && g_menu) { /* the new key (Escape: as it was) */
        if (down) {
            if (sc != SC_ESC) key_bind(g_binding - 1, sc);
            g_binding = 0;
        }
        return 0;
    }
    if (k == SC_ESC && !(sc & 0xE000u)) {
        static uint8_t esc_down;
        int was = esc_down;
        esc_down = (uint8_t)(down != 0);
        if (g_pass_esc) {
            if (!down) g_pass_esc = 0;
            return sc;
        }
        if (!in_mission() || g_addrs == NULL || !renderer_on()) return sc;
        if (down && !was) g_menu_key = g_menu ? SC_ESC : 0xFFFFu; /* open, or close (on the game thread) */
        return 0;
    }
    if (g_menu) {
        if (down) g_menu_key = sc;
        return 0;
    }
    {
        static uint8_t held[NB_KEYS]; /* pressed in a mission: the game gets neither its press nor release */
        int a;
        for (a = 0; a < NB_KEYS; a++) {
            /* (Ctrl with a key is that shortcut: Ctrl+D, L, N) */
            if (sc != g_key[a] || !(held[a] || (down && in_mission() && !g_down[SC_CTRL]))) continue;
            if (a == KEY_PAUSE) {
                if (down && !held[a]) g_paused = !g_paused;
            } else if (a == KEY_INSIDE) {
                g_see_inside = down;
            } else {
                g_pan[a == KEY_LEFT ? 0 : a == KEY_RIGHT ? 1 : a == KEY_UP ? 2 : 3] = down;
            }
            held[a] = (uint8_t)(down != 0);
            return 0;
        }
    }
    if (sc & 0xE000u) {
        /* the arrows (extended keys): this program's view too */
        static uint8_t moved[256];
        int dir = k == 0x4B ? 0 : k == 0x4D ? 1 : k == 0x48 ? 2 : k == 0x50 ? 3 : -1;
        if (dir < 0) return sc;
        if (down && !moved[k]) moved[k] = (uint8_t)in_mission();
        if (!moved[k]) return sc;
        if (!down) moved[k] = 0;
        g_pan[dir] = down;
        return 0;
    }
    was_down = g_down[k];
    g_down[k] = (uint8_t)(down != 0);
    /* 1-4: the agent selected at once, as a click on its box in the side panel does (the game itself looks at
     * these keys only every few ticks, and misses a short press); pressed twice (not held), the view centred */
    if (k >= SC_1 && k < SC_1 + 4u && in_mission()) {
        uint64_t now = host_time_us();
        int slot = (int)(k - SC_1);
        if (!down || was_down) return 0;
        rt_mouse_click_at(AGENT_BOX_X + (slot & 1) * AGENT_BOX_DX, AGENT_BOX_Y + (slot >> 1) * AGENT_BOX_DY);
        if (g_press_us[slot] != 0 && now - g_press_us[slot] < DOUBLE_PRESS_US) {
            g_centre_slot = slot + 1;
            g_press_us[slot] = 0;
        } else {
            g_press_us[slot] = now;
        }
        return 0;
    }
    /* Ctrl+N in a mission: the cells' numbers on or off */
    if (k == SC_N && g_down[SC_CTRL] && in_mission()) {
        if (down && !was_down) g_cells = !g_cells;
        return 0;
    }
    /* P in a mission: the debug readout shown for a few seconds, and a screenshot taken with it in */
    if (k == SC_P && !g_down[SC_CTRL] && in_mission()) {
        if (down && !was_down) {
            g_debug_until = host_time_us() + DEBUG_SHOWN_US;
            g_debug_shot = 3; /* (once the frames shown have it) */
        }
        return 0;
    }
    /* Ctrl+D in a mission: the debug readout on or off */
    if (k == SC_D && g_down[SC_CTRL] && in_mission()) {
        if (down && !was_down) g_debug_info = !g_debug_info;
        return 0;
    }
    /* Ctrl+L in a mission: the light editor on or off; while it is on its keys are its own */
    if (k == SC_L && down && !was_down && g_down[SC_CTRL] && in_mission()) {
        g_editor = !g_editor;
        return 0;
    }
    if (g_editor && in_mission() && (k == SC_G || k == SC_L || k == SC_C || k == SC_LBRACKET || k == SC_RBRACKET)) {
        if (down && !was_down) g_edit_key = (int)k;
        return 0;
    }
    return sc;
}

/* ---- the view: this program's in missions, the game's camera following it ---- */
#define PAN_PX_S 480.0      /* scrolling speed, pixels of the city a second */
#define EDGE_PX 2           /* the pointer this close to an edge of the screen scrolls */
#define FOLLOW_UNITS 3      /* the game moved its camera this far itself (camera units): the view goes there */

static double g_view_x, g_view_y;     /* the view (world units) */
static int g_view_on;                 /* set for this mission */
static int32_t g_cam_set_x, g_cam_set_y; /* the camera this program gave the game last (camera units) */
static double g_glide_x, g_glide_y;   /* where the view glides to (the game moved its camera itself) */
static int g_gliding;
static uint64_t g_view_us;

static void game_camera(int32_t *x, int32_t *y)
{
    *x = (int16_t)RD16(g_addrs->view);
    *y = (int16_t)RD16(g_addrs->view + 2u);
}

/* ---- the picture in missions: as wide as the window shows it (host_canvas_width), the city zoomed with the wheel
 * about the middle of the map's part.  The game still sees its own 640 x 480 picture: its camera is kept where the
 * middle of its map window (x 128..640) is the middle of this picture, nudged at each tick so that the city under
 * the pointer is in that window, and the mouse it reads is moved to that point (game_mouse_filter). ---- */
#define MAP_LEFT 128
#define GAME_TOP 40         /* the game's map window: from line 40 of its frame, 400 lines (its mouse's) */
#define VIEW_TOP 0          /* this picture's city: the whole height right of the side panel (as FreeSynd's) */
#define VIEW_BOTTOM 480
#define MAP_CY 240.0
#define GAME_MAP_CX 384.0   /* the middle of the game's map window */
#define ZOOM_MIN 0.5
#define ZOOM_MAX 1.5
#define ZOOM_STEP 1.15      /* a notch of the wheel */
#define MOUSE_MARGIN 8      /* the game's mouse kept this far inside its map window */
#define NUDGE_MARGIN 24     /* the camera puts the city under the pointer at least this far inside it */
static int g_cw = 640;      /* the width of the picture */
static double g_zoom = 1.0, g_zoom_target = 1.0;

static double map_cx(void)
{
    return (MAP_LEFT + g_cw) / 2.0;
}

/* the world units from the view to the camera that puts the middle of this picture in the middle of the game's */
static void centre_shift(double *dx, double *dy)
{
    double e = map_cx() - GAME_MAP_CX; /* screen right: world (+4, -4) a pixel */
    *dx = 4.0 * e;
    *dy = -4.0 * e;
}

/* the mouse on this picture */
static void canvas_mouse(int *sx, int *sy)
{
    int fx, fy;
    mouse_fraction(&fx, &fy);
    *sx = (int)((long long)fx * g_cw / 65536);
    *sy = (int)((long long)fy * 480 / 65536);
}

/* a point of this picture on the city as it would be unzoomed */
static void unzoom(double sx, double sy, double *lx, double *ly)
{
    *lx = map_cx() + (sx - map_cx()) / g_zoom;
    *ly = MAP_CY + (sy - MAP_CY) / g_zoom;
}

/* where the game's mouse (its map window: x 128..639, y 0..399) has the point lx, ly of the unzoomed picture,
 * with its camera at world wx, wy */
static void game_point(double lx, double ly, double wx, double wy, double *gx, double *gy)
{
    double dx = g_view_x - wx, dy = g_view_y - wy;
    *gx = lx + (dx - dy) / 8.0;
    *gy = ly - GAME_TOP + (dx + dy) / 16.0;
}

static double clampd(double v, double lo, double hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

void game_wheel(int notches)
{
    if (g_addrs == NULL || !in_mission() || !g_view_on) return;
    g_zoom_target = clampd(g_zoom_target * pow(ZOOM_STEP, notches), ZOOM_MIN, ZOOM_MAX);
}

/* every frame: the keys held and the pointer at the edges move the view */
static void move_view(void)
{
    uint64_t now = host_time_us();
    double dt = g_view_us != 0 && now > g_view_us ? (double)(now - g_view_us) / 1e6 : 0.0, sx = 0, sy = 0, shx, shy;
    int mx, my;
    if (dt > 0.1) dt = 0.1;
    g_view_us = now;
    if (!g_view_on) return;
    /* the zoom eases to where the wheel set it */
    if (g_zoom != g_zoom_target) {
        g_zoom += (g_zoom_target - g_zoom) * (dt * 14.0 > 1.0 ? 1.0 : dt * 14.0);
        if (fabs(g_zoom - g_zoom_target) < 0.002) g_zoom = g_zoom_target;
    }
    render_set_zoom(g_zoom, (float)map_cx(), (float)MAP_CY);
    canvas_mouse(&mx, &my);
    sx = (g_pan[1] || mx >= g_cw - 1 - EDGE_PX ? 1 : 0) - (g_pan[0] || mx <= EDGE_PX ? 1 : 0);
    /* the window shows the game's 400 lines (the picture's top and bottom GAME_TOP lines are off it) */
    sy = (g_pan[3] || my >= VIEW_BOTTOM - GAME_TOP - 1 - EDGE_PX ? 1 : 0) -
         (g_pan[2] || my <= VIEW_TOP + GAME_TOP + EDGE_PX ? 1 : 0);
    if (sx != 0 || sy != 0) {
        /* screen right is world (+1, -1) at 1/4 px a unit, screen down (+1, +1) at 1/8 (the same speed on the
         * screen at any zoom) */
        double px = sx * PAN_PX_S * dt / g_zoom, py = sy * PAN_PX_S * dt / g_zoom;
        double nx = g_view_x + px * 2.0 + py * 4.0, ny = g_view_y - px * 2.0 + py * 4.0;
        /* the middle of the view on the map, as far as its edges (past the game's own limits for its camera: it
         * stays at the nearest it can be) */
        int tw, th, tz;
        centre_shift(&shx, &shy);
        if (render_map_size(&tw, &th, &tz)) {
            nx = clampd(nx + shx, 0.0, tw * 256.0) - shx;
            ny = clampd(ny + shy, 0.0, th * 256.0) - shy;
        }
        g_view_x = nx;
        g_view_y = ny;
        g_gliding = 0;
    } else if (g_gliding) {
        double k = dt * 12.0 > 1.0 ? 1.0 : dt * 12.0;
        g_view_x += (g_glide_x - g_view_x) * k;
        g_view_y += (g_glide_y - g_view_y) * k;
        if (fabs(g_glide_x - g_view_x) < 2.0 && fabs(g_glide_y - g_view_y) < 2.0) {
            g_view_x = g_glide_x; /* there: exactly where the game's camera has it */
            g_view_y = g_glide_y;
            g_gliding = 0;
        }
    }
    render_set_view_f(g_view_x, g_view_y);
}

/* at a tick: the game's camera follows the view (the nearest it can be); a camera the game moved itself (the start
 * of a mission, centring on an agent) takes the view there */
static void sync_camera(void)
{
    int32_t cx, cy;
    uint32_t args[2];
    double shx, shy, wx, wy;
    int mx, my;
    centre_shift(&shx, &shy);
    game_camera(&cx, &cy);
    if (!g_view_on) {
        g_view_x = cx * 128.0 - shx;
        g_view_y = cy * 128.0 - shy;
        g_cam_set_x = cx;
        g_cam_set_y = cy;
        g_view_on = 1;
        g_gliding = 0;
        render_set_view(1, (int32_t)g_view_x, (int32_t)g_view_y);
        return;
    }
    if (abs(cx - g_cam_set_x) >= FOLLOW_UNITS || abs(cy - g_cam_set_y) >= FOLLOW_UNITS) {
        g_glide_x = cx * 128.0 - shx;
        g_glide_y = cy * 128.0 - shy;
        g_gliding = 1;
        g_cam_set_x = cx;
        g_cam_set_y = cy;
        return;
    }
    /* the camera with the middle of the game's map window in the middle of this picture, moved so the city under
     * the pointer is inside that window (where the game can be given the mouse) */
    wx = g_view_x + shx;
    wy = g_view_y + shy;
    canvas_mouse(&mx, &my);
    if (mx >= MAP_LEFT && my >= VIEW_TOP && my < VIEW_BOTTOM) {
        double lx, ly, gx, gy, ex, ey;
        unzoom(mx, my, &lx, &ly);
        game_point(lx, ly, wx, wy, &gx, &gy);
        ex = gx - clampd(gx, MAP_LEFT + NUDGE_MARGIN, 639 - NUDGE_MARGIN);
        ey = gy - clampd(gy, NUDGE_MARGIN, 399 - NUDGE_MARGIN);
        wx += 4.0 * ex + 8.0 * ey;
        wy += 8.0 * ey - 4.0 * ex;
    }
    args[0] = (uint32_t)(int32_t)floor((wx + 64.0) / 128.0);
    args[1] = (uint32_t)(int32_t)floor((wy + 64.0) / 128.0);
    if ((int32_t)args[0] != cx || (int32_t)args[1] != cy) guest_call(g_addrs->set_view, args, 2);
    game_camera(&cx, &cy);
    g_cam_set_x = cx;
    g_cam_set_y = cy;
}

void game_mouse_filter(int *x, int *y)
{
    int32_t cx, cy;
    int fx, fy, sx, sy;
    double lx, ly, gx, gy;
    if (!g_view_on || g_addrs == NULL || !in_mission() || *y < 0 || *y >= 400) return;
    mouse_fraction(&fx, &fy);
    sx = (int)((long long)fx * g_cw / 65536);
    sy = (int)((long long)fy * 480 / 65536);
    if (sx < MAP_LEFT) {
        /* the side panel: where it is on this picture */
        *x = sx;
        *y = sy - GAME_TOP < 0 ? 0 : sy - GAME_TOP > 399 ? 399 : sy - GAME_TOP;
        return;
    }
    /* the point of the city under the pointer, where the game's camera has it */
    unzoom(sx, sy, &lx, &ly);
    game_camera(&cx, &cy);
    game_point(lx, ly, cx * 128.0, cy * 128.0, &gx, &gy);
    *x = (int)floor(clampd(gx, MAP_LEFT + MOUSE_MARGIN, 639 - MOUSE_MARGIN));
    *y = (int)floor(clampd(gy, MOUSE_MARGIN, 399 - MOUSE_MARGIN));
}

/* the drugs (IPA) of a person: adrenaline (speed), perception, intelligence, 4 bytes each; the third the level set
 * by its bar (0-255, 128 neutral) */
#define PED_ADRENALINE_SET 0x49u
#define DOUBLE_CLICK_US 400000u
static volatile int g_boost; /* a double click on the city: the selected agents' speed drug to the top */
static volatile int g_selected; /* the squad's agents selected (bit 0: agent 1), as the panel shows them */

static void boost_selected(void)
{
    uint32_t company = g_addrs->companies + (uint32_t)(int16_t)RD16(g_addrs->player) * g_addrs->company_size;
    int slot, sel = g_selected;
    for (slot = 0; slot < 4; slot++) {
        uint32_t ped = g_addrs->peds + (M[company + COMPANY_SQUAD] + (uint32_t)slot) * PED_SIZE;
        if ((sel >> slot) & 1) M[ped + PED_ADRENALINE_SET] = 255;
    }
}

static void centre_on_agent(int slot)
{
    uint32_t company = g_addrs->companies + (uint32_t)(int16_t)RD16(g_addrs->player) * g_addrs->company_size;
    uint32_t ped = g_addrs->peds + (M[company + COMPANY_SQUAD] + (uint32_t)slot - 1u) * PED_SIZE, args[2];
    int32_t z;
    if (!(M[ped + PED_FLAGS] & 4u)) return;
    /* as the game centres the view at the start of a mission */
    z = (int16_t)RD16(ped + PED_Z);
    args[0] = (uint32_t)(int16_t)(((int16_t)RD16(ped + PED_X) - 0xa00 - z) >> 7);
    args[1] = (uint32_t)(int16_t)(((int16_t)RD16(ped + PED_Y) - 0x200 - z) >> 7);
    guest_call(g_addrs->set_view, args, 2);
    if (g_view_on) {
        /* this program's view glides there */
        int32_t cx, cy;
        double shx, shy;
        game_camera(&cx, &cy);
        centre_shift(&shx, &shy);
        g_glide_x = cx * 128.0 - shx;
        g_glide_y = cy * 128.0 - shy;
        g_gliding = 1;
        g_cam_set_x = cx;
        g_cam_set_y = cy;
    }
}

/* ---- drawing over the mission ---- */
#define PED_TARGET 0x2eu      /* (16 bits x, y, z) where it walks to */
#define VIEW_LEFT 128         /* the map's part of the frame: right of the side panel */
#define MARKER_US 600000u

#define NB_ROUTES (4 + 64) /* the squad's boxes, then the companies' agents by number */
static uint16_t g_last_target[NB_ROUTES][2];
static int32_t g_marker[3];           /* x, y, z of the last move order */
static uint64_t g_marker_us;          /* when it was given (0: none) */

/* where a point of the world is in the frame, as the game draws it (its sprite placement) */
static void world_to_frame(int32_t x, int32_t y, int32_t z, int *fx, int *fy)
{
    if (renderer_on()) {
        render_project(x, y, z, fx, fy); /* the same projection, with the view being drawn */
        return;
    }
    int32_t dx = x - (int32_t)(int16_t)RD16(g_addrs->view) * 128;
    int32_t dy = y - (int32_t)(int16_t)RD16(g_addrs->view + 2u) * 128;
    *fx = ((dx - dy) >> 3) + VIEW_LEFT;
    *fy = ((((dx + dy) / 2) - z) >> 3) + 16 + GAME_TOP;
}

/* blends colour c (0x00RRGGBB) into a pixel of the map's part of the frame, `alpha` 0..255; the pixel may be
 * see-through (its top byte: the city drawn by the GPU under the frame shows through), and stays as see-through
 * as the colour lets it */
static void plot(uint32_t *rgb, int w, int x, int y, uint32_t c, int alpha)
{
    uint32_t *p, o, a = (uint32_t)alpha, ob, op, na, k;
    if (x < VIEW_LEFT || x >= w || y < VIEW_TOP || y >= VIEW_BOTTOM || alpha <= 0) return;
    p = &rgb[y * w + x];
    if (alpha >= 255) {
        *p = c;
        return;
    }
    o = *p;
    op = 255u - (o >> 24); /* the opacity of what is there */
    ob = op * (255u - a) / 255u;
    na = a + ob;           /* the opacity after */
    if (na == 0) return;
    for (k = 0; k < 24; k += 8) {
        uint32_t v = (((c >> k) & 0xFF) * a + ((o >> k) & 0xFF) * ob) / na;
        *p = (*p & ~(0xFFu << k)) | (v << k);
    }
    *p = (*p & 0x00FFFFFFu) | ((255u - na) << 24);
}

/* a pixel anywhere in the frame (opaque), and blended */
static void plot_any(uint32_t *rgb, int w, int x, int y, uint32_t c)
{
    if (x >= 0 && x < w && y >= 0 && y < 480) rgb[y * w + x] = c;
}

static void plot_any_blend(uint32_t *rgb, int w, int x, int y, uint32_t c, int alpha)
{
    uint32_t o, a = (uint32_t)alpha, k, r = 0, op;
    if (x < 0 || x >= w || y < 0 || y >= 480) return;
    o = rgb[y * w + x];
    op = 255u - (o >> 24);
    /* over a see-through pixel (the city under it) the colour shows as opaque as the panel */
    for (k = 0; k < 24; k += 8) r |= (((c >> k) & 0xFF) * a + ((o >> k) & 0xFF) * (255u - a) * op / 255u) / 255u << k;
    rgb[y * w + x] = r | (uint32_t)(255u - (a + (255u - a) * op / 255u)) << 24;
}

/* a diamond lying on the floor, half width hw (half height hw / 2): filled, or only its outer `edge` */
static void diamond(uint32_t *rgb, int w, int cx, int cy, int hw, int edge, uint32_t c, int alpha)
{
    int x, y;
    for (y = -hw / 2; y <= hw / 2; y++) {
        for (x = -hw; x <= hw; x++) {
            int d = (x < 0 ? -x : x) + 2 * (y < 0 ? -y : y);
            if (d <= hw && (edge == 0 || d > hw - edge)) plot(rgb, w, cx + x, cy + y, c, alpha);
        }
    }
}

/* ---- what a scanner adds to the scanner ---- */
#define NB_PEDS 256
#define PED_LOCATION 0xau     /* 4: on the map; the game adds 8 while the person fights or is hit (and keeps it
                               * on a dead agent): PED_ON_MAP */
#define PED_ON_MAP(p) ((M[(p) + PED_LOCATION] & ~8u) == 4u)
#define PED_STATE 0xbu        /* 0x11: dead */
#define PED_TYPE 0x1cu        /* 1 pedestrian, 2 agent, 4 police, 8 guard, 16 criminal; the game adds 0x40 once the
                               * person has killed: PED_KIND */
#define PED_KIND(p) (M[(p) + PED_TYPE] & 0x1fu)
#define PED_PERSUADER 0x20u   /* (16 bits) who persuaded it (0: nobody) */
#define PED_WEAPON 0x44u      /* (16 bits) the weapon in its hands (0: none) */
#define NB_STATICS 400
#define STATIC_SIZE 30u
#define STATIC_DESC 0xau      /* 4, 6, 7: on the map */
#define STATIC_SUBTYPE 0x19u  /* 0x0c-0x0f a door, 0x26 a large door */
#define SCANNER_X 0           /* the scanner in a 640 x 480 frame */
#define SCANNER_Y 312
#define SCANNER_SIZE 128

static uint32_t g_scanner_leader; /* the ped the scanner is centred on */
static int g_scanner_scale;       /* its pixels a tile */
static int g_scanner_on;          /* an agent carries a scanner */

static void scanner_dot(uint32_t *rgb, int w, int32_t x, int32_t y, int size, uint32_t c)
{
    int32_t lx = (int16_t)RD16(g_scanner_leader + PED_X), ly = (int16_t)RD16(g_scanner_leader + PED_Y);
    int px = SCANNER_X + SCANNER_SIZE / 2 + (int)((x - lx) * g_scanner_scale / 256);
    int py = SCANNER_Y + SCANNER_SIZE / 2 + (int)((y - ly) * g_scanner_scale / 256);
    int i, j;
    for (j = 0; j < size; j++)
        for (i = 0; i < size; i++) {
            int qx = px + i - size / 2, qy = py + j - size / 2;
            if (qx >= SCANNER_X && qx < SCANNER_X + SCANNER_SIZE && qy >= SCANNER_Y && qy < SCANNER_Y + SCANNER_SIZE)
                rgb[qy * w + qx] = c;
        }
}

#define SCANNER_DOOR 0x3cdcffu
#define SCANNER_CRIMINAL 0xff961eu
#define SCANNER_ARMED 0xff3c28u

static void draw_scanner_extras(uint32_t *rgb, int w)
{
    int i;
    if (!g_scanner_on || g_scanner_leader == 0) return;
    for (i = 0; i < NB_STATICS; i++) {
        uint32_t o = g_addrs->statics + (uint32_t)i * STATIC_SIZE;
        uint8_t sub = M[o + STATIC_SUBTYPE], desc = M[o + STATIC_DESC];
        if ((desc == 4 || desc == 6 || desc == 7) && ((sub >= 0x0c && sub <= 0x0f) || sub == 0x26))
            scanner_dot(rgb, w, (int16_t)RD16(o + PED_X), (int16_t)RD16(o + PED_Y), 2, SCANNER_DOOR);
    }
    for (i = 0; i < NB_PEDS; i++) {
        uint32_t p = g_addrs->peds + (uint32_t)i * PED_SIZE;
        uint8_t type = (uint8_t)PED_KIND(p);
        if (!PED_ON_MAP(p) || M[p + PED_STATE] == 0x11 || RD16(p + PED_PERSUADER) != 0) continue;
        if (type != 1 && type != 16) continue;
        if (RD16(p + PED_WEAPON) != 0)
            scanner_dot(rgb, w, (int16_t)RD16(p + PED_X), (int16_t)RD16(p + PED_Y), 3, SCANNER_ARMED);
        else if (type == 16)
            scanner_dot(rgb, w, (int16_t)RD16(p + PED_X), (int16_t)RD16(p + PED_Y), 2, SCANNER_CRIMINAL);
    }
}

/* ---- the selected agents' boxes: solid ---- */
#define PANEL_X0 0            /* the agent selector panel in a 640 x 480 frame */
#define PANEL_Y0 40
#define PANEL_X1 128
#define PANEL_Y1 232

static int reddish(uint32_t c)
{
    int r = (int)((c >> 16) & 0xFF), g = (int)((c >> 8) & 0xFF), b = (int)(c & 0xFF);
    return r > 150 && r > 2 * g && r > 2 * b;
}

/* as FreeSynd does it: a pixel of a checkerboard has no neighbour of its colour and 3 or 4 of one other colour;
 * lines drawn over it (the digits) are 2 pixels thick, so they stay */
#define SELECTED_COLOUR 0xd7460fu
static const int k_agent_box[4][4] = {{4, 44, 60, 84}, {68, 44, 124, 84}, {4, 142, 60, 182}, {68, 142, 124, 182}};

static void solid_selected_boxes(const uint8_t *pix, const uint32_t *pal, uint32_t *rgb, int w)
{
    static uint8_t mask[(PANEL_Y1 - PANEL_Y0) * (PANEL_X1 - PANEL_X0)];
    static uint16_t pairs[256][256];
    int x, y, a = -1, b = -1, best = 0;
#define PX(x, y) pix[(y) * 640 + (x)] /* the game's picture: 640 wide */
#define MK(x, y) mask[((y) - PANEL_Y0) * (PANEL_X1 - PANEL_X0) + (x) - PANEL_X0]
    memset(mask, 0, sizeof mask);
    memset(pairs, 0, sizeof pairs);
    /* the checkerboard of the selection: the most common pair of colours that has a red */
    for (y = PANEL_Y0 + 1; y < PANEL_Y1 - 1; y++)
        for (x = PANEL_X0 + 1; x < PANEL_X1 - 1; x++) {
            uint8_t c = PX(x, y), n = PX(x - 1, y);
            if (n != c && PX(x + 1, y) == n && PX(x, y - 1) == n && PX(x, y + 1) == n && pairs[c][n] < 60000) pairs[c][n]++;
        }
    for (x = 0; x < 256; x++)
        for (y = 0; y < 256; y++)
            if (pairs[x][y] + pairs[y][x] > best && (reddish(pal[x]) || reddish(pal[y]))) {
                best = pairs[x][y] + pairs[y][x];
                a = x;
                b = y;
            }
    if (best < 100) {
        g_selected = 0;
        return;
    }
    for (y = PANEL_Y0 + 1; y < PANEL_Y1 - 1; y++)
        for (x = PANEL_X0 + 1; x < PANEL_X1 - 1; x++) {
            uint8_t c = PX(x, y), n[4] = {PX(x - 1, y), PX(x + 1, y), PX(x, y - 1), PX(x, y + 1)};
            int k, other = c == a ? b : a, count = 0;
            if (c != a && c != b) continue;
            for (k = 0; k < 4; k++) {
                if (n[k] == c) break;
                count += n[k] == other;
            }
            if (k == 4 && count >= 3) MK(x, y) = 1;
        }
    for (y = PANEL_Y0 + 1; y < PANEL_Y1 - 1; y++)
        for (x = PANEL_X0 + 1; x < PANEL_X1 - 1; x++) {
            uint8_t c = PX(x, y);
            int same, masked;
            if (MK(x, y) || (c != a && c != b)) continue;
            same = (PX(x - 1, y) == c) + (PX(x + 1, y) == c) + (PX(x, y - 1) == c) + (PX(x, y + 1) == c);
            masked = MK(x - 1, y) + MK(x + 1, y) + MK(x, y - 1) + MK(x, y + 1);
            if (same <= 1 && masked >= 3) MK(x, y) = 2;
        }
    for (y = PANEL_Y0; y < PANEL_Y1; y++)
        for (x = PANEL_X0; x < PANEL_X1; x++)
            if (MK(x, y)) rgb[y * w + x] = SELECTED_COLOUR;
    {
        /* which boxes are selected: most of their checkerboard */
        int k, sel = 0;
        for (k = 0; k < 4; k++) {
            int n = 0;
            for (y = k_agent_box[k][1]; y < k_agent_box[k][3]; y++)
                for (x = k_agent_box[k][0]; x < k_agent_box[k][2]; x++) n += MK(x, y) != 0;
            if (n > 200) sel |= 1 << k;
        }
        g_selected = sel;
    }
#undef PX
#undef MK
}

/* ---- blood ---- */
#define PED_HEALTH 0x14u      /* (16 bits) */
#define PED_LAST_ENEMY 0x16u  /* (16 bits) who hit it last, from the level data's people - 2 (0: nobody) */
#define NB_DROPS 256
#define DROPS_A_HIT 18
#define DROP_SPEED 1.2        /* world units a ms (a tile is 256) */
#define DROP_GRAVITY 0.006
#define DROP_LIFE_MS 350
#define HIT_HEIGHT 96         /* the middle of a body above its feet */

typedef struct Drop {
    double x, y, z, vx, vy, vz;
    int32_t floor;
    int life, max_life; /* ms; 0: unused */
} Drop;

static Drop g_drops[NB_DROPS];
static int16_t g_health[NB_PEDS];
static uint8_t g_dead[NB_PEDS];
static uint64_t g_drops_us;
static uint32_t g_rand = 12345u;

static int rnd(int n)
{
    g_rand = g_rand * 1103515245u + 12345u;
    return (int)((g_rand >> 16) % (uint32_t)n);
}

static void spray(uint32_t ped)
{
    double x = (int16_t)RD16(ped + PED_X), y = (int16_t)RD16(ped + PED_Y), dx, dy, len;
    int32_t z = (int16_t)RD16(ped + PED_Z);
    uint32_t enemy = RD16(ped + PED_LAST_ENEMY);
    int i, k = 0;
    /* the way the shot went (any way when the shooter is not known) */
    if (enemy != 0 && enemy + PED_SIZE < NB_PEDS * PED_SIZE + 2u) {
        uint32_t s = g_addrs->peds - 2u + enemy;
        dx = x - (int16_t)RD16(s + PED_X);
        dy = y - (int16_t)RD16(s + PED_Y);
    } else {
        dx = rnd(201) - 100;
        dy = rnd(201) - 100;
    }
    len = dx * dx + dy * dy;
    if (len < 1.0) return;
    len = sqrt(len);
    dx /= len;
    dy /= len;
    for (i = 0; i < DROPS_A_HIT; i++) {
        double spread = (rnd(201) - 100) / 250.0, speed = DROP_SPEED * (0.4 + rnd(61) / 100.0);
        Drop *d;
        while (k < NB_DROPS && g_drops[k].life > 0) k++;
        if (k == NB_DROPS) return;
        d = &g_drops[k];
        d->x = x;
        d->y = y;
        d->z = z + HIT_HEIGHT;
        d->vx = (dx - dy * spread) * speed;
        d->vy = (dy + dx * spread) * speed;
        d->vz = rnd(100) / 100.0 * 0.6;
        d->floor = z;
        d->life = d->max_life = DROP_LIFE_MS - rnd(120);
    }
}

/* every tick: a person whose health went down, or who died, was hit */
static void watch_hits(int first)
{
    int i;
    for (i = 0; i < NB_PEDS; i++) {
        uint32_t p = g_addrs->peds + (uint32_t)i * PED_SIZE;
        int16_t h = (int16_t)RD16(p + PED_HEALTH);
        uint8_t dead = M[p + PED_STATE] == 0x11;
        if (!first && M[p + PED_TYPE] != 0 && PED_ON_MAP(p) && (h < g_health[i] || (dead && !g_dead[i])))
            spray(p);
        g_health[i] = h;
        g_dead[i] = dead;
    }
}

#define BLOOD_COLOUR 0x960a0au

static void draw_drops(uint32_t *rgb, int w)
{
    uint64_t now = host_time_us();
    int elapsed = g_drops_us ? (int)((now - g_drops_us) / 1000u) : 0, i;
    if (elapsed > 100) elapsed = 100;
    if (g_paused) elapsed = 0;
    g_drops_us = now;
    for (i = 0; i < NB_DROPS; i++) {
        Drop *d = &g_drops[i];
        int fx, fy;
        if (d->life <= 0) continue;
        d->life -= elapsed;
        if (d->life <= 0) continue;
        if (d->z > d->floor) {
            d->x += d->vx * elapsed;
            d->y += d->vy * elapsed;
            d->z += d->vz * elapsed;
            d->vz -= DROP_GRAVITY * elapsed;
            if (d->z < d->floor) d->z = d->floor; /* landed: it stays until it is gone */
        }
        world_to_frame((int32_t)d->x, (int32_t)d->y, (int32_t)d->z, &fx, &fy);
        {
            int alpha = 255 * d->life / d->max_life; /* it fades out */
            plot(rgb, w, fx, fy, BLOOD_COLOUR, alpha);
            plot(rgb, w, fx + 1, fy, BLOOD_COLOUR, alpha);
            plot(rgb, w, fx, fy + 1, BLOOD_COLOUR, alpha);
            plot(rgb, w, fx + 1, fy + 1, BLOOD_COLOUR, alpha);
        }
    }
}

/* ---- hats in the colours of the companies ---- */
#define HAT_COLOUR 6          /* the hats' colour in the agents' sprites (the first company's) */
#define AGENTS_A_COMPANY 8    /* company c has the people 8c to 8c + 7 */
#define COMPANY_COLOUR 0xfu

/* a company's colour in true colour: the game's (in the palette of the mission) */
static uint32_t company_rgb(uint32_t company, const uint32_t *pal)
{
    return pal[M[g_addrs->colours + M[company + COMPANY_COLOUR]]];
}

static void company_hats(const uint8_t *pix, const uint32_t *pal, uint32_t *rgb, int w)
{
    int i;
    for (i = 0; i < 8 * AGENTS_A_COMPANY; i++) {
        uint32_t p = g_addrs->peds + (uint32_t)i * PED_SIZE;
        uint32_t company = g_addrs->companies + (uint32_t)(i / AGENTS_A_COMPANY) * g_addrs->company_size;
        uint32_t colour = company_rgb(company, pal);
        int fx, fy, x, y;
        if (PED_KIND(p) != 2 || !PED_ON_MAP(p) || colour == pal[HAT_COLOUR]) continue;
        world_to_frame((int16_t)RD16(p + PED_X), (int16_t)RD16(p + PED_Y), (int16_t)RD16(p + PED_Z), &fx, &fy);
        /* the head, below the number of an agent of the squad */
        for (y = fy - 31; y <= fy - 14; y++)
            for (x = fx - 8; x <= fx + 8; x++)
                if (x >= VIEW_LEFT && x < w && y >= GAME_TOP && y < GAME_TOP + 400 && pix[y * w + x] == HAT_COLOUR)
                    rgb[y * w + x] = colour;
    }
}

/* development: SYND_RENDER_TEST=match logs how many pixels of the map the renderer draws as the game does (once
 * a second; the first time it also looks for the tiles' offset); =show draws the renderer's city instead */
static void render_test(uint32_t *rgb, const uint32_t *pal)
{
    static uint32_t mine[640 * 480];
    static uint64_t next;
    static int calibrated;
    const char *mode = getenv("SYND_RENDER_TEST");
    int x, y, same = 0;
    uint64_t now = host_time_us();
    if (strcmp(mode, "show") == 0) {
        for (y = 40; y < 440; y++)
            for (x = 128; x < 640; x++) rgb[y * 640 + x] = 0;
        render_city(rgb, 640, 480, pal, 128, 40, 640, 440, 0);
        return;
    }
    if (now < next) return;
    next = now + 1000000u;
    if (!calibrated) {
        int best = -1, bx = 0, by = 0, dx, dy;
        calibrated = 1;
        for (dy = 0; dy < 80; dy += 2)
            for (dx = 64; dx < 160; dx += 2) {
                int n = 0;
                render_tile_dx = dx;
                render_tile_dy = dy;
                memset(mine, 0, sizeof mine);
                render_city(mine, 640, 480, pal, 128, 40, 640, 440, 0);
                for (y = 40; y < 440; y += 2)
                    for (x = 128; x < 640; x += 2) n += mine[y * 640 + x] == rgb[y * 640 + x];
                if (n > best) {
                    best = n;
                    bx = dx;
                    by = dy;
                }
            }
        render_tile_dx = bx;
        render_tile_dy = by;
        rt_log("render: tiles at %+d %+d", bx, by);
    }
    memset(mine, 0, sizeof mine);
    render_city(mine, 640, 480, pal, 128, 40, 640, 440, 0);
    for (y = 40; y < 440; y++)
        for (x = 128; x < 640; x++) same += mine[y * 640 + x] == rgb[y * 640 + x];
    rt_log("render: %.1f%% of the map as the game draws it", 100.0 * same / (512.0 * 400.0));
}

/* ---- the city drawn by render.c, moving smoothly ---- */
static const uint32_t *g_overlay_pal;

static int renderer_on(void)
{
    const char *e = getenv("SYND_RENDER");
    return g_addrs != NULL && (e == NULL || strcmp(e, "off") != 0);
}

/* the player's company in a colour of the player's choice (0: the game's own) */
static volatile uint32_t g_player_colour;

/* ---- Configure Company: every colour and logo in two grids under the game's panel, one click each ----
 * The game's 8 company colours (as its preview draws them), then 18 more: one of these is shown in true colour
 * (the agents' hats), the game keeping the nearest of its own (the world map, its menus). */
#define NB_GAME_COLOURS 8
#define NB_PICK_COLOURS 26
#define NB_LOGOS 40
static const uint32_t k_pick_colours[NB_PICK_COLOURS] = {
    0xAA2400, 0x4D5979, 0xFF3C08, 0xFFA65D, 0xE3DB28, 0xDFFFFF, 0x967918, 0x008EBA, /* the game's */
    0xDC143C, 0xFF8C00, 0xFFD700, 0x9ACD32, 0x2ECC71, 0x00C896, 0x00E5FF, 0x5DADE2,
    0x2F4FD8, 0x5B2C9F, 0x9B59B6, 0xFF00C8, 0xFF8FB8, 0xF4F4F4, 0x8A9AA8, 0x303030,
    0x8B5A2B, 0x008080, /* brown, teal */
};
#define PLAYER_COLOUR_FILE "company_colour.txt"
static uint32_t g_config_us;      /* Configure Company was drawn then */
static uint32_t g_config_logos;   /* the game's logos (32 x 32, 254 the colour) */
static int g_config_logo, g_config_colour = -1; /* the game's, as it edits them */
static volatile int g_pick_logo = -1, g_pick_colour = -1;
static int g_player_pick;         /* the colour chosen (0..23) */

/* --colour (headless): the hats in `rgb`, and the menus too when it is one of the colours to choose from */
void game_set_player_colour(uint32_t rgb)
{
    int k;
    g_player_colour = rgb;
    for (k = 0; k < NB_PICK_COLOURS; k++)
        if (k_pick_colours[k] == (rgb & 0xFFFFFFu)) g_player_pick = k;
}

static void player_colour_save(void)
{
    char path[1200];
    FILE *f;
    snprintf(path, sizeof path, "%s/%s", rt_user_dir, PLAYER_COLOUR_FILE);
    f = fopen(path, "w");
    if (f == NULL) return;
    fprintf(f, "%d\n", g_player_pick);
    fclose(f);
}

static void player_colour_load(void)
{
    char path[1200];
    FILE *f;
    int k = -1;
    snprintf(path, sizeof path, "%s/%s", rt_user_dir, PLAYER_COLOUR_FILE);
    f = fopen(path, "r");
    if (f == NULL) return;
    if (fscanf(f, "%d", &k) == 1 && k >= NB_GAME_COLOURS && k < NB_PICK_COLOURS) {
        g_player_pick = k;
        g_player_colour = 0xFF000000u | k_pick_colours[k];
    }
    fclose(f);
}

/* ---- the agents' coats: a colour of the player's choice for the coats of the squad (over every mission's own) ----
 * 0: as the game draws it; the company's colour (COAT_COMPANY): the hats' */
#define NB_COATS 15
#define COAT_SUBTLE 0x1000000u /* with a coat's colour: its highlights subtle (the renderer's and the shader's bit 24) */
#define COAT_COMPANY 13
static const uint32_t k_coats[NB_COATS] = {
    0, 0x101012, 0x2A2C30, 0x4E5560, 0x1C2840, 0x2E3A2A, 0x4A5236, 0x4A3020, 0x8A6A44, 0x4C0608 /* dark blood red */, 0x8C2A22,
    0xC8C4BC, 0x6A5A7A, 0 /* the company's */, 0x34050A | COAT_SUBTLE /* a darker red, its highlights subtle */};
#define AGENT_COAT_FILE "agent_coat.txt"
static volatile int g_coat_pick; /* 0: as drawn */

static uint32_t coat_rgb(int k)
{
    if (k == COAT_COMPANY) return g_player_colour != 0 ? g_player_colour & 0xFFFFFFu : k_pick_colours[g_player_pick];
    return k > 0 && k < NB_COATS ? k_coats[k] | (k_coats[k] == 0 ? 1u : 0u) : 0;
}

static void coat_save(void)
{
    char path[1200];
    FILE *f;
    snprintf(path, sizeof path, "%s/%s", rt_user_dir, AGENT_COAT_FILE);
    f = fopen(path, "w");
    if (f == NULL) return;
    fprintf(f, "%d\n", g_coat_pick);
    fclose(f);
}

static void coat_load(void)
{
    char path[1200];
    FILE *f;
    int k = 0;
    snprintf(path, sizeof path, "%s/%s", rt_user_dir, AGENT_COAT_FILE);
    f = fopen(path, "r");
    if (f == NULL) return;
    if (fscanf(f, "%d", &k) == 1 && k >= 0 && k < NB_COATS) g_coat_pick = k;
    fclose(f);
}

/* the game's own colour nearest to colour k */
static int nearest_game_colour(int k)
{
    int i, best = 0;
    long bd = -1;
    for (i = 0; i < NB_GAME_COLOURS; i++) {
        long d = 0;
        int c;
        for (c = 0; c < 24; c += 8) {
            long e = (long)((k_pick_colours[k] >> c) & 0xFF) - (long)((k_pick_colours[i] >> c) & 0xFF);
            d += e * e;
        }
        if (bd < 0 || d < bd) {
            bd = d;
            best = i;
        }
    }
    return best;
}

/* the game draws a logo: on Configure Company, what it edits is read, and changed to a choice made in the grids */
static int on_draw_logo(uint32_t addr)
{
    uint32_t at, cat;
    (void)addr;
    if (RD32(R.esp) != g_addrs->logo_ret) return 0;
    at = R.esp + g_addrs->logo_local;
    cat = R.esp + g_addrs->colour_local;
    if (g_pick_logo >= 0) {
        M[at] = (uint8_t)g_pick_logo;
        WR32(R.esp + 4u, (uint32_t)g_pick_logo);
        g_pick_logo = -1;
    }
    if (g_pick_colour >= 0) {
        M[cat] = (uint8_t)nearest_game_colour(g_pick_colour);
        WR32(R.esp + 8u, M[cat]);
        g_player_pick = g_pick_colour;
        g_player_colour = g_pick_colour >= NB_GAME_COLOURS ? 0xFF000000u | k_pick_colours[g_pick_colour] : 0;
        player_colour_save();
        g_pick_colour = -1;
    }
    g_config_logo = M[at];
    g_config_colour = M[cat];
    g_config_logos = RD32(R.esp + 28u);
    g_config_us = (uint32_t)(host_time_us() / 1000u);
    return 0;
}

/* where the grids are on the 320 x 200 screen: each centred under the game's panel (x 140 to 306) */
#define PICK_BRIGHT 0x61FF24u
#define PANEL_MID 223
#define PICK_ROW (NB_PICK_COLOURS / 2) /* the colours in 2 rows */
#define GRID_X 146 /* the panel's labels and grids: all from the same left edge */
#define PICK_X GRID_X
#define PICK_Y 25
#define SWATCH 10
#define LOGO_CELL 16   /* a logo 15 x 15 and a gap */
#define LOGO_SIZE 15
#define LOGOS_X GRID_X
#define LOGOS_Y (PICK_Y + 2 * (SWATCH + 1) + 14)

/* ---- the menus as wide as the window: the game's 320 x 200 picture in the middle of a wider one; on the green menus
 * (the desk photo and the frame round it, in all of them: its bright line, palette entry FRAME_INDEX, at columns 3
 * and 317, rows 2 and 197) the sides are the desk's dark green background, the desk's picture fading into it at the
 * game's edges, the frame round all of it.  While the game plays the desk's animation (the desk in colour, the
 * green wiping down over it, the frame drawn) each side is as the game's row beside it is: black beside the
 * coloured desk.  menu_sides.h: the desk's palette entries ---- */
#define FRAME_INDEX 252
#define MENU_BG 0x082800u /* the menus' dark green (the mission's menu, the choice of game) */
static int g_menu_w = 320, g_menu_off; /* the menu's picture, and where the game's is in it */
static volatile int g_desk; /* the game plays MSCRENUP.DAT: the desk in colour, then the green taking it over */

/* the menus' animations (Syndicate's DATA folder): MSCRENUP.DAT the desk's, any other another screen's */
void game_file_opened(const char *path)
{
    static const char *const k_screens[] = {"MBRIEF", "MBRIEOUT", "MCONFUP", "MCONFOUT", "MDEBRIEF", "MDEOUT", "MMAP",
                                            "MMAPOUT", "MOPTION", "MOPTOUT", "MRESRCH", "MRESOUT", "MSELECT", "MSELOUT",
                                            "MLOSA", "MLOSAOUT", "MMULTI", "MMULTOUT", "MTITLE", "MENDWIN", "MENDLOSE",
                                            "MGAMEWIN", "MLOSEGAM"};
    const char *name = path;
    char base[16];
    size_t k, n;
    for (k = 0; path[k]; k++)
        if (path[k] == '/' || path[k] == '\\' || path[k] == ':') name = path + k + 1;
    for (n = 0; name[n] && name[n] != '.' && n < sizeof base - 1; n++) base[n] = (char)toupper((unsigned char)name[n]);
    base[n] = 0;
    if (strcmp(base, "MSCRENUP") == 0) g_desk = 1;
    for (k = 0; k < sizeof k_screens / sizeof k_screens[0]; k++)
        if (strcmp(base, k_screens[k]) == 0) g_desk = 0;
}

/* how bright the palette has the desk's entries (`ref`, their colours 0..63), each channel (1: as bright as those
 * are; less while the game fades a menu) */
static void palette_bright(const uint32_t *pal, const unsigned char (*ref)[4], int n, float bright[3])
{
    int c, k;
    for (c = 0; c < 3; c++) {
        uint32_t now = 0, was = 0;
        for (k = 0; k < n; k++) {
            uint32_t v = ref[k][1 + c];
            now += (pal[ref[k][0]] >> (16 - 8 * c)) & 255u;
            was += v << 2 | v >> 4;
        }
        bright[c] = was == 0 || now * 100u >= was * 98u ? 1.0f : (float)now / (float)was;
    }
}

/* the outpainted sides (menu_backdrop.h, JPEG) to the platform, which draws them at the display's resolution: 1
 * when it does */
static int side_images(void)
{
    uint32_t *px[4];
    int k, w = 0, h = 0, ok = 1, on;
    for (k = 0; k < 4; k++) {
        int n, i;
        unsigned char *d = stbi_load_from_memory(k_menu_backdrop[k], (int)k_menu_backdrop_size[k], &w, &h, &n, 4);
        px[k] = d != NULL ? (uint32_t *)malloc(sizeof(uint32_t) * (size_t)w * (size_t)h) : NULL;
        if (px[k] == NULL)
            ok = 0;
        else
            for (i = 0; i < w * h; i++)
                px[k][i] = (uint32_t)d[i * 4] << 16 | (uint32_t)d[i * 4 + 1] << 8 | d[i * 4 + 2];
        stbi_image_free(d);
    }
    on = ok && host_menu_side_images((const uint32_t *const *)px, w, h);
    for (k = 0; k < 4; k++) free(px[k]);
    return on;
}

/* the desk in colour between x0 and x1 of a row (its entries more than the green one's) */
static int colour_part(const uint8_t *row, int x0, int x1)
{
    int x, colour = 0, green = 0;
    for (x = x0; x < x1; x++) {
        uint8_t i = row[x];
        if (k_menu_colour_set[i >> 3] & (1u << (i & 7))) colour++;
        else green++;
    }
    return colour > green;
}

/* the mouse on the game's 320 x 200 picture (left of it, right of it: past its edges) */
static void menu_mouse(int *x, int *y)
{
    int fx, fy;
    mouse_fraction(&fx, &fy);
    *x = (int)((long long)fx * g_menu_w / 65536) - g_menu_off;
    *y = (int)((long long)fy * 200 / 65536);
}

/* a green menu: the frame's bright line where it is in all of them */
static int menu_framed(const uint8_t *index)
{
    int y, x, n = 0;
    for (y = 4; y < 196; y++) n += index[y * 320 + 3] == FRAME_INDEX && index[y * 320 + 317] == FRAME_INDEX;
    for (x = 4; x < 316; x++) n += index[2 * 320 + x] == FRAME_INDEX && index[197 * 320 + x] == FRAME_INDEX;
    return n >= (192 + 312) * 9 / 10;
}

#define VIGNETTE 18 /* the game's columns over which the desk's picture fades into the sides (within the
                     * outpainted sides' overlap under it) */
#define SEE_THROUGH 0xFF000000u /* a pixel of the frame the platform's drawing under it shows through */

/* the green desk's darkest palette entry (its background) */
static int darkest_photo(void)
{
    int k, best = 0, bl = 1 << 30;
    for (k = 0; k < MENU_PHOTO_N; k++) {
        int l = k_menu_photo[k][1] * 3 + k_menu_photo[k][2] * 6 + k_menu_photo[k][3];
        if (l < bl) bl = l, best = k;
    }
    return k_menu_photo[best][0];
}

/* `a` of `b` (0..256) and the rest of `c` */
static uint32_t blend(uint32_t c, uint32_t b, int a)
{
    uint32_t out = 0;
    int k;
    for (k = 0; k < 24; k += 8)
        out |= (uint32_t)((((b >> k) & 255u) * (uint32_t)a + ((c >> k) & 255u) * (uint32_t)(256 - a)) >> 8) << k;
    return out;
}

/* `game`, the game's picture (320 x 200, what this version draws on it included), into the menu's `rgb` (w wide) */
static void wide_menu(const uint8_t *index, const uint32_t *pal, const uint32_t *game, uint32_t *rgb, int w)
{
    static uint8_t green_set[32];
    static int hardware = -1; /* the platform draws the outpainted sides */
    /* the choice of game: its own picture, framed, plain sides */
    int off = (w - 320) / 2, x, y, framed = g_pick_active || menu_framed(index), desk = g_desk && !g_pick_active;
    uint32_t dark = g_pick_active ? MENU_BG : pal[darkest_photo()] & 0xFFFFFFu;
    HostMenuSides sides;
    if (green_set[k_menu_photo[0][0] >> 3] == 0)
        for (x = 0; x < MENU_PHOTO_N; x++) green_set[k_menu_photo[x][0] >> 3] |= (uint8_t)(1u << (k_menu_photo[x][0] & 7));
    if (hardware < 0) hardware = side_images();
    memset(&sides, 0, sizeof sides);
    sides.on = hardware && !g_pick_active && (framed || desk);
    sides.x0[0] = off - MENU_SIDE_W;
    sides.x1[0] = off + MENU_BACKDROP_OVERLAP;
    sides.x0[1] = off + 320 - MENU_BACKDROP_OVERLAP;
    sides.x1[1] = off + 320 + MENU_SIDE_W;
    palette_bright(pal, k_menu_colour, MENU_COLOUR_N, sides.bright[0]);
    palette_bright(pal, k_menu_photo, MENU_PHOTO_N, sides.bright[1]);
    for (y = 0; y < 200; y++) {
        uint32_t *row = rgb + y * w;
        const uint32_t *g = game + y * 320;
        const uint8_t *ix = index + y * 320;
        int line = (y >= 1 && y <= 3) || (y >= 196 && y <= 198); /* a row of the frame's top or bottom */
        /* each side as the game's picture is beside it (the green wipes over the coloured desk) */
        int left_colour = desk && colour_part(ix, 6, 22), right_colour = desk && colour_part(ix, 298, 314);
        /* the sides: the outpainted desk under them (see-through), else the desk's background colour */
        uint32_t lbg = sides.on ? SEE_THROUGH : left_colour ? 0 : dark;
        uint32_t rbg = sides.on ? SEE_THROUGH : right_colour ? 0 : dark;
        const uint8_t *lset = left_colour ? k_menu_colour_set : green_set;
        const uint8_t *rset = right_colour ? k_menu_colour_set : green_set;
        if (!left_colour) sides.green_rows[0][y >> 5] |= 1u << (y & 31);
        if (!right_colour) sides.green_rows[1][y >> 5] |= 1u << (y & 31);
        for (x = 0; x < w; x++) row[x] = 0;
        memcpy(row + off, g, sizeof *g * 320);
        if (!framed && !desk) continue;
        /* the game's frame at its sides too (in green its dark lines are there before the bright one is drawn), but
         * for the top and bottom lines going on */
        for (x = 0; x < off; x++) {
            row[x] = lbg;
            row[off + 320 + x] = rbg;
        }
        for (x = 0; x < 6; x++) {
            row[off + x] = framed && line ? g[8] : lbg;
            row[off + 314 + x] = framed && line ? g[311] : rbg;
        }
        /* the desk's own picture fading into the sides (its pixels only, not what is drawn over it) */
        for (x = 0; x < VIGNETTE && !g_pick_active; x++) {
            int a = 256 * (VIGNETTE - x) / (VIGNETTE + 1), l = 6 + x, r = 313 - x;
            uint32_t see = (uint32_t)(a * 255 / 256) << 24;
            if (lset[ix[l] >> 3] & (1u << (ix[l] & 7)))
                row[off + l] = sides.on ? (row[off + l] & 0xFFFFFFu) | see : blend(row[off + l], lbg, a);
            if (rset[ix[r] >> 3] & (1u << (ix[r] & 7)))
                row[off + r] = sides.on ? (row[off + r] & 0xFFFFFFu) | see : blend(row[off + r], rbg, a);
        }
        if (!framed) continue; /* the desk before its frame is drawn */
        if (line)
            for (x = 2; x < off + 6; x++) {
                row[x] = g[8];
                row[w - 1 - x] = g[311];
            }
        /* and its sides at the picture's */
        if (y >= 1 && y <= 198)
            for (x = 2; x < 5; x++) {
                row[x] = g[x];
                row[w - 320 + 314 + x] = g[314 + x];
            }
    }
    host_menu_sides(&sides);
}

/* the pointer on a wide menu: the game draws it into its picture, which ends at the game's edges, so with the mouse
 * on a side it stays at the edge, cut by it.  The picture without it is kept (away from it): what differs near the
 * game's pointer is the pointer, its shape learnt while it is well inside the picture; past an edge the picture is
 * put back under the game's and the shape drawn where the mouse is */
#define POINTER_MAX 1200
typedef struct PointerPx {
    int16_t x, y;
    uint32_t c;
} PointerPx;
static PointerPx g_pointer[POINTER_MAX]; /* its shape, from the mouse's point */
static int g_pointer_n, g_pointer_x, g_pointer_y; /* and where it is drawn (the game's columns: past them on a side) */

/* 1 when the pointer is to be drawn on a side (pointer_draw); `out`: the game's picture (index) without its pointer
 * then */
static int pointer_past_edge(const uint8_t *index, const uint32_t *pal, uint32_t *game, uint8_t *out)
{
    static uint8_t ref[320 * 200];
    static PointerPx seen[POINTER_MAX];
    int mx, my, gx, gy, x, y, n = 0;
    menu_mouse(&mx, &my);
    gx = mx < 0 ? 0 : mx > 319 ? 319 : mx;
    gy = my < 0 ? 0 : my > 199 ? 199 : my;
    memcpy(out, index, 320 * 200);
    for (y = 0; y < 200; y++)
        for (x = 0; x < 320; x++) {
            int near = x >= gx - 24 && x < gx + 24 && y >= gy - 24 && y < gy + 28;
            int i = y * 320 + x;
            if (!near) {
                ref[i] = index[i];
            } else if (index[i] != ref[i] && n < POINTER_MAX) {
                seen[n].x = (int16_t)(x - gx);
                seen[n].y = (int16_t)(y - gy);
                seen[n].c = pal[index[i]] & 0xFFFFFFu;
                n++;
                if (mx != gx) { /* the game's, at the edge, away */
                    game[i] = pal[ref[i]] & 0xFFFFFFu;
                    out[i] = ref[i];
                }
            }
        }
    if (n > 0 && gx >= 24 && gx < 296 && gy >= 24 && gy < 172) {
        memcpy(g_pointer, seen, sizeof seen[0] * (size_t)n);
        g_pointer_n = n;
    }
    g_pointer_x = mx;
    g_pointer_y = gy;
    return mx != gx && g_pointer_n > 0;
}

static void pointer_draw(uint32_t *rgb, int w, int on)
{
    int k;
    for (k = 0; on && k < g_pointer_n; k++) {
        int x = g_menu_off + g_pointer_x + g_pointer[k].x, y = g_pointer_y + g_pointer[k].y;
        if (x >= 0 && x < w && y >= 0 && y < 200) rgb[y * w + x] = g_pointer[k].c;
    }
}

static int config_shown(void)
{
    return g_config_logos != 0 && (uint32_t)(host_time_us() / 1000u) - g_config_us < 300u;
}

/* ---- Configure Company laid out again: one panel at the right (COMPANY COLOUR, LOGO, COAT COLOUR, each a grid, over
 * the game's SELECT DETAIL TO CHANGE box, which is not shown); at the left the logo, the company's name in a box
 * (a click on it: the name typed there, with the game's own CHANGE COMPANY NAME behind the panel; Enter or a click
 * elsewhere ends it) and an agent in the hat and the coat chosen.  The player's name is not asked for ---- */
#define CFG_PANEL_X0 140
#define CFG_PANEL_Y0 11
#define CFG_PANEL_X1 314
#define CFG_PANEL_Y1 163
#define PANEL_BG 0x031C03u
#define PANEL_LINE 0x38C818u
#define COAT_ROW 15
#define COAT_X GRID_X
#define COAT_Y 147
#define PREVIEW_X 40 /* the agent's feet: seen from the front, from behind */
#define PREVIEW_X2 98
#define PREVIEW_Y 162
#define PREVIEW_FRAME 378 /* an agent standing: its front, its back */
#define PREVIEW_FRAME2 377
#define NAMEBOX_X0 14
#define NAMEBOX_X1 126
#define NAMEBOX_Y0 46
#define NAMEBOX_Y1 58
#define GAME_BOXES_X0 12 /* the game's two name boxes: covered */
#define GAME_BOXES_X1 92
#define GAME_BOXES_Y0 44
#define GAME_BOXES_Y1 68
#define NAME_CLICK_X 400 /* the game's COMPANY NAME item (behind the panel), in its mouse's coordinates: clicked for the player */
#define NAME_CLICK_Y 98
#define DETAILS_DOT_X 169 /* its bullet: the game shows its list of details (no name is being typed) */
#define DETAILS_DOT_Y 49
static int g_details_shown;
static volatile int g_name_edit; /* the name is being typed: 1 asked for, 2 the game is in it */
static uint8_t g_name_old[17];   /* the name before it */
static uint8_t *load_data(const char *name, size_t *size);
static void frame_box(uint32_t *rgb, int w, int h, int x0, int y0, int x1, int y1, uint32_t c);
static void menu_text_fit(uint32_t *pic, int w, int x, int y, const char *t, uint32_t c, int width);
static int g_font_loaded;
static void load_menu_font(void);
static void fill_box(uint32_t *rgb, int w, int x0, int y0, int x1, int y1, uint32_t c, int alpha);

/* where the game keeps the name being typed, and the screen's copy of the company's name (the function's locals:
 * the same place in every visit) */
static uint32_t name_typed(void)
{
    switch (g_addrs->game) {
    case GAME_SYN: return 0x453cf0u;
    case GAME_SYN_S: return 0x4514f4u;
    case GAME_SYN_G: return 0x451554u;
    case GAME_AR: return 0x46949cu;
    case GAME_AR_S: return 0x466b8cu;
    case GAME_AR_G: return 0x466bfcu;
    default: return 0;
    }
}

static uint32_t name_kept(void)
{
    return g_addrs->ar ? name_typed() - 0x14u : name_typed() + 0x14u;
}

/* before the grids: the game's own state seen (its list of details shown or not), then the panel over its box */
static void config_panel(uint32_t *rgb, int w, int h)
{
    uint32_t b = rgb[DETAILS_DOT_Y * w + DETAILS_DOT_X], o = rgb[DETAILS_DOT_Y * w + DETAILS_DOT_X - 5];
    int x, y;
    g_details_shown = ((b >> 8) & 255) > 60 && ((b >> 16) & 255) < 100 && ((o >> 8) & 255) < 60; /* the dot, dark round it */
    if (g_name_edit == 1 && !g_details_shown) g_name_edit = 2;
    else if (g_name_edit == 2 && g_details_shown) {
        g_name_edit = 0;
        if (M[name_kept()] == 0) memcpy(M + name_kept(), g_name_old, 17); /* nothing typed: as it was */
    }
    for (y = CFG_PANEL_Y0 - 2; y < CFG_PANEL_Y1; y++)
        for (x = CFG_PANEL_X0 - 2; x < CFG_PANEL_X1 + 2; x++) rgb[y * w + x] = PANEL_BG;
    frame_box(rgb, w, h, CFG_PANEL_X0, CFG_PANEL_Y0, CFG_PANEL_X1, CFG_PANEL_Y1, PANEL_LINE);
    if (!g_font_loaded) load_menu_font();
    menu_text_fit(rgb, w, PICK_X, PICK_Y - 10, "COMPANY COLOUR", PICK_BRIGHT, 150);
    menu_text_fit(rgb, w, LOGOS_X, LOGOS_Y - 10, "LOGO", PICK_BRIGHT, 150);
    menu_text_fit(rgb, w, COAT_X, COAT_Y - 10, "COAT COLOUR", PICK_BRIGHT, 150);
}

/* after them: the coats' grid, the name's box, the agent */
static void config_coats(uint32_t *rgb, int w, int h, uint32_t hat)
{
    static int loaded;
    char name[24];
    const uint8_t *src = M + (g_name_edit == 2 ? name_typed() : name_kept());
    int k, x, y, n;
    if (!loaded) {
        size_t n1, n2, n3, n4;
        uint8_t *tab = load_data("HSPR-0.TAB", &n1), *dat = load_data("HSPR-0.DAT", &n2);
        uint8_t *fra = load_data("HFRA-0.ANI", &n3), *ele = load_data("HELE-0.ANI", &n4);
        loaded = 1;
        if (tab && dat && fra && ele) render_preview_files(tab, n1, dat, n2, fra, n3, ele, n4);
    }
    for (k = 0; k < NB_COATS; k++) {
        int x0 = COAT_X + (k % COAT_ROW) * (SWATCH + 1), y0 = COAT_Y + (k / COAT_ROW) * (SWATCH + 1);
        uint32_t c = k == 0 ? 0x6A5434u : coat_rgb(k) & 0xFFFFFFu;
        for (y = y0; y < y0 + SWATCH; y++)
            for (x = x0; x < x0 + SWATCH; x++) {
                uint32_t v = c;
                if (k == 0 && (x - x0 == y - y0 || x - x0 == SWATCH - 1 - (y - y0))) v = 0x0A1A0Au; /* as drawn: a cross */
                if (k == COAT_COMPANY && x - x0 >= 3 && x - x0 < SWATCH - 3 && y - y0 >= 3 && y - y0 < SWATCH - 3) v = 0;
                rgb[y * w + x] = v;
            }
        frame_box(rgb, w, h, x0, y0, x0 + SWATCH, y0 + SWATCH, k == g_coat_pick ? PICK_BRIGHT : 0x082800u);
    }
    /* the game's name boxes: the picture's row under them over them; then the company's name in its box */
    for (y = GAME_BOXES_Y0; y < GAME_BOXES_Y1; y++)
        for (x = GAME_BOXES_X0; x < GAME_BOXES_X1; x++) rgb[y * w + x] = rgb[(GAME_BOXES_Y1 + 1) * w + x];
    fill_box(rgb, w, NAMEBOX_X0, NAMEBOX_Y0, NAMEBOX_X1, NAMEBOX_Y1, PANEL_BG, 210);
    frame_box(rgb, w, h, NAMEBOX_X0, NAMEBOX_Y0, NAMEBOX_X1, NAMEBOX_Y1, g_name_edit ? PICK_BRIGHT : PANEL_LINE);
    for (n = 0; n < 16 && src[n] >= 32 && src[n] < 127; n++) name[n] = (char)src[n];
    if (g_name_edit && ((host_time_us() / 350000u) & 1u)) name[n++] = '_';
    name[n] = '\0';
    if (n > 0)
        menu_text_fit(rgb, w, NAMEBOX_X0 + 4, NAMEBOX_Y0 + 3, name, PICK_BRIGHT, NAMEBOX_X1 - NAMEBOX_X0 - 8);
    else if (!g_name_edit)
        menu_text_fit(rgb, w, NAMEBOX_X0 + 4, NAMEBOX_Y0 + 3, "COMPANY NAME", 0x1C9200u, NAMEBOX_X1 - NAMEBOX_X0 - 8);
    render_preview(rgb, w, h, PREVIEW_X, PREVIEW_Y, 3, PREVIEW_FRAME, hat, coat_rgb(g_coat_pick));
    render_preview(rgb, w, h, PREVIEW_X2, PREVIEW_Y, 3, PREVIEW_FRAME2, hat, coat_rgb(g_coat_pick));
}

/* a click on Configure Company: in a grid, the choice; on the name, its typing; 1: the click is not the game's (the
 * game's own list is behind the panel) */
static int config_click(void)
{
    int x, y;
    menu_mouse(&x, &y);
    if (g_name_edit) { /* a click while the name is typed: it is done (Enter) */
        rt_key_event(0x1Cu, 1);
        rt_key_event(0x1Cu, 0);
        return 1;
    }
    if (x >= NAMEBOX_X0 && x < NAMEBOX_X1 && y >= NAMEBOX_Y0 && y < NAMEBOX_Y1) {
        if (g_details_shown) {
            /* typed anew (the game's own typing puts the letters before the name there is) */
            memcpy(g_name_old, M + name_kept(), 17);
            memset(M + name_kept(), 0, 17);
            memset(M + name_typed(), 0, 17);
            g_name_edit = 1;
            rt_mouse_click_at(NAME_CLICK_X, NAME_CLICK_Y);
        }
        return 1;
    }
    if (x >= GAME_BOXES_X0 && x < GAME_BOXES_X1 && y >= GAME_BOXES_Y0 && y < GAME_BOXES_Y1) return 1;
    if (x < CFG_PANEL_X0 || x >= CFG_PANEL_X1 || y < CFG_PANEL_Y0 || y >= CFG_PANEL_Y1) return 0;
    if (x >= COAT_X && x < COAT_X + COAT_ROW * (SWATCH + 1) && y >= COAT_Y && y < COAT_Y + SWATCH + 1) {
        int k = (x - COAT_X) / (SWATCH + 1);
        if (k < NB_COATS) {
            g_coat_pick = k;
            coat_save();
        }
    } else if (y >= PICK_Y && y < PICK_Y + 2 * (SWATCH + 1) && x >= PICK_X) {
        int k = (y - PICK_Y) / (SWATCH + 1) * PICK_ROW + (x - PICK_X) / (SWATCH + 1);
        if ((x - PICK_X) / (SWATCH + 1) < PICK_ROW && k < NB_PICK_COLOURS) g_pick_colour = k;
    } else if (y >= LOGOS_Y && y < LOGOS_Y + 4 * LOGO_CELL && x >= LOGOS_X) {
        int k = (y - LOGOS_Y) / LOGO_CELL * 10 + (x - LOGOS_X) / LOGO_CELL;
        if ((x - LOGOS_X) / LOGO_CELL < 10 && k < NB_LOGOS) g_pick_logo = k;
    }
    return 1;
}

static void frame_box(uint32_t *rgb, int w, int h, int x0, int y0, int x1, int y1, uint32_t c)
{
    int x, y;
    for (x = x0; x < x1; x++)
        for (y = y0; y < y1; y += (y == y0 ? y1 - y0 - 1 : 1)) {
            if (x >= 0 && x < w && y >= 0 && y < h) rgb[y * w + x] = c;
            if (y1 - y0 <= 1) break;
        }
    for (y = y0; y < y1; y++) {
        if (x0 >= 0 && x0 < w && y >= 0 && y < h) rgb[y * w + x0] = c;
        if (x1 - 1 >= 0 && x1 - 1 < w && y >= 0 && y < h) rgb[y * w + x1 - 1] = c;
    }
}

/* the player's company's colour as the game has it (its palette entry) */
static int player_colour_index(void)
{
    uint32_t company = g_addrs->companies + (uint32_t)(int16_t)RD16(g_addrs->player) * g_addrs->company_size;
    return M[g_addrs->colours + (uint32_t)(M[company + COMPANY_COLOUR] & 7u)];
}

/* the menus in true colour: what the game draws in the player's company colour (its logo on the world map and the
 * team screens, its countries, the logos of Configure Company: the palette entry of the game's colour nearest the
 * one chosen) is in the colour chosen.  Only where that entry holds that colour: the videos and other pictures
 * have their own colours there */
static void menu_true_colour(const uint8_t *index, const uint32_t *pal, uint32_t *rgb, int w, int h)
{
    int i, game, idx;
    uint32_t c, company;
    if (g_player_pick < NB_GAME_COLOURS) return;
    company = g_addrs->companies + (uint32_t)(int16_t)RD16(g_addrs->player) * g_addrs->company_size;
    game = config_shown() && g_config_colour >= 0 ? g_config_colour : (int)(M[company + COMPANY_COLOUR] & 7u);
    idx = M[g_addrs->colours + (uint32_t)game];
    if ((pal[idx] & 0xFFFFFFu) != k_pick_colours[game]) return;
    c = k_pick_colours[g_player_pick];
    for (i = 0; i < w * h; i++)
        if (index[i] == idx) rgb[i] = c;
}

/* the pointer over the grids: the game draws it into its picture, under them; the picture as it is without the
 * pointer is kept (away from it), so what differs near it is the pointer, drawn again on top */
static void config_pointer(uint32_t *rgb, int w, int h, const uint8_t *index, const uint32_t *pal)
{
    static uint8_t ref[320 * 200];
    static uint32_t ref_us;
    int mx, my, x, y;
    uint32_t now = (uint32_t)(host_time_us() / 1000u);
    menu_mouse(&mx, &my);
    if (now - ref_us > 500u) memcpy(ref, index, sizeof ref); /* the screen came again */
    ref_us = now;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            int near = x >= mx - 24 && x < mx + 24 && y >= my - 24 && y < my + 28;
            if (!near)
                ref[y * w + x] = index[y * w + x];
            else if (index[y * w + x] != ref[y * w + x])
                rgb[y * w + x] = pal[index[y * w + x]];
        }
}

/* the grids: the colours, then the logos in the colour chosen (each half size), the choices outlined */
static void config_grids(uint32_t *rgb, int w, int h, const uint8_t *index, const uint32_t *pal)
{
    int k, x, y, colour = g_player_pick >= NB_GAME_COLOURS ? g_player_pick : g_config_colour;
    uint32_t c;
    if (colour < 0 || colour >= NB_PICK_COLOURS) colour = 0;
    c = k_pick_colours[colour];
    config_panel(rgb, w, h);
    for (k = 0; k < NB_PICK_COLOURS; k++) {
        int x0 = PICK_X + (k % PICK_ROW) * (SWATCH + 1), y0 = PICK_Y + (k / PICK_ROW) * (SWATCH + 1);
        for (y = y0; y < y0 + SWATCH; y++)
            for (x = x0; x < x0 + SWATCH; x++) rgb[y * w + x] = k_pick_colours[k];
        frame_box(rgb, w, h, x0, y0, x0 + SWATCH, y0 + SWATCH, k == colour ? PICK_BRIGHT : 0x082800u);
    }
    for (k = 0; k < NB_LOGOS; k++) {
        int x0 = LOGOS_X + (k % 10) * LOGO_CELL, y0 = LOGOS_Y + (k / 10) * LOGO_CELL;
        const uint8_t *l = M + g_config_logos + (uint32_t)k * 1024u;
        for (y = 0; y < LOGO_SIZE; y++)
            for (x = 0; x < LOGO_SIZE; x++) {
                uint8_t v = l[((y * 32 + 16) / LOGO_SIZE) * 32 + (x * 32 + 16) / LOGO_SIZE];
                rgb[(y0 + y) * w + x0 + x] = v == 254 ? c : 0;
            }
        if (k == g_config_logo) frame_box(rgb, w, h, x0 - 1, y0 - 1, x0 + LOGO_SIZE + 1, y0 + LOGO_SIZE + 1, PICK_BRIGHT);
    }
    config_coats(rgb, w, h, c);
    config_pointer(rgb, w, h, index, pal);
}

/* the company an agent of the mission belongs to: the one whose agents (from the first, COMPANY_SQUAD) it is among */
static int agent_company(int ped)
{
    int c;
    for (c = 0; c < 8; c++) {
        int first = M[g_addrs->companies + (uint32_t)c * g_addrs->company_size + COMPANY_SQUAD];
        if (ped >= first && ped < first + AGENTS_A_COMPANY) return c;
    }
    return ped / AGENTS_A_COMPANY < 8 ? ped / AGENTS_A_COMPANY : -1;
}

static uint32_t hat_colour(int ped)
{
    uint32_t company, c;
    int owner;
    if (ped < 0 || ped >= NB_PEDS || PED_KIND(g_addrs->peds + (uint32_t)ped * PED_SIZE) != 2) return 0;
    owner = agent_company(ped);
    if (owner < 0) return 0;
    if (g_player_colour != 0 && owner == (int16_t)RD16(g_addrs->player)) return g_player_colour & 0xFFFFFFu;
    company = g_addrs->companies + (uint32_t)owner * g_addrs->company_size;
    /* the company's colour as the panel shows it (the same palette entry) */
    c = company_rgb(company, g_overlay_pal);
    return c;
}

/* the coat of an agent of the mission: the player's agents' the coat chosen (0: as drawn) */
static uint32_t agent_coat(int ped)
{
    if (g_coat_pick == 0 || ped < 0 || ped >= NB_PEDS || PED_KIND(g_addrs->peds + (uint32_t)ped * PED_SIZE) != 2) return 0;
    return agent_company(ped) == (int16_t)RD16(g_addrs->player) ? coat_rgb(g_coat_pick) : 0;
}

/* a colour from hue (0-359), saturation and value (0-1) */
static uint32_t hsv(float h, float sat, float v)
{
    float c = v * sat, x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f)), m = v - c, r, g, b;
    int k = (int)(h / 60.0f) % 6;
    r = k == 0 || k == 5 ? c : k == 1 || k == 4 ? x : 0;
    g = k == 1 || k == 2 ? c : k == 0 || k == 3 ? x : 0;
    b = k == 3 || k == 4 ? c : k == 2 || k == 5 ? x : 0;
    return (uint32_t)((r + m) * 255.0f) << 16 | (uint32_t)((g + m) * 255.0f) << 8 | (uint32_t)((b + m) * 255.0f);
}

/* a hue for the city's clothes (k 0-999): no pinks, magentas or purples (hues 270-345 skipped) */
static float dystopian(uint32_t k)
{
    float h = (float)k * 285.0f / 1000.0f;            /* 0 .. 285 */
    return h < 270.0f ? h : h + 75.0f;                  /* 270 .. 285 -> 345 .. 360 (reds) */
}

/* a pedestrian's own colours, the same each time for the same person (from its number): hair black, browns, auburn,
 * blonde or grey (now and then dyed, muted), skin anywhere from deep brown to fair, clothes in muted, dark city colours
 * (a dystopia: no pinks) */
static int ped_look(int ped, uint32_t look[3])
{
    static const uint32_t hair[] = {0x141010, 0x1E1612, 0x2C1E16, 0x3E2A1C, 0x553A26, 0x6E4A2C, 0x8A3C1C, 0xA8551E,
                                    0xB08A50, 0xD2B477, 0xE4CF9A, 0x9A9690, 0xC8C6C0, 0x2A221E};
    uint32_t h = (uint32_t)ped * 2654435761u;
    float t, u;
    if (ped < 0 || ped >= NB_PEDS || PED_KIND(g_addrs->peds + (uint32_t)ped * PED_SIZE) != 1) return 0;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    look[0] = (h & 31) == 0 ? hsv(dystopian((h >> 4) % 1000), 0.45f, 0.5f) : hair[(h >> 4) % (sizeof hair / sizeof hair[0])];
    t = (float)((h >> 9) & 255) / 255.0f;                /* deep brown .. fair */
    u = (float)((h >> 17) & 7) / 7.0f - 0.5f;            /* a little warmer or cooler */
    look[1] = hsv(18.0f + 10.0f * u + 8.0f * t, 0.62f - 0.32f * t, 0.32f + 0.62f * t);
    look[2] = hsv(dystopian((h * 2246822519u >> 8) % 1000), 0.12f + 0.38f * (float)((h >> 20) & 15) / 15.0f,
                  0.24f + 0.36f * (float)((h >> 24) & 15) / 15.0f);
    return 1;
}

/* the pointer table's current entry (HPOINTER: 6 bytes, pointer to the pixels, width, height): from the pointer
 * to HSPR's table, +0x10 in Syndicate (0x445324), +0x14 in American Revolt */
#define POINTER_CURRENT(ar) ((ar) ? 0x14u : 0x10u)
/* the numbers over the squad's agents: the game's own routine (0x40dcb0 in Syndicate) draws, for each agent of the
 * squad shown (+0x1d bit 2 set, +0xb bit 0 clear), the frame it keeps for it in label_frames (the selected agent's
 * goes on to the next frame now and then: its number blinks), 16 pixels above where the agent stands; the frame
 * of an object is drawn render_obj_dy (56) below that point */
#define PED_SHOWN 0x1du
#define PED_SHOWN_BIT 4u
#define PED_GONE 0xbu
#define LABEL_DY (-16 + GAME_TOP - 56)
#define CAR_LABEL_DY (-10 + GAME_TOP - 56) /* over a car (its middle, where the city has it) */
#define CAR_LABEL_GAP 11                   /* side by side */
static int car_label(uint32_t ped, int slot, int *id, int *dx);
static int squad_z(uint32_t ped);

static int g_cut_level = -1;
#define FLOOR_OUTLINE 0x5AFF5Au

/* B held (as FreeSynd's): the tiles of the level the highest agent of the squad is in (z / 128) and above are drawn
 * almost see-through, and where one can walk at that level is outlined in green */
#define SEE_INSIDE_LEVELS 0

static void draw_pointer(uint32_t *rgb, const uint32_t *pal)
{
    int mx, my;
    uint32_t entry = RD32(g_addrs->data + POINTER_CURRENT(g_addrs->ar));
    canvas_mouse(&mx, &my);
    if (entry != 0)
        render_image(rgb, g_cw, 480, pal, RD32(entry), M[entry + 4u], M[entry + 5u], mx - 16, my - 16, VIEW_LEFT, VIEW_TOP,
                     g_cw, VIEW_BOTTOM);
}

/* the city on the playback clock (render.c), with the pointer and the squad's numbers over it */
static void smooth_city(const uint8_t *index, const uint32_t *pal, uint32_t *rgb)
{
    uint32_t company;
    int x, y, slot, gpu;
    g_overlay_pal = pal;
    render_hat_colour = hat_colour;
    render_ped_look = ped_look;
    render_agent_coat = agent_coat;
    move_view();
    /* B held: the buildings from the squad's level up see-through */
    {
        int level = -1;
        if (g_see_inside) {
            uint32_t co = g_addrs->companies + (uint32_t)(int16_t)RD16(g_addrs->player) * g_addrs->company_size;
            for (slot = 0; slot < 4; slot++) {
                uint32_t ped = g_addrs->peds + (M[co + COMPANY_SQUAD] + (uint32_t)slot) * PED_SIZE;
                int z = squad_z(ped), l = z / 128 + SEE_INSIDE_LEVELS;
                /* not a dead agent's body (the game keeps it on the map, its health below 1) */
                if (z >= 0 && (int16_t)RD16(ped + PED_HEALTH) > 0 && l > level) level = l;
            }
            if (level < 0) level = 0;
        }
        render_set_cut(level);
        g_cut_level = level;
    }
    /* on the GPU the map's part of the frame is see-through, the city drawn under it at the display's resolution */
    gpu = host_city_gpu();
    for (y = VIEW_TOP; y < VIEW_BOTTOM; y++)
        for (x = VIEW_LEFT; x < g_cw; x++) rgb[y * g_cw + x] = gpu ? 0xFF000000u : 0;
    render_city(gpu ? NULL : rgb, g_cw, 480, pal, VIEW_LEFT, VIEW_TOP, g_cw, VIEW_BOTTOM, rt_display_us);
    /* B held: where the floor the squad walks on ends */
    if (g_cut_level >= 0)
        render_floor_outline(rgb, g_cw, 480, g_cut_level, FLOOR_OUTLINE, VIEW_LEFT, VIEW_TOP, g_cw, VIEW_BOTTOM, path_walkable);
    /* the pointer: the game's (the entry of its pointer table it uses), drawn where the mouse is now, as the game
     * draws it (its top left corner 16 pixels up and left of the mouse; the game's mouse runs over its 400 lines
     * from line 40 of the frame); over the side panel and the bars the game's own picture shows it */
    draw_pointer(rgb, pal);
    /* the numbers over the agents of the squad: the frames the game shows, over each agent where the smooth city
     * has it; over the car of those in one (the game shows none), side by side */
    company = g_addrs->companies + (uint32_t)(int16_t)RD16(g_addrs->player) * g_addrs->company_size;
    for (slot = 0; slot < 4; slot++) {
        static int last_frame[4];
        uint32_t ped = g_addrs->peds + (M[company + COMPANY_SQUAD] + (uint32_t)slot) * PED_SIZE;
        int frame = RD16(g_addrs->label_frames + 2u * (uint32_t)slot), id, dx;
        if (frame != 0) last_frame[slot] = frame;
        if (car_label(ped, slot, &id, &dx)) {
            if (last_frame[slot] != 0)
                render_ped_frame(rgb, g_cw, 480, pal, last_frame[slot], id, dx, CAR_LABEL_DY, VIEW_LEFT, VIEW_TOP, g_cw,
                                 VIEW_BOTTOM);
            continue;
        }
        if (!(M[ped + PED_SHOWN] & PED_SHOWN_BIT) || (M[ped + PED_GONE] & 1u) || frame == 0) continue;
        render_ped_frame(rgb, g_cw, 480, pal, frame, (int)M[company + COMPANY_SQUAD] + slot, 0, LABEL_DY, VIEW_LEFT,
                         VIEW_TOP, g_cw, VIEW_BOTTOM);
    }
}

/* ---- the light editor's panel: a small font of its own (3 x 5 pixels, drawn twice the size) ---- */
static const char *const k_font_chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:-+[]./,_()";
static const uint16_t k_font[] = {
    /* A-Z: 15 bits, 5 rows of 3 from the top, bit 0 the top left */
    0x5BEA, 0x7AEB, 0x624E, 0x3B6B, 0x73CF, 0x13CF, 0x6B4E, 0x5BED, 0x7497, 0x2B24, 0x5AED, 0x7249, 0x5B7D, 0x5B6B,
    0x2B6A, 0x13EB, 0x4F6A, 0x5AEB, 0x388E, 0x2497, 0x7B6D, 0x2B6D, 0x5F6D, 0x5AAD, 0x24AD, 0x72A7,
    /* 0-9 */
    0x7B6F, 0x749A, 0x73E7, 0x79E7, 0x49ED, 0x79CF, 0x7BCF, 0x4927, 0x7BEF, 0x79EF,
    /* : - + [ ] . / , _ ( ) */
    0x0410, 0x01C0, 0x05D0, 0x6496, 0x3493, 0x2000, 0x12A4, 0x1400, 0x7000, 0x4494, 0x1491,
};

static void draw_text(uint32_t *rgb, int w, int x, int y, const char *t, uint32_t c)
{
    for (; *t; t++, x += 8) {
        const char *k = strchr(k_font_chars, *t >= 'a' && *t <= 'z' ? *t - 32 : *t);
        int gx, gy, bits;
        if (*t == ' ' || k == NULL) continue;
        bits = k_font[k - k_font_chars];
        for (gy = 0; gy < 5; gy++)
            for (gx = 0; gx < 3; gx++)
                if (bits & (1 << (gy * 3 + gx))) {
                    int px = x + gx * 2, py = y + gy * 2, a, b;
                    for (b = 0; b < 2; b++)
                        for (a = 0; a < 2; a++)
                            if (px + a >= 0 && px + a < w && py + b >= 0 && py + b < 480) rgb[(py + b) * w + px + a] = c;
                }
    }
}

static void fill_box(uint32_t *rgb, int w, int x0, int y0, int x1, int y1, uint32_t c, int alpha)
{
    int x, y;
    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++) plot(rgb, w, x, y, c, alpha);
}

static void outline_box(uint32_t *rgb, int w, int x0, int y0, int x1, int y1, uint32_t c)
{
    int x, y;
    for (x = x0; x < x1; x++) {
        plot(rgb, w, x, y0, c, 255);
        plot(rgb, w, x, y1 - 1, c, 255);
    }
    for (y = y0; y < y1; y++) {
        plot(rgb, w, x0, y, c, 255);
        plot(rgb, w, x1 - 1, y, c, 255);
    }
}

#define EDITOR_TEXT 0xFFE070u
static const uint32_t k_edit_colours[] = {0, 0xFFFFE6B4u, 0xFFFFFFFFu, 0xFFFF4030u, 0xFFFFA030u, 0xFF50FF60u, 0xFF50E0FFu,
                                          0xFF6080FFu};
static const char *const k_edit_colour_names[] = {"AUTO", "WARM", "WHITE", "RED", "AMBER", "GREEN", "CYAN", "BLUE"};

/* the tile under the pointer: outlined, its settings shown, the keys pressed applied to it */
static void light_editor(uint32_t *rgb, int w)
{
    static const char *const glow[3] = {"NONE", "BRIGHT", "FULL"}, *const light[3] = {"AUTO", "NONE", "ON"};
    int mx, my, id = -1, rx = 0, ry = 0, rw = 0, rh = 0, key = g_edit_key, k, c = 0;
    char line[96];
    RenderTileSetting set;
    g_edit_key = 0;
    canvas_mouse(&mx, &my);
    if (mx >= VIEW_LEFT && my >= VIEW_TOP && my < VIEW_BOTTOM) render_tile_at(mx, my, &id, &rx, &ry, &rw, &rh);
    fill_box(rgb, w, VIEW_LEFT + 4, VIEW_TOP + 4, VIEW_LEFT + 4 + 8 * 62, VIEW_TOP + 4 + 62, 0, 190);
    draw_text(rgb, w, VIEW_LEFT + 10, VIEW_TOP + 10, "LIGHT EDITOR (CTRL+L CLOSES). DUSK OR NIGHT SHOWS IT.", EDITOR_TEXT);
    if (id < 0) {
        draw_text(rgb, w, VIEW_LEFT + 10, VIEW_TOP + 26, "POINT AT A TILE OF THE CITY.", 0xFFFFFF);
        return;
    }
    render_tile_setting(id, &set);
    if (key != 0) {
        if (key == SC_G) set.glow = (set.glow + 1) % 3;
        if (key == SC_L) set.light = (set.light + 1) % 3;
        if (key == SC_LBRACKET) set.radius = set.radius >= 10 ? set.radius - 10 : 0;
        if (key == SC_RBRACKET) set.radius = set.radius + 10 > 250 ? 250 : set.radius + 10;
        if (key == SC_C) {
            for (k = 0; k < (int)(sizeof k_edit_colours / sizeof k_edit_colours[0]); k++)
                if (k_edit_colours[k] == set.colour) c = k;
            set.colour = k_edit_colours[(c + 1) % (sizeof k_edit_colours / sizeof k_edit_colours[0])];
        }
        set.set = 1;
        render_set_tile_setting(id, &set);
    }
    for (k = 0, c = -1; k < (int)(sizeof k_edit_colours / sizeof k_edit_colours[0]); k++)
        if (k_edit_colours[k] == set.colour) c = k;
    outline_box(rgb, w, rx, ry, rx + rw, ry + rh, EDITOR_TEXT);
    snprintf(line, sizeof line, "TILE %d.  G GLOW: %s.  L LIGHT: %s.", id, glow[set.glow % 3], light[set.light % 3]);
    draw_text(rgb, w, VIEW_LEFT + 10, VIEW_TOP + 26, line, 0xFFFFFF);
    if (set.radius)
        snprintf(line, sizeof line, "[ ] RADIUS: %d.  C COLOUR: %s.", set.radius, c >= 0 ? k_edit_colour_names[c] : "SET");
    else
        snprintf(line, sizeof line, "[ ] RADIUS: AUTO.  C COLOUR: %s.", c >= 0 ? k_edit_colour_names[c] : "SET");
    draw_text(rgb, w, VIEW_LEFT + 10, VIEW_TOP + 42, line, 0xFFFFFF);
}

/* Ctrl+D: the game and mission, the view's place and the tile under the pointer (its id, its place in the map:
 * x, y across, z up), at the top right: a screenshot tells where it was taken */
/* Ctrl+N: the top of each tile one can stand on (nothing on it but stairs or a handrail) labelled x,y,height (its
 * cell in the map; the height's colour: 0 white, 1 green, 2 yellow, 3 orange, 4+ red) */
static void draw_text_small(uint32_t *rgb, int w, int x, int y, const char *t, uint32_t c)
{
    for (; *t; t++, x += 4) {
        const char *k = strchr(k_font_chars, *t >= 'a' && *t <= 'z' ? *t - 32 : *t);
        int gx, gy, bits;
        if (*t == ' ' || k == NULL) continue;
        bits = k_font[k - k_font_chars];
        for (gy = 0; gy < 5; gy++)
            for (gx = 0; gx < 3; gx++)
                if (bits & (1 << (gy * 3 + gx))) plot(rgb, w, x + gx, y + gy, c, 255);
    }
}

static void cell_labels(uint32_t *rgb, int w)
{
    static const uint32_t colours[5] = {0xFFFFFFu, 0x8CFF8Cu, 0xFFFF60u, 0xFFA040u, 0xFF6060u};
    static int16_t box[4096][4];
    int i, n = render_drawn_count(), nb = 0;
    for (i = n - 1; i >= 0; i--) { /* front first: a label behind one already drawn is left out */
        int id, tx, ty, tz, sx, sy, t, above, len, k, x0, x1, y0, y1;
        char s[24];
        render_drawn_tile(i, &id, &tx, &ty, &tz, &sx, &sy);
        t = path_tile_type(tx, ty, tz);
        above = path_tile_type(tx, ty, tz + 1);
        if (t == 0 || t == 0x0A || (above != 0 && (above < 1 || above > 4) && above != 0x0C)) continue;
        snprintf(s, sizeof s, "%d,%d,%d", tx, ty, tz);
        len = (int)strlen(s) * 4;
        x0 = sx - len / 2 - 1, x1 = sx + len / 2 + 1, y0 = sy - 4, y1 = sy + 4;
        if (x0 < VIEW_LEFT || x1 >= w - 2 || y0 < 2 || y1 > 478) continue;
        for (k = 0; k < nb; k++)
            if (x0 < box[k][2] && x1 > box[k][0] && y0 < box[k][3] && y1 > box[k][1]) break;
        if (k < nb) continue;
        if (nb < 4096) box[nb][0] = (int16_t)x0, box[nb][1] = (int16_t)y0, box[nb][2] = (int16_t)x1, box[nb][3] = (int16_t)y1, nb++;
        fill_box(rgb, w, x0, y0, x1, y1, 0, 160);
        draw_text_small(rgb, w, x0 + 1, y0 + 2, s, colours[tz < 4 ? tz : 4]);
    }
}

static void debug_info(uint32_t *rgb, int w)
{
    static const char *const names[] = {"SYNDICATE", "SYNDICATE S", "SYNDICATE G", "AMERICAN REVOLT", "AMERICAN REVOLT S",
                                        "AMERICAN REVOLT G"};
    static const char *const times[] = {"MISSION", "DAY", "DUSK", "NIGHT", "DAWN"};
    char line[4][80], logs[3][96], part[40];
    int mx, my, id, tx, ty, tz, n = 0, nl, k, width = 0, x0, y, fps, slow, worst, even, late, lit, time, sun, atlas;
    int32_t vx, vy;
    int g = g_addrs->game, info = rt_render_info(&lit, &time, &sun, &atlas);
    snprintf(line[n++], sizeof line[0], "%s  MISSION %d  %s", g >= GAME_SYN && g <= GAME_AR_G ? names[g - GAME_SYN] : "?",
             (int)RD16(g_addrs->mission), info && time >= 0 && time < 5 ? times[time] : "NO TIME");
    rt_debug_stats(&fps, &slow, &worst, &even, &late); /* slow, even, late: in the last 5 s */
    if (even >= 0)
        snprintf(line[n++], sizeof line[0], "FPS %d  SLOW %d/%d MS  EVEN %d LATE %d", fps, slow, worst, even, late);
    else
        snprintf(line[n++], sizeof line[0], "FPS %d  SLOW %d/%d MS", fps, slow, worst);
    game_camera(&vx, &vy);
    canvas_mouse(&mx, &my);
    snprintf(line[n], sizeof line[0], "VIEW %d,%d", (int)vx / 2, (int)vy / 2); /* in tiles (world / 256) */
    if (mx >= VIEW_LEFT && my >= VIEW_TOP && my < VIEW_BOTTOM && render_tile_place(mx, my, &id, &tx, &ty, &tz)) {
        snprintf(part, sizeof part, "  TILE %d T%X AT %d,%d,%d", id, path_tile_type(tx, ty, tz), tx, ty, tz); /* T: its type */
        strncat(line[n], part, sizeof line[0] - strlen(line[n]) - 1);
    }
    if (mx >= VIEW_LEFT && my >= VIEW_TOP && my < VIEW_BOTTOM && render_sprite_at(mx, my, &id)) {
        snprintf(part, sizeof part, "  SPRITE %d", id);
        strncat(line[n], part, sizeof line[0] - strlen(line[n]) - 1);
    }
    n++;
    if (info)
        snprintf(line[n++], sizeof line[0], "LIT %s  SHADOWS %s  ATLAS %d", lit ? "ON" : "OFF", sun ? "ON" : "OFF", atlas);
    nl = rt_log_lines(logs, 3);
    for (k = 0; k < nl; k++) logs[k][44] = 0; /* the log's last lines, as much of them as fits */
    for (k = 0; k < n; k++)
        if ((int)strlen(line[k]) * 8 > width) width = (int)strlen(line[k]) * 8;
    for (k = 0; k < nl; k++)
        if ((int)strlen(logs[k]) * 8 > width) width = (int)strlen(logs[k]) * 8;
    x0 = w - width - 10;
    if (x0 < VIEW_LEFT + 4) x0 = VIEW_LEFT + 4;
    fill_box(rgb, w, x0 - 4, 58, w - 4, 58 + 4 + n * 13 + (nl ? 3 + nl * 12 : 0) + 2, 0, 170);
    for (k = 0, y = 61; k < n; k++, y += 13) draw_text(rgb, w, x0, y, line[k], 0x8CFF8Cu);
    for (k = 0, y += 3; k < nl; k++, y += 12) draw_text(rgb, w, x0, y, logs[k], 0x4CA84Cu);
}

/* ---- the mission's menu (Escape): the game's briefing look, its menu font (MFNT-0: each character a few rows
 * of runs: a count of pixels that follow, a negative one of see-through ones, 0 the end of a row), twice its size,
 * its greens ---- */
#define MENU_W 500
#define MENU_ROW 28
#define MENU_SCALE 2
#define MENU_BAR 0x144904u
#define MENU_BAR_SEL 0x1E6A0Au
#define MENU_FRAME 0x1C9200u
#define MENU_TEXT 0x1C9200u
#define MENU_BRIGHT 0x61FF24u
#define MENU_SEL_TEXT 0xC8FFB4u
#define MENU_SHADE 0x041800u
#define NB_GLYPHS 205
#define MAX_OPTIONS 16

typedef struct Glyph {
    uint8_t w, h;
    uint8_t px[16][16]; /* 0 see-through, 1 the edge, 2 the letter */
} Glyph;
static Glyph g_font[NB_GLYPHS];
static int g_font_loaded;

static void load_menu_font(void)
{
    char path[1200];
    static uint8_t dat[16384], tab[2048];
    size_t nd, nt;
    VFile *f;
    int i;
    g_font_loaded = 1;
    snprintf(path, sizeof path, "%s/%s/DATA/MFNT-0.DAT", rt_game_dir, g_addrs && g_addrs->ar ? "DATADISK" : "SYNDICAT");
    f = vfs_open(path, "rb");
    if (f == NULL) return;
    nd = vfs_read(f, dat, sizeof dat);
    vfs_close(f);
    snprintf(path, sizeof path, "%s/%s/DATA/MFNT-0.TAB", rt_game_dir, g_addrs && g_addrs->ar ? "DATADISK" : "SYNDICAT");
    f = vfs_open(path, "rb");
    if (f == NULL) return;
    nt = vfs_read(f, tab, sizeof tab);
    vfs_close(f);
    for (i = 0; i < NB_GLYPHS && (size_t)(i * 6 + 6) <= nt; i++) {
        uint32_t at = (uint32_t)tab[i * 6] | (uint32_t)tab[i * 6 + 1] << 8 | (uint32_t)tab[i * 6 + 2] << 16 |
                      (uint32_t)tab[i * 6 + 3] << 24;
        Glyph *g = &g_font[i];
        int y;
        g->w = tab[i * 6 + 4] > 16 ? 16 : tab[i * 6 + 4];
        g->h = tab[i * 6 + 5] > 16 ? 16 : tab[i * 6 + 5];
        for (y = 0; y < g->h; y++) {
            int x = 0;
            for (;;) {
                int n;
                if (at >= nd) return;
                n = (int8_t)dat[at++];
                if (n == 0) break;
                if (n < 0) {
                    x -= n;
                    continue;
                }
                while (n-- > 0 && at < nd) {
                    uint8_t c = dat[at++];
                    if (x < 16) g->px[y][x] = (uint8_t)(c >= 0xFD ? 2 : c != 0 ? 1 : 0);
                    x++;
                }
            }
        }
    }
}

static int menu_text_width(const char *t)
{
    int w = 0;
    for (; *t; t++) {
        int i = (uint8_t)*t - 32;
        w += (i > 0 && i < NB_GLYPHS && g_font[i].w > 0 ? g_font[i].w : 4) * MENU_SCALE;
    }
    return w;
}

static void menu_text_scaled(uint32_t *rgb, int w, int x, int y, const char *t, uint32_t body, int scale);

static void menu_text(uint32_t *rgb, int w, int x, int y, const char *t, uint32_t body)
{
    menu_text_scaled(rgb, w, x, y, t, body, MENU_SCALE);
}

static int text_width_scaled(const char *t, int scale)
{
    return menu_text_width(t) / MENU_SCALE * scale;
}

static void menu_text_scaled(uint32_t *rgb, int w, int x, int y, const char *t, uint32_t body, int scale)
{
    for (; *t; t++) {
        int i = (uint8_t)(*t >= 'a' && *t <= 'z' ? *t - 32 : *t) - 32, gx, gy, a, b;
        const Glyph *g;
        if (i <= 0 || i >= NB_GLYPHS || g_font[i].w == 0) {
            x += 4 * scale;
            continue;
        }
        g = &g_font[i];
        for (gy = 0; gy < g->h; gy++)
            for (gx = 0; gx < g->w; gx++) {
                uint8_t v = g->px[gy][gx];
                if (v == 0) continue;
                for (b = 0; b < scale; b++)
                    for (a = 0; a < scale; a++)
                        plot_any(rgb, w, x + gx * scale + a, y + gy * scale + b, v == 2 ? body : MENU_SHADE);
            }
        x += g->w * scale;
    }
}

static int g_menu_sel;
static int g_menu_mx, g_menu_my; /* where the pointer was: it chooses an item when it moves */
static volatile int g_menu_click, g_menu_buttons, g_menu_hold;
static int g_abort;

static int reload_clicked(void);
static int record_clicked(void);

int game_mouse_buttons(int buttons)
{
    int pressed = (buttons & 1) && !(g_menu_buttons & 1);
    g_menu_buttons = buttons;
    if (pressed && g_addrs != NULL && g_view_on) canvas_mouse(&g_click_sx, &g_click_sy);
    if (pressed && g_addrs != NULL && !g_menu && in_mission()) {
        /* a double click on the city: the selected agents' speed drug to the top */
        static uint64_t last_us;
        static int last_x, last_y;
        uint64_t now = host_time_us();
        int x, y;
        canvas_mouse(&x, &y);
        if (x >= MAP_LEFT && last_us != 0 && now - last_us < DOUBLE_CLICK_US && abs(x - last_x) < 8 &&
            abs(y - last_y) < 8) {
            g_boost = 1;
            last_us = 0;
        } else {
            last_us = x >= MAP_LEFT ? now : 0;
            last_x = x;
            last_y = y;
        }
    }
    if (pressed && g_addrs != NULL && config_shown() && config_click()) {
        g_menu_hold = 1; /* the click is not the game's */
        return 1;
    }
    if (pressed && g_addrs != NULL && (reload_clicked() || record_clicked())) {
        g_menu_hold = 1; /* the click is not the game's */
        return 1;
    }
    if (g_pick_active) {
        if (pressed) g_pick_click = 1;
        return 1;
    }
    if (g_menu) {
        if (pressed) g_menu_click = 1;
        return 1;
    }
    if (g_menu_hold) {
        if (buttons == 0) g_menu_hold = 0;
        return 1;
    }
    return 0;
}

static void menu_close(void)
{
    g_binding = 0;
    g_keys_page = 0;
    g_menu = 0;
    g_menu_hold = g_menu_buttons != 0; /* the click that closed it is not the game's */
}

/* ---- Syndicate or American Revolt, chosen before the main menu (game.c): the CD launcher's two box covers
 * (SELECT.DAT of the CD's DATA folder: 320 x 200, its palette after it, 0..63) on the green menu ---- */
#define COVER_W 65
#define COVER_H 90
#define COVER_Y 63          /* in SELECT.DAT, at x 86 and 160 */
#define PICK_COVER_Y 46     /* on the screen, either side of its middle */
#define PICK_COVER_GAP 30
static uint32_t g_covers[2][COVER_H][COVER_W];
static int g_covers_loaded, g_pick_sel = -1, g_pick_mx = -1, g_pick_my = -1;

static void load_covers(void)
{
    static const int k_x[2] = {86, 160};
    static uint8_t d[64768];
    char path[1200];
    VFile *f;
    int k, x, y;
    g_covers_loaded = 1;
    snprintf(path, sizeof path, "%s/DATA/SELECT.DAT", rt_game_dir);
    f = vfs_open(path, "rb");
    if (f == NULL) return;
    if (vfs_read(f, d, sizeof d) == sizeof d)
        for (k = 0; k < 2; k++)
            for (y = 0; y < COVER_H; y++)
                for (x = 0; x < COVER_W; x++) {
                    const uint8_t *c = d + 64000 + 3 * d[(COVER_Y + y) * 320 + k_x[k] + x];
                    g_covers[k][y][x] = (uint32_t)(c[0] << 2 | c[0] >> 4) << 16 |
                                        (uint32_t)(c[1] << 2 | c[1] >> 4) << 8 | (uint32_t)(c[2] << 2 | c[2] >> 4);
                }
    vfs_close(f);
}

static int cover_x(int k)
{
    return 160 - COVER_W - PICK_COVER_GAP / 2 + k * (COVER_W + PICK_COVER_GAP);
}

/* the choice, drawn as a 320 x 200 picture, its keys and clicks acted on: the game chosen (1 American Revolt, 0
 * Syndicate), -1 while none is */
static int game_pick(uint32_t *pic)
{
    static const char *const names[2] = {"SYNDICATE", "AMERICAN REVOLT"};
    int k, x, y, mx, my, act = 0;
    uint32_t key = g_pick_key;
    g_pick_key = 0;
    if (!g_covers_loaded) load_covers();
    if (!g_font_loaded) load_menu_font();
    if ((key & 0xFFu) == 0x4B || (key & 0xFFu) == 0x4D) g_pick_sel = !g_pick_sel;
    if ((key & 0xFFu) == 0x1C) act = 1;
    menu_mouse(&mx, &my);
    for (k = 0; k < 2; k++) {
        int over = mx >= cover_x(k) && mx < cover_x(k) + COVER_W && my >= PICK_COVER_Y && my < PICK_COVER_Y + COVER_H;
        if (over && (mx != g_pick_mx || my != g_pick_my)) g_pick_sel = k;
        if (over && g_pick_click) g_pick_sel = k, act = 1;
    }
    g_pick_mx = mx;
    g_pick_my = my;
    g_pick_click = 0;
    if (act) {
        g_pick_active = 0;
        g_menu_hold = g_menu_buttons != 0; /* the click is not the game's */
        return g_pick_sel;
    }
    /* over all of the game's picture (no game's menu yet), in the menus' frame */
    for (y = 0; y < 200; y++)
        for (x = 0; x < 320; x++) {
            int edge = (x >= 2 && x <= 317 && (y == 1 || y == 3 || y == 196 || y == 198)) ||
                       (y >= 1 && y <= 198 && (x == 2 || x == 4 || x == 315 || x == 317));
            int line = (x >= 3 && x <= 316 && (y == 2 || y == 197)) || (y >= 2 && y <= 197 && (x == 3 || x == 316));
            pic[y * 320 + x] = line ? MENU_BRIGHT : edge ? MENU_BAR : MENU_BG;
        }
    menu_text_scaled(pic, 320, 160 - text_width_scaled("SELECT GAME", 2) / 2, 14, "SELECT GAME", MENU_BRIGHT, 2);
    for (k = 0; k < 2; k++) {
        int x0 = cover_x(k), i;
        for (y = 0; y < COVER_H; y++)
            for (x = 0; x < COVER_W; x++) pic[(PICK_COVER_Y + y) * 320 + x0 + x] = g_covers[k][y][x];
        for (i = 1; i <= 2; i++)
            frame_box(pic, 320, 200, x0 - i, PICK_COVER_Y - i, x0 + COVER_W + i, PICK_COVER_Y + COVER_H + i,
                      k == g_pick_sel ? PICK_BRIGHT : MENU_FRAME);
        menu_text_scaled(pic, 320, x0 + COVER_W / 2 - text_width_scaled(names[k], 1) / 2, PICK_COVER_Y + COVER_H + 8,
                         names[k], k == g_pick_sel ? MENU_BRIGHT : MENU_TEXT, 1);
    }
    menu_text_scaled(pic, 320, 160 - text_width_scaled("CLICK ONE OR PRESS ENTER", 1) / 2, 176,
                     "CLICK ONE OR PRESS ENTER", MENU_TEXT, 1);
    /* a pointer of its own (the game's is under it) */
    {
        static const char *const arrow[11] = {"X", "XX", "X#X", "X##X", "X###X", "X####X", "X#####X", "X##XXXX",
                                              "X#X", "XX", "X"};
        for (y = 0; y < 11; y++)
            for (x = 0; arrow[y][x]; x++) {
                int px = mx + x, py = my + y;
                if (px >= 0 && px < 320 && py >= 0 && py < 200) pic[py * 320 + px] = arrow[y][x] == '#' ? MENU_BRIGHT : 0;
            }
    }
    return -1;
}

int game_pick_first(int revolt)
{
    static uint32_t pic[320 * 200], rgb[HOST_CANVAS_MAX * 200];
    static uint8_t index[320 * 200];
    static uint32_t pal[256];
    int chosen = -1;
    g_pick_sel = revolt != 0;
    g_pick_active = 1;
    g_pick_key = 0;
    g_pick_click = 0;
    while (chosen < 0 && !host_should_quit()) {
        int w = host_menu_width();
        w = w < 320 ? 320 : w > 320 + 2 * MENU_SIDE_W ? 320 + 2 * MENU_SIDE_W : w;
        g_menu_w = w;
        g_menu_off = (w - 320) / 2;
        rt_mouse_window(g_menu_off * 65536 / w, (g_menu_off + 320) * 65536 / w);
        chosen = game_pick(pic);
        if (chosen >= 0) break;
        if (w == 320) {
            memcpy(rgb, pic, sizeof pic);
        } else {
            wide_menu(index, pal, pic, rgb, w);
        }
        host_present(rgb, w, 200);
        host_sleep_us(16000);
    }
    g_pick_active = 0;
    rt_mouse_window(0, 65536);
    return host_should_quit() ? -1 : chosen;
}

/* the mission being played: its region's name ("MISSION PAUSED" when it cannot be told) and "MISSION n PAUSED" */
#define REGION_SIZE 19u
#define REGION_NAME 0x12u
#define MENU_HEAD 84 /* the panel's top to its first item */
#define NB_REGIONS 50
static uint32_t text_at(uint32_t k);
static void mission_title(char *region, size_t rn, char *line, size_t ln)
{
    int mission = (int)RD16(g_addrs->mission), r = M[g_addrs->region], k = 0;
    snprintf(region, rn, "MISSION PAUSED");
    snprintf(line, ln, "MISSION %d PAUSED", mission);
    if (mission < 1 || mission > 99) {
        line[0] = '\0';
        return;
    }
    if (r < NB_REGIONS) {
        uint32_t t = text_at(M[g_addrs->regions + (uint32_t)r * REGION_SIZE + REGION_NAME]);
        for (k = 0; k + 1 < (int)rn && t != 0 && M[t + (uint32_t)k] != 0; k++) region[k] = (char)M[t + (uint32_t)k];
        if (k > 0) region[k] = '\0';
    }
}

/* ==== revolts ===============================================================================================
 * A country of the player's whose unrest is at its most (the game's own test: owner the player, unrest 0xff) is
 * lost: it goes back to the company that held it before (the map in that company's colour, no tax), and cannot be
 * reclaimed for REVOLT_WAIT_S seconds of real time; then it is won back by a mission.  The game would have the region's mission again; instead it is one of the game's levels
 * whose objective is to kill (or persuade) every enemy agent, chosen by how strong the player is: the share of the
 * countries held and of the research done.  The levels are ordered by their enemy agents (4 to 56); in the
 * mission the enemy agents' health is raised with the research too.  Winning calms the country as the game does. */
#define COUNTRY_UNREST 0u   /* (16 bits) 0xff: in revolt */
#define REGION_MISSION 0x11u
#define UNREST_REVOLT 0xFFu
#define UNREST_LOST 0xFEu /* a lost one's: still REBELLIOUS, but without the game's flashing in the player's colour */
#define NB_COUNTRIES 50
#define COUNTRY_SIZE 10u
#define COUNTRY_OWNER 2u        /* (8 bits) the company holding it */

static int player_index(void);
/* a byte of the country's record the game leaves alone (so it is in the saves): bits 0..2 the company that held it
 * before the player, bit 3 lost to a revolt */
#define COUNTRY_STATE 5u
#define STATE_REVOLT 8u
#define REVOLT_WAIT_S (2 * 24 * 3600)
/* when each country's wait is over, by the PC's clock (in the user's folder: it runs with the program closed) */
#define REVOLT_WAIT_FILE "revolt_wait.txt"
static long long g_wait_until[NB_COUNTRIES];
static int g_waits_loaded;

static void waits_file(int save)
{
    char path[1024];
    FILE *f;
    int r;
    snprintf(path, sizeof path, "%s/%s", rt_user_dir, REVOLT_WAIT_FILE);
    f = fopen(path, save ? "w" : "r");
    if (f == NULL) return;
    for (r = 0; r < NB_COUNTRIES; r++) {
        if (save) fprintf(f, "%lld\n", g_wait_until[r]);
        else if (fscanf(f, "%lld", &g_wait_until[r]) != 1) break;
    }
    fclose(f);
}

static void waits_load(void)
{
    if (!g_waits_loaded) waits_file(0);
    g_waits_loaded = 1;
}

static const uint8_t k_revolt_syn[] = {15, 18, 22, 48, 2, 9, 42, 28, 37};     /* 4 8 16 16 32 32 32 40 56 foes */
static const uint8_t k_revolt_ar[] = {15, 18, 22, 48, 2, 9, 28, 36, 37};      /* 4 8 16 16 32 32 40 56 56 */
static uint8_t g_region_mission[2][NB_REGIONS]; /* the game's own missions (0: not seen yet) */

static int in_revolt(int r)
{
    uint32_t c = g_addrs->countries + (uint32_t)r * COUNTRY_SIZE;
    return (M[c + COUNTRY_STATE] & STATE_REVOLT) != 0 && M[c + COUNTRY_OWNER] != player_index();
}

/* seconds before country `r`, lost to a revolt, may be reclaimed (0: it may, or it has not revolted) */
static int revolt_wait(int r)
{
    long long left;
    if (r >= NB_COUNTRIES || !in_revolt(r)) return 0;
    waits_load();
    left = g_wait_until[r] - (long long)time(NULL);
    if (left <= 0) return 0;
    return left > REVOLT_WAIT_S ? REVOLT_WAIT_S : (int)left;
}

/* every world map frame: the countries newly in revolt lost */
static void revolt_states(void)
{
    int r, me = player_index();
    for (r = 0; r < NB_COUNTRIES; r++) {
        uint32_t c = g_addrs->countries + (uint32_t)r * COUNTRY_SIZE;
        int state = M[c + COUNTRY_STATE], owner = M[c + COUNTRY_OWNER], unrest = RD16(c + COUNTRY_UNREST);
        if (owner == me && unrest == UNREST_REVOLT) {
            int before = state & 7;
            if (before == me || (state == 0 && before == 0)) before = 1 + r % 7; /* (held since before this) */
            M[c + COUNTRY_OWNER] = (uint8_t)before;
            WR16(c + COUNTRY_UNREST, UNREST_LOST);
            M[c + COUNTRY_STATE] = (uint8_t)(before | STATE_REVOLT);
            waits_load();
            g_wait_until[r] = (long long)time(NULL) + REVOLT_WAIT_S;
            waits_file(1);
            rt_log("revolt: country %d lost to company %d", r, before);
        } else if (owner == me) {
            M[c + COUNTRY_STATE] = (uint8_t)(state & 7); /* reclaimed */
        } else if ((state & STATE_REVOLT) == 0 || unrest == 0) { /* (unrest 0: a new game) */
            M[c + COUNTRY_STATE] = (uint8_t)(owner & 7);
        } else {
            /* (the game calms the others' countries day by day: this one stays in revolt) */
            WR16(c + COUNTRY_UNREST, UNREST_LOST);
        }
    }
}

/* how far the research has come, 0..100: of the mods and weapons there are, those done beyond what a new game
 * already has (RESEARCH_AT_START of them).  (An entry not yet open holds 0xffff, a weapon that is not 0xfe.) */
#define RESEARCH_AT_START 11
static int tech_level(void)
{
    int i, done = 0, all = 18;
    for (i = 0; i < 18; i++)
        if (RD16(g_addrs->mod_research + (uint32_t)i * MOD_RESEARCH_SIZE + 8u) == RESEARCH_DONE) done++;
    for (i = 0; i < NB_WEAPONS; i++) {
        uint32_t e = g_addrs->weapon_research + (uint32_t)i * WEAPON_RESEARCH_SIZE;
        if (M[e] == 0xFE) continue;
        all++;
        if (RD16(e + 0x11u) == RESEARCH_DONE) done++;
    }
    done = done > RESEARCH_AT_START ? done - RESEARCH_AT_START : 0;
    return done * 100 / (all - RESEARCH_AT_START);
}

/* every world map frame: the regions in revolt given their mission, the others the game's own */
static void revolt_missions(void)
{
    const uint8_t *pool = g_addrs->ar ? k_revolt_ar : k_revolt_syn;
    int n = g_addrs->ar ? (int)sizeof k_revolt_ar : (int)sizeof k_revolt_syn;
    uint8_t *own = g_region_mission[g_addrs->ar ? 1 : 0];
    int r, held = 0, tech = -1;
    revolt_states();
    for (r = 0; r < NB_COUNTRIES; r++)
        if (M[g_addrs->countries + (uint32_t)r * COUNTRY_SIZE + COUNTRY_OWNER] == player_index()) held++;
    for (r = 0; r < NB_REGIONS; r++) {
        uint32_t m = g_addrs->regions + (uint32_t)r * REGION_SIZE + REGION_MISSION;
        int want, k, score;
        if (own[r] == 0) own[r] = M[m];
        if (own[r] == 0) continue;
        want = own[r];
        if (in_revolt(r)) {
            if (tech < 0) tech = tech_level();
            score = (held * 100 / NB_COUNTRIES * 65 + tech * 35) / 100; /* 0..100 */
            /* (one level either side by the region, so two revolts are not always the same place) */
            k = (score * (n - 1) + 50) / 100 + r % 3 - 1;
            k = k < 0 ? 0 : k >= n ? n - 1 : k;
            if (pool[k] == own[r]) k = k > 0 ? k - 1 : k + 1;
            want = pool[k];
        }
        /* the selected region's mission number was taken from the table as it was chosen: kept in step */
        if (r == M[g_addrs->region] && RD16(g_addrs->mission) == M[m] && M[m] != want)
            WR16(g_addrs->mission, (uint16_t)want);
        else if (r == M[g_addrs->region] && want != own[r] && RD16(g_addrs->mission) == own[r])
            WR16(g_addrs->mission, (uint16_t)want);
        if (M[m] != want) {
            M[m] = (uint8_t)want;
            rt_log("region %d: mission %d (%s; %d countries held)", r, want, want != own[r] ? "revolt" : "its own", held);
        }
    }
}

/* a revolt's mission starting: the enemy agents tougher, up to twice the health with all the research done */
static void revolt_toughen(void)
{
    int r = M[g_addrs->region], i, tech, n = 0;
    if (r >= NB_REGIONS || !in_revolt(r)) return;
    tech = tech_level();
    for (i = 8; i < NB_PEDS; i++) { /* (the first 8 are the player's side) */
        uint32_t p = g_addrs->peds + (uint32_t)i * PED_SIZE;
        int h = (int16_t)RD16(p + PED_HEALTH);
        if (PED_KIND(p) != 2 || h <= 0) continue;
        WR16(p + PED_HEALTH, (uint16_t)(h + h * tech / 100));
        n++;
    }
    rt_log("revolt: %d enemy agents, research %d%%", n, tech);
}

/* The briefing of a revolt (MISSnn.DAT, plain text): the level's own prices, the words about the rebellion.  The
 * file is the prices of the information (one a line), "|", those of the map, "|", the briefing, then "|" and a text
 * for each price of information.  English only (MISS101 and up are the other languages'). */
static const uint8_t k_foes_syn[] = {4, 8, 16, 16, 32, 32, 32, 40, 56}; /* k_revolt_syn's enemy agents */
static const uint8_t k_foes_ar[] = {4, 8, 16, 16, 32, 32, 40, 56, 56};

/* `text` added to `out`, its paragraphs broken into lines as the game's own briefings are */
static void brief_add(char *out, size_t cap, size_t *len, const char *text)
{
    size_t col = 0;
    while (*text != '\0' && *len + 2 < cap) {
        size_t word = strcspn(text, " \n");
        if (word > 0) {
            if (col > 0 && col + 1 + word > 118) out[(*len)++] = '\n', col = 0;
            else if (col > 0) out[(*len)++] = ' ', col++;
            if (*len + word + 1 >= cap) break;
            memcpy(out + *len, text, word);
            *len += word, col += word, text += word;
        }
        if (*text == '\n') out[(*len)++] = '\n', col = 0, text++;
        else if (*text == ' ') text++;
    }
    out[*len] = '\0';
}

/* a file being opened for reading: a revolt's briefing is written to the user's folder and opened instead */
void game_file_override(char *host, size_t cap)
{
    const uint8_t *pool, *foes;
    const char *name = host;
    char region[40], line[40], head[256], text[1000], out[4096], path[1100];
    size_t k, len, got;
    int mission, n, i, prices = 0, bars = 0, count = 0;
    FILE *f;
    VFile *v;
    for (k = 0; host[k]; k++)
        if (host[k] == '/' || host[k] == '\\') name = host + k + 1;
    if (g_addrs == NULL || toupper((unsigned char)name[0]) != 'M' || toupper((unsigned char)name[1]) != 'I' ||
        toupper((unsigned char)name[2]) != 'S' || toupper((unsigned char)name[3]) != 'S')
        return;
    mission = atoi(name + 4);
    if (mission < 1 || mission > 99 || mission != (int)RD16(g_addrs->mission)) return;
    if (M[g_addrs->region] >= NB_REGIONS || !in_revolt(M[g_addrs->region])) return;
    pool = g_addrs->ar ? k_revolt_ar : k_revolt_syn;
    foes = g_addrs->ar ? k_foes_ar : k_foes_syn;
    n = g_addrs->ar ? (int)sizeof k_revolt_ar : (int)sizeof k_revolt_syn;
    for (i = 0; i < n; i++)
        if (pool[i] == mission) count = foes[i];
    if (count == 0) return;

    /* the level's prices: everything up to the second "|" line */
    v = vfs_open(host, "rb");
    if (v == NULL) return;
    got = vfs_read(v, head, sizeof head - 1);
    vfs_close(v);
    for (len = 0; len < got && bars < 2; len++) {
        if (head[len] == '|') bars++;
        if (head[len] == '\n' && bars == 0 && len > 0 && head[len - 1] != '|') prices++;
    }
    if (bars < 2) return;
    if (len < got && head[len] == '\r') len++;
    if (len < got && head[len] == '\n') len++;
    memcpy(out, head, len);
    out[len] = '\0';

    mission_title(region, sizeof region, line, sizeof line);
    snprintf(text, sizeof text,
             "REVOLT IN %s.\n\nCOMBAT SWEEP.\n\n"
             "THE PEOPLE OF %s HAVE HAD ENOUGH OF OUR TAXES AND RISEN IN REVOLT. ENEMY SYNDICATES HAVE SENT AGENTS IN "
             "TO ARM THE REBELS AND TAKE THE TERRITORY FOR THEMSELVES.\n\n"
             "YOUR SQUAD IS TO SWEEP THE CITY AND ELIMINATE EVERY ENEMY AGENT. WITHOUT THEM THE REBELLION WILL "
             "COLLAPSE AND THE TERRITORY WILL BE OURS AGAIN.\n\n"
             "NOTE: HIGH TAXES CARRY A PENALTY. A TERRITORY IN REVOLT CANNOT BE RECLAIMED FOR AT LEAST TWO DAYS.\n\n",
             region, region);
    brief_add(out, sizeof out, &len, text);
    for (i = 0; i < prices; i++) {
        switch (i % 4) {
        case 0:
            snprintf(text, sizeof text,
                     "|\nENEMY UPDATE:\n\nOUR INFORMERS COUNT %d ENEMY AGENTS BACKING THE REBELS.\n\n", count);
            break;
        case 1:
            snprintf(text, sizeof text,
                     "|\nCIVIL UPDATE:\n\nCROWDS ARE ON THE STREETS AND OUR OFFICES HAVE BEEN WRECKED. A LOWER TAX RATE "
                     "AFTERWARDS SHOULD KEEP THE PEOPLE QUIET.\n\n");
            break;
        case 2:
            snprintf(text, sizeof text,
                     "|\nDEFENCE UPDATE:\n\nTHE LOCAL POLICE HAVE FAILED TO RESTORE ORDER AND WILL NOT HELP YOU. EXPECT "
                     "THEM TO OPEN FIRE ON ANY AGENT CARRYING A WEAPON.\n\n");
            break;
        default:
            snprintf(text, sizeof text, "|\nTACTICS:\n\n%s\n\n",
                     count <= 8 ? "THE REBELS' BACKERS ARE FEW. KEEP YOUR AGENTS TOGETHER AND HUNT THEM DOWN."
                                : "THIS IS A LARGE FORCE. SEND A FULL SQUAD WITH YOUR BEST WEAPONS AND MEDIKITS, AND "
                                  "DO NOT LET THEM SURROUND YOU.");
            break;
        }
        brief_add(out, sizeof out, &len, text);
    }

    snprintf(path, sizeof path, "%s/revolt_brief.dat", rt_user_dir);
    f = fopen(path, "wb");
    if (f == NULL) return;
    got = fwrite(out, 1, len, f);
    if (fclose(f) != 0 || got != len) return;
    rt_log("revolt: briefing for %s (mission %d)", region, mission);
    snprintf(host, cap, "%s", path);
}

/* ==== rain ==================================================================================================
 * Now and then a mission starts in the rain (one in five; SYND_RAIN=on: every one, off: none): thin slanted
 * streaks over the city, small splashes, and its sound (rt's audio_rain). */
#define RAIN_CHANCE 20
#define RAIN_COLOUR 0xc4d2e6u
static int g_rain;

static void rain_mission_start(void)
{
    const char *e = getenv("SYND_RAIN");
    uint32_t h = (uint32_t)(host_time_us() / 1000u) * 2654435761u;
    g_rain = e != NULL && strcmp(e, "on") == 0 ? 1 : e != NULL && strcmp(e, "off") == 0 ? 0
             : (int)((h >> 16) % 100u) < RAIN_CHANCE;
    if (g_rain) rt_log("mission: it rains");
}

static uint32_t rain_hash(uint32_t v)
{
    v = (v ^ (v >> 16)) * 0x45d9f3bu;
    v = (v ^ (v >> 16)) * 0x45d9f3bu;
    return v ^ (v >> 16);
}

static void draw_rain(uint32_t *rgb, int w)
{
    uint32_t ms = (uint32_t)(host_time_us() / 1000u);
    int i, k, drops = w * 480 / 1100, splashes = w / 8, height = 480 + 24;
    if (!g_rain) return;
    audio_rain(); /* (heard while it is drawn) */
    for (i = 0; i < drops; i++) {
        uint32_t h = rain_hash((uint32_t)i + 1u);
        int speed = 620 + (int)(h % 260u), len = 5 + (int)((h >> 9) % 5u), alpha = 45 + (int)((h >> 13) % 50u);
        int fall = (int)(((uint64_t)ms * (uint32_t)speed / 1000u + (h >> 5)) % (uint32_t)height);
        int x = (int)((h >> 11) % (uint32_t)w) - fall / 5, y = fall - 12;
        x = ((x % w) + w) % w;
        for (k = 0; k < len; k++) plot(rgb, w, x - k / 4, y + k, RAIN_COLOUR, alpha * (k + 2) / (len + 1));
    }
    for (i = 0; i < splashes; i++) { /* each lives 220 ms where it fell, then falls elsewhere */
        uint32_t t = ms + (uint32_t)i * 37u, age = t % 220u;
        uint32_t h = rain_hash((uint32_t)i * 977u + t / 220u);
        int x = (int)(h % (uint32_t)w), y = (int)((h >> 12) % 480u), d = 1 + (int)(age / 90u);
        int alpha = 90 - (int)age * 90 / 220;
        plot(rgb, w, x - d, y, RAIN_COLOUR, alpha);
        plot(rgb, w, x + d, y, RAIN_COLOUR, alpha);
        if (age < 70u) plot(rgb, w, x, y - 1, RAIN_COLOUR, alpha);
    }
}

/* drawn over the mission, its keys and clicks acted on (game thread) */
static void mission_menu(uint32_t *rgb, int w)
{
    HostOption opts[MAX_OPTIONS];
    int nopt = host_options(opts, MAX_OPTIONS), n = g_keys_page ? NB_KEYS + 1 : nopt + 3, i, mx, my, key = (int)g_menu_key, act = 0, dir = 1;
    int left, top, right, bottom, cx = (VIEW_LEFT + w) / 2;
    g_menu_key = 0;
    if (!g_font_loaded) load_menu_font();
    left = cx - MENU_W / 2;
    right = cx + MENU_W / 2;
    top = 240 - (n * MENU_ROW + MENU_HEAD + 20) / 2;
    if (top < VIEW_TOP + 4) top = VIEW_TOP + 4;
    bottom = top + n * MENU_ROW + MENU_HEAD + 20;
    /* the keys: up, down, left, right, Enter, Escape (resume) */
    if (key == 0x48 + 0xE000 || key == 0x48) g_menu_sel = (g_menu_sel + n - 1) % n;
    if (key == 0x50 + 0xE000 || key == 0x50) g_menu_sel = (g_menu_sel + 1) % n;
    if (key == 0x4B + 0xE000 || key == 0x4B) act = 1, dir = -1;
    if (key == 0x4D + 0xE000 || key == 0x4D || key == 0x1C || key == 0x1C + 0xE000) act = 1;
    if (key == SC_ESC) {
        if (!g_keys_page) {
            menu_close();
            return;
        }
        g_keys_page = 0; /* back from the KEYS page */
        g_binding = 0;
        n = nopt + 3;
        g_menu_sel = n - 2;
    }
    /* the pointer: over an item it is the one chosen, a click acts on it */
    canvas_mouse(&mx, &my);
    if (mx != g_menu_mx || my != g_menu_my || g_menu_click) {
        int row = (my - (top + MENU_HEAD)) / MENU_ROW;
        if (mx >= left + 16 && mx < right - 16 && my >= top + MENU_HEAD && row >= 0 && row < n) {
            g_menu_sel = row;
            if (g_menu_click) act = 1;
        }
        g_menu_mx = mx;
        g_menu_my = my;
    }
    g_menu_click = 0;
    if (act && g_keys_page) {
        if (g_menu_sel < NB_KEYS) {
            /* Enter or a click (not left or right, which would have the next arrow taken for the key) */
            g_binding = key != 0x4B && key != 0x4B + 0xE000 && key != 0x4D && key != 0x4D + 0xE000 ? g_menu_sel + 1 : 0;
        } else {
            g_keys_page = 0;
            g_binding = 0;
            g_menu_sel = nopt + 1;
        }
    } else if (act) {
        if (g_menu_sel == 0) {
            menu_close();
            return;
        }
        if (g_menu_sel == n - 2) {
            g_keys_page = 1;
            g_menu_sel = 0;
        } else if (g_menu_sel == n - 1) {
            g_abort = 1; /* the game gets an Escape at its next tick */
            g_paused = 0;
            menu_close();
            return;
        } else {
            host_option_step(g_menu_sel - 1, dir);
            nopt = host_options(opts, MAX_OPTIONS);
        }
    }
    /* (the page may have changed) */
    n = g_keys_page ? NB_KEYS + 1 : nopt + 3;
    top = 240 - (n * MENU_ROW + MENU_HEAD + 20) / 2;
    if (top < VIEW_TOP + 4) top = VIEW_TOP + 4;
    bottom = top + n * MENU_ROW + MENU_HEAD + 20;
    /* the panel: dark green, a green frame, the title, a bar for each item */
    for (i = top; i < bottom; i++) {
        int x;
        for (x = left; x < right; x++) plot_any_blend(rgb, w, x, i, MENU_BG, 235);
    }
    for (i = 0; i < 2; i++) {
        int x, y;
        for (x = left; x < right; x++) {
            plot_any(rgb, w, x, top + i, MENU_FRAME);
            plot_any(rgb, w, x, bottom - 1 - i, MENU_FRAME);
        }
        for (y = top; y < bottom; y++) {
            plot_any(rgb, w, left + i, y, MENU_FRAME);
            plot_any(rgb, w, right - 1 - i, y, MENU_FRAME);
        }
    }
    /* the region's name, then the mission's number (as the world map and the briefing have them) */
    {
        char region[40], line[40];
        mission_title(region, sizeof region, line, sizeof line);
        if (g_keys_page) {
            snprintf(region, sizeof region, "KEYS");
            snprintf(line, sizeof line, "ESC GOES BACK");
        }
        menu_text(rgb, w, cx - menu_text_width(region) / 2, top + 14, region, MENU_BRIGHT);
        menu_text(rgb, w, cx - menu_text_width(line) / 2, top + 40, line, MENU_TEXT);
    }
    for (i = 0; i < n; i++) {
        int y = top + MENU_HEAD + i * MENU_ROW, x, yy, sel = i == g_menu_sel;
        const char *name = g_keys_page ? (i < NB_KEYS ? k_key_labels[i] : "BACK")
                           : i == 0     ? "RESUME"
                           : i == n - 1 ? "ABORT MISSION"
                           : i == n - 2 ? "KEYS"
                                        : opts[i - 1].name;
        for (yy = y; yy < y + MENU_ROW - 6; yy++)
            for (x = left + 16; x < right - 16; x++) plot_any(rgb, w, x, yy, sel ? MENU_BAR_SEL : MENU_BAR);
        for (yy = y + 7; yy < y + 17; yy++)
            for (x = left + 26; x < left + 36; x++) plot_any(rgb, w, x, yy, MENU_BRIGHT);
        menu_text(rgb, w, left + 48, y + 5, name, sel ? MENU_SEL_TEXT : MENU_TEXT);
        if (g_keys_page ? i < NB_KEYS : i > 0 && i < n - 2) {
            char key_is[32];
            const char *v = key_is;
            if (!g_keys_page)
                v = opts[i - 1].value;
            else if (g_binding == i + 1)
                snprintf(key_is, sizeof key_is, "PRESS A KEY");
            else
                key_name(g_key[i], key_is, sizeof key_is);
            menu_text(rgb, w, right - 28 - menu_text_width(v), y + 5, v, sel ? MENU_SEL_TEXT : MENU_BRIGHT);
        }
    }
}

#define MARKER_COLOUR 0x5aff5au
static void draw_drive_ends(uint32_t *rgb, int w);
static void draw_walk_ends(uint32_t *rgb, int w);


/* the side panel of a mission in true colour: the agents in their boxes wear the colour chosen. The game draws their
 * hats in its own company colour, and the boxes' backgrounds in it too: only the small spots of it (a hat) are
 * the colour chosen, the large ones (a background) stay as the game draws them */
#define PANEL_TOP 40
#define PANEL_BOTTOM 200
#define HAT_SPOT 24 /* a spot of the colour this big at most is a hat ... */
#define HAT_HIGH 3  /* ... and this high at most (the end of a drug level's bar cut off by its marker is taller) */
#define HAT_SHINE_INDEX 14 /* the hats' highlight (the game's bright red) */

/* a hat's colour where the light catches it */
static uint32_t shine_colour(uint32_t c)
{
    uint32_t r = 0;
    int k;
    for (k = 0; k < 24; k += 8) {
        int v = (int)((c >> k) & 255) * 3 / 2 + 20;
        r |= (uint32_t)(v > 255 ? 255 : v) << k;
    }
    return r;
}
static void panel_true_colour(const uint8_t *index, uint32_t *rgb, int w)
{
    static uint8_t seen[(PANEL_BOTTOM - PANEL_TOP) * 128];
    static int stack[(PANEL_BOTTOM - PANEL_TOP) * 128], spot[(PANEL_BOTTOM - PANEL_TOP) * 128];
    int x, y, idx;
    uint32_t c;
    if (g_player_pick < NB_GAME_COLOURS) return;
    idx = player_colour_index();
    c = k_pick_colours[g_player_pick];
    memset(seen, 0, sizeof seen);
    for (y = PANEL_TOP; y < PANEL_BOTTOM; y++)
        for (x = 0; x < VIEW_LEFT; x++) {
            int i = (y - PANEL_TOP) * 128 + x, n = 0, sp = 0, k, top = y - PANEL_TOP, bottom = top;
            if (seen[i] || index[y * 640 + x] != idx) continue;
            /* the spot of the colour this pixel is in */
            seen[i] = 1;
            stack[sp++] = i;
            while (sp > 0) {
                int j = stack[--sp], jx = j % 128, jy = j / 128, d;
                spot[n++] = j;
                if (jy < top) top = jy;
                if (jy > bottom) bottom = jy;
                for (d = 0; d < 4; d++) {
                    int nx = jx + (d == 0) - (d == 1), ny = jy + (d == 2) - (d == 3), ni = ny * 128 + nx;
                    if (nx < 0 || nx >= VIEW_LEFT || ny < 0 || ny >= PANEL_BOTTOM - PANEL_TOP || seen[ni]) continue;
                    if (index[(ny + PANEL_TOP) * 640 + nx] != idx) continue;
                    seen[ni] = 1;
                    stack[sp++] = ni;
                }
            }
            if (n <= HAT_SPOT && bottom - top < HAT_HIGH)
                for (k = 0; k < n; k++) {
                    int sx = spot[k] % 128, sy = spot[k] / 128 + PANEL_TOP, d;
                    rgb[sy * w + sx] = c;
                    /* the hat's highlight beside it (the game's bright red): the colour brighter */
                    for (d = 0; d < 4; d++) {
                        int nx = sx + (d == 0) - (d == 1), ny = sy + (d == 2) - (d == 3);
                        if (nx >= 0 && nx < VIEW_LEFT && ny >= PANEL_TOP && ny < PANEL_BOTTOM &&
                            index[ny * 640 + nx] == HAT_SHINE_INDEX)
                            rgb[ny * w + nx] = shine_colour(c);
                    }
                }
        }
}

/* ==== the company on the menus ================================================================================
 * The main menu shows the player's company under its items: its logo in its colour, its name and the player's, its
 * funds, the countries it holds and how much of the world that is (the completion).  The Load/Save screen shows each
 * save's logo in its colour and its completion on its line, and the chosen line's company, funds and countries
 * between the buttons.  The colour chosen (Configure Company: one of 26, the game keeping the nearest of its own 8
 * in its part of a save) is in this version's part, and is the player's again when the save is loaded.  A save
 * named as an empty line ("EMPTY") or nothing is named "SAVE dd/mm hh:mm".  The first time the main menu comes up,
 * the newest auto save is loaded (as Load does it), and the main menu says so.  Which screen is up: the title the
 * game draws as it comes up (the texts' MAIN MENU, LOAD-SAVE GAME) ---- */
#define COMPANY_LOGO 0x10u
#define NB_COUNTRIES 50
#define COUNTRY_SIZE 10u
#define COUNTRY_OWNER 2u        /* (8 bits) the company holding it */
#define TEXT_MAIN_MENU(ar) ((ar) ? 85u : 78u)  /* in the texts: the titles */
#define TEXT_LOAD_SAVE(ar) ((ar) ? 86u : 79u)
#define TEXT_TEAM_SELECTION(ar) ((ar) ? 89u : 82u)
#define TEXT_EMPTY(ar) ((ar) ? 124u : 117u)    /* an empty line of the Load/Save screen */
#define SAVE_COMPANIES(ar) ((ar) ? 0x18u : 0x14u)  /* in a save file: the companies */
#define SAVE_COUNTRIES(ar) ((ar) ? 0x25adu : 0x20ccu)
#define NAME_SIZE 18
#define MENU_INFO 0x61FF24u     /* the menus' bright green */
#define MENU_INFO_DIM 0x1C9200u
enum { SCREEN_OTHER, SCREEN_MAIN, SCREEN_LOAD_SAVE, SCREEN_TEAM };
static int g_autoloaded;       /* the newest auto save was looked for (once a run) */
static char g_autoload_name[SAVE_NAME_SIZE + 1]; /* and loaded: its name */

typedef struct CompanyInfo {
    char company[NAME_SIZE + 1], player[NAME_SIZE + 1];
    int colour, logo, held;
    int32_t funds;
} CompanyInfo;

/* the player's company from its record and the countries' (as in memory, or as a save holds them) */
static void company_info(const uint8_t *co, const uint8_t *countries, int player, CompanyInfo *ci)
{
    int k;
    memcpy(ci->company, co + COMPANY_NAME, NAME_SIZE);
    ci->company[NAME_SIZE] = '\0';
    memcpy(ci->player, co + PLAYER_NAME, NAME_SIZE);
    ci->player[NAME_SIZE] = '\0';
    ci->colour = co[COMPANY_COLOUR];
    ci->logo = co[COMPANY_LOGO];
    memcpy(&ci->funds, co, 4);
    ci->held = 0;
    for (k = 0; k < NB_COUNTRIES; k++)
        if (countries[k * COUNTRY_SIZE + COUNTRY_OWNER] == player) ci->held++;
}

static int player_index(void)
{
    int p = (int16_t)RD16(g_addrs->player);
    return p < 0 || p > 8 ? 0 : p;
}

static void live_company(CompanyInfo *ci)
{
    int p = player_index();
    company_info(M + g_addrs->companies + (uint32_t)p * g_addrs->company_size, M + g_addrs->countries, p, ci);
}

/* the save in `slot`: its name and company; 0 when there is none */
static int save_company(int slot, char *name, CompanyInfo *ci)
{
    static uint8_t buf[0x2800];
    char path[1024];
    VFile *f;
    size_t got;
    int ar = g_addrs->ar, p = player_index();
    slot_host_path(slot, path, sizeof path);
    f = vfs_open(path, "rb");
    if (f == NULL) return 0;
    got = vfs_read(f, buf, sizeof buf);
    vfs_close(f);
    if (got < SAVE_COUNTRIES(ar) + NB_COUNTRIES * COUNTRY_SIZE) return 0;
    memcpy(name, buf, SAVE_NAME_SIZE);
    name[SAVE_NAME_SIZE] = '\0';
    company_info(buf + SAVE_COMPANIES(ar) + (uint32_t)p * g_addrs->company_size, buf + SAVE_COUNTRIES(ar), p, ci);
    return 1;
}

/* the game's text `k`: the English program's texts are in 3 languages (English, French, Italian, the one chosen
 * in `language`), the Spanish and German programs' in one */
static uint32_t text_at(uint32_t k)
{
    int three = g_addrs->game == GAME_SYN || g_addrs->game == GAME_AR;
    return RD32(g_addrs->texts + (three ? k * 12u + (uint32_t)(M[g_addrs->language] % 3u) * 4u : k * 4u));
}

/* this version's part of a save, after the game's (which the game neither reads nor minds): SAVE_EXT_MAGIC, its
 * version, then (version 1) the colour chosen (0..NB_PICK_COLOURS-1) */
#define SAVE_EXT_MAGIC "S64X"
#define SAVE_EXT_VERSION 1
#define SAVE_EXT_SIZE 6

/* added to the save in `slot`, just made by the game's routine */
static void save_ext_write(int slot)
{
    char path[1024];
    uint8_t ext[SAVE_EXT_SIZE];
    FILE *f;
    slot_host_path(slot, path, sizeof path);
    f = fopen(path, "ab");
    if (f == NULL) return;
    memcpy(ext, SAVE_EXT_MAGIC, 4);
    ext[4] = SAVE_EXT_VERSION;
    ext[5] = (uint8_t)g_player_pick;
    fwrite(ext, 1, sizeof ext, f);
    fclose(f);
}

/* the colour chosen in the save in `slot`: 0..NB_PICK_COLOURS-1, -1 when it has not got this version's part */
static int save_ext_colour(int slot)
{
    static uint8_t buf[0x10000];
    char path[1024];
    VFile *f;
    size_t got;
    slot_host_path(slot, path, sizeof path);
    f = vfs_open(path, "rb");
    if (f == NULL) return -1;
    got = vfs_read(f, buf, sizeof buf);
    vfs_close(f);
    if (got < SAVE_EXT_SIZE || memcmp(buf + got - SAVE_EXT_SIZE, SAVE_EXT_MAGIC, 4) != 0 ||
        buf[got - 2] != SAVE_EXT_VERSION || buf[got - 1] >= NB_PICK_COLOURS)
        return -1;
    return buf[got - 1];
}

/* a save loaded: its colour the player's (a save without one: the game's own, as the save has it) */
static int on_load_game(uint32_t addr)
{
    int k = save_ext_colour((int)RD32(R.esp + 4u));
    (void)addr;
    g_player_pick = k >= 0 ? k : 0;
    g_player_colour = k >= NB_GAME_COLOURS ? 0xFF000000u | k_pick_colours[k] : 0;
    player_colour_save();
    return 0;
}

/* a save named as an empty line, or nothing: "SAVE dd/mm hh:mm" (in the guest's name, before the game saves) */
static void save_autoname(uint32_t name)
{
    char s[SAVE_NAME_SIZE + 1], e[SAVE_NAME_SIZE + 1];
    uint32_t empty = text_at(TEXT_EMPTY(g_addrs->ar));
    size_t i, n = 0;
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    for (i = 0; i < SAVE_NAME_SIZE && M[name + i]; i++)
        if (M[name + i] != ' ' || n > 0) s[n++] = (char)toupper(M[name + i]);
    while (n > 0 && s[n - 1] == ' ') n--;
    s[n] = '\0';
    for (i = 0; i < SAVE_NAME_SIZE && empty != 0 && M[empty + i]; i++) e[i] = (char)toupper(M[empty + i]);
    e[i] = '\0';
    if (n > 0 && strcmp(s, e) != 0) return;
    snprintf(s, sizeof s, "SAVE %02d/%02d %02d:%02d", tm->tm_mday, tm->tm_mon + 1, tm->tm_hour, tm->tm_min);
    memset(M + name, 0, strlen(s) + 1);
    memcpy(M + name, s, strlen(s));
    rt_log("save: named %s", s);
}

/* a company's colour: the one chosen (as the player's, or kept beside a save), or the game's own */
static uint32_t info_rgb(int colour, int pick)
{
    if (pick >= NB_GAME_COLOURS && pick < NB_PICK_COLOURS) return k_pick_colours[pick];
    return k_pick_colours[colour & 7];
}

/* how much of the world the company holds, in percent */
static int completion(const CompanyInfo *ci)
{
    return ci->held * 100 / NB_COUNTRIES;
}

/* logo `logo` size x size (from its 32 x 32) at x, y, in colour c */
static void draw_company_logo(uint32_t *rgb, int w, int x0, int y0, int size, int logo, uint32_t c)
{
    uint32_t logos = RD32(g_addrs->logos);
    int x, y;
    if (logos == 0 || logo < 0 || logo >= NB_LOGOS) return;
    for (y = 0; y < size; y++)
        for (x = 0; x < size; x++) {
            uint8_t v = M[logos + (uint32_t)logo * 1024u + (uint32_t)(((y * 32 + 16) / size) * 32 + (x * 32 + 16) / size)];
            if (y0 + y < 200) plot_any(rgb, w, x0 + x, y0 + y, v == 254 ? c : 0);
        }
}

/* text in the menus' font cut to `width` */
static void menu_text_fit(uint32_t *rgb, int w, int x, int y, const char *t, uint32_t c, int width)
{
    char s[64];
    size_t n;
    snprintf(s, sizeof s, "%s", t);
    for (n = strlen(s); n > 0 && text_width_scaled(s, 1) > width; n--) s[n - 1] = '\0';
    menu_text_scaled(rgb, w, x, y, s, c, 1);
}

static void funds_text(char *s, size_t n, int32_t funds)
{
    snprintf(s, n, "$%ld", (long)funds);
}

/* the main menu: the player's company between the title and the items (the same place in both games: American
 * Revolt's 6 items leave no room under them), as short as it can be: the funds, the countries and how much is
 * done on one line, the save loaded (if one was) on a second */
#define INFO_X0 58
#define INFO_X1 262
#define INFO_Y0 37
#define INFO_LINE 8
static void main_menu_company(uint32_t *pic)
{
    CompanyInfo ci;
    char s[96], f[24];
    int lines = g_autoload_name[0] ? 2 : 1, y0 = INFO_Y0, y1 = y0 + 4 + lines * INFO_LINE, logo = y1 - y0 - 4;
    int x = INFO_X0 + 3 + logo + 5, width = INFO_X1 - x - 3, y = y0 + 3;
    if (!g_font_loaded) load_menu_font();
    { /* a new game's company: EUROCORP (the player can rename it) */
        uint32_t co = g_addrs->companies + (uint32_t)(int16_t)RD16(g_addrs->player) * g_addrs->company_size;
        if (M[co + COMPANY_NAME] == 0) memcpy(M + co + COMPANY_NAME, "EUROCORP", 9);
    }
    live_company(&ci);
    fill_box(pic, 320, INFO_X0, y0, INFO_X1, y1, MENU_BG, 200);
    frame_box(pic, 320, 200, INFO_X0, y0, INFO_X1, y1, MENU_INFO_DIM);
    draw_company_logo(pic, 320, INFO_X0 + 3, y0 + 2, logo, ci.logo, info_rgb(ci.colour, g_player_pick));
    funds_text(f, sizeof f, ci.funds);
    snprintf(s, sizeof s, "%s   %d/%d COUNTRIES   %d%%", f, ci.held, NB_COUNTRIES, completion(&ci));
    menu_text_fit(pic, 320, x, y, s, MENU_INFO, width);
    y += INFO_LINE;
    if (g_autoload_name[0]) {
        snprintf(s, sizeof s, "LOADED: %s", g_autoload_name);
        menu_text_fit(pic, 320, x, y, s, MENU_INFO_DIM, width);
    }
}

/* the Load/Save screen: each save's logo and completion on its line, the chosen one's company below */
#define SAVE_ROW_Y0 51 /* the first line's box (12 a line) */
#define SAVE_ROW_H 12
#define SAVE_INFO_X 182
#define SAVE_ROW_X1 268
#define SAVE_CHOSEN_X0 127
#define SAVE_CHOSEN_X1 248
#define SAVE_CHOSEN_Y 174
static void load_save_companies(uint32_t *pic)
{
    int slot, chosen = M[g_addrs->save_line];
    if (!g_font_loaded) load_menu_font();
    for (slot = 0; slot < NB_SLOTS; slot++) {
        char name[SAVE_NAME_SIZE + 1], s[96], f[24];
        CompanyInfo ci;
        int y = SAVE_ROW_Y0 + slot * SAVE_ROW_H;
        if (!save_company(slot, name, &ci)) continue;
        draw_company_logo(pic, 320, SAVE_INFO_X, y, 10, ci.logo, info_rgb(ci.colour, save_ext_colour(slot)));
        snprintf(s, sizeof s, "%d%% COMPLETE", completion(&ci));
        menu_text_fit(pic, 320, SAVE_INFO_X + 13, y + 2, s, MENU_INFO_DIM, SAVE_ROW_X1 - SAVE_INFO_X - 14);
        if (slot != chosen) continue;
        funds_text(f, sizeof f, ci.funds);
        menu_text_fit(pic, 320, SAVE_CHOSEN_X0, SAVE_CHOSEN_Y, ci.company[0] ? ci.company : "UNNAMED COMPANY", MENU_INFO,
                      SAVE_CHOSEN_X1 - SAVE_CHOSEN_X0);
        snprintf(s, sizeof s, "%s  %d/%d", f, ci.held, NB_COUNTRIES);
        menu_text_fit(pic, 320, SAVE_CHOSEN_X0, SAVE_CHOSEN_Y + 9, s, MENU_INFO_DIM, SAVE_CHOSEN_X1 - SAVE_CHOSEN_X0);
    }
}

/* the team selection: RELOAD ALL above the chosen agent's weapons, every weapon of the squad's four agents
 * reloaded (one not full, its research done, as the game's own RELOAD does each agent's: 0x411b74), each paying
 * its ammunition's price a round for the rounds it lacks; only when the funds pay for all of them, else none */
#define RELOAD_X0 183
#define RELOAD_X1 247
#define RELOAD_Y0 136
#define RELOAD_Y1 147
#define AMMO_PRICES(ammo) ((ammo) - 2u * NB_WEAPONS) /* (16 bits, by weapon) a round's price: before the ammunition */
static volatile int g_reload_click;
static uint64_t g_reload_shown_us; /* the button was drawn (the screen is up) */

/* the squad's weapons that lack rounds: how many, and (act) all of them reloaded, paid for together; none when
 * the funds cannot pay for them all (0 then) */
static int reload_squad(int act)
{
    uint32_t company = g_addrs->companies + (uint32_t)player_index() * g_addrs->company_size, total = 0;
    int box, k, n = 0, pass;
    for (pass = 0; pass < 2; pass++) {
    if (pass == 1 && (!act || n == 0)) break;
    for (box = 0; box < 4; box++) {
        uint32_t a = M[g_addrs->squad + (uint32_t)box];
        if (a >= NB_AGENTS) continue;
        for (k = 0; k < 8; k++) {
            uint32_t e = company + COMPANY_AGENTS + a * AGENT_SIZE + AGENT_WEAPONS + (uint32_t)k * 4u;
            uint32_t w = RD16(e + 2u), full, cost;
            int32_t have = (int16_t)RD16(e);
            if (w == 0 || w >= NB_WEAPONS) continue;
            full = RD16(g_addrs->ammo + w * 2u);
            if ((int32_t)full <= have) continue;
            cost = RD16(AMMO_PRICES(g_addrs->ammo) + w * 2u) * (uint32_t)((int32_t)full - have);
            if (RD16(g_addrs->weapon_research + (w - 1u) * WEAPON_RESEARCH_SIZE + 0x11u) != RESEARCH_DONE) continue;
            if (pass == 0) {
                n++;
                total += cost;
                continue;
            }
            WR32(company, RD32(company) - cost);
            WR16(e, (uint16_t)full);
        }
    }
    if (pass == 0 && total > RD32(company)) return 0; /* not enough money for all of them: none */
    }
    return n;
}

static int over_reload(void)
{
    int x, y;
    menu_mouse(&x, &y);
    return x >= RELOAD_X0 && x < RELOAD_X1 && y >= RELOAD_Y0 && y < RELOAD_Y1;
}

/* a click on RELOAD ALL (the input's thread): done on the game's (team_reload_button) */
static int reload_clicked(void)
{
    if (in_mission() || g_menu_screen != SCREEN_TEAM || host_time_us() - g_reload_shown_us > 300000u || !over_reload())
        return 0;
    g_reload_click = 1;
    return 1;
}

static void team_reload_button(uint32_t *pic)
{
    int n, over;
    if (g_reload_click) {
        g_reload_click = 0;
        n = reload_squad(1);
        rt_log("reload all: %d weapons", n);
    }
    if (!g_font_loaded) load_menu_font();
    n = reload_squad(0);
    over = n > 0 && over_reload();
    fill_box(pic, 320, RELOAD_X0, RELOAD_Y0, RELOAD_X1, RELOAD_Y1, over ? MENU_BAR_SEL : MENU_BG, 220);
    frame_box(pic, 320, 200, RELOAD_X0, RELOAD_Y0, RELOAD_X1, RELOAD_Y1, n > 0 ? MENU_INFO : MENU_INFO_DIM);
    menu_text_fit(pic, 320, RELOAD_X0 + 4, RELOAD_Y0 + 2, "RELOAD ALL", n > 0 ? MENU_INFO : MENU_INFO_DIM,
                  RELOAD_X1 - RELOAD_X0 - 6);
    g_reload_shown_us = host_time_us();
}

/* the main menu: RECORD in its bottom right corner, a video of the game started (STOP and a red light while it
 * records: from then on, in the missions too, until it is clicked again or the game ends; host_record) */
#define REC_X0 254
#define REC_X1 310
#define REC_Y0 180
#define REC_Y1 192
#define REC_RED 0xFF2020u
static uint64_t g_rec_shown_us; /* the button was drawn (the screen is up) */

static int over_record(void)
{
    int x, y;
    menu_mouse(&x, &y);
    return x >= REC_X0 && x < REC_X1 && y >= REC_Y0 && y < REC_Y1;
}

/* a click on RECORD (the input's thread) */
static int record_clicked(void)
{
    if (in_mission() || g_menu_screen != SCREEN_MAIN || host_time_us() - g_rec_shown_us > 300000u || !over_record())
        return 0;
    host_record(1);
    return 1;
}

static void record_button(uint32_t *pic)
{
    int on = host_record(0), over = over_record(), lit = !on || (host_time_us() / 500000u) % 2u == 0;
    if (!g_font_loaded) load_menu_font();
    fill_box(pic, 320, REC_X0, REC_Y0, REC_X1, REC_Y1, over ? MENU_BAR_SEL : MENU_BG, 220);
    frame_box(pic, 320, 200, REC_X0, REC_Y0, REC_X1, REC_Y1, on ? REC_RED : MENU_INFO);
    if (lit) fill_box(pic, 320, REC_X0 + 4, REC_Y0 + 4, REC_X0 + 8, REC_Y1 - 4, on ? REC_RED : 0xA01010u, 255);
    menu_text_fit(pic, 320, REC_X0 + 12, REC_Y0 + 2, on ? "STOP" : "RECORD", on ? MENU_BRIGHT : MENU_INFO,
                  REC_X1 - REC_X0 - 14);
    g_rec_shown_us = host_time_us();
}

/* the world map, a country lost to a revolt chosen: that it is rebellious (the game shows it as any other
 * company's), and the days left before it may be reclaimed */
#define WAIT_X0 60
#define WAIT_X1 260
#define WAIT_Y0 189
#define WAIT_Y1 199

/* whether a country may be briefed: not while its wait after a revolt lasts, and always after it (the game would
 * want a country of the player's next to it) */
static int on_attackable(uint32_t addr)
{
    int r = M[R.esp + 4u];
    (void)addr;
    if (r >= NB_COUNTRIES || !in_revolt(r)) return 0;
    R.eax = (R.eax & 0xFFFFFF00u) | (revolt_wait(r) == 0);
    R.esp += 4u; /* the function's ret */
    return 1;
}

static void revolt_note(uint32_t *pic)
{
    int r = M[g_addrs->map_region], left, x;
    char text[48];
    if (in_mission() || r >= NB_COUNTRIES || !in_revolt(r)) return;
    left = (revolt_wait(r) + 59) / 60; /* minutes */
    if (!g_font_loaded) load_menu_font();
    if (left == 0) snprintf(text, sizeof text, "REBELLIOUS");
    else snprintf(text, sizeof text, "REBELLIOUS: NO RECLAIM FOR %dH %02dM", left / 60, left % 60);
    x = 160 - text_width_scaled(text, 1) / 2; /* centred */
    fill_box(pic, 320, WAIT_X0, WAIT_Y0, WAIT_X1, WAIT_Y1, MENU_BG, 235);
    menu_text_fit(pic, 320, x < WAIT_X0 + 4 ? WAIT_X0 + 4 : x, WAIT_Y0 + 1, text, MENU_BRIGHT, WAIT_X1 - WAIT_X0 - 8);
}

/* the title is on the screen (bright green in its band at the top): not while the screen changes */
#define TITLE_Y0 14
#define TITLE_Y1 32
#define TITLE_PIXELS 120
static int title_shown(const uint32_t *pic)
{
    int x, y, n = 0;
    for (y = TITLE_Y0; y < TITLE_Y1; y++)
        for (x = 40; x < 280; x++) {
            uint32_t c = pic[y * 320 + x];
            if (((c >> 8) & 0xFF) > 120 && ((c >> 16) & 0xFF) < 100) n++;
        }
    return n >= TITLE_PIXELS;
}

/* the game draws a menu screen's title as it comes up: which screen it is; the first main menu loads the newest
 * auto save */
static int on_menu_title(uint32_t addr)
{
    uint32_t text = RD32(R.esp + 4u);
    (void)addr;
    g_on_map = 0;
    g_menu_screen = text == text_at(TEXT_MAIN_MENU(g_addrs->ar))   ? SCREEN_MAIN
                    : text == text_at(TEXT_LOAD_SAVE(g_addrs->ar)) ? SCREEN_LOAD_SAVE
                    : text == text_at(TEXT_TEAM_SELECTION(g_addrs->ar)) ? SCREEN_TEAM
                                                                   : SCREEN_OTHER;
    if (g_menu_screen == SCREEN_MAIN && !g_autoloaded) {
        char name[SAVE_NAME_SIZE + 1];
        CompanyInfo ci;
        g_autoloaded = 1;
        if (slot_kind(0) == 2 && save_company(0, name, &ci)) {
            uint32_t args[1];
            args[0] = 0;
            guest_call(g_addrs->load_game, args, 1);
            snprintf(g_autoload_name, sizeof g_autoload_name, "%s", name);
            rt_log("auto save loaded: %s", name);
        }
    }
    return 0;
}

/* the mission's images being made (render_loading, `progress` 0..1000): the frame black, LOADING and a bar in the
 * mission menu's colours, a light running along the bar's filled part (it moves while a step takes long) */
#define LOADING_BUDGET_US 12000 /* of a frame's work */
#define LOADING_SHOW_US 400000  /* only black before (most often it is done by then: no bar flashing by) */
#define LOADING_BAR_W 320
#define LOADING_BAR_H 12
static void loading_screen(uint32_t *rgb, int w, int progress, int shown)
{
    static const char *title = "LOADING";
    int x, y, cx = w / 2, cy = 240, left = cx - LOADING_BAR_W / 2, right = cx + LOADING_BAR_W / 2;
    int top = cy + 8, bottom = top + LOADING_BAR_H, fill = left + 3 + (LOADING_BAR_W - 6) * progress / 1000;
    int run = (int)((host_time_us() / 4000u) % (uint64_t)(LOADING_BAR_W + 60)) - 30 + left;
    if (!g_font_loaded) load_menu_font();
    for (y = 0; y < 480; y++)
        for (x = 0; x < w; x++) rgb[y * w + x] = 0;
    if (!shown) return;
    menu_text(rgb, w, cx - menu_text_width(title) / 2, cy - 30, title, MENU_BRIGHT);
    for (y = top; y < bottom; y++)
        for (x = left; x < right; x++) {
            int edge = y < top + 2 || y >= bottom - 2 || x < left + 2 || x >= right - 2;
            if (edge) {
                plot_any(rgb, w, x, y, MENU_FRAME);
            } else if (x >= left + 3 && x < fill && y >= top + 3 && y < bottom - 3) {
                int d = x - run < 0 ? run - x : x - run;
                plot_any(rgb, w, x, y, MENU_BAR_SEL);
                if (d < 30) plot_any_blend(rgb, w, x, y, MENU_BRIGHT, (30 - d) * 5);
            }
        }
}

int game_overlay(const uint8_t *index, const uint32_t *palette, uint32_t *rgb, int w, int h)
{
    uint64_t age;
    int fx, fy, hw, alpha;
    render_gpu_changed = 0;
    {
        static const HostMenuSides none; /* the wide menu's sides only under it (wide_menu) */
        host_menu_sides(&none);
    }
    render_preload(); /* the HD pack read ahead from the first frame (once) */
    if (h == 200) g_tick_us = 0, g_loading = 0; /* a menu: no mission is on */
    if (g_addrs != NULL && w >= 320 && h == 200) {
        static uint32_t game[320 * 200];
        int y;
        uint32_t *pic = w == 320 ? rgb : game;
        if (w > 320)
            for (y = 0; y < 200; y++) memcpy(game + y * 320, rgb + y * w, sizeof *game * 320);
        menu_true_colour(index, palette, pic, 320, h);
        if (config_shown())
            config_grids(pic, 320, h, index, palette);
        else if (g_menu_screen == SCREEN_MAIN && title_shown(pic))
            main_menu_company(pic), record_button(pic);
        else if (g_menu_screen == SCREEN_LOAD_SAVE && title_shown(pic))
            load_save_companies(pic);
        else if (g_menu_screen == SCREEN_TEAM && title_shown(pic))
            team_reload_button(pic);
        else if (g_on_map)
            revolt_note(pic);
        g_menu_w = w;
        g_menu_off = (w - 320) / 2;
        rt_mouse_window(g_menu_off * 65536 / w, (g_menu_off + 320) * 65536 / w);
        if (w > 320) {
            static uint8_t bare[320 * 200];
            int on = pointer_past_edge(index, palette, game, bare);
            wide_menu(bare, palette, game, rgb, w);
            pointer_draw(rgb, w, on);
        }
        return 0;
    }
    rt_mouse_window(0, 65536);
    if (g_addrs != NULL && !in_mission()) menu_true_colour(index, palette, rgb, w, h);
    if (g_addrs == NULL || w < 640 || h != 480 || !in_mission()) return 0;
    g_cw = w;
    if (g_loading) {
        if (!renderer_on() || getenv("SYND_RENDER_TEST") != NULL) {
            g_loading = 0;
        } else {
            int p = render_loading(palette, host_city_gpu(), LOADING_BUDGET_US);
            if (p < 1000) {
                loading_screen(rgb, w, p, host_time_us() - g_loading_us >= LOADING_SHOW_US);
                return 1;
            }
            g_loading = 0;
            g_tick_us = host_time_us(); /* (no tick came meanwhile: in_mission) */
            rt_log("mission loaded in %u ms", (unsigned)((host_time_us() - g_loading_us) / 1000u));
        }
    }
    panel_true_colour(index, rgb, w);
    if (getenv("SYND_RENDER_TEST") != NULL) {
        render_test(rgb, palette);
    } else if (renderer_on()) {
        smooth_city(index, palette, rgb);
    } else {
        company_hats(index, palette, rgb, w);
    }
    draw_drops(rgb, w);
    draw_rain(rgb, w);
    if (g_paused && !g_menu) {
        if (!g_font_loaded) load_menu_font();
        menu_text_scaled(rgb, w, (VIEW_LEFT + w) / 2 - text_width_scaled("PAUSED", 3) / 2, VIEW_TOP + 14, "PAUSED",
                         MENU_BRIGHT, 3);
    }
    if (g_editor && renderer_on()) light_editor(rgb, w);
    if (g_cells && renderer_on()) cell_labels(rgb, w);
    if ((g_debug_info || host_time_us() < g_debug_until) && renderer_on()) {
        debug_info(rgb, w);
        if (g_debug_shot > 0 && --g_debug_shot == 0) host_screenshot();
    }
    if (g_menu_key == 0xFFFFu) { /* Escape: the menu opens */
        g_menu_key = 0;
        g_menu = 1;
        g_menu_sel = 0;
        canvas_mouse(&g_menu_mx, &g_menu_my);
    }
    solid_selected_boxes(index, palette, rgb, w);
    draw_scanner_extras(rgb, w);
    draw_drive_ends(rgb, w);
    draw_walk_ends(rgb, w);
    if (g_marker_us == 0 || host_time_us() - g_marker_us >= MARKER_US) {
        g_marker_us = 0;
        if (g_menu) {
        mission_menu(rgb, w);
        draw_pointer(rgb, palette); /* over the menu */
    }
        return render_gpu_changed;
    }
    age = host_time_us() - g_marker_us;
    world_to_frame(g_marker[0], g_marker[1], g_marker[2], &fx, &fy);
    hw = 6 + (int)(22 * (MARKER_US - age) / MARKER_US);
    alpha = (int)(255 * (MARKER_US - age) / MARKER_US); /* it fades out */
    diamond(rgb, w, fx, fy, hw, 4, MARKER_COLOUR, alpha);
    diamond(rgb, w, fx, fy, 4, 0, MARKER_COLOUR, alpha);
    if (g_menu) {
        mission_menu(rgb, w);
        draw_pointer(rgb, palette); /* over the menu */
    }
    return render_gpu_changed;
}

/* a new move order of an agent of the squad: the marker goes there */
/* ---- routes: a move order the game's straight walk would not do well (another level, a wall between, or close to
 * one on the way) is walked as a route found over the map's floors (path.c).  The agent is steered along it: at each
 * tick sent to a point ROUTE_AHEAD further on along the route than it is (round corners in a curve, never back),
 * but not past stairs before it reaches them ---- */
#define ROUTE_MAX 64
#define ROUTE_AHEAD 384  /* world units ahead along the route (a tile is 256) */
#define ROUTE_NEAR 96    /* this near a point to be reached, the agent goes on past it */
#define ROUTE_STUCK 30   /* ticks without getting on along the route: a new route from there ... */
#define ROUTE_RETRIES 3  /* ... this many times, then the player's order as the game had it */
static struct {
    PathPoint pt[ROUTE_MAX];
    int n, i;       /* the points, the one being walked to */
    int32_t sx, sy; /* where it started */
    int32_t best;   /* the least of the route left so far */
    int stuck;
    int retries;    /* the new routes it was given on the way */
} g_route[NB_ROUTES];
static int g_types_loaded;
static volatile int g_routes_on = 1; /* game_set_routes; SYND_ROUTES=off: the game's straight walks only */

void game_set_routes(int on)
{
    g_routes_on = on != 0;
}

void game_set_hd(int on)
{
    render_set_hd(on);
}

void game_set_cells(int on)
{
    g_cells = on != 0;
}

void game_set_debug_info(int on)
{
    g_debug_info = on != 0;
}

void game_set_shadows(int on)
{
    render_shadows = on != 0;
}

/* a file of the running game's DATA folder, unpacked when it is packed (rnc.c): its bytes (malloc'd, *size of
 * them), or NULL */
static uint8_t *load_data(const char *name, size_t *size)
{
    char path[1200];
    uint8_t *raw = NULL, *out;
    size_t n = 0, cap = 0, got;
    VFile *f;
    snprintf(path, sizeof path, "%s/%s/DATA/%s", rt_game_dir, g_addrs->ar ? "DATADISK" : "SYNDICAT", name);
    f = vfs_open(path, "rb");
    if (f == NULL) return NULL;
    for (;;) {
        uint8_t *r;
        if (n == cap) {
            cap = cap ? cap * 2 : 65536;
            r = (uint8_t *)realloc(raw, cap);
            if (r == NULL) break;
            raw = r;
        }
        got = vfs_read(f, raw + n, cap - n);
        if (got == 0) break;
        n += got;
    }
    vfs_close(f);
    if (raw == NULL) return NULL;
    if (rnc_size(raw, n) == 0) {
        *size = n;
        return raw;
    }
    out = (uint8_t *)malloc(rnc_size(raw, n));
    *size = out != NULL ? rnc_unpack(raw, n, out, rnc_size(raw, n)) : 0;
    free(raw);
    if (*size == 0) {
        free(out);
        return NULL;
    }
    return out;
}

/* the tile types: COL01.DAT of the running game */
static void load_tile_types(void)
{
    size_t n;
    uint8_t *types = load_data("COL01.DAT", &n);
    g_types_loaded = 1;
    if (types != NULL && n >= 256) {
        path_set_types(types);
        render_set_tile_types(types);
    }
    free(types);
}

#define PED_WALK 0x19u  /* 2: walking to PED_TARGET, 0: there (it no longer walks when PED_TARGET changes) */
#define PED_WALK2 0x58u /* set with it by the game's move order */

/* a new order of the player's for the agent in `slot`, to tx, ty, tz: walked as a route if it needs one */
static double dist(int32_t ax, int32_t ay, int32_t bx, int32_t by)
{
    return sqrt((double)(bx - ax) * (bx - ax) + (double)(by - ay) * (by - ay));
}

/* dead or dying: a person shot has its health below 0 from that tick on, its state 0x11 or another only later;
 * nothing of this program's may set it walking again */
static int ped_dead(uint32_t ped)
{
    return (int16_t)RD16(ped + PED_HEALTH) < 0 || M[ped + PED_STATE] == 0x11u;
}

static void send_to(int slot, uint32_t ped, int32_t x, int32_t y, int32_t z)
{
    /* walking again if it stopped: an agent that got to a point of the route (the foot of stairs: such points are
     * walked to exactly) is "there" for the game, which then pays no heed to a new target; set as the game's own
     * move order does (0x415c2d) */
    if (ped_dead(ped)) return;
    if (M[ped + PED_WALK] == 0) {
        M[ped + PED_WALK] = 2;
        M[ped + PED_WALK2] = 2;
    }
    WR16(ped + PED_TARGET, (uint16_t)x);
    WR16(ped + PED_TARGET + 2u, (uint16_t)y);
    WR16(ped + PED_TARGET + 4u, (uint16_t)z);
    g_last_target[slot][0] = (uint16_t)x;
    g_last_target[slot][1] = (uint16_t)y;
}

static void route_order(int slot, uint32_t ped, int32_t tx, int32_t ty, int32_t tz)
{
    g_route[slot].n = g_route[slot].i = 0;
    if (!g_types_loaded) load_tile_types();
    g_route[slot].sx = (int16_t)RD16(ped + PED_X);
    g_route[slot].sy = (int16_t)RD16(ped + PED_Y);
    g_route[slot].n = path_route(g_route[slot].sx, g_route[slot].sy, (int16_t)RD16(ped + PED_Z), tx, ty, tz,
                                 g_route[slot].pt, ROUTE_MAX);
    g_route[slot].best = 0x7FFFFFFF;
    g_route[slot].stuck = 0;
    if (g_route[slot].n > 0 && slot < 4) rt_log("route: agent %d, %d points", slot + 1, g_route[slot].n);
}




/* the agent in `slot` on a route sent on along it (at each tick, and at once when the route is made) */
static void follow_route(int slot, uint32_t ped)
{
    int32_t x = (int16_t)RD16(ped + PED_X), y = (int16_t)RD16(ped + PED_Y), ax, ay, left;
    int n = g_route[slot].n, k;
    const PathPoint *pt = g_route[slot].pt;
    double along, d;
    if (n == 0) return;
    /* (an enemy hunting: the game's own orders would walk it straight into what is in the way, so they are
     * written over while it is steered) */
    if (!PED_ON_MAP(ped) || ped_dead(ped) || (slot < 4 && (RD16(ped + PED_TARGET) != g_last_target[slot][0] ||
                                          RD16(ped + PED_TARGET + 2u) != g_last_target[slot][1]))) {
        g_route[slot].n = 0; /* another order, gone or dead */
        return;
    }
    /* on past the points it is beyond: near them, or (not to be reached) past them along the route */
    for (;;) {
        k = g_route[slot].i;
        if (k >= n - 1) break;
        ax = k == 0 ? g_route[slot].sx : pt[k - 1].x;
        ay = k == 0 ? g_route[slot].sy : pt[k - 1].y;
        d = dist(ax, ay, pt[k].x, pt[k].y);
        /* (a corner cut short is passed once the next point can be walked to straight from here: else the point
         * ROUTE_AHEAD on, measured back through that corner, comes nearer as the agent goes on, until it is "there"
         * for the game and stops) */
        if (dist(x, y, pt[k].x, pt[k].y) < ROUTE_NEAR ||
            (!pt[k].hard && d > 0 && ((x - ax) * (double)(pt[k].x - ax) + (y - ay) * (double)(pt[k].y - ay)) / d >= d) ||
            (!pt[k].hard && path_clear(x, y, (int16_t)RD16(ped + PED_Z), pt[k + 1].x, pt[k + 1].y)))
            g_route[slot].i++;
        else
            break;
    }
    k = g_route[slot].i;
    /* the route left: to the point being walked to, then from point to point */
    along = dist(x, y, pt[k].x, pt[k].y);
    for (left = (int32_t)along; k + 1 < n; k++) left += (int32_t)dist(pt[k].x, pt[k].y, pt[k + 1].x, pt[k + 1].y);
    if (left < g_route[slot].best - 8) {
        g_route[slot].best = left;
        g_route[slot].stuck = 0;
    } else if (++g_route[slot].stuck > ROUTE_STUCK) {
        PathPoint goal = pt[n - 1];
        int retries = g_route[slot].retries;
        if (retries < ROUTE_RETRIES) {
            route_order(slot, ped, goal.x, goal.y, goal.z);
            g_route[slot].retries = retries + 1;
            if (g_route[slot].n > 0) return;
        }
        /* the player's order as the game had it */
        g_route[slot].n = 0;
        send_to(slot, ped, goal.x, goal.y, goal.z);
        return;
    }
    /* ROUTE_AHEAD on from where it is along the route, not past a point to be reached */
    k = g_route[slot].i;
    {
        int32_t px = x, py = y;
        double ahead = ROUTE_AHEAD;
        for (;;) {
            double seg = dist(px, py, pt[k].x, pt[k].y);
            if (seg >= ahead || pt[k].hard || k == n - 1) {
                double f = seg > ahead ? ahead / seg : 1.0;
                send_to(slot, ped, px + (int32_t)((pt[k].x - px) * f), py + (int32_t)((pt[k].y - py) * f), pt[k].z);
                break;
            }
            ahead -= seg;
            px = pt[k].x;
            py = pt[k].y;
            k++;
        }
    }
    if (g_route[slot].i == n - 1 && dist(x, y, pt[n - 1].x, pt[n - 1].y) < ROUTE_AHEAD) {
        /* the end in sight: the game walks it there */
        send_to(slot, ped, pt[n - 1].x, pt[n - 1].y, pt[n - 1].z);
        g_route[slot].n = 0;
    }
}

/* at each tick: each agent on a route sent on along it */
static void follow_routes(uint32_t company)
{
    int slot;
    for (slot = 0; slot < 4; slot++)
        follow_route(slot, g_addrs->peds + (M[company + COMPANY_SQUAD] + (uint32_t)slot) * PED_SIZE);
}

/* ---- the squad's cars: an order to an agent in a car (its driver or one with it) drives the car on a route over
 * the lanes (drive.c), to the lane nearest the point clicked.  While it does, the game's driving of that car
 * (drive_car) is done here instead: on the lanes' lines as on rails, round the corners where they meet, faster on
 * the straight, slower into the corners and to a stop at its end.  The cars of everyone else (and the squad's cars
 * without such a route) are left to the game ---- */
#define PED_VEHICLE 0x2cu    /* (16 bits) the car it is in (the level data's things numbered from peds - 2) */
#define PED_SPEED 0x54u      /* a driver's: (8 bits) its car's speed; +0x55 its top speed */
#define PED_LAST_PLACE 0x34u /* (16 bits x, y) a driver's: where its car was put last */
#define IN_CAR 5u            /* PED_LOCATION in a car */
#define CARS_OFFSET 0x5c00u  /* the cars in the level data: after the people */
#define CAR_SIZE 0x2au
#define CAR_HEADING 0x1au    /* (8 bits) 0 +y, 64 +x, 128 -y, 192 -x */
#define CAR_DRIVER 0x1cu     /* (16 bits) its driver, numbered as PED_VEHICLE */
#define NB_CARS 64
#define CAR_ROUTE_MAX 96
#define CAR_ACCEL 4     /* speed gained in a tick (the game's) */
#define CAR_BRAKE 10    /* lost */
#define CAR_PLAN_BRAKE 8 /* (a little less, braking in time) */
#define CAR_CORNER 34   /* the speed it turns a corner at */
#define CAR_BRAKE_AHEAD 1200 /* the corners this far ahead along the route slow it down */
#define CAR_CREEP 10    /* it does not go slower than this until it is there */
#define THING(off) (g_addrs->peds - 2u + (uint32_t)(off))
#define IS_IN_CAR(p) ((M[(p) + PED_LOCATION] & ~8u) == IN_CAR)
static struct {
    PathPoint pt[CAR_ROUTE_MAX];
    int n, i;         /* its corners and end, the one it runs to */
    uint32_t ordered; /* the tick of its order (several agents in it are given the same) */
} g_drive[NB_CARS];
static uint32_t g_order_tick;

static uint32_t car_of(uint32_t ped)
{
    return THING(RD16(ped + PED_VEHICLE));
}

static int car_index(uint32_t car)
{
    uint32_t base = g_addrs->peds + CARS_OFFSET;
    if (car < base || (car - base) % CAR_SIZE != 0 || (car - base) / CAR_SIZE >= NB_CARS) return -1;
    return (int)((car - base) / CAR_SIZE);
}

/* the slot in the player's squad of the agent `ped`, -1 if it is not one */
static int squad_slot(uint32_t ped)
{
    uint32_t company = g_addrs->companies + (uint32_t)(int16_t)RD16(g_addrs->player) * g_addrs->company_size;
    uint32_t first = g_addrs->peds + M[company + COMPANY_SQUAD] * PED_SIZE;
    if (ped < first || (ped - first) % PED_SIZE != 0 || (ped - first) / PED_SIZE >= 4) return -1;
    return (int)((ped - first) / PED_SIZE);
}

static double dist(int32_t ax, int32_t ay, int32_t bx, int32_t by);

/* the driver of `car` sent to x, y (the route's end): the game's own driving heads there too */
static void set_driver_target(uint32_t driver, int32_t x, int32_t y, int32_t z)
{
    int slot = squad_slot(driver);
    WR16(driver + PED_TARGET, (uint16_t)x);
    WR16(driver + PED_TARGET + 2u, (uint16_t)y);
    WR16(driver + PED_TARGET + 4u, (uint16_t)z);
    if (slot >= 0) {
        g_last_target[slot][0] = (uint16_t)x;
        g_last_target[slot][1] = (uint16_t)y;
    }
}

/* an order to the agent `ped`, in a car, to tx, ty: a route for the car when the squad drives it */
static void car_order(uint32_t ped, int32_t tx, int32_t ty)
{
    uint32_t car = car_of(ped), driver;
    int ci = car_index(car), n;
    int32_t x, y, z;
    if (ci < 0) return;
    driver = THING(RD16(car + CAR_DRIVER));
    if (squad_slot(driver) < 0 || !IS_IN_CAR(driver)) return; /* not the squad's to drive */
    if (g_drive[ci].ordered == g_order_tick && g_drive[ci].n > 0) return;
    x = (int16_t)RD16(car + PED_X);
    y = (int16_t)RD16(car + PED_Y);
    z = (int16_t)RD16(car + PED_Z);
    /* the point clicked on the level of the car (the game's target for each agent is beside it, the squad spread) */
    if (g_view_on) render_unproject(g_click_sx, g_click_sy, z, &tx, &ty);
    if (!g_types_loaded) load_tile_types();
    n = drive_route(x, y, z, M[car + CAR_HEADING], tx, ty, g_drive[ci].pt, CAR_ROUTE_MAX);
    g_drive[ci].n = n;
    g_drive[ci].i = 0;
    g_drive[ci].ordered = g_order_tick;
    if (n == 0) return; /* not on a road, or no lane there: the game's driving */
    rt_log("drive: car %d, %d points, to %d %d", ci, n, g_drive[ci].pt[n - 1].x, g_drive[ci].pt[n - 1].y);
    set_driver_target(driver, g_drive[ci].pt[n - 1].x, g_drive[ci].pt[n - 1].y, z);
    g_marker[0] = g_drive[ci].pt[n - 1].x;
    g_marker[1] = g_drive[ci].pt[n - 1].y;
    g_marker[2] = z;
    g_marker_us = host_time_us();
}

/* what drive_car's look ahead does (0x426a50 in Syndicate), on the route: 1, 2 and 3 tiles ahead, at the car's
 * height, the first person or car there (thing_ahead).  A car 1 tile ahead stops this one; further on, this one
 * goes no faster than its driver less 8 (stops when it has none).  A person the same, unless the driver walks
 * through people (+0x1c bit 1: the squad's agents do).  Returns the speed it may go, -1 for any */
#define AHEAD_STEPS 3
#define AHEAD_SLOWER 8
#define AHEAD_PERSON 16
#define DRIVER_IGNORES_PEOPLE 2u
#define THING_KIND 0x18u /* (8 bits) 1 a person, 2 a car */
#define THING_CAR 2u
static int car_blocked(int ci, uint32_t driver, uint32_t car, int32_t x, int32_t y, int32_t z, int s)
{
    const PathPoint *pt = g_drive[ci].pt;
    int n = g_drive[ci].n, k = g_drive[ci].i, step;
    double ahead = 0, want = 256;
    for (step = 0; step < AHEAD_STEPS; step++, want += 256) {
        uint32_t thing;
        /* the point `want` along the route (its end if it is nearer) */
        int32_t px = x, py = y;
        while (k < n) {
            double d = dist(px, py, pt[k].x, pt[k].y);
            if (ahead + d >= want) {
                double f = (want - ahead) / d;
                px += (int32_t)floor((pt[k].x - px) * f + 0.5);
                py += (int32_t)floor((pt[k].y - py) * f + 0.5);
                ahead = want;
                break;
            }
            ahead += d;
            px = pt[k].x;
            py = pt[k].y;
            k++;
        }
        x = px;
        y = py;
        WR16(g_addrs->ahead_place, (uint16_t)z);
        WR16(g_addrs->ahead_place + 2u, (uint16_t)y);
        WR16(g_addrs->ahead_place + 4u, (uint16_t)x);
        thing = guest_call(g_addrs->thing_ahead, NULL, 0);
        if (thing != 0 && thing != car && thing != driver) {
            if (M[thing + THING_KIND] == THING_CAR) {
                uint16_t other = RD16(thing + CAR_DRIVER);
                int v;
                if (step == 0 || other == 0) return 0;
                v = M[THING(other) + PED_SPEED];
                return v <= AHEAD_SLOWER ? 0 : v - AHEAD_SLOWER;
            }
            if (!(M[driver + 0x1cu] & DRIVER_IGNORES_PEOPLE))
                return step == 0 ? 0 : (s <= AHEAD_PERSON ? 0 : s - AHEAD_PERSON);
        }
        if (k >= n) break; /* the route's end */
    }
    return -1;
}

/* the car `ci` driven on along its route for a tick, as the game's driving does it (the speed in its driver, the
 * place set by set_place): on its lanes' lines as on rails, round the corners where they meet, facing the way it
 * runs */
static void drive_on(int ci, uint32_t driver, uint32_t car)
{
    const PathPoint *pt = g_drive[ci].pt;
    int n = g_drive[ci].n, k, h = M[car + CAR_HEADING], s = M[driver + PED_SPEED], top = M[driver + PED_SPEED + 1u];
    int32_t x = (int16_t)RD16(car + PED_X), y = (int16_t)RD16(car + PED_Y), z = (int16_t)RD16(car + PED_Z);
    double left, along, go;
    int want;
    uint32_t args[4];
    if (top == 0) top = 100;
    /* fast on the straight, down to CAR_CORNER by the corners ahead and to a stop at the end */
    k = g_drive[ci].i;
    left = dist(x, y, pt[k].x, pt[k].y);
    want = top;
    for (along = left; k + 1 < n; k++) {
        if (along < CAR_BRAKE_AHEAD) {
            int v = (int)sqrt((double)CAR_CORNER * CAR_CORNER + 2.0 * CAR_PLAN_BRAKE * along);
            if (want > v) want = v;
        }
        along += dist(pt[k].x, pt[k].y, pt[k + 1].x, pt[k + 1].y);
    }
    left = along;
    if (want > (int)sqrt(2.0 * CAR_PLAN_BRAKE * left)) want = (int)sqrt(2.0 * CAR_PLAN_BRAKE * left);
    if (want < CAR_CREEP) want = CAR_CREEP;
    s = s < want ? (s + CAR_ACCEL > want ? want : s + CAR_ACCEL) : (s - CAR_BRAKE < want ? want : s - CAR_BRAKE);
    /* something in the way (the game's rule): as slow as it says, at once */
    {
        int v = car_blocked(ci, driver, car, x, y, z, s);
        if (v >= 0 && s > v) s = v;
    }
    /* `s` on along the route */
    for (go = s; go > 0;) {
        double d = dist(x, y, pt[g_drive[ci].i].x, pt[g_drive[ci].i].y);
        int32_t dx = pt[g_drive[ci].i].x - x, dy = pt[g_drive[ci].i].y - y;
        if (d > 0) h = abs(dx) > abs(dy) ? (dx > 0 ? 64 : 192) : (dy > 0 ? 0 : 128);
        if (d > go) {
            x += (int32_t)floor(dx * go / d + 0.5);
            y += (int32_t)floor(dy * go / d + 0.5);
            break;
        }
        x = pt[g_drive[ci].i].x;
        y = pt[g_drive[ci].i].y;
        go -= d;
        if (g_drive[ci].i == n - 1) {
            /* there */
            s = 0;
            g_drive[ci].n = 0;
            break;
        }
        g_drive[ci].i++;
    }
    M[car + CAR_HEADING] = (uint8_t)h;
    M[driver + PED_SPEED] = (uint8_t)s;
    WR16(driver + PED_LAST_PLACE, (uint16_t)x);
    WR16(driver + PED_LAST_PLACE + 2u, (uint16_t)y);
    if (g_drive[ci].n == 0) {
        /* stopped: the driver no longer driving (as the game's driving does it there) */
        args[0] = driver;
        guest_call(g_addrs->driver_state, args, 1);
    }
    args[0] = car;
    args[1] = (uint32_t)x;
    args[2] = (uint32_t)y;
    args[3] = (uint32_t)z;
    guest_call(g_addrs->set_place, args, 4);
    WR16(g_addrs->car_place, (uint16_t)x);
    WR16(g_addrs->car_place + 2u, (uint16_t)y);
    WR16(g_addrs->car_place + 4u, (uint16_t)z);
    if (g_drive[ci].n == 0) set_driver_target(driver, x, y, z); /* stopped: the game's driving stays */
}

/* the game drives a car on for a tick: done here when the squad drives it on a route */
static int on_drive_car(uint32_t addr)
{
    uint32_t driver = RD32(R.esp + 4u), car = RD32(R.esp + 8u);
    int ci = car_index(car), n;
    (void)addr;
    if (ci < 0 || (n = g_drive[ci].n) == 0) return 0;
    if (squad_slot(driver) < 0 || THING(RD16(car + CAR_DRIVER)) != driver ||
        RD16(driver + PED_TARGET) != (uint16_t)g_drive[ci].pt[n - 1].x ||
        RD16(driver + PED_TARGET + 2u) != (uint16_t)g_drive[ci].pt[n - 1].y) {
        g_drive[ci].n = 0; /* another driver, or another order */
        return 0;
    }
    drive_on(ci, driver, car);
    R.esp += 4u; /* the function's ret */
    return 1;
}

/* the agent `ped` (in `slot` of the squad) in a car: its number goes over the car (the renderer's id for it, how
 * far to the side among the squad in it); 0 when it is not in one */
/* the height an agent of the squad is at: its car's when it is in one, -1 when it is not on the map */
static int squad_z(uint32_t ped)
{
    if (IS_IN_CAR(ped)) return car_index(car_of(ped)) >= 0 ? (int16_t)RD16(car_of(ped) + PED_Z) : -1;
    return PED_ON_MAP(ped) ? (int16_t)RD16(ped + PED_Z) : -1;
}

static int car_label(uint32_t ped, int slot, int *id, int *dx)
{
    uint32_t company = g_addrs->companies + (uint32_t)(int16_t)RD16(g_addrs->player) * g_addrs->company_size;
    uint32_t car;
    int ci, k, n = 0, at = 0;
    if (!IS_IN_CAR(ped) || (M[ped + PED_GONE] & 1u) || (int16_t)RD16(ped + PED_HEALTH) <= 0) return 0;
    car = car_of(ped);
    if ((ci = car_index(car)) < 0) return 0;
    for (k = 0; k < 4; k++) {
        uint32_t p = g_addrs->peds + (M[company + COMPANY_SQUAD] + (uint32_t)k) * PED_SIZE;
        if (!IS_IN_CAR(p) || car_of(p) != car || (M[p + PED_GONE] & 1u) || (int16_t)RD16(p + PED_HEALTH) <= 0) continue;
        if (k == slot) at = n;
        n++;
    }
    *id = RENDER_CAR_ID(ci);
    *dx = (2 * at - (n - 1)) * CAR_LABEL_GAP / 2;
    return 1;
}

/* ---- where each agent of the squad sent walking goes: the tile it stops on (its route's end, else its target)
 * outlined on its floor until it gets there (as a car's end), so that the player sees where it will be, not where
 * the click was ---- */
#define WALK_END_NEAR 96          /* world units from the tile's middle: there */
#define WALK_END_STILL_US 1500000u /* not moving this long: stopped short (blocked) */
#define WALK_END_MAX_US 30000000u
static struct {
    int on;
    int32_t cx, cy, z;   /* the tile (map cell) and its floor's height */
    int32_t lx, ly;      /* where the agent was last seen, and since when there */
    uint64_t still_us, since_us;
} g_walk_end[4];

/* the tile agent `slot` now walks to (after its order and its route are made): the marker's flash there too */
static void walk_end_set(int slot, uint32_t ped)
{
    int32_t x, y, z;
    if (g_route[slot].n > 0) {
        const PathPoint *e = &g_route[slot].pt[g_route[slot].n - 1];
        x = e->x, y = e->y, z = e->z;
    } else {
        x = (int16_t)RD16(ped + PED_TARGET);
        y = (int16_t)RD16(ped + PED_TARGET + 2u);
        z = (int16_t)RD16(ped + PED_TARGET + 4u);
    }
    if (x < 0 || y < 0) return;
    g_walk_end[slot].on = 1;
    g_walk_end[slot].cx = x >> 8;
    g_walk_end[slot].cy = y >> 8;
    g_walk_end[slot].z = z;
    g_walk_end[slot].lx = (int16_t)RD16(ped + PED_X);
    g_walk_end[slot].ly = (int16_t)RD16(ped + PED_Y);
    g_walk_end[slot].still_us = g_walk_end[slot].since_us = host_time_us();
    g_marker[0] = g_walk_end[slot].cx * 256 + 128; /* (the order's flash: on that tile's middle) */
    g_marker[1] = g_walk_end[slot].cy * 256 + 128;
    g_marker[2] = z;
}

/* a line from x0, y0 to x1, y1, 2 pixels thick */
static void line2(uint32_t *rgb, int w, int x0, int y0, int x1, int y1, uint32_t c, int alpha)
{
    int dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy, guard = 0;
    for (;;) {
        plot(rgb, w, x0, y0, c, alpha);
        plot(rgb, w, x0, y0 + 1, c, alpha);
        int e2 = 2 * err;
        if ((x0 == x1 && y0 == y1) || ++guard > 4000) break;
        if (e2 >= dy) err += dy, x0 += sx;
        if (e2 <= dx) err += dx, y0 += sy;
    }
}

static void draw_walk_ends(uint32_t *rgb, int w)
{
    uint32_t company = g_addrs->companies + (uint32_t)(int16_t)RD16(g_addrs->player) * g_addrs->company_size;
    uint64_t now = host_time_us();
    int slot;
    for (slot = 0; slot < 4; slot++) {
        uint32_t ped = g_addrs->peds + (M[company + COMPANY_SQUAD] + (uint32_t)slot) * PED_SIZE;
        int32_t x = (int16_t)RD16(ped + PED_X), y = (int16_t)RD16(ped + PED_Y), mx, my, z;
        int c[4][2], k, alpha;
        double d;
        if (!g_walk_end[slot].on) continue;
        mx = g_walk_end[slot].cx * 256 + 128;
        my = g_walk_end[slot].cy * 256 + 128;
        if (x != g_walk_end[slot].lx || y != g_walk_end[slot].ly) {
            g_walk_end[slot].lx = x, g_walk_end[slot].ly = y;
            g_walk_end[slot].still_us = now;
        }
        d = sqrt((double)(x - mx) * (x - mx) + (double)(y - my) * (y - my));
        if (d < WALK_END_NEAR || IS_IN_CAR(ped) || !PED_ON_MAP(ped) || (int16_t)RD16(ped + PED_HEALTH) <= 0 ||
            now - g_walk_end[slot].still_us > WALK_END_STILL_US || now - g_walk_end[slot].since_us > WALK_END_MAX_US) {
            g_walk_end[slot].on = 0;
            continue;
        }
        /* the tile's four corners on its floor, a little inside it */
        z = g_walk_end[slot].z;
        world_to_frame(mx - 112, my - 112, z, &c[0][0], &c[0][1]);
        world_to_frame(mx + 112, my - 112, z, &c[1][0], &c[1][1]);
        world_to_frame(mx + 112, my + 112, z, &c[2][0], &c[2][1]);
        world_to_frame(mx - 112, my + 112, z, &c[3][0], &c[3][1]);
        alpha = 150 + (int)(70.0 * (0.5 + 0.5 * sin((double)(now % 1000000u) / 1e6 * 6.2832))); /* a slow pulse */
        for (k = 0; k < 4; k++) line2(rgb, w, c[k][0], c[k][1], c[(k + 1) % 4][0], c[(k + 1) % 4][1], MARKER_COLOUR, alpha);
    }
}

/* where the cars on a route stop: a marker there until they do */
static void draw_drive_ends(uint32_t *rgb, int w)
{
    int ci, fx, fy;
    for (ci = 0; ci < NB_CARS; ci++) {
        const PathPoint *e;
        if (g_drive[ci].n == 0) continue;
        {
            /* not when its driver is no longer in it (out, or dead) */
            uint32_t car = g_addrs->peds + CARS_OFFSET + (uint32_t)ci * CAR_SIZE, driver = THING(RD16(car + CAR_DRIVER));
            if (squad_slot(driver) < 0 || !IS_IN_CAR(driver) || (int16_t)RD16(driver + PED_HEALTH) <= 0) {
                g_drive[ci].n = 0;
                continue;
            }
        }
        e = &g_drive[ci].pt[g_drive[ci].n - 1];
        world_to_frame(e->x, e->y, e->z, &fx, &fy);
        diamond(rgb, w, fx, fy, 7, 3, MARKER_COLOUR, 220);
        diamond(rgb, w, fx, fy, 3, 0, MARKER_COLOUR, 220);
    }
}

/* ---- smart enemies (an option, on at first): the other companies' agents that the game has going after one of the
 * squad come for it round walls and up stairs.  The game walks them in straight lines, which what is in the way
 * stops.  Here one whose PED_QUARRY is an agent of the squad, without a clear line to it from HUNT_SIGHT, is steered
 * along a route to it (as the squad is); once close with a clear line it is left to the game again, which does the
 * fighting.  The others (on their way somewhere else) go as the game has them. ---- */
#define PED_QUARRY 0x2cu /* (16 bits, on foot) the thing the game has it going after (numbered as PED_LAST_ENEMY) */
#define HUNT_SIGHT (6 * 256)
#define HUNT_EVERY 16 /* ticks between an enemy's new routes (each on its own tick) */
#define HUNT_STILL 24  /* ticks steered without moving: given up ... */
#define HUNT_REST 480  /* ... for this long */

static volatile int g_smart_enemies = 1; /* game_set_smart_enemies; SYND_SMART_ENEMIES=on|off */

void game_set_smart_enemies(int on)
{
    g_smart_enemies = on != 0;
}

static int smart_enemies(void)
{
    const char *e = getenv("SYND_SMART_ENEMIES");
    return e != NULL ? strcmp(e, "on") == 0 : g_smart_enemies;
}

static void hunt_squad(void)
{
    static uint32_t tick;
    static int hunting;
    static int32_t was_x[64], was_y[64]; /* where each was a tick before */
    static int still[64];                /* ticks it has been steered without moving */
    static uint32_t rest[64];            /* not steered again before this tick */
    static uint8_t had[64][8];           /* its walk (2 bytes) and target (6) as the game had them */
    int i, k, me = player_index();
    uint32_t company = g_addrs->companies + (uint32_t)me * g_addrs->company_size;
    tick++;
    if (!smart_enemies()) return;
    if (!g_types_loaded) load_tile_types();
    for (i = 0; i < 64; i++) {
        int slot = 4 + i, best_slot = -1;
        uint32_t ped = g_addrs->peds + (uint32_t)i * PED_SIZE;
        int32_t x, y, z, tx = 0, ty = 0, tz = 0;
        double best = 0;
        if (i / AGENTS_A_COMPANY == me || PED_KIND(ped) != 2 || !PED_ON_MAP(ped) || ped_dead(ped) ||
            RD16(ped + PED_PERSUADER) != 0) {
            g_route[slot].n = 0;
            continue;
        }
        x = (int16_t)RD16(ped + PED_X);
        y = (int16_t)RD16(ped + PED_Y);
        z = (int16_t)RD16(ped + PED_Z);
        for (k = 0; k < 4; k++) {
            uint32_t q = g_addrs->peds + (M[company + COMPANY_SQUAD] + (uint32_t)k) * PED_SIZE;
            if (!PED_ON_MAP(q) || ped_dead(q) ||
                RD16(ped + PED_QUARRY) != (uint16_t)(q - g_addrs->peds + 2u))
                continue;
            best_slot = k;
            tx = (int16_t)RD16(q + PED_X);
            ty = (int16_t)RD16(q + PED_Y);
            tz = (int16_t)RD16(q + PED_Z);
            best = dist(x, y, tx, ty);
        }
        if (best_slot < 0 || (best < HUNT_SIGHT && z == tz && path_clear(x, y, z, tx, ty))) {
            /* not after the squad, or in sight: not steered (it stops where the last step was to, a few tiles on at
             * most) */
            g_route[slot].n = 0;
            continue;
        }
        /* steered but not moving (not every walk of the game's takes a new target): given back to it as it was,
         * and left alone for a while */
        still[i] = g_route[slot].n > 0 && abs(x - was_x[i]) + abs(y - was_y[i]) < 4 ? still[i] + 1 : 0;
        was_x[i] = x;
        was_y[i] = y;
        if (still[i] > HUNT_STILL) {
            if (M[ped + PED_WALK] == 2 && had[i][0] == 0) { /* (the walk send_to started) */
                M[ped + PED_WALK] = had[i][0];
                M[ped + PED_WALK2] = had[i][1];
            }
            memcpy(&M[ped + PED_TARGET], &had[i][2], 6);
            g_route[slot].n = 0;
            still[i] = 0;
            rest[i] = tick + HUNT_REST;
        }
        if (tick < rest[i]) continue;
        if ((tick + (uint32_t)i) % HUNT_EVERY == 0) {
            if (g_route[slot].n == 0) {
                had[i][0] = M[ped + PED_WALK];
                had[i][1] = M[ped + PED_WALK2];
                memcpy(&had[i][2], &M[ped + PED_TARGET], 6);
            }
            g_route[slot].retries = ROUTE_RETRIES; /* a new route comes soon enough */
            route_order(slot, ped, tx, ty, tz);
            if (g_route[slot].n == 0) {
                /* a straight walk does it (or there is no way: then no order) */
                if (z != tz || !path_clear(x, y, z, tx, ty)) continue;
                send_to(slot, ped, tx, ty, tz);
            } else {
                g_last_target[slot][0] = RD16(ped + PED_TARGET);
                g_last_target[slot][1] = RD16(ped + PED_TARGET + 2u);
            }
            if (!hunting) rt_log("smart enemies: agent %d comes for the squad", i);
            hunting = 1;
        }
        follow_route(slot, ped);
    }
}

static void watch_move_orders(void)
{
    uint32_t company = g_addrs->companies + (uint32_t)(int16_t)RD16(g_addrs->player) * g_addrs->company_size;
    int slot;
    if (!g_paused) follow_routes(company);
    g_order_tick++;
    for (slot = 0; slot < 4; slot++) {
        uint32_t ped = g_addrs->peds + (M[company + COMPANY_SQUAD] + (uint32_t)slot) * PED_SIZE;
        uint16_t tx = RD16(ped + PED_TARGET), ty = RD16(ped + PED_TARGET + 2u);
        if ((tx != g_last_target[slot][0] || ty != g_last_target[slot][1]) && (tx || ty) && (M[ped + PED_FLAGS] & 4u) &&
            IS_IN_CAR(ped)) {
            g_last_target[slot][0] = tx;
            g_last_target[slot][1] = ty;
            if (g_routes_on) car_order(ped, (int16_t)tx, (int16_t)ty);
            tx = RD16(ped + PED_TARGET);
            ty = RD16(ped + PED_TARGET + 2u);
        } else if ((tx != g_last_target[slot][0] || ty != g_last_target[slot][1]) && (tx || ty) && (M[ped + PED_FLAGS] & 4u)) {
            g_marker[0] = (int16_t)tx;
            g_marker[1] = (int16_t)ty;
            g_marker[2] = (int16_t)RD16(ped + PED_TARGET + 4u);
            g_marker_us = host_time_us();
            /* B held: the floor of the squad's level seen where the player clicked, through the buildings (as
             * FreeSynd's), when one can walk there */
            if (g_see_inside && g_cut_level >= 1) {
                int32_t fx, fy;
                render_unproject(g_click_sx, g_click_sy, g_cut_level * 128, &fx, &fy);
                if (path_walkable(fx >> 8, fy >> 8, g_cut_level)) {
                    g_marker[0] = (int16_t)fx;
                    g_marker[1] = (int16_t)fy;
                    g_marker[2] = (int16_t)(g_cut_level * 128);
                    WR16(ped + PED_TARGET, (uint16_t)fx);
                    WR16(ped + PED_TARGET + 2u, (uint16_t)fy);
                    WR16(ped + PED_TARGET + 4u, (uint16_t)(g_cut_level * 128));
                }
            }
            if (g_routes_on && g_marker_us != 0) {
                g_route[slot].retries = 0;
                route_order(slot, ped, g_marker[0], g_marker[1], g_marker[2]);
                /* on to the route at once, not a step straight at the click first */
                g_last_target[slot][0] = RD16(ped + PED_TARGET);
                g_last_target[slot][1] = RD16(ped + PED_TARGET + 2u);
                follow_route(slot, ped);
            }
            walk_end_set(slot, ped); /* the marker on the tile it will stop on */
            tx = RD16(ped + PED_TARGET);
            ty = RD16(ped + PED_TARGET + 2u);
        }
        g_last_target[slot][0] = tx;
        g_last_target[slot][1] = ty;
    }
}

/* ---- a steady pace: the mission's ticks on this program's clock ----
 * The game waits in its mission loop (frame_wait) for its timer to count `speed` (7) interrupts since the last
 * tick, but does not wait at all when none came yet: on a fast CPU a tick with no wait follows most ticks that
 * waited, so the ticks come in pairs (~14 ms apart, then ~85 ms).  Syndicate's timer runs at ~72 a second (10 ticks
 * a second as designed, ~20 with the pairs), American Revolt's at 120 (17 a second as designed).  Here each tick
 * starts on a steady clock instead, `speed` PACE_HZ-ths of a second apart, and the game's own wait is then passed
 * at once.  The ticks do the same; only when they come changes.  At 120 (17 a second) an agent without mods walks
 * 15 units a tick, 256 a second, as in FreeSynd; the user found that too fast and chose 84 (12 a second;
 * Syndicate as designed would be 73, 10.4 a second).  SYND_PACE=off: the game's own pace. */
#define PACE_HZ 84u
static uint64_t g_pace_next; /* when the next tick starts */
static uint64_t g_pace_slot; /* when the last one started (0: not paced) */
static uint64_t g_pace_period;

/* ---- the clock of the world map: real time ----
 * On the world map and the screens beside it the game's time of day (frame_wait, called there with MAP_DAY, the
 * units of a day) gains one unit a call, or MAP_DAY / 96, as fast as the calls come: its hours go by in seconds.
 * Here it gains no more than real time does (an hour an hour): what is over that is taken back at the next call.
 * SYND_CLOCK=off: the game's own speed (as in a test's fixed-clock run, unless SYND_CLOCK=on). */
#define MAP_DAY 0xFC0u
#define COMPANY_TIME 4u /* in a company: the time of its day */

static void map_clock(uint32_t day)
{
    static uint64_t from_us;
    static uint32_t from, last, company_at;
    uint32_t company = g_addrs->companies + (uint32_t)(int16_t)RD16(g_addrs->player) * g_addrs->company_size, t, due;
    uint64_t now;
    const char *e = getenv("SYND_CLOCK");
    /* (a test's fixed clock: only when asked for, as each timer reading moves it) */
    if (day != MAP_DAY || (e != NULL ? strcmp(e, "off") == 0 : rt_fixed_clock)) {
        company_at = 0;
        return;
    }
    now = host_time_us(); /* (not read before: on a test's virtual clock each reading moves it) */
    t = RD32(company + COMPANY_TIME);
    due = from + (uint32_t)((now - from_us) * MAP_DAY / 86400000000ull);
    /* start counting again: another game or screen, a new day, a jump, or the game itself the slower */
    if (company_at != company || t < last || t - last > MAP_DAY / 96u || due > t + MAP_DAY / 96u) {
        from = t;
        from_us = now;
    } else if (t > due) {
        t = due;
        WR32(company + COMPANY_TIME, t);
    }
    last = t;
    company_at = company;
}

static int on_frame_wait(uint32_t addr)
{
    if (!in_mission()) {
        revolt_missions();
        map_clock(RD32(R.esp + 4u));
    }
    /* the menu open: the mission waits (the frames go on) */
    while (g_menu && !host_should_quit()) {
        host_sleep_us(2000);
        rt_poll();
    }
    /* the mission's images being made: it waits for them (the frames go on, showing how far it is) */
    while (g_loading && !host_should_quit()) {
        if (host_time_us() - g_loading_us > LOADING_MAX_US) {
            rt_log("mission loading: given up after %u s", LOADING_MAX_US / 1000000u);
            g_loading = 0;
            break;
        }
        host_sleep_us(2000);
        rt_poll();
        g_tick_us = host_time_us(); /* (no tick comes meanwhile: the mission is not taken to be over) */
    }
    /* Abort mission: the game's Escape, held a few ticks (the game looks at the keys held at its ticks) */
    if (g_abort == 1) {
        g_pass_esc = 1;
        rt_key_event(SC_ESC, 1);
    }
    if (g_abort > 0 && ++g_abort > 4) {
        g_abort = 0;
        rt_key_event(SC_ESC, 0);
    }
    uint64_t now = host_time_us(), period;
    int32_t n = (int32_t)RD32(g_addrs->speed);
    const char *e = getenv("SYND_PACE");
    (void)addr;
    g_pace_slot = 0;
    if (!in_mission() || (e != NULL && strcmp(e, "off") == 0)) return 0;
    if (n < 1) n = 1;
    if (n > 12) n = 12;
    period = 1000000u * (uint64_t)n / PACE_HZ;
    /* late (a pause, a slow tick): start again from now, no catching up */
    if (g_pace_next == 0 || now > g_pace_next + period) g_pace_next = now;
    while (now < g_pace_next && !host_should_quit()) {
        rt_wait_until(g_pace_next); /* interrupts, frames and sound go on, each at its time */
        now = host_time_us();
    }
    g_pace_slot = g_pace_next;
    g_pace_period = period;
    g_pace_next += period;
    WR8(g_addrs->wait_count, 0xFFu); /* the game's wait is over */
    return 0;
}

/* the game's own map's tiles: not drawn while the city is this program's (its part of the game's picture is
 * see-through, or drawn over, in every frame: smooth_city); a few ms of the game's work in a tick.  (Not what stands
 * on them: as it draws the people and the cars the game notes where each is on the screen, and a click finds what
 * it is on from that: without it the squad cannot be sent into a car.)  SYND_GAME_MAP=on: drawn. */
static int on_draw_map(uint32_t addr)
{
    (void)addr;
    if (!in_mission() || !renderer_on() || getenv("SYND_RENDER_TEST") != NULL ||
        (getenv("SYND_GAME_MAP") != NULL && strcmp(getenv("SYND_GAME_MAP"), "on") == 0))
        return 0;
    R.esp += 4u; /* ret */
    return 1;
}

static int on_world_tick(uint32_t addr)
{
    (void)addr;
    if (!g_paused || !in_mission()) return 0;
    R.esp += 4u; /* ret */
    return 1;
}

static int on_mission_tick(uint32_t addr)
{
    int slot = g_centre_slot;
    mission_time();
    (void)addr;
    if (!in_mission()) {
        /* a new mission: the targets of the last one are not orders */
        memset(g_last_target, 0, sizeof g_last_target);
        g_marker_us = 0;
        g_paused = 0;
        g_tick_us = host_time_us();
        watch_move_orders();
        g_marker_us = 0;
        memset(g_drops, 0, sizeof g_drops);
        revolt_toughen();
        rain_mission_start();
        watch_hits(1);
        render_reset();
        /* its images made before it starts (on the GPU: the HD pack's, read from the disk as they first came into
         * view, paused the city as it was panned) */
        if (renderer_on() && host_city_gpu() && render_load_mission()) {
            g_loading = 1;
            g_loading_us = host_time_us();
        }
        memset(g_route, 0, sizeof g_route);
        memset(g_drive, 0, sizeof g_drive);
        memset(g_walk_end, 0, sizeof g_walk_end);
        load_tile_types(); /* (they may differ from game to game) */
        if (getenv("SYND_ROUTES") != NULL && strcmp(getenv("SYND_ROUTES"), "off") == 0) g_routes_on = 0;
        g_view_on = 0;
        render_set_view(0, 0, 0);
    }
    g_tick_us = host_time_us();
    if (renderer_on()) {
        sync_camera();
        /* paced: the tick is the one that started on the last slot (the snapshot then has its exact time; it is
         * taken later, after the game's drawing, which takes more or less time) */
        render_tick(g_pace_slot != 0 && g_tick_us - g_pace_slot < 2 * g_pace_period ? g_pace_slot : g_tick_us);
    }
    watch_move_orders();
    if (!g_paused) hunt_squad();
    watch_hits(0);
    if (g_boost) {
        g_boost = 0;
        boost_selected();
    }
    if (slot) {
        g_centre_slot = 0;
        centre_on_agent(slot);
    }
    return 0;
}

/* ==== the scanner =========================================================================================== */
static int on_draw_scanner(uint32_t addr)
{
    uint32_t scale = RD32(R.esp + 8u) & 0xFFFFu;
    (void)addr;
    g_scanner_on = scale == 4u;
    if (scale == 8u) scale = 6u;
    else if (scale == 4u) scale = 2u;
    WR32(R.esp + 8u, scale);
    g_scanner_leader = RD32(R.esp + 4u);
    g_scanner_scale = (int)scale;
    return 0;
}

/* ==== the hooks ============================================================================================= */
void additions_install(int game)
{
    size_t i;
    g_addrs = NULL;
    for (i = 0; i < sizeof k_addrs / sizeof k_addrs[0]; i++)
        if (k_addrs[i].game == game) g_addrs = &k_addrs[i];
    if (g_addrs == NULL) return;
    hook_add(g_addrs->mission_end, on_mission_end);
    hook_add(g_addrs->world_map, on_world_map);
    hook_add(g_addrs->attackable, on_attackable);
    hook_add(g_addrs->save_game, on_save_game);
    hook_add(g_addrs->cheat_check, on_cheat_check);
    {
        /* what the renderer reads: the pointers in the order HSPR's table ... HBLK */
        RenderAddrs ra;
        uint32_t d = g_addrs->data;
        ra.sprite_tab = d;
        ra.frames = d + (g_addrs->ar ? 0x2cu : 0x24u);
        ra.elements = d + (g_addrs->ar ? 0x34u : 0x2cu);
        ra.map = d + (g_addrs->ar ? 0x50u : 0x48u);
        ra.tiles = d + (g_addrs->ar ? 0x54u : 0x4cu);
        ra.level = g_addrs->peds - 0x8008u;
        ra.view = g_addrs->view;
        render_set_addrs(&ra);
    }
    hook_add(g_addrs->mission_tick, on_mission_tick);
    hook_add(g_addrs->world_tick, on_world_tick);
    g_paused = 0;
    memcpy(g_key, k_key_defaults, sizeof g_key);
    keys_file(0);
    hook_add(g_addrs->drive_car, on_drive_car);
    hook_add(g_addrs->menu_title, on_menu_title);
    hook_add(g_addrs->load_game, on_load_game);
    hook_add(g_addrs->draw_logo, on_draw_logo);
    player_colour_load();
    coat_load();
    hook_add(g_addrs->frame_wait, on_frame_wait);
    hook_add(g_addrs->draw_scanner, on_draw_scanner);
    hook_add(g_addrs->draw_tiles, on_draw_map);
}
