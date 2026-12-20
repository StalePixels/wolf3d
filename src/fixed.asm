; fixed.asm: names for the areas at fixed addresses (wolf.h). C reaches them
; through these names, not through constant pointers: zsdcc warns about a
; pointer to 0x0000 as if it were a null pointer.

PUBLIC _wl_lvl, _wl_tbl

defc _wl_lvl = 0x0000           ; MMU0-1 window: level pages, planes, textures
defc _wl_tbl = 0x4000           ; tables made at start-up
