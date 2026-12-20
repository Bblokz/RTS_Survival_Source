"""Throwaway -game test of the skirmish lobby, driven through its own buttons (never run in the shared editor):

  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject /Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame
      -game -windowed -ResX=1280 -ResY=720 -ExecCmds="py <this file>" -unattended -nosplash
      -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -abslog=<log>

Steps (SKLOBBY lines in the log are the result; `shot showui` screenshots land in Saved/Screenshots):
  1. Main menu: shot, then the start menu's SKIRMISH button is pressed; shot of the default lobby.
  2. AI row: open the PERSONALITY dropdown; the description box must show Balanced, then Aggressive while that option
     is hovered (shot with the dropdown open); pick Aggressive (popup must close, field reads Aggressive). Open SIDE and
     click outside it: popup closes, side unchanged. Click the human's row, then the NORTH marker: the human moves north
     and the AI takes the south court. Shot of the changed lobby.
  3. CONTINUE -> faction selection loads; then the skirmish map is opened directly (the faction screens' buttons
     are not reachable from Python; that flow is the one Survival uses).
  4. On the skirmish map: Press To Start, then after the match settles, log where the camera (human start) and the AI controllers are, and
     take a shot. RTS_SKIRMISH_MENU / RTS_SKIRMISH_MATCH lines in the same log show what the C++ applied.
Env SKLOBBY_MARKER (default "North court") picks the marker the human takes; SKLOBBY_PERSONALITY (default Aggressive).
Dropdown widgets carry names: fields SkDd_<Kind>_S<slot>_N, options SkOpt_<Kind>_S<slot>_N, rows SkRow_S<slot>_N,
catcher SkDdCatcher_N, popup SkDdPopup_N, description box SkDdDescription_N (newest N is the one on screen).
"""
import os
import re

import unreal

MARKER = os.environ.get("SKLOBBY_MARKER", "North court")
PERSONALITY = os.environ.get("SKLOBBY_PERSONALITY", "Aggressive")
PERSONALITY_TEXT = {"Aggressive": "Attacks often", "Defensive": "Doesn't attack much", "Steamroller": "Does everything",
                    "Balanced": "Finds a balance"}
MATCH_SETTLE_SECONDS = 45.0
TIMEOUT_SECONDS = 600.0
SKIRMISH_MAP = "/Game/RTS_Survival/Maps/Skirmish/SK_Domruine"


def log(message):
    unreal.log_warning("SKLOBBY " + str(message))


def live_controller():
    for controller in unreal.ObjectIterator(unreal.PlayerController):
        if controller.get_name().startswith("Default__") or not unreal.SystemLibrary.is_valid(controller):
            continue
        if controller.get_world() is not None:
            return controller
    return None


def suffix_number(obj):
    match = re.search(r"_(\d+)$", obj.get_name())
    return int(match.group(1)) if match else -1


def newest(objects):
    """Rebuilt lobby widgets: the newest construction (highest name number) is the one on screen."""
    objects = [obj for obj in objects if unreal.SystemLibrary.is_valid(obj)]
    return max(objects, key=suffix_number) if objects else None


def setup_buttons(world):
    return [button for button in unreal.ObjectIterator(unreal.SkirmishSetupButton)
            if not button.get_name().startswith("Default__") and button.get_world() == world]


def tip(widget):
    try:
        return str(widget.get_editor_property("tool_tip_text"))
    except Exception:
        return ""


def named(world, cls, prefix):
    """Live widgets of a class whose name starts with prefix, oldest first."""
    found = [w for w in unreal.ObjectIterator(cls) if w.get_name().startswith(prefix)
             and unreal.SystemLibrary.is_valid(w) and w.get_world() == world]
    return sorted(found, key=suffix_number)


def field_text(field):
    """Value shown by a dropdown field (button -> line -> text)."""
    line = field.get_child_at(0) if field and field.get_children_count() else None
    text = line.get_child_at(0) if line and line.get_children_count() else None
    return str(text.get_text()) if isinstance(text, unreal.TextBlock) else ""


def option_text(option):
    text = option.get_child_at(0) if option.get_children_count() else None
    return str(text.get_text()) if isinstance(text, unreal.TextBlock) else ""


def open_popups(world):
    return [p for p in named(world, unreal.Border, "SkDdPopup") if p.get_parent() is not None]


def description(world):
    boxes = [b for b in named(world, unreal.Border, "SkDdDescription") if b.get_parent() is not None]
    if not boxes:
        return ""
    lines = boxes[-1].get_content()
    body = lines.get_child_at(1) if lines and lines.get_children_count() > 1 else None
    return str(body.get_text()) if isinstance(body, unreal.TextBlock) else ""


def verdict(ok):
    return "PASS" if ok else "FAIL"


def click(button, what):
    if button is None:
        log("NOT FOUND: " + what)
        return False
    log("click %s (%s)" % (what, button.get_name()))
    button.on_clicked.broadcast()
    return True


class LobbyTest:
    def __init__(self):
        self.t = 0.0
        self.mark = 0.0
        self.phase = "menu"
        self.opened = False
        self.started = False
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def wait(self, seconds):
        return self.t - self.mark >= seconds

    def next(self, phase):
        log("phase %s -> %s at %.1f s" % (self.phase, phase, self.t))
        self.phase, self.mark = phase, self.t

    def shot(self, controller, label):
        log("shot " + label)
        unreal.SystemLibrary.execute_console_command(controller, "shot showui")

    def tick(self, delta):
        self.t += delta
        try:
            self.step()
        except Exception as error:  # keep ticking; the log shows the failure
            log("ERROR in %s: %s" % (self.phase, error))
            self.next("quit")
        if self.t > TIMEOUT_SECONDS and self.phase != "done":
            log("TIMEOUT in phase " + self.phase)
            self.phase = "quit"

    def step(self):
        controller = live_controller()
        if controller is None:
            return
        world = controller.get_world()
        level = unreal.GameplayStatics.get_current_level_name(controller)
        if self.phase == "menu" and level == "StartGame" and self.wait(12.0):
            self.shot(controller, "start_menu")
            self.next("press_skirmish")
        elif self.phase == "press_skirmish" and self.wait(2.0):
            # The start menu's own SKIRMISH button (StartGameUI.ButtonSkirmish -> OpenSkirmishSetup).
            buttons = [b for b in unreal.ObjectIterator(unreal.Button)
                       if b.get_name() == "ButtonSkirmish" and unreal.SystemLibrary.is_valid(b) and b.is_visible()]
            log("SKIRMISH buttons on the start menu: %d" % len(buttons))
            if not click(buttons[-1] if buttons else None, "SKIRMISH (start menu)"):
                self.next("quit")
                return
            self.next("lobby_shot")
        elif self.phase == "lobby_shot" and self.wait(3.0):
            log("lobby buttons on screen: %d" % len(setup_buttons(world)))
            for button in setup_buttons(world):
                text = tip(button)
                if text.startswith(("South", "North")):
                    log("marker %s: %s" % (button.get_name(), text))
            self.shot(controller, "lobby_default")
            self.next("personality")
        elif self.phase == "personality" and self.wait(2.0):
            click(newest(named(world, unreal.SkirmishSetupButton, "SkDd_Personality_S1")), "PERSONALITY field (AI)")
            self.next("personality_open")
        elif self.phase == "personality_open" and self.wait(1.5):
            options = named(world, unreal.SkirmishSetupButton, "SkOpt_Personality_S1")
            log("DROPDOWN open popups=%d options=%s -> %s" % (len(open_popups(world)), [option_text(o) for o in options],
                                                              verdict(len(open_popups(world)) == 1 and len(options) == 4)))
            before = description(world)
            log("DESC default '%s' -> %s" % (before, verdict(before.startswith(PERSONALITY_TEXT["Balanced"]))))
            wanted = [o for o in options if option_text(o) == PERSONALITY]
            self.option = wanted[-1] if wanted else None
            if self.option:
                self.option.on_hovered.broadcast()
            self.next("personality_hovered")
        elif self.phase == "personality_hovered" and self.wait(0.5):
            hovered = description(world)
            log("DESC hover %s '%s' -> %s" % (PERSONALITY, hovered, verdict(hovered.startswith(PERSONALITY_TEXT[PERSONALITY]))))
            self.shot(controller, "lobby_dropdown_open")
            self.next("personality_pick")
        elif self.phase == "personality_pick" and self.wait(1.0):
            click(self.option, "option " + PERSONALITY)
            unreal.SystemLibrary.collect_garbage()
            self.next("personality_check")
        elif self.phase == "personality_check" and self.wait(1.5):
            value = field_text(newest(named(world, unreal.SkirmishSetupButton, "SkDd_Personality_S1")))
            log("PICK popups=%d field='%s' -> %s" % (len(open_popups(world)), value,
                                                    verdict(not open_popups(world) and value == PERSONALITY)))
            self.side = field_text(newest(named(world, unreal.SkirmishSetupButton, "SkDd_Side_S1")))
            click(newest(named(world, unreal.SkirmishSetupButton, "SkDd_Side_S1")), "SIDE field (AI)")
            self.next("side_open")
        elif self.phase == "side_open" and self.wait(1.5):
            log("SIDE popups=%d description='%s'" % (len(open_popups(world)), description(world)))
            click(newest(named(world, unreal.SkirmishSetupButton, "SkDdCatcher")), "outside the popup (catcher)")
            self.next("side_check")
        elif self.phase == "side_check" and self.wait(1.5):
            value = field_text(newest(named(world, unreal.SkirmishSetupButton, "SkDd_Side_S1")))
            log("CATCHER popups=%d side='%s' -> %s" % (len(open_popups(world)), value,
                                                      verdict(not open_popups(world) and value and value == self.side)))
            self.next("marker")
        elif self.phase == "marker" and self.wait(1.0):
            # Row 0 is the human; select it (it is selected by default, this proves the click path).
            click(newest(named(world, unreal.SkirmishSetupButton, "SkRow_S0")), "human row")
            unreal.SystemLibrary.collect_garbage()
            self.next("marker_click")
        elif self.phase == "marker_click" and self.wait(1.5):
            markers = [b for b in setup_buttons(world) if tip(b).startswith(MARKER + ":")]
            click(newest(markers), "marker " + MARKER)
            unreal.SystemLibrary.collect_garbage()
            self.next("changed_shot")
        elif self.phase == "changed_shot" and self.wait(2.0):
            self.shot(controller, "lobby_changed")
            self.next("continue")
        elif self.phase == "continue" and self.wait(2.0):
            continues = [b for b in setup_buttons(world)
                         if b.get_children_count() and isinstance(b.get_child_at(0), unreal.TextBlock)
                         and str(b.get_child_at(0).get_text()) == "CONTINUE"]
            click(newest(continues), "CONTINUE")
            self.next("faction")
        elif self.phase == "faction" and "FactionSelection" in level and self.wait(8.0) and not self.opened:
            # The faction screens are the existing pre-game flow (Survival uses it too) and their buttons are not
            # reachable from Python; travel on as they would. The game instance keeps the skirmish setup for its map.
            log("faction selection reached; opening the skirmish map directly (faction screens skipped)")
            self.opened = True
            unreal.SystemLibrary.execute_console_command(controller, "open " + SKIRMISH_MAP)
        elif self.phase == "faction" and "Domruine" in level:
            log("arrived on " + level)
            self.next("match")
        elif self.phase == "match" and self.wait(15.0) and not self.started:
            log("pressing Press To Start")
            self.started = True
            controller.call_method("ClickedStartGameButton")
            self.mark = self.t
        elif self.phase == "match" and self.started and self.wait(MATCH_SETTLE_SECONDS):
            pawn = controller.get_controlled_pawn()
            log("human camera pawn at %s" % (pawn.get_actor_location() if pawn else None))
            for actor in unreal.GameplayStatics.get_all_actors_of_class(controller, unreal.Actor):
                class_name = actor.get_class().get_name()
                if "HQ" in class_name or "Headquarter" in class_name:
                    log("HQ actor %s at %s" % (class_name, actor.get_actor_location()))
                    if class_name.endswith("HQ_Truck_C") and pawn:
                        # The test window's cursor rests on an edge and scrolls the camera away; look at the HQ.
                        target = actor.get_actor_location()
                        target.z = pawn.get_actor_location().z
                        pawn.set_actor_location(target, False, True)
            self.shot(controller, "match_start")
            for ai in unreal.ObjectIterator(unreal.SkirmishEnemyController):
                if ai.get_world() == world and unreal.SystemLibrary.is_valid(ai):
                    log("AI controller %s (%s) at %s" % (ai.get_name(), ai.get_class().get_name(),
                                                          ai.get_actor_location()))
            for start in unreal.ObjectIterator(unreal.PlayerStart):
                if start.get_world() == world:
                    log("player start %s at %s" % (start.get_name(), start.get_actor_location()))
            self.next("quit")
        elif self.phase == "quit" and self.wait(3.0):
            log("done")
            self.phase = "done"
            unreal.unregister_slate_post_tick_callback(self.handle)
            unreal.SystemLibrary.execute_console_command(controller, "quit")


unreal.SKLOBBY_TEST = LobbyTest()
log("driver registered")
