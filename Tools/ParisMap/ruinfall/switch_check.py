"""switch_check.py: does the project setting for falling ruins read back as meant? Run with a config that holds the lines. Reads only."""
import unreal

found = unreal.get_default_object(unreal.load_class(None, '/Script/RTS_Survival.RuinFallProjectSettings')).get_editor_property('CatalogByMap')
unreal.log_warning('RUINFALL SWITCH entries=%d' % len(found))
for name, path in found.items():
    catalog = unreal.load_asset(str(path.export_text() if hasattr(path, 'export_text') else path).strip('"'))
    unreal.log_warning('RUINFALL SWITCH map=%s catalog=%s pieces=%s' % (name, catalog.get_name() if catalog else 'NOT FOUND',
                                                                       len(catalog.get_editor_property('Pieces')) if catalog else 0))
