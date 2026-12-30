# Purple Death sound board
`Saved/PurpleFaction/sounds/PurpleDeathSoundBoard.html` (one file, 667 new sounds plus today's). Nothing is in `Content/` yet.

- `catalog.py`: the 37 rows with length, timing and what plays today. `BRIEF.md`: how the directions were designed.
- `dir_1.py` to `dir_4.py` make the sounds (`python dir_3.py stings/B`); their parts `dir_n_*.py` are not run by themselves.
- `check.py` (length, timing, how alike), `seams.py` (loop points), `originals.py` (reads today's sounds from the assets), `board.py` (builds the page).
- Waves: `Saved/PurpleFaction/sounds/new/<row>/<direction>_<slot>.wav`, 48 kHz mono. Beat loops are 3 beats long; the game's are 7 (nest) and 14 (mother), so set `Beats` when a pick goes in.
