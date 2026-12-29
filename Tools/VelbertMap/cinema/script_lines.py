"""Every spoken line of Ger_Velbert. Edit here, then run build_cinema.py: it writes lines.json and the tables in the document.

An advisor's line is written as it is said ("ze"); its subtitle follows by itself. A Russian line is a pair: (Russian, English subtitle).
"""
A, K, M = "Advisor", "Kotthaus", "Magpie"

# name: (speaker, text, how to say it)
FILM_LINES = {
    "Open_Lamp": (K, "My lamp, Kommandant. On a stick, in an empty field. Now count to three.", "low, she is enjoying this"),
    "Open_Magpie": (M, ("Сорока — батарее. Попали хорошо. Свет погас.", "Magpie to battery. Good hits. The light is out."), "routine, bored"),
    "Open_Works": (K, "Six shells, for one lamp. Now think what he spends on a steelworks.", "dry"),
    "Open_1941": (A, "It never made any steel. We built it in 1941 from wood and felt, to save ze guns of Essen.", "plain"),
    "Open_Cause": (A, "For two years ze bombs fell here. In Essen forced labourers still made guns. A good trick for a bad cause.",
                   "plain and slow, no pride, no music"),
    "Open_Workshop": (A, "Now it buys time for our workshop. Ze tanks in there need one more night.", "plain"),
    "Open_Bunker": (K, "That old bunker switches the whole hill on. We only have to ask Shield to leave.", "dry"),
    "Fall_1": (M, ("База на первом холме уничтожена. Следы ведут на восток. Батарея, за ними.",
                   "The base on the first hill is destroyed. Tracks lead east. Battery, follow them."), "satisfied"),
    "Fall_2": (M, ("Вторая база уничтожена. Опять бегут на восток. Упрямый народ.",
                   "Second base destroyed. They run east again. Stubborn people."), "tired"),
    "Fall_3": (M, ("Третья база уничтожена. Никого не вижу. Штаб хочет, чтобы кто-то проверил.",
                   "Third base destroyed. I see nobody. Headquarters wants somebody to go and look."), "he already knows who that will be"),
    "Guns_1": (A, "Let them drive, Kommandant. From the next place their shells no longer reach our workshop.", "relieved"),
    "Column_Hold": (A, "Nobody fires. These men must get home and tell everybody zat we are dead.", "very calm"),
    "Break_Clue": (M, ("Парусина! Всё из парусины! Они в долине!", "Canvas! It is all canvas! They are in the valley!"),
                   "loud, the first time in the mission"),
    "Break_Guns": (M, ("Мёртвые пушек не взрывают! Прочесать долину!", "Dead men do not blow up guns! Search the valley!"), "loud, the first time in the mission"),
    "Break_Shot": (M, ("Нас обстреляли! База жива! Прочесать долину!", "We are under fire! That base is alive! Search the valley!"),
                   "loud, the first time in the mission"),
    "Break_Light": (M, ("Свет в долине! Это не костёр! Они там!", "Light in the valley! That is no campfire! They are down there!"),
                    "loud, the first time in the mission"),
    "Break_Seen": (M, ("Там люди! Живые! Они ещё здесь!", "People, over there! Alive! They are still here!"),
                   "loud, the first time in the mission"),
    "Break_Workshop": (K, "Six minutes, Kommandant. Then my tanks drive.", "already shouting orders to others"),
    "Win_Held": (K, "Kommandant? Can I leave the light on now?", "quiet, she smiles"),
    "Win_Hard": (A, "The tanks are out. But now he knows zat somebody lives here.", "out of breath, not triumphant"),
    "Lose_HQ": (A, "The HQ is gone, Kommandant. Everybody who can drive, go south.", "controlled"),
    "Lose_Mills": (K, "That was the last mill. We needed one more night.", "very quiet"),
    "Death_First": (A, "That is the Purple Death. Keep everybody away from it!", "alarmed"),
}

LINES = []


def say(section, group, speaker, trigger, texts, prio=2, pause=0, anchor=None, tone="", rule="in turn", warn=False):
    """One group. texts = a text, or a list of variants; a variant may name its own speaker as (speaker, text). pause 0 = once per mission."""
    rows = texts if isinstance(texts, list) else [texts]
    LINES.append(dict(section=section, group=group, trigger=trigger, prio=prio, pause=pause, anchor=anchor, tone=tone, warn=warn,
                      rule=rule if len(rows) > 1 else "",
                      variants=[row if isinstance(row, tuple) and row[0] in (A, K, M) else (speaker, row) for row in rows]))


# ----- 1 Dark start
say("start", "Orders", A, "Opening film over or skipped (+2 s)", "Set up the HQ, Kommandant. Then take ze switch room, up on the hill. It is lightly guarded.",
    anchor="VEL_ControlBunker")
say("start", "First_Plane", K, "Flight 1 is announced (2:35), valley still lit",
    "The plane comes right over our mills. Throw the blackout switch, Kommandant, before he counts the windows.", 1, anchor="VEL_Mill_2", warn=True)
say("start", "Blackout_Price", K, "Right after the first blackout began (+2 s)", "Nobody can weld in the dark. Give us the lamps back when he is gone.")
say("start", "Magpie_Who", K, "10 s after his first report that the player hears",
    "We listen to his radio. He calls himself Magpie. Yes, like the bird that takes everything shiny.", 3)
say("start", "Bunker_Reminder", A, "5:30, control bunker not taken", "Without the switch room he can only find one thing in this valley, Kommandant. Us.", 3,
    anchor="VEL_ControlBunker")

# ----- 2 The lies
say("lies", "Bunker_Taken", K, "Control bunker taken", "My old chair. I was seventeen. I switched on the lamps, and then I waited for the bombs.", anchor="VEL_ControlBunker",
    tone="matter of fact; she did not like it")
say("lies", "Lie1_HowTo", K, "Right after Bunker_Taken",
    "This switch lights the ring, and every hall makes it brighter. It has to match or beat our valley.", anchor="VEL_Lie_1")
say("lies", "Schein", K, "60 s after Bunker_Taken, nothing else to say", "The door says Nachtscheinanlage. A works of night shine, or of night sham. The word does not care.", 4)
say("lies", "Lie1_Lit", K, "Lie 1 switched on for the first time", "Lamps on, train running. We make nothing, day and night.", anchor="VEL_Lie_1")
say("lies", "Lie2_Lit", K, "Lie 2 switched on for the first time", "The second works is lit. He will think business is good.", anchor="VEL_Lie_2")
say("lies", "Lie3_Lit", K, "Lie 3 switched on for the first time", "Third works, same felt, same girl at the switch.", anchor="VEL_Lie_3")
say("lies", "Wrecks", A, "50 s after lie 1 was lit", "Burning felt convinces him slowly, Kommandant. Wrecks up there help, ours as well as his.")
say("lies", "TooGood", K, "Conviction rose by less than 10 in the last 90 s of a stage with a lie, and an attack was beaten in that time",
    ["You hold that hill too well, Kommandant. It is supposed to die.",
     (A, "If we win up there, we lose. Let some of zem through."),
     "He will never believe a base that cannot be taken."], 2, 120)
say("lies", "Outshone", A, "Stage 2, lie 1 is lit, but the valley glows more, 20 s before a flight",
    ["Our valley is brighter than the lie, Kommandant.", (K, "He takes the brighter one, and that is us. Lamps out, or more halls.")], 1, 90, warn=True)
say("lies", "LastHall", A, "The last standing dummy of the present lie is gone",
    ["Nothing stands up there any more. Raise a new hall, or let him have the hill.", (K, "That was the last hall. I can lie with one, but not with none.")], 2, 120)
say("lies", "Hall_Raised", K, "A dummy hall is up", ["The hall is up. Do not lean on it.", "One more roof with nothing under it.", "It stands. Pray for no wind."], 3, 25)
say("lies", "Hall_Hit", K, "A dummy hall is destroyed",
    ["There goes a hall. Losses: canvas, one roll.", "Direct hit. The whole shift was somewhere else.", (A, "Good. A fire like zat, he sees from far away.")], 3, 25)
say("lies", "Gasometer_Hit", K, "Dummy 4 (the gasometer) destroyed for the first time", "That was the gasometer. A real one would have taken the hill along.", 3)
say("lies", "Half_Dead", M, "Conviction of the present lie passes 50",
    [("Внизу горит. Вижу разбитую технику. Ещё немного.", "It burns down there. I see wrecks. A little more."),
     ("С каждым разом света меньше. С ними почти покончено.", "Less light every time. They are nearly finished."),
     ("Этот холм долго не протянет.", "That hill will not last much longer.")], 3, 60, rule="A at lie 1, B at lie 2, C at lie 3")

# ----- 3 The spotter
say("spotter", "Plane_Workshop", A, "Flight on line 1 (over the workshop) announced, 25 s before",
    ["Plane from the west. He comes right over the workshop.", (K, "I hear him. He is coming over my roof."), "Magpie is on his way to ze valley, Kommandant."],
    1, 60, warn=True)
for n, hill in ((1, "first"), (2, "second"), (3, "third")):
    say("spotter", f"Plane_Lie{n}", A, f"Flight on line {n + 1} (over lie {n}) announced, 25 s before",
        [f"Plane from the north. He wants to look at ze {hill} hill.",
         (K, ("Here comes our visitor. Is the ring lit?", "He is coming down over number two. Is it lit?", "Last look, number three. Is it lit?")[n - 1]),
         f"Magpie comes over the {hill} hill next."], 2, 60)
say("spotter", "Plane_Row", A, "Flight over the workshop and all three hills announced, 25 s before", ["He will see all three hills and ze workshop. Darken the valley.", (K, "He flies along the whole row, us first. Lamps out.")], 1, 60, warn=True)
say("spotter", "Plane_Early", A, "Any flight announced while the observation post is ours, 85 s before (instead of Plane_*)",
    ["The post has his course. It is in the tactical map.", (K, "He is still filling his flask, and we know where he will go."), "More than a minute, Kommandant. Ze post can hear him warm up."],
    2, 60)
say("spotter", "Report_Workshop", M, "The workshop is reported (PlaceReported)",
    [("Вижу свет в долине. Окна. Там кто-то живёт.", "Light in the valley. Windows. Somebody lives there."),
     ("Старые мельницы светятся. Батарея, проверьте.", "The old mills are lit. Battery, have a look at that."),
     ("Опять свет в долине. Огонь.", "Light in the valley again. Fire.")], 1, 20, warn=True)
say("spotter", "Salvo_Workshop", A, "Salvo aimed at the workshop, 20 s before the shells (right after Report_Workshop)",
    ["He has seen the workshop! Everybody away from ze mills!", (K, "Too late for the switch. Out of the mills, all of you!"), "Shells on the workshop! Clear ze yard!"],
    1, 20, "VEL_Mill_2", warn=True)
say("spotter", "Report_Lie", M, "A lie is reported (PlaceReported)",
    [("Целый завод, и весь в огнях. Батарея, огонь.", "A whole works, and all of it lit. Battery, fire."),
     ("У них там ночная смена. Цель прежняя.", "They have a night shift down there. Same target."),
     ("Ничему не учатся. Опять всё в огнях, как в праздник.", "They never learn. Lit up like a holiday again.")], 1, 20)
say("spotter", "Salvo_Lie", K, "Salvo aimed at a lie, 20 s before the shells (right after Report_Lie), and player units stand inside the ring",
    ["He bought it. Off that hill, quick!", (A, "Shells are coming down on ze ring. Clear it now."), "It is coming. Save the people, leave the wood."], 1, 20, warn=True)
say("spotter", "Report_Nothing", M, "A flight ends and nothing was reported (FlightOver)",
    [("Темно. Холмы и ещё раз холмы.", "Dark. Hills, and then more hills."), ("Ничего. Возвращаюсь.", "Nothing. I am going back."),
     (K, "He is gone. You can have the lamps back on.")], 3, 150)
say("spotter", "No_Guns", M, "Something was reported, but the guns are on the road or cannot reach it (NothingToShell)",
    [("Есть цель. Батарея, вы где?", "I have a target. Battery, where are you?"), ("Цель есть, а стрелять некому. Прекрасно.", "I have a target and nobody to shoot at it. Wonderful.")],
    3, 60)
say("spotter", "Blackout_On", K, "The valley goes dark (BlackoutChanged)",
    ["Lamps out. Mind the holes in the floor.", "Dark. Tools down.", (A, "Hold the blackout.")], 4, 150)
say("spotter", "Blackout_Off", K, "The valley is lit again (BlackoutChanged)", ["Light. Back to work.", "Lamps on. Who has my hammer?", "We can see again. We go on."], 4, 150)
say("spotter", "Blackout_Long", K, "Dark for 90 s and no flight announced, no tank left to repair (else RepairPaused)", ["It is still dark down here, Kommandant. Tanks do not repair themselves.",
                                                                               (A, "The mills stand still as long as it is dark.")], 3, 120)

# ----- 4 The guns and the attacks
say("guns", "Guns_Near", A, "The first player unit comes within 80 m of a howitzer; again after 150 s",
    ["Not the guns, Kommandant! If they stop shooting, he knows somebody is alive down here.", "Leave the guns alone. A dead base does not shoot back."], 1, 150, warn=True)
say("guns", "Guns_2", A, "The guns leave the second place (GunsLeave, Number 2); by radio, no film", "The guns are moving again. Their next place is close to ze third hill, so look before you drive.")
say("guns", "Truck_Hint", A, "Second ammunition truck departs, none destroyed yet",
    "His shells come by truck, on the road in the north-west. A burnt truck makes his next salvo smaller.", 3)
say("guns", "Truck_Lost", A, "An ammunition truck is destroyed",
    ["The truck is gone. His next salvo will be a small one.", (M, ("Батарея ждёт снаряды. А я вижу дым на дороге.", "The battery is waiting for shells. And I see smoke on the road.")),
     (K, "That one burned longer than any of my halls.")], 3, 45)
say("guns", "Attack_1", A, "Attack 1 departs", "Shield is coming down from the north to ze first hill. Fight, but leave him something to find.", 1, anchor="VEL_Lie_1", warn=True)
say("guns", "Attack_2", A, "Attack 2 departs", "They are crossing ze north bridge, to the second hill.", 1, anchor="VEL_Lie_2", warn=True)
say("guns", "Attack_3", A, "Attack 3 departs", "Heavy tanks on the north road, Kommandant. For the third hill he sends everything he has.", 1, anchor="VEL_Lie_3", warn=True)
say("guns", "Attack_Again", A, "A smaller attack follows on the same hill", ["They are coming up ze hill again.", "Another attack, a smaller one."], 1, 60, warn=True)

# ----- 5 The next hills
say("next", "Lie2_Go", K, "Stage 3 begins (after GunsMove)", "The second works is on the same panel, next switch. Put a few halls up first.", anchor="VEL_Lie_2")
say("next", "Forward_Base", A, "Right after Lie2_Go", "There is flat ground south of the second hill, Kommandant. Good for a forward base.")
say("next", "Bridge_Hint", A, "60 s into stage 3, broken bridge not mended", "The next bridge has lost half its road. Mend it, or our tanks must take the long road to the third hill.", 3, anchor="VEL_BrokenBridge")
say("next", "Lie3_Go", K, "Stage 4 begins", "One switch left. After this one I am out of steelworks.", anchor="VEL_Lie_3")
say("next", "Lie3_Road", A, "Right after Lie3_Go", "This hill stands beside his own road. He does not have far to come.")

say("next", "Kotthaus_1943", K, "Stage 4, after the first salvo on lie 3, no attack on its way",
    "I was proud of this switch, until I saw who had to work in Essen. This time I asked first.", 3, tone="plain, no self-pity")

# ----- 6 The workshop and the HQ
say("home", "Mills_Attacked", K, "A mill takes damage from units, not from a salvo", ["They are in the yard! Send somebody!", (A, "Shield is at ze mills, Kommandant!")], 1, 75, "VEL_Mill_2", warn=True)
say("home", "Mill_Lost", K, "A mill is destroyed, not the last one (MillLost)",
    ["We lost a mill, and what stood in it.", "Two mills gone. The last one has a wooden roof, Kommandant."], 1, 5, rule="A for the first mill, B for the second", warn=True)
say("home", "HQ_Attacked", A, "HQ takes damage", ["The HQ is under fire!", "They are shooting at our HQ, Kommandant!"], 1, 75, "VEL_HQ", warn=True)

say("home", "TankRepaired", K, "A repaired tank drives out of the yard, not the sixth",
    ["One of yours, Kommandant. It drives and it shoots. Do not ask about the heater.",
     "This one is a Panther. Be gentle with the gearbox. I was not.",
     "Another one out of the yard. Mind the wet paint.",
     "This one is ready. A few screws were left over. They always are."],
    2, 60, "VEL_Mill_2", tone="dry, wiping her hands", rule="A for the first tank, B for a Panther, C and D for the others")
say("home", "RepairPaused", K, "Dark for 90 s, no flight announced, a tank still in work (then instead of Blackout_Long)",
    ["There is an engine hanging from the crane, Kommandant. I can hear it, but I cannot see it.",
     "My people play cards in the dark. Nobody wins, and nothing gets mended."], 3, 240)
say("home", "LastTank", K, "The sixth repaired tank drives out of the yard (instead of TankRepaired)",
    "That was the last one, Kommandant. What is left in the yard has no engine and a bad temper.", 2, 0, "VEL_Mill_2")

# ----- 7 Let them go home
say("column", "Column_Warning", A, "The column is announced, 60 s before (ColumnAnnounced)",
    "He sends people up ze third hill. Clear the marked road. Nobody shoots.", 1, warn=True)
say("column", "Column_Dark", K, "10 s after Column_Warning, valley lit", "Valley dark, please. And whoever smokes, not now.", 1)
say("column", "Column_Magpie", M, "10 s after the film ColumnArrives", ("Я просил отпуск. Мне дали экскурсию.", "I asked for leave. They gave me a sightseeing tour."), 3,
    tone="to his driver")
say("column", "Column_Ride", M, "The column is on north bridge 2", ("Сверху эти холмы были красивее.", "These hills looked better from above."), 3)
say("column", "Clue_Light", A, "Clue: the workshop is lit or was reported (ClueFound, WorkshopLit or WorkshopReported)",
    ["They have seen light in ze valley. Dark, now!", (M, ("Там, на западе. Для звезды низковато.", "There, in the west. Rather low for a star.")),
     (K, "That was one of my lamps. Put it out!")], 1, 15, warn=True)
say("column", "Clue_Seen", A, "Clue: a unit beside the road was seen (ClueFound, UnitSeen)",
    ["They have seen one of our units. Back, away from the road!", (M, ("Там кто-то стоит. Запишите.", "Somebody is standing over there. Write that down.")),
     ], 1, 9, warn=True)
say("column", "Clue_Two", A, "Two clues found, one more breaks the lie", "One more mistake and he knows. Keep ze road clear, the valley dark.", 1, warn=True)
say("column", "Hill_1", M, "The column stops on lie 3 (+4 s), fewer than three clues", ("Эта стена из парусины. И эта тоже.", "This wall is made of canvas. This one too."), 1, anchor="VEL_Lie_3",
    tone="slow; he understands")
say("column", "Hill_2", K, "Right after Hill_1", "He is touching it. He has his hand on my wall.", 1, tone="whispers")
say("column", "Hill_3", M, "Right after Hill_2",
    ("Пишите: база уничтожена, живых нет. Про парусину не надо. Я хочу домой.", "Write: base destroyed, nobody alive. Leave out the canvas. I want to go home."), 1,
    tone="tired; after a pause")
say("column", "Column_Leaves", A, "The column has turned round and is on its way to the east edge (+8 s)", "They are going home, Kommandant. Stay off ze road, and do not wave.", 2)

# ----- 8 The lie is broken
say("broken", "Hold_Go", A, "Film LieBreaks over or skipped (+1 s)", "His whole division is coming for the mills. Hold them until our tanks are out.", 1, anchor="VEL_Mill_2")
say("broken", "Hold_Three", K, "Three minutes left", "Three minutes. The first ones have engines again.", 1)
say("broken", "Hold_One", K, "One minute left", "One minute. Somebody open the yard gate!", 1)

# ----- 9 On the side
say("side", "Post_Hint", A, "Second flight over, observation post not taken", "Shield has a tower in the south-east. From up there we could follow his plane much earlier.", 3,
    anchor="VEL_ObservationPost")
say("side", "Post_Taken", A, "Observation post taken", "The tower is ours. Now we know his course before he is in the air.", anchor="VEL_ObservationPost")
say("side", "Photos_1", A, "10 s after Post_Taken", "There are photographs on the wall, taken at night, from the air. The same hill, once a year.", 3, tone="puzzled")
say("side", "Photos_2", A, "Right after Photos_1", "The oldest is from 1961. Nobody was here in 1961.", 3, tone="puzzled; no answer")
say("side", "Dud", K, "A player unit reaches the bomb graveyard", "Somebody painted an address on this one. Essen. It is still on its way.", 3, tone="quiet")

# ----- 10 The Purple Death
say("death", "Basket_Hint", K, "70 s after lie 1 was lit, first attack not yet at the ramp",
    "Light a fire basket, and he shoots at that first. But beside it lies a canister from 1945. Not ours.", 2, anchor="VEL_Demeter_1")
say("death", "Basket_Lit", K, "A fire basket is lit", ["The basket burns. Now stay away from it.", "That is brighter than all my halls. Out of the field, please.", (A, "The basket is lit. Infantry, away from ze field.")],
    2, 20)
say("death", "Death_Again", A, "The second and the third canister are torn open (OnDeathFreed)", ["It is out again! Keep our infantry back!", (K, "And that was the last one. Two minutes, then it is dead.")],
    1, 20, rule="A for the second canister, B for the third", warn=True)
say("death", "Death_Dry", A, "A growth has dried out", ["It has dried up. The way is free.", (K, "It is dry. Do not kick it.")], 3, 20)
