# Dirty Flag

context: hitbox_editor only

by default dirty flag is `false`.

any changes to the data (add, edit, delete) set dirty flag to true.


the following action check the `dirty flag` before proceeding. prompt the user with a warning.
- Open Image
- Load
- Exit 

`save`  and `load` clear the `dirty flag`,

the window title shows a leading `*` while dirty (e.g. `*sprite.png - Qt Hitbox Editor`).
All transitions go through `Editor::setDirty()`, which refreshes the title.
