# World builder button icons

One picture per button, rendered in Blender 4.0 on the CPU (8 threads). Where each one goes is in
`Source/Docs/WorldBuilder/UILayout.md`.

- `sh wb_icons_make.sh` renders and finishes all icons; `sh wb_icons_make.sh Undo,Redo 96` only these, with 96 samples.
- `python wb_ui_mock.py <folder>` draws the screens of the layout and `icon_sheet.png` with the finished icons. It needs the
  pictures in `Saved/WorldBuilder` and a folder with Roboto (`ROBOTO`).

| File | What it does |
|---|---|
| `wb_icon_lib.py` | camera, light, materials and parts, on top of `BarrageIcons/pbr_icon_lib.py` |
| `wb_icon_designs.py` | what each icon shows; the function name is the file name after `T_WB_` |
| `wb_icon_render.py` | the Blender script; 512 px renders go to `Saved/WorldBuilder/ui_design/work/render` |
| `wb_icon_finish.py` | 512 to 128 px, sharpened, into `Icons` |
| `wb_road_tiles.py` | the six road kinds, cut from the road textures and not rendered; needs the output of the ground paths' `gen_variants.py` |
| `wb_film_icons.py` | the flat icons of the cutting room (`T_WB_Film*`), drawn as SVG by a headless Edge and not rendered |

Rules for a new icon:
- One subject that fills the square, judged at 32 px on the panel colour: that is its size at 1280x720.
- Same camera, light and materials for all. Earth blocks for the ground, a crate for "any object", yellow for arrows and what
  the brush does, red with a star for the enemy, blue for the player, green for go.
- No text and no frame. Hovered, active and disabled come from the button.
- Import with mips.
- The `Fact` icons are badges on the pictures of objects, 14 px at 1280x720: flat, one bright colour, one scale for the tanks.
