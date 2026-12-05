/* Linked into flash. Pixel data is decoded a scanline at a time. */
.section .rodata.zolee_lcd,"a"
.balign 4
.global lcdBackground
lcdBackground:
  .incbin "background.rle"
.balign 4
.global lcdBgRows
lcdBgRows:
  .incbin "background.rows"
.balign 4
.global lcdTileRle
lcdTileRle:
  .incbin "icons.rle"
.balign 4
.global lcdTileRows
lcdTileRows:
  .incbin "icons.rows"
.balign 4
.global lcdTilePal
lcdTilePal:
  .incbin "icons.rgb565"
.balign 4
.global lcdMasks
lcdMasks:
  .incbin "glyphs.a4"
.balign 4
.global lcdBgPal
lcdBgPal:
  .incbin "backdrops.rgb565"
#ifdef __linux__
.section .note.GNU-stack,"",%progbits
#endif
