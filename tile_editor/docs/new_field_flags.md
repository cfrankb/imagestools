# new field: flags

scope: imagestools/tile_editor

field `manual` is being absorbed into `flags`.

if `manual` is set to true in the json upon read then `flags |= TILE_FLAG_MANUAL`.

deprecated field `manual` will be removed from serialization. 

new field `flags` will be added.


## Field: flags

in the json for the tile_editor: you'll add a new field `flags`

each flag is represented by one bit.


|name|flag constant|value|notes|
|-|-|-|-|
|manual|TILE_FLAG_MANUAL|0x01|this is the former `manual` field absorbed|
|pressure pad|TILE_FLAG_PRESSURE_PAD|0x2|
|flip flop|TILE_FLAG_FLIP_FLOP|0x4|

adjust the tile_editor layout and UI to add this functionality

## Context menu

- replace `Set Manual` with `Set Flag` and a submenu listing all the flags. action: tile.flags |= flag

- add `Unset Flag` and a submenu listing all the flags. action: unset this flag from the selected tiles

## Tile Properties

- replace `Manual` with `Flags`. add a checkbox for each flag and sync those check box with the bit in field `flags`

- apply `flags`  on click same as granual

## field granual 

This is base pattern for the new field `flags`.
field `granual` remains unchanged.

