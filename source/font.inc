
.balign 4
.global glyphs, glyphCount, fontPixels
glyphs:
.incbin "source/glyph.bin"
glyphCount:
.word (glyphCount-glyphs)/4
fontPixels:
.incbin "source/font.bin"
.incbin "source/OFL.txt"
