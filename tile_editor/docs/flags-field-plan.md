# New field `flags` — implementation plan

Status: implemented (changes 1-9 + the drive-by), built clean against Qt 6
(`-Wall -Wextra`, no warnings). The panel/menu/context-menu behaviour still needs
the click-through below.
Scope: `tile_editor/src/v3` only (`tileitem.{h,cpp}`, `mainwindow.{h,cpp}`).
JSON: `manual` becomes read-only legacy, `flags` is written.

## Deviations from the plan as written

- **Accessors are `setTileFlags()/tileFlags()`, not `setFlags()/flags()`.**
  `QGraphicsItem` already has `setFlags()`/`flags()`; a same-named member would
  hide them and `TileItem`'s constructor (`tileitem.cpp:7`) calls
  `setFlags(ItemIsSelectable | ItemIsFocusable)` — that conversion to `uint8_t`
  does not compile. The JSON key is still `flags`.
- Flag checkboxes live in a `QVBoxLayout` (long labels), not a grid.

## Problem

`manual` is a single bool with its own plumbing in four places, and two more
per-tile booleans (pressure pad, flip flop) need the same shape. Adding two more
bools means four more copies of the same code. `granular` (`tileitem.h:18-21`,
`mainwindow.cpp:833`) is already a bitfield with per-bit checkboxes — that is the
pattern to copy, so this is mostly a mechanical port.

Touch points today:

| what | where |
|-|-|
| storage | `tileitem.h:48-49,67`, `tileitem.cpp:30-31` |
| JSON write | `mainwindow.cpp:520-521` |
| JSON read | `mainwindow.cpp:621`, `:638` |
| properties panel | `mainwindow.cpp:197-210`, `:221`, `:239`, `:721`, `:737`, `:743-746`; `mainwindow.h:87` |
| context menu | `mainwindow.cpp:335-337`, `:421-428` |

## Decisions

- **`uint8_t m_flags`** — same width as `m_granular` (`tileitem.h:61`), fits the
  three bits. Widen to `uint32_t` only if flags pass 8; the JSON is a plain int
  either way, so widening later costs one cast.
- **Granular stays separate** (spec `:44`). Its bits are spatial quadrants with
  their own key and 2x2 UI.
- **One flag table**, since 3 flags × 3 surfaces (panel, Set Flag, Unset Flag)
  would otherwise drift apart on flag #4.
- **No tri-state.** Panel shows the first selected tile's bits and a click writes
  the same value to every selected tile — exactly how granular behaves today.
- **No new canvas overlay** for the new bits.
- **Live apply on click**, not the Apply button (spec `:39`), like granular.

## Changes

### 1. `tileitem.h:18-21` — flag constants + one table

```cpp
const uint8_t TILE_FLAG_MANUAL = 0x1;
const uint8_t TILE_FLAG_PRESSURE_PAD = 0x2;
const uint8_t TILE_FLAG_FLIP_FLOP = 0x4;

struct TileFlagDef { const char *name; uint8_t bit; };
inline constexpr TileFlagDef kTileFlags[] = {
    {"Manual", TILE_FLAG_MANUAL},
    {"Pressure pad", TILE_FLAG_PRESSURE_PAD},
    {"Flip flop", TILE_FLAG_FLIP_FLOP},
};
```

Kept next to the existing `Granualar*` constants. Two naming styles in one header
is the lesser evil versus renaming granular's typo across `tileitem.cpp`/`mainwindow.cpp`.

### 2. `tileitem.{h,cpp}` — swap the member

`bool m_manual` → `uint8_t m_flags = 0;`, `setManual/manual()` →
`setFlags(uint8_t)/flags()`. Bit math stays in the UI layer, as granular does it
(`mainwindow.cpp:844-846`).

### 3. `mainwindow.cpp:175-210` — Flags row replaces the Manual checkbox

Loop `kTileFlags` into a `QList<QCheckBox*>` inside one `QWidget` with a
`QVBoxLayout` (labels are too long for a granular-style grid), replace row
`form->addRow("Manual:", manualCheckbox)` at `:221` with
`form->addRow("Flags:", flagsWidget)`. Each checkbox connects to the new slot
below. Members: `m_manualCheckbox` (`mainwindow.h:87`) →
`QList<QCheckBox *> m_flagChecks`.

### 4. `mainwindow.cpp:833` — one new slot beside `onGranularToggle`

```cpp
void MainWindow::onFlagToggle(const uint8_t bit, bool on)
{
    for (QGraphicsItem *item : m_scene->selectedItems())
        if (TileItem *ti = dynamic_cast<TileItem *>(item))
            ti->setFlags(on ? ti->flags() | bit : ti->flags() & ~bit);
    m_scene->update();
    setModified(true);
}
```

Declared next to `onGranularToggle` (`mainwindow.h:38`). Deliberate near-copy of
a 12-line slot — a shared bitfield abstraction for two members is not worth it.

### 5. `mainwindow.cpp:721,737,743-746` — panel sync

`m_manualCheckbox->setEnabled(...)` at `:721`/`:737` → loop over `m_flagChecks`.
The `QSignalBlocker` block at `:743-746` becomes a loop
`m_flagChecks[i]->setChecked(it->flags() & kTileFlags[i].bit)` inside one blocker
scope, matching the granular block at `:767-774`.

### 6. `mainwindow.cpp:335-337` — Set Flag / Unset Flag submenus

```cpp
QHash<QAction *, QPair<uint8_t, bool>> flagActs;   // action -> {bit, set?}
QMenu *setFlagMenu = menu.addMenu("Set Flag");
QMenu *unsetFlagMenu = menu.addMenu("Unset Flag");
for (const auto &fd : kTileFlags) {
    flagActs[setFlagMenu->addAction(fd.name)] = {fd.bit, true};
    flagActs[unsetFlagMenu->addAction(fd.name)] = {fd.bit, false};
}
```

The `chosen == m0 || chosen == m1` branch
at `:421-428` becomes:

```cpp
} else if (flagActs.contains(chosen)) {
    auto [bit, on] = flagActs.value(chosen);
    for (QGraphicsItem *it : sel)
        if (TileItem *ti = dynamic_cast<TileItem *>(it))
            ti->setFlags(on ? ti->flags() | bit : ti->flags() & ~bit);
}
```

Needs `#include <QHash>`. The actions are children of `menu`, so they outlive the
`exec` call that looks them up. This keeps the existing `chosen ==` chain from
growing six more links.

### 7. `mainwindow.cpp:520-521` — write `flags`, drop `manual`

```cpp
if (ti->flags())
    t["flags"] = ti->flags();
```

Same sparse style as `granular` at `:518-519` (default 0 is never written).

### 8. `mainwindow.cpp:621,638` — read `flags`, absorb legacy `manual`

```cpp
int flags = o.value("flags").toInt(0);
if (o.value("manual").toBool(false))     // deprecated: old files only
    flags |= TILE_FLAG_MANUAL;
```

then `ti->setFlags(static_cast<uint8_t>(flags));` at `:638`.
**Order matters**: `flags` first, then OR the legacy bit in, so a file carrying
both keys keeps both. Legacy *read* stays; only the write is gone.

### 9. `main.cpp:12-14` — feature comment

Add flags to the header comment list.

## Out of scope

- Merging granular into `flags`.
- Canvas overlays / legend for pressure-pad and flip-flop bits.
- Undo (this editor has none; `Set Flag`/`Unset Flag` on a multi-selection are
  destructive today for type/next too).
- Tristate "mixed" display for a selection with disagreeing bits.
- Clamping a hand-written `"flags": 70000` — `granular` doesn't clamp either.
- Scripting a rewrite of existing tileset JSONs; they upgrade on next save.

## Drive-by, fixed 2026-12-12

`mainwindow.cpp:343` dispatched type changes on `chosen == a0..a4` and omitted
`a5`, so context-menu **"5 - Sticky (green)" was dead** — it fell through every
branch (the type *was* reachable via the properties panel, and existing JSONs
with `"type": 5` loaded fine). Added `|| chosen == a5`. Builds clean.

## Verification

Throwaway check (compiled against `tileitem.o`, not committed — same call as the
grid-size plan): the read expressions against real `QJsonObject`s
(`{}`→0, `manual:true`→1, `flags:4`→4, `manual:true + flags:4`→5), the sparse
write (`flags:0` emits nothing), `kTileFlags` covering exactly 0x7, the
set/unset bit ops on a `TileItem`, and `QGraphicsItem::flags()` still reporting
`ItemIsSelectable` (the name-collision guard). Passed.

Build: `qmake6 tile_editor/src/v3/TileEditor.pro && make` in a scratch dir
(`/tmp/opencode/te_build` — already configured for this project).

Click-through:

1. Open a tileset, select one tile, tick **Pressure pad**, save. JSON must show
   `"flags": 2` and no `"manual"` key.
2. Hand-edit a JSON to `"manual": true`, load, re-save. Must become `"flags": 1`
   and the `manual` key must be gone.
3. Hand-edit one tile to `"manual": true, "flags": 4`. Must load as `5` (both
   bits), panel must show Manual and Flip flop ticked.
4. Multi-select tiles with different bits: panel shows the first tile's bits; one
   click sets that bit on all of them.
5. Context menu **Unset Flag → Manual** on a mixed selection: only bit 0 changes,
   type/next/granular untouched. Status bar/panel stay consistent.
6. Clear the selection: all three flag checkboxes go disabled, like granular's.
7. Zoom with the wheel and reload the JSON — flags must survive the round trip.
8. (drive-by) Right-click a selection → **Set Type → 5 - Sticky (green)**. Tiles
   must get the green overlay and the JSON must write `"type": 5`.
