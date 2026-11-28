/* render.h - the city of a mission drawn by this program from the game's own data (render.c). */
#pragma once

#include <stddef.h>
#include <stdint.h>

/* where the running program keeps what the renderer reads */
typedef struct RenderAddrs {
    uint32_t map, tiles, sprite_tab, frames, elements; /* the pointers to the map, HBLK, HSPR's table, HFRA, HELE */
    uint32_t level;                                    /* the level data */
    uint32_t view;                                     /* the view (16 bits x, y) */
} RenderAddrs;

void render_set_addrs(const RenderAddrs *a);

/* rgb NULL: the city goes to the GPU (host_city_frame) instead, at its exact place */
/* draws the city into the rectangle x0..x1, y0..y1 of `rgb` (w x h, 0x00RRGGBB), in the game's projection (a
 * 640 x 480 frame: the map from x 128, y 40), with the colours of `pal`.  now_us 0: as the game is now; else as it
 * is shown at that time on a steady playback clock about 1.5 ticks behind the game (render_tick), so that things
 * move smoothly and evenly at any frame rate */
void render_city(uint32_t *rgb, int w, int h, const uint32_t *pal, int x0, int y0, int x1, int y1, uint64_t now_us);
/* the view to draw from (world units) instead of the game's (own: 1), so that it moves at once with the keys */
void render_set_view(int own, int32_t vx, int32_t vy);
/* the same with fractions of a world unit (the GPU draws between pixels) */
void render_set_view_f(double vx, double vy);
/* the city drawn `zoom` times its size about the point cx, cy of the frame (render_project and render_ped_place
 * give the zoomed places) */
void render_set_zoom(double zoom, float cx, float cy);
/* the tiles of level `level` (z / 128) and above are drawn almost see-through, to see inside the buildings; -1:
 * none are */
void render_set_cut(int level);
/* the tiles' types (the game's COL01.DAT): which tiles are roads, which can hold lamps */
void render_set_tile_types(const uint8_t types[256]);
/* the outline of the cells one can walk in at level `level` (`walkable`), in the last city's view */
void render_floor_outline(uint32_t *rgb, int w, int h, int level, uint32_t colour, int x0, int y0, int x1, int y1,
                          int (*walkable)(int x, int y, int z));

/* how a tile lights up at dusk and at night (the light editor) */
enum { RENDER_GLOW_NONE, RENDER_GLOW_BRIGHT, RENDER_GLOW_FULL };   /* what of it shines */
#define RENDER_GLOW_SIGNAL 0x40 /* with them: its lamps (bright, strongly coloured) shine too (HOST_GLOW_SIGNAL) */
enum { RENDER_LIGHT_AUTO, RENDER_LIGHT_NONE, RENDER_LIGHT_ON };    /* whether it lights what is around it */
typedef struct RenderTileSetting {
    int glow, light, radius;   /* radius 0: from the tile */
    uint32_t colour;           /* 0xFFRRGGBB, or 0: from the tile */
    int set;                   /* the tile has settings of its own (a road without: its white lights shine) */
} RenderTileSetting;
int render_tile_setting(int id, RenderTileSetting *out);
/* changes a tile's setting (at once) and saves them all in the user's folder (tile_lights.ini) */
int render_set_tile_setting(int id, const RenderTileSetting *in);
/* the mission's map: its size in tiles (0 when there is none), the tile at x, y, z (-1 outside) */
int render_map_size(int *mx, int *my, int *mz);
/* how dark the mission's own palette makes it (0 day .. 1 night): its lights glow that much by default
 * (host_city_frame's `night`) */
void render_set_mission_night(float night);
/* the time of day the mission's own look shows (its palette's: 1 day, 2 dusk, 3 night, 4 dawn; 0 none) */
extern int render_mission_time;
int render_map_tile(int x, int y, int z);
/* the tile seen at sx, sy of the frame in the last city drawn: its number and where it is drawn */
int render_tile_at(int sx, int sy, int *id, int *rx, int *ry, int *rw, int *rh);
int render_tile_place(int sx, int sy, int *id, int *tx, int *ty, int *tz);
int render_sprite_at(int sx, int sy, int *id);
int render_drawn_count(void);
void render_preview_files(uint8_t *tab, size_t ntab, uint8_t *dat, size_t ndat, uint8_t *fra, size_t nfra, uint8_t *ele,
                          size_t nele);
int render_preview(uint32_t *rgb, int w, int h, int bx, int by, int scale, int frame, uint32_t hat, uint32_t coat);
extern uint32_t (*render_agent_coat)(int ped); /* the coat of an agent of the player's (0: as drawn) */
void render_drawn_tile(int i, int *id, int *tx, int *ty, int *tz, int *sx, int *sy);
/* a tick of the mission: where things are now */
void render_tick(uint64_t now_us);
/* a new mission: no tick before */
void render_reset(void);
/* where a point of the world is in the frame last drawn (its view) */
void render_project(int32_t x, int32_t y, int32_t z, int *fx, int *fy);

/* draws sprite `id` (HSPR) with its top left corner at x, y, inside x0..x1, y0..y1 */
void render_sprite(uint32_t *rgb, int w, int h, const uint32_t *pal, int id, int x, int y, int x0, int y0, int x1, int y1);
/* draws an image in the sprites' format (rows of 8-pixel blocks: a transparency byte and 4 bit planes) at guest
 * address `pixels`, iw x ih, with its top left corner at x, y, inside x0..x1, y0..y1 */
void render_image(uint32_t *rgb, int w, int h, const uint32_t *pal, uint32_t pixels, int iw, int ih, int x, int y, int x0,
                  int y0, int x1, int y1);
/* the top left of the coloured pixels of sprite `id` (not black, not transparent); 0 when it has none */
int render_sprite_ink(int id, int *x, int *y);
/* the id of car `n` (its number in the level data's cars) for render_ped_frame and render_ped_place */
#define RENDER_CAR_ID(n) (256 + (n))
/* draws frame `frame` (HFRA: its elements) anchored `dx` pixels right of and `dy` below where ped `ped` was drawn
 * (unzoomed), each element at its zoomed place but at its own size, inside x0..x1, y0..y1; 0 if the ped was not
 * drawn */
int render_ped_frame(uint32_t *rgb, int w, int h, const uint32_t *pal, int frame, int ped, int dx, int dy, int x0, int y0,
                     int x1, int y1);
/* sprite `id` as palette indices (255 transparent), w x h; NULL if there is none */
const uint8_t *render_sprite_pixels(int id, int *w, int *h);
/* where person `ped` (its number in the level data) was drawn in the last frame; 0 when it was not */
int render_ped_place(int ped, int *fx, int *fy);
/* the point of the world at height z seen at sx, sy of the frame (the last city drawn) */
void render_unproject(int sx, int sy, int32_t z, int32_t *x, int32_t *y);

/* where the tiles and the frames go from their projected points (the calibration) */
extern int render_tile_dx, render_tile_dy, render_obj_dx, render_obj_dy;
/* set by render_city on the GPU: the city differs from the last one */
extern int render_gpu_changed;
/* the colour of the hat of a person (0: as drawn), for agents */
extern uint32_t (*render_hat_colour)(int ped);
/* a pedestrian's own colours (hair, skin, clothes, 0x00RRGGBB) to draw it in; 0: not a pedestrian (as drawn) */
extern int (*render_ped_look)(int ped, uint32_t look[3]);
/* the HD texture pack (rt_user_dir/hd: tile_NNN.png 4 times a tile's size, tile_NNN_n.png its normals,
 * tile_NNN_orig.png the tile it was made from): its tiles instead of the game's, on the GPU (on by default) */
void render_set_hd(int on);
/* the pack's PNGs read ahead on threads of their own (once, from the first call; SYND_PRELOAD=off: not) */
void render_preload(void);
/* a new mission: its images are to be made before it starts (render_loading); 0 when they are not (made as they
 * are first drawn: SYND_PRELOAD=off, a test's fixed clock) */
int render_load_mission(void);
/* the mission's images made (the pack read ahead first), for at most budget_us of this call: how far it is,
 * 0..1000 (1000: done, the mission can start); gpu: the city is drawn on the GPU (else nothing is to be made) */
int render_loading(const uint32_t *pal, int gpu, int budget_us);
/* the sun's shadows in missions (the GPU's; on by default) */
extern int render_shadows;
/* the tiles in the next mission's palette (256 x 64 x 48 pixels 0xAARRGGBB, 0 transparent) and their types (256
 * bytes) written to `path` once (tools/hd_pack.py makes the HD pack from them) */
void render_dump_tiles(const char *path);
