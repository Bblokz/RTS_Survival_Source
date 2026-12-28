# Kettenkrad running gear

## Reference and shoe

The NSU HK 101 ran Zpw 51/170/120 tracks with 40 forged links per side, 170 mm wide at a 120 mm pitch, with replaceable W02 rubber pads. The link models a bevelled rubber block on an open steel frame, a central guide horn and interleaving bearing ends. The restored running gear provides the reference for the pad rhythm around the front sprocket and along the return. [NSU technical data](https://www.kettenkrad.de/techdata_e.htm), [1943 spare-parts illustrations](https://www.kettenkrad.de/etliste_e.htm), [restored Kettenkrad running gear](https://silodrome.com/kettenkrad-nsu-sd-kfz-2/).

The original game belt is 26.4 cm wide at ±43.0 cm, so the shoe keeps that envelope. The fitted pitch is 11.60 cm on both sides, 3.3% below the real pitch. The shoe is 4.8 cm from wheel face to pad crown and has 110 triangles, 8,800 across both tracks. The old belt's printed tread is replaced by a raised rubber block and two open pockets per link. The near preview uses steel and dark tyre rubber from the Panzer IV atlas. The far UV uses the dark center of the donor tread motif for the pad impression.

## Fit and check

The track wraps W_L1/W_R1 through W_L6/W_R6. The front motorcycle wheel is the shared center bone `W_L0`, marked `Steered` on both sides and outside both loops. Spring travel is 8 cm up and 5 cm down. The new lower run is 4.8 cm higher than the thick old belt at rest.

The drive radius is 22.8 cm across the 24.0 cm tooth-tip envelope. At Y=0 the guide horn clears the double road rims. The checker reports up to 3.5 cm overlap with the front sprocket envelope. That measurement uses the largest radius around the sprocket, so inspect the tooth engagement while the sprocket and links move. No check exceptions were needed.

## Materials and Blueprint

`Ger_ArmoredCar_Kettenkrad` is the sole user in the inventory, at scale 1.0 with an empty component material override array. In the saved standing log the intended track material is `MI_PanzerIVTracks`. Explicitly select that instance on `T_PZIV_Tracks_Wheels` and use the mesh's named track slots `M_LeftTrack` (0) and `M_RightTrack` (1). Slot 2 is `M_Kettenkrad` with `M_Kettenkrad_Body`. The builder strips the export placeholder and resolves shifted material IDs to that slot order. No change of track atlas is intended. The existing material provides a rubber-colored albedo, with the shared track shader's metallic response.

For the in-game gallery, verify both tracks get the track material and slot 2 carries the body camouflage across LODs. Check the front mudguard at steering lock with suspension load, the lower-run contact alongside the steering tyre, and front sprocket engagement.

`make_link.py`, `check_gear.py` and `picture.py` passed. Reviewed the link, side and whole previews and the [old belt comparison](../../../../../Saved/TrackFleet/codex/E25_Kettenkrad/Kettenkrad-old-and-new.png). The comparison shows the old UVs on the intended atlas. The in-game gallery and suspension course remain for QA.
