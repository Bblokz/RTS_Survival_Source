"""Roof height profiles (rendering editor): traces each host along x at a few y and logs the visible surface height."""
import unreal as u
VEH = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/"
HOSTS = [VEH + "TigerII/Ger_Vehicle_TigerII", VEH + "TigerII/Ger_Vehicle_TigerII_Rocketeer",
         VEH + "JagdPanther/Ger_Vehicle_JagdPanther", VEH + "JagdPanther/Bollwerk/Ger_Vehicle_JagdPanther_Bollwerk",
         VEH + "JagdPanther/Pfeil/Ger_Vehicle_JagdPanther_Pfeil"]
SKIP = ("Selection", "Nav", "Decal", "Box", "Capsule", "Sphere")
def log(m): u.log("RT_PROFILE " + m)
world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
actors = u.get_editor_subsystem(u.EditorActorSubsystem)
O = u.Vector(0, 0, 60000)
def run():
  for path in HOSTS:
      host = actors.spawn_actor_from_class(u.EditorAssetLibrary.load_blueprint_class(path), O, u.Rotator(0, 0, 0))
      log("HOST " + path.split("/")[-1])
      for c in host.get_components_by_class(u.PrimitiveComponent):
          o, e, _ = u.SystemLibrary.get_component_bounds(c)
          log("  comp %s %s coll=%s origin z %.0f ext %.0f %.0f %.0f" % (c.get_name(), c.get_class().get_name(), c.get_collision_enabled(), o.z - O.z, e.x, e.y, e.z))
      for ca in host.get_components_by_class(u.ChildActorComponent):
          a = ca.get_editor_property("child_actor")
          if a is None: continue
          for c in a.get_components_by_class(u.PrimitiveComponent):
              o, e, _ = u.SystemLibrary.get_component_bounds(c)
              log("  child %s.%s coll=%s origin x %.0f z %.0f ext %.0f %.0f %.0f" % (a.get_class().get_name(), c.get_name(), c.get_collision_enabled(), o.x - O.x, o.z - O.z, e.x, e.y, e.z))
      for y in (0, 45):
          row = []
          for x in range(320, -380, -20):
              hits = u.SystemLibrary.line_trace_multi(world, u.Vector(O.x + x, O.y + y, O.z + 900), u.Vector(O.x + x, O.y + y, O.z - 50),
                                                      u.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], u.DrawDebugTrace.NONE, True)
              z = None
              for h in hits or []:
                  t = h.to_tuple()
                  comp = t[10]
                  if comp is None or any(s in comp.get_name() for s in SKIP): continue
                  a = t[9]
                  if a == host or (a and a.get_attach_parent_actor() == host):
                      z = "%d%s" % (t[4].z - O.z, comp.get_name()[0]); break
              row.append("%d:%s" % (x, z))
          log("  y=%d %s" % (y, " ".join(row)))
      actors.destroy_actor(host)
try:
    run()
finally:
    u.SystemLibrary.quit_editor()
