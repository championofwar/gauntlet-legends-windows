.section .rodata
.balign 4
.globl launcher_header_pixels
launcher_header_pixels:
.incbin "art/Launcher-art.bgr"
.if (. - launcher_header_pixels) != (736 * 178 * 4)
.error "Unexpected launcher artwork size"
.endif

.macro pad_diagram file
.Lpad_start\@:
.incbin "\file"
.if (. - .Lpad_start\@) != (480 * 300 * 4)
.error "Unexpected controller artwork size"
.endif
.endm
.globl controller_diagrams
controller_diagrams:
pad_diagram art/Pad-0.bgr
pad_diagram art/Pad-1.bgr
pad_diagram art/Pad-2.bgr
