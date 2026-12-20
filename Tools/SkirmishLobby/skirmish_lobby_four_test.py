"""Throwaway -game test of the skirmish lobby with FOUR players and teams, before any 4-player map exists.

Same command line as skirmish_lobby_game_test.py, with this file in -ExecCmds. It adds an in-memory map definition
("TEST 4P", four start positions on SK_Domruine) in front of the loaded catalog, so the lobby opens on it, then:
  1. shot of the four-row lobby (1280x720);
  2. TEAM dropdowns: every row to A -> CONTINUE must be disabled (everyone on one side); rows 3 and 4 to B -> enabled
     (2v2);
  3. SIDE dropdown on row 4 -> Strike Division; BUILD FOCUS dropdown of row 3 left open for a shot (description box),
     closed by a click outside it; shot of the table; the widest texts and a closed row, shot;
  4. CONTINUE, then the map is opened directly from faction selection; the RTS_SKIRMISH_MATCH lines must show
     three AIs, teams 1/1/2/2 and strike=1 for player 4. Quits ~20 s after the map loads.
SKFOUR lines in the log are the result. Nothing is saved: the definition lives only in this run.
"""
import re

import unreal

DOMRUINE = "/Game/RTS_Survival/Maps/Skirmish/SK_Domruine"
PREVIEW = "/Game/RTS_Survival/Maps/Skirmish/SK_Domruine/T_SK_Domruine_SkirmishPreview"
CATALOG = "/Game/RTS_Survival/Skirmish/DA_SkirmishMaps"
# x north, y east; the two courts plus two test spots west and east of the cathedral.
STARTS = [("South court", -23200.0, -4500.0, 0.0), ("North court", 23200.0, -4500.0, 180.0),
          ("West test", 0.0, -24000.0, 90.0), ("East test", 0.0, 22000.0, -90.0)]


def log(message):
    unreal.log_warning("SKFOUR " + str(message))


def make_definition():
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
    maps = list(catalog.get_editor_property("maps"))
    catalog.set_editor_property("maps", [definition] + maps)
    log("definition %s with %d starts; catalog now %s" % (definition.get_path_name(), len(starts),
                                                          [m.get_name() for m in catalog.get_editor_property("maps")]))
    return definition, catalog


def live_controller():
    for controller in unreal.ObjectIterator(unreal.PlayerController):
        if not controller.get_name().startswith("Default__") and unreal.SystemLibrary.is_valid(controller) \
                and controller.get_world() is not None:
            return controller
    return None


def number(obj):
    match = re.search(r"_(\d+)$", obj.get_name())
    return int(match.group(1)) if match else -1


def setup_buttons():
    return sorted([b for b in unreal.ObjectIterator(unreal.SkirmishSetupButton)
                   if not b.get_name().startswith("Default__") and unreal.SystemLibrary.is_valid(b)], key=number)


def newest_named(prefix):
    found = [b for b in setup_buttons() if b.get_name().startswith(prefix)]
    return found[-1] if found else None


def field_text(field):
    line = field.get_child_at(0) if field and field.get_children_count() else None
    text = line.get_child_at(0) if line and line.get_children_count() else None
    return str(text.get_text()) if isinstance(text, unreal.TextBlock) else ""


def option_text(option):
    text = option.get_child_at(0) if option.get_children_count() else None
    return str(text.get_text()) if isinstance(text, unreal.TextBlock) else ""


def continue_button():
    found = [b for b in setup_buttons() if b.get_children_count() and isinstance(b.get_child_at(0), unreal.TextBlock)
             and str(b.get_child_at(0).get_text()) == "CONTINUE"]
    return found[-1] if found else None


class FourTest:
    def __init__(self):
        self.t, self.mark, self.phase = 0.0, 0.0, "menu"
        self.actions = []
        self.keep = None
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def go(self, phase):
        log("phase %s -> %s at %.1f s" % (self.phase, phase, self.t))
        self.phase, self.mark = phase, self.t

    def wait(self, seconds):
        return self.t - self.mark >= seconds

    def tick(self, delta):
        self.t += delta
        try:
            self.step()
        except Exception as error:
            log("ERROR in %s: %s" % (self.phase, error))
            self.phase, self.mark = "quit", self.t
        if self.t > 480.0 and self.phase not in ("quit", "done"):
            log("TIMEOUT in " + self.phase)
            self.phase, self.mark = "quit", self.t

    def open_field(self, kind, slot):
        field = newest_named("SkDd_%s_S%d" % (kind, slot))
        if field is None:
            log("NOT FOUND %s field of row %d" % (kind, slot + 1))
            return
        log("open %s, row %d (%s, shows '%s')" % (kind, slot + 1, field.get_name(), field_text(field)))
        field.on_clicked.broadcast()

    def pick(self, kind, slot, text):
        options = [b for b in setup_buttons() if b.get_name().startswith("SkOpt_%s_S%d" % (kind, slot))
                   and option_text(b) == text]
        if not options:
            log("NOT FOUND option '%s' of %s row %d" % (text, kind, slot + 1))
            return
        log("pick %s = %s, row %d" % (kind, text, slot + 1))
        options[-1].on_clicked.broadcast()
        unreal.SystemLibrary.collect_garbage()

    def step(self):
        controller = live_controller()
        if controller is None:
            return
        level = unreal.GameplayStatics.get_current_level_name(controller)
        if self.phase == "menu" and level == "StartGame" and self.wait(12.0):
            self.keep = make_definition()
            unreal.SkirmishLauncher.open_skirmish_setup(controller)
            self.go("shot_rows")
        elif self.phase == "shot_rows" and self.wait(3.0):
            log("fields: TEAM %d, START %d, SIDE %d" % tuple(
                len([b for b in setup_buttons() if b.get_name().startswith("SkDd_" + k)]) for k in ("Team", "Start", "Side")))
            unreal.SystemLibrary.execute_console_command(controller, "shot showui")
            log("shot four_rows")
            # Each choice is an open step and a pick step, a tick apart (the popup is built a frame after the click).
            self.actions = []
            for slot in range(4):
                self.actions += [("open", "Team", slot), ("pick", "Team", slot, "A")]
            self.actions.append(("check", False))
            for slot in (2, 3):
                self.actions += [("open", "Team", slot), ("pick", "Team", slot, "B")]
            self.actions.append(("check", True))
            self.actions += [("open", "Side", 3), ("pick", "Side", 3, "Strike Division"),
                             ("open", "Focus", 2), ("shot", "four_focus_dropdown"), ("catcher",), ("shot", "four_teams")]
            # The widest texts of every column, and a closed row; row 3 then plays on team B again.
            self.actions += [("open", "Side", 1), ("pick", "Side", 1, "Shield Director"),
                             ("open", "Personality", 1), ("pick", "Personality", 1, "Steamroller"),
                             ("open", "Focus", 1), ("pick", "Focus", 1, "Infantry & cars"),
                             ("open", "Player", 2), ("pick", "Player", 2, "Closed"), ("shot", "four_closed"),
                             ("open", "Player", 2), ("pick", "Player", 2, "AI"),
                             ("open", "Team", 2), ("pick", "Team", 2, "B")]
            self.go("actions")
        elif self.phase == "actions" and self.wait(1.2):
            if not self.actions:
                self.go("continue")
                return
            action = self.actions.pop(0)
            kind = action[0]
            if kind == "check":
                button = continue_button()
                enabled = button.get_is_enabled() if button else None
                log("CONTINUE enabled=%s (expected %s) -> %s" % (enabled, action[1], "PASS" if enabled == action[1] else "FAIL"))
            elif kind == "shot":
                unreal.SystemLibrary.execute_console_command(controller, "shot showui")
                log("shot " + action[1])
            elif kind == "open":
                self.open_field(action[1], action[2])
            elif kind == "pick":
                self.pick(action[1], action[2], action[3])
            elif kind == "catcher":
                catcher = newest_named("SkDdCatcher")
                log("click catcher (%s)" % (catcher.get_name() if catcher else None))
                if catcher:
                    catcher.on_clicked.broadcast()
            self.mark = self.t
        elif self.phase == "continue" and self.wait(2.0):
            button = continue_button()
            log("click CONTINUE (%s)" % (button.get_name() if button else None))
            if button:
                button.on_clicked.broadcast()
            self.go("faction")
        elif self.phase == "faction" and "FactionSelection" in level and self.wait(8.0):
            log("faction selection reached; opening the map directly")
            unreal.SystemLibrary.execute_console_command(controller, "open " + DOMRUINE)
            self.go("map")
        elif self.phase == "map" and "Domruine" in level and self.wait(20.0):
            for ai in unreal.ObjectIterator(unreal.SkirmishEnemyController):
                if unreal.SystemLibrary.is_valid(ai) and ai.get_world() == controller.get_world():
                    log("AI controller %s at %s" % (ai.get_name(), ai.get_actor_location()))
            self.go("quit")
        elif self.phase == "quit" and self.wait(2.0):
            log("done")
            self.phase = "done"
            unreal.unregister_slate_post_tick_callback(self.handle)
            unreal.SystemLibrary.execute_console_command(controller, "quit")


unreal.SKFOUR_TEST = FourTest()
log("driver registered")
