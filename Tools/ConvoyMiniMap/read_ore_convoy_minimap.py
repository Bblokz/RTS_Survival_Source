"""Read-only: the minimap settings of every convoy route on the Ore maps (Ger_2ndOreMountains, Field_OreViadukt),
each route's definition icon + name, and the DA_MinimapIcon entries. Never saves.
Report: Saved/ConvoyMiniMap/read.json.
"""
import json
import os

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/ConvoyMiniMap/read.json'
MAPS = ['/Game/RTS_Survival/Maps/GerMissions/Ger_2ndOreMountains',
        '/Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/Field_OreViadukt']
ICON_DA = '/Game/RTS_Survival/Blueprints/GameUI/MiniMap/MiniMapIcons/DA_MinimapIcon'
ROUTE_PROPS = ['bShowOnMinimap', 'bHighlightRouteOnMinimapAtLaunch', 'RouteHighlightDrawSeconds',
               'RouteHighlightHoldSeconds', 'RouteHighlightEraseSeconds', 'RouteHighlightThickness']


def safe(getter):
    try:
        return getter()
    except Exception as error:  # noqa: BLE001 - report, never stop the dump
        return 'ERR ' + repr(error)


def read_route(route):
    entry = {prop: safe(lambda p=prop: route.get_editor_property(p)) for prop in ROUTE_PROPS}
    entry['RouteId'] = str(safe(lambda: route.get_editor_property('RouteId')))
    definition = safe(lambda: route.get_editor_property('Definition'))
    if isinstance(definition, unreal.Object):
        entry['definition'] = definition.get_path_name()
        entry['icon'] = str(safe(lambda: definition.get_editor_property('MinimapIcon')))
        entry['display_name'] = str(safe(lambda: definition.get_editor_property('DisplayName')))
    else:
        entry['definition'] = str(definition)
    return entry


def main():
    report = {}
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    try:
        icon_da = unreal.load_asset(ICON_DA)
        icons = safe(lambda: icon_da.get_editor_property('M_MinimapIcons'))
        if isinstance(icons, unreal.Map):
            report['icon_da'] = {str(key): {'size': value.get_editor_property('M_SizeXY'),
                                            'texture': str(value.get_editor_property('M_Texture'))}
                                 for key, value in icons.items()}
        else:
            report['icon_da'] = str(icons)
        level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
        for map_path in MAPS:
            level_editor.load_level(map_path)
            actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
            report[map_path] = {a.get_actor_label(): read_route(a)
                                for a in actors if isinstance(a, unreal.EnemyConvoyRoute)}
            # Other actors with a bShowOnMinimap switch turned off (the property is saved only when not default).
            hidden = []
            for actor in actors:
                try:
                    if actor.get_editor_property('bShowOnMinimap') is False:
                        hidden.append(actor.get_actor_label() + ' (' + actor.get_class().get_name() + ')')
                except Exception:  # noqa: BLE001 - most actors have no such property
                    pass
            report[map_path + ' show_on_minimap_off'] = hidden
    except Exception as error:  # noqa: BLE001
        report['error'] = repr(error)
    with open(OUT, 'w') as handle:
        json.dump(report, handle, indent=1, default=str)
    unreal.log('CONVOY_MINIMAP_READ done')


main()
