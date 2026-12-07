"""Dump the UE 5.5 python docs of the retarget API (controller methods, op classes, settings structs)."""
import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/retarget_api.txt'
lines = []
for cls in [unreal.IKRetargeterController, unreal.IKRigController, unreal.IKRetargetBatchOperation]:
    for m in dir(cls):
        if m.startswith('_') or m in dir(unreal.Object):
            continue
        lines.append(f'=== {cls.__name__}.{m}\n{getattr(cls, m).__doc__}')
for name in dir(unreal):
    low = name.lower()
    if ('retarget' in low or 'ikrig' in low or 'rootmotion' in low) and not low.startswith('_'):
        obj = getattr(unreal, name)
        lines.append(f'##### {name}\n{obj.__doc__}')
for name in ['AnimSequence', 'RootMotionRootLock', 'AnimationLibrary', 'AnimPoseExtensions']:
    if hasattr(unreal, name):
        lines.append(f'##### {name}\n{getattr(unreal, name).__doc__}')
open(OUT, 'w', encoding='utf-8').write('\n'.join(lines))
print('API DUMP DONE')
