"""Test of the skirmish lobby in a -game process of its own, pressed through its own buttons. Start it with
run_lobby_test.sh, never in a shared editor.

The cases of SKLOBBY_CASES (default "lan,four,duel") run one after another in one game:
  lan   SKIRMISH on the start menu, OPEN TO LAN: the lobby for two must open with the same map; LEAVE leads back to the
        skirmish lobby with the same choices.
  four  An in-memory map with four starts: everybody on one team disables START, 2v2 enables it; START loads the map with
        three AI players.
  duel  Domruine: dropdown, a press outside the list, the start marker; START loads the map, the player starts north and
        the AI south.
SKLOBBY lines in the log are the result, screenshots go to Saved/Screenshots.
Buttons are named CoBtn_<Action>_N, fields CoDd_<Kind>_S<slot>_N, options CoOpt_<Kind>_S<slot>_V<value>_N, start markers
CoPick_PressStart_V<start>_N and the area outside a list CoDdCatcher_N; the highest N is on screen.
The driver broadcasts presses, so it proves the wiring and not the reach of the mouse.
"""
import os
import re

import unreal

CASES = os.environ.get("SKLOBBY_CASES", "lan,four,duel").split(",")
STEP_SECONDS = 1.0
LOOK_SECONDS = 100.0
TIMEOUT_SECONDS = 420.0
MENU = "/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame"
DOMRUINE = "/Game/RTS_Survival/Maps/Skirmish/SK_Domruine"
PREVIEW = "/Game/RTS_Survival/Maps/Skirmish/SK_Domruine/T_SK_Domruine_SkirmishPreview"
CATALOG = "/Game/RTS_Survival/Skirmish/DA_SkirmishMaps"
STARTS = [("South court", -23200.0, -4500.0, 0.0), ("North court", 23200.0, -4500.0, 180.0),
          ("West test", 0.0, -24000.0, 90.0), ("East test", 0.0, 22000.0, -90.0)]


def log(message):
    unreal.log_warning("SKLOBBY " + str(message))


def check(ok, what):
    log("%s %s" % ("PASS" if ok else "FAIL", what))


def live_controller():
    for controller in unreal.ObjectIterator(unreal.PlayerController):
        if not controller.get_name().startswith("Default__") and unreal.SystemLibrary.is_valid(controller) \
                and controller.get_world() is not None:
            return controller
    return None


def find(name):
    """The button on screen whose name is <name>_<number>."""
    controller = live_controller()
    found = {}
    for button in unreal.ObjectIterator(unreal.RTSCoopButton):
        match = re.match(re.escape(name) + r"_(\d+)$", button.get_name())
        if match and unreal.SystemLibrary.is_valid(button) and button.get_world() == controller.get_world():
            found[int(match.group(1))] = button
    return found[max(found)] if found else None


def text_in(widget):
    if isinstance(widget, unreal.TextBlock):
        return str(widget.get_text())
    if isinstance(widget, unreal.PanelWidget):
        for index in range(widget.get_children_count()):
            text = text_in(widget.get_child_at(index))
            if text:
                return text
    return ""


def shown(kind, slot):
    return text_in(find("CoDd_%s_S%d" % (kind, slot)))


def options(kind, slot):
    pattern = re.compile(r"CoOpt_%s_S%d_V(-?\d+)_(\d+)$" % (kind, slot))
    found = {}
    for button in unreal.ObjectIterator(unreal.RTSCoopButton):
        match = pattern.match(button.get_name())
        if match and unreal.SystemLibrary.is_valid(button):
            value, number = int(match.group(1)), int(match.group(2))
            if value not in found or found[value][0] < number:
                found[value] = (number, button)
    return {text_in(button): button for _, button in found.values()}


def popups():
    return [p for p in unreal.ObjectIterator(unreal.Border) if p.get_name().startswith("CoDdPopup")
            and unreal.SystemLibrary.is_valid(p) and p.get_parent() is not None]


def press(name):
    button = find(name)
    log("press " + name if button else "NOT FOUND " + name)
    if not button:
        check(False, name + " is on screen")
        return
    button.on_clicked.broadcast()
    unreal.SystemLibrary.collect_garbage()


def pick(kind, slot, text):
    button = options(kind, slot).get(text)
    check(button is not None, "%s of player %d offers %s" % (kind, slot, text))
    if button:
        button.on_clicked.broadcast()
        unreal.SystemLibrary.collect_garbage()


def choose(kind, slot, text):
    """Three steps: the list opens and the new value shows a frame after each press."""
    return [lambda: press("CoDd_%s_S%d" % (kind, slot)), lambda: pick(kind, slot, text),
            lambda: check(shown(kind, slot) == text and not popups(), "%s of player %d shows %s" % (kind, slot, shown(kind, slot)))]


def shot(label):
    def take():
        log("shot " + label)
        unreal.SystemLibrary.execute_console_command(live_controller(), "shot showui")
    return take


def press_skirmish():
    buttons = [b for b in unreal.ObjectIterator(unreal.Button)
               if b.get_name() == "ButtonSkirmish" and unreal.SystemLibrary.is_valid(b) and b.is_visible()]
    check(bool(buttons), "SKIRMISH button on the start menu")
    if buttons:
        buttons[-1].on_clicked.broadcast()


def start_enabled(expected):
    button = find("CoBtn_Start")
    check(button is not None and button.get_is_enabled() == expected, "START enabled=%s" % expected)


def add_four_player_map():
    definition = unreal.new_object(unreal.SkirmishMapDefinition, name="SkirmishTest4P")
    definition.set_editor_property("map", unreal.load_asset(DOMRUINE))
    definition.set_editor_property("display_name", "TEST 4P")
    definition.set_editor_property("description", "Test definition: four start positions on Domruine.")
    definition.set_editor_property("preview_image", unreal.load_asset(PREVIEW))
    definition.set_editor_property("preview_world_min", unreal.Vector2D(-31500.0, -31500.0))
    definition.set_editor_property("preview_world_max", unreal.Vector2D(31500.0, 31500.0))
    starts = []
    for name, x, y, yaw in STARTS:
        start = unreal.SkirmishStartPosition()
        start.set_editor_property("display_name", name)
        start.set_editor_property("location", unreal.Vector(x, y, 0.0))
        start.set_editor_property("yaw", yaw)
        starts.append(start)
    definition.set_editor_property("start_positions", starts)
    catalog = unreal.load_asset(CATALOG)
    catalog.set_editor_property("maps", list(catalog.get_editor_property("maps")) + [definition])
    return definition, catalog


def ai_places():
    world = live_controller().get_world()
    return sorted(round(ai.get_actor_location().x) for ai in unreal.ObjectIterator(unreal.SkirmishEnemyController)
                  if unreal.SystemLibrary.is_valid(ai) and ai.get_world() == world)


def player_start_x():
    world = live_controller().get_world()
    places = [s.get_actor_location().x for s in unreal.ObjectIterator(unreal.PlayerStart)
              if s.get_world() == world and unreal.SystemLibrary.is_valid(s)]
    return places[0] if places else 0.0


def level(name):
    """A step that waits until a level runs."""
    return ("level", name)


def make_steps(test):
    open_lobby = [level("StartGame"), ("wait", 4.0), press_skirmish, ("wait", 1.5)]
    if "look" in CASES:
        yield from open_lobby
        yield from choose("Map", 0, "KURSK")
        yield ("wait", LOOK_SECONDS)
        yield shot("look")
        yield lambda: press("CoDd_AIPersonality_S1")
        yield shot("look_list")
    if "lan" in CASES:
        yield from open_lobby
        yield from choose("Map", 0, "DOMRUINE")
        yield from choose("Difficulty", 0, "Hard")
        yield shot("lobby")
        yield lambda: press("CoBtn_OpenToLan")
        yield level("Coop_Lobby")
        yield ("wait", 5.0)
        yield lambda: check(find("CoBtn_Leave") is not None, "the lobby for two is open")
        yield lambda: check(shown("Map", 0) == "DOMRUINE" and shown("Difficulty", 0) == "Hard",
                            "it has the same map and difficulty: %s, %s" % (shown("Map", 0), shown("Difficulty", 0)))
        yield shot("lan_lobby")
        yield lambda: press("CoBtn_Leave")
        yield level("StartGame")
        yield ("wait", 6.0)
        yield lambda: check(find("CoBtn_OpenToLan") is not None and shown("Map", 0) == "DOMRUINE" and shown("Difficulty", 0) == "Hard",
                            "LEAVE leads back to the skirmish lobby")
        yield shot("back")
        yield lambda: press("CoBtn_Back")
    if "four" in CASES:
        yield lambda: setattr(test, "keep", add_four_player_map())
        yield from open_lobby
        yield from choose("Map", 0, "TEST 4P")
        for slot in range(4):
            yield from choose("Team", slot, "A")
        yield lambda: start_enabled(False)
        for slot in (2, 3):
            yield from choose("Team", slot, "B")
        yield lambda: start_enabled(True)
        yield from choose("AI", 3, "Strike Division")
        yield from choose("Focus", 1, "Infantry & cars")
        yield shot("four")
        yield from choose("AI", 2, "Closed")
        yield shot("four_closed")
        yield from choose("AI", 2, "Shield Director")
        yield from choose("Team", 2, "B")
        yield lambda: press("CoBtn_Start")
        yield level("SK_Domruine")
        yield ("wait", 3.0)
        yield lambda: check(len(ai_places()) == 3, "three AI players at x=%s" % ai_places())
        yield lambda: unreal.SystemLibrary.execute_console_command(live_controller(), "open " + MENU)
    if "duel" in CASES:
        yield from open_lobby
        yield from choose("Map", 0, "DOMRUINE")
        yield lambda: press("CoDd_AIPersonality_S1")
        yield lambda: check(len(popups()) == 1 and len(options("AIPersonality", 1)) == 4, "one open list with four personalities")
        yield shot("list")
        yield lambda: pick("AIPersonality", 1, "Aggressive")
        yield lambda: check(shown("AIPersonality", 1) == "Aggressive", "the AI is aggressive")
        yield lambda: press("CoDd_AI_S1")
        yield lambda: press("CoDdCatcher")
        yield lambda: check(not popups(), "a press outside closes the list")
        yield lambda: press("CoPick_PressStart_V1")
        yield lambda: check(shown("Start", 0).startswith("2") and shown("Start", 1).startswith("1"),
                            "the marker swaps the starts: %s / %s" % (shown("Start", 0), shown("Start", 1)))
        yield lambda: press("CoBtn_Start")
        yield level("SK_Domruine")
        yield ("wait", 3.0)
        yield lambda: check(player_start_x() > 0 and len(ai_places()) == 1 and ai_places()[0] < 0,
                            "player north at %.0f, AI south at %s" % (player_start_x(), ai_places()))


class LobbyTest:
    def __init__(self):
        self.time, self.until, self.level, self.keep = 0.0, 0.0, None, None
        self.steps = make_steps(self)
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def tick(self, delta):
        self.time += delta
        if self.time > TIMEOUT_SECONDS:
            check(False, "in time; waiting for %s" % self.level)
            self.quit()
            return
        controller = live_controller()
        if self.time < self.until or controller is None:
            return
        if self.level:
            if self.level not in unreal.GameplayStatics.get_current_level_name(controller):
                return
            log("level %s at %.0f s" % (self.level, self.time))
            self.level = None
        self.until = self.time + STEP_SECONDS
        try:
            step = next(self.steps)
            if callable(step):
                step()
            elif step[0] == "level":
                self.level = step[1]
            else:
                self.until = self.time + step[1]
        except StopIteration:
            self.quit()
        except Exception as error:  # the next step still runs, and the log shows this one
            check(False, "without an error: %s" % error)

    def quit(self):
        log("done")
        unreal.unregister_slate_post_tick_callback(self.handle)
        unreal.SystemLibrary.quit_game(live_controller(), None, unreal.QuitPreference.QUIT, False)


unreal.SKLOBBY_TEST = LobbyTest()
log("driver registered")
