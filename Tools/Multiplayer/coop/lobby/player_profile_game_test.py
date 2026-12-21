"""Throwaway -game test of the player profile menu in two processes (never in an editor); run_profile_test.sh starts it.

PROFILE_PHASE=first: both players start without a saved profile, change it from the LAN browser and from inside the
lobby, and leave. PROFILE_PHASE=again: new processes on the same files; the lobby must come up filled in.
COOPTEST lines in the log are the result. Widget names: CoPick_<Setting>_V<value> (a variant is unit * 4 + version),
the rest as in coop_lobby_game_test.py.
"""
import os
import re
import time

import unreal

ROLE = os.environ.get("COOP_ROLE", "host")
STEP_TIMEOUT = 120.0
SHOTS = os.environ.get("COOP_SHOTS", "D:/UE5Projects/RTS_Survival/Saved/Multiplayer/lobby_ui/")


def log(message):
    unreal.log_warning("COOPTEST %s %s" % (ROLE, message))


def live(kind):
    return [obj for obj in unreal.ObjectIterator(kind)
            if not obj.get_name().startswith("Default__") and unreal.SystemLibrary.is_valid(obj) and obj.get_world()]


def controller():
    players = live(unreal.PlayerController)
    return players[0] if players else None


def number(obj):
    match = re.search(r"_(\d+)$", obj.get_name())
    return int(match.group(1)) if match else -1


def on_screen(widget):
    """A rebuilt screen leaves its old widgets in memory; only those whose parents lead to a shown screen count."""
    top = widget
    while top.get_parent():
        top = top.get_parent()
    tree = top.get_outer()
    screen = tree.get_outer() if tree else None
    return isinstance(screen, unreal.UserWidget) and screen.is_in_viewport() and widget.is_visible()


def button(prefix):
    found = [b for b in live(unreal.Button)
             if re.fullmatch(re.escape(prefix) + r"(_\d+)?", b.get_name()) and on_screen(b)]
    return max(found, key=number) if found else None


def texts():
    return [str(t.get_text()) for t in live(unreal.TextBlock) if t.get_parent() and on_screen(t)]


def press(prefix):
    target = button(prefix)
    if not target or not target.get_is_enabled():
        return False
    log("press " + target.get_name())
    target.on_clicked.broadcast()
    return True


def press_last_option(prefix):
    """Picks the option with the highest value; the option names carry it."""
    found = {}
    for option in live(unreal.Button):
        match = re.match(re.escape(prefix) + r"_V(\d+)", option.get_name())
        if match and on_screen(option):
            found[int(match.group(1))] = match.group(0)
    return bool(found) and press(found[max(found)])


def console(command):
    unreal.SystemLibrary.execute_console_command(controller(), command)


# Every step is a callable that returns True when it is done; it is retried until then.
def do_press(prefix):
    return ("press " + prefix, lambda: press(prefix))


def do_hover(prefix):
    def hover():
        target = button(prefix)
        if target:
            target.on_hovered.broadcast()
        return bool(target)
    return ("hover " + prefix, hover)


def shot(label):
    def take():
        log("shot " + label)
        console("shot showui -nosuffix filename=%s%s_%s.png" % (SHOTS, ROLE, label.replace(" ", "_")))
        return True
    return ("shot " + label, take)


def wait(seconds):
    state = {}

    def done():
        state.setdefault("start", time.time())
        return time.time() - state["start"] > seconds
    return ("wait %s" % seconds, done)


def sees(text):
    return ("see '%s'" % text, lambda: any(text in t for t in texts()))


def note_enabled(prefix):
    def check():
        target = button(prefix)
        log("enabled %s = %s" % (prefix, target.get_is_enabled() if target else "missing"))
        return True
    return ("enabled " + prefix, check)


def find_lobby():
    """Refresh again whenever a finished search listed nothing."""
    if button("CoBtn_Join"):
        return True
    if any("No open lobbies found" in t or "Press REFRESH" in t for t in texts()):
        press("CoBtn_Refresh")
    return False


def unseen(text):
    def check():
        if any(text in t for t in texts()):
            raise RuntimeError("must not be on screen: " + text)
        return True
    return ("no '%s'" % text, check)


PHASE = os.environ.get("PROFILE_PHASE", "first")


def unit_list():
    found = [s for s in live(unreal.ScrollBox) if s.get_name().startswith("CoUnitList") and on_screen(s)]
    return max(found, key=number) if found else None


def variant_values():
    values = set()
    for pick in live(unreal.Button):
        match = re.match(r"CoPick_Variant_V(\d+)", pick.get_name())
        if match and on_screen(pick):
            values.add(int(match.group(1)))
    return sorted(values)


def unit_names():
    def note():
        values = variant_values()
        units = sorted({value // 4 for value in values})
        log("units %d, versions per unit %s" % (len(units), [sum(v // 4 == u for v in values) for u in units]))
        log("texts %s" % texts())
        return True
    return ("list the units", note)


def equip_last():
    """The lowest card, after scrolling to it: the list must stay where it is."""
    state = {"stage": 0}

    def step():
        area = unit_list()
        if state["stage"] == 0:
            area.scroll_to_end()
        elif time.time() - state["at"] < 1.0:
            return False
        elif state["stage"] == 1:
            state["offset"] = area.get_scroll_offset()
            press("CoPick_Variant_V%d" % (max(v // 4 for v in variant_values()) * 4 + 1))
        else:
            log("scroll before %.0f after %.0f" % (state["offset"], area.get_scroll_offset()))
            if state["offset"] <= 0 or abs(area.get_scroll_offset() - state["offset"]) > 1:
                raise RuntimeError("the list moved")
            return True
        state["stage"] += 1
        state["at"] = time.time()
        return False
    return ("equip the last unit", step)


def thumbs(count):
    """The lobby shows changed variants only as pictures; the row's name carries their number."""
    def step():
        return any(re.match(r"CoThumbs_S\d+_N%d$" % count, box.get_name()) and on_screen(box) for box in live(unreal.SizeBox))
    return ("see %d changed variants" % count, step)


def unhover(prefix):
    def step():
        button(prefix).on_unhovered.broadcast()
        return True
    return ("unhover " + prefix, step)


def pick(setting, value):
    """A negative value takes the last option, for lists whose values are card numbers."""
    option = "CoOpt_%s_S0" % setting
    choose = ("last of " + option, lambda: press_last_option(option)) if value < 0 else do_press("%s_V%d" % (option, value))
    return [do_press("CoDd_%s_S0" % setting), wait(1), choose, wait(1)]


LAST = -1
MENU = [wait(12), do_press("ButtonCoop"), sees("LAN GAMES"), wait(1.5)]
OPEN = [do_press("CoBtn_OpenProfile"), sees("PLAYER PROFILE"), wait(1.5)]
CLOSE = [do_press("CoBtn_Back"), wait(1.5)]
JOIN = [("find a lobby", find_lobby), wait(1), do_press("CoBtn_Join"), sees("2 of 2"), thumbs(4), sees("Orange")]
LEAVE = [do_press("CoBtn_Leave"), sees("LAN GAMES"), wait(3)]
if PHASE == "first":
    HOST = MENU + OPEN + [
        shot("fresh"), wait(1), unit_names(), do_press("CoPick_Faction_V3"), wait(1.5), unit_names(), shot("italian"), wait(1),
        do_press("CoPick_Faction_V2"), wait(1.5), unit_names(), shot("strike"), wait(1),
        do_press("CoPick_Commander_V4"), wait(1)] + pick("Colour", 1) + [do_press("CoPick_Variant_V1"), wait(1),
        shot("host profile"), wait(1)] + CLOSE + [
        sees("LAN GAMES"), shot("browser"), wait(1), do_press("CoBtn_Host"), sees("YOUR LOBBY"), thumbs(1), sees("Red"),
        wait(2), shot("host lobby"), sees("2 of 2"), thumbs(4), wait(2)] + OPEN + [
        do_press("CoPick_Variant_V5"), wait(1), shot("in lobby"), wait(1)] + CLOSE + [
        thumbs(2), wait(1), shot("host final"), sees("1 of 2"), sees("2 of 2"), thumbs(4), wait(2),
        shot("guest again"), sees("1 of 2"), wait(1)] + LEAVE
    GUEST = MENU + OPEN + [
        do_hover("CoPick_Commander_V7"), wait(1), shot("commander hover"), wait(1), unhover("CoPick_Commander_V7"),
        do_press("CoPick_Commander_V12"), wait(1), sees("Sky-Drop Quartermaster")] + pick("Colour", 5) + pick("Support", LAST) + [
        do_press("CoPick_Variant_V2"), wait(1), do_press("CoPick_Variant_V5"), wait(1), do_press("CoPick_Variant_V9"), wait(1),
        equip_last(), shot("scrolled"), wait(1)] + CLOSE + JOIN + [
        sees("Sky-Drop Quartermaster"), sees("Kar98k"), thumbs(2), wait(2), shot("guest lobby"), wait(1)] + OPEN + pick("Colour", 1) + CLOSE + [
        # Red is the host's: the seat keeps its colour and no refusal is shown.
        wait(2), sees("Orange"), unseen("already taken"), unseen("just changed"), shot("guest clash"), wait(1)] + OPEN + pick("Colour", 5) + CLOSE + LEAVE + JOIN + [
        wait(8)] + LEAVE
else:
    HOST = MENU + [do_press("CoBtn_Host"), sees("YOUR LOBBY"), thumbs(2), sees("Red"), sees("Strike"), wait(2),
                   thumbs(4), wait(3), shot("restarted"), sees("1 of 2"), wait(1)] + OPEN + [
        do_press("CoBtn_ResetVariants"), wait(1)] + CLOSE + [sees("All standard"), wait(1), shot("reset"), wait(1)] + LEAVE
    GUEST = MENU + JOIN + [sees("Sky-Drop Quartermaster"), sees("Kar98k"), wait(5), shot("restarted"), wait(2)] + LEAVE


class Driver:
    def __init__(self):
        self.steps = HOST if ROLE == "host" else GUEST
        self.index = 0
        self.began = time.time()
        self.last = 0.0
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def tick(self, _delta):
        # Four looks a second are enough; scanning every object each frame would slow the screen under test.
        if time.time() - self.last < 0.25 or not controller():
            return
        self.last = time.time()
        if self.index >= len(self.steps):
            self.finish("PASS")
            return
        name, step = self.steps[self.index]
        try:
            done = step()
        except Exception as error:
            log("script error at '%s': %s" % (name, error))
            self.finish("FAIL")
            return
        if done:
            log("ok   %s" % name)
            self.index += 1
            self.began = time.time()
        elif time.time() - self.began > STEP_TIMEOUT:
            log("stuck at '%s'; on screen: %s" % (name, texts()[:60]))
            console("shot showui -nosuffix filename=%s%s_stuck.png" % (SHOTS, ROLE))
            self.finish("FAIL")

    def finish(self, verdict):
        log("RESULT " + verdict)
        unreal.unregister_slate_post_tick_callback(self.handle)
        console("quit")


unreal.COOPTEST = Driver()
