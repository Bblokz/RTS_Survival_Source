"""Three ideas. Every clip starts and ends in the pose of the sketch (at rest), so all clips join; sleep ends in its own still pose, waking plays it backwards at double speed."""
import numpy as np
from model import *
U = np.clip((GS - S0) / (1 - S0), 0, 1); BELL = np.sin(np.pi * U) ** 1.0; TIP = ss(.80, 1.0, GS); RAMP = ss(.02, 1.0, GS)
OUT = [np.array(v, float) / np.hypot(*v) for v in ((-.25, 1), (-1, .45), (1, .5), (-.62, -1), (.55, -1), (-1, -.35), (1, -.3))]        # where each column leans or falls
ORDER = {5: 0, 1: 1, 3: 2, 0: 3, 4: 4, 2: 5, 6: 6}                                                                                   # left to right through the sheaf
FALL = [1.75, 1.75, 1.75, 1.85, 1.85, 1.7, 1.7]


def tilt(i, angle, side=0.0):
    x, y = OUT[i]; return np.outer(angle, (-y, x, 0)) + np.outer(np.broadcast_to(side, GS.shape), (x, y, 0))


def rest(): return dict(om=np.zeros((G, 3)), stretch=np.ones(G), phi=np.zeros(G), net=np.ones(G), core=np.ones(G), stalk=np.ones(G), light=np.zeros(G), open=0.0)


def bump(a, b, c, d, t): return ss(a, b, t) * (1 - ss(c, d, t))


# ---------------------------------------------------------------- A: breathing cores
A_ST, A_D = 1.45, 5.2; IDLE_A = .30
LAMP_A = np.exp(-((U - .46) / .30) ** 2) * ss(0, .12, U)


def a_state(i, b, blow, lean=1.0, extra=0.0):
    """b = how full the lungs are, blow = how open the crown is."""
    c = rest(); c["core"] = 1 + (.30 * b - .10 * extra) * BELL; c["net"] = 1 + (.17 * b - .07 * extra) * BELL + .75 * blow * TIP; c["stretch"] = np.full(G, 1 + .045 * b - .02 * extra); c["phi"] = .22 * b * U
    c["om"] = tilt(i, .10 * b * lean * RAMP); c["light"] = (IDLE_A + (1 - IDLE_A) * b) * (LAMP_A * .97 + .03) ; c["open"] = .80 * blow; c["stalk"] = 1 + .10 * b * ss(0, .1, GS); return c


def a_loop(t):
    st, lamp = [], np.zeros(8)
    for i in range(NC):
        x = (t - ORDER[i] * A_ST) / A_D; b = bump(0, .50, .56, 1.0, x); w = bump(.44, .60, .66, .96, x); st.append(a_state(i, b, w)); lamp[i] = IDLE_A + (1 - IDLE_A) * b
    lamp[7] = .35; return st, lamp


def a_release(t):
    st, lamp = [], np.zeros(8)
    for i in range(NC):
        x = t - .05 * ORDER[i]; b = bump(0, 1.7, 1.9, 2.7, x) * 1.25; w = bump(1.7, 2.1, 2.7, 4.2, x) * 1.25; e = bump(2.2, 2.8, 2.9, 4.5, x); st.append(a_state(i, b, w, 1.3, e))
        st[-1]["light"] = np.minimum(st[-1]["light"], 1.0); lamp[i] = min(1.1, IDLE_A + (1 - IDLE_A) * b)
    lamp[7] = .35 + .5 * bump(0, 1.6, 2, 4, t); return st, lamp


def sleep_of(loop, dark_core):
    s0, l0 = loop(0.0)

    def sleep(t):
        out = 1 - ss(.1, 2.1, t); st = []
        for i in range(NC):
            c = {k: (v.copy() if hasattr(v, "copy") else v) for k, v in s0[i].items()}; x = t - .10 * ((i * 3) % 7) / 1.0 * .8
            e = ss(.35, 3.0, x) * 1.0 + .055 * bump(2.4, 2.9, 2.9, 3.4, x); f = ss(.2, 2.6, x)
            c["om"] = tilt(i, FALL[i] * e * ss(.06, .80, GS)); c["net"] = 1 - .30 * f * BELL; c["core"] = 1 - dark_core * f * BELL; c["stretch"] = np.full(G, 1 - .07 * f); c["phi"] = .55 * f * U
            if "thread" in c: c["thread"] = c["net"].copy()
            c["light"] = s0[i]["light"] * out * ss(-.25, .55, (1 - ss(0, 1.6, t)) * 1.0 - .55 * GS + .55); st.append(c)
        return st, l0 * out
    return sleep


# ---------------------------------------------------------------- B: rising light
B_ST, B_D = 1.38, 5.6


def b_state(i, h, power, blow, wide=1.0):
    """h = height of the climbing light (0 stalk .. 1 tip)."""
    c = rest(); d = GS - h; head = np.where(d > 0, np.exp(-(d / .070) ** 2), np.exp(-(d / .20) ** 2)); lump = np.exp(-((GS - h) / .11) ** 2) * power
    c["core"] = 1 + 1.35 * lump * ss(.04, .2, GS) * (1 - .5 * TIP); c["net"] = 1 + .20 * lump * wide * ss(.10, .3, GS) + 1.7 * blow * wide * TIP; c["stalk"] = 1 + .22 * lump * ss(0, .06, GS)
    c["light"] = .17 + np.minimum(head * power, 1.1) ; c["open"] = 1.15 * blow * wide; c["om"] = tilt(i, .06 * power * bump(-.1, .5, .7, 1.15, h) * RAMP, .03 * power * np.sin(5 * h) * RAMP * bump(-.1, .3, .7, 1.1, h)); return c


def b_loop(t):
    st, lamp = [], np.zeros(8); foot = 0
    for i in range(NC):
        x = (t - ORDER[i] * B_ST) / B_D; p = bump(0, .16, .84, .97, x); h = -.12 + 1.10 * ss(.02, 1.0, np.clip(x, 0, 1) * .5 / .84 * 1.0 + 0) * 2 if False else -.12 + 1.12 * np.clip((x - .08) / .76, 0, 1) ** 1.12
        w = bump(.66, .84, .86, 1.0, x); st.append(b_state(i, h, p, w)); lamp[i] = .16 + .84 * bump(0, .12, .16, .42, x); foot += bump(0, .12, .14, .40, x)
    lamp[7] = .85 + .25 * min(foot, 1); return st, lamp


def b_release(t):
    st, lamp = [], np.zeros(8)
    for i in range(NC):
        x = t - .06 * ORDER[i]; p = bump(.2, .8, 2.7, 3.4, x) * 1.1; h = -.12 + 1.12 * np.clip((x - .5) / 1.9, 0, 1) ** 1.25; w = bump(1.8, 2.5, 2.8, 4.4, x); st.append(b_state(i, h, p, w, 1.35)); lamp[i] = .16 + bump(0, .7, .9, 2.2, x)
    lamp[7] = .85 + .4 * bump(0, .7, 1.0, 3.0, t); return st, lamp


# ---------------------------------------------------------------- C: swaying sheaf
TC = 12.0


def c_state(i, a, side, turn, wide, glow, wave):
    c = rest(); c["om"] = np.outer(RAMP, np.array([a * .28, side * .30, 0])); c["phi"] = turn * U; c["net"] = 1 + wide * BELL; c["thread"] = 1 + .8 * wide * BELL
    c["light"] = glow * (.62 + .38 * np.cos(TAU * (1.2 * GS - wave))) * (1 - .55 * U); c["stretch"] = np.full(G, 1 + .04 * wide / .2 * .5); c["open"] = 1.6 * max(wide, 0); return c


def c_loop(t):
    x = t / TC; th = TAU * x - .75 * np.sin(TAU * x); st, lamp = [], np.zeros(8); f = lambda g, d: g(th - d) - g(-d)
    for i in range(NC):
        d = .16 * ORDER[i]; side, a = f(np.sin, d) * .95, .5 * f(np.cos, d); w = .5 - .5 * np.cos(th); w2 = np.sin(th - d) - np.sin(-d)
        wide = .23 * np.sin(th * 2 - 2 * d) * np.sin(th / 2) ** 2; turn = .95 * w2; glow = .78 + 1.7 * wide + .10 * w
        st.append(c_state(i, a, side, turn, wide, glow, round(1) * th / TAU)); lamp[i] = .7 * glow
    lamp[7] = .5 + .15 * w; return st, lamp


def c_release(t):
    st, lamp = [], np.zeros(8)
    for i in range(NC):
        x = t - .06 * ORDER[i]; wr = bump(0, 1.6, 1.7, 2.8, x); sp = bump(1.7, 2.9, 3.0, 4.4, x); sw = bump(3.0, 3.7, 3.7, 4.55, x) * .6
        s_ = c_state(i, .25 * wr - .3 * sp, .30 * wr - .45 * sp + .12 * sw, 1.25 * wr - .5 * sp + .2 * sw, -.24 * wr + .30 * sp - .04 * sw, .78 + .10 * wr + .45 * bump(1.7, 2.4, 2.5, 4.4, x), 0.0); st.append(s_); lamp[i] = .55 + .5 * sp
    lamp[7] = .5 + .5 * bump(1.8, 2.4, 2.6, 4.4, t); return st, lamp


IDEAS = dict(A=(a_loop, 14.0, a_release, 5.0, sleep_of(a_loop, .45), 4.0), B=(b_loop, 14.0, b_release, 5.0, sleep_of(b_loop, .35), 4.0), C=(c_loop, TC, c_release, 5.0, sleep_of(c_loop, .3), 4.0))
# haze leaves the crowns: (seconds in the clip, column, size, how lit)
HAZE = dict(A=([(ORDER[i] * A_ST + .56 * A_D, i, 1.0, .8) for i in range(NC)], [(1.95 + .05 * ORDER[i], i, 1.7, 1.0) for i in range(NC)]),
            B=([(ORDER[i] * B_ST + .82 * B_D, i, 1.0, 1.0) for i in range(NC)], [(2.35 + .06 * ORDER[i], i, 1.8, 1.0) for i in range(NC)]),
            C=([(2.2 + .3 * ORDER[i] + (6.2 if ORDER[i] % 2 else 0), i, .9, .3) for i in range(NC)], [(2.15 + .06 * ORDER[i], i, 1.7, .5) for i in range(NC)]))
