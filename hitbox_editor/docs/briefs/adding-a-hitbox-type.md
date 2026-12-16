# Adding a HitboxType

`HitboxType` values are persisted as plain ints in JSON (`"type": N`), so new types must be
**appended** to the enum — never inserted — or existing files load with shifted types.

All UI loops (`typeCombo`, canvas "Change Type" menu, list "Change Type" menu in `editor.cpp`)
iterate `MainBox..AnchorBox` inclusive; extend that upper bound when adding types. Color and
display name come from `typeColor()` / `typeName()` in `hitbox.cpp`; the list background and
swatches derive from the color automatically.