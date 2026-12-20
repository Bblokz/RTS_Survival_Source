"""Throwaway -game test of the co-op screens, driven through their own buttons in two processes (never in an editor).

run_coop_lobby_test.sh starts the host, then the guest, each with:
  -game -windowed -ResX=1280 -ResY=720 -ExecCmds="py <this file>", and env COOP_ROLE=host|guest

Host:  main menu COOP -> name dialog -> browser -> HOST -> lobby -> waits for the guest -> difficulty and personality dropdowns
       -> logs whether READY and START are enabled -> waits for the guest to leave -> LEAVE -> menu.
Guest: main menu COOP -> name dialog -> REFRESH until a lobby is listed -> JOIN -> commander, colour and infantry dropdowns -> LEAVE.
COOPTEST lines in the log are the result; `shot showui` screenshots land in Saved/Multiplayer/lobby_ui/.
Widget names: CoBtn_<Action>_N, CoDd_<Setting>_S<seat>_N, CoOpt_<Setting>_S<seat>_V<value>_N, popup CoDdPopup_N.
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


def give_name():
    """The first visit asks for a name; run_coop_lobby_test.sh gives each process its own empty settings file."""
    boxes = [b for b in live(unreal.EditableTextBox) if b.get_name().startswith("CoNameBox") and on_screen(b)]
    if not boxes:
        return False
    max(boxes, key=number).set_text("Test " + ROLE)
    return press("CoBtn_AcceptName")


OPEN_MENU = [wait(12), do_press("ButtonCoop"), sees("YOUR NAME"), wait(1), shot("name"), wait(1), ("give a name", give_name),
             sees("Test " + ROLE), sees("LAN GAMES"), wait(1.5)]
HOST = OPEN_MENU + [
    shot("browser"), wait(2), do_press("CoBtn_Host"), sees("YOUR LOBBY"), wait(3), shot("host alone"),
    sees("2 of 2"), wait(8),
    do_press("CoDd_Personality_S0"), wait(1.5), shot("personality list"), wait(1), do_press("CoOpt_Personality_S0_V1"),
    sees("Aggressive"), wait(1), do_press("CoDd_Difficulty_S0"), wait(1), do_press("CoOpt_Difficulty_S0_V2"),
    sees("Hard"), wait(1), note_enabled("CoBtn_Ready"), note_enabled("CoBtn_Start"), shot("host final"),
    sees("1 of 2"), wait(1), shot("guest left"), wait(1), do_press("CoBtn_Leave"), sees("LAN GAMES"), wait(3), do_press("CoBtn_Back"),
    ("menu is back", lambda: bool(button("ButtonCoop")) and not button("CoBtn_Host")),
    wait(3), shot("menu after leave"), wait(2)]
GUEST = OPEN_MENU + [
    ("find a lobby", find_lobby), wait(1), shot("listing"), wait(1), do_press("CoBtn_Join"), sees("2 of 2"), wait(3),
    do_press("CoDd_Commander_S2"), wait(1.5), shot("commander list"), wait(1), do_hover("CoOpt_Commander_S2_V4"), wait(0.5), shot("commander abilities"), wait(1), do_press("CoOpt_Commander_S2_V3"),
    sees("Barrage Marshal"), wait(1), do_press("CoDd_Colour_S2"), wait(1.5), shot("colour list"),
    # The host's two changes rebuild this screen while the list is open; the list must survive both.
    sees("Aggressive"), sees("Hard"), wait(1), shot("colour list after host change"), wait(1),
    do_press("CoOpt_Colour_S2_V5"), sees("Orange"), wait(1), do_press("CoDd_Support_S2"), wait(1),
    ("pick the other infantry", lambda: press_last_option("CoOpt_Support_S2")), sees("Kar98k"), wait(14), shot("guest final"), wait(2),
    do_press("CoBtn_Leave"), sees("LAN GAMES"), wait(3), do_press("CoBtn_Back"),
    ("menu is back", lambda: bool(button("ButtonCoop")) and not button("CoBtn_Host")), wait(3), shot("guest after leave"), wait(2)]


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
