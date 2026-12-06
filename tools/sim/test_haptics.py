# v10 haptics: per binding when (pressed / let go / both), where (as the source / left / right / both pads /
# grips / all) and long / double press levels; per mode haptics in every mode (stick zones, flick, edge, swipe,
# wheel, single button, region edge, triggers, gyro tilt / region, the physical D-pad) with where they play.
# Haptic events: "H level channels" - channels 1 left pad, 2 right pad, 3 both pads, 4 left grip, 8 right grip.
import math, sys, traceback
from simlib import *

LP_CH, RP_CH, PADS, LGRIP, RGRIP = 1, 2, 3, 4, 8


def haps(ev):
    return [tuple(int(x) for x in e.split()[-2:]) for e in ev.haptics()]


def sim_with(p, **st):
    s = Sim(); s.use(p, 0)
    if st: s.set(**st)
    s.run(20); return s


def tilt(fwd, side):
    a = math.radians(fwd); y, z = -8000, 14000
    y, z = y * math.cos(a) - z * math.sin(a), y * math.sin(a) + z * math.cos(a)
    b = math.radians(side); x = 0
    x, z = x * math.cos(b) - z * math.sin(b), x * math.sin(b) + z * math.cos(b)
    return dict(ax=int(x), ay=int(y), az=int(z))


# ------------------------------------------------------------- bindings
def bind_when_pressed_is_as_before():
    p = Profile(); p.bind('A', key('a'), haptic=2)
    s = sim_with(p)
    s.press('A'); ev = s.run(50); s.release('A'); ev2 = s.run(50)
    assert haps(ev) == [(2, RP_CH)] and haps(ev2) == [], (haps(ev), haps(ev2))


def bind_when_let_go():
    p = Profile(); p.bind('A', key('a'), haptic=2); p.btime('A', hap_when=1)
    s = sim_with(p)
    s.press('A'); ev = s.run(80)
    assert haps(ev) == [], "nothing when pressed"
    s.release('A'); ev = s.run(30)
    assert haps(ev) == [(2, RP_CH)], haps(ev)


def bind_when_both():
    p = Profile(); p.bind('A', key('a'), haptic=1); p.btime('A', hap_when=2)
    s = sim_with(p)
    s.press('A'); ev = s.run(80); s.release('A'); ev += s.run(30)
    assert haps(ev) == [(1, RP_CH), (1, RP_CH)], haps(ev)


def bind_where_every_place():
    want = {0: [(3, RP_CH)], 1: [(3, LP_CH)], 2: [(3, RP_CH)], 3: [(3, PADS)], 4: [(3, RGRIP)], 5: [(3, LGRIP | RGRIP), (3, PADS)]}
    for where, w in want.items():
        p = Profile(); p.bind('A', key('a'), haptic=3); p.btime('A', hap_where=where)
        s = sim_with(p)
        s.press('A'); ev = s.run(40); s.release('A'); s.run(20)
        assert haps(ev) == w, (where, haps(ev))
    # a left-side source: grips = the left grip
    p = Profile(); p.bind('DUP', key('w'), haptic=1); p.btime('DUP', hap_where=4)
    s = sim_with(p); s.press('DUP'); ev = s.run(40)
    assert haps(ev) == [(1, LGRIP)], haps(ev)


def bind_trigger_where_overrides_its_setting():
    p = Profile(); p.bind('LT_CLICK', key('a'), haptic=1); p.btime('LT_CLICK', hap_where=2)
    s = sim_with(p); s.press('LT_CLICK'); ev = s.run(40)
    assert haps(ev) == [(1, RP_CH)], haps(ev)


def bind_hold_and_double_levels():
    p = Profile(); p.bind('A', key('a'), key('b'), key('c'), mode=M_HOLD | M_DOUBLE, haptic=1)
    p.hapx('A', hold=4, double=3)                     # long: strong (3), double: click (2)
    s = sim_with(p)
    s.press('A'); ev = s.run(400); s.release('A'); s.run(400)
    assert haps(ev) == [(3, RP_CH)], ("long press: strong", haps(ev))
    s.press('A'); s.run(40); s.release('A'); ev = s.run(400)
    assert haps(ev) == [(1, RP_CH)], ("single: the binding's tick", haps(ev))
    s.press('A'); s.run(40); s.release('A'); s.run(60); s.press('A'); ev = s.run(60); s.release('A'); s.run(300)
    assert haps(ev) == [(2, RP_CH)], ("double: click", haps(ev))


def bind_hold_level_off_and_same():
    p = Profile(); p.bind('A', key('a'), key('b'), mode=M_HOLD, haptic=2); p.hapx('A', hold=1)
    s = sim_with(p); s.press('A'); ev = s.run(400); s.release('A'); s.run(50)
    assert haps(ev) == [], ("long press off", haps(ev))
    p = Profile(); p.bind('A', key('a'), key('b'), mode=M_HOLD, haptic=2)
    s = sim_with(p); s.press('A'); ev = s.run(400); s.release('A'); s.run(50)
    assert haps(ev) == [(2, RP_CH)], ("0 = as the binding", haps(ev))


def bind_release_press_uses_the_double_level():
    p = Profile(); p.bind('A', key('a'), (), key('c'), mode=M_RELEASE, haptic=1); p.hapx('A', double=4)
    s = sim_with(p); s.press('A'); ev = s.run(60); s.release('A'); ev2 = s.run(60)
    assert haps(ev) == [(1, RP_CH)] and haps(ev2) == [(3, RP_CH)], (haps(ev), haps(ev2))


def bind_turbo_let_go_plays_once():
    p = Profile(); p.bind('A', key('a'), mode=M_TURBO, haptic=1); p.btime('A', turbo=40, hap_when=1)
    s = sim_with(p); s.press('A'); ev = s.run(300)
    assert haps(ev) == [], "no repeats while held"
    s.release('A'); ev = s.run(40)
    assert haps(ev) == [(1, RP_CH)], haps(ev)
    p.btime('A', turbo=40, hap_when=0)
    s = sim_with(p); s.press('A'); ev = s.run(300); s.release('A')
    assert len(haps(ev)) >= 5, ("pressed: every repeat as before", haps(ev))


def bind_toggle_let_go():
    p = Profile(); p.bind('A', key('a'), mode=M_TOGGLE, haptic=2); p.btime('A', hap_when=1)
    s = sim_with(p); s.press('A'); ev = s.run(50); s.release('A'); ev2 = s.run(30)
    assert haps(ev) == [] and haps(ev2) == [(2, RP_CH)], (haps(ev), haps(ev2))


def bind_tap_source_let_go_after_the_tap():
    # a swipe is a tap: "let go" plays when its tap ends
    p = Profile(); p.analog(3, SWIPE, dz_in=3000); p.bind('RP_RIGHT', key('d'), haptic=2); p.btime('RP_RIGHT', hap_when=1)
    s = sim_with(p); s.press('RP_TOUCH'); s.run(5, rpx=-15000, rpy=0)
    s.set(rpx=15000, rpy=0)
    t_key_up = t_hap = None; down = False
    for t in range(100):
        ev = s.run(1)
        k = s.host()['kbd'][2:]
        if key('d') in k: down = True
        elif down and t_key_up is None: t_key_up = t
        if haps(ev):
            assert t_hap is None, "one haptic"
            t_hap = t
    assert down and t_key_up is not None and t_hap is not None and t_hap >= t_key_up, ("after the tap is let go", t_key_up, t_hap)


def bind_hapx_index_of_every_binding_kind():
    # the long press level is found for each kind of binding: shifted (sbind), shifted click, D-pad diagonal,
    # shifted diagonal, stick diagonal (xbind)
    def long_level(p, press):
        s = sim_with(p)
        for b in press[:-1]: s.press(b); s.run(30)
        s.press(press[-1]); ev = s.run(400); s.release(*press); s.run(100)
        return haps(ev)
    p = Profile(); p.shift(0, BTN['LB']); i = SHIFT_SRC.index(BTN['A'])
    p.bind('A', key('a'), key('b'), mode=M_HOLD, haptic=1, shifted_index=i); p.hapx('A', hold=4, shifted_index=i)
    assert long_level(p, ['LB', 'A'])[-1:] == [(3, RP_CH)], long_level(p, ['LB', 'A'])
    p = Profile(); p.shift(2, BTN['LB'], mode=MOUSE)
    p.bind('L3', key('a'), key('b'), mode=M_HOLD, haptic=1, shifted_click=True); p.hapx('L3', hold=4, shifted_click=True)
    assert long_level(p, ['LB', 'L3'])[-1:] == [(3, LP_CH)], long_level(p, ['LB', 'L3'])
    p = Profile(); p.diag(0, delay=0); p.bind('DP_UR', key('a'), key('b'), mode=M_HOLD, haptic=1); p.hapx('DP_UR', hold=4)
    assert long_level(p, ['DUP', 'DRIGHT'])[-1:] == [(3, LP_CH)], long_level(p, ['DUP', 'DRIGHT'])
    p = Profile(); p.diag(0, delay=0); p.shift(1, BTN['LB']); p.diag(0, delay=0, shifted=True)
    p.bind('DP_UR', key('a'), key('b'), mode=M_HOLD, haptic=1, shifted_diag=True); p.hapx('DP_UR', hold=4, shifted_diag=True)
    assert long_level(p, ['LB', 'DUP', 'DRIGHT'])[-1:] == [(3, LP_CH)], long_level(p, ['LB', 'DUP', 'DRIGHT'])


def v9_profile_keeps_its_haptics():
    # an older page's profile: binding haptics when pressed where the source is, mode haptics only where they
    # played before (a stale stick D-pad level from an earlier mouse mode stays silent)
    s = Sim()
    p = Profile(); p.bind('A', key('a'), haptic=2); p.analog(0, DPAD8, haptic=3, dz_in=2000); p.bind('LS_UP', key('w'))
    p.analog(2, GATES, haptic=1)
    old = bytearray(p.b[:3600]); old[1] = 9
    old[2056 + 6 * 0 + 5] = 0xFC                         # stray v10 bits in the btime flags: dropped
    for o in range(0, 3600, 40):
        assert s.feature(0xEE, "sc26re/rmp/0/%x" % o, bytes(old[o:o + 40]))[0] == 0
    assert s.feature(0xEF, "sc26re/rmp/0")[0] == 0
    d = s.download(0)
    assert d == v9_of(bytes(old)), "upgraded as v9_of says"
    assert d[256 + 8] == 0 and d[256 + 36 + 8] == 1 and d[2056 + 5] == 0, (d[256 + 8], d[256 + 44], d[2061])
    s.cfg("remap_profile", 0); s.cfg("remap_on", 1); s.run(10)
    s.press('A'); ev = s.run(40); s.run(5, lsx=0, lsy=30000); ev += s.run(40)
    assert haps(ev) == [(2, RP_CH)], haps(ev)


# ------------------------------------------------------------- modes
def stick_zone_haptics_8way():
    p = Profile(); p.analog(0, DPAD8, dz_in=2000, haptic=1)
    s = sim_with(p)
    ev = s.run(30, lsx=0, lsy=30000); ev += s.run(30, lsx=21000, lsy=21000); ev += s.run(30, lsx=30000, lsy=0)
    ev += s.run(30, lsx=0, lsy=0)
    assert haps(ev) == [(1, LP_CH)] * 3, ("up, up-right, right; not the centre", haps(ev))


def stick_zone_haptics_where():
    for where, ch in ((0, [(2, RP_CH)]), (1, [(2, RP_CH)]), (2, [(2, RGRIP)]), (3, [(2, RGRIP), (2, RP_CH)])):
        p = Profile(); p.analog(1, DPAD4, dz_in=2000, haptic=2 | where << 2)
        s = sim_with(p); ev = s.run(30, rsx=0, rsy=30000)
        assert haps(ev) == ch, (where, haps(ev))


def stick_zone_haptics_exclusive_and_single():
    p = Profile(); p.analog(0, DPAD8, dz_in=2000, haptic=1); p.diag(1, delay=0)
    s = sim_with(p)
    ev = s.run(30, lsx=0, lsy=30000); ev += s.run(30, lsx=21000, lsy=21000)
    assert haps(ev) == [(1, LP_CH)] * 2, haps(ev)
    p = Profile(); p.analog(1, SINGLE, dz_in=2000, haptic=3)
    s = sim_with(p)
    ev = s.run(30, rsx=0, rsy=30000); ev += s.run(30, rsx=30000, rsy=0); ev += s.run(30, rsx=0, rsy=0); ev += s.run(30, rsx=30000, rsy=0)
    assert haps(ev) == [(3, RP_CH)] * 2, ("each time it is pushed", haps(ev))


def stick_mode_haptic_off_is_silent():
    p = Profile(); p.analog(0, DPAD8, dz_in=2000, haptic=0 | 2 << 2)
    s = sim_with(p); ev = s.run(30, lsx=0, lsy=30000)
    assert haps(ev) == [], haps(ev)


def flick_haptics():
    p = Profile(); p.analog(1, FLICK, dz_in=8000, speed=100, haptic=1); p.anx(1, flick_deg=30)
    s = sim_with(p)
    ev = s.run(20, rsx=0, rsy=32000)
    assert haps(ev) == [(1, RP_CH)], ("the flick", haps(ev))
    ev = None
    hs = []
    for a in range(0, 95, 5):                      # turn 90 degrees: 3 more
        e = s.run(5, rsx=int(32000 * math.sin(math.radians(a))), rsy=int(32000 * math.cos(math.radians(a))))
        hs += haps(e)
    assert hs == [(1, RP_CH)] * 3, ("every 30 degrees", hs)
    p.anx(1, flick_deg=0)
    s = sim_with(p); s.run(20, rsx=0, rsy=32000); hs = []
    for a in range(0, 95, 5):
        hs += haps(s.run(5, rsx=int(32000 * math.sin(math.radians(a))), rsy=int(32000 * math.cos(math.radians(a)))))
    assert len(hs) == 3, ("0 = 30 degrees", hs)


def stick_edge_haptics():
    for mode in (PASS, XSTICK):
        p = Profile(); p.analog(0, mode, haptic=2)
        s = sim_with(p)
        ev = s.run(20, lsx=0, lsy=20000); ev += s.run(20, lsx=0, lsy=32767); ev += s.run(20, lsx=23170, lsy=23170)
        ev += s.run(20, lsx=0, lsy=29500); ev += s.run(20, lsx=0, lsy=32767)
        assert haps(ev) == [(2, LP_CH)], ("once at the edge, no tick moving along it or barely back", mode, haps(ev))
        ev = s.run(20, lsx=0, lsy=10000); ev += s.run(20, lsx=32767, lsy=0)
        assert haps(ev) == [(2, LP_CH)], ("again after coming back in", mode, haps(ev))


def pad_edge_haptics():
    for mode in (JOYSTICK, XSTICK):
        p = Profile(); p.analog(3, mode, haptic=1)
        s = sim_with(p); s.press('RP_TOUCH')
        ev = s.run(20, rpx=0, rpy=10000); ev += s.run(20, rpx=0, rpy=32767)
        assert haps(ev) == [(1, RP_CH)], (mode, haps(ev))
    p = Profile(); p.analog(2, MOUSEJOY, speed=100, haptic=1)
    s = sim_with(p); s.press('LP_TOUCH'); s.run(10, lpx=0, lpy=0)
    hs = []
    for k in range(40):
        hs += haps(s.run(2, lpx=-30000 + k * 1500, lpy=0))  # a fast swipe: full deflection
    assert hs and hs[0] == (1, LP_CH), hs


def swipe_and_wheel_haptics():
    p = Profile(); p.analog(2, SWIPE, dz_in=3000, haptic=2)
    s = sim_with(p); s.press('LP_TOUCH'); s.run(5, lpx=-15000, lpy=0)
    ev = s.run(30, lpx=15000, lpy=0)
    assert haps(ev) == [(2, LP_CH)], haps(ev)
    p = Profile(); p.analog(3, SCROLL, speed=30, haptic=1)
    s = sim_with(p); s.press('RP_TOUCH'); hs = []
    for a in range(0, 100, 5):
        hs += haps(s.run(4, rpx=int(20000 * math.sin(math.radians(a))), rpy=int(20000 * math.cos(math.radians(a)))))
    assert 2 <= len(hs) <= 4 and set(hs) == {(1, RP_CH)}, ("a step every 30 degrees", hs)


def pad_single_haptic():
    p = Profile(); p.analog(2, SINGLE, haptic=1)
    s = sim_with(p); s.press('LP_TOUCH'); ev = s.run(30, lpx=1000, lpy=1000); s.release('LP_TOUCH'); ev += s.run(30)
    s.press('LP_TOUCH'); ev += s.run(30)
    assert haps(ev) == [(1, LP_CH)] * 2, haps(ev)


def region_edge_haptics():
    p = Profile(); p.analog(1, REGION, haptic=1)
    s = sim_with(p)
    ev = s.run(20, rsx=10000, rsy=0); ev += s.run(20, rsx=32767, rsy=0); ev += s.run(20, rsx=0, rsy=32767)
    assert haps(ev) == [(1, RP_CH)], haps(ev)
    p = Profile(); p.analog(2, REGION, haptic=2)
    s = sim_with(p); s.press('LP_TOUCH'); ev = s.run(20, lpx=0, lpy=-32000)
    assert haps(ev) == [(2, LP_CH)], haps(ev)
    # gyro region: turning to the edge (60 degrees across: 30 to the edge)
    p = Profile(); p.gyx(mode=2); p.gyro_hap(1, 2)
    s = sim_with(p); ev = s.run(200, gz=-int(200 / 0.06103))  # 200 dps for 0.2 s = 40 degrees
    assert haps(ev) == [(1, LGRIP | RGRIP)], haps(ev)


def trigger_haptics():
    p = Profile(); p.trig_soft(0, 30); p.trig_hap(0, 1)
    s = sim_with(p)
    ev = s.run(30, tl=20000); s.press('LT_CLICK'); ev += s.run(30); s.release('LT_CLICK'); ev += s.run(30, tl=0)
    hs = haps(ev)
    assert len(hs) == 2 and all(h[0] == 1 for h in hs), ("soft pull and full pull", hs)
    s.cfg('trig_haptic', 0); s.run(5)
    ev = s.run(30, tl=20000); s.run(30, tl=0)
    assert haps(ev) == [(1, LGRIP)], ("default: the trig_haptic setting (grips)", haps(ev))
    p.trig_hap(0, 2, 1)
    s = sim_with(p); ev = s.run(30, tl=20000)
    assert haps(ev) == [(2, LP_CH)], ("this side's trackpad", haps(ev))
    p = Profile(); p.trig_soft(1, 30)
    s = sim_with(p); ev = s.run(30, tr=20000)
    assert haps(ev) == [], "off by default"


def gyro_tilt_haptics():
    p = Profile(); p.gyx(mode=1, tilt_dz=15, tilt_8way=1); p.gyro_hap(2, 1)
    s = sim_with(p, ax=0, ay=-8000, az=14000); s.run(30)
    ev = s.run(30, **tilt(25, 0)); ev += s.run(30, **tilt(25, 25)); ev += s.run(30, **tilt(0, 0))
    assert haps(ev) == [(2, PADS)] * 2, ("forward, then right", haps(ev))


def dpad_zone_haptics():
    p = Profile(); p.dpad_hap(1)
    s = sim_with(p)
    s.press('DUP'); ev = s.run(30); s.press('DRIGHT'); ev += s.run(30); s.release('DUP', 'DRIGHT'); ev += s.run(30)
    assert haps(ev) == [(1, LP_CH)] * 2, haps(ev)
    p = Profile(); p.shift(1, BTN['LB']); p.dpad_hap(1); p.dpad_hap(3, 2, shifted=True)
    s = sim_with(p); s.press('LB'); s.run(20); s.press('DUP'); ev = s.run(30)
    assert haps(ev) == [(3, LGRIP)], ("shifted: its own level and place", haps(ev))
    p = Profile(); p.diag(0, delay=30); p.dpad_hap(2)
    s = sim_with(p); s.press('DUP'); s.run(10); s.press('DRIGHT'); ev = s.run(60)
    assert haps(ev) == [(2, LP_CH)], ("exclusive: the diagonal only", haps(ev))


def existing_mode_haptics_get_where():
    p = Profile(); p.analog(2, GATES, dz_in=1500, haptic=1 | 2 << 2)
    s = sim_with(p); s.press('LP_TOUCH'); ev = s.run(30, lpx=20000, lpy=20000)
    assert haps(ev) == [(1, LGRIP)], haps(ev)
    p = Profile(); p.analog(0, MOUSE, speed=3000, haptic=1 | 3 << 2)
    s = sim_with(p); ev = s.run(200, lsx=32000, lsy=0)
    assert haps(ev) and haps(ev)[:2] == [(1, LGRIP), (1, LP_CH)], haps(ev)[:4]


def every_link():
    for mode in (0, 1, 2):
        p = Profile(); p.bind('A', key('a'), haptic=1); p.btime('A', hap_when=2, hap_where=3); p.analog(0, DPAD4, dz_in=2000, haptic=2)
        s = Sim(); s.transport(mode, 1 if mode == 1 else 0); s.use(p, 0); s.run(50)
        s.press('A'); ev = s.run(60); s.release('A'); ev += s.run(60); ev += s.run(30, lsx=0, lsy=30000)
        assert haps(ev) == [(1, PADS), (1, PADS), (2, LP_CH)], (mode, haps(ev))


tests = [v for k, v in list(globals().items()) if callable(v) and k[0].islower() and k not in
         ('haps', 'sim_with', 'tilt', 'key', 'v9_of', 'v10_step')
         and getattr(v, '__module__', None) == '__main__']
ok = bad = 0
for t in tests:
    try:
        t(); ok += 1; print("PASS", t.__name__)
    except Exception as e:
        bad += 1; print("FAIL", t.__name__, repr(e)); traceback.print_exc()
print(f"{ok} passed, {bad} failed")
sys.exit(1 if bad else 0)
