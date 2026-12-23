/* headless_main.c - a test front end without a window: runs the game on the main thread, writes chosen
 * frames as BMP files, feeds scripted input, and stops after a time limit.  Used for development and
 * regression checks (tests/).
 *
 *   synd_headless --game-dir DIR [--user-dir DIR] [--start "SYNDICAT\MAIN.EXE /args"] [--seconds N]
 *                 [--dump DIR] [--dump-every MS] [--input "ms:key[:up],..."] [--verbose N] [--log FILE]
 *                 [--wav FILE] [--virtual-time STEP_US] [--record DIR] [--music-dir DIR]
 *                 [--mem-dump MS:FILE]... [--cheats "COMPANY:PLAYER"] [--cycles N] [--fps]
 *
 * The frames are 32-bit BMP files (true colour, with what this version draws over the game).
 *
 * --virtual-time runs on a virtual clock (each clock reading advances it by STEP_US microseconds, a sleep by
 * its length): runs repeat exactly and go as fast as the machine allows; times in --seconds/--input are then
 * virtual.
 *
 * events in --input ("ms:event", comma separated, ms from the start): a key, held for 100 ms, as a scancode in
 * hex (1c = Enter) or a name (enter, esc, space, up, down, left, right, f1..f10, some letters and digits);
 * "key:down" / "key:up" to press or release only; "click@x;y" / "rclick@x;y" (held 150 ms) and "move@x;y"
 * with x, y fractions 0..65535 of the picture; "wheel@N" turns the mouse wheel N notches (negative: towards the
 * user).  --wide W makes missions W pixels wide (as a wide window does), --menu-width W the menus (320 x 200: 426 is
 * 16:9).
 *
 * --hd on|off uses the HD texture pack (USER_DIR/hd) or not; --dump-tiles FILE writes the tiles and their types for
 * tools/hd_pack.py.
 *
 * --cycles N limits the emulated CPU to N instructions a ms, as the window does (8000; without it the game runs as
 * fast as it can, as the tests want); --fps shows the frames a second at the top right; --debug-info the debug
 * readout of missions (the window shows it unless Ctrl+D hides it).
 *
 * --record DIR records the run as an MP4 video into DIR (src/video/record.c, needs ffmpeg).  --music-dir plays
 * the songs from the files of DIR (src/rt/music.c); without it the FM music plays, so test runs do not depend on
 * the music folder of the game.  --mem-dump writes the guest's memory from 4 MiB to 16 MiB (the program's image
 * , its data and what it allocates) to FILE at MS (to find where the game keeps something: dump before and after it changes). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#define strtok_s strtok_r /* the same function under its POSIX name */
#endif

#ifdef _WIN32
#include "../win32/win32_gpu.h"
#endif
#include "../../game/game.h"
#include "../../game/render.h"
#include "../../rt/host.h"
#include "../../video/record.h"

extern FILE *g_logfile;
extern uint32_t g_virtual_step; /* win32_sys.c / posix_sys.c */
static const char *g_dump_dir;
static uint32_t g_dump_every = 1000;
static uint64_t g_start_us, g_end_us, g_next_dump;
static int g_dump_n;

static struct {
    uint32_t ms;
    const char *file;
} g_dumps[16];
static int g_ndumps;

int host_audio_rate(void)
{
    return 44100;
}

/* --wav FILE: the audio output as a 16-bit stereo WAV file */
static FILE *g_wav;
static uint32_t g_wav_frames;

static void wav_header(FILE *f, uint32_t frames)
{
    uint8_t h[44];
    uint32_t data = frames * 4u, rate = 44100u;
    memcpy(h, "RIFF", 4);
    h[4] = (uint8_t)(data + 36u); h[5] = (uint8_t)((data + 36u) >> 8); h[6] = (uint8_t)((data + 36u) >> 16);
    h[7] = (uint8_t)((data + 36u) >> 24);
    memcpy(h + 8, "WAVEfmt ", 8);
    h[16] = 16; h[17] = h[18] = h[19] = 0;
    h[20] = 1; h[21] = 0; h[22] = 2; h[23] = 0;
    h[24] = (uint8_t)rate; h[25] = (uint8_t)(rate >> 8); h[26] = (uint8_t)(rate >> 16); h[27] = 0;
    h[28] = (uint8_t)(rate * 4u); h[29] = (uint8_t)((rate * 4u) >> 8); h[30] = (uint8_t)((rate * 4u) >> 16); h[31] = 0;
    h[32] = 4; h[33] = 0; h[34] = 16; h[35] = 0;
    memcpy(h + 36, "data", 4);
    h[40] = (uint8_t)data; h[41] = (uint8_t)(data >> 8); h[42] = (uint8_t)(data >> 16); h[43] = (uint8_t)(data >> 24);
    fseek(f, 0, SEEK_SET);
    fwrite(h, 1, 44, f);
    fseek(f, 0, SEEK_END);
}

void host_audio_push(const int16_t *frames, size_t count)
{
    record_audio(frames, count);
    if (g_wav == NULL) return;
    fwrite(frames, 4, count, g_wav);
    g_wav_frames += (uint32_t)count;
}

/* a 32-bit BMP (bottom-up, 0x00RRGGBB as B, G, R, 0) */
static void write_bmp(const char *path, const uint32_t *pix, int w, int h)
{
    FILE *f = fopen(path, "wb");
    int y;
    uint32_t size = 54u + (uint32_t)(w * h) * 4u;
    uint8_t hdr[54] = {'B', 'M'};
    if (f == NULL) return;
    hdr[2] = (uint8_t)size;
    hdr[3] = (uint8_t)(size >> 8);
    hdr[4] = (uint8_t)(size >> 16);
    hdr[5] = (uint8_t)(size >> 24);
    hdr[10] = 54;
    hdr[14] = 40;
    hdr[18] = (uint8_t)w;
    hdr[19] = (uint8_t)(w >> 8);
    hdr[22] = (uint8_t)h;
    hdr[23] = (uint8_t)(h >> 8);
    hdr[26] = 1;
    hdr[28] = 32;
    fwrite(hdr, 1, 54, f);
    for (y = h - 1; y >= 0; y--) fwrite(pix + y * w, 4, (size_t)w, f); /* little-endian: B, G, R, 0 */
    fclose(f);
}

/* the mission's menu: what the headless program can change (time of day with --gpu, the routes, HD) */
static int g_opt_time, g_opt_routes = 1, g_opt_hd = 1, g_opt_enemies = 1;

int host_options(HostOption *o, int max)
{
    static const char *const times[5] = {"MISSION", "DAY", "DUSK", "NIGHT", "DAWN"};
    if (max < 4) return 0;
    snprintf(o[0].name, sizeof o[0].name, "TIME OF DAY");
    snprintf(o[0].value, sizeof o[0].value, "%s", times[g_opt_time % 5]);
    snprintf(o[1].name, sizeof o[1].name, "SQUAD ROUTES");
    snprintf(o[1].value, sizeof o[1].value, "%s", g_opt_routes ? "ON" : "OFF");
    snprintf(o[2].name, sizeof o[2].name, "HD TEXTURES");
    snprintf(o[2].value, sizeof o[2].value, "%s", g_opt_hd ? "ON" : "OFF");
    snprintf(o[3].name, sizeof o[3].name, "SMART ENEMIES");
    snprintf(o[3].value, sizeof o[3].value, "%s", g_opt_enemies ? "ON" : "OFF");
    return 4;
}

void host_option_step(int index, int dir)
{
    if (index == 0) {
        g_opt_time = (g_opt_time + 5 + dir) % 5;
#ifdef _WIN32
        gpu_set_time(g_opt_time);
#endif
    } else if (index == 1) {
        g_opt_routes = !g_opt_routes;
        game_set_routes(g_opt_routes);
    } else if (index == 2) {
        g_opt_hd = !g_opt_hd;
        game_set_hd(g_opt_hd);
    } else if (index == 3) {
        g_opt_enemies = !g_opt_enemies;
        game_set_smart_enemies(g_opt_enemies);
    }
}

/* --wide W: missions in a frame W pixels wide (640: 4:3) */
static int g_canvas_w = 640;

int host_canvas_width(void)
{
    return g_canvas_w;
}

/* --menu-width W: the menus W wide (the window's at 16:9: 426) */
static int g_menu_w = 320;

int host_menu_width(void)
{
    return g_menu_w;
}

/* --gpu WxH (Windows): the picture made as the window's Direct3D makes it, offscreen, WxH; the frames dumped are
 * that picture (the city drawn by the GPU under the frame) */
static int g_gpu_w, g_gpu_h, g_gpu_on, g_frame_city;
static uint32_t *g_gpu_pixels;
/* --screenshot MS:FILE (with --gpu): the picture captured as the window's screenshots are, at MS */
static uint32_t g_shot_ms;
static const char *g_shot_file;
/* --record-dir DIR: the game's RECORD button records into DIR (toggled at the next frame, host_present) */
static const char *g_record_dir;
static volatile int g_record_toggle;

int host_city_gpu(void)
{
    return g_gpu_on && !record_active();
}

int host_menu_side_images(const uint32_t *const px[4], int w, int h)
{
#ifdef _WIN32
    if (g_gpu_on) gpu_menu_side_images(px, w, h);
    return g_gpu_on;
#else
    (void)px;
    (void)w;
    (void)h;
    return 0;
#endif
}

void host_menu_sides(const HostMenuSides *s)
{
#ifdef _WIN32
    if (g_gpu_on) gpu_menu_sides(s);
#else
    (void)s;
#endif
}

void host_city_reset(void)
{
#ifdef _WIN32
    if (g_gpu_on) gpu_city_reset();
#endif
}

void host_city_image(int image, int w, int h, int scale, const uint32_t *pixels)
{
#ifdef _WIN32
    if (g_gpu_on) gpu_city_image(image, w, h, scale, pixels);
#else
    (void)image;
    (void)w;
    (void)h;
    (void)scale;
    (void)pixels;
#endif
}

void host_city_material(int k, int w, int h, const uint32_t *colour, const uint32_t *normals)
{
#ifdef _WIN32
    gpu_city_material(k, w, h, colour, normals);
#else
    (void)k;
    (void)w;
    (void)h;
    (void)colour;
    (void)normals;
#endif
}

void host_city_normals(int image, int w, int h, const uint32_t *pixels)
{
#ifdef _WIN32
    if (g_gpu_on) gpu_city_normals(image, w, h, pixels);
#else
    (void)image;
    (void)w;
    (void)h;
    (void)pixels;
#endif
}

void host_city_frame(const HostCityQuad *quads, int n, int x0, int y0, int x1, int y1, float scale,
                     const HostCityLight *lights, int nlights)
{
#ifdef _WIN32
    if (g_gpu_on) {
        gpu_city_frame(quads, n, x0, y0, x1, y1, scale, lights, nlights);
        g_frame_city = 1;
    }
#else
    (void)lights;
    (void)nlights;
    (void)scale;
    (void)quads;
    (void)n;
    (void)x0;
    (void)y0;
    (void)x1;
    (void)y1;
#endif
}

/* the frame through the GPU: the picture as the window shows it (black around it), in g_gpu_pixels */
static const uint32_t *gpu_picture(const uint32_t *pixels, int w, int h, int *ow, int *oh)
{
#ifdef _WIN32
    RECT r;
    int pw, ph, sh = h == 200 ? 240 : h; /* 200 lines are shown 240 high (tall pixels) */
    if (!g_gpu_on) return pixels;
    if (!g_frame_city) gpu_city_off();
    g_frame_city = 0;
    /* the largest rectangle of the frame's shape (w x h, 4:3 for 320 x 200) */
    if ((long long)g_gpu_w * sh >= (long long)g_gpu_h * w) {
        ph = g_gpu_h;
        pw = (int)((long long)g_gpu_h * w / sh);
    } else {
        pw = g_gpu_w;
        ph = (int)((long long)g_gpu_w * sh / w);
    }
    r.left = (g_gpu_w - pw) / 2;
    r.top = (g_gpu_h - ph) / 2;
    r.right = r.left + pw;
    r.bottom = r.top + ph;
    if (g_shot_file != NULL && (host_time_us() - g_start_us) / 1000u >= g_shot_ms) gpu_capture();
    gpu_present(pixels, w, h, r, 1);
    {
        uint32_t *shot;
        int sw, sh;
        if (gpu_capture_take(&shot, &sw, &sh)) {
            if (!record_screenshot(g_shot_file, shot, sw, sh)) fprintf(stderr, "cannot write %s\n", g_shot_file);
            free(shot);
            g_shot_file = NULL;
        }
    }
    if (!gpu_read(g_gpu_pixels)) return pixels;
    *ow = g_gpu_w;
    *oh = g_gpu_h;
    return g_gpu_pixels;
#else
    (void)ow;
    (void)oh;
    (void)w;
    (void)h;
    return pixels;
#endif
}

void host_present(const uint32_t *pixels, int w, int h)
{
    uint64_t now = host_time_us();
    if (g_record_toggle) {
        g_record_toggle = 0;
        if (record_active()) {
            record_stop();
            fprintf(stderr, "video: %s\n", record_file());
        } else if (!record_start(g_record_dir, 44100)) {
            fprintf(stderr, "cannot record (is ffmpeg in the PATH?)\n");
        }
    }
    record_frame(pixels, w, h, now);
    if (g_dump_dir != NULL && now >= g_next_dump) {
        char path[1024];
        snprintf(path, sizeof path, "%s/frame_%05u.bmp", g_dump_dir, (unsigned)((now - g_start_us) / 1000u));
        pixels = gpu_picture(pixels, w, h, &w, &h);
        write_bmp(path, pixels, w, h);
        g_next_dump = now + (uint64_t)g_dump_every * 1000u;
        g_dump_n++;
    }
}

/* --builtin FILE: the game files come from a pack file (as the embedded files in syndicate64.exe do) */
static uint8_t *g_pack;
static size_t g_pack_size;

const uint8_t *host_game_pack(size_t *size)
{
    *size = g_pack_size;
    return g_pack;
}

static int load_pack(const char *path)
{
    FILE *f = fopen(path, "rb");
    long n;
    if (f == NULL) return 0;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    g_pack = (uint8_t *)malloc((size_t)n);
    if (g_pack == NULL || fread(g_pack, 1, (size_t)n, f) != (size_t)n) {
        fclose(f);
        return 0;
    }
    fclose(f);
    g_pack_size = (size_t)n;
    return 1;
}

void host_screenshot(void)
{
}

int host_record(int toggle)
{
    if (toggle && g_record_dir != NULL) g_record_toggle = 1;
    return record_active();
}

int host_display_timing(uint64_t *vblank_us, uint64_t *period_us)
{
    (void)vblank_us;
    (void)period_us;
    return 0;
}

void host_fatal(const char *text)
{
    fprintf(stderr, "fatal: %s\n", text);
    exit(3);
}

int host_should_quit(void)
{
    uint64_t now = host_time_us();
    uint32_t ms = (uint32_t)((now - g_start_us) / 1000u);
    rt_script_poll(ms);
    {
        int k;
        for (k = 0; k < g_ndumps; k++) {
            if (g_dumps[k].file != NULL && ms >= g_dumps[k].ms) {
                extern uint8_t *M;
                FILE *f = fopen(g_dumps[k].file, "wb");
                if (f != NULL) {
                    fwrite(M + 0x400000u, 1, 0xC00000u, f);
                    fclose(f);
                }
                g_dumps[k].file = NULL;
            }
        }
    }
    return g_end_us != 0 && now >= g_end_us;
}

int main(int argc, char **argv)
{
    GameOptions opt;
    int i, rc, debug_info = 0;
    double seconds = 0;
    memset(&opt, 0, sizeof opt);
    opt.game_dir = "_references/dos";
    opt.user_dir = "out/user";
    opt.music_dir = "";
    g_logfile = stdout;
    for (i = 1; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : "";
        if (!strcmp(a, "--game-dir")) opt.game_dir = v, i++;
        else if (!strcmp(a, "--builtin")) {
            if (!load_pack(v)) {
                fprintf(stderr, "cannot read %s\n", v);
                return 2;
            }
            opt.game_dir = NULL;
            i++;
        }
        else if (!strcmp(a, "--user-dir")) opt.user_dir = v, i++;
        else if (!strcmp(a, "--start")) opt.start = v, i++;
        else if (!strcmp(a, "--seconds")) seconds = atof(v), i++;
        else if (!strcmp(a, "--dump")) g_dump_dir = v, host_mkdir(v), i++;
        else if (!strcmp(a, "--dump-every")) g_dump_every = (uint32_t)atoi(v), i++;
        else if (!strcmp(a, "--wav")) {
            g_wav = fopen(v, "wb");
            if (g_wav != NULL) wav_header(g_wav, 0);
            i++;
        }
        else if (!strcmp(a, "--input")) rt_script_set(v), i++;
        else if (!strcmp(a, "--virtual-time")) g_virtual_step = (uint32_t)atoi(v), i++;
        else if (!strcmp(a, "--verbose")) opt.verbose = atoi(v), i++;
        else if (!strcmp(a, "--log")) g_logfile = fopen(v, "w"), i++;
        else if (!strcmp(a, "--music-dir")) opt.music_dir = v, i++;
        else if (!strcmp(a, "--cheats")) opt.cheats = v, i++;
        else if (!strcmp(a, "--cycles")) rt_set_cpu_speed(atoi(v)), i++;
        else if (!strcmp(a, "--colour")) game_set_player_colour(0xFF000000u | (uint32_t)strtoul(v, NULL, 16)), i++;
        else if (!strcmp(a, "--gpu") && sscanf(v, "%dx%d", &g_gpu_w, &g_gpu_h) == 2) i++;
#ifdef _WIN32
        else if (!strcmp(a, "--screenshot") && strchr(v, ':')) g_shot_ms = (uint32_t)atoi(v), g_shot_file = strchr(v, ':') + 1, i++;
        else if (!strcmp(a, "--time"))
            gpu_set_time(!strcmp(v, "day") ? 1 : !strcmp(v, "dusk") ? 2 : !strcmp(v, "night") ? 3 : !strcmp(v, "dawn") ? 4 : 0), i++;
#endif
        else if (!strcmp(a, "--menu-width")) g_menu_w = atoi(v) & ~1, i++;
        else if (!strcmp(a, "--dump-tiles")) render_dump_tiles(v), i++;
        else if (!strcmp(a, "--hd")) g_opt_hd = strcmp(v, "off") != 0, game_set_hd(g_opt_hd), i++;
        else if (!strcmp(a, "--wide")) g_canvas_w = atoi(v) < 640 ? 640 : atoi(v) > HOST_CANVAS_MAX ? HOST_CANVAS_MAX : atoi(v) & ~1, i++;
        else if (!strcmp(a, "--fps")) rt_set_show_fps(1);
        else if (!strcmp(a, "--debug-info")) debug_info = 1;
        else if (!strcmp(a, "--cells")) game_set_cells(1);
        else if (!strcmp(a, "--mem-dump") && g_ndumps < 16 && strchr(v, ':')) {
            g_dumps[g_ndumps].ms = (uint32_t)atoi(v);
            g_dumps[g_ndumps].file = strchr(v, ':') + 1;
            g_ndumps++;
            i++;
        }
        else if (!strcmp(a, "--record-dir")) g_record_dir = v, i++;
        else if (!strcmp(a, "--record")) {
            if (!record_start(v, 44100)) {
                fprintf(stderr, "cannot record (is ffmpeg in the PATH?)\n");
                return 2;
            }
            i++;
        }
        else {
            fprintf(stderr, "unknown option %s\n", a);
            return 2;
        }
    }
#ifdef _WIN32
    if (g_gpu_w > 0 && g_gpu_h > 0) {
        g_gpu_pixels = (uint32_t *)malloc(sizeof(uint32_t) * (size_t)g_gpu_w * (size_t)g_gpu_h);
        gpu_resize(g_gpu_w, g_gpu_h);
        g_gpu_on = g_gpu_pixels != NULL && gpu_init(NULL);
        if (!g_gpu_on) {
            fprintf(stderr, "no Direct3D 11 for --gpu\n");
            return 2;
        }
    }
#endif
    opt.fixed_clock = g_virtual_step != 0; /* a virtual-time run repeats exactly */
    g_start_us = host_time_us();
    g_end_us = seconds > 0 ? g_start_us + (uint64_t)(seconds * 1e6) : 0;
    game_set_debug_info(debug_info); /* off unless asked: the tests look at clean frames */
    rc = game_main(&opt);
    if (g_wav != NULL) {
        wav_header(g_wav, g_wav_frames);
        fclose(g_wav);
    }
    if (record_active()) {
        record_stop();
        record_wait();
        fprintf(stderr, "video: %s\n", record_file());
    }
    fprintf(stderr, "exit %d after %u ms, %d frames dumped\n", rc,
            (unsigned)((host_time_us() - g_start_us) / 1000u), g_dump_n);
    return rc;
}
