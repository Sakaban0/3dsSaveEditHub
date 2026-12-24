.section .rodata
.balign 4
.global menuWave
.global menuLength
menuWave:
.incbin "assets/menu.wav"
menuEnd:
.balign 4
menuLength:
.word menuEnd - menuWave


.balign 4
.global glyphs, glyphCount, fontPixels
glyphs:
.incbin "source/glyph.bin"
glyphCount:
.word (glyphCount-glyphs)/4
fontPixels:
.incbin "source/font.bin"
.incbin "source/OFL.txt"
.balign 4
.global jaDefault, jaSize
jaDefault:
.incbin "source/lang/ja.ini"
jaEnd:
.balign 4
jaSize:
.word jaEnd - jaDefault
.balign 4
.global enDefault, enSize
enDefault:
.incbin "source/lang/en.ini"
enEnd:
.balign 4
enSize:
.word enEnd - enDefault

// Each omitted file occupies zero bytes. Symbols still exist for every slot.
.balign 4
.global se_cursor, se_cursor_size
se_cursor:
#if __has_include("../assets/se/cursor.wav")
.incbin "assets/se/cursor.wav"
#endif
se_cursor_end:
.balign 4
se_cursor_size:
.word se_cursor_end - se_cursor
.balign 4
.global se_decide, se_decide_size
se_decide:
#if __has_include("../assets/se/decide.wav")
.incbin "assets/se/decide.wav"
#endif
se_decide_end:
.balign 4
se_decide_size:
.word se_decide_end - se_decide
.balign 4
.global se_cancel, se_cancel_size
se_cancel:
#if __has_include("../assets/se/cancel.wav")
.incbin "assets/se/cancel.wav"
#endif
se_cancel_end:
.balign 4
se_cancel_size:
.word se_cancel_end - se_cancel
.balign 4
.global se_tab, se_tab_size
se_tab:
#if __has_include("../assets/se/tab.wav")
.incbin "assets/se/tab.wav"
#endif
se_tab_end:
.balign 4
se_tab_size:
.word se_tab_end - se_tab
.balign 4
.global se_open, se_open_size
se_open:
#if __has_include("../assets/se/open.wav")
.incbin "assets/se/open.wav"
#endif
se_open_end:
.balign 4
se_open_size:
.word se_open_end - se_open
.balign 4
.global se_load, se_load_size
se_load:
#if __has_include("../assets/se/load.wav")
.incbin "assets/se/load.wav"
#endif
se_load_end:
.balign 4
se_load_size:
.word se_load_end - se_load
.balign 4
.global se_save, se_save_size
se_save:
#if __has_include("../assets/se/save.wav")
.incbin "assets/se/save.wav"
#endif
se_save_end:
.balign 4
se_save_size:
.word se_save_end - se_save
.balign 4
.global se_error, se_error_size
se_error:
#if __has_include("../assets/se/error.wav")
.incbin "assets/se/error.wav"
#endif
se_error_end:
.balign 4
se_error_size:
.word se_error_end - se_error
.balign 4
.global se_warning, se_warning_size
se_warning:
#if __has_include("../assets/se/warning.wav")
.incbin "assets/se/warning.wav"
#endif
se_warning_end:
.balign 4
se_warning_size:
.word se_warning_end - se_warning
.balign 4
.global se_change, se_change_size
se_change:
#if __has_include("../assets/se/change.wav")
.incbin "assets/se/change.wav"
#endif
se_change_end:
.balign 4
se_change_size:
.word se_change_end - se_change
.balign 4
.global se_unlock, se_unlock_size
se_unlock:
#if __has_include("../assets/se/unlock.wav")
.incbin "assets/se/unlock.wav"
#endif
se_unlock_end:
.balign 4
se_unlock_size:
.word se_unlock_end - se_unlock
.balign 4
.global se_join, se_join_size
se_join:
#if __has_include("../assets/se/join.wav")
.incbin "assets/se/join.wav"
#endif
se_join_end:
.balign 4
se_join_size:
.word se_join_end - se_join
.balign 4
.global se_remove, se_remove_size
se_remove:
#if __has_include("../assets/se/remove.wav")
.incbin "assets/se/remove.wav"
#endif
se_remove_end:
.balign 4
se_remove_size:
.word se_remove_end - se_remove
