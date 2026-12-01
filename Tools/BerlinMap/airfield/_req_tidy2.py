exec(open('D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/airfield/airfield_build.py', encoding='utf-8').read().replace("\nrun_step(", "\n#run_step("))
exec(open('D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/airfield/airfield_round7.py', encoding='utf-8').read().replace("\nrun_round7()", "\n#run_round7()"))
end = PAD_ALONG[4] - PAD_HALF - 450.0
# Critic r7: pad 4's drum pallet stood alone at the apron edge; it joins its mast at the row end.
print('pallet 4', move_group(('AF_Kit_Pallet_4', 'AF_Kit_Drum_4_'), end + 250.0, PAD_ACROSS + 250.0))
# Critic r7: the yard's pallet stacks sat apart; they continue the crate row.
for k, along in enumerate((9330.0, 9560.0)):
    a = [x for x in all_actors() if x.get_actor_label() == 'AF_Yard_PalletStack_%d' % k][0]
    x, y = row_point(along, -1600.0)
    a.set_actor_location(unreal.Vector(x, y, ground(x, y)), False, False)
    a.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=0.0, yaw=PAD_YAW), False)
print('yard stacks in the crate row')
