import unreal
hits = []
for name in dir(unreal):
    obj = getattr(unreal, name, None)
    if not isinstance(obj, type):
        continue
    for m in dir(obj):
        if "spawn" in m.lower() and not m.startswith("_"):
            hits.append(name + "." + m)
print("\n".join(h for h in hits if not any(s in h for s in ("Niagara", "Particle", "Emitter", "Sound", "Decal", "AI", "Mass", "PCG", "Sequencer", "Movie", "Spline", "Chaos", "Field"))))
