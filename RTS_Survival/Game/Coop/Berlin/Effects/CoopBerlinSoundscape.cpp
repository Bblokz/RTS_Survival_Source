#include "../Hud/CoopBerlinHud.h"

#include "RTS_Survival/Music/DynamicMusic/RTSDynamicMusicSubsystem.h"

FRTSDynamicMusicProfile CoopBerlinAudio::BattleProfile()
{
	return FCoopSoundscape::MakeBattleProfile();
}
