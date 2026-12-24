# HQ truck bullet stream

The German HQ's FrontMG42 child is active while deployed. Its existing graph passes shared MG42 balance and animation settings through SetupTraceWeapon. The turret routes the HQ front mount and opted-in MG towers to SetupBulletStreamWeapon before constructing any trace state. The same graph on a trench keeps its usual setup. Other turrets can call SetupBulletStreamWeapon directly with the common weapon setup pins. Use SingleBurst with positive BurstCooldown and a burst count that fits the magazine.

Vehicle hull and turret mounts using Ger_TankMG_42 keep their weapon identifier and share the HQ weapon data. Their legacy Get10BurstMg42TankMG Blueprint calls supply the owner, muzzle socket, casings, attenuation and concurrency. ApplyVehicleMG42Setup replaces the burst timing with 42 rounds at 48 ms spacing. The 210-round belt holds five bursts. The researched hatch gunner uses Ger_PitMG42_7_92MM and follows this path when mounted on a tank. German half-tracks use Ger_TankMG_42 for their existing machine guns. ResolveVehicleWeapon selects it by vehicle Blueprint ancestry before the hull or turret creates a weapon state. This lets the Kettenkrad and Sd.Kfz. 251 share a turret Blueprint with the Kuebelwagen without changing its MG 34. The original socket and animations stay in place. The stream component supplies the muzzle flash, tracers, impacts and SW_BulletStream_Loop audio.

Run -FieldKitGunnerValidate on RTS_ToCopySmall to check the hull, turret and hatch setups alongside the field kit controls.

UWeaponStateBulletStream derives directly from UWeaponState. Each scheduled round samples the current socket, checks a narrow swept volume on the player's weapon channel and uses the common ignore, shield, armor and damage rules. The sweep resolves gameplay immediately. The moving highlights and their arrival flashes are visual timing only. For ground orders the random deviation lies in the ground plane so nearby points along the stream stay together.

UBulletStreamComponent owns one additive mesh section per mount. Its fixed set of vertex fans draws the muzzle flare, moving tapered cores, glow, impact and rising wisps. It only ticks while pulses remain. The launch loop uses the mount's attenuation and concurrency settings. StopFire fades it, and an inactivity timeout handles natural burst ends. The last visible pulses finish independently.

## IS roof DShK

The IS-1, IS-2, IS-3 and IS-6 use a wider red 12.7 mm stream. The original DShK setup supplies the burst count, cadence, belt, damage and penetration. Each pulse plays a single report with slight pitch variation, so a stopped burst leaves only the last reports decaying. The separate fortification setup is described below.

Run the map test below with RTS.Test.ISDShK in place of RTS.Test.HQBulletStream to check all four hull-mounted roof guns and capture Saved/BulletStream/IS3.png. To regenerate SW_DShK_Stream_Round, run Source/Tools/BulletStream/dshk.py first with desktop Python and then with Unreal using the commandlet switches below.

## Soviet bunker and guard tower DShK

Hull-mounted 12.7 mm DShKs on building expansions use UEmplacedDShK. The original async trace still resolves shields, penetration, damage and surface impacts. Its final endpoint drives the red tracer with an amber tip and a split muzzle flash. The component replaces the old burst recording with one spatial report per resolved round, varying pitch and reducing gain while previous reports decay. The MG 42 loop, IS vehicle guns and pit turrets keep their separate effects.

Run the map test below with RTS.Test.EmplacedDShK to check eight guns across the standard and camouflaged MG bunkers, both Bunker03 variants and three guard towers. It fires the first tower, checks for red tracer vertices and an active SW_DShK_Emplacement sound, and saves burst frames under Saved/BulletStream. Regenerate the mono, non-looping sound by running Source/Tools/BulletStream/emplaced_dshk.py with desktop Python and then with Unreal Python using the import switches below.

## Ho 229 30 mm cannon

The style AircraftCannon30 draws the MK 108 rounds of the Ho 229 (BulletStreamAircraftCannon.cpp). UWeaponStateAircraftStrafeGun owns the component and calls EmitCannonRound once per round with the muzzle, the point of impact and the flight time; damage, impacts on the ground and sound stay with the strafe gun. A round is a white-hot slug with a red and orange streak, far larger than an MG 42 round, with a flash at the muzzle and a burst with sparks where it lands. It runs no loop sound of its own.

The style AircraftCannon23 draws the VYa-23 rounds of the Il-2 with the same code and its own look (Vya23Look): a green streak, about half as wide as the 30 mm one, on a faster round (190 m/s against 140 m/s), with smaller flashes.

## Assets

The stream assets live in /Game/RTS_Survival/SpecialEffects/BulletStream. To regenerate, run Source/Tools/BulletStream/synthesize.py with NumPy and SciPy, then run Source/Tools/BulletStream/author.py with UnrealEditor-Cmd, -run=pythonscript, -AllowCommandletAudio and -script=<absolute path>. The mono WAV is synthesized locally. The reference video supplies no asset data.

## In-game check

Use the DebugGame editor on /Game/RTS_Survival/Maps/UnitTests/UT_Nomadics with the following arguments in a separate process. The test starts the game, deploys the HQ, fires at terrain, checks that a single loop lasts the burst, verifies cooldown cleanup, disables the turret during the next burst and exits.

```
-game -unattended -RenderOffscreen -windowed -ResX=1280 -ResY=720 -UseFixedTimeStep -fps=60 -AudioMixer -sound -AllowCommandletAudio -ExecCmds="RTS.Test.HQBulletStream"
```

Look for HQ_STREAM_TEST PASS and inspect Saved/BulletStream/Shot*.png. Add -HQStreamCapture to save consecutive frames under Saved/BulletStream/Frames instead. The test requires an audio device and rendering. It does not exercise every shield and armor type.

