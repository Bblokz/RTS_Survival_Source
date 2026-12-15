"""Run with -run=pythonscript after building the editor. Re-run with -VerifyRepairPost to check saved assets."""
import json
import time
import unreal as ue

ROOT = '/Game/RTS_Survival/Blueprints/'
BAY = ROOT + 'Buildings/BuildingExpansions/GerBxps/HQ/RepairHub/Ger_Bxp_HQRepairBay'
POST = ROOT + 'Buildings/BuildingExpansions/GerBxps/RepairPost/Ger_Bxp_RepairPost'
SQUAD = ROOT + 'Squads/Ger/Barracks_Infantry/Scavengers/Squad_Ger_Scavengers'
SPAWNER = ROOT + 'Player/RTS_BP_RTSAsyncSpawner'
ITEMS = ROOT + 'GameUI/BuildingUI/ExpansionItems/DT_Items'
TYPE = ue.BuildingExpansionType.BTX_GER_REPAIR_POST
SOURCE = ue.BuildingExpansionType.BTX_GER_HQ_REPAIR_BAY
ROW = 'BTX_GerRepairPost'
LIB = ue.EditorAssetLibrary
SDS = ue.get_engine_subsystem(ue.SubobjectDataSubsystem)
VERIFY = '-VerifyRepairPost' in ue.SystemLibrary.get_command_line()
SOVIET = '-SovietRepairPost' in ue.SystemLibrary.get_command_line()
if SOVIET:
    FOLDER = ROOT + 'Buildings/BuildingExpansions/RusBuildings/RepairPost/'
    POST = FOLDER + 'Rus_Bxp_RepairPost'
    SQUAD = FOLDER + 'Rus_Squad_RepairPost'
    ENGINEER = FOLDER + 'Rus_Inf_RepairPost'
    TYPE = ue.BuildingExpansionType.BTX_RUS_REPAIR_POST
    ROW = 'BTX_RusRepairPost'


def components(bp):
    for handle in SDS.k2_gather_subobject_data_for_blueprint(bp):
        data = SDS.k2_find_subobject_data_from_handle(handle)
        obj = ue.SubobjectDataBlueprintFunctionLibrary.get_object_for_blueprint(data, bp)
        if obj:
            yield handle, obj


def defaults(bp):
    return ue.get_default_object(bp.generated_class())


def save(obj):
    # Offscreen game instances sometimes hold shared packages open for reading.
    for attempt in range(60):
        if LIB.save_loaded_asset(obj, False):
            return
        time.sleep(3)
    else:
        raise RuntimeError('Save failed: ' + obj.get_path_name())


def author_soviet_crew():
    # Keep the regular Hazmat units unchanged. Only the HQ detail gets a welding kit.
    for src, dst in [('Squads/SquadUnits/Rus/RusHazmat/Rus_Inf_Hazmat_Rifle', ENGINEER),
                     ('Squads/Rus/Rus_Squad_HazmatEngineers', SQUAD)]:
        if not VERIFY and not LIB.does_asset_exist(dst):
            assert LIB.duplicate_asset(ROOT + src, dst)
    engineer = ue.load_asset(ENGINEER)
    squad = ue.load_asset(SQUAD)
    if not VERIFY:
        engineer.modify()
        if not any(isinstance(obj, ue.RepairComponent) for _, obj in components(engineer)):
            handle, error = SDS.add_new_subobject(ue.AddNewSubobjectParams(
                parent_handle=next(components(engineer))[0], new_class=ue.RepairComponent, blueprint_context=engineer))
            assert error.is_empty(), str(error)
            SDS.rename_subobject(handle, ue.Text('Repair'))
        donor = ue.load_asset(ROOT + 'Squads/Ger/Barracks_Infantry/Scavengers/Ger_Inf_Scavenger')
        source = next(obj for _, obj in components(donor) if isinstance(obj, ue.RepairComponent))
        kit = next(obj for _, obj in components(engineer) if isinstance(obj, ue.RepairComponent))
        for prop in ['RepairEquipment', 'RepairEquipmentSocketName', 'RepairEffect', 'RepairEffectSocketName',
                     'RepairAcceptanceRadius', 'RepairMlt']:
            kit.set_editor_property(prop, source.get_editor_property(prop))
        ue.BlueprintEditorLibrary.compile_blueprint(engineer)
        save(engineer)
        squad.modify()
        defaults(squad).set_editor_property('SquadUnitClasses', [engineer.generated_class()])
        ue.BlueprintEditorLibrary.compile_blueprint(squad)
        save(squad)
    assert any(isinstance(obj, ue.RepairComponent) for _, obj in components(engineer))
    classes = defaults(squad).get_editor_property('SquadUnitClasses')
    assert len(classes) == 1 and ENGINEER in str(classes)


def author_post():
    if not LIB.does_asset_exist(POST) and not VERIFY:
        assert LIB.duplicate_asset(BAY, POST)
    bp = ue.load_asset(POST)
    if not VERIFY:
        bp.modify()
        root = next(components(bp))[0]
        for handle, obj in list(components(bp)):
            if isinstance(obj, ue.RadiusRepairAura):
                SDS.delete_subobject(root, handle, bp)
        if not any(isinstance(obj, ue.RepairPostComponent) for _, obj in components(bp)):
            handle, error = SDS.add_new_subobject(ue.AddNewSubobjectParams(
                parent_handle=root, new_class=ue.RepairPostComponent, blueprint_context=bp))
            assert error.is_empty(), str(error)
            SDS.rename_subobject(handle, ue.Text('RepairCrew'))
        crew = next(obj for _, obj in components(bp) if isinstance(obj, ue.RepairPostComponent))
        crew.set_editor_property('WorkerSquad', ue.load_asset(SQUAD).generated_class())
        if SOVIET:
            identity = next(obj for _, obj in components(bp) if isinstance(obj, ue.RTSComponent))
            identity.set_editor_property('OwningPlayer', 2)
        ue.BlueprintEditorLibrary.compile_blueprint(bp)
        defaults(bp).set_editor_property('New Building Expansion Type', TYPE)
        ue.BlueprintEditorLibrary.compile_blueprint(bp)
        save(bp)
    assert defaults(bp).get_editor_property('New Building Expansion Type') == TYPE
    if SOVIET:
        identity = next(obj for _, obj in components(bp) if isinstance(obj, ue.RTSComponent))
        assert identity.get_editor_property('OwningPlayer') == 2
    assert defaults(ue.load_asset(BAY)).get_editor_property('New Building Expansion Type') == SOURCE
    assert not any(isinstance(obj, ue.RadiusRepairAura) for _, obj in components(bp))
    crew, = [obj for _, obj in components(bp) if isinstance(obj, ue.RepairPostComponent)]
    assert crew.get_editor_property('WorkerSquad') == ue.load_asset(SQUAD).generated_class()
    ue.log_warning('RepairPost crew range=%s delay=%s' % (crew.get_editor_property('RepairAggroRange'),
                                                         crew.get_editor_property('RespawnSeconds')))
    return bp


def register(bp):
    spawner = ue.load_asset(SPAWNER)
    for prop in ['BuildingExpansionMap', 'BxpPreviewMeshMap']:
        mapping = defaults(spawner).get_editor_property(prop)
        expected = bp.generated_class() if prop == 'BuildingExpansionMap' else mapping[SOURCE]
        assert expected
        if not VERIFY:
            spawner.modify()
            mapping[TYPE] = expected
            defaults(spawner).set_editor_property(prop, mapping)
        assert defaults(spawner).get_editor_property(prop)[TYPE] == expected
    if not VERIFY:
        save(spawner)


def items():
    table = ue.load_asset(ITEMS)
    def rows():
        return json.loads(ue.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    before = [row for row in rows() if row['Name'] != ROW]
    entry = dict(next(row for row in before if row['Name'] == 'BTX_GerHQRepairBay'))
    entry.update(Name=ROW, Tooltip='Scavenger Repair Post',
                 Description='Three scavengers automatically repair nearby allied vehicles and structures. '
                             'Fallen crew are replaced while the post stands. Packing up removes the crew.')
    if SOVIET:
        entry.update(Tooltip='Soviet Repair Post',
                     Description='Three HQ engineers automatically repair nearby allied vehicles and structures. '
                                 'Fallen engineers are replaced while the post stands. Packing up removes the crew.')
    if not VERIFY:
        table.modify()
        assert ue.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(before + [entry]))
        assert [row for row in rows() if row['Name'] != ROW] == before
        save(table)
    result, = [row for row in rows() if row['Name'] == ROW]
    assert entry['Tooltip'] in result['Tooltip'] and entry['Description'] in result['Description']


if SOVIET:
    author_soviet_crew()
register(author_post())
items()
ue.log_warning('RepairPost assets passed, verify=%s' % VERIFY)
