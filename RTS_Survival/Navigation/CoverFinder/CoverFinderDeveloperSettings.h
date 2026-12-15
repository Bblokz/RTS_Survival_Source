#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "GameFramework/Actor.h"
#include "CoverFinderDeveloperSettings.generated.h"

/**
 * @brief Exposes the small set of accuracy, cadence, and budget controls needed to tune infantry cover discovery.
 * Geometry classification details remain internal so maps share one predictable definition of cover.
 */
class UNavigationQueryFilter;
class UStaticMesh;
class UInfantryStressBehaviour;

/** One class of actors whose cover is read from mesh sockets, with how soldiers use that cover. */
USTRUCT()
struct FRTSSocketCoverActorClass
{
	GENERATED_BODY()

	UPROPERTY(Config, EditAnywhere, Category="Cover From Sockets")
	TSoftClassPtr<AActor> ActorClass;

	// Off: a soldier holds the point where the socket lands on the navmesh. On: he walks to that navmesh point
	// and is then placed on the socket itself, and put back on the navmesh point when he leaves. For actors
	// that keep infantry navigation away from their sockets, such as a trench that blocks tanks.
	UPROPERTY(Config, EditAnywhere, Category="Cover From Sockets")
	bool bSnapSoldiersToSockets = false;
};

UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Infantry Cover Finder"))
class RTS_SURVIVAL_API URTSCoverFinderDeveloperSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	URTSCoverFinderDeveloperSettings();

	UPROPERTY(Config, EditAnywhere, Category="Cover Search")
	bool bM_EnableCoverSearch = true;

	UPROPERTY(Config, EditAnywhere, Category="Cover Search", meta=(ClampMin="1.0", UIMin="1.0", UIMax="60.0", Units="s"))
	float M_RescanIntervalSeconds = 5.0f;

	UPROPERTY(Config, EditAnywhere, Category="Cover Search", meta=(ClampMin="60.0", UIMin="60.0", UIMax="300.0", Units="cm"))
	float M_SearchGridSpacing = 200.0f;

	UPROPERTY(Config, EditAnywhere, Category="Cover Search", meta=(ClampMin="0.05", UIMin="0.05", UIMax="2.0", Units="ms"))
	float M_GameThreadBudgetMilliseconds = 0.35f;

	// Budget for the very first scan of a map. Nothing can take cover until that scan is published, so it may
	// cost more per frame than the periodic refreshes that follow it.
	UPROPERTY(Config, EditAnywhere, Category="Cover Search", meta=(ClampMin="0.05", UIMin="0.35", UIMax="10.0", Units="ms"))
	float M_FirstScanGameThreadBudgetMilliseconds = 4.0f;

	// A rescan samples only the areas around bodies that appeared, moved or disappeared since the scan before (a
	// broken wall, a new wreck, a driving tank) and keeps the cover found elsewhere. A full rescan of a large map
	// takes over a minute at the budget above, so without this cover lags the battle by that much. The first scan,
	// a changed setting and RTS.CoverFinder.Rescan still sample everything; so does a rescan where over half changed.
	UPROPERTY(Config, EditAnywhere, Category="Cover Search")
	bool bM_RescanOnlyChangedAreas = true;

	// Each rescan of only the changed areas also samples one in this many parts of the map again, so cover kept
	// from earlier scans is renewed every this many rescans even where no body changed (a navmesh change, for
	// instance). Zero never renews it.
	UPROPERTY(Config, EditAnywhere, Category="Cover Search", meta=(ClampMin="0", UIMin="0", UIMax="120",
		EditCondition="bM_RescanOnlyChangedAreas"))
	int32 M_ChangedAreaRefreshScans = 30;

	UPROPERTY(Config, EditAnywhere, Category="Automatic Cover")
	bool bM_EnableAutomaticCoverUse = true;

	// With only squads selected, shows where each soldier will go under the cursor and sends them exactly there.
	// Off, squads move with the regular formation slots again.
	UPROPERTY(Config, EditAnywhere, Category="Squad Move Preview")
	bool bM_EnableSquadMovePreview = true;

	// The meshes the preview stands on each planned position, one per stance. Standing cover uses the high
	// cover mesh for both of its sides.
	UPROPERTY(Config, EditAnywhere, Category="Squad Move Preview")
	TSoftObjectPtr<UStaticMesh> M_PreviewStanceNoCover = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(
		TEXT("/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Stances/SM_Stance_NoCover.SM_Stance_NoCover")));

	UPROPERTY(Config, EditAnywhere, Category="Squad Move Preview")
	TSoftObjectPtr<UStaticMesh> M_PreviewStanceCrouchCover = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(
		TEXT("/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Stances/SM_Stance_CrouchCover.SM_Stance_CrouchCover")));

	UPROPERTY(Config, EditAnywhere, Category="Squad Move Preview")
	TSoftObjectPtr<UStaticMesh> M_PreviewStanceHighCover = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(
		TEXT("/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Stances/SM_Stance_HighCover.SM_Stance_HighCover")));

	UPROPERTY(Config, EditAnywhere, Category="Squad Move Preview")
	TSoftObjectPtr<UStaticMesh> M_PreviewStanceProneCover = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(
		TEXT("/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Stances/SM_Stance_ProneCover.SM_Stance_ProneCover")));

	UPROPERTY(Config, EditAnywhere, Category="Squad Move Preview")
	TSoftObjectPtr<UStaticMesh> M_PreviewStanceTrenchCover = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(
		TEXT("/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Stances/SM_Stance_TrenchCover.SM_Stance_TrenchCover")));

	// Soldier caught mid-throw, stood where a squad would throw from when a grenade is aimed out of its range.
	// Baked with RTS.GrenadePreview.BakeThrowStance; when unset the no-cover stance stands in.
	UPROPERTY(Config, EditAnywhere, Category="Squad Move Preview")
	TSoftObjectPtr<UStaticMesh> M_PreviewStanceGrenadeThrow = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(
		TEXT("/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Stances/SM_Stance_GrenadeThrow.SM_Stance_GrenadeThrow")));

	// Instances of each stance mesh that are created up front, so a preview never has to allocate while the
	// cursor moves. A selection that needs more of one stance makes that stance's pool grow once.
	UPROPERTY(Config, EditAnywhere, Category="Squad Move Preview", meta=(ClampMin="0", ClampMax="512", UIMin="0", UIMax="128"))
	int32 M_PreviewStancePreloadCount = 32;

	// Added to the yaw of every stance mesh. The stance meshes were made from character poses and look along
	// their Y axis, like the character mesh they came from, so they are turned a quarter back.
	UPROPERTY(Config, EditAnywhere, Category="Squad Move Preview", meta=(ClampMin="-180.0", ClampMax="180.0", UIMin="-180.0", UIMax="180.0", Units="deg"))
	float M_PreviewStanceYawOffsetDegrees = -90.0f;

	// Limits how far an otherwise idle or already-in-range infantry unit may reposition itself for cover.
	UPROPERTY(Config, EditAnywhere, Category="Automatic Cover", meta=(ClampMin="100.0", UIMin="100.0", UIMax="2500.0", Units="cm"))
	float M_AutomaticCoverSearchRadius = 1200.0f;

	// The same limit for infantry of the enemy (player 2). Larger than the player's, so enemy squads move into
	// cover that is further away by themselves instead of standing in the open, which makes them feel alive.
	UPROPERTY(Config, EditAnywhere, Category="Automatic Cover", meta=(ClampMin="100.0", UIMin="100.0", UIMax="5000.0", Units="cm"))
	float M_EnemyAutomaticCoverSearchRadius = 2500.0f;

	// How often a soldier running to crouch or prone cover finishes the run with one of the approach moves of
	// its animation Blueprint (CoverAnimations > ApproachMoves), such as a slide or a roll. The move is only
	// played when it ends exactly on the cover position; otherwise the soldier walks in as usual. Zero never.
	UPROPERTY(Config, EditAnywhere, Category="Automatic Cover", meta=(ClampMin="0", ClampMax="100", UIMin="0", UIMax="100", Units="%"))
	int32 M_CoverApproachMoveChancePercent = 30;

	// Lets a soldier in cover that loses health quickly get stressed: it sprays blind fire, then runs to cover
	// further from its enemy and sprays again. How much a soldier takes is the StressTolerance of its squad.
	UPROPERTY(Config, EditAnywhere, Category="Infantry Stress")
	bool bM_EnableInfantryStress = true;

	// The behaviour a stressed soldier's weapon gets for as long as the stress lasts. Set a Blueprint class
	// derived from InfantryStressBehaviour here to change its weapon multipliers or to add effects.
	UPROPERTY(Config, EditAnywhere, Category="Infantry Stress")
	TSoftClassPtr<UInfantryStressBehaviour> M_InfantryStressBehaviourClass = TSoftClassPtr<UInfantryStressBehaviour>(
		FSoftObjectPath(TEXT("/Script/RTS_Survival.InfantryStressBehaviour")));

	// How long stress lasts. The first half the soldier sprays from where he is; then he runs for cover further
	// away and sprays from there for whatever time is left.
	UPROPERTY(Config, EditAnywhere, Category="Infantry Stress", meta=(ClampMin="1.0", UIMin="2.0", UIMax="60.0", Units="s"))
	float M_InfantryStressDuration = 12.0f;

	// How quickly health has to be lost: a soldier gets stressed when he loses his squad's StressTolerance part
	// of his maximum health within this time. Longer makes every soldier easier to stress.
	UPROPERTY(Config, EditAnywhere, Category="Infantry Stress", meta=(ClampMin="0.5", UIMin="0.5", UIMax="20.0", Units="s"))
	float M_InfantryStressHealthLossWindowSeconds = 4.0f;

	// How much faster a stressed soldier runs to his new cover; kept until the stress is over.
	UPROPERTY(Config, EditAnywhere, Category="Infantry Stress", meta=(ClampMin="1.0", ClampMax="3.0", UIMin="1.0", UIMax="2.5"))
	float M_InfantryStressSpeedMultiplier = 1.5f;

	// How far from where he is a stressed soldier may run for cover that lies further from his enemy. May be
	// larger than the automatic cover search radius.
	UPROPERTY(Config, EditAnywhere, Category="Infantry Stress", meta=(ClampMin="100.0", UIMin="500.0", UIMax="6000.0", Units="cm"))
	float M_InfantryStressedCoverMaxDisplacement = 3000.0f;

	// After stress has worn off, the soldier cannot get stressed again for this long.
	UPROPERTY(Config, EditAnywhere, Category="Infantry Stress", meta=(ClampMin="0.0", UIMin="0.0", UIMax="120.0", Units="s"))
	float M_InfantryStressRecoverySeconds = 15.0f;

	// Staggers decisions across frames; movement completion itself is still handled immediately by the AI callback.
	UPROPERTY(Config, EditAnywhere, Category="Automatic Cover", meta=(ClampMin="1", ClampMax="64", UIMin="1", UIMax="32"))
	int32 M_MaximumTacticalUnitUpdatesPerFrame = 8;

	// In a firefight soldiers pick cover by where the enemy is instead of taking the nearest point, and move to a
	// clearly better point when the enemy has moved around their cover.
	UPROPERTY(Config, EditAnywhere, Category="Combat Cover")
	bool bM_EnableCombatCoverRepositioning = true;

	// How far left or right of straight ahead a soldier in cover can aim; the range of the cover aim offsets.
	// A point from which the target is further to the side than this is never used against that target.
	UPROPERTY(Config, EditAnywhere, Category="Combat Cover", meta=(ClampMin="20.0", ClampMax="90.0", UIMin="20.0", UIMax="90.0", Units="deg"))
	float M_CombatCoverMaximumAimYawDegrees = 90.0f;

	// An enemy within this angle of straight ahead counts as blocked by the cover. Smaller values make soldiers
	// insist on cover that squarely faces the enemy and reposition sooner when flanked.
	UPROPERTY(Config, EditAnywhere, Category="Combat Cover", meta=(ClampMin="10.0", ClampMax="90.0", UIMin="10.0", UIMax="90.0", Units="deg"))
	float M_CombatCoverProtectedHalfAngleDegrees = 60.0f;

	// How much it counts that the cover stands between the soldier and the enemies its squad is fighting.
	UPROPERTY(Config, EditAnywhere, Category="Combat Cover", meta=(ClampMin="0.0", UIMin="0.0", UIMax="3.0"))
	float M_CombatCoverProtectionWeight = 1.0f;

	// How much it counts that the soldier's own target is straight ahead instead of off to one side.
	UPROPERTY(Config, EditAnywhere, Category="Combat Cover", meta=(ClampMin="0.0", UIMin="0.0", UIMax="3.0"))
	float M_CombatCoverFacingWeight = 0.5f;

	// How much a long walk under fire counts against a point; the full weight applies at the reposition radius,
	// and the longer walks of a soldier's first cover search cost proportionally more.
	UPROPERTY(Config, EditAnywhere, Category="Combat Cover", meta=(ClampMin="0.0", UIMin="0.0", UIMax="3.0"))
	float M_CombatCoverTravelWeight = 0.4f;

	// A soldier already in cover only looks this far for a better point.
	UPROPERTY(Config, EditAnywhere, Category="Combat Cover", meta=(ClampMin="100.0", UIMin="100.0", UIMax="2500.0", Units="cm"))
	float M_CombatCoverRepositionRadius = 900.0f;

	// A better point must beat the occupied one by this much score before the soldier leaves. Higher values
	// keep soldiers in place; lower values make them hop between similar points.
	UPROPERTY(Config, EditAnywhere, Category="Combat Cover", meta=(ClampMin="0.0", UIMin="0.0", UIMax="2.0"))
	float M_CombatCoverMinimumScoreGain = 0.3f;

	// Combat cover stays at least this share of the soldier's weapon range away from its target, so riflemen
	// keep a firing distance while short-ranged weapons such as SMGs and flamethrowers may close in further.
	// A soldier the enemy walked up to may still take cover no closer than where it stands. Zero disables.
	UPROPERTY(Config, EditAnywhere, Category="Combat Cover", meta=(ClampMin="0.0", ClampMax="0.9", UIMin="0.0", UIMax="0.9"))
	float M_CombatCoverMinimumEngagementRangeRatio = 0.35f;

	// How much closer to its target a soldier may get by walking to combat cover. Sideways and backward moves
	// are not limited. Zero disables.
	UPROPERTY(Config, EditAnywhere, Category="Combat Cover", meta=(ClampMin="0.0", UIMin="0.0", UIMax="2500.0", Units="cm"))
	float M_CombatCoverMaximumAdvanceDistance = 600.0f;

	// A soldier stays at least this long on a point before it may move to a better one.
	UPROPERTY(Config, EditAnywhere, Category="Combat Cover", meta=(ClampMin="0.0", UIMin="0.0", UIMax="30.0", Units="s"))
	float M_CombatCoverMinimumHoldSeconds = 6.0f;

	// How often a soldier in cover compares its point with the others around it.
	UPROPERTY(Config, EditAnywhere, Category="Combat Cover", meta=(ClampMin="0.5", UIMin="0.5", UIMax="15.0", Units="s"))
	float M_CombatCoverReevaluationSeconds = 3.0f;

	// How long a soldier stays hidden in cover that it cannot engage its current target from, before it gives
	// the cover up. Weapons change target often and targets move; without this a soldier leaves cover for the
	// open on every change. Zero leaves at once. A squad that was ordered to attack a specific enemy never
	// waits: a soldier that cannot engage that enemy from its cover leaves immediately.
	UPROPERTY(Config, EditAnywhere, Category="Combat Cover", meta=(ClampMin="0.0", ClampMax="15.0", UIMin="0.0", UIMax="10.0", Units="s"))
	float M_CoverTargetChangeToleranceSeconds = 2.5f;

	// How long a soldier keeps a cover point that the latest cover scan did not find again. A scan misses a
	// point for a moment when another soldier walks through it; without this the occupant gets up and walks back
	// in a few seconds later. Cover whose object was destroyed is always given up at once.
	UPROPERTY(Config, EditAnywhere, Category="Combat Cover", meta=(ClampMin="0.0", ClampMax="60.0", UIMin="0.0", UIMax="30.0", Units="s"))
	float M_CoverPointLossToleranceSeconds = 12.0f;

	// How long a soldier that stepped out of standing cover holds its firing position, without firing, after its
	// weapon lost its target or swapped to an enemy this point cannot reach. Weapons change target all the time;
	// without this the soldier steps back and out again on every change. Zero steps back at once.
	UPROPERTY(Config, EditAnywhere, Category="Combat Cover", meta=(ClampMin="0.0", ClampMax="10.0", UIMin="0.0", UIMax="6.0", Units="s"))
	float M_StandingCoverTargetLossHoldSeconds = 2.0f;

	// Shortest time a soldier stays behind standing cover after stepping back before it steps out again.
	// An attack order from the player is never delayed by this.
	UPROPERTY(Config, EditAnywhere, Category="Combat Cover", meta=(ClampMin="0.0", ClampMax="10.0", UIMin="0.0", UIMax="6.0", Units="s"))
	float M_StandingCoverMinimumHiddenSeconds = 1.0f;

	// Enemies taken into account per soldier: its own target first, then the targets of its squad mates.
	UPROPERTY(Config, EditAnywhere, Category="Combat Cover", meta=(ClampMin="1", ClampMax="8", UIMin="1", UIMax="8"))
	int32 M_CombatCoverMaximumThreats = 6;

	// Finds cover a soldier lies behind: bumps in the landscape and low objects that reach knee height (30 cm)
	// but are too low to crouch behind. Costs one extra probe only where something low was hit.
	UPROPERTY(Config, EditAnywhere, Category="Prone Cover")
	bool bM_FindProneCover = true;

	// Prone cover must top out below this height, or the lying soldier cannot fire over it.
	UPROPERTY(Config, EditAnywhere, Category="Prone Cover", meta=(ClampMin="35.0", ClampMax="85.0", UIMin="35.0", UIMax="85.0", Units="cm", EditCondition="bM_FindProneCover"))
	float M_ProneCoverMaximumHeight = 60.0f;

	// How steep the face of a bump must be to count. Lower values also accept gentle rises in the ground.
	UPROPERTY(Config, EditAnywhere, Category="Prone Cover", meta=(ClampMin="10.0", ClampMax="80.0", UIMin="10.0", UIMax="80.0", Units="deg", EditCondition="bM_FindProneCover"))
	float M_ProneCoverMinimumSlopeDegrees = 25.0f;

	// Distance from the face of the cover to the middle of the lying soldier. Match it to the prone animation,
	// so the soldier's head ends up just behind the cover.
	UPROPERTY(Config, EditAnywhere, Category="Prone Cover", meta=(ClampMin="40.0", ClampMax="160.0", UIMin="40.0", UIMax="160.0", Units="cm", EditCondition="bM_FindProneCover"))
	float M_ProneCoverStandOff = 90.0f;

	// Prone points keep at least this distance from each other. Rolling ground would otherwise fill up with
	// them; raise it for fewer prone points, lower it for more.
	UPROPERTY(Config, EditAnywhere, Category="Prone Cover", meta=(ClampMin="90.0", ClampMax="3000.0", UIMin="90.0", UIMax="1500.0", Units="cm", EditCondition="bM_FindProneCover"))
	float M_ProneCoverPointSpacing = 500.0f;

	// Chance that a crouch or standing cover point gets a prone point beside it, facing roughly the same way,
	// so a squad in cover does not all take the same pose. Zero adds none.
	UPROPERTY(Config, EditAnywhere, Category="Prone Cover", meta=(ClampMin="0", ClampMax="100", UIMin="0", UIMax="100", Units="%", EditCondition="bM_FindProneCover"))
	int32 M_ProneCompanionChancePercent = 15;

	// How far to the side of that crouch or standing point the prone point is placed.
	UPROPERTY(Config, EditAnywhere, Category="Prone Cover", meta=(ClampMin="80.0", ClampMax="400.0", UIMin="80.0", UIMax="400.0", Units="cm", EditCondition="bM_FindProneCover"))
	float M_ProneCompanionOffset = 170.0f;

	UPROPERTY(Config, EditAnywhere, Category="Cover Classification", meta=(ClampMin="40.0", ClampMax="143.0", UIMin="40.0", UIMax="143.0", Units="cm"))
	float M_MinimumCrouchCoverHeight = 90.0f;

	UPROPERTY(Config, EditAnywhere, Category="Cover Classification", meta=(ClampMin="60.0", UIMin="60.0", UIMax="300.0", Units="cm"))
	float M_MaximumCoverSearchDistance = 175.0f;

	// A wall that runs along a line of the search grid, on it or just beside it, is further than the search
	// distance from the grid positions on either side, while the positions on the line itself are inside it: it
	// got no cover at all. With this on, a grid position also looks one grid step plus a soldier's radius far
	// along the grid axes, and what it only sees out there is probed once more from right in front of it.
	// The probes that found cover without this are unchanged; where such an extra probe finds the same spot as
	// one of them, one of the two points is kept, so a point may sit a few tens of centimetres from where it was.
	UPROPERTY(Config, EditAnywhere, Category="Cover Classification")
	bool bM_LookFurtherAlongGridAxes = true;

	// Minimum edge-to-edge opening that must fit the full standing capsule before a side peek is published.
	UPROPERTY(Config, EditAnywhere, Category="Cover Classification", meta=(ClampMin="80.0", UIMin="80.0", UIMax="250.0", Units="cm"))
	float M_StandingPeekGapWidth = 110.0f;

	UPROPERTY(Config, EditAnywhere, Category="Cover Classification", meta=(ClampMin="50.0", UIMin="50.0", UIMax="250.0", Units="cm"))
	float M_CoverPointSpacing = 90.0f;

	// A position only becomes cover when a soldier's body fits there. The body is tested as a column of this
	// radius, slimmer than the navigation capsule, so a branch or ledge that merely brushes past does not count.
	UPROPERTY(Config, EditAnywhere, Category="Cover Classification", meta=(ClampMin="10.0", ClampMax="60.0", UIMin="10.0", UIMax="60.0", Units="cm"))
	float M_StandingSpaceRadius = 25.0f;

	// Height of the top of that column above the ground. Kept below head height so branches overhead do not reject the ground under a tree;
	// raise it if soldiers end up standing with their heads inside low geometry.
	UPROPERTY(Config, EditAnywhere, Category="Cover Classification", meta=(ClampMin="60.0", ClampMax="200.0", UIMin="60.0", UIMax="200.0", Units="cm"))
	float M_StandingSpaceHeight = 150.0f;

	// The column starts this far above the ground, so roots, rubble and kerbs that a soldier simply stands in
	// or steps over do not reject a position. Dead trees, for example, flare out up to 60 cm high at their foot.
	UPROPERTY(Config, EditAnywhere, Category="Cover Classification", meta=(ClampMin="0.0", ClampMax="90.0", UIMin="0.0", UIMax="90.0", Units="cm"))
	float M_StandingSpaceFloorClearance = 60.0f;

	// Probes thin objects such as tree trunks and posts from a ring of positions around them, aimed at their
	// centre. The regular grid only finds such an object when a grid position happens to line up with it.
	UPROPERTY(Config, EditAnywhere, Category="Cover Classification")
	bool bM_ProbeThinObstacles = true;

	// Objects no wider than this where a soldier stands against them get the ring of probes. For a tree that
	// is the width of the trunk at crouch height, low branches and roots included, not the width of its crown.
	UPROPERTY(Config, EditAnywhere, Category="Cover Classification", meta=(ClampMin="20.0", ClampMax="400.0", UIMin="20.0", UIMax="400.0", Units="cm", EditCondition="bM_ProbeThinObstacles"))
	float M_ThinObstacleMaximumWidth = 300.0f;

	// Probe positions around one thin object; more finds cover on more sides of it and costs more per scan.
	UPROPERTY(Config, EditAnywhere, Category="Cover Classification", meta=(ClampMin="4", ClampMax="16", UIMin="4", UIMax="16", EditCondition="bM_ProbeThinObstacles"))
	int32 M_ThinObstacleRingSamples = 8;

	// A thin object has cover points on every side, but it only shelters one soldier per this much of its
	// width, and always at least one. A 20 cm pole takes one soldier, a 150 cm trunk two; the rest of the squad
	// looks for cover elsewhere. Lower values let more soldiers share one tree.
	UPROPERTY(Config, EditAnywhere, Category="Cover Classification", meta=(ClampMin="20.0", ClampMax="400.0", UIMin="20.0", UIMax="400.0", Units="cm", EditCondition="bM_ProbeThinObstacles"))
	float M_ThinObstacleWidthPerSoldier = 70.0f;

	// Finds crouch cover behind thin objects that are a frame of beams instead of a solid surface, such as tank
	// hedgehogs. The regular crouch cover rule needs one continuous surface from knee to crouch height and is not
	// changed by this; the frame rule is only tried around a thin object where the regular rule found nothing.
	UPROPERTY(Config, EditAnywhere, Category="Cover Classification", meta=(EditCondition="bM_ProbeThinObstacles"))
	bool bM_FindOpenFrameCover = true;

	// The most crouch points one such frame may get, spread evenly around it. A hedgehog is probed from every
	// side; without a limit each side that works becomes a point.
	UPROPERTY(Config, EditAnywhere, Category="Cover Classification", meta=(ClampMin="1", ClampMax="16", UIMin="1", UIMax="8", EditCondition="bM_FindOpenFrameCover"))
	int32 M_OpenFramePointsPerObstacle = 3;

	// How far from the nearest beam of such a frame the soldier crouches.
	UPROPERTY(Config, EditAnywhere, Category="Cover Classification", meta=(ClampMin="30.0", ClampMax="250.0", UIMin="30.0", UIMax="250.0", Units="cm", EditCondition="bM_FindOpenFrameCover"))
	float M_OpenFrameCoverStandOff = 60.0f;

	// The cover found around a thin object is reused for this many scans before its ring is probed again, and
	// the objects take turns, so a forest costs a fraction of its probes per scan. An object that moved is always
	// probed again at once. Higher values are cheaper; a change next to a tree is noticed later.
	UPROPERTY(Config, EditAnywhere, Category="Cover Classification", meta=(ClampMin="1", ClampMax="60", UIMin="1", UIMax="60", EditCondition="bM_ProbeThinObstacles"))
	int32 M_ThinObstacleRefreshScans = 6;

	// When a grid probe only grazes an object, probes it once more from straight in front of the spot it hit,
	// so round and diagonal surfaces are judged the same as walls that happen to line up with the grid.
	UPROPERTY(Config, EditAnywhere, Category="Cover Classification")
	bool bM_ReaimSlantedHits = true;

	// How far inside the end of a high wall a standing point is placed. Must be smaller than the sideways step of
	// the shortest expose animation, or the peeking soldier's muzzle stays behind the wall.
	UPROPERTY(Config, EditAnywhere, Category="Cover Classification", meta=(ClampMin="0.0", ClampMax="80.0", UIMin="0.0", UIMax="80.0", Units="cm"))
	float M_StandingPeekEdgeInset = 25.0f;

	// Actors of these classes, and of classes derived from them, carry their cover on the sockets of their first
	// mesh that has sockets, instead of having it found by the scan: trenches, whose collision is a flat plane
	// so tanks can drive over them, and hand-placed cover such as sandbag walls. Each socket whose name contains
	// one of the name parts below becomes a cover point of that kind, with the socket's forward axis as the
	// direction the soldier faces. Read once when the map starts; the points of a destroyed actor go with it.
	// An actor that derives from more than one listed class uses the entry of the most derived one, so a
	// subclass can be listed again with its own setting.
	UPROPERTY(Config, EditAnywhere, Category="Cover From Sockets")
	TArray<FRTSSocketCoverActorClass> M_SocketCoverActorClasses = {
		FRTSSocketCoverActorClass{
			TSoftClassPtr<AActor>(FSoftObjectPath(
				TEXT("/Game/RTS_Survival/Blueprints/Environment/Trenches/BP_TrenchMaster.BP_TrenchMaster_C"))),
			true
		},
		FRTSSocketCoverActorClass{
			TSoftClassPtr<AActor>(FSoftObjectPath(
				TEXT("/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/NaturalCover/BP_NaturalCover.BP_NaturalCover_C"))),
			false
		}
	};

	// Actors of these classes, and of classes derived from them, keep their own list of named cover sockets
	// instead of carrying them on a mesh: destructible buildings, which are one geometry collection without
	// sockets and which take a socket away again when the wall or floor it depends on is destroyed. The socket
	// names follow the same name parts as below. Soldiers are always placed on these sockets from the nearest
	// navigation mesh, because the sockets are inside the building.
	UPROPERTY(Config, EditAnywhere, Category="Cover From Actor Sockets")
	TArray<TSoftClassPtr<AActor>> M_ActorSocketCoverClasses = {
		TSoftClassPtr<AActor>(FSoftObjectPath(TEXT(
			"/Game/DBK_Apartments/Blueprints/BP_ApartmentDestructibleBase.BP_ApartmentDestructibleBase_C")))
	};

	// The navigation filter of infantry. A soldier takes such a socket from a spot on the street in front of
	// it; that spot is only accepted when infantry using this filter can walk there from further up the street.
	// Navigation mesh under the spot is not enough: around a building it may be an area infantry may not enter.
	UPROPERTY(Config, EditAnywhere, Category="Cover From Actor Sockets")
	TSoftClassPtr<UNavigationQueryFilter> M_ActorSocketInfantryNavFilter = TSoftClassPtr<UNavigationQueryFilter>(
		FSoftObjectPath(TEXT(
			"/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_Characters.RTS_NavFilter_Characters_C")));

	// Parts of a socket name that mark a cover point of each kind; upper and lower case do not matter. When a
	// name contains more than one of them, the longest wins: "standing_right_2" is a right-peek point although
	// it also contains "standing". A part left empty finds nothing.
	UPROPERTY(Config, EditAnywhere, Category="Cover From Sockets")
	FString M_TrenchCoverSocketNamePart = TEXT("cargo");

	UPROPERTY(Config, EditAnywhere, Category="Cover From Sockets")
	FString M_CrouchCoverSocketNamePart = TEXT("crouch");

	UPROPERTY(Config, EditAnywhere, Category="Cover From Sockets")
	FString M_StandingLeftCoverSocketNamePart = TEXT("standing");

	UPROPERTY(Config, EditAnywhere, Category="Cover From Sockets")
	FString M_StandingRightCoverSocketNamePart = TEXT("standing_right");

	UPROPERTY(Config, EditAnywhere, Category="Cover From Sockets")
	FString M_ProneCoverSocketNamePart = TEXT("prone");

	UPROPERTY(Config, EditAnywhere, Category="Debug")
	bool bM_DrawDetectedCover = true;

	UPROPERTY(Config, EditAnywhere, Category="Debug", meta=(ClampMin="1.0", UIMin="1.0", UIMax="60.0", Units="s", EditCondition="bM_DrawDetectedCover"))
	float M_DebugDrawDurationSeconds = 10.0f;

	static const URTSCoverFinderDeveloperSettings* Get();
};
