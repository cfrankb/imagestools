# Recent files + menu status tips

## Recent document list

- `Editor::recentFiles` (`editor.h`): JSON document paths, most recent first,
  capped at `kMaxRecent` (16) in `editor.cpp`. Persisted under QSettings key
  `recentFiles`; startup drops entries whose file no longer exists.
- Remembered in exactly two places, both "this JSON became the open document":
  - `loadJson()` — the single choke point for opening a document (Load menu and
    Recent Files clicks both route through it).
  - `onOpen()` — sibling-JSON auto-load after an image open.
- **Not** remembered: `onImport()` ("Change Image") — it merges hitboxes into
  the *current* image instead of opening a document, so a recent entry would
  not reload what it names.
- `rebuildRecentMenu()` recreates all entries after every change: label =
  filename, `statusTip` = full path, trigger = `confirmDiscard()` then
  `loadJson(p)`. Empty list → submenu disabled (greyed out).

## Qt facts this relies on (verified against Qt 6.12 source + offscreen tests)

- Menu status tips are native: hovering any menu action (menubar row, menu
  item, submenu row) makes Qt send a `QStatusTipEvent` to the window's
  `QStatusBar`. No manual `QMenu::hovered` wiring needed — and an action with
  an **empty** statusTip *clears* the bar, so every hoverable row needs a tip.
- The status bar is shared by: `updateStatus()` (zoom/position on scene
  mouse-move), load/import/save messages, and the native statusTip display.
- Deleting a `QAction` from its own `triggered` slot is safe in Qt 6
  (`rebuildRecentMenu()` does exactly this when a recent entry is clicked).
- `loadJson` takes `QString` **by value** because `reloadData()` takes
  `QString&` — don't "clean it up" to a const reference.
