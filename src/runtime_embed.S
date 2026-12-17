/* =============================================================
   Modular Runtime Embedding for v32lua
   Each section is null-terminated and independently addressable.
   On macOS, symbols are prefixed with underscore per ABI convention.
   ============================================================= */

#ifdef __APPLE__
    .const
#else
    .section .rodata
#endif

/* --- Memory (always included) --- */
#ifdef __APPLE__
    .global _runtime_memory_start
    _runtime_memory_start:
#else
    .global runtime_memory_start
    runtime_memory_start:
#endif
    .incbin "runtime/memory.s"
    .byte 0
#ifdef __APPLE__
    .global _runtime_memory_end
    _runtime_memory_end:
#else
    .global runtime_memory_end
    runtime_memory_end:
#endif

/* --- Date and Time (always included) --- */
#ifdef __APPLE__
    .global _runtime_datetime_start
    _runtime_datetime_start:
#else
    .global runtime_datetime_start
    runtime_datetime_start:
#endif
    .incbin "runtime/datetime.s"
    .byte 0
#ifdef __APPLE__
    .global _runtime_datetime_end
    _runtime_datetime_end:
#else
    .global runtime_datetime_end
    runtime_datetime_end:
#endif

/* --- Exec --- */
#ifdef __APPLE__
    .global _runtime_exec_start
    _runtime_exec_start:
#else
    .global runtime_exec_start
    runtime_exec_start:
#endif
    .incbin "runtime/exec.s"
    .byte 0
#ifdef __APPLE__
    .global _runtime_exec_end
    _runtime_exec_end:
#else
    .global runtime_exec_end
    runtime_exec_end:
#endif

/* --- Tables --- */
#ifdef __APPLE__
    .global _runtime_table_start
    _runtime_table_start:
#else
    .global runtime_table_start
    runtime_table_start:
#endif
    .incbin "runtime/table.s"
    .byte 0
#ifdef __APPLE__
    .global _runtime_table_end
    _runtime_table_end:
#else
    .global runtime_table_end
    runtime_table_end:
#endif

/* --- Math Library Routines --- */
#ifdef __APPLE__
    .global _runtime_math_start
    _runtime_math_start:
#else
    .global runtime_math_start
    runtime_math_start:
#endif
    .incbin "runtime/math.s"
    .byte 0
#ifdef __APPLE__
    .global _runtime_math_end
    _runtime_math_end:
#else
    .global runtime_math_end
    runtime_math_end:
#endif

/* --- Strings --- */
#ifdef __APPLE__
    .global _runtime_string_start
    _runtime_string_start:
#else
    .global runtime_string_start
    runtime_string_start:
#endif
    .incbin "runtime/string.s"
    .byte 0
#ifdef __APPLE__
    .global _runtime_string_end
    _runtime_string_end:
#else
    .global runtime_string_end
    runtime_string_end:
#endif

/* --- Printing --- */
#ifdef __APPLE__
    .global _runtime_print_start
    _runtime_print_start:
#else
    .global runtime_print_start
    runtime_print_start:
#endif
    .incbin "runtime/print.s"
    .byte 0
#ifdef __APPLE__
    .global _runtime_print_end
    _runtime_print_end:
#else
    .global runtime_print_end
    runtime_print_end:
#endif

/* --- Iterators --- */
#ifdef __APPLE__
    .global _runtime_iters_start
    _runtime_iters_start:
#else
    .global runtime_iters_start
    runtime_iters_start:
#endif
    .incbin "runtime/iters.s"
    .byte 0
#ifdef __APPLE__
    .global _runtime_iters_end
    _runtime_iters_end:
#else
    .global runtime_iters_end
    runtime_iters_end:
#endif

/* --- Vircon32 fantasy console API (spr(), btn(), btnp()) --- */
#ifdef __APPLE__
    .global _runtime_vircon32_start
    _runtime_vircon32_start:
#else
    .global runtime_vircon32_start
    runtime_vircon32_start:
#endif
    .incbin "runtime/vircon32.s"
    .byte 0
#ifdef __APPLE__
    .global _runtime_vircon32_end
    _runtime_vircon32_end:
#else
    .global runtime_vircon32_end
    runtime_vircon32_end:
#endif

/* --- v32io: gamepad group read (shared by v32kbd / future v32mouse) --- */
#ifdef __APPLE__
    .global _runtime_v32io_start
    _runtime_v32io_start:
#else
    .global runtime_v32io_start
    runtime_v32io_start:
#endif
    .incbin "runtime/v32io.s"
    .byte 0
#ifdef __APPLE__
    .global _runtime_v32io_end
    _runtime_v32io_end:
#else
    .global runtime_v32io_end
    runtime_v32io_end:
#endif

/* --- v32kbd: keyboard decoder (key(), keyp(), kbd.*) --- */
#ifdef __APPLE__
    .global _runtime_v32kbd_start
    _runtime_v32kbd_start:
#else
    .global runtime_v32kbd_start
    runtime_v32kbd_start:
#endif
    .incbin "runtime/v32kbd.s"
    .byte 0
#ifdef __APPLE__
    .global _runtime_v32kbd_end
    _runtime_v32kbd_end:
#else
    .global runtime_v32kbd_end
    runtime_v32kbd_end:
#endif

/* --- v32mouse: mouse decoder (mouse(), mouse.*, PICO-8 stat(32..34)) --- */
#ifdef __APPLE__
    .global _runtime_v32mouse_start
    _runtime_v32mouse_start:
#else
    .global runtime_v32mouse_start
    runtime_v32mouse_start:
#endif
    .incbin "runtime/v32mouse.s"
    .byte 0
#ifdef __APPLE__
    .global _runtime_v32mouse_end
    _runtime_v32mouse_end:
#else
    .global runtime_v32mouse_end
    runtime_v32mouse_end:
#endif

/* --- V32SYNTH: tone synth player (--#tone, synth.*) --- */
#ifdef __APPLE__
    .global _runtime_synth_start
    _runtime_synth_start:
#else
    .global runtime_synth_start
    runtime_synth_start:
#endif
    .incbin "runtime/synth.s"
    .byte 0
#ifdef __APPLE__
    .global _runtime_synth_end
    _runtime_synth_end:
#else
    .global runtime_synth_end
    runtime_synth_end:
#endif

/* --- PICO-8 API (all-or-nothing) --- */
#ifdef __APPLE__
    .global _runtime_pico8_start
    _runtime_pico8_start:
#else
    .global runtime_pico8_start
    runtime_pico8_start:
#endif
    .incbin "runtime/pico8.s"
    .byte 0
#ifdef __APPLE__
    .global _runtime_pico8_end
    _runtime_pico8_end:
#else
    .global runtime_pico8_end
    runtime_pico8_end:
#endif

/* --- TIC-80 API (all-or-nothing) --- */
#ifdef __APPLE__
    .global _runtime_tic80_start
    _runtime_tic80_start:
#else
    .global runtime_tic80_start
    runtime_tic80_start:
#endif
    .incbin "runtime/tic80.s"
    .byte 0
#ifdef __APPLE__
    .global _runtime_tic80_end
    _runtime_tic80_end:
#else
    .global runtime_tic80_end
    runtime_tic80_end:
#endif

/* --- Arena allocator (--gc arena only) --- */
#ifdef __APPLE__
    .global _runtime_arena_start
    _runtime_arena_start:
#else
    .global runtime_arena_start
    runtime_arena_start:
#endif
    .incbin "runtime/arena.s"
    .byte 0
#ifdef __APPLE__
    .global _runtime_arena_end
    _runtime_arena_end:
#else
    .global runtime_arena_end
    runtime_arena_end:
#endif

/* --- Mark-and-sweep collector (--gc marksweep only) --- */
#ifdef __APPLE__
    .global _runtime_marksweep_start
    _runtime_marksweep_start:
#else
    .global runtime_marksweep_start
    runtime_marksweep_start:
#endif
    .incbin "runtime/marksweep.s"
    .byte 0
#ifdef __APPLE__
    .global _runtime_marksweep_end
    _runtime_marksweep_end:
#else
    .global runtime_marksweep_end
    runtime_marksweep_end:
#endif

/* --- Constants (footer) --- */
#ifdef __APPLE__
    .global _runtime_constant_start
    _runtime_constant_start:
#else
    .global runtime_constant_start
    runtime_constant_start:
#endif
    .incbin "runtime/constant.s"
    .byte 0
#ifdef __APPLE__
    .global _runtime_constant_end
    _runtime_constant_end:
#else
    .global runtime_constant_end
    runtime_constant_end:
#endif

/* ELF targets: mark the object as not needing an executable stack. An
   assembler source without this note makes GNU ld assume one ("missing
   .note.GNU-stack section implies executable stack") and warn. Mach-O
   (macOS) has no such section. */
#if defined(__ELF__)
    .section .note.GNU-stack,"",%progbits
#endif
