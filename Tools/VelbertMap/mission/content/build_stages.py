"""Makes the stage Blueprints from stages.json: class settings, plate texts and the drawn event graph."""
import json

import unreal

import plan
import ue


def build(row):
    made = ue.blueprint(row["asset"], unreal.VelbertStage)
    settings = dict(row["class"], MissionWidgetState=row["MissionWidgetState"])
    for name, text in settings.items():
        ue.put(made, name, text)
    before = {name: ue.TEXT.get_text(made, name) for name in settings}
    answer = unreal.VelbertAuthoring.build_stage_graph(unreal.load_asset(row["asset"]), json.dumps(row["graph"]))
    if answer:
        ue.problem("%s: %s" % (row["suffix"], answer.replace("\n", " | ")))
        return
    made = unreal.load_asset(row["asset"]).generated_class()
    for name, text in before.items():
        if ue.TEXT.get_text(made, name) != text:
            ue.problem("%s lost its %s when it was compiled" % (row["suffix"], name))
    ue.log("stage %s: %d nodes" % (row["suffix"], len(unreal.VelbertAuthoring.describe_graph(unreal.load_asset(row["asset"])).splitlines())))


def run():
    for row in plan.stages():
        build(row)
