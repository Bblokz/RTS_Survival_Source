# Headless: shortens the holds in the landing clips (owner feedback: "the landing roll has a short pause before the man
# lies flat"). Land_Roll sits on the ground 0.60-0.83 s and kneels 1.07-1.43 s; Land_Hard kneels 0.53-1.07 s. Those
# spans play faster; the first and last poses (P_Air, P_Prone seams) are untouched. Lines start with "CER".
# Originals: Saved/CrewEscape/Anims/backup_retime. Run once: re-running would shorten the already shortened clips.
import sys
sys.path.append('D:/UE5Projects/RTS_Survival/Source/Tools/CrewEscape/Anims')
import unreal
import ce_clip_tools as T

PLANS = {
    # (start, end, rate): rate 2 = the span plays in half the time.
    'AN_CrewEscape_Land_Roll': [(0.0, 0.60, 1.0), (0.60, 0.83, 2.0), (0.83, 1.07, 1.0), (1.07, 1.43, 2.2),
                                (1.43, None, 1.0)],
    'AN_CrewEscape_Land_Hard': [(0.0, 0.53, 1.0), (0.53, 1.07, 1.9), (1.07, None, 1.0)],
}

for name, plan in PLANS.items():
    anim = T.load(name)
    before = anim.get_play_length()
    segments = [T.sample(anim, t0, t1, rate) for (t0, t1, rate) in plan]
    keys = T.concat(*segments)
    result = T.write_clip(name, keys)
    unreal.log('CER %s before=%.3f after=%.3f frames=%d saved=%s' % (name, before, result['length'], result['frames'],
                                                                     result['saved']))
for clip, at, boundary in [('AN_CrewEscape_Land_Roll', 'start', 'P_Air'), ('AN_CrewEscape_Land_Roll', 'end', 'P_Prone'),
                           ('AN_CrewEscape_Land_Hard', 'start', 'P_Air'), ('AN_CrewEscape_Land_Hard', 'end', 'P_Prone')]:
    unreal.log('CER seam %s %s %s %s' % (clip, at, boundary, T.boundary_error(clip, at, boundary)))
unreal.log('CER done')
