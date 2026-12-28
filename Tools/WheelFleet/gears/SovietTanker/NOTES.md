# SovietTanker

A ZiL-157-family 6×6 tanker is the closest reference for the model's single rear tyres. The exact tanker variant is uncertain. The ZiL-157 manual specifies front steering at 29° and drive to all three axles. [ZiL-157 vehicle manual](https://djvu.online/file/eiNULSwvikjN0) · [ATZ-3-157 tanker reference](https://bibliotekar.ru/5-specavtotransport/25.htm)

- Only W_L1/R1 steer, at +263 cm X. The old forward and reverse turns use 30° at the front. The stationary turns use 45°.
- Selected ±28° and +8/−14 cm travel in mesh space, with the Puma tuning. The 0.93 component scale gives +7.44/−13.02 cm in game. At 29°, the checker flags the left front hub by less than its 0.1 cm reporting precision.
- Verified all six centres against the bone export. Tyre radii are 61.14–61.81 cm, with reference tread bottoms at −0.15 to +1.36 cm. Kept the measured rolling ground plane at Z −0.80 cm and the 82.8 cm arch threshold.
- Both the standard and Forge bodies pass. The reported 16.8–19.7 cm outboard peaks come from fixed hub geometry inside the swept wheel envelopes. The rear hub peaks are already present at rest. A finer sweep of the standard body puts rear guard overlap below 0.8 cm at full compression.
- Inspected both renders at full lock and travel. The rear tyres run close to the guards beneath the tank, and the front tyres stay tucked under the guards except at the ends of the tread at lock.
- In game, check the rear guards and ladder with one tandem axle compressed. Check both front guards and hubs while reversing at full lock over a bump, including on the Forge variant.
