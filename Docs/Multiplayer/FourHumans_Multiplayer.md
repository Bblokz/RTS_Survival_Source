# Four people on LAN: is it reasonable?

Read-only study of 2026-12-30 by two Opus agents who reviewed each other, with one Astra agent for soldier addresses. No code
was changed. Paths are below `Source/RTS_Survival`.

## Answer

**Reasonable, but only for skirmish on LAN, and as a project of its own (XL).** It should start after 1v1 works, and only
when a load test passes. The network is not the limit. The work is that match start, orders, spending, vision, pause and
reconnect are each written for exactly one guest.

Four people fill all four player slots, so this is free for all or 2v2 without AI players. Co-op missions stay for two.

## Cost for the host

| | Value | Kind |
|---|---|---|
| Channel work for one guest, about 372 units | 0.28 ms per frame | measured |
| Sent to one guest, about 285 moving units | 15 KB/s, peak 31 KB/s | measured |
| The same for three guests | about 0.8 ms and 45 KB/s | calculated |
| Host frame, 550 units and 36 buildings, old prototype | 18.4 ms marching, 30.2 ms fighting | measured |

The host moves units at full rate wherever any player looks, so four cameras cost more than one. Nobody has measured that.
The guests carry all units too. A unit limit is likely; start testing near 600 units for the whole match (a guess).

## Work

| Part | Size |
|---|---|
| Split the match from its guest (`FRTSMatchStart`, about 80 files) | L |
| Orders per guest | L |
| Private state per guest: wallet, research, commander | L |
| Lobby: a list of seats, joining, screen | L |
| Test harness with several guests | L |
| Start barrier and admission | M |
| Vision and mines | M |
| Event addresses and deaths (see below) | M |
| Seats, enemy number 3, statistics | M |
| Openings and results | M |
| Losing a guest | M |
| Guest cameras, pause | S |
| Later: shipped maps such as Kursk for four people | L |
| Later: coming back with several guests | XL |

From three to four people is little code, but more load.

**Event addresses:** shots carry soldier numbers from the list of the first guest (`Game/Net/Events/RTSNetHostEvents.cpp`,
145-156). A second guest can hold other numbers and would see the wrong soldier fire.

**A player who drops is out** and the match goes on. Both agents advise this for the first version. Matches of two keep
the return.

## Steps

1. Existing scale test, no new code: one guest with 300 soldiers and 60 vehicles, then 600 and 120. Proposed limit: 33 ms
   for 95 % of the frames, on the weakest PC that should host. **If it fails, set a unit limit or stop.**
2. The same with three made-up cameras far apart, with drawing.
3. People play 1v1.
4. Raw extra guests in the test harness.
5. The lobby stores a list of seats, still for two.
6. Split match and guest; all two-player tests must stay the same.
7. Orders, private state, vision, events and seats per guest.
8. **First version:** three people, free for all or 2v1, no AI, one custom map with four starts, a unit limit, no return.
9. Four people, then shipped maps.

Least certain: the sizes, the 600 units and the 33 ms.
