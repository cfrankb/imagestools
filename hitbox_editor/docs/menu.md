# Menu

context: hitbox_editor only


add menu to the application woth this structure:

each menu item is a QAction

## File
- Open Image
- Save  `CTRL-S`
- Load
- Import
- `separator`
- Exit 

convert buttons `Open Image`, `Save`, `Load` and `Import` to QAction connected to the `File Menu`.

## View

- Zoom +
- Zoom -
- Fit to view
- background color
  - white
  - dark gray
  - dark gray
  - dark cyan
- `separator`
- Show hitboxes (toggle)
- Show references (toggle)

`Hitbox list` becomes a QDockWidget
add `Reference` list which is a QDockWidget

keep `background color` combobox and  `show hitbox list` checkbox in sync with Menu Items.