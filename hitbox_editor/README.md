# Hitbox Editor

Open a sprite sheet and define custom hitboxes per frame. Hitboxes snap to an 8px grid; the major grid (frame size) is configurable per axis and saved with the data.

![alt text](images/Screenshot_2025-11-01_05-55-47.png)

## Features

- **Hitboxes** — draw with the mouse, drag to move (8px snap), six types (Main / Attack / Special1 / Special2 / Walkbox / Anchorbox) with color-coded rendering, right-click menus on canvas and list for Delete / Resize / Change Type (with type color swatches) / Promote to Reference Box, undo/redo (Ctrl+Z / Ctrl+Y), Delete All.
- **Reference boxes** — promote a hitbox to a named, colored box that repeats at its cell-relative coordinates in *every* frame, useful as a shared reference (e.g. foot position). Edit or delete from the canvas or the References list.
- **Zoom** — mouse wheel zooms toward the cursor; Zoom +/− and Fit to View in the View menu.
- **Layout** — File, View and Help menus; Hitbox List and References are dock widgets along the bottom; background color choices; toggles for hitbox and reference visibility.
- **Safety** — dirty-flag prompt (Save / Discard / Cancel) on Open, Load and Exit; `*` in the title bar while dirty.

## File format

Hitboxes are saved as JSON next to the image (`<name>.json`):

```json
{
  "imagePath": "/abs/path/sheet.png",
  "hitboxes": [ { "x": 8, "y": 16, "w": 24, "h": 40, "type": 0 } ],
  "referenceBoxes": [ { "x": 8, "y": 8, "w": 8, "h": 8, "color": "#ff00ff00", "name": "foot" } ],
  "frame": { "width": 64, "height": 64, "cols": 8 }
}
```

`x, y, w, h` are multiples of 8. `type`: 0 = Main, 1 = Attack, 2 = Special1, 3 = Special2. Reference box coordinates are relative to the top-left of a frame cell.

## Building

Qt 6 Widgets project; `hitbox.pro` (qmake) or `CMakeLists.txt`.
