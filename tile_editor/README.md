# tile editor

![alt text](images/Screenshot_2026-12-12_14-04-35.png)

Qt widget app that splits a tileset image into a grid of tiles and lets you tag
each tile (type, next tile, animation speed, weight, tag, back tile, granular
quadrants, flags). Metadata is saved as JSON next to the image; the game consumes
it through `bin/parse.py`, which emits a C++ header.




## Build

```sh
qmake6 src/v3/TileEditor.pro && make        # or open the .pro in Qt Creator
```

Qt 6 (`core gui widgets`), C++17. The `build/` directory is gitignored.

## Usage

- **File → Open Image** loads a PNG/JPG/BMP/GIF and splits it into tiles at the
  toolbar *Tile size* (default 16). **Save/Load Tileset JSON** (`Ctrl+S`) reads
  and writes the metadata.
- **Select:** left-click drag (Ctrl to add). Right-click opens the context menu
  for the whole selection: Set Type, Set Next Tile Index, Set Back Tile Index,
  Set Animation Speed, Set Tag, Set Weight, Set Flag, Unset Flag.
- **Zoom:** mouse wheel, centred on the cursor. The *Fit View* toolbar button
  scales the whole tileset to the viewport.
- **Tile Properties dock:** shows the first selected tile. Type / Tag / Next Tile /
  Back / Speed / Weight apply on **Apply**; Granular and Flags apply per click.
  *Select Next TileID* enters a mode where the next click in the view picks the
  tile to use as `next`.

## Tile types

| id | name | overlay |
|-|-|-|
| 0 | Background | none |
| 1 | Foreground | blue |
| 2 | Solid | orange |
| 3 | Deadly | red |
| 4 | Water | gray |
| 5 | Sticky | green |

## JSON format

```json
{
  "imagePath": "tiles.png",
  "tileSize": 16,
  "width": 256,
  "height": 128,
  "tiles": [
    { "index": 7, "type": 2, "next": 8, "speed": 4, "w": 2,
      "granular": 5, "flags": 3, "back": -1, "tag": "cracked" }
  ]
}
```

`tiles` is in ascending `index` order and only tiles with something non-default
to say appear at all — an untouched tile has no entry. Per-tile keys are sparse
too: `type` (if != 0), `next` (if >= 0), `speed` (if > 1), `tag` (if not empty),
`w` (if > 1), `granular`, `flags`, `back` (if >= 0).

### `granular` — 2x2 quadrant bits

| bit | quadrant |
|-|-|
| 0x1 | top left |
| 0x2 | top right |
| 0x4 | bottom left |
| 0x8 | bottom right |

Drawn as a purple overlay on the covered quarters.

### `flags` — per-tile flag bits

| bit | flag |
|-|-|
| 0x1 | manual |
| 0x2 | pressure pad |
| 0x4 | flip flop |

The legacy top-level-of-each-tile `manual` boolean is still read (`manual: true`
becomes `flags |= 0x1`) but is no longer written, so a file upgrades on the next
save. Flags have no canvas overlay; they show up only in the properties dock and
the Set Flag / Unset Flag menus.

## Notes

- No undo. Menu edits on a multi-selection are destructive.
- Single instance (`QSharedMemory` key `tileeditor-singleton`); a second launch
  exits immediately.
- Recent files persist in `QSettings` under `recentFiles`.
- `data/` holds scratch tilesets, `bin/parse.py` turns a JSON into a C++ header.

## Docs

- `docs/new_field_flags.md` — spec for the `flags` field.
- `docs/flags-field-plan.md` — its implementation plan and verification steps.
