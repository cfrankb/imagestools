# Recent files (JSON documents) + menu status tips — implementation plan

Status: v2 — implemented (editor.h/editor.cpp), built clean, offscreen smoke
tested (seeded + fresh QSettings). Hover display uses native
`QAction::statusTip` (mechanism verified against Qt 6.12 source + offscreen
test). Findings recorded in `docs/briefs/recent-files.md`. Scope was
`hitbox_editor` only (`editor.h`, `editor.cpp`). JSON format unchanged.
One deviation: `loadJson` takes `QString` by value (`reloadData` wants
`QString&`).

## Goal

1. File menu gets a "Recent Files" submenu of the last **16 JSON documents**
   (the hitbox files — not images), most recent first, **persistent** across
   restarts (QSettings).
2. **Invalid entries removed**: files that no longer exist are dropped from the
   list on startup.
3. Labels are the **filename only**; hovering an entry shows its **full path**
   in the status bar.
4. **Every menu action shows a description in the status bar on hover** —
   including the "Recent Files" entries (full path) and submenu rows.

## Findings from the code and from Qt (things that shape the plan)

- **The status bar already exists** (`editor.cpp:183-185`). Reuse it.
- The "remember last N" pattern already lives here: `rememberGridSize()` /
  `kMaxCustomGrid` (`editor.cpp:637-645`) — prepend, dedupe, cap, persist.
  `recentFiles` copies that shape verbatim.
- JSON documents are read in three places:
  - `onLoad()` (`editor.cpp:497`): explicit "Load" — dialog picks a JSON,
    loads image + hitboxes. **This is the document-open path.**
  - `onOpen()` (`editor.cpp:434-450`): opening an image auto-loads the sibling
    JSON if present → remember it too.
  - `onImport()` (`editor.cpp:535`): merges hitboxes from a JSON **into the
    current image** — does not open/replace the document. **Excluded** (a
    recent entry must reload the document it names). One-line change to
    include later if wanted.
- **Status tips are native** (verified against Qt 6.12 source + offscreen
  test, `/tmp/opencode/statustip_test`):
  - Hovering a menu item calls `action->showStatusText(...)` → a
    `QStatusTipEvent` reaches the window's `QStatusBar` →
    `showMessage(action->statusTip())`. Works for menubar rows ("File"),
    menu items, submenu rows, and recent entries alike.
  - Hovering an action with an **empty** statusTip **clears** the status bar
    (Qt sends an empty string). So every hoverable row needs a tip, or the
    bar blanks mid-navigation.
  - Leaving a menu clears the bar; the next `updateStatus()` (scene
    mouse-move) or load/save message restores it. Standard Qt behavior.
  - → **No manual `QMenu::hovered` wiring.** One mechanism, native.

## Changes

### 1. `editor.h` — state

```cpp
QStringList recentFiles;      // JSON paths, most recent first, max 16
QMenu *recentMenu = nullptr;
void loadJson(const QString &path);         // extracted from onLoad (post-dialog)
void rememberFile(const QString &path);     // prepend+dedupe+cap+persist+rebuild
void rebuildRecentMenu();
```

### 2. `editor.cpp` — constants + startup load with invalid filter

```cpp
static const int kMaxRecent = 16;
```

Constructor:

```cpp
recentFiles = QSettings().value("recentFiles").toStringList();
recentFiles.erase(std::remove_if(recentFiles.begin(), recentFiles.end(),
    [](const QString &p){ return !QFile::exists(p); }), recentFiles.end());
```

(Deleted/moved files never show as dead rows. A file deleted mid-session that
gets clicked just fails to open — harmless.)

Needs `#include <algorithm>` (not currently in `editor.cpp`; `std::remove_if`).
`QFile` needs no new include — already used today via transitive includes.

### 3. `editor.cpp` — status tips for all menu actions

Chain `->setStatusTip("...")` onto every `addAction` result. Text:

| Action | statusTip |
|---|---|
| menubar "File" row | File operations |
| menubar "View" row | View options |
| Open Image | Open an image and load its hitbox JSON |
| Load | Load hitboxes from a JSON file |
| Save | Save hitboxes to a JSON file |
| Change Image (renamed Import, §6) | Copy hitboxes from another image's JSON into the current image |
| Exit | Close the editor (asks to save unsaved changes) |
| Recent Files row | Recently opened hitbox JSON files |
| recent entries | the full file path (see §4) |
| Zoom + / Zoom - | Zoom in / Zoom out |
| Fit to View | Fit the image to the view |
| Background Color row | Canvas background color |
| background items (loop) | Set canvas background to \<name\> |
| Show Hitboxes | Show or hide hitbox rectangles |
| Show References | Show or hide reference boxes |
| hitbox-list dock toggle | Show or hide the hitbox list |
| references dock toggle | Show or hide the references list |

Dock toggles need the action captured before `addAction`:

```cpp
QAction *hitToggle = hitDock->toggleViewAction();
hitToggle->setStatusTip("Show or hide the hitbox list");
viewMenu->addAction(hitToggle);
```

### 4. `editor.cpp` — Recent Files submenu + `rebuildRecentMenu()`

After the Import/Change Image entry, before the Exit separator:

```cpp
recentMenu = fileMenu->addMenu("Recent Files");
recentMenu->menuAction()->setStatusTip("Recently opened hitbox JSON files");
rebuildRecentMenu();
```

`rebuildRecentMenu()`: clear, then one action per entry — label =
`QFileInfo(p).fileName()`, `setStatusTip(p)` (the full path, shown on hover),
trigger = `if (!confirmDiscard()) return; loadJson(p);` with `p` captured by
value. No `setData` needed anymore. Ends with
`recentMenu->setEnabled(!recentFiles.isEmpty())` so a fresh install shows a
greyed-out "Recent Files" instead of an empty popup.
(`recentMenu->clear()` deletes the old actions; nothing else holds connects
to them.) ~12 lines. Rebuilt fully after every remember.

### 5. `editor.cpp` — `loadJson()` extraction + `rememberFile()`

- `onLoad()` becomes: `confirmDiscard` → dialog → `loadJson(f)`.
- `loadJson(path)` = current `onLoad` body after the dialog, plus at the end
  (next to `rememberFolder`): `rememberFile(path);`
- `onOpen()`: inside the sibling-JSON branch, after a successful
  `reloadData(root, jsonPath)`: `rememberFile(jsonPath);`
- `rememberFile()`: remove existing copy, prepend,
  `while (size > kMaxRecent) removeLast()`,
  `QSettings().setValue("recentFiles", recentFiles)`, `rebuildRecentMenu()`.
  Mirrors `rememberGridSize`.

### 6. `editor.cpp:134` — menu rename

`"Import"` → `"Change Image"` (menu label only; slot, dialog titles and status
messages unchanged). `"Open"` → `"Open Image"`: **already the case** —
`editor.cpp:131` reads "Open Image"; there is no "Open" item to rename. (Open
question from review: if "Load" was actually meant, say so.)

## Explicitly out of scope

- Remembering files opened via **Import** (merge, not document-open). One-line
  addition if the review says otherwise.
- **Context menus** (scene/list hitbox menus): the request follows the File/View
  menu discussion, so menu bar menus only. Same `setStatusTip` chain works
  there if wanted later.
- "Clear list" menu item — YAGNI.
- Keyboard shortcuts for recent entries (Ctrl+1..9) — not asked.
- Restoring the last session's document on startup — not asked.
- Save updating the list — saving is not opening; a save-to-new-path doesn't
  add an entry. (onSave's dialog defaults to the sibling JSON anyway.)
- Duplicate basenames in different folders show identical labels; the hover
  path disambiguates. Not worth path-mangling the labels.

## Verification

1. Build (`CMakeLists.txt` target, Qt 6).
2. Manual: fresh QSettings → "Recent Files" greyed out. Load 3 different JSONs
   → submenu shows 3, most recent first, enabled.
3. Hover a recent entry → status bar shows the **full path**. Hover
   "Change Image" / "Zoom +" / the "Recent Files" row / the "File" menubar row
   → each shows its tip. Hovering never leaves the bar blank while a menu is
   open (every row has a tip).
4. Click an entry with unsaved changes → discard prompt appears. Click a clean
   entry → document loads.
5. Restart app → list persists. Load the same JSON twice → no duplicate.
   Delete a JSON from disk → its row is gone after restart.
6. Open an image whose sibling JSON exists → that JSON appears in the list.
7. Load a 17th JSON → oldest drops off.

## Follow-up (per AGENTS.md)

Add `docs/briefs/recent-files.md`: where the recent-documents list lives, the
`loadJson` choke point, why Import is excluded, and that the status bar is
shared by `updateStatus()` (zoom/selection), load/import messages and the
native `statusTip` hover display (empty tip = cleared bar — verified in Qt
6.12 source).
