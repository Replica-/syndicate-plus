"""Automated game tests: play the games headless and check what they show, write and play.

    python tests/run_tests.py            all tests
    python tests/run_tests.py --quick    without the slow ones (the full intro)
    python tests/run_tests.py save_load  only the named tests
    python tests/run_tests.py --list

Every run uses the virtual clock (see frames.run), so a run repeats exactly and inputs land on the same frame
each time.  The frames, logs and user folder of each test go to out/tests/<test>/; a failed check names the
frame to look at.  Needs build/synd_headless(.exe) and the game files in _references/dos (the built-in-files
test also needs build/syndgame.pak, which the private build writes).

Mouse positions in inputs are 0..65535 across the screen (x;y), whatever the game's resolution.
"""
import concurrent.futures
import math
import os
import shutil
import struct
import sys
import time
import traceback

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import frames  # noqa: E402

OUT = os.path.join(frames.ROOT, 'out', 'tests')
PACK = os.path.join(frames.ROOT, 'build', 'syndgame.pak')

SYN = r'SYNDICAT\MAIN.EXE /c0 /s'
SKIP_INTRO = ['3000:esc', '7000:esc']                    # the intro, then the title screen
LINE4 = 29800                                            # line 4 of the Load/Save screen (lines are 12 pixels apart)

# Syndicate, from the main menu to a mission with agent 3 selected (about 27 s in)
TO_MISSION = SKIP_INTRO + [
    '10000:move@29500;28800', '11000:click@29500;28800',   # main menu: begin mission -> world map
    '14000:click@8500;58500',                               # world map: brief
    '17000:click@8500;58700',                               # brief: accept -> team selection
    '20000:click@8500;58700',                               # team selection: accept -> the mission
    '26000:click@6550;20461',                               # select agent 3 (y: of the 480 lines)
]


def abort(ms):
    """a mission ended as Escape did in the original: Escape opens the mission's menu, up (from Resume, round to
    the last item) Abort mission, Enter"""
    return ['%d:esc' % ms, '%d:e048' % (ms + 300), '%d:enter' % (ms + 500)]


class Failure(Exception):
    pass


def check(cond, text):
    if not cond:
        raise Failure(text)


TESTS = []


def test(slow=False):
    def wrap(fn):
        TESTS.append((fn.__name__, fn, slow))
        return fn
    return wrap


class Ctx:
    """one test's folder: runs go to subfolders of it, each with its own frames and log"""

    def __init__(self, name):
        self.dir = os.path.join(OUT, name)
        shutil.rmtree(self.dir, ignore_errors=True)
        os.makedirs(self.dir)
        self.user = os.path.join(self.dir, 'user')

    def run(self, name, seconds, start=None, inputs=(), every=1000, user=None, extra=(), codes=(0,)):
        user = user or self.user
        rc, fr, log = frames.run(start=start, seconds=seconds, inputs=list(inputs),
                                 dump_dir=os.path.join(self.dir, name), dump_every=every, user_dir=user,
                                 extra=extra, log=os.path.join(self.dir, name + '.log'))
        check(rc in codes, '%s: exit code %d (see %s.log)' % (name, rc, name))
        return Run(name, fr, log)


class Run:
    def __init__(self, name, fr, log):
        self.name, self.frames, self.log = name, fr, log

    def ran(self, program):
        return ('run D:\\' + program) in self.log

    def at(self, ms):
        """the first frame dumped at or after `ms`"""
        for t, p in self.frames:
            if t >= ms:
                f = frames.read_bmp(p)
                f.path = p
                return f
        raise Failure('%s: no frame at %d ms (the run has %d frames)' % (self.name, ms, len(self.frames)))

    def last(self):
        return self.at(self.frames[-1][0]) if self.frames else self.at(0)


def colour_mean(f, x0=0.0, y0=0.0, x1=1.0, y1=1.0):
    a, b, c, d = int(x0 * f.w), int(x1 * f.w), int(y0 * f.h), int(y1 * f.h)
    tot = [0, 0, 0]
    for y in range(c, d):
        row = f.pix[y * f.w + a:y * f.w + b]
        for p in row:
            r, g, bl = (p >> 16) & 0xFF, (p >> 8) & 0xFF, p & 0xFF
            tot[0] += r
            tot[1] += g
            tot[2] += bl
    n = max(1, (b - a) * (d - c))
    return [t / n for t in tot]


def is_green_screen(f):
    """the menus of Syndicate are green on black"""
    r, g, b = colour_mean(f)
    return g > 20 and g > 1.6 * r and g > 1.6 * b


def is_world_map(f):
    """the world map: countries in orange, blue, white and so on over the green screen"""
    n = 0
    for p in f.pix:
        r, g, b = (p >> 16) & 0xFF, (p >> 8) & 0xFF, p & 0xFF
        if r > g + 30 or b > g + 30:
            n += 1
    return n > 0.08 * len(f.pix)


def same_pixels(f1, f2):
    return f1.w == f2.w and f1.h == f2.h and f1.pix == f2.pix


def name(f):
    return os.path.relpath(getattr(f, 'path', '?'), OUT)


# ---- the launcher ----

PICK = ['1000:enter']  # the game offered first, on the choice of game


@test()
def launcher(ctx):
    """with the setup SYND.EXE made (SYND\\SYND.INF), the choice of game comes first, not the launcher, and nothing
    runs until it is made; Enter there starts Syndicate (offered first the first time) with the setup"""
    w = ctx.run('wait', 4)
    check(not w.ran('SYND.EXE') and not w.ran(r'SYNDICAT\MAIN.EXE') and not w.ran(r'DATADISK\MAIN.EXE'),
          'a game started before the choice was made')
    check(is_green_screen(w.last()), 'the choice of game is not on the screen (%s)' % name(w.last()))
    r = ctx.run('first', 6, inputs=PICK)
    check(not r.ran('SYND.EXE'), 'SYND.EXE started')
    check(r.ran(r'SYNDICAT\MAIN.EXE') and '/c0 /iirq7 /idma1 /iio220' in r.log,
          'SYNDICAT\\MAIN.EXE did not start with the setup')


@test()
def launcher_syndicate(ctx):
    """Syndicate starts with its intro"""
    r = ctx.run('first', 8, inputs=PICK)
    check(r.ran(r'SYNDICAT\MAIN.EXE'), 'SYNDICAT\\MAIN.EXE did not start')
    check(r.ran(r'SYNDICAT\INTRO.EXE'), 'the intro did not start')


def chosen_revolt(ctx):
    os.makedirs(ctx.user, exist_ok=True)
    with open(os.path.join(ctx.user, 'game.txt'), 'w') as f:
        f.write('revolt\n')


@test()
def launcher_revolt(ctx):
    """American Revolt chosen last (game.txt): offered first, Enter starts it with its intro"""
    chosen_revolt(ctx)
    r = ctx.run('first', 8, inputs=PICK)
    check(r.ran(r'DATADISK\MAIN.EXE'), 'DATADISK\\MAIN.EXE did not start')
    check(r.ran(r'DATADISK\INTRO.EXE'), 'the intro did not start')


@test()
def choose_game(ctx):
    """the choice of game before either starts: Right, Enter there start American Revolt with its intro (Syndicate
    never runs), and it is remembered"""
    r = ctx.run('pick', 8, inputs=['1000:right', '2000:enter'])
    check(r.ran(r'DATADISK\MAIN.EXE'), 'American Revolt did not start')
    check(r.ran(r'DATADISK\INTRO.EXE'), 'its intro did not play')
    check(not r.ran(r'SYNDICAT\MAIN.EXE'), 'Syndicate started')
    with open(os.path.join(ctx.user, 'game.txt')) as f:
        check(f.read().startswith('revolt'), 'the choice is not remembered')


def launcher_language(ctx, prefix, lang):
    """the installer writes the program name for the language to SYND\\SYND.INF; the game started follows it"""
    os.makedirs(os.path.join(ctx.user, 'C', 'SYND'))
    with open(os.path.join(ctx.user, 'C', 'SYND', 'SYND.INF'), 'w') as f:
        f.write(prefix + 'main /c0 /iirq7 /idma1 /iio220')
    chosen_revolt(ctx)
    r = ctx.run('run', 8, inputs=PICK)
    check(r.ran('DATADISK\\%sMAIN.EXE' % prefix.upper()), 'American Revolt (%s) did not start' % lang)
    check(r.ran('DATADISK\\%sINTRO.EXE' % prefix.upper()), 'the %s intro did not start' % lang)


@test()
def launcher_german(ctx):
    """with "gmain" in SYND.INF the German programs start"""
    launcher_language(ctx, 'g', 'German')


@test()
def launcher_spanish(ctx):
    """with "smain" in SYND.INF the Spanish programs start"""
    launcher_language(ctx, 's', 'Spanish')


# ---- the main menus, in every language ----

def main_menus(ctx, folder):
    titles = {}
    for prefix in ('', 'G', 'S'):
        r = ctx.run('menu' + (prefix or 'E'), 14, start='%s\\%sMAIN.EXE /c0 /s' % (folder, prefix),
                    inputs=SKIP_INTRO)
        check(r.ran('%s\\%sINTRO.EXE' % (folder, prefix)), '%s\\%sINTRO.EXE did not start' % (folder, prefix))
        f = r.last()
        check(is_green_screen(f), 'no main menu: ' + name(f))
        titles[prefix] = f.region_signature(0.2, 0.05, 0.8, 0.17)
    check(len(set(titles.values())) == 3, 'the menu titles are not different in the three languages')


@test()
def menus_syndicate(ctx):
    """Syndicate in English, German and Spanish reaches its main menu, each with its own title"""
    main_menus(ctx, 'SYNDICAT')


@test()
def menus_revolt(ctx):
    """American Revolt in English, German and Spanish reaches its main menu"""
    main_menus(ctx, 'DATADISK')


# ---- playing ----

@test()
def mission(ctx):
    """into a mission; an agent walks where it is sent; Esc withdraws to the debriefing; then the world map"""
    walk = TO_MISSION + ['27000:click@36000;40455'] + abort(31000) + ['35000:enter']
    r = ctx.run('first', 40, start=SYN, inputs=walk)
    f0, f1 = r.at(27000), r.at(30000)
    check((f0.w, f0.h) == (640, 480), 'the mission is not on screen at 27 s: ' + name(f0))
    # the agent walks across the middle of the view
    check(f0.region_signature(0.45, 0.4, 0.75, 0.75) != f1.region_signature(0.45, 0.4, 0.75, 0.75),
          'nothing moved in the mission between %s and %s' % (name(f0), name(f1)))
    d = r.at(33500)
    check(is_green_screen(d), 'no debriefing after Esc: ' + name(d))
    m = r.last()
    check(is_world_map(m) and not is_world_map(d), 'no world map after the debriefing: ' + name(m))


@test()
def combat(ctx):
    """agent 3 draws the pistol and fires: the debriefing counts the shots ("0%" instead of "no bullets fired")"""
    calm = ctx.run('calm', 37, start=SYN, inputs=TO_MISSION + abort(31000))
    fire = ctx.run('fire', 37, start=SYN, inputs=TO_MISSION + [
        '28000:click@1640;35044',                               # the pistol
        '29000:move@58368;40960', '29500:rclick@58368;40960', '30500:rclick@58368;40960',
        '31500:rclick@58368;40960'] + abort(34000))
    a, b = calm.last(), fire.last()
    check(is_green_screen(a) and is_green_screen(b), 'no debriefing: %s %s' % (name(a), name(b)))
    acc = (0.5, 0.635, 0.95, 0.685)
    check(a.region_signature(*acc) != b.region_signature(*acc),
          'the hit accuracy line is the same with and without shooting: %s %s' % (name(a), name(b)))


@test()
def mission_keys(ctx):
    """in a mission D scrolls the view as the right arrow key does, and 2 pressed twice brings it back to agent 2"""
    r = ctx.run('keys', 34, start=SYN, inputs=TO_MISSION + ['28000:d:down', '30000:d:up', '31000:2', '31200:2'])
    start, moved, back = r.at(27000), r.at(30500), r.at(33000)

    def alike(f, g):
        """the share of the pixels of the map view that are the same (the agents move a little)"""
        same = total = 0
        for y in range(int(f.h * 0.1), int(f.h * 0.9)):
            for x in range(int(f.w * 0.25), int(f.w * 0.95)):
                total += 1
                same += f.pix[y * f.w + x] == g.pix[y * g.w + x]
        return same / total
    check(alike(start, moved) < 0.5, 'D did not scroll: ' + name(moved))
    check(alike(start, back) > 0.9, '2 2 did not come back: ' + name(back))


@test()
def wide_zoom(ctx):
    """a 16:9 mission (854 wide) zoomed out with the wheel: the city fills the width, and a click on it beyond the
    game's own map window sends the agent there (the move marker appears under the pointer)"""
    w, cx, cy = 854, 560, 240
    fx, fy = cx * 65536 // w, cy * 65536 // 480   # the picture: the city over its whole height
    r = ctx.run('wide', 29, start=SYN, every=100, extra=['--wide', str(w)],
                inputs=TO_MISSION + ['27000:wheel@-2', '27500:move@%d;%d' % (fx, fy), '28000:click@%d;%d' % (fx, fy)])
    f = r.at(27900)
    check(f.w == w, 'the mission is not %d wide: %s' % (w, name(f)))
    check(colour_mean(f, 0.8, 0.2, 1.0, 0.8) != colour_mean(f, 0.8, 0.0, 1.0, 0.05), 'no city at the right: ' + name(f))
    marker = []
    for t in range(28100, 28900, 100):
        g = r.at(t)
        # its green (it fades out over what is under it)
        marker += [(i % g.w, i // g.w) for i, p in enumerate(g.pix)
                   if (p >> 8) & 0xFF > 180 and (p >> 8) & 0xFF > ((p >> 16) & 0xFF) + 70 and (p >> 8) & 0xFF > (p & 0xFF) + 70
                   and i % g.w >= 128]
    check(marker, 'no move marker after the click')
    mx = sum(p[0] for p in marker) / len(marker)
    my = sum(p[1] for p in marker) / len(marker)
    check(abs(mx - cx) < 8 and abs(my - cy) < 8, 'the marker is at %d, %d, not under the click at %d, %d' % (mx, my, cx, cy))


@test()
def gpu_night(ctx):
    """(Windows) the picture as Direct3D makes it, offscreen: at night the city is darker than by day but its lamps
    still light it, and a screenshot is the picture as the window shows it"""
    if os.name != 'nt':
        return
    shot = os.path.join(ctx.dir, 'shot.png')
    day = ctx.run('day', 27.5, start=SYN, extra=['--gpu', '1280x720', '--time', 'day'], inputs=TO_MISSION)
    night = ctx.run('night', 27.5, start=SYN, extra=['--gpu', '1280x720', '--time', 'night', '--screenshot', '27000:' + shot],
                    inputs=TO_MISSION)
    d, n = day.at(27000), night.at(27000)
    check((d.w, d.h) == (1280, 720), 'the GPU picture is not 1280 x 720: ' + name(d))

    def light(f, x0, y0, x1, y1):
        return sum(colour_mean(f, x0, y0, x1, y1)) / 3
    city = (0.3, 0.2, 0.95, 0.9)
    check(light(n, *city) < light(d, *city) * 0.6, 'night is not darker than day: %s %s' % (name(d), name(n)))
    # the lit pads (top left of the city) are much brighter than the dark ground
    check(light(n, 0.25, 0.1, 0.45, 0.3) > light(n, 0.6, 0.5, 0.9, 0.8) * 2, 'no lamps lit at night: ' + name(n))
    check(os.path.exists(shot), 'no screenshot ' + shot)


@test()
def wide_menus(ctx):
    """the menus as wide as a 16:9 window (--menu-width 426): the main menu in the middle, the desk photo on to the
    sides, the frame's bright line at the picture's edges"""
    r = ctx.run('wide', 11, start=SYN, extra=['--menu-width', '426'], inputs=SKIP_INTRO)
    f = r.last()
    check((f.w, f.h) == (426, 200), 'the menu is %d x %d, not 426 x 200: %s' % (f.w, f.h, name(f)))
    side = [f.pix[y * f.w + x] & 0xFFFFFF for y in range(10, 190) for x in range(6, 50)]
    check(sum(1 for p in side if p != 0) > len(side) * 0.9, 'no photo at the left side: ' + name(f))
    edge = [f.pix[y * f.w + f.w - 3] & 0xFFFFFF for y in range(10, 190)]
    check(len(set(edge)) == 1 and edge[0] != 0, 'no frame at the right edge: ' + name(f))


@test()
def company_colour(ctx):
    """a company colour chosen in the window's menu (headless --colour): the squad's hats are drawn in it"""
    r = ctx.run('colour', 27, start=SYN, every=250, extra=['--colour', '00E5FF'], inputs=TO_MISSION + ['26200:wheel@3'])
    f = r.at(26700)
    cyan = sum(1 for p in f.pix if p & 0xFFFFFF == 0x00E5FF)
    check(cyan >= 4, 'no hats in the chosen colour: ' + name(f))


@test()
def squad_route(ctx):
    """an agent sent across the trench of the first mission, away from its bridge, is walked over the bridge (a
    route) and gets there"""
    import struct
    dump = os.path.join(ctx.dir, 'mem.bin')
    w, cx, cy = 854, 330, 90
    fx, fy = cx * 65536 // w, cy * 65536 // 480   # the picture: the city over its whole height
    ctx.run('route', 60, start=SYN, extra=['--wide', str(w), '--mem-dump', '59500:' + dump],
            inputs=TO_MISSION + ['26300:wheel@-3', '27000:move@%d;%d' % (fx, fy), '27600:click@%d;%d' % (fx, fy)])
    check(os.path.exists(dump), 'no memory dump')
    mem = open(dump, 'rb').read()
    ped = 0x478110 + 3 * 0x5c - 0x400000   # the fourth agent of the squad (selected by the clicks of TO_MISSION)
    pos, target = struct.unpack_from('<hh', mem, ped + 4), struct.unpack_from('<hh', mem, ped + 0x2e)
    check(target != (0, 0) and abs(pos[0] - target[0]) < 64 and abs(pos[1] - target[1]) < 64,
          'the agent is at %s, not at %s' % (pos, target))


@test()
def car_route(ctx):
    """mission 15 (every mission open: TO THE TOP): the squad gets into the car beside it, on the lane going down
    the road; sent up the road behind it, the car keeps to the lanes as on rails: down to the junction, round it
    onto the other lane, up to the loop at the road's end and back down to the lane clicked, where the marker is"""
    import struct
    dump = os.path.join(ctx.dir, 'mem.bin')
    inp = SKIP_INTRO + ['10000:move@29500;28800', '11000:click@29500;28800', '13000:click@37888;14745',
                        '14500:click@8500;58500', '17500:click@8500;58700', '20500:click@8500;58700',
                        '26000:click@6553;18158',                             # the whole squad
                        '26800:move@57856;28672', '27000:click@57856;28672',  # into the car
                        '33000:move@63999;22937', '33200:click@63999;22937']  # up the road behind it
    r = ctx.run('drive', 56, start=SYN, extra=['--cheats', 'MINIGUN SQUAD:TO THE TOP', '--mem-dump', '55500:' + dump],
                inputs=inp)
    check('drive: car 0, 5 points, to 16320 1464' in r.log, 'no route for the car (see drive.log)')
    check(os.path.exists(dump), 'no memory dump')
    mem = open(dump, 'rb').read()
    car = 0x478110 + 0x5c00 - 0x400000   # the first car
    x, y = struct.unpack_from('<hh', mem, car + 4)
    check(abs(x - 16320) < 8 and abs(y - 1464) < 8, 'the car is at %d %d, not at 16320 1464' % (x, y))


@test()
def car_smoke(ctx):
    """mission 15 (MINIGUN SQUAD: TO THE TOP): the squad blows up the car beside it; once the explosion is over its
    smoke rises as smoke: no fireball comes out of it (the explosion started again as its smoke rose), no fire in
    the puffs rising from the wreck"""
    inp = SKIP_INTRO + ['10000:move@29500;28800', '11000:click@29500;28800', '13000:click@37888;14745',
                        '14500:click@8500;58500', '17500:click@8500;58700', '20500:click@8500;58700',
                        '26000:click@6553;18158', '26400:click@1640;35044',   # the whole squad, its miniguns
                        '26800:move@57856;28672'] + ['%d:rclick@57856;28672' % (27000 + 300 * k) for k in range(15)]
    r = ctx.run('burn', 34, start=SYN, every=250, extra=['--gpu', '1280x960', '--cheats', 'MINIGUN SQUAD:TO THE TOP'],
                inputs=inp)
    before = r.at(26700)                 # (the view as it stays)
    worst = (0, '')
    for t, _ in r.frames:
        if not 29000 <= t <= 33500:
            continue
        f = r.at(t)
        hot = 0
        for y in range(0, 220):          # the smoke high over the car (the wreck's own flames are lower)
            for x in range(1030, 1270):
                cr, cg, cb = f.rgb(x, y)
                br, bg, bb = before.rgb(x, y)
                hot += cr > 230 and cg > 190 and cr + cg + cb > br + bg + bb + 150   # fire: much brighter, yellow-white
        worst = max(worst, (hot, name(f)))
    check(worst[0] < 20, 'fire in the smoke over the wreck: %d hot pixels in %s' % worst)


@test()
def route_stairs(ctx):
    """Scandinavia (every mission open: TO THE TOP): agent 1 sent from the sunken yard on to the raised walkway (a
    click there) walks the yard, up the stairs whose first step stands on floor, over and along the walkway: it gets
    there"""
    import struct
    dump = os.path.join(ctx.dir, 'mem.bin')
    inp = SKIP_INTRO + ['10000:move@29500;28800', '11000:click@29500;28800', '13000:click@35225;9830',
                        '14500:click@8500;58500', '17500:click@8500;58700', '20500:click@8500;58700',
                        '27000:move@18350;10923', '27500:click@18350;10923']
    r = ctx.run('stairs', 70, start=SYN, extra=['--cheats', 'MINIGUN SQUAD:TO THE TOP', '--wide', '854',
                                                 '--mem-dump', '69500:' + dump], inputs=inp)
    check('route: agent 1, 10 points' in r.log, 'no route up the stairs (see stairs.log)')
    check(os.path.exists(dump), 'no memory dump')
    mem = open(dump, 'rb').read()
    ped = 0x478110 - 0x400000   # agent 1
    x, y, z = struct.unpack_from('<hhh', mem, ped + 4)
    check(abs(x - 18940) < 160 and abs(y - 10628) < 160 and z == 384,
          'agent 1 is at %d %d %d, not on the walkway at 18940 10628 384' % (x, y, z))


@test()
def route_walkway(ctx):
    """Eastern Europe: the whole squad (the group bar) sent from the street to the walkway along the front of the
    building on the left (the view scrolled left): round the corner of the railing at the foot of its stairs, up
    them and along the landing, every agent on the walkway (z 896). Agents used to stop at the foot of the stairs
    (a corner cut short was never passed, and an agent the game took to be there walked no more)"""
    import struct
    dump = os.path.join(ctx.dir, 'mem.bin')

    def at(x, y):   # a point of the 854 x 480 picture
        return '%d;%d' % (x * 65536 // 854, y * 65536 // 480)
    inp = SKIP_INTRO + ['10000:move@29500;28800', '11000:click@29500;28800', '13000:click@40448;12288',
                        '14500:click@8500;58500', '17500:click@8500;58700', '20500:click@8500;58700',
                        '26500:a:down', '27100:a:up', '27500:click@' + at(63, 135),
                        '28000:move@' + at(250, 228), '28500:click@' + at(250, 228)]
    ctx.run('walkway', 75, start=SYN, extra=['--cheats', 'MINIGUN SQUAD:TO THE TOP', '--wide', '854',
                                              '--mem-dump', '74000:' + dump], inputs=inp)
    check(os.path.exists(dump), 'no memory dump')
    mem = open(dump, 'rb').read()
    for k in range(4):
        x, y, z = struct.unpack_from('<hhh', mem, 0x478110 - 0x400000 + k * 0x5c + 4)
        check(z == 896 and 72 <= x >> 8 <= 74 and 34 <= y >> 8 <= 36,
              'agent %d is at %d %d %d, not on the walkway (z 896 near 18800 9050)' % (k + 1, x, y, z))


@test()
def tactical_pause(ctx):
    """Space in a mission stops the world: the people stand still while the squad is given an order, which is carried
    out once Space is pressed again. The keys are changed in the Escape menu (KEYS) and kept: pause here to O, and see
    inside to the B it had, scroll up to what pause had (they change places)"""
    import struct

    def at(x, y):   # a point of the 854 x 480 picture
        return '%d;%d' % (x * 65536 // 854, y * 65536 // 480)
    brief = SKIP_INTRO + ['10000:move@29500;28800', '11000:click@29500;28800', '13000:click@40448;12288',
                          '14500:click@8500;58500', '17500:click@8500;58700', '20500:click@8500;58700']

    def order(t):   # the whole squad to the walkway (as route_walkway's)
        return ['%d:a:down' % t, '%d:a:up' % (t + 600), '%d:click@%s' % (t + 1000, at(63, 135)),
                '%d:move@%s' % (t + 1500, at(250, 228)), '%d:click@%s' % (t + 2000, at(250, 228))]

    def run(name, keys, dumps):
        files = [os.path.join(ctx.dir, '%s_%d.bin' % (name, ms)) for ms in dumps]
        extra = ['--cheats', 'MINIGUN SQUAD:TO THE TOP', '--wide', '854']
        for ms, f in zip(dumps, files):
            extra += ['--mem-dump', '%d:%s' % (ms, f)]
        ctx.run(name, dumps[-1] // 1000 + 1, start=SYN, extra=extra, inputs=brief + keys)
        out = []
        for f in files:
            check(os.path.exists(f), 'no memory dump')
            mem = open(f, 'rb').read()
            out.append([struct.unpack_from('<hhhxxxxxxxxxxh', mem, 0x478110 - 0x400000 + k * 0x5c + 4)
                        for k in range(64)])   # x, y, z, health
        return out

    def squad_there(peds):
        return all(p[2] == 896 and 72 <= p[0] >> 8 <= 74 and 34 <= p[1] >> 8 <= 36 for p in peds[:4])

    a, b, c = run('space', ['26000:39'] + order(26500) + ['46000:39'], [27000, 45000, 94000])
    check(a == b, 'people moved while paused')
    check(squad_there(c), 'the squad did not carry out the order after the pause: %s' % (c[:4],))

    # Escape, up twice to KEYS, Enter; PAUSE: Enter, O.  Down twice to SCROLL UP: Enter, O: pause gets W.  Enter,
    # up twice to PAUSE, Enter, O: back again.  Escape to the menu, Escape to the mission; O pauses
    keys = ['26000:esc', '26300:e048', '26600:e048', '26900:1c', '27200:1c', '27500:18', '27800:e050', '28000:e050',
            '28200:1c', '28400:18', '28550:e048', '28700:e048', '28850:1c', '29000:18', '29150:esc', '29300:esc', '29800:18'] + order(30300)
    a, b = run('rebound', keys, [31000, 48000])
    check(a == b, 'people moved while paused with the key changed to O')
    kept = [open(os.path.join(d, 'keys.txt')).read().split()
            for d, _, files in os.walk(ctx.user) if 'keys.txt' in files]
    # pause: O, then W (swapped with scroll up), then O again as scroll up gave it back
    check(kept == [['18', '30', '11', '1f', '1e', '20']], 'the keys were not kept: %s' % kept)


@test()
def reload_all(ctx):
    """RELOAD ALL on the team selection (above the weapons): a save with agent 1's pistol at 3 rounds and agent 2
    given weapon 4 (2 a round, 11 full) at 1 round, loaded; the click fills both, the funds paying the rounds (20)"""
    import struct
    ctx.run('save', 19, start=SYN, inputs=SKIP_INTRO + [
        '10000:f3', '12000:click@19600;%d' % LINE4,
        '13000:del', '13300:del', '13600:del', '13900:del', '14200:del', '14500:a', '15500:enter',
        '16500:click@19600;58700'])
    path = os.path.join(ctx.user, 'Syndicate', '03.GAM')
    check(os.path.exists(path), 'no save file Syndicate/03.GAM')
    data = bytearray(open(path, 'rb').read())
    agents = 0x14 + 0x11d + 8          # the first company's agents' weapons (40 bytes an agent, 4 a weapon)
    struct.pack_into('<hH', data, agents, 3, 2)
    struct.pack_into('<hH', data, agents + 40 + 4, 1, 4)
    button = '%d;%d' % (215 * 65536 // 320, 141 * 65536 // 200)
    co = 0x44e49c - 0x400000

    def reload(run, funds):
        """the save with these funds loaded, the team selection, RELOAD ALL: the funds and the two weapons"""
        struct.pack_into('<I', data, 0x14, funds)
        with open(path, 'wb') as f:
            f.write(data)
        dump = os.path.join(ctx.dir, run + '.bin')
        ctx.run(run, 29, start=SYN, extra=['--mem-dump', '28500:' + dump], inputs=SKIP_INTRO + [
            '10000:f3', '12000:click@19600;%d' % LINE4, '13000:click@8500;58700',
            '16000:click@29500;28800', '20000:click@8500;58500', '23000:click@8500;58700',
            '26500:move@' + button, '27500:click@' + button])
        check(os.path.exists(dump), 'no memory dump')
        mem = open(dump, 'rb').read()
        return (struct.unpack_from('<i', mem, co)[0], struct.unpack_from('<hH', mem, co + 0x125),
                struct.unpack_from('<hH', mem, co + 0x125 + 40 + 4))
    funds, w1, w2 = reload('reload', 30000)
    check(w1 == (12, 2) and w2 == (11, 4), 'the weapons are %s %s, not reloaded to (12, 2) (11, 4)' % (w1, w2))
    check(funds == 30000 - 20, 'the funds are %d, not 29980' % funds)
    # $10 does not pay for the 20 the rounds cost: nothing reloaded, nothing paid
    funds, w1, w2 = reload('short', 10)
    check(w1 == (3, 2) and w2 == (1, 4), 'with $10 the weapons are %s %s, not left at (3, 2) (1, 4)' % (w1, w2))
    check(funds == 10, 'with $10 the funds are %d after RELOAD ALL' % funds)


@test()
def mission_menu(ctx):
    """Escape in a mission opens its menu and the mission waits (nothing moves under it); Abort mission (down to
    the last item, Enter) ends the mission as Escape did: the debriefing"""
    r = ctx.run('menu', 36, start=SYN, every=500, inputs=TO_MISSION + [
        '27000:click@36000;40455', '27500:esc', '30000:e050', '30200:e050', '30400:e050', '30600:e050', '30800:e050', '30900:e050', '31200:enter'])
    a, b = r.at(28000), r.at(29500)
    same = sum(1 for p, q in zip(a.pix, b.pix) if p == q) / len(a.pix)
    check(same > 0.995, 'the mission did not wait under its menu: %s %s' % (name(a), name(b)))
    check(is_green_screen(r.at(34000)), 'no debriefing after Abort mission: ' + name(r.at(34000)))


@test()
def company_picker(ctx):
    """Configure Company shows every colour and logo in grids: a click on a colour beyond the game's 8 (gold) and on
    the sixth logo, then Accept, give the company the game's nearest colour (yellow, 4) and logo 5"""
    import struct
    dump = os.path.join(ctx.dir, 'mem.bin')

    def at(x, y):   # a point of the 320 x 200 screen
        return '%d;%d' % (x * 65536 // 320, y * 65536 // 200)
    ctx.run('pick', 17, start=SYN, extra=['--mem-dump', '16800:' + dump], inputs=SKIP_INTRO + [
        '10000:f1', '12000:move@' + at(261, 30), '12500:click@' + at(261, 30), '13500:move@' + at(234, 69),
        '14000:click@' + at(234, 69), '15000:move@' + at(40, 179), '15500:click@' + at(40, 179)])
    mem = open(dump, 'rb').read()
    company = 0x44e49c - 0x400000   # the player's (the first)
    check((mem[company + 0xf], mem[company + 0x10]) == (4, 5),
          'the company has colour %d and logo %d' % (mem[company + 0xf], mem[company + 0x10]))
    check(os.path.exists(os.path.join(ctx.user, 'company_colour.txt')), 'the colour chosen is not kept')


@test()
def save_load(ctx):
    """save a game named ABC in line 4 (1-3 hold the auto saves), then load it in a new run: the funds stored in the
    save show up"""
    save = ctx.run('first', 19, start=SYN, inputs=SKIP_INTRO + [
        '10000:f3', '12000:click@19600;%d' % LINE4,              # load/save, line 4
        '13000:del', '13300:del', '13600:del', '13900:del', '14200:del',   # "EMPTY"
        '14500:a', '14800:b', '15100:c', '15500:enter',
        '16500:click@19600;58700'])                             # SAVE
    path = os.path.join(ctx.user, 'Syndicate', '03.GAM')                   # the game's C:\SYND\SAVE
    check(os.path.exists(path), 'no save file Syndicate/03.GAM')
    data = bytearray(open(path, 'rb').read())
    check(data[:4] == b'ABC\0', 'the save is named %r' % bytes(data[:8]))
    check(struct.unpack_from('<I', data, 0x14)[0] == 30000, 'the funds in the save are not 30000')
    struct.pack_into('<I', data, 0x14, 12345)
    with open(path, 'wb') as f:
        f.write(data)
    team = ['click@29500;28800', 'click@8500;58500', 'click@8500;58700']   # map, brief, accept
    fresh = ctx.run('fresh', 24, start=SYN, user=os.path.join(ctx.dir, 'fresh_user'),
                    inputs=SKIP_INTRO + ['%d:%s' % (t, e) for t, e in zip((10000, 14000, 17000), team)])
    loaded = ctx.run('loaded', 30, start=SYN, inputs=SKIP_INTRO + [
        '10000:f3', '12000:click@19600;%d' % LINE4, '13000:click@8500;58700'] +   # line 4, LOAD
        ['%d:%s' % (t, e) for t, e in zip((16000, 20000, 23000), team)])
    a, b = fresh.last(), loaded.last()
    funds = (0.76, 0.19, 0.97, 0.26)
    check(a.region_signature(0.2, 0.0, 0.8, 0.12) == b.region_signature(0.2, 0.0, 0.8, 0.12),
          'not the team selection in both runs: %s %s' % (name(a), name(b)))
    check(a.region_signature(*funds) != b.region_signature(*funds),
          'the loaded funds look the same as a new game\'s: %s %s' % (name(a), name(b)))


@test()
def menu_company(ctx):
    """the newest auto save is loaded when the main menu first comes up, and the main menu shows its company: the
    logo in the company's colour (the save made on the Load/Save screen, then made an auto save in line 1 with
    colour 3, logo 5, $12345 and Western Europe (mission 1) played last)"""
    ctx.run('save', 19, start=SYN, inputs=SKIP_INTRO + [
        '10000:f3', '12000:click@19600;%d' % LINE4, '13000:del', '13300:del', '13600:del', '13900:del', '14200:del',
        '14500:a', '15500:enter', '16500:click@19600;58700'])
    folder = os.path.join(ctx.user, 'Syndicate')
    data = bytearray(open(os.path.join(folder, '03.GAM'), 'rb').read())
    data[:20] = b'AUTO 01/01 00:00'.ljust(20, b'\0')
    struct.pack_into('<I', data, 0x14, 12345)
    data[0x14 + 0xf], data[0x14 + 0x10], data[0x14 + 0xb7] = 3, 5, 1
    os.remove(os.path.join(folder, '03.GAM'))
    with open(os.path.join(folder, '00.GAM'), 'wb') as f:
        f.write(data)
    r = ctx.run('menu', 12, start=SYN, inputs=SKIP_INTRO)
    check('auto save loaded: AUTO 01/01 00:00' in r.log, 'the auto save was not loaded (see menu.log)')
    f = r.last()
    logo = sum(1 for y in range(int(0.17 * f.h), int(0.28 * f.h)) for x in range(int(0.17 * f.w), int(0.26 * f.w))
               if f.pix[y * f.w + x] & 0xFFFFFF == 0xFFA65D)
    check(logo > 40, 'no logo in the company\'s colour on the main menu: ' + name(f))


@test()
def save_name_colour(ctx):
    """a save left named EMPTY is named SAVE dd/mm hh:mm; the colour chosen (one of the 18 the game has not got:
    cyan) is in it (this version's part at its end: S64X, 1, 14), shows as its logo's on the Load/Save screen in
    a run without it, and is the player's again when it is loaded"""
    for run in ('save', 'again'):   # (saved over: still one part of this version's at its end)
        ctx.run(run, 16, start=SYN, extra=['--colour', '00E5FF'], inputs=SKIP_INTRO + [
            '10000:f3', '12000:click@19600;%d' % LINE4, '13500:click@19600;58700'])   # line 4, SAVE
    folder = os.path.join(ctx.user, 'Syndicate')
    data = open(os.path.join(folder, '03.GAM'), 'rb').read()
    check(data[:5] == b'SAVE ', 'the save is not named SAVE ...')
    check(len(data) == 28247 + 6 and data[-6:] == b'S64X\x01\x0e', 'the colour is not in the save: %r' % data[-6:])
    r = ctx.run('load', 18, start=SYN, every=500, inputs=SKIP_INTRO + [
        '10000:f3', '12000:click@19600;%d' % LINE4, '13500:click@8500;58700'])    # line 4, LOAD
    f = r.at(13000)
    cyan = sum(1 for p in f.pix if p & 0xFFFFFF == 0x00E5FF)
    check(cyan > 20, 'the save\'s logo is not cyan on the Load/Save screen: ' + name(f))
    with open(os.path.join(ctx.user, 'company_colour.txt')) as c:
        check(c.read().strip() == '14', 'the loaded save\'s colour is not the player\'s')


@test()
def sound_mission_end(ctx):
    """with the sound card (as the window runs the game): a mission ends and the game goes on to the world map
    (the DOS memory it frees then is in one piece: SOUND-1.DAT, 444 KB, finds its block)"""
    r = ctx.run('sound', 42, start=SYN.split()[0] + ' /c0 /iirq7 /idma1 /iio220',
                inputs=TO_MISSION + ['27000:click@36000;40455'] + abort(31000) + ['35000:enter'])
    check('not enough memory' not in r.log, 'the game ran out of memory after the mission (see sound.log)')
    check('auto save: AUTO' in r.log, 'no world map after the mission (see sound.log)')


@test()
def auto_save(ctx):
    """after a mission the world map saves the game in line 1 ("AUTO ..."); a save of the player found there moves
    to line 4, and a save the player makes in line 1 goes to line 4 too"""
    ctx.run('player', 19, start=SYN, inputs=SKIP_INTRO + [
        '10000:f3', '12000:click@19600;18000', '13000:x', '15500:enter', '16500:click@19600;58700'])  # line 1
    folder = os.path.join(ctx.user, 'Syndicate')
    saves = lambda: sorted(f for f in os.listdir(folder) if f.endswith('.GAM'))   # (not the colours beside them)
    check(saves() == ['03.GAM'], 'the save in line 1 is not in line 4: %s' % saves())
    os.rename(os.path.join(folder, '03.GAM'), os.path.join(folder, '00.GAM'))   # as saved before auto saves
    ctx.run('mission', 40, start=SYN, inputs=TO_MISSION + ['27000:click@36000;40455'] + abort(31000) + ['35000:enter'])
    check(saves() == ['00.GAM', '03.GAM'], 'the saves are %s' % saves())
    with open(os.path.join(folder, '00.GAM'), 'rb') as f:
        auto = f.read()
    with open(os.path.join(folder, '03.GAM'), 'rb') as f:
        moved = f.read()
    check(auto[:5] == b'AUTO ' and len(auto) == 28247 + 6 and auto[-6:-1] == b'S64X\x01',
          'line 1 is not an auto save (with this version\'s part): %r' % auto[:20])
    check(moved[:1] == b'X', 'line 4 is not the save of the player: %r' % moved[:20])


@test()
def minigun_squad(ctx):
    """MINIGUN SQUAD as the company name (here in a save, cheats apply when a game is loaded): all 18 agents get
    every mod at version 3 and 8 miniguns, and the funds stay"""
    ctx.run('save', 19, start=SYN, inputs=SKIP_INTRO + [
        '10000:f3', '12000:click@19600;%d' % LINE4, '13000:x', '15500:enter', '16500:click@19600;58700'])
    path = os.path.join(ctx.user, 'Syndicate', '03.GAM')
    data = bytearray(open(path, 'rb').read())
    data[20 + 0x11:20 + 0x11 + 14] = b'MINIGUN SQUAD\0'                # the company name
    with open(path, 'wb') as f:
        f.write(data)
    ctx.run('cheat', 24, start=SYN, inputs=SKIP_INTRO + [
        '10000:f3', '12000:click@19600;%d' % LINE4, '13000:click@8500;58700',                     # load line 4
        '16000:f3', '18000:click@19600;%d' % (LINE4 + 3930), '19000:z', '20500:enter', '21500:click@19600;58700'])
    with open(os.path.join(ctx.user, 'Syndicate', '04.GAM'), 'rb') as f:
        comp = f.read()[20:]
    for a in range(18):
        o = 0x11d + a * 40
        mods = struct.unpack_from('<H', comp, o + 3)[0]
        weapons = [struct.unpack_from('<H', comp, o + 10 + 4 * k)[0] for k in range(8)]
        check(mods & 0x1ffe == 0x1ffe, 'agent %d has the mods %04x' % (a, mods))
        check(weapons == [6] * 8, 'agent %d has the weapons %s' % (a, weapons))
    check(struct.unpack_from('<I', comp, 0)[0] == 30000, 'the funds changed')


@test()
def save_revolt(ctx):
    """American Revolt saves into a folder of its own, apart from Syndicate's (both name their saves 00.GAM...);
    a save in line 1 goes to line 4, as line 1 holds an auto save"""
    ctx.run('first', 19, start=r'DATADISK\MAIN.EXE /c0 /s', inputs=SKIP_INTRO + [
        '10000:f3', '12000:click@19600;18000', '13000:a', '15500:enter', '16500:click@19600;58700'])
    check(os.path.exists(os.path.join(ctx.user, 'American Revolt', '03.GAM')), 'no save file American Revolt/03.GAM')
    check(not os.path.exists(os.path.join(ctx.user, 'Syndicate')), 'American Revolt wrote into Syndicate/')


# ---- sound, built-in files, repeatability ----

@test()
def audio(ctx):
    """the intro music is not silent"""
    wav = os.path.join(ctx.dir, 'intro.wav')
    ctx.run('first', 12, start=SYN, extra=['--wav', wav])
    with open(wav, 'rb') as f:
        d = f.read()
    check(len(d) > 44 + 4 * 44100 * 5, 'the WAV holds %d bytes' % len(d))
    n = (len(d) - 44) // 2
    s = struct.unpack_from('<%dh' % n, d, 44)
    tail = s[4 * 44100 * 2:]                                    # after the first 4 seconds (stereo)
    rms = math.sqrt(sum(v * v for v in tail[::7]) / max(1, len(tail[::7])))
    check(rms > 300, 'the intro is (nearly) silent: RMS %.0f' % rms)


@test()
def builtin_files(ctx):
    """the game files read from the pack (as Syndicate64.exe reads its built-in ones) give the same game"""
    if not os.path.exists(PACK):
        print('    (no %s: skipped)' % os.path.relpath(PACK, frames.ROOT))
        return
    inputs = TO_MISSION + ['27000:click@36000;40455']
    a = ctx.run('folder', 30, start=SYN, inputs=inputs, user=os.path.join(ctx.dir, 'u1'))
    b = ctx.run('pack', 30, start=SYN, inputs=inputs, user=os.path.join(ctx.dir, 'u2'), extra=['--builtin', PACK])
    check('game files: built in' in b.log, 'the pack was not used')
    fa, fb = a.last(), b.last()
    check(same_pixels(fa, fb), 'the pack run differs from the folder run: %s %s' % (name(fa), name(fb)))


@test()
def repeatable(ctx):
    """two runs with the same input end on the same picture"""
    inputs = TO_MISSION + ['27000:click@36000;40455']
    a = ctx.run('a', 30, start=SYN, inputs=inputs, user=os.path.join(ctx.dir, 'u1'))
    b = ctx.run('b', 30, start=SYN, inputs=inputs, user=os.path.join(ctx.dir, 'u2'))
    check(same_pixels(a.last(), b.last()), 'the two runs differ: %s %s' % (name(a.last()), name(b.last())))


@test(slow=True)
def intro_length(ctx):
    """the Syndicate intro runs its full length, as on a real PC (about 2 minutes 6 seconds)"""
    r = ctx.run('first', 170, start=r'SYNDICAT\INTRO.EXE', every=5000, codes=(255,))   # the intro ends with 255
    tail = [l for l in r.log.splitlines() if l.startswith('exit ')]
    check(tail, 'no exit line in the log')
    ms = int(tail[-1].split()[3])
    check(120000 <= ms <= 140000, 'the intro took %.1f s' % (ms / 1000))


def main():
    args = sys.argv[1:]
    if '--list' in args:
        for n, fn, slow in TESTS:
            print('%-20s %s%s' % (n, (fn.__doc__ or '').strip().splitlines()[0] if fn.__doc__ else '',
                                  ' (slow)' if slow else ''))
        return 0
    quick = '--quick' in args
    names = [a for a in args if not a.startswith('--')]
    todo = [(n, fn) for n, fn, slow in TESTS if (n in names if names else not (quick and slow))]
    unknown = set(names) - {n for n, _, _ in TESTS}
    if unknown:
        print('unknown tests:', ', '.join(sorted(unknown)))
        return 2
    if not os.path.exists(frames.HEADLESS):
        print('%s is missing: build first' % os.path.relpath(frames.HEADLESS, frames.ROOT))
        return 2

    def one(item):
        n, fn = item
        t = time.time()
        try:
            fn(Ctx(n))
            return n, None, time.time() - t
        except Failure as e:
            return n, str(e), time.time() - t
        except Exception:
            return n, traceback.format_exc(), time.time() - t

    t0 = time.time()
    failed = 0
    workers = max(1, min(len(todo), (os.cpu_count() or 4) // 2))
    with concurrent.futures.ThreadPoolExecutor(workers) as pool:
        for n, err, secs in pool.map(one, todo):
            print('%-20s %s  (%.0f s)' % (n, 'ok' if err is None else 'FAILED', secs))
            if err:
                failed += 1
                print('    ' + err.replace('\n', '\n    '))
    print('%d of %d passed in %.0f s; frames and logs in %s' % (len(todo) - failed, len(todo), time.time() - t0,
                                                               os.path.relpath(OUT, frames.ROOT)))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
