#!/bin/bash
# The last picture run in two halves (ONLY=lasta, ONLY=lastb). A copy of shots.sh, which a waiting run held open on 2026-12-26.
# usage: [MAP=<package>] [SIZE=1280x720] shots.sh <name>      Output: Saved/Warsaw/mission/shots/<name>_*.png
source D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/mission/content/unreal_run.sh
NAME=$1; SIZE=${SIZE:-1920x1080}; MAP=${MAP:-/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau}
source $W/mission/one_game.sh
if [ -z "$WARSAW_IN_SLOT" ]; then
  export WARSAW_IN_SLOT=1 MAP SIZE ONLY
  queue_game python $W/run_locked.py gpu warsaw-mission --wait 240 -- "C:/Program Files/Git/usr/bin/bash.exe" $W/mission/shots_last.sh "$NAME"
  exit $?
fi
export PATH="/usr/bin:$PATH"
Q="Exec scalability 3"
SCRIPT="Go Start;$Q;Wait 8;Shot ${NAME}_01_film_a;Wait 22;Shot ${NAME}_02_film_b;Units;Cut;Wait 4;Shot ${NAME}_03_praga"
SCRIPT="$SCRIPT;Go LandingHeld;$Q;Cut;Truck;Wait 2;Shot ${NAME}_04_truck_choice;Look hq;Wait 2;Shot ${NAME}_04b_truck;Look pocket_power;Wait 3;Shot ${NAME}_05_power_sign"
SCRIPT="$SCRIPT;Go TwoRaids;$Q;Cut;Wait 13;Shot ${NAME}_06_blocked;Look pocket_brewery;Wait 4;Shot ${NAME}_07_brewery_sign;Look pocket_oldtown;Wait 4;Shot ${NAME}_08_oldtown_sign"
SCRIPT="$SCRIPT;Go LateDivision;$Q;Cut;Wait 5;Shot ${NAME}_09_division"
SCRIPT="$SCRIPT;Go GateFight;$Q;Cut;Reinforce GateFight cp_gate_road;Wait 14;Look cp_gate_road;Wait 2;Shot ${NAME}_10_gate;March g_gate;Wait 14;Look g_gate;Wait 2;Shot ${NAME}_10b_gate"
SCRIPT="$SCRIPT;Go GateBreach;$Q;Wait 5;Shot ${NAME}_11_breach_film;Cut;Wait 5;Shot ${NAME}_12_vault_clock;Look vault;Wait 3;Shot ${NAME}_13_vault"
# The first silo falls in while the camera looks at the vault: roof dust.
SCRIPT="$SCRIPT;Vault 272;Wait 3;Shot ${NAME}_13b_collapse;Wait 2;Shot ${NAME}_13c_collapse;Wait 4;Shot ${NAME}_13d_collapse"
# -deterministicaudio: nobody hears it, but the voice lines run, so their subtitles are in the pictures.
# The Old Town still lives at this checkpoint, so the victory film has both shots; the first one shows where the Harvest banners hung.
SCRIPT="$SCRIPT;Go SecondWayBreach;$Q;Cut;Wait 5;Win;Wait 2.5;Shot ${NAME}_14_win_citadel;Wait 6;Shot ${NAME}_14_win_oldtown;Cut;Wait 14;Shot ${NAME}_15_victory"
SCRIPT="$SCRIPT;Go VaultLastMinute;$Q;Cut;Vault 2;Wait 8;Cut;Wait 6;Shot ${NAME}_16_defeat;Wait 2;Quit"
# ONLY=missing: the screens that the first round did not show. Film: the headquarters in the last shot, no bars; after it the bars are back.
if [ "$ONLY" = missing ]; then
  SCRIPT="Go Start;$Q;Wait 24;Shot ${NAME}_01_citadel;Wait 7;Shot ${NAME}_02_hq_a;Wait 3;Shot ${NAME}_02_hq_b;Wait 3;Shot ${NAME}_02_hq_c;Wait 6;Shot ${NAME}_03_after_film"
  SCRIPT="$SCRIPT;Go LandingHeld;$Q;Cut;Truck;Wait 2;Look truck;Wait 1;Shot ${NAME}_04_battlefield;Send Power;Wait 3;Map;Wait 2;Shot ${NAME}_05_tactical_map;Map;Look pocket_power;Wait 3;Shot ${NAME}_06_power"
  SCRIPT="$SCRIPT;Go TwoRaids;$Q;Cut;Truck;Wait 1;Truck;Wait 1;Send Brewery;Wait 10;Look pocket_brewery;Wait 3;Shot ${NAME}_06b_brewery;Map;Wait 2;Shot ${NAME}_06c_map_blocked;Map"
  SCRIPT="$SCRIPT;Go PowerJoined;$Q;Cut;Reveal;Raid Power;Look pocket_power;Wait 4;Shot ${NAME}_07_guns_a;Wait 40;Shot ${NAME}_07_guns_b;Wait 15;Shot ${NAME}_07_guns_c;Look pocket_brewery;Wait 4;Shot ${NAME}_08_brewery"
  SCRIPT="$SCRIPT;Go LateDivision;$Q;Cut;Reveal;Wait 5;Shot ${NAME}_09_countdown;Wait 62;Look hq;Wait 2;Shot ${NAME}_09_division"
  SCRIPT="$SCRIPT;Go GateFight;$Q;Cut;Reveal;Wait 14;March g_gate;Wait 14;Look g_gate;Wait 2;Shot ${NAME}_10_gate;Wait 12;Shot ${NAME}_10b_gate"
  SCRIPT="$SCRIPT;Assault;Breach;Wait 2;Shot ${NAME}_11_breach_film;Wait 4;Shot ${NAME}_11b_breach_film;Cut;Wait 3;Shot ${NAME}_12_after_skip;Map;Wait 2;Shot ${NAME}_12b_map_vault;Quit"
fi
WAY=()
# ONLY=last: every film shot in its middle, the ring of a shell in the air, a truck at the Old Town, and the names of the effects in two pictures.
# lasta and lastb are its two halves, one slot each: all films but the breach of the gate, then the effects by name, shells and the gate.
if [ "$ONLY" = last ] || [ "$ONLY" = lasta ] || [ "$ONLY" = lastb ]; then
  film() { echo ";Film $1;Wait $2;Shot ${NAME}_film_$1$3"; }
  # The film of the start itself runs for some 22 s before the script goes on, so it is played once more from its beginning.
  SCRIPT="Go Start;$Q;Cut;Wait 2;Film Opening;Wait 6.8;Shot ${NAME}_film_Opening_1;Wait 14.7;Shot ${NAME}_film_Opening_2;Wait 12.6;Shot ${NAME}_film_Opening_3;Wait 6.4;Shot ${NAME}_film_Opening_4;Wait 3.4;Shot ${NAME}_film_Opening_5;Wait 6.4;Shot ${NAME}_film_Opening_6;Wait 6.2;Shot ${NAME}_film_Opening_7"
  SCRIPT="$SCRIPT;Go LandingHeld;$Q;Cut;Wait 2"
  for F in LandingNorth LandingMiddle LandingSouth; do SCRIPT="$SCRIPT$(film $F 4.4);Cut;Wait 1"; done
  SCRIPT="$SCRIPT;Truck;Wait 2;Send OldTown;Wait 45;Look truck;Wait 1;Shot ${NAME}_truck_oldtown_a;Wait 12;Look truck;Wait 1;Shot ${NAME}_truck_oldtown_b;Wait 12;Look pocket_oldtown;Wait 1;Shot ${NAME}_truck_oldtown_c"
  SCRIPT="$SCRIPT;Go LandingHeld;$Q;Cut;Wait 2"
  for F in Brewery Power OldTown; do SCRIPT="$SCRIPT;Kill $F;Cut;Wait 1$(film Fallen$F 3.7);Cut;Wait 1"; done
  SCRIPT="$SCRIPT;Go SecondWay;$Q;Cut;Wait 2$(film JoinedBrewery 4.2);Cut;Wait 1$(film JoinedPower 4.2);Cut;Wait 1$(film JoinedOldTown 5.1);Cut;Wait 1$(film SecondWay 4.1);Cut;Wait 1"
  SCRIPT="$SCRIPT;Breach Second;Wait 1.6;Shot ${NAME}_film_BreachSecondWay_1;Wait 5.2;Shot ${NAME}_film_BreachSecondWay_2;Cut;Wait 2"
  for F in VictoryMost VictoryHalf VictoryLittle; do SCRIPT="$SCRIPT$(film $F 2.6 _1);Wait 5.6;Shot ${NAME}_film_${F}_2;Cut;Wait 1"; done
  SCRIPT="$SCRIPT$(film DefeatHQ 4)"
  SCRIPT="$SCRIPT;Go VaultLastMinute;$Q;Cut;Vault 2;Wait 6;Shot ${NAME}_film_DefeatVault"
  [ "$ONLY" = lasta ] && SCRIPT="$SCRIPT;Quit"
  # The 10 s picture of the tactical map at every load: no pit and no tower of the Harvest may stand in it.
  [ "$ONLY" = lasta ] && WAY=("-WarsawMapPicture=$NAME")
  if [ "$ONLY" != lasta ]; then
  [ "$ONLY" = lastb ] && SCRIPT="Wait 1"
  SCRIPT="$SCRIPT;Go PowerJoined;$Q;Cut;Reveal;Raid Power;Look pocket_power;Wait 34"
  for I in 1 2 3 4 5 6; do SCRIPT="$SCRIPT;Wait 3;Effects;Shot ${NAME}_ring_$I"; done
  # Two green arcs beside the power station, 80 seconds after TwoRaids (map_picture_5_second_080): what are they?
  SCRIPT="$SCRIPT;Go TwoRaids;$Q;Cut;Look pocket_power;Wait 62"
  for I in 1 2 3 4 5 6 7 8; do SCRIPT="$SCRIPT;Wait 3;Effects;Shot ${NAME}_green_$I"; done
  SCRIPT="$SCRIPT;Go GateFight;$Q;Cut;Reveal;Wait 14;March rad_saxon;Look rad_saxon;Wait 14"
  for I in 1 2 3 4 5 6 7 8 9; do SCRIPT="$SCRIPT;Wait 4;Shot ${NAME}_shells_$I"; done
  SCRIPT="$SCRIPT;March g_gate;Wait 14;Assault;Breach;Wait 1.6;Effects;Shot ${NAME}_film_BreachGate_1;Wait 5.2;Effects;Shot ${NAME}_film_BreachGate_2;Cut;Wait 3;$(python $(dirname $0)/old_town_houses.py $NAME);$(python $(dirname $0)/check_play.py script sight_card)"
  fi
fi
# ONLY=twice: is the picture under the tactical map whole? The later checkpoint first, then the earlier one, then the later one again.
if [ "$ONLY" = twice ]; then
  SCRIPT="Go TwoRaids;$Q;Wait 20;Cut;Map;Wait 2;Shot ${NAME}_1_raids;Go LandingHeld;$Q;Wait 20;Cut;Map;Wait 2;Shot ${NAME}_2_landing"
  SCRIPT="$SCRIPT;Go TwoRaids;$Q;Wait 20;Cut;Map;Wait 2;Shot ${NAME}_3_raids;Quit"
fi
# ONLY=map: the battlefield without anything of the mission on it, and the tactical map with its plate.
if [ "$ONLY" = map ]; then
  SCRIPT="Go LandingHeld;$Q;Cut;Truck;Wait 1;Truck;Wait 1;Send Power;Wait 8;Look pocket_brewery;Wait 3;Shot ${NAME}_battlefield;Plate;Map;Wait 2;Shot ${NAME}_tactical_map"
  SCRIPT="$SCRIPT;Go TwoRaids;$Q;Cut;Truck;Wait 1;Send Brewery;Wait 10;Map;Wait 2;Shot ${NAME}_tactical_map_blocked;Plate;Quit"
fi
# ONLY=picture: when does the map capture itself, and what was still loading? Nothing is set after a load, as for a player; the last
# start has the quality switch of the other rounds. ONLY=campaign: the same through the faction map and the world map.
if [ "$ONLY" = picture ]; then
  WAY=("-WarsawMapPicture=$NAME")
  SCRIPT="Wait 90;Go Start;Wait 90;Go VaultLastMinute;Cut;Vault 2;Wait 8;Cut;Wait 6;Go Start;Wait 90;Go TwoRaids;Wait 90;Go TwoRaids;$Q;Wait 90;Quit"
fi
if [ "$ONLY" = campaign ]; then
  WAY=("-WarsawMapPicture=$NAME" -WarsawCampaign=Breakthrough -RTSWorldCampaignSaveSlot=WarsawTest)
  SCRIPT="Wait 90;Go Start;Wait 90;Quit"
fi
# ONLY=hidden: two campaign starts with the watcher of the map picture; in the second one picture per shot of the opening film, and who of the
# Harvest is hidden before, while and after three tanks stand in the Citadel next to the battery.
if [ "$ONLY" = hidden ]; then
  WAY=("-WarsawMapPicture=$NAME" -WarsawCampaign=Breakthrough -RTSWorldCampaignSaveSlot=WarsawTest)
  WHO="Exec getall BuildingExpansion bHidden;Exec getall TankMaster bHidden;Exec getall SquadUnit bHidden"
  SCRIPT="Wait 90;Go Start;$Q;Wait 6.8;Shot ${NAME}_Opening_1;$WHO;Wait 14.7;Shot ${NAME}_Opening_2;Wait 12.6;Shot ${NAME}_Opening_3;$WHO;Wait 6.4;Shot ${NAME}_Opening_4;Wait 3.4;Shot ${NAME}_Opening_5;Wait 6.4;Shot ${NAME}_Opening_6;$WHO;Wait 6.2;Shot ${NAME}_Opening_7"
  SCRIPT="$SCRIPT;Wait 6;Cut;Wait 8;Look dz_breach;Wait 2;$WHO;Shot ${NAME}_unseen;Spawn 225,-165 Tank_PzIV_G*3;Wait 7;$WHO;Shot ${NAME}_seen_a;Wait 4;$WHO;Shot ${NAME}_seen_b;Wait 4;$WHO;Shot ${NAME}_seen_c;Disband;Wait 10;$WHO;Shot ${NAME}_unseen_again;Quit"
fi
L=$R/Saved/Warsaw/mission/logs/shots_$NAME
take_game
mkdir -p $R/Saved/Warsaw/mission/shots
PIE=/Script/RTS_Survival.RTSGameInstancePIEDeveloperSettings
python $W/mission/limit.py 1200 "$BIN/UnrealEditor-Cmd.exe" $R/RTS_Survival.uproject $MAP -game -unattended -nosplash -deterministicaudio -NoLiveCoding \
  -DisablePlugins=Fab,BpGeneratorUltimate -RenderOffscreen -windowed -ForceRes -ResX=${SIZE%x*} -ResY=${SIZE#*x} \
  "-ini:Game:[$PIE]:bApplyPIEStartupOverrides=True,[$PIE]:DifficultyLevel=Normal" "-WarsawScript=$SCRIPT" "${WAY[@]}" -abslog=$L.log > $L.out 2>&1
echo "shots: exit $?"
ls $R/Saved/Warsaw/mission/shots | grep "^${NAME}_" | wc -l
