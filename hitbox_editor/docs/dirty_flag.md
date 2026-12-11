# Dirty Flag

context: hitbox_editor only

by default dirty flag is `false`.

any changes to the data (add, edit, delete) set dirty flag to true.


the following action check the `dirty flag` before proceeding. prompt the user with a warning.
- Open Image
- Load
- Exit 

`save`  and `load` clear the `dirty flag`,
