# Exclusive diagonals (profile v9): in 8-way the four diagonals are inputs of their own on the physical
# D-pad, the sticks and the trackpads; a diagonal holds neither of its directions. Width (sticks / pads)
# and delay (a new zone takes over once held that long; the D-pad's second button joins the first one's
# wait; letting go is at once; leaving a diagonal never flashes the direction left over).
import math, sys, traceback
from simlib import *

W, A, S, D = key('w'), key('a'), key('s'), key('d')
K1, K2, K3, K4 = key('1'), key('2'), key('3'), key('4')
DIAG_KEYS = (K1, K2, K3, K4)                  # up-right, down-right, down-left, up-left


def held(s):
    return set(b for b in s.host()['kbd'][2:] if b)


def dpad_profile(delay=30, on=True, four=0, bind_dirs=True, bind_diags=(True, True, True, True)):
    p = Profile('dp')
    p.dpad4(four)
    if bind_dirs:
        p.bind('DUP', W); p.bind('DDOWN', S); p.bind('DLEFT', A); p.bind('DRIGHT', D)
    for k, on_k in enumerate(bind_diags):
        if on_k: p.bind(78 + k, DIAG_KEYS[k])
    p.diag(0, on=on, delay=delay)
    return p


def sim_with(p):
    s = Sim(); s.use(p, 0); s.run(20); return s


def stick_at(deg, r=32767):
    """left stick pushed towards deg (0 = up, clockwise)"""
    a = math.radians(deg)
    return dict(lsx=int(round(r * math.sin(a))), lsy=int(round(r * math.cos(a))))


def stick_profile(width=0, delay=0, on=True, mode=DPAD8, i=0):
    p = Profile('st')
    p.analog(i, mode, dz_in=2000)
    base = 30 + 4 * i
    p.bind(base, W); p.bind(base + 1, S); p.bind(base + 2, A); p.bind(base + 3, D)
    for k in range(4): p.bind(70 + 4 * i + k, DIAG_KEYS[k])
    p.diag(1 + i, on=on, width=width, delay=delay)
    return p


# ---------------------------------------------------------------- D-pad
def dpad_cardinal_waits_the_delay():
    s = sim_with(dpad_profile(delay=30))
    s.press('DUP'); s.run(20)
    assert held(s) == set(), "nothing before the delay"
    s.run(12)
    assert held(s) == {W}, held(s)
    s.release('DUP'); s.run(1)
    assert held(s) == set(), "let go at once"


def dpad_second_button_joins_the_wait():
    s = sim_with(dpad_profile(delay=30))
    s.press('DUP'); s.run(10)
    s.press('DRIGHT'); ev = s.run(15)
    assert held(s) == set() and W not in sum(ev.kbd(), ()), "no up while waiting"
    ev = s.run(8)  # 33 ms from the first button: the diagonal, timed from the first press
    assert held(s) == {K1}, held(s)
    assert not any(W in k or D in k for k in ev.kbd()), ev.kbd()


def dpad_leaving_a_diagonal_does_not_flash_a_direction():
    s = sim_with(dpad_profile(delay=30))
    s.press('DUP', 'DRIGHT'); s.run(40)
    assert held(s) == {K1}
    s.release('DRIGHT'); ev = s.run(15)
    s.release('DUP'); ev += s.run(20)
    seen = set(sum(ev.kbd(), ()))
    assert W not in seen and D not in seen, ev.kbd()
    assert held(s) == set()


def dpad_diagonal_to_direction_after_the_delay():
    s = sim_with(dpad_profile(delay=30))
    s.press('DUP', 'DRIGHT'); s.run(40)
    s.release('DRIGHT'); s.run(25)
    assert held(s) == {K1}, "the diagonal stays while the change waits"
    s.run(10)
    assert held(s) == {W}, held(s)


def dpad_all_four_diagonals():
    for k, pair in enumerate((('DUP', 'DRIGHT'), ('DDOWN', 'DRIGHT'), ('DDOWN', 'DLEFT'), ('DUP', 'DLEFT'))):
        s = sim_with(dpad_profile(delay=30))
        s.press(*pair); s.run(35)
        assert held(s) == {DIAG_KEYS[k]}, (pair, held(s))


def dpad_long_delays():
    # 100 ms (the default, tried on the pad) and 200 ms (the slider's end): same rules, longer wait
    for delay in (100, 200, 255):
        s = sim_with(dpad_profile(delay=delay))
        s.press('DUP'); s.run(delay // 2)
        s.press('DRIGHT'); ev = s.run(delay // 2 - 5)
        assert held(s) == set() and not ev.kbd(), (delay, ev.kbd())
        s.run(10)
        assert held(s) == {K1}, (delay, held(s))
        s.release('DRIGHT'); ev = s.run(delay - 10); s.release('DUP'); ev += s.run(20)
        assert W not in set(sum(ev.kbd(), ())) and held(s) == set(), (delay, ev.kbd())


def dpad_delay_zero_acts_at_once():
    s = sim_with(dpad_profile(delay=0))
    s.press('DUP'); s.run(1)
    assert held(s) == {W}
    s.press('DRIGHT'); s.run(1)
    assert held(s) == {K1}, "the diagonal replaces up at once"


def dpad_empty_diagonal_takes_its_zone_and_fires_nothing():
    s = sim_with(dpad_profile(delay=30, bind_diags=(False, True, True, True)))
    s.press('DUP', 'DRIGHT'); ev = s.run(60)
    assert held(s) == set(), held(s)
    assert not ev.kbd() or all(k == () for k in ev.kbd()), ev.kbd()
    assert not s.out_btn('DUP') and not s.out_btn('DRIGHT'), "nothing reaches Steam either"


def dpad_unbound_directions_reach_steam_filtered():
    s = sim_with(dpad_profile(delay=30, bind_dirs=False))
    s.press('DUP'); s.run(10)
    assert not s.out_btn('DUP'), "waits the delay"
    s.run(25)
    assert s.out_btn('DUP')
    s.press('DRIGHT'); s.run(40)
    assert not s.out_btn('DUP') and not s.out_btn('DRIGHT'), "a diagonal is not two directions"
    assert held(s) == {K1}


def dpad_off_keeps_the_old_8way():
    s = sim_with(dpad_profile(on=False))
    s.press('DUP'); s.run(1)
    assert held(s) == {W}, "no delay when off"
    s.press('DRIGHT'); s.run(1)
    assert held(s) == {W, D}, held(s)


def dpad_4way_ignores_the_switch():
    s = sim_with(dpad_profile(four=1))
    s.press('DUP'); s.run(1)
    s.press('DRIGHT'); s.run(40)
    assert held(s) == {W}, held(s)


def dpad_diagonal_binding_modes():
    # long press and toggle on diagonals, per binding timing of a D-pad diagonal (v9 dpdiag_bt)
    p = dpad_profile(delay=0)
    p.bind('DP_UR', K1, key('5'), mode=M_HOLD)
    p.btime('DP_UR', hold=100)
    p.bind('DP_DL', K3, mode=M_TOGGLE)
    s = sim_with(p)
    s.press('DUP', 'DRIGHT'); s.run(60)
    assert held(s) == set(), "long press waits"
    s.run(60)
    assert held(s) == {key('5')}, held(s)
    s.release('DUP', 'DRIGHT'); s.run(30)
    s.press('DDOWN', 'DLEFT'); s.run(5); s.release('DDOWN', 'DLEFT'); s.run(30)
    assert held(s) == {K3}, "toggled on"
    s.press('DDOWN', 'DLEFT'); s.run(5); s.release('DDOWN', 'DLEFT'); s.run(30)
    assert held(s) == set(), "toggled off"


def dpad_shifted_diagonals():
    p = dpad_profile(delay=0)
    p.shift(1, BTN['LB'])                        # D-pad group shifted by LB, 8-way
    p.diag(0, on=True, delay=0, shifted=True)
    p.bind('DP_UR', key('x'), shifted_diag=True)
    for k, src in enumerate((13, 10, 12, 11)):
        p.bind(src, key('e'), shifted_index=4 + k)
    s = sim_with(p)
    s.press('DUP', 'DRIGHT'); s.run(5)
    assert held(s) == {K1}
    s.press('LB'); s.run(5)
    assert held(s) == {key('x')}, held(s)
    s.release('DRIGHT'); s.run(5)
    assert held(s) == {key('e')}, "shifted up"
    s.release('LB'); s.run(5)
    assert held(s) == {W}, held(s)


def dpad_shifted_not_exclusive_holds_both():
    p = dpad_profile(delay=0)
    p.shift(1, BTN['LB'])
    for k, src in enumerate((13, 10, 12, 11)):
        p.bind(src, (W, S, A, D)[k], shifted_index=4 + k)
    s = sim_with(p)
    s.press('LB'); s.run(3)
    s.press('DUP', 'DRIGHT'); s.run(5)
    assert held(s) == {W, D}, held(s)


def dpad_layer_diagonal():
    p = dpad_profile(delay=0)
    p.bind('A', LAYER + 1)
    l = Profile('layer'); l.bind('DP_UR', key('z'))
    s = Sim(); s.upload(1, l); s.use(p, 0); s.run(20)
    s.press('DUP', 'DRIGHT'); s.run(3)
    assert held(s) == {K1}
    s.press('A'); s.run(5)
    assert held(s) == {key('z')}, held(s)


# ---------------------------------------------------------------- sticks
def stick_width_45_splits_in_eight():
    for deg, want in ((0, W), (20, W), (25, K1), (45, K1), (65, K1), (70, D), (180, S), (225, K3), (315, K4)):
        s = sim_with(stick_profile())
        s.run(3, **stick_at(deg))
        assert held(s) == {want}, (deg, held(s))


def stick_width_wide_and_narrow():
    for width, deg, want in ((80, 10, K1), (80, 4, W), (10, 41, K1), (10, 39, W), (10, 49, K1), (10, 51, D)):
        s = sim_with(stick_profile(width=width))
        s.run(3, **stick_at(deg))
        assert held(s) == {want}, (width, deg, held(s))


def stick_dead_zone_is_none():
    s = sim_with(stick_profile())
    s.run(3, **stick_at(45, r=4000))
    assert held(s) == set()


def stick_delay_new_zone_takes_over_when_held():
    s = sim_with(stick_profile(delay=50))
    s.run(60, **stick_at(0))
    assert held(s) == {W}
    s.run(30, **stick_at(45))
    assert held(s) == {W}, "the diagonal waits"
    s.run(25)
    assert held(s) == {K1}
    # passing through a zone faster than the delay never fires it
    ev = s.run(20, **stick_at(90)); ev += s.run(20, **stick_at(135)); ev += s.run(60, **stick_at(180))
    assert D not in set(sum(ev.kbd(), ())), "right only passed"
    assert held(s) == {S}, held(s)
    s.run(1, lsx=0, lsy=0)
    assert held(s) == set(), "back to the centre at once"


def stick_long_delays():
    # 100 ms (the page's default) and 255 ms (the most): a zone needs that long, back to the centre at once
    for delay in (100, 255):
        s = sim_with(stick_profile(delay=delay))
        ev = s.run(delay - 5, **stick_at(45))
        assert held(s) == set() and not ev.kbd(), (delay, ev.kbd())
        s.run(10)
        assert held(s) == {K1}, (delay, held(s))
        s.run(1, lsx=0, lsy=0)
        assert held(s) == set(), delay


def stick_right_stick_and_off():
    s = sim_with(stick_profile(i=1))
    s.run(3, rsx=23170, rsy=-23170)
    assert held(s) == {K2}, held(s)
    s = sim_with(stick_profile(on=False))
    s.run(3, **stick_at(45))
    assert held(s) == {W, D}, "off: both directions"


def stick_4way_ignores_the_switch():
    s = sim_with(stick_profile(mode=DPAD4))
    s.run(3, **stick_at(40))
    assert held(s) == {W}, held(s)


def stick_radial_menu_keeps_its_slices():
    p = stick_profile()
    p.analog(0, RADIAL, dz_in=2000); p.anx(0, slices=8)
    s = sim_with(p)
    s.run(5, **stick_at(45)); ev = s.run(5, lsx=0, lsy=0)
    assert ev.taps(K1) == 1, ev.kbd()


def stick_shifted_diagonals():
    p = stick_profile()
    p.shift(2, BTN['LB'], mode=DPAD8, dz_in=2000)
    p.diag(1, on=True, shifted=True)
    p.bind('LS_UR', key('x'), shifted_diag=True)
    s = sim_with(p)
    s.run(3, **stick_at(45))
    assert held(s) == {K1}
    s.press('LB'); s.run(3)
    assert held(s) == {key('x')}, held(s)
    s.release('LB'); s.run(3)
    assert held(s) == {K1}


def stick_shifted_radial_keeps_the_normal_slices():
    p = stick_profile()
    p.shift(2, BTN['LB'], mode=RADIAL, dz_in=2000)
    p.anx(4 + 2, slices=8)
    p.bind('LS_UR', key('x'), shifted_diag=True)
    s = sim_with(p)
    s.press('LB'); s.run(3)
    s.run(5, **stick_at(45)); ev = s.run(5, lsx=0, lsy=0)
    assert ev.taps(K1) == 1 and ev.taps(key('x')) == 0, ev.kbd()


def stick_ring_first_with_a_diagonal():
    p = stick_profile()
    p.analog(0, DPAD8, flags=8, dz_in=2000, ring=8600)
    p.bind(60, 0xE1)
    s = sim_with(p)
    seq = []
    for r in (8000, 20000, 32767, 32767):
        seq += s.run(1, **stick_at(45, r=r)).kbd()
    assert seq == [(K1,), (0xE1,), (K1, 0xE1)], seq


# ---------------------------------------------------------------- trackpads
def pad_diagonals_are_the_gates():
    p = Profile('pad')
    p.analog(2, DPAD8, dz_in=1500, haptic=1)
    p.bind('LP_UP', W); p.bind('LP_RIGHT', D)
    p.bind('LP_G1', K1); p.bind('LP_G3', K2); p.bind('LP_G2', K3); p.bind('LP_G0', K4)
    p.diag(3, on=True, width=30)
    s = sim_with(p)
    s.press('LP_TOUCH')
    for deg, want in ((45, K1), (135, K2), (225, K3), (315, K4), (25, W), (65, D)):
        a = math.radians(deg)
        s.run(3, lpx=int(20000 * math.sin(a)), lpy=int(20000 * math.cos(a)))
        assert held(s) == {want}, (deg, held(s))
    s.release('LP_TOUCH'); s.run(2)
    assert held(s) == set()


def pad_zone_ticks():
    p = Profile('pad')
    p.analog(3, DPAD8, dz_in=1500, haptic=1)
    p.diag(4, on=True)
    s = sim_with(p)
    s.press('RP_TOUCH')
    ev = s.run(25, rpx=0, rpy=20000)
    ev += s.run(25, rpx=14000, rpy=14000)
    ev += s.run(25, rpx=20000, rpy=0)
    assert len(ev.haptics()) == 3, ev.haptics()


def pad_shifted_gates():
    p = Profile('pad')
    p.analog(2, DPAD8, dz_in=1500)
    p.bind('LP_G1', K1)
    p.diag(3, on=True)
    p.shift(4, BTN['LB'], mode=DPAD8, dz_in=1500)
    p.diag(3, on=True, shifted=True)
    p.bind('LP_G1', key('x'), shifted_index=SHIFT_SRC.index(47))
    s = sim_with(p)
    s.press('LP_TOUCH'); s.run(3, lpx=14000, lpy=14000)
    assert held(s) == {K1}
    s.press('LB'); s.run(3)
    assert held(s) == {key('x')}, held(s)


# ---------------------------------------------------------------- profile
def v9_area_survives_save_and_reboot():
    p = dpad_profile(delay=42)
    p.diag(1, width=33, delay=7, shifted=True)
    p.bind('LS_UR', key('x'), shifted_diag=True)
    p.btime('DP_DL', hold=120)
    s = Sim(); s.upload(2, p)
    assert s.download(2) == bytes(p.b)
    s.reboot(); s.run(5)
    assert s.download(2) == bytes(p.b), "loaded back at boot"


def v8_upload_turns_the_diagonals_off():
    s = Sim()
    p = dpad_profile(delay=30)
    s.upload(0, p)
    old = bytearray(p.b[:3232]); old[1] = 8
    for o in range(0, 3232, 40):
        assert s.feature(0xEE, "sc26re/rmp/0/%x" % o, bytes(old[o:o + 40]))[0] == 0
    assert s.feature(0xEF, "sc26re/rmp/0")[0] == 0
    d = s.download(0)
    assert d[1] == 10 and d[3232:3600] == bytes(368), "v9 area cleared"
    s.cfg("remap_profile", 0); s.cfg("remap_on", 1); s.run(10)
    s.press('DUP', 'DRIGHT'); s.run(5)
    assert held(s) == {W, D}, held(s)


def every_link_dpad_diagonal():
    for mode in (0, 1, 2):
        s = Sim(); s.transport(mode, 1 if mode == 1 else 0); s.use(dpad_profile(delay=30), 0); s.run(50)
        s.press('DUP', 'DRIGHT'); s.run(80)
        assert K1 in held(s) or K1 in s.host()['kbd'], (mode, s.host())
        s.release('DUP', 'DRIGHT'); s.run(80)
        assert K1 not in s.host()['kbd'][2:], (mode, s.host())


tests = [v for k, v in list(globals().items()) if callable(v) and k[0].islower() and k not in
         ('held', 'dpad_profile', 'sim_with', 'stick_at', 'stick_profile', 'key', 'v9_of', 'tag_of')
         and getattr(v, '__module__', None) == '__main__']
ok = bad = 0
for t in tests:
    try:
        t(); ok += 1; print("PASS", t.__name__)
    except Exception as e:
        bad += 1; print("FAIL", t.__name__, repr(e)); traceback.print_exc()
print(f"{ok} passed, {bad} failed")
sys.exit(1 if bad else 0)
