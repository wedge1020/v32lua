;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;
;;
;; Mark-and-sweep garbage collection (--gc marksweep)
;;
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;
;;
;; Emitted only with --gc marksweep (src/gc.c). __malloc / __mfree switch to
;; their GC_MARKSWEEP versions (memory.s).
;;
;; THE HEAP is an unbroken row of blocks from HEAP_START to HEAP_POINTER.
;; Every block is a 2-word header and its payload (the address __malloc
;; returns, P; 2 words at least):
;;
;;   [P-2]  P XOR GC_MAGIC            -- "a block starts here"
;;   [P-1]  size | GC_SIG | GC_FREE | GC_MARK
;;          size (bits 0-21) = payload words; GC_SIG (in bits 22-29) is a
;;          fixed pattern; GC_FREE (bit 30) = on a free list; GC_MARK
;;          (bit 31) = reached, during a collection only
;;
;; A free block keeps [P] = next block in its bin, [P+1] = its size: the
;; free-list layout of the other modes (FREE_MASK / FREE_BINS), which v32sim's
;; --heap report reads.
;;
;; WHEN. A collection runs
;;   * at the end of a frame (__gc_safepoint, from the game loop and
;;     system.wait()), once GC_DEBT -- words allocated since the last one --
;;     reaches GC_THRESHOLD = max(GC_MIN_THRESHOLD, live words * GC_PAUSE%);
;;   * inside __malloc, when a block would reach the stack: then the
;;     allocation is tried again, and only a second failure is out of memory;
;;   * on collectgarbage("collect") / collectgarbage("step");
;;   * before every allocation with --gc-stress (testing the collector).
;;
;; MARK. Conservative: the collector does not know which words hold
;; pointers, so every word that LOOKS like one is taken for one. A word
;; points at a block when its address part is a block's payload address P
;; and [P-2] / [P-1] hold a valid header of a block in use. Address parts:
;;   table          0xFF800000 | header address
;;   RAM string     0xFFC00000 | address      (address >= 4: nil/false/true
;;                                             are below the heap)
;;   closure        0x7F800000 | bit 21 | record address / 2 (the record is
;;                  P or P+1: both are tried)
;;   anything else under 0x400000: a raw address (a table's array and hash
;;                  blocks, a closure's upvalue cells, runtime pointers)
;; The roots are every fixed RAM word below HEAP_START (globals, the runtime's
;; own words: the number-text buffers, the multiple-return buffer, ...) and
;; the whole stack, from SP up -- which includes every register, pushed by
;; __gc_collect itself, so a runtime routine that is in the middle of an
;; allocation keeps what it holds in registers. A stack word may also point
;; INSIDE a block (a runtime routine's cursor): the block around it is found
;; by looking down for the nearest header (__gc_mark_inside). A RAM string
;; that is not a block start is looked up the same way.
;; A reached block is marked and pushed on the mark stack, which lives in the
;; free gap between the heap top and the stack (up to 256 words below SP).
;; When the gap is full, the block stays marked but not pushed
;; (GC_OVERFLOW), and once the roots are done every marked block is scanned
;; again until no overflow is left. Every word of a marked block is scanned.
;; Because it is conservative, a float or an integer that happens to look
;; like a block address keeps that block alive: a leak, never a fault.
;; HEAP_START is at least GC_HEAP_START_MIN (256) in this mode, so small
;; integers (string characters, counts) never look like addresses.
;;
;; SWEEP walks the row of blocks once: a marked block loses its mark; every
;; run of unmarked or free blocks between two live ones becomes ONE free
;; block (neighbours merge), and a run that reaches the heap top lowers
;; HEAP_POINTER instead. The free lists are rebuilt from scratch.
;;
;; Register use: __gc_collect saves every register. Inside it, R12 / R13 are
;; the mark stack top / limit, R11 is the root loops' cursor, R8 / R9 the
;; block scan's, and the helpers use R0-R5.
;; ---------------------------------------------------------------------------

;; ---------------------------------------------------------------------------
;; __gc_safepoint: collect if GC_THRESHOLD words were allocated since the
;; last collection and collectgarbage("stop") is not in force. Preserves
;; every register. Called at the end of each frame (gc.c gc_emit_safepoint).
;; ---------------------------------------------------------------------------
__gc_safepoint:
    PUSH R0
    PUSH R1
    MOV  R0, [GC_STOPPED]
    JT   R0, __gc_safepoint_out
    MOV  R0, [GC_DEBT]
    MOV  R1, [GC_THRESHOLD]
    IGE  R0, R1
    JF   R0, __gc_safepoint_out
    CALL __gc_collect
__gc_safepoint_out:
    POP  R1
    POP  R0
    RET

;; ---------------------------------------------------------------------------
;; __gc_collect: a full collection. Preserves every register.
;; ---------------------------------------------------------------------------
__gc_collect:
    PUSH R0
    PUSH R1
    PUSH R2
    PUSH R3
    PUSH R4
    PUSH R5
    PUSH R6
    PUSH R7
    PUSH R8
    PUSH R9
    PUSH R10
    PUSH R11
    PUSH R12
    PUSH R13
    MOV  R0, 0
    MOV  [GC_OVERFLOW], R0
    MOV  R1, STRLEN_CACHE
    MOV  [R1], R0                ; the cached string may be freed: forget it

    ;; the mark stack: from the heap top up to 256 words below SP
    MOV  R12, [HEAP_POINTER]
    MOV  R13, SP
    ISUB R13, 256
    MOV  R0, R13
    IGT  R0, R12
    JT   R0, __gc_collect_roots
    MOV  R13, R12                ; no room at all: every mark overflows

__gc_collect_roots:
    ;; fixed RAM words 1 .. HEAP_START-1 (word 0 is HEAP_POINTER)
    MOV  R11, 1
__gc_collect_static:
    MOV  R0, R11
    IGE  R0, HEAP_START
    JT   R0, __gc_collect_stack
    MOV  R0, [R11]
    CALL __gc_mark_value
    CALL __gc_drain
    IADD R11, 1
    JMP  __gc_collect_static

    ;; the stack, SP .. top of RAM (every register is in it now)
__gc_collect_stack:
    MOV  R11, SP
__gc_collect_stack_loop:
    MOV  R0, R11
    IGT  R0, 0x003FFFFF
    JT   R0, __gc_collect_rescan
    MOV  R0, [R11]
    CALL __gc_mark_root
    CALL __gc_drain
    IADD R11, 1
    JMP  __gc_collect_stack_loop

    ;; marks the full mark stack could not keep: scan every marked block
    ;; again (each pass empties the stack before the next block)
__gc_collect_rescan:
    MOV  R0, [GC_OVERFLOW]
    JF   R0, __gc_collect_sweep
    MOV  R0, 0
    MOV  [GC_OVERFLOW], R0
    MOV  R11, HEAP_START         ; R11 = a block's header
__gc_collect_rescan_loop:
    MOV  R0, [HEAP_POINTER]
    MOV  R1, R11
    IGE  R1, R0
    JT   R1, __gc_collect_rescan
    MOV  R1, [R11+1]
    AND  R1, GC_MARK
    JF   R1, __gc_collect_rescan_next
    MOV  R0, R11
    IADD R0, 2
    CALL __gc_scan_block
    CALL __gc_drain
__gc_collect_rescan_next:
    MOV  R1, [R11+1]
    AND  R1, GC_SIZE
    IADD R11, R1
    IADD R11, 2
    JMP  __gc_collect_rescan_loop

__gc_collect_sweep:
    CALL __gc_sweep
    POP  R13
    POP  R12
    POP  R11
    POP  R10
    POP  R9
    POP  R8
    POP  R7
    POP  R6
    POP  R5
    POP  R4
    POP  R3
    POP  R2
    POP  R1
    POP  R0
    RET

;; ---------------------------------------------------------------------------
;; __gc_drain: scan the blocks on the mark stack until it is empty.
;; R12 is the mark stack top. Clobbers R0-R5, R8-R9, R12.
;; ---------------------------------------------------------------------------
__gc_drain:
    MOV  R0, [HEAP_POINTER]
    IEQ  R0, R12
    JT   R0, __gc_drain_end
    ISUB R12, 1
    MOV  R0, [R12]
    CALL __gc_scan_block
    JMP  __gc_drain
__gc_drain_end:
    RET

;; ---------------------------------------------------------------------------
;; __gc_scan_block: R0 = a marked block's payload -> every word of it is
;; looked at as a possible pointer. Clobbers R0-R5, R8-R9, R12.
;; ---------------------------------------------------------------------------
__gc_scan_block:
    MOV  R8, R0
    MOV  R9, [R0-1]
    AND  R9, GC_SIZE
    IADD R9, R0                  ; R9 = its end
__gc_scan_block_loop:
;#if INTMODE
    ;; (--int only: float bits cannot be told from addresses this way)
    ;; eight words at a time: when the largest is under HEAP_START + 2 none of
    ;; them is a pointer (a pointer is a raw address above that, or a boxed
    ;; value, 0x7Fxxxxxx; everything smaller, negative numbers too, is a number)
    MOV  R0, R9
    ISUB R0, R8
    ILT  R0, 8
    JT   R0, __gc_scan_block_one
    MOV  R0, [R8]
    MOV  R1, [R8+1]
    IMAX R0, R1
    MOV  R1, [R8+2]
    IMAX R0, R1
    MOV  R1, [R8+3]
    IMAX R0, R1
    MOV  R1, [R8+4]
    IMAX R0, R1
    MOV  R1, [R8+5]
    IMAX R0, R1
    MOV  R1, [R8+6]
    IMAX R0, R1
    MOV  R1, [R8+7]
    IMAX R0, R1
    ISUB R0, HEAP_START
    ILT  R0, 2
    JF   R0, __gc_scan_block_one
    IADD R8, 8
    JMP  __gc_scan_block_loop
__gc_scan_block_one:
;#endif
    MOV  R0, R8
    IGE  R0, R9
    JT   R0, __gc_scan_block_end
    MOV  R0, [R8]
;#if INTMODE
    MOV  R1, R0
    ISUB R1, HEAP_START
    ILT  R1, 2
    JT   R1, __gc_scan_block_skip
    MOV  R1, R0
    IEQ  R1, BOXED_NIL            ; (the free slots of hash and array parts)
    JT   R1, __gc_scan_block_skip
;#endif
    CALL __gc_mark_value
;#if INTMODE
__gc_scan_block_skip:
;#endif
    IADD R8, 1
;#if INTMODE
    MOV  R0, R8
    AND  R0, 7
    JT   R0, __gc_scan_block_one  ; the rest of a group that holds a pointer
;#endif
    JMP  __gc_scan_block_loop
__gc_scan_block_end:
    RET

;; ---------------------------------------------------------------------------
;; __gc_mark_value: R0 = a word that may be a Lua value or a raw address.
;; Marks the block it points at, if any. Clobbers R0-R5, R12.
;; ---------------------------------------------------------------------------
__gc_mark_value:
    MOV  R1, R0
;#if INTMODE
    ;; --int: a boxed value is 0x7Fxxxxxx; any other word is a number or a
    ;; raw address, and a number that looks like a block's address keeps
    ;; that block (conservative, as for the stack)
    MOV  R2, R0
    AND  R2, BOXED_TESTMASK
    IEQ  R2, NAN_VALUE
    JF   R2, __gc_mark_addr
    AND  R1, BOXED_DATA
    MOV  R2, R1
    IEQ  R2, BOXED_TABLE
    JT   R2, __gc_mark_value_table
    MOV  R2, R1
    IEQ  R2, BOXED_RAMSTRING
    JT   R2, __gc_mark_value_string
    MOV  R2, R1
    IEQ  R2, BOXED_FUNCTION
    JF   R2, __gc_mark_value_none
;#else
    AND  R1, 0xFFC00000
    JF   R1, __gc_mark_addr      ; under 0x400000: a raw address
    MOV  R2, R1
    IEQ  R2, 0xFF800000
    JT   R2, __gc_mark_value_table
    MOV  R2, R1
    IEQ  R2, 0xFFC00000
    JT   R2, __gc_mark_value_string
    MOV  R2, R1
    IEQ  R2, 0x7F800000
    JF   R2, __gc_mark_value_none
;#endif
    MOV  R2, R0
    AND  R2, 0x00200000          ; a closure record?
    JF   R2, __gc_mark_value_none
    AND  R0, 0x001FFFFF
    SHL  R0, 1                   ; the record: the block, or one past its start
    PUSH R0
    CALL __gc_mark_addr
    POP  R0
    JT   R1, __gc_mark_value_none
    ISUB R0, 1
    JMP  __gc_mark_addr
__gc_mark_value_string:
    AND  R0, 0x003FFFFF
;#if INTMODE
    MOV  R1, R0
    ILT  R1, HEAP_START          ; nil, false, true: no block
    JT   R1, __gc_mark_value_none
;#endif
    PUSH R0
    CALL __gc_mark_addr
    POP  R0
    JT   R1, __gc_mark_value_none
    JMP  __gc_mark_inside        ; text that starts inside a block
__gc_mark_value_table:
    AND  R0, 0x003FFFFF
    JMP  __gc_mark_addr
__gc_mark_value_none:
    RET

;; ---------------------------------------------------------------------------
;; __gc_mark_root: R0 = a stack word. As __gc_mark_value, and a raw address
;; inside a block marks that block. Clobbers R0-R5, R12.
;; ---------------------------------------------------------------------------
__gc_mark_root:
    MOV  R1, R0
;#if INTMODE
    AND  R1, BOXED_TESTMASK
    IEQ  R1, NAN_VALUE           ; --int: boxed?
;#else
    AND  R1, 0xFFC00000
;#endif
    JT   R1, __gc_mark_value
    PUSH R0
    CALL __gc_mark_addr
    POP  R0
    JT   R1, __gc_mark_root_end
    JMP  __gc_mark_inside
__gc_mark_root_end:
    RET

;; ---------------------------------------------------------------------------
;; __gc_mark_addr: R0 = a possible payload address. If a block in use starts
;; there, mark it (and push it on the mark stack the first time) and return
;; R1 = 1; otherwise R1 = 0. Clobbers R1-R3, R12.
;; The order of the checks matters: nothing is read before R0 is known to be
;; at least HEAP_START + 2 and under the heap top.
;; ---------------------------------------------------------------------------
__gc_mark_addr:
;#if INTMODE
    MOV  R1, R0                  ; --int: a negative number is no address
    ILT  R1, 0
    JT   R1, __gc_mark_addr_no
;#endif
    MOV  R2, [HEAP_POINTER]
    MOV  R1, R0
    IGE  R1, R2
    JT   R1, __gc_mark_addr_no
    MOV  R1, R0
    ISUB R1, HEAP_START
    ILT  R1, 2
    JT   R1, __gc_mark_addr_no
    MOV  R1, [R0-2]
    XOR  R1, R0
    INE  R1, GC_MAGIC
    JT   R1, __gc_mark_addr_no
    MOV  R3, [R0-1]
    MOV  R1, R3
    AND  R1, GC_SIGMASK
    INE  R1, GC_SIG              ; a block in use (not free)?
    JT   R1, __gc_mark_addr_no
    MOV  R1, R3
    AND  R1, GC_SIZE
    IADD R1, R0
    IGT  R1, R2                  ; inside the heap?
    JT   R1, __gc_mark_addr_no
    MOV  R1, R3
    AND  R1, GC_MARK
    JT   R1, __gc_mark_addr_yes  ; marked already
    OR   R3, GC_MARK
    MOV  [R0-1], R3
    MOV  R1, R12
    IGE  R1, R13
    JT   R1, __gc_mark_addr_full
    MOV  [R12], R0
    IADD R12, 1
__gc_mark_addr_yes:
    MOV  R1, 1
    RET
__gc_mark_addr_full:
    MOV  R1, 1
    MOV  [GC_OVERFLOW], R1       ; scanned by the rescan pass instead
    RET
__gc_mark_addr_no:
    MOV  R1, 0
    RET

;; ---------------------------------------------------------------------------
;; __gc_mark_inside: R0 = an address that may lie inside a block. Looks down
;; from it for the nearest block header; if that block is in use and reaches
;; past R0, mark it. R1 = 1 marked, 0 not. Clobbers R0-R5, R12.
;; ---------------------------------------------------------------------------
__gc_mark_inside:
;#if INTMODE
    MOV  R1, R0                  ; --int: a negative number is no address
    ILT  R1, 0
    JT   R1, __gc_mark_inside_no
;#endif
    MOV  R2, [HEAP_POINTER]
    MOV  R1, R0
    IGE  R1, R2
    JT   R1, __gc_mark_inside_no
    MOV  R4, R0                  ; R4 = the address
    MOV  R5, R0                  ; R5 = a candidate payload
__gc_mark_inside_loop:
    MOV  R1, R5
    ISUB R1, HEAP_START
    ILT  R1, 2
    JT   R1, __gc_mark_inside_no
    MOV  R1, [R5-2]
    XOR  R1, R5
    INE  R1, GC_MAGIC
    JT   R1, __gc_mark_inside_next
    MOV  R3, [R5-1]
    MOV  R1, R3
    AND  R1, 0x3FC00000          ; GC_SIG's bits (a free block counts here)
    INE  R1, GC_SIG
    JT   R1, __gc_mark_inside_next
    MOV  R1, R3                  ; the nearest block below: is R4 in it?
    AND  R1, GC_SIZE
    IADD R1, R5
    IGT  R1, R4
    JF   R1, __gc_mark_inside_no
    MOV  R0, R5
    JMP  __gc_mark_addr          ; (refuses a free block)
__gc_mark_inside_next:
    ISUB R5, 1
    JMP  __gc_mark_inside_loop
__gc_mark_inside_no:
    MOV  R1, 0
    RET

;; ---------------------------------------------------------------------------
;; __gc_sweep: rebuild the free lists from the unmarked blocks, clear the
;; marks, lower the heap top over a free run that reaches it, and set the
;; next threshold. Clobbers R0-R11.
;; ---------------------------------------------------------------------------
__gc_sweep:
    MOV  R0, 0
    MOV  [FREE_MASK], R0
    MOV  R1, FREE_BINS
    MOV  R2, GC_BIN_COUNT
__gc_sweep_clear:
    MOV  [R1], R0
    IADD R1, 1
    ISUB R2, 1
    JT   R2, __gc_sweep_clear

    MOV  R8, HEAP_START          ; R8 = a block's header
    MOV  R9, 0                   ; R9 = the open free run's payload, 0 = none
    MOV  R10, 0                  ; R10 = live words, headers included
    MOV  R11, [HEAP_POINTER]
__gc_sweep_loop:
    MOV  R0, R8
    IGE  R0, R11
    JT   R0, __gc_sweep_top
    MOV  R2, [R8+1]
    MOV  R3, R2
    AND  R3, GC_SIZE
    MOV  R5, R8
    IADD R5, R3
    IADD R5, 2                   ; R5 = the next header
    MOV  R0, R2
    AND  R0, GC_MARK
    JF   R0, __gc_sweep_dead
    AND  R2, 0x7FFFFFFF          ; live: unmark
    MOV  [R8+1], R2
    IADD R10, R3
    IADD R10, 2
    JF   R9, __gc_sweep_next
    MOV  R0, R9                  ; close the run before it
    MOV  R1, R8
    ISUB R1, R9
    CALL __gc_free_run
    MOV  R9, 0
    JMP  __gc_sweep_next
__gc_sweep_dead:
    JT   R9, __gc_sweep_absorb
    MOV  R9, R8
    IADD R9, 2                   ; a run starts here
    JMP  __gc_sweep_next
__gc_sweep_absorb:
    MOV  R0, 0
    MOV  [R8], R0                ; inside the run now: no longer a header
__gc_sweep_next:
    MOV  R8, R5
    JMP  __gc_sweep_loop

__gc_sweep_top:
    JF   R9, __gc_sweep_stats
    ISUB R9, 2
    MOV  R0, 0
    MOV  [R9], R0                ; not a header any more
    MOV  [HEAP_POINTER], R9      ; the run reaches the top: give it back

__gc_sweep_stats:
    MOV  [GC_LIVE], R10
    MOV  R0, 0
    MOV  [GC_DEBT], R0
    MOV  R0, [GC_COUNT]
    IADD R0, 1
    MOV  [GC_COUNT], R0
    MOV  R0, R10
    IMUL R0, GC_PAUSE
    IDIV R0, 100
    IMAX R0, GC_MIN_THRESHOLD
    MOV  [GC_THRESHOLD], R0
    RET

;; ---------------------------------------------------------------------------
;; __gc_free_run: R0 = a payload address, R1 = its size (2 or more) -> a free
;; block there, pushed on its bin. Preserves every register.
;; ---------------------------------------------------------------------------
__gc_free_run:
    PUSH R1
    PUSH R2
    PUSH R3
    MOV  R2, R0
    XOR  R2, GC_MAGIC
    MOV  [R0-2], R2
    MOV  R2, R1
    OR   R2, GC_SIG
    OR   R2, GC_FREE
    MOV  [R0-1], R2
    MOV  [R0+1], R1
    MOV  R2, R1
    CIF  R2
    SHL  R2, -23
    ISUB R2, 127                 ; its bin
    MOV  R3, R2
    IADD R3, FREE_BINS
    MOV  R1, [R3]
    MOV  [R0], R1
    MOV  [R3], R0
    MOV  R3, 1
    SHL  R3, R2
    MOV  R1, [FREE_MASK]
    OR   R1, R3
    MOV  [FREE_MASK], R1
    POP  R3
    POP  R2
    POP  R1
    RET

;; ---------------------------------------------------------------------------
;; __gc_trim: give back the end of a block.
;; Incoming Stack: [BP+3] = the block, [BP+2] = the words to keep.
;; Used for the unused tail of a number's text (string.s). Nothing happens
;; when less than 4 words would be left over (a header and 2 words).
;; Preserves every register.
;; ---------------------------------------------------------------------------
__gc_trim:
    PUSH BP
    MOV  BP, SP
    PUSH R0
    PUSH R1
    PUSH R2
    PUSH R3
    PUSH R4
    MOV  R0, [BP+3]
    MOV  R1, [BP+2]
    IMAX R1, 2                   ; R1 = the new size
    MOV  R3, [R0-1]
    AND  R3, GC_SIZE
    ISUB R3, R1                  ; R3 = what is left over
    MOV  R4, R3
    ILT  R4, 4
    JT   R4, __gc_trim_end
    MOV  R4, [R0-1]
    AND  R4, 0xFFC00000
    OR   R4, R1
    MOV  [R0-1], R4              ; the block shrinks
    IADD R0, R1
    IADD R0, 2                   ; R0 = the rest's payload
    ISUB R3, 2                   ; R3 = its size
    MOV  R4, R0
    IADD R4, R3                  ; the old end
    MOV  R2, [HEAP_POINTER]
    IEQ  R2, R4
    JF   R2, __gc_trim_free
    ISUB R0, 2
    MOV  [HEAP_POINTER], R0      ; the newest block: lower the heap top
    JMP  __gc_trim_end
__gc_trim_free:
    MOV  R1, R3
    CALL __gc_free_run
__gc_trim_end:
    POP  R4
    POP  R3
    POP  R2
    POP  R1
    POP  R0
    MOV  SP, BP
    POP  BP
    RET

;; ---------------------------------------------------------------------------
;; collectgarbage(opt) (intrinsics/collectgarbage.c): R0 = the result.
;; Every other register is preserved.
;; ---------------------------------------------------------------------------
__gc_api_collect:
    CALL __gc_collect
    MOV  R0, 0                   ; 0.0
    RET

__gc_api_step:
    CALL __gc_collect
    MOV  R0, 0xFFC00002          ; true: a cycle finished ;#i MOV  R0, BOXED_TRUE
    RET

__gc_api_stop:
    MOV  R0, 1
    MOV  [GC_STOPPED], R0
    MOV  R0, 0
    RET

__gc_api_restart:
    MOV  R0, 0
    MOV  [GC_STOPPED], R0
    RET

__gc_api_isrunning:
    MOV  R0, [GC_STOPPED]
    IEQ  R0, 0
    IADD R0, 0xFFC00001          ; false / true ;#i IADD R0, BOXED_FALSE
    RET

;; heap in use, in KB (Lua's unit): heap words minus the free blocks
__gc_api_count:
    PUSH R1
    PUSH R2
    PUSH R3
    PUSH R4
    MOV  R0, [HEAP_POINTER]
    ISUB R0, HEAP_START
    MOV  R1, FREE_BINS
    MOV  R2, GC_BIN_COUNT
__gc_api_count_bin:
    MOV  R3, [R1]
__gc_api_count_block:
    JF   R3, __gc_api_count_next
    MOV  R4, [R3+1]
    ISUB R0, R4
    ISUB R0, 2
    MOV  R3, [R3]
    JMP  __gc_api_count_block
__gc_api_count_next:
    IADD R1, 1
    ISUB R2, 1
    JT   R2, __gc_api_count_bin
    CIF  R0 ;#i
    FDIV R0, 256.0               ; words -> KB (4 bytes a word) ;#i SHL  R0, -8
    POP  R4
    POP  R3
    POP  R2
    POP  R1
    RET
