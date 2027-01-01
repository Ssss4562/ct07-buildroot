// Fixed resources of the signed CT07 shell. These are separate executables,
// never objects linked into the UI, and never loaded from removable media.
.section .rodata
.macro resource name, path
.balign 16
.global cta_\name
.global cta_\name\()_end
cta_\name:
.incbin "\path"
cta_\name\()_end:
.endm
resource lua, work/ctapp/ct07-app
resource engine, work/doom/ct07-doom
resource launcher, ctapp/examples/Doom.ctapp
resource diagnostic, ctapp/examples/Buildroot.ctapp
resource monitor, ctapp/examples/Monitor.ctapp
resource gpl, work/doom/COPYING
.section .note.GNU-stack,"",%progbits
