"""Writes Saved/Warsaw/landmarks/placement.json (contract: WarsawBuild.md). Places = MapDesigner/Warsaw/warsaw_C.layout.json."""
import json
HOME = '/Game/RTS_Survival/Blueprints/Environment/Warsaw/Landmarks/'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/landmarks/placement.json'
AT = {'RoyalCastle': (-600, -10069), 'GrandTheatre': (8300, -17900), 'Prudential': (-9500, -15700), 'CentralStation': (-20500, -25000),
      'SigismundColumn': (1150, -13650), 'SaxonColonnade': (-2900, -22300), 'SaxonFountain': (-1600, -25950)}
actors = [dict(label='WAR_LMK_' + n, **{'class': '%sBP_WAR_%s.BP_WAR_%s_C' % (HOME, n, n)}, at=[x, y, 1200], yaw=0, scale=1, ground=True, tags=[], props={})
          for n, (x, y) in AT.items()]
json.dump(dict(package='Landmarks', prefix='WAR_LMK_', actors=actors), open(OUT, 'w'), indent=1)
print(len(actors), 'actors')
