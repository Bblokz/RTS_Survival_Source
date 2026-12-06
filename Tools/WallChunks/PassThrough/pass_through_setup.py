"""Turns on bLetShellsPassThrough (shells through openings, AP punches through) on the Rus concrete walls and the
concrete fences (Docs/Environment/WallChunkDamage.md "Shells through walls"). Needs a DLL with
RTS.WallHoles.SetShellPassThrough; run with run_pass_through_setup.sh (DebugGame commandlet, never the shared editor).
Base Blueprints first, then children that may hold their own override of the hole component."""
import os
import unreal

RUS = '/Game/RTS_Survival/Blueprints/Buildings/Walls/RusWalls/'
MIL = '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Military/'
WALLS = [RUS + n for n in ('Rus_Wall_Concrete_Corner', 'Rus_Wall_Concrete_CornerNoFlag', 'Rus_Wall_Concrete_Long',
                           'Rus_Wall_Concrete_Long_Holes', 'Rus_Wall_Concrete_LongSandBags',
                           'Rus_Wall_Concrete_LongSandBagsNoFlag', 'Rus_Wall_Concrete_CornerNoFlag_Soviet',
                           'Rus_Wall_Concrete_Long_Soviet', 'Rus_Wall_Concrete_LongSandBags_Soviet')]
WALLS += [MIL + 'ConcreteWall/' + n for n in ('BP_Dest_Military_ConcreteFence_1', 'BP_Dest_Military_ConcreteFence_2',
                                              'BP_Dest_PostApo_ConcreteFence', 'BP_Dest_PostApo_ConcreteFenceLong',
                                              'BP_Dest_PostApo_ConcreteFenceCorner',
                                              'BP_Dest_PostApo_ConcreteFenceGate')]
WALLS += [MIL + 'WalkableWall/' + n for n in ('BP_Military_Dest_WalkableWall_Master', 'BP_Military_Dest_WalkableGate',
                                              'BP_Military_Dest_WalkableWall_Middle')]

# PASS_ONLY=<name>: only that Blueprint (a retry after a save failed).
ONLY = os.environ.get('PASS_ONLY', '')
for path in WALLS:
    if ONLY and not path.endswith('/' + ONLY):
        continue
    unreal.log('RTS_WALL_PASS_SETUP run ' + path)
    unreal.SystemLibrary.execute_console_command(None, f'RTS.WallHoles.SetShellPassThrough Blueprint={path} Value=1')
