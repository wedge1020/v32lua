;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;
;;
;; Vircon32 Native Runtime Subroutines
;; spr(), btn(), btnp() implementations for v32lua compiler
;;
;; These subroutines are called by the compiler-generated code when
;; neither PICO-8 nor TIC-80 compatibility modes are enabled.
;;
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

;; ============================================================================
;; Button State Tracking Memory (for btnp edge detection)
;; ============================================================================
;; We need to track the previous frame's button state for each button on each
;; gamepad to detect edge presses.
;;
;; This CANNOT be a statically-declared data label in this file. Everything
;; assembled from this source -- code and any ".fill"/"integer"-style static
;; data alike -- ends up in the cartridge's ROM image at V32_CART_PAGE
;; (0x20000000+), which is read-only. A previous version of this file
;; declared __vircon32_btn_prev_state as static data right here, which
;; assembled fine but faulted the first time __builtin_vircon32_btnp below
;; tried to write to it at runtime (MOV [Rd], Rs against a ROM address).
;;
;; An earlier fix for that routed this through a lazy __malloc the first
;; time btnp() ran (mirroring __builtin_table_new's lazy-allocate pattern).
;; That's the right shape for something whose size depends on what the Lua
;; program does at runtime -- but this table's size is fixed at compile
;; time (always exactly 44 words, known before a single byte of Lua runs),
;; so heap allocation was solving a problem this doesn't have: it added an
;; OOM path, a register just to hold the pointer, and a pointer indirection
;; that a compile-time-fixed table never needed. This version instead
;; reserves 44 words of RAM directly in the compiler's fixed global layout
;; -- the same mechanism HEAP_POINTER/FTOA_SCRATCH_PTR_A/B already use,
;; just a wider slice of it. That requires two small additions on the
;; compiler side (v32lua.c) -- no malloc/heap involvement at all:
;;
;;   1. Add a global to remember the reserved base address, near
;;      RuntimeRequirements/CompilerConfig (context.h/.c):
;;          int vircon32_btn_prev_state_base = -1; // -1 = not reserved
;;
;;   2. Reserve the 44 words when this mode is active -- in the semantic
;;      analyzer stage, alongside the existing TIC80_MAP_BUFFER_PTR /
;;      PICO8_MAP_BUFFER_PTR reservations (~v32lua.c:11705-11721), BEFORE
;;      register_all_globals_prepass() runs so user globals land after it:
;;          if (runtime_req.needs_vircon32)
;;          {
;;              vircon32_btn_prev_state_base = next_ram_address;
;;              next_ram_address             = next_ram_address + 44;
;;          }
;;
;;   3. Emit its %define -- in emit_variable_map(), right after
;;      FTOA_SCRATCH_PTR_B (~v32lua.c:1890):
;;          if (vircon32_btn_prev_state_base != -1) {
;;              fprintf (out(), "%%define  VIRCON32_BTN_PREV_STATE  0x%.8X\n",
;;                       vircon32_btn_prev_state_base);
;;          }
;;
;;   4. Zero-initialize it at startup -- in generate_global_setup(), right
;;      after the FTOA_SCRATCH_PTR_A/B zero-inits (~v32lua.c:3020). Unlike
;;      those two (which MUST start at exactly 0 because a lazy-allocate
;;      check reads them), this is just for a clean first frame -- a stale
;;      nonzero value here would only cost btnp() one wrong edge on frame
;;      0, never a crash -- so skipping this step is a correctness nicety,
;;      not a safety requirement, if you'd rather not spend the few extra
;;      instructions:
;;          if (vircon32_btn_prev_state_base != -1) {
;;              emit_asm ("MOV R1, VIRCON32_BTN_PREV_STATE ; zero-init btnp() prev-state table\n");
;;              emit_asm ("MOV R2, 44\n");
;;              emit_asm ("MOV R3, 0.0\n");
;;              emit_asm ("__vircon32_btn_prev_state_zero_loop:\n");
;;              emit_asm ("JF R2, __vircon32_btn_prev_state_zero_done\n");
;;              emit_asm ("MOV [R1], R3\n");
;;              emit_asm ("IADD R1, 1\n");
;;              emit_asm ("ISUB R2, 1\n");
;;              emit_asm ("JMP __vircon32_btn_prev_state_zero_loop\n");
;;              emit_asm ("__vircon32_btn_prev_state_zero_done:\n");
;;          }
;;
;; Layout: 44 words (4 gamepads * 11 buttons, one word each) starting at
;; VIRCON32_BTN_PREV_STATE + (gamepad * 11 + button). Each entry stores 1.0
;; if that button was pressed last frame, 0.0 if not (floats, to match
;; Lua's number representation in v32lua).
;;
;; ============================================================================
;; Channel-Ownership Tracking Memory (for music.volume()/sfx.volume()'s
;; no-channel "apply to every channel I've used" mode)
;; ============================================================================
;; Two words, VIRCON32_MUSIC_CHANNEL_MASK and VIRCON32_SFX_CHANNEL_MASK,
;; each a 16-bit-relevant bitmask over channels 0-15: bit N set means
;; channel N was last assigned a sound by that namespace's .play(). Written
;; by __builtin_vircon32_play/_sfx_play below (and by the compile-time
;; equivalent in the static-fold path, emit_vircon32_claim_channel_static()
;; in v32lua.c) every time a channel is claimed; read by
;; __builtin_vircon32_volume_mask when music.volume(VOL)/sfx.volume(VOL) is
;; called with no channel argument. These are ordinary fixed RAM words, not
;; a heap allocation -- same reasoning as VIRCON32_BTN_PREV_STATE above:
;; their size (1 word each) is fixed at compile time, so a malloc/heap
;; indirection would be solving a problem this doesn't have.
;;
;; Requires four small additions on the compiler side (v32lua.c), mirroring
;; the VIRCON32_BTN_PREV_STATE additions above:
;;
;;   1. Two globals, in context.c near vircon32_sfx_cursor_base:
;;          int vircon32_music_channel_mask_base = -1;
;;          int vircon32_sfx_channel_mask_base   = -1;
;;
;;   2. Reserve one word each, in main.c, in the same
;;      "if (runtime_req.needs_vircon32)" block that reserves
;;      VIRCON32_BTN_PREV_STATE/VIRCON32_SFX_CURSOR, BEFORE
;;      register_all_globals_prepass() runs:
;;          vircon32_music_channel_mask_base = next_ram_address;
;;          next_ram_address                 = next_ram_address + 1;
;;          vircon32_sfx_channel_mask_base    = next_ram_address;
;;          next_ram_address                  = next_ram_address + 1;
;;
;;   3. Emit their %defines -- in emit_variable_map() (emit.c), right after
;;      VIRCON32_SFX_CURSOR:
;;          fprintf (out(), "%%define  VIRCON32_MUSIC_CHANNEL_MASK 0x%.8X\n",
;;                   vircon32_music_channel_mask_base);
;;          fprintf (out(), "%%define  VIRCON32_SFX_CHANNEL_MASK   0x%.8X\n",
;;                   vircon32_sfx_channel_mask_base);
;;
;;   4. Zero-initialize both at startup -- in generate_global_setup()
;;      (generator.c), right after the VIRCON32_SFX_CURSOR init. UNLIKE the
;;      btnp prev-state table's zero-init (a correctness nicety), this one
;;      matters: a stale nonzero mask would make music.volume()/
;;      sfx.volume()'s no-channel mode apply volume to channels nothing
;;      has actually played on yet.
;;          emit_asm ("MOV R1, 0 ; no channels claimed by either namespace yet\n");
;;          emit_asm ("MOV [VIRCON32_MUSIC_CHANNEL_MASK], R1\n");
;;          emit_asm ("MOV [VIRCON32_SFX_CHANNEL_MASK], R1\n");
;;
;; ============================================================================
;; Memory Card: fixed hardware address range, NOT a compiler-reserved
;; allocation
;; ============================================================================
;; VIRCON32_MEMCARD_BASE (0x30000000), VIRCON32_MEMCARD_DATA_BASE
;; (0x30000018), and VIRCON32_MEMCARD_END (0x3003FFFF) are fixed physical
;; addresses -- unlike everything else on this page, they are NOT reserved
;; out of next_ram_address; they live entirely outside the compiler's RAM
;; pool, the same category as V32_CART_PAGE. This VM is word-addressed
;; throughout (an address unit is one 4-byte word -- see the [Rd+N] note
;; on __builtin_vircon32_btnp below), so VIRCON32_MEMCARD_DATA_BASE sits
;; exactly 24 WORDS past VIRCON32_MEMCARD_BASE: the first 20 words
;; (0x30000000..0x30000013) are the card's title, one word per character
;; (see __builtin_vircon32_memcard_title below); the next 4 words
;; (0x30000014..0x30000017) are reserved compiler-managed metadata,
;; including the auto-append cursor at VIRCON32_MEMCARD_CURSOR_ADDR (the
;; last of the 4); and VIRCON32_MEMCARD_DATA_BASE is where
;; memcard.save()/load()/[pos]'s position 0 lands. Position -1..-4 reach
;; back into metadata; position -5..-24 reach back into the title itself.
;;
;; Requires three %defines on the compiler side, in emit_variable_map()
;; (emit.c), alongside the ones above -- these need no globals and no
;; next_ram_address reservation, since the addresses are fixed constants
;; already available as C #defines in v32lua.h:
;;          fprintf (out(), "%%define  VIRCON32_MEMCARD_BASE      0x%.8X\n",
;;                   VIRCON32_MEMCARD_BASE);
;;          fprintf (out(), "%%define  VIRCON32_MEMCARD_DATA_BASE 0x%.8X\n",
;;                   VIRCON32_MEMCARD_DATA_BASE);
;;          fprintf (out(), "%%define  VIRCON32_MEMCARD_END       0x%.8X\n",
;;                   VIRCON32_MEMCARD_END);
;;
;; See the full compiler-side patch notes for the complete drop-in function
;; bodies all of the above lives inside.
;;
;; ============================================================================
;; __builtin_vircon32_spr: Sprite drawing -- dispatches, at RUNTIME, to the
;; cheapest GPU draw command the actual scale/angle values allow
;; ============================================================================
;; Stack layout relative to BP:
;; [BP+2]: region_id
;; [BP+3]: x
;; [BP+4]: y
;; [BP+5]: scale_x    (default 1.0)
;; [BP+6]: scale_y    (default 1.0)
;; [BP+7]: angle_deg  (default 0.0, degrees)
;; [BP+8]: color_mult (default 0xFFFFFFFF)
;; [BP+9]: blend_mode (default VIRCON32_BLEND_ALPHA)
;;
;; Vircon32's GPU exposes four region-draw commands, each consulting only
;; the transform state relevant to it:
;;   GPUCommand_DrawRegion            -- position only
;;   GPUCommand_DrawRegionZoomed      -- position + scale
;;   GPUCommand_DrawRegionRotated     -- position + angle
;;   GPUCommand_DrawRegionRotozoomed  -- position + scale + angle
;;
;; The compiler-side emitter (emit_vircon32_spr_intrinsic in v32lua.c) always
;; calls this one routine now, unconditionally pushing all 8 stack args (any
;; not supplied in the Lua call already default to 1.0/1.0/0.0/0xFFFFFFFF/
;; ALPHA there). Rather than a caller having to spell out scale_x/scale_y/
;; angle_deg pushing this call down a fixed, compile-time-chosen path (which
;; used to force the expensive Rotozoomed command even for a literal
;; spr(id, x, y, 1.0, 1.0, 0)), this routine reads the actual runtime values
;; of scale_x/scale_y/angle_deg and picks Plain/Zoomed/Rotated/Rotozoomed
;; every time it runs, based on what they actually equal.
;;
;; color_mult and blend_mode are handled unconditionally, before the
;; scale/angle dispatch: GPU_MultiplyColor and GPU_ActiveBlending are
;; independent, persistent GPU state that (as far as this audit can tell)
;; every DrawRegion* variant consults regardless of which one is used, so
;; they're always set here rather than left as whatever a *previous* draw
;; call happened to leave behind. GPU_DrawingScaleX/Y/Angle, by contrast,
;; are only written in the branches that actually need them -- leaving them
;; stale is fine there, since e.g. DrawRegionRotated is defined to ignore
;; ScaleX/Y entirely; that's the reason the 4 separate commands exist.
;;
;; (The "color/blend apply to every variant" assumption is inferred from the
;; GPU port layout in v32lua.h, not verified against Vircon32 GPU source --
;; worth confirming if you have it handy.)
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

__builtin_vircon32_spr:
    PUSH  BP
    MOV   BP, SP

    ;; --- 1. Set region ---
    MOV   R1, [BP+2]        ; region_id
    CFI   R1
    OUT   GPU_SelectedRegion, R1

    ;; --- 2. Set position ---
    MOV   R1, [BP+3]        ; x
    CFI   R1
    OUT   GPU_DrawingPointX, R1

    MOV   R1, [BP+4]        ; y
    CFI   R1
    OUT   GPU_DrawingPointY, R1

    ;; --- 3. Set color multiply / blending (applies to every draw variant) ---
    ;; color_mult arrives as the RAW packed 0xAABBGGRR word, not as a Lua
    ;; number: the compiler folds numeric literals to that word, and hex()
    ;; or a variable holding a hex() value already is one. It goes straight
    ;; to the port. (It used to be CFI'd, which turned hex("0xFFFFFFFF") --
    ;; a NaN bit pattern -- into 0 on ARM64 hosts and 0x80000000 on x86_64.)
    MOV   R1, [BP+8]        ; color_mult (raw packed RGBA word)
    OUT   GPU_MultiplyColor, R1

    MOV   R1, [BP+9]        ; blend_mode
    CFI   R1
    OUT   GPU_ActiveBlending, R1

    ;; --- 4. Decide which draw command the runtime values actually need ---
    ;; R2 = scale_x, R3 = scale_y, R4 = angle_deg -- kept live and never
    ;; themselves compared (only disposable copies in R5 are), so all three
    ;; are still available afterward to write out to GPU_DrawingScaleX/Y/
    ;; Angle if a transform turns out to be needed.
    MOV   R2, [BP+5]        ; scale_x
    MOV   R3, [BP+6]        ; scale_y
    MOV   R4, [BP+7]        ; angle_deg

    MOV   R5, R2
    FEQ   R5, 1.0
    JF    R5, _vircon32_spr_scaled        ; scale_x != 1.0 -> scaled
    MOV   R5, R3
    FEQ   R5, 1.0
    JF    R5, _vircon32_spr_scaled        ; scale_y != 1.0 -> scaled
    JMP   _vircon32_spr_check_angle_only  ; scale is default either way

_vircon32_spr_scaled:
    MOV   R5, R4
    FEQ   R5, 0.0
    JT    R5, _vircon32_spr_zoomed_only   ; angle == 0 -> scale only
    JMP   _vircon32_spr_rotozoomed        ; both scale and angle differ

_vircon32_spr_check_angle_only:
    MOV   R5, R4
    FEQ   R5, 0.0
    JT    R5, _vircon32_spr_plain         ; angle == 0 too -> fully default
    ;; falls through: scale is default, angle differs -> rotated only

_vircon32_spr_rotated_only:
    FMUL  R4, 0.017453292519943295 ; degrees -> radians
    OUT   GPU_DrawingAngle, R4
    OUT   GPU_Command, GPUCommand_DrawRegionRotated
    JMP   _vircon32_spr_end

_vircon32_spr_zoomed_only:
    OUT   GPU_DrawingScaleX, R2
    OUT   GPU_DrawingScaleY, R3
    OUT   GPU_Command, GPUCommand_DrawRegionZoomed
    JMP   _vircon32_spr_end

_vircon32_spr_rotozoomed:
    OUT   GPU_DrawingScaleX, R2
    OUT   GPU_DrawingScaleY, R3
    FMUL  R4, 0.017453292519943295 ; degrees -> radians
    OUT   GPU_DrawingAngle, R4
    OUT   GPU_Command, GPUCommand_DrawRegionRotozoomed
    JMP   _vircon32_spr_end

_vircon32_spr_plain:
    OUT   GPU_Command, GPUCommand_DrawRegion

_vircon32_spr_end:
    MOV   SP, BP
    POP   BP
    RET

;; NOTE: __builtin_vircon32_spr_rotozoom used to live here as a separate
;; routine, called only when the compiler saw scale_x/scale_y/angle_deg
;; written out explicitly in the source spr() call. Its logic (set scale,
;; set angle, set color/blend, GPUCommand_DrawRegionRotozoomed) is now the
;; _vircon32_spr_rotozoomed branch inside __builtin_vircon32_spr above --
;; reached by runtime value, not by which arguments were textually present
;; -- so the standalone routine was folded in and removed rather than kept
;; as dead code. emit_vircon32_spr_intrinsic() in v32lua.c must be updated
;; to match (always `CALL __builtin_vircon32_spr`, dropping the
;; needs_rotozoom branch) -- see the accompanying note on that change.

;; ============================================================================
;; __builtin_vircon32_btn: Check if button is currently pressed
;; ============================================================================
;; Stack layout relative to BP:
;; [BP+2]: button_id (0-10)
;; [BP+3]: player (gamepad index 0-3 as float, or BOXED_NIL for current)
;;
;; Returns BOXED_TRUE or BOXED_FALSE in R0
;;
;; Button IDs (Vircon32 IOPorts order):
;;   0 = Left, 1 = Right, 2 = Up, 3 = Down
;;   4 = Start, 5 = A, 6 = B, 7 = X, 8 = Y
;;   9 = L (Left Shoulder), 10 = R (Right Shoulder)
;;
;; NOTE: Vircon32 comparison instructions are strictly 2-operand and
;; DESTRUCTIVE -- "OP Rd, Src" computes (Rd OP Src) and overwrites Rd with
;; the 0/1 boolean result. Any register whose value must survive a compare
;; has to be re-copied into a scratch register before each compare, which is
;; why button_id/player are kept in R1/R2 and only ever compared via a
;; throwaway copy in R2/R3.
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

__builtin_vircon32_btn:
    PUSH  BP
    MOV   BP, SP

    ;; --- 1. Get button_id and validate range (0-10) ---
    MOV   R1, [BP+2]
    CFI   R1

    ;; Validate: 0 <= button_id <= 10   (R1 preserved via R2/R3 copies)
    MOV   R2, R1
    ILT   R2, 0              ; R2 = (button_id < 0)
    MOV   R3, R1
    IGT   R3, 10             ; R3 = (button_id > 10)
    OR    R2, R3
    JT    R2, _vircon32_btn_invalid

    ;; --- 2. Handle player parameter ---
    ;; If player is BOXED_NIL, use current gamepad (don't write to INP_SelectedGamepad)
    ;; Otherwise, set INP_SelectedGamepad to the specified player
    MOV   R2, [BP+3]
    MOV   R3, R2
    IEQ   R3, BOXED_NIL
    JT    R3, _vircon32_btn_use_current_gamepad

    ;; Player specified - convert to int and set it (through v32io, which
    ;; remembers it: the port can't be read back)
    CFI   R2
    PUSH  R1
    MOV   R1, R2
    CALL  __v32io_select
    POP   R1
    JMP   _vircon32_btn_check_button

_vircon32_btn_use_current_gamepad:
    ;; Use whatever gamepad is already selected - do nothing

_vircon32_btn_check_button:
    ;; --- 3. Map button_id to IOPort and read state ---
    ;; Chain of copy+compare+branch: comparisons are destructive and
    ;; 2-operand only, so R2 is a disposable scratch copy of R1 each time.

    MOV   R2, R1
    IEQ   R2, 0
    JT    R2, _vircon32_btn_read_left
    MOV   R2, R1
    IEQ   R2, 1
    JT    R2, _vircon32_btn_read_right
    MOV   R2, R1
    IEQ   R2, 2
    JT    R2, _vircon32_btn_read_up
    MOV   R2, R1
    IEQ   R2, 3
    JT    R2, _vircon32_btn_read_down
    MOV   R2, R1
    IEQ   R2, 4
    JT    R2, _vircon32_btn_read_start
    MOV   R2, R1
    IEQ   R2, 5
    JT    R2, _vircon32_btn_read_a
    MOV   R2, R1
    IEQ   R2, 6
    JT    R2, _vircon32_btn_read_b
    MOV   R2, R1
    IEQ   R2, 7
    JT    R2, _vircon32_btn_read_x
    MOV   R2, R1
    IEQ   R2, 8
    JT    R2, _vircon32_btn_read_y
    MOV   R2, R1
    IEQ   R2, 9
    JT    R2, _vircon32_btn_read_l
    MOV   R2, R1
    IEQ   R2, 10
    JT    R2, _vircon32_btn_read_r

    JMP   _vircon32_btn_invalid

_vircon32_btn_read_left:
    IN    R2, INP_GamepadLeft
    JMP   _vircon32_btn_eval
_vircon32_btn_read_right:
    IN    R2, INP_GamepadRight
    JMP   _vircon32_btn_eval
_vircon32_btn_read_up:
    IN    R2, INP_GamepadUp
    JMP   _vircon32_btn_eval
_vircon32_btn_read_down:
    IN    R2, INP_GamepadDown
    JMP   _vircon32_btn_eval
_vircon32_btn_read_start:
    IN    R2, INP_GamepadButtonStart
    JMP   _vircon32_btn_eval
_vircon32_btn_read_a:
    IN    R2, INP_GamepadButtonA
    JMP   _vircon32_btn_eval
_vircon32_btn_read_b:
    IN    R2, INP_GamepadButtonB
    JMP   _vircon32_btn_eval
_vircon32_btn_read_x:
    IN    R2, INP_GamepadButtonX
    JMP   _vircon32_btn_eval
_vircon32_btn_read_y:
    IN    R2, INP_GamepadButtonY
    JMP   _vircon32_btn_eval
_vircon32_btn_read_l:
    IN    R2, INP_GamepadButtonL
    JMP   _vircon32_btn_eval
_vircon32_btn_read_r:
    IN    R2, INP_GamepadButtonR

_vircon32_btn_eval:
    ;; Vircon32 returns >0 for pressed, <=0 for not pressed
    IGE   R2, 1
    JT    R2, _vircon32_btn_true

_vircon32_btn_false:
_vircon32_btn_invalid:
    MOV   R0, BOXED_FALSE
    JMP   _vircon32_btn_end

_vircon32_btn_true:
    MOV   R0, BOXED_TRUE

_vircon32_btn_end:
    MOV   SP, BP
    POP   BP
    RET

;; ============================================================================
;; __builtin_vircon32_btnp: Check if button was pressed THIS frame (edge)
;; ============================================================================
;; Stack layout relative to BP:
;; [BP+2]: button_id (0-10)
;; [BP+3]: player (gamepad index 0-3 as float, or BOXED_NIL for current)
;;
;; Uses VIRCON32_BTN_PREV_STATE -- a fixed, compiler-reserved 44-word RAM
;; range (see the big comment at the top of this file) -- to track state
;; from the previous frame. Returns true only on the frame transition from
;; NOT pressed to pressed.
;;
;; Returns BOXED_TRUE or BOXED_FALSE in R0
;;
;; NOTE: same 2-operand/destructive-compare constraint as __builtin_vircon32_btn
;; above -- button_id lives in R1, player lives in R4, and every compare goes
;; through a disposable R2/R3/R7 copy so R1/R4 survive to be used afterward
;; as the (player * 11 + button_id) word index into VIRCON32_BTN_PREV_STATE.
;;
;; The player index is also clamped to 0-3 before it's used as an array
;; index -- an out-of-range player (e.g. a caller passing a bad explicit
;; value) would otherwise compute an address outside the 44-word prev-state
;; table and corrupt adjacent heap memory. Adjust/remove this clamp if
;; you'd rather treat an out-of-range player as an error some other way.
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

__builtin_vircon32_btnp:
    PUSH  BP
    MOV   BP, SP

    ;; --- 1. Get button_id and validate range (0-10) ---
    MOV   R1, [BP+2]
    CFI   R1

    ;; Validate: 0 <= button_id <= 10   (R1 preserved via R2/R3 copies)
    MOV   R2, R1
    ILT   R2, 0
    MOV   R3, R1
    IGT   R3, 10
    OR    R2, R3
    JT    R2, _vircon32_btnp_invalid

    ;; --- 2. Handle player parameter ---
    MOV   R2, [BP+3]
    MOV   R3, R2
    IEQ   R3, BOXED_NIL
    JT    R3, _vircon32_btnp_use_current_gamepad

    ;; Player specified - convert to int, save in R4, and set gamepad
    CFI   R2
    MOV   R4, R2            ; Save player index in R4
    PUSH  R1
    MOV   R1, R2
    CALL  __v32io_select
    POP   R1
    JMP   _vircon32_btnp_clamp_player

_vircon32_btnp_use_current_gamepad:
    ;; Use current gamepad - which one is selected. Not read from
    ;; INP_SelectedGamepad: the emulator returns garbage for that port
    ;; (V32GamepadController::ReadPort falls through to the per-gamepad
    ;; ports), so v32io.s keeps the last selection in V32IO_GAMEPAD.
    MOV   R4, [V32IO_GAMEPAD]

_vircon32_btnp_clamp_player:
    ;; Clamp R4 to 0-3 so the prev-state index below can never run off
    ;; the end of the 44-word table.
    MOV   R2, R4
    ILT   R2, 0
    JT    R2, _vircon32_btnp_player_low
    MOV   R2, R4
    IGT   R2, 3
    JT    R2, _vircon32_btnp_player_high
    JMP   _vircon32_btnp_read_current

_vircon32_btnp_player_low:
    MOV   R4, 0
    JMP   _vircon32_btnp_read_current

_vircon32_btnp_player_high:
    MOV   R4, 3

_vircon32_btnp_read_current:
    ;; R1 = button_id, R4 = player index

    ;; --- 3. Read current button state ---
    MOV   R2, R1
    IEQ   R2, 0
    JT    R2, _vircon32_btnp_read_current_left
    MOV   R2, R1
    IEQ   R2, 1
    JT    R2, _vircon32_btnp_read_current_right
    MOV   R2, R1
    IEQ   R2, 2
    JT    R2, _vircon32_btnp_read_current_up
    MOV   R2, R1
    IEQ   R2, 3
    JT    R2, _vircon32_btnp_read_current_down
    MOV   R2, R1
    IEQ   R2, 4
    JT    R2, _vircon32_btnp_read_current_start
    MOV   R2, R1
    IEQ   R2, 5
    JT    R2, _vircon32_btnp_read_current_a
    MOV   R2, R1
    IEQ   R2, 6
    JT    R2, _vircon32_btnp_read_current_b
    MOV   R2, R1
    IEQ   R2, 7
    JT    R2, _vircon32_btnp_read_current_x
    MOV   R2, R1
    IEQ   R2, 8
    JT    R2, _vircon32_btnp_read_current_y
    MOV   R2, R1
    IEQ   R2, 9
    JT    R2, _vircon32_btnp_read_current_l
    MOV   R2, R1
    IEQ   R2, 10
    JT    R2, _vircon32_btnp_read_current_r

    JMP   _vircon32_btnp_invalid

_vircon32_btnp_read_current_left:
    IN    R2, INP_GamepadLeft
    JMP   _vircon32_btnp_got_current_state
_vircon32_btnp_read_current_right:
    IN    R2, INP_GamepadRight
    JMP   _vircon32_btnp_got_current_state
_vircon32_btnp_read_current_up:
    IN    R2, INP_GamepadUp
    JMP   _vircon32_btnp_got_current_state
_vircon32_btnp_read_current_down:
    IN    R2, INP_GamepadDown
    JMP   _vircon32_btnp_got_current_state
_vircon32_btnp_read_current_start:
    IN    R2, INP_GamepadButtonStart
    JMP   _vircon32_btnp_got_current_state
_vircon32_btnp_read_current_a:
    IN    R2, INP_GamepadButtonA
    JMP   _vircon32_btnp_got_current_state
_vircon32_btnp_read_current_b:
    IN    R2, INP_GamepadButtonB
    JMP   _vircon32_btnp_got_current_state
_vircon32_btnp_read_current_x:
    IN    R2, INP_GamepadButtonX
    JMP   _vircon32_btnp_got_current_state
_vircon32_btnp_read_current_y:
    IN    R2, INP_GamepadButtonY
    JMP   _vircon32_btnp_got_current_state
_vircon32_btnp_read_current_l:
    IN    R2, INP_GamepadButtonL
    JMP   _vircon32_btnp_got_current_state
_vircon32_btnp_read_current_r:
    IN    R2, INP_GamepadButtonR

_vircon32_btnp_got_current_state:
    ;; R2 = current state (>0 for pressed, <=0 for released)
    ;; R1 = button_id, R4 = player index

    ;; Check if currently pressed
    ILE   R2, 0
    JT    R2, _vircon32_btnp_not_pressed

    ;; Button IS currently pressed - check if it was NOT pressed last frame
    ;; Calculate word index: player * 11 + button_id (one word per entry --
    ;; VIRCON32_BTN_PREV_STATE is a fixed compile-time RAM address, not a
    ;; byte offset, so no *4 here despite each entry being a 4-byte float.
    ;; [Rd+N] addressing throughout this VM's runtime -- see e.g. table
    ;; array/hash access in runtime.s -- already steps by whole words per
    ;; unit of N.)
    MOV   R3, R4
    IMUL  R3, 11           ; player * 11
    IADD  R3, R1           ; + button_id

    ;; Load previous state from memory
    MOV   R5, VIRCON32_BTN_PREV_STATE
    IADD  R5, R3           ; Address of this button's previous state
    MOV   R6, [R5]         ; Load previous state (0.0 or 1.0)

    ;; If previous state was 0.0 (not pressed), this is a new press
    MOV   R7, R6
    FEQ   R7, 0.0
    JT    R7, _vircon32_btnp_edge_detected

    ;; Previous state was 1.0 (pressed) - not an edge
    JMP   _vircon32_btnp_no_edge

_vircon32_btnp_not_pressed:
    ;; Button is NOT currently pressed
    ;; Calculate word index (see note above -- no *4)
    MOV   R3, R4
    IMUL  R3, 11
    IADD  R3, R1

    ;; Update state to 0.0 (not pressed)
    MOV   R5, VIRCON32_BTN_PREV_STATE
    IADD  R5, R3
    MOV   R6, 0.0
    MOV   [R5], R6

    MOV   R0, BOXED_FALSE
    JMP   _vircon32_btnp_end

_vircon32_btnp_edge_detected:
    ;; New press detected - update state to 1.0 and return true
    MOV   R3, R4
    IMUL  R3, 11
    IADD  R3, R1

    MOV   R5, VIRCON32_BTN_PREV_STATE
    IADD  R5, R3
    MOV   R6, 1.0
    MOV   [R5], R6

    MOV   R0, BOXED_TRUE
    JMP   _vircon32_btnp_end

_vircon32_btnp_no_edge:
    ;; Button was already pressed - update state (stay at 1.0) and return false
    MOV   R3, R4
    IMUL  R3, 11
    IADD  R3, R1

    MOV   R5, VIRCON32_BTN_PREV_STATE
    IADD  R5, R3
    MOV   R6, 1.0
    MOV   [R5], R6

    MOV   R0, BOXED_FALSE
    JMP   _vircon32_btnp_end

_vircon32_btnp_invalid:
    MOV   R0, BOXED_FALSE

_vircon32_btnp_end:
    MOV   SP, BP
    POP   BP
    RET

;; ============================================================================
;; __builtin_vircon32_play: play a sound on a channel
;; ============================================================================
;; Stack layout relative to BP:
;; [BP+2]: sound      (Lua float resource id, or BOXED_NIL -> nothing to play)
;; [BP+3]: channel    (Lua float 0-15,        or BOXED_NIL -> 0)
;; [BP+4]: chanloop   (any Lua value,         or BOXED_NIL -> false)
;; [BP+5]: chanvol    (Lua float,             or BOXED_NIL -> 1.0)
;; [BP+6]: startindex (Lua float sample index, or BOXED_NIL -> no seek)
;;
;; Returns: R0 = the channel actually used, as a Lua float
;;
;; The compiler-side emitter (emit_vircon32_play_intrinsic in v32lua.c) only
;; calls this when at least one argument is NOT known at compile time. A call
;; whose arguments are all literals -- including a bare --#sound name, which
;; the compiler folds to its resource id -- is emitted as a straight-line OUT
;; sequence instead and never reaches this routine. Both paths emit the SAME
;; port order, and that order is not arbitrary:
;;
;;   1. SPU_SelectedChannel        -- every per-channel port acts on it
;;   2. SPUCommand_StopSelectedChannel
;;   3. SPU_ChannelAssignedSound
;;   4. SPU_ChannelVolume
;;   5. SPUCommand_PlaySelectedChannel
;;   6. SPU_ChannelLoopEnabled     <-- AFTER the play command
;;   7. SPU_ChannelPosition        <-- AFTER the play command
;;
;; Three console behaviours force that shape. All three are silent when you
;; get them wrong -- no error, no port-write rejection, just the wrong sound:
;;
;; A. A SOUND CANNOT BE ASSIGNED TO A BUSY CHANNEL.
;;    WriteSPUChannelAssignedSound() ignores the write outright unless the
;;    channel is Stopped ("sounds can only be assigned to a non playing
;;    channel"). Without the stop at step 2, calling play() with a new sound
;;    on a channel that is still sounding replays the OLD sound. Stopping an
;;    already-idle channel costs nothing.
;;
;; B. THE PLAY COMMAND OVERWRITES THE CHANNEL'S LOOP FLAG.
;;    PlayChannel(), for a Stopped or already-Playing channel, does:
;;        TargetChannel.LoopEnabled = ChannelSound->PlayWithLoop;
;;        TargetChannel.Position    = 0;
;;    so SPU_ChannelLoopEnabled written BEFORE the command is thrown away and
;;    replaced by the SOUND's own PlayWithLoop -- which is false unless
;;    something set SPU_SoundPlayWithLoop on that sound. That is why loop is
;;    written at step 6: by then the channel is Playing and the value sticks.
;;    It is written even when it is 0, because step 5 has just replaced it
;;    with the sound's flag and "no loop argument" must mean no loop.
;;
;; C. THE PLAY COMMAND REWINDS THE CHANNEL.
;;    Same two lines: Position = 0. A seek written before the command is
;;    discarded, so the optional startindex is applied at step 7.
;;
;;    (For a PAUSED channel PlayChannel() takes neither branch -- it just
;;    sets State = Playing -- which is what makes resume() work. So on a
;;    resume neither the loop flag nor the position is disturbed.)
;;
;; SPU_ChannelPosition is an INTEGER port: a sample index, clamped by the
;; console to 0..length-1. It takes CFI like the sound and channel ids, NOT
;; a raw Lua float. SPU_ChannelVolume and SPU_ChannelSpeed are the genuine
;; float ports here.
;;
;; Register use follows __builtin_vircon32_spr/btn/btnp: R1-R3 are used
;; freely without saving, since the emitter frees its registers before the
;; CALL. Comparisons are 2-operand and destructive, so R1 (the channel) is
;; never compared directly -- only disposable copies in R2/R3 are.
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

__builtin_vircon32_play:
    PUSH  BP
    MOV   BP, SP

    ;; --- 1. Resolve the channel: nil -> 0, otherwise clamp to 0-15 ---
    MOV   R1, [BP+3]
    MOV   R2, R1
    IEQ   R2, BOXED_NIL
    JT    R2, _vircon32_play_chan_zero

    CFI   R1                      ; Lua float -> hardware integer
    MOV   R2, R1
    ILT   R2, 0
    JT    R2, _vircon32_play_chan_zero
    MOV   R2, R1
    IGT   R2, 15
    JF    R2, _vircon32_play_chan_ready
    MOV   R1, 15                  ; clamp high
    JMP   _vircon32_play_chan_ready

_vircon32_play_chan_zero:
    MOV   R1, 0                   ; nil or negative -> channel 0

_vircon32_play_chan_ready:
    OUT   SPU_SelectedChannel, R1

    ;; --- 2. Fetch the sound; a nil sound leaves the channel alone ---
    MOV   R2, [BP+2]
    MOV   R3, R2
    IEQ   R3, BOXED_NIL
    JT    R3, _vircon32_play_done

    ;; --- 3. Stop, THEN assign (see note A above) ---
    OUT   SPU_Command, SPUCommand_StopSelectedChannel
    CFI   R2
    OUT   SPU_ChannelAssignedSound, R2

    ;; --- 3b. Track channel ownership: claim R1 for music, release it from
    ;; sfx if sfx had it. See emit_vircon32_claim_channel_static() in
    ;; v32lua.c (intrinsics_vircon32_sound.c) for the mirror-image
    ;; compile-time version of this, used by the static-fold path this
    ;; routine's dynamic path complements. R1 (channel) must survive this;
    ;; R2 held the sound value, already OUT'd above and not needed again
    ;; until step 4 re-fetches it from the stack, so R2/R3 are free scratch
    ;; here. VIRCON32_MUSIC_CHANNEL_MASK/VIRCON32_SFX_CHANNEL_MASK are new
    ;; compiler-reserved RAM words -- see the header comment block at the
    ;; top of this file for the v32lua.c-side additions they require.
    MOV   R2, 1
    SHL   R2, R1                        ; R2 = 1 << channel
    MOV   R3, [VIRCON32_MUSIC_CHANNEL_MASK]
    OR    R3, R2
    MOV   [VIRCON32_MUSIC_CHANNEL_MASK], R3

    MOV   R3, R2
    NOT   R3                            ; R3 = ~(1 << channel)
    MOV   R2, [VIRCON32_SFX_CHANNEL_MASK]
    AND   R2, R3
    MOV   [VIRCON32_SFX_CHANNEL_MASK], R2

    ;; --- 4. Channel volume: nil -> 1.0 (true float port, no cast) ---
    MOV   R2, [BP+5]
    MOV   R3, R2
    IEQ   R3, BOXED_NIL
    JF    R3, _vircon32_play_vol_ready
    MOV   R2, 1.0

_vircon32_play_vol_ready:
    OUT   SPU_ChannelVolume, R2

    ;; --- 5. Start playback ---
    OUT   SPU_Command, SPUCommand_PlaySelectedChannel

    ;; --- 6. Loop flag, AFTER the play command (see note B above) ---
    ;; Lua truthiness: only nil and false are falsy; every number, 0
    ;; included, is truthy.
    MOV   R2, [BP+4]
    MOV   R3, R2
    IEQ   R3, BOXED_NIL
    JT    R3, _vircon32_play_loop_off
    MOV   R3, R2
    IEQ   R3, BOXED_FALSE
    JT    R3, _vircon32_play_loop_off

    OUT   SPU_ChannelLoopEnabled, 1
    JMP   _vircon32_play_seek

_vircon32_play_loop_off:
    OUT   SPU_ChannelLoopEnabled, 0

    ;; --- 7. Optional seek, AFTER the play command (see note C above) ---
_vircon32_play_seek:
    MOV   R2, [BP+6]
    MOV   R3, R2
    IEQ   R3, BOXED_NIL
    JT    R3, _vircon32_play_done
    CFI   R2                      ; integer sample index, not a float
    OUT   SPU_ChannelPosition, R2

_vircon32_play_done:
    ;; Return the channel actually used, as a Lua number, so callers can
    ;; write  local ch = play(MUSIC)  and later  stop(ch).
    MOV   R0, R1
    CIF   R0

    MOV   SP, BP
    POP   BP
    RET

;; ============================================================================
;; __builtin_vircon32_chanselect: resolve stop()/pause()/resume()'s CHANNEL
;; ============================================================================
;; Stack layout relative to BP:
;; [BP+2]: channel (Lua float 0-15, or BOXED_NIL -> apply to all channels)
;;
;; Returns:
;;   R0 = 1   a channel was named: it has been nil-checked, CFI-ed, clamped
;;            to 0-15 and written to SPU_SelectedChannel. The caller
;;            follows up with its per-channel command.
;;   R0 = 0   the channel was nil: nothing was written. The caller follows
;;            up with its all-channels command.
;;
;; This routine resolves only the CHANNEL half of stop()/pause()/resume();
;; the emitter's dynamic path calls it and then branches on R0. The command
;; half is a compile-time constant of the call site, and SPUCommand_*
;; labels are valid ONLY as operands of OUT -- they cannot be moved into a
;; register or pushed on the stack. (The old __builtin_vircon32_chancmd
;; received the two commands as pushed stack words, which forced the
;; compiler to emit "MOV R0, SPUCommand_..." -- not a real instruction --
;; so that routine was removed and the commands moved to the call site:)
;;
;;   CALL __builtin_vircon32_chanselect
;;   JT   R0, <selected>
;;   OUT  SPU_Command, SPUCommand_<AllChannels>       ; nil case
;;   JMP  <done>
;; <selected>:
;;   OUT  SPU_Command, SPUCommand_<SelectedChannel>
;; <done>:
;;
;; The command pairs, chosen by the emitter's table:
;;   stop(ch)    StopSelectedChannel     stop()    StopAllChannels
;;   pause(ch)   PauseSelectedChannel    pause()   PauseAllChannels
;;   resume(ch)  PlaySelectedChannel     resume()  ResumeAllChannels
;;
;; resume(ch) uses Play rather than a "resume selected channel" command
;; because the console has no such command. PlayChannel() leaves a PAUSED
;; channel's position and loop flag untouched and simply sets it Playing,
;; so on a paused channel Play IS the per-channel resume. (ResumeAllChannels
;; is literally a loop calling PlayChannel on every PAUSED channel and
;; skipping the rest.)
;;
;; But Play is only a resume for a PAUSED channel: on a STOPPED channel it
;; rewinds to 0 and restarts, and on a PLAYING one it retriggers from 0.
;; So the emitter (spu_emit_selected_channel_cmd in intrinsics/spu.c)
;; guards resume(ch)'s per-channel command with IN SPU_ChannelState == 0x41
;; (Paused) and skips it otherwise; stop(ch) and pause(ch) are unguarded.
;; The guard is emitted inline at the <selected> label above, not here.
;; A "resume" that restarts from the beginning therefore no longer happens
;; on a stopped channel; if a sound restarts when you did not expect it,
;; the usual cause is a loop flag lost on a sound that ran to its end; see
;; note B on __builtin_vircon32_play above.
;;
;; The BOXED_NIL test happens on the raw boxed value, BEFORE the CFI --
;; once converted, the tag bits are gone and nil is indistinguishable
;; from 0.0.
;;
;; Register use follows the other __builtin_vircon32_* routines: R1-R2
;; are used freely without saving, since the emitter frees its registers
;; before the CALL. The channel lives in R1 and is only ever compared
;; via a throwaway copy in R2, because IEQ/ILT/IGT are destructive.
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

;; ============================================================================
;; __builtin_vircon32_chanselect
;; [BP+2]: channel (Lua float 0-15, or BOXED_NIL -> all channels)
;; Returns: R0 = 1 with SPU_SelectedChannel already written (clamped 0-15),
;;          R0 = 0 when the channel was nil (caller issues its
;;          all-channels command itself -- SPUCommand_* labels are only
;;          valid in OUT operands, so the command cannot travel through
;;          a register or the stack).
;; ============================================================================
__builtin_vircon32_chanselect:
    PUSH  BP
    MOV   BP, SP
    MOV   R1, [BP+2]
    MOV   R2, R1
    IEQ   R2, BOXED_NIL
    JT    R2, _vircon32_chanselect_nil
    CFI   R1
    MOV   R2, R1
    ILT   R2, 0
    JT    R2, _vircon32_chanselect_low
    MOV   R2, R1
    IGT   R2, 15
    JT    R2, _vircon32_chanselect_high
    JMP   _vircon32_chanselect_out
_vircon32_chanselect_low:
    MOV   R1, 0
    JMP   _vircon32_chanselect_out
_vircon32_chanselect_high:
    MOV   R1, 15
_vircon32_chanselect_out:
    OUT   SPU_SelectedChannel, R1
    MOV   R0, 1
    JMP   _vircon32_chanselect_done
_vircon32_chanselect_nil:
    MOV   R0, 0
_vircon32_chanselect_done:
    MOV   SP, BP
    POP   BP
    RET

;; ============================================================================
;; __builtin_vircon32_sfx_play: fire a transient sound effect
;; ============================================================================
;; Stack layout relative to BP:
;; [BP+2]: sound   (Lua float resource id, or BOXED_NIL -> nothing to play)
;; [BP+3]: channel (Lua float 0-15, or BOXED_NIL -> allocate one)
;; [BP+4]: volume  (Lua float,      or BOXED_NIL -> 1.0)
;; [BP+5]: speed   (Lua float,      or BOXED_NIL -> 1.0)
;;
;; Returns: R0 = the channel actually used, as a Lua float
;;
;; Port order is the same as __builtin_vircon32_play and for the same three
;; reasons -- stop before assigning (a sound only assigns to a stopped
;; channel), and clear the loop flag AFTER the play command (which overwrites
;; it from the sound's own PlayWithLoop). See the notes on that routine.
;;
;; CHANNEL ALLOCATION
;; ------------------
;; With no channel given, the next one is taken from VIRCON32_SFX_CURSOR, a
;; single compiler-reserved RAM word cycling over channels 1-15. Channel 0 is
;; never handed out, so music.play() on the default channel is never cut off
;; by a sound effect.
;;
;; The cursor is advanced unconditionally rather than searching for a channel
;; that is actually idle. Searching would cost up to 15 IN + compare on the
;; hot path -- sfx.play() runs on every jump and footstep -- to protect
;; against a case that only arises when 15 effects overlap, at which point
;; the oldest is the right one to lose anyway.
;;
;; The cursor holds a plain hardware integer, not a Lua float: nothing but
;; this routine ever reads it. generate_global_setup() initialises it to 1.
;;
;; Register use follows the other __builtin_vircon32_* routines: R1-R3 used
;; freely without saving, since the emitter frees its registers before the
;; CALL. Comparisons are 2-operand and destructive, so R1 (the channel) is
;; only ever compared through a throwaway copy.
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

__builtin_vircon32_sfx_play:
    PUSH  BP
    MOV   BP, SP

    ;; --- 1. Resolve the channel ---
    MOV   R1, [BP+3]
    MOV   R2, R1
    IEQ   R2, BOXED_NIL
    JT    R2, _vircon32_sfx_auto_channel

    ;; Explicit channel: cast and clamp to 0-15
    CFI   R1
    MOV   R2, R1
    ILT   R2, 0
    JT    R2, _vircon32_sfx_clamp_low
    MOV   R2, R1
    IGT   R2, 15
    JF    R2, _vircon32_sfx_channel_ready
    MOV   R1, 15
    JMP   _vircon32_sfx_channel_ready

_vircon32_sfx_clamp_low:
    MOV   R1, 0
    JMP   _vircon32_sfx_channel_ready

_vircon32_sfx_auto_channel:
    ;; Take the cursor, then advance it with wrap 1 -> 15 -> 1
    MOV   R1, [VIRCON32_SFX_CURSOR]

    MOV   R2, R1
    IADD  R2, 1
    MOV   R3, R2
;#if SYNTH
    ;; (1 -> 3 -> 1 with --#tone: V32SYNTH keeps channels 4..15)
    IGT   R3, 3
;#else
    IGT   R3, 15
;#endif
    JF    R3, _vircon32_sfx_store_cursor
    MOV   R2, 1

_vircon32_sfx_store_cursor:
    MOV   [VIRCON32_SFX_CURSOR], R2

_vircon32_sfx_channel_ready:
    OUT   SPU_SelectedChannel, R1

    ;; --- 2. Fetch the sound; a nil sound leaves the channel alone ---
    MOV   R2, [BP+2]
    MOV   R3, R2
    IEQ   R3, BOXED_NIL
    JT    R3, _vircon32_sfx_done

    ;; --- 3. Stop, THEN assign ---
    OUT   SPU_Command, SPUCommand_StopSelectedChannel
    CFI   R2
    OUT   SPU_ChannelAssignedSound, R2

    ;; --- 3b. Track channel ownership: claim R1 for sfx, release it from
    ;; music if music had it. Mirror image of the block in
    ;; __builtin_vircon32_play above -- see the notes there. R1 (channel)
    ;; must survive this; R2/R3 are free scratch (R2's sound value was
    ;; already OUT'd above, and gets re-fetched from the stack at step 4).
    MOV   R2, 1
    SHL   R2, R1                        ; R2 = 1 << channel
    MOV   R3, [VIRCON32_SFX_CHANNEL_MASK]
    OR    R3, R2
    MOV   [VIRCON32_SFX_CHANNEL_MASK], R3

    MOV   R3, R2
    NOT   R3                            ; R3 = ~(1 << channel)
    MOV   R2, [VIRCON32_MUSIC_CHANNEL_MASK]
    AND   R2, R3
    MOV   [VIRCON32_MUSIC_CHANNEL_MASK], R2

    ;; --- 4. Volume: nil -> 1.0 (true float port, no cast) ---
    MOV   R2, [BP+4]
    MOV   R3, R2
    IEQ   R3, BOXED_NIL
    JF    R3, _vircon32_sfx_volume_ready
    MOV   R2, 1.0

_vircon32_sfx_volume_ready:
    OUT   SPU_ChannelVolume, R2

    ;; --- 5. Speed / pitch: nil -> 1.0 (float port, console clamps 0-128) ---
    MOV   R2, [BP+5]
    MOV   R3, R2
    IEQ   R3, BOXED_NIL
    JF    R3, _vircon32_sfx_speed_ready
    MOV   R2, 1.0

_vircon32_sfx_speed_ready:
    OUT   SPU_ChannelSpeed, R2

    ;; --- 6. Start, then clear the loop flag the command just set ---
    OUT   SPU_Command, SPUCommand_PlaySelectedChannel
    OUT   SPU_ChannelLoopEnabled, 0

_vircon32_sfx_done:
    ;; Return the channel used, as a Lua number, so the caller can hold on to
    ;; it (local ch = sfx.play(ENGINE) ... sfx.stop(ch)).
    MOV   R0, R1
    CIF   R0

    MOV   SP, BP
    POP   BP
    RET

;; ============================================================================
;; __builtin_vircon32_sfx_stop_all: stop channels 1-15, leaving 0 alone
;; ============================================================================
;; Takes no arguments. Returns R0 = BOXED_NIL.
;;
;; This is what bare sfx.stop() compiles to. It deliberately does NOT use
;; SPUCommand_StopAllChannels: that would stop channel 0 as well and cut the
;; music, which is the one thing a caller asking to silence sound EFFECTS
;; does not mean.
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

__builtin_vircon32_sfx_stop_all:
    PUSH  BP
    MOV   BP, SP

    MOV   R1, 1

_vircon32_sfx_stop_loop:
    OUT   SPU_SelectedChannel, R1
    OUT   SPU_Command, SPUCommand_StopSelectedChannel

    IADD  R1, 1
    MOV   R2, R1
    IGT   R2, 15
    JF    R2, _vircon32_sfx_stop_loop

    MOV   R0, BOXED_NIL

    MOV   SP, BP
    POP   BP
    RET

;; ============================================================================
;; __builtin_vircon32_volume: set one channel's volume, or the true global
;; volume when the channel is -1
;; ============================================================================
;; Stack layout relative to BP:
;; [BP+2]: volume  (Lua float, or BOXED_NIL -> 1.0 default)
;; [BP+3]: channel (Lua float; -1 -> SPU_GlobalVolume, else clamped 0-15)
;;
;; Returns: R0 = BOXED_NIL
;;
;; Backs music.volume(VOL, CHANNEL)/sfx.volume(VOL, CHANNEL) when CHANNEL
;; was written explicitly at the call site (as opposed to omitted, which
;; goes to __builtin_vircon32_volume_mask instead -- see that routine).
;; The compiler-side emitter (emit_vircon32_volume_intrinsic in v32lua.c,
;; file intrinsics_vircon32_sound.c) only reaches THIS routine when the
;; volume and/or the channel value isn't known at compile time; an
;; all-literal call folds to a straight-line OUT sequence instead.
;;
;; CHANNEL is guaranteed by the emitter to be a real (non-nil) expression
;; here -- "no channel argument at all" is a different call site entirely.
;; The BOXED_NIL check on volume is kept anyway as a cheap defensive
;; default, same as every other optional numeric argument in this file.
;;
;; SPU_ChannelVolume (per-channel, clamped 0-8 by the console) and
;; SPU_GlobalVolume (clamped 0-2) are both genuine float ports -- the Lua
;; volume value is used directly, no CFI. The channel argument, when it
;; isn't -1, takes the same clamp-to-0-15 treatment as every other
;; per-channel routine in this file (see __builtin_vircon32_play/_chancmd/
;; _sfx_play above).
;;
;; Register use follows the other __builtin_vircon32_* routines: R1-R3 used
;; freely without saving, since the emitter frees its registers before the
;; CALL. R1 holds the resolved volume and is never itself compared -- only
;; the disposable copies in R2/R3 are, since IEQ/ILT/IGT are destructive.
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

__builtin_vircon32_volume:
    PUSH  BP
    MOV   BP, SP

    ;; --- 1. Resolve the volume: nil -> 1.0 ---
    MOV   R1, [BP+2]
    MOV   R2, R1
    IEQ   R2, BOXED_NIL
    JF    R2, _vircon32_volume_val_ready
    MOV   R1, 1.0

_vircon32_volume_val_ready:
    ;; --- 2. Channel == -1 -> global volume; otherwise clamp and select ---
    MOV   R2, [BP+3]
    CFI   R2                      ; Lua float -> hardware integer
    MOV   R3, R2
    IEQ   R3, -1
    JT    R3, _vircon32_volume_global

    MOV   R3, R2
    ILT   R3, 0
    JT    R3, _vircon32_volume_chan_low
    MOV   R3, R2
    IGT   R3, 15
    JF    R3, _vircon32_volume_chan_ready
    MOV   R2, 15                  ; clamp high
    JMP   _vircon32_volume_chan_ready

_vircon32_volume_chan_low:
    MOV   R2, 0                   ; clamp low

_vircon32_volume_chan_ready:
    OUT   SPU_SelectedChannel, R2
    OUT   SPU_ChannelVolume, R1
    JMP   _vircon32_volume_done

_vircon32_volume_global:
    OUT   SPU_GlobalVolume, R1

_vircon32_volume_done:
    MOV   R0, BOXED_NIL

    MOV   SP, BP
    POP   BP
    RET

;; ============================================================================
;; __builtin_vircon32_volume_mask: apply a volume to every channel a
;; namespace's channel-ownership mask currently marks as claimed
;; ============================================================================
;; Stack layout relative to BP:
;; [BP+2]: volume    (Lua float, or BOXED_NIL -> 1.0 default)
;; [BP+3]: mask_addr (raw hardware integer -- the RAM address of either
;;                    VIRCON32_MUSIC_CHANNEL_MASK or VIRCON32_SFX_CHANNEL_MASK,
;;                    pushed by the compiler as a literal, NOT a Lua value)
;;
;; Returns: R0 = BOXED_NIL
;;
;; Backs music.volume(VOL)/sfx.volume(VOL) called with NO channel argument
;; at all. The mask is a 16-bit-relevant bitmask, bit N set meaning channel
;; N was last assigned a sound by THIS namespace's .play() (see
;; emit_vircon32_claim_channel_static() in v32lua.c, and the matching
;; inline claim/release block in __builtin_vircon32_play/_sfx_play above,
;; for how the mask gets populated). Every set bit's channel gets its
;; SPU_ChannelVolume written; an empty mask (nothing has played on this
;; namespace yet) makes this a no-op, which is the correct behaviour --
;; there is nothing to apply the volume to.
;;
;; This intentionally does NOT touch SPU_GlobalVolume. Reaching the true
;; global port is music.volume(VOL, -1)/sfx.volume(VOL, -1), handled by
;; __builtin_vircon32_volume above instead.
;;
;; Register use: R1 = resolved volume (kept live, never compared directly).
;; R2 = mask address, then free once the mask value is loaded into R3
;; (kept live for the whole loop). R4 = channel counter 0-15 (kept live).
;; R5/R6/R7 are throwaway per-iteration scratch.
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

__builtin_vircon32_volume_mask:
    PUSH  BP
    MOV   BP, SP

    ;; --- 1. Resolve the volume: nil -> 1.0 ---
    MOV   R1, [BP+2]
    MOV   R2, R1
    IEQ   R2, BOXED_NIL
    JF    R2, _vircon32_volmask_val_ready
    MOV   R1, 1.0

_vircon32_volmask_val_ready:
    ;; --- 2. Load this namespace's channel-ownership mask ---
    MOV   R2, [BP+3]              ; mask RAM address (raw hardware int)
    MOV   R3, [R2]                ; mask value: bit N set = channel N is ours

    ;; --- 3. For each set bit 0-15, select that channel and set its volume ---
    MOV   R4, 0                   ; channel counter

_vircon32_volmask_loop:
    MOV   R5, R4
    IGE   R5, 16
    JT    R5, _vircon32_volmask_done

    MOV   R6, 1
    SHL   R6, R4                  ; R6 = 1 << channel
    MOV   R7, R3
    AND   R7, R6
    JF    R7, _vircon32_volmask_next   ; bit clear -> not ours, skip

    OUT   SPU_SelectedChannel, R4
    OUT   SPU_ChannelVolume, R1

_vircon32_volmask_next:
    IADD  R4, 1
    JMP   _vircon32_volmask_loop

_vircon32_volmask_done:
    MOV   R0, BOXED_NIL

    MOV   SP, BP
    POP   BP
    RET

; ============================================================================
; __builtin_vircon32_memcard_get_title: read the memcard's title block back
; as a Lua TABLE -- the no-argument memcard.title() form
; ============================================================================
; Takes NO arguments.
;
; Returns: R0 = a fresh table whose elements 1..20 are ALL
; VIRCON32_MEMCARD_TITLE_DISPLAY_WORDS (20) title words, in order --
; element i is the word at VIRCON32_MEMCARD_BASE + (i-1), i.e. memcard
; position -24 + (i-1).
;
; THE TITLE BLOCK IS AN ID FIELD, NOT DISPLAY TEXT: this is a FIXED-WIDTH
; transaction. All 20 words are read, verbatim, every call -- no early
; exit at a zero word, no conversion loss. Each element is its word CIF'd:
; CIF reads the register's content as an INTEGER and yields that value as
; a Lua number, so 'M' (raw bits 0x0000004D) becomes the number 77, and a
; zero pad word becomes 0. A plain number every time, whatever the bits
; resemble -- CIF never consults the NaN-box tags, so a word whose bits
; happen to look like a string/boolean/nil encoding still comes back as a
; number. (Words >= 0x80000000 come back negative: 32-bit signed.)
;
; WHY A TABLE AND NOT A STRING: this VM's strings are NUL-terminated and
; every string operation (string.len, ==, .., print, string.sub) scans to
; the first zero word -- a string return made all words after the first
; zero invisible, so two IDs differing only there were indistinguishable.
; A table has no such blind spot: zero words are visible element 0s, and
; words past them are ordinary comparable elements. It also restores the
; readable-char-code property the raw-words writer change took away from
; memcard.load(-24): element 1 for a title starting 'M' is 77.
;
; == ON TABLES IS IDENTITY in this VM (only strings compare by content):
; two reads of the same title are different table objects and never ==
; each other. ID checks are an element-wise loop in Lua -- see the
; title/ID unit test for the pattern.
;
; NO NIL-OOM PATH: __builtin_table_new and __builtin_table_set both halt
; through __oom_handler on heap exhaustion and never return 0 -- the same
; contract __builtin_vircon32_memcard_load_table already has. This
; routine returns a valid table or never returns at all.
;
; Register/stack discipline: __builtin_table_set is called 20 times, so
; per this file's standing rule nothing the loop needs is trusted to
; survive a CALL in a plain register -- the table ([BP-1]), the card read
; pointer ([BP-2]), and the 1-based element index ([BP-3]) all live in
; stack slots, reloaded/rewritten around every iteration, the same shape
; as load_table's restore loop. (table_set's own header says it preserves
; R1-R8; that is deliberately NOT relied on here.) The KEY is pushed as a
; real Lua number -- CIF of the index -- because table_set treats its key
; as a boxed value; a raw integer pushed bare would CFI (float-read) to
; 0. Same reason node_table.c's constructor CIFs its array keys.
;
; NOTE: 20 is a LITERAL here for the same reason as in
; __builtin_vircon32_memcard_title below -- emit_variable_map() in
; emit.c only exports BASE/DATA_BASE/CURSOR_ADDR/END as %defines for the
; assembler, not word-count constants. If a future change adds an export
; for this one, both routines should switch over together.
;
; Verified (20261014-dev) on the real CPU core via the headless harness:
; strings, oversize/empty/sparse/fractional input, and the round trip with
; the table form of memcard.title().
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

__builtin_vircon32_memcard_get_title:
    PUSH  BP
    MOV   BP, SP

    ;; --- 1. Fresh table (fatal on OOM via __oom_handler -- no branch here)
    CALL  __builtin_table_new
    PUSH  R0                            ; [BP-1] = the new table

    ;; --- 2. Loop state in stack slots, not registers ---
    MOV   R1, VIRCON32_MEMCARD_BASE
    PUSH  R1                            ; [BP-2] = card read pointer
    MOV   R1, 1
    PUSH  R1                            ; [BP-3] = element index (1-based)

_memcard_get_title_loop:
    MOV   R1, [BP-3]
    IGT   R1, 20
    JT    R1, _memcard_get_title_done

    ;; --- 3. One __builtin_table_set per word: [BP+4]=table,
    ;; [BP+3]=key, [BP+2]=value -- same stack shape as load_table's
    ;; restore loop.
    MOV   R1, [BP-1]
    PUSH  R1                            ; table
    MOV   R1, [BP-3]
    CIF   R1                            ; key as a real Lua number ;#i
    PUSH  R1
    MOV   R1, [BP-2]
    MOV   R1, [R1]                      ; the raw title word
    CIF   R1                            ; ... its integer value, as a number ;#i
    PUSH  R1
    CALL  __builtin_table_set
    IADD  SP, 3

    MOV   R1, [BP-2]
    IADD  R1, 1
    MOV   [BP-2], R1
    MOV   R1, [BP-3]
    IADD  R1, 1
    MOV   [BP-3], R1
    JMP   _memcard_get_title_loop

_memcard_get_title_done:
    MOV   R0, [BP-1]                    ; return the table

    MOV   SP, BP
    POP   BP
    RET


; ============================================================================
; __builtin_vircon32_memcard_title: set the memcard's title into the full
; VIRCON32_MEMCARD_TITLE_DISPLAY_WORDS (20) title block -- from a STRING
; or, new, from a TABLE. Metadata (VIRCON32_MEMCARD_METADATA_WORDS,
; including the cursor at VIRCON32_MEMCARD_CURSOR_ADDR) lives in its own
; separate region right after the title -- see the header comment block
; near the top of this file -- so it's never touched here regardless of
; title length or form.
; ============================================================================
;
; NOW ACCEPTS A STRING OR A TABLE: the write form is memcard.title(str|t),
; and the runtime DISPATCHES ON THE ARGUMENT'S NaN-BOX TAG at entry --
; the two forms deliberately share one entry point (Lua call syntax can't
; distinguish them any other way), and a non-literal argument's type is a
; runtime property the compiler can't know at compile time, so the
; dispatch lives here, not in the emitter.
;
;   STRING (ROM or RAM): behavior unchanged -- one raw word per
;   character, NUL-stop against STR itself, truncate at 20 characters,
;   zero-pad the remainder (details in the CIF-DROPPED note below).
;
;   TABLE: the write-side mirror of the read form -- a FIXED-WIDTH
;   20-word transaction built from elements 1..20. For each i the
;   routine evaluates t[i] via __builtin_table_get (so a metatable's
;   __index answers misses exactly as a Lua t[i] would):
;     - a NUMBER element is CFI'd and its integer bits become the word
;       (77.0 -> 0x0000004D, -1.0 -> 0xFFFFFFFF) -- the exact inverse
;       of the read form's per-element CIF, so a value read back from
;       memcard.title() ROUND-TRIPS BIT-EXACTLY, signed words included
;       (the read form reports words >= 0x80000000 as negative 32-bit
;       values, and writing that negative number reproduces the same
;       bits);
;     - an ABSENT element (nil) writes a zero word -- the table form's
;       zero-pad;
;     - elements past 20 are ignored;
;     - any other element value (string/boolean/table/function) is a
;       RUNTIME ERROR -- no silent fallback: the routine traps through
;       __runtime_error_bad_memcard_title (below), the same family as
;       table.s's __runtime_error_not_table. The offending value is
;       printed before the halt.
;   This closes the write-side blind spot: a Lua string in this VM
;   cannot carry a zero word past its terminator, so an ID with an
;   interior zero word could previously only be written raw via
;   memcard.save(value, position) at positions -5..-24. The table form
;   writes all 20 words verbatim -- and memcard.title(memcard.title())
;   is a bit-exact no-op round trip, the ID update pattern.
;
;   ANYTHING ELSE (number, boolean, nil, function): the same runtime
;   error. This is new coverage, not a regression: the old body fed the
;   argument to __unbox_string unvalidated, so a wrong-type write was
;   undefined behavior; the dispatch turns that into a loud trap.
;
; CIF DROPPED -- CHARACTERS ARE STORED RAW NOW: the string path's copy
; loop used to CIF each character into a float before its store, so the
; card words held float encodings of char codes. The title block is an
; ID field, so both directions are bit-exact word copies now: characters
; go in as the same raw words this VM's own internal string
; representation uses (one word per character -- see
; __builtin_string_len; NOT a packed byte string, and no longer a float
; encoding either), and __builtin_vircon32_memcard_get_title above
; reads them back verbatim (each word CIF'd into its integer value as a
; table element). The table path's per-element CFI is the same word
; convention arriving from numbers instead of characters.
;
; COMPATIBILITY NOTE: cards written by the pre-drop writer carry float
; bit patterns in their title words. memcard.title() now reports those
; words' integer values (e.g. 0x42820000 for a CIF'd 'A' reads back as
; the large number 1111636864, not 65), and memcard.load(-5..-24) reads
; them as the floats they are. A card still carrying an old-format title
; should be re-titled once before its title is used as an ID.
;
; STRING-PATH WRITE SHAPE UNCHANGED: the copy still stops at STR's OWN
; NUL terminator -- a short Lua string's buffer must not be read past
; its end -- and zero-pads the remainder of the 20. An ID containing a
; zero word mid-stream cannot be written through the STRING form (a Lua
; string in this VM cannot carry one past its terminator); use the table
; form -- or raw memcard.save(value, position) at positions -5..-24,
; which memcard.title() then reads back verbatim.
;
; NOTE: 20 is a LITERAL here, not the symbolic VIRCON32_MEMCARD_TITLE_
; DISPLAY_WORDS constant -- emit_variable_map() in emit.c only exports
; BASE/DATA_BASE/CURSOR_ADDR/END as %defines for the assembler, not word-
; count constants. If a future change adds an export for this one, this
; is a good spot to switch it over (and the table path's two 20s and the
; getter's two should follow).
;
; Stack layout relative to BP:
; [BP+2]: title -- a boxed string (ROM or RAM) or a boxed table
;
; Returns: R0 = BOXED_NIL
;
; STRING path: truncates to 20 characters if the string is longer;
; zero-pads the remainder of the 20 if shorter. TABLE path: elements
; 1..20 only, nil/absent = zero pad.
;
; Register use: STRING path -- R1 = source pointer (from __unbox_string),
; R2 = dest pointer (starts at VIRCON32_MEMCARD_BASE), R3 = characters
; written so far (0-20), R4/R5 per-iteration scratch; no CALLs on that
; path, so plain registers are safe. TABLE path -- __builtin_table_get
; callee-saves only R1-R5 and clobbers R6-R8, so per this file's standing
; rule nothing the loop needs is trusted to survive a CALL in a plain
; register: the 1..20 element index lives in stack slot [BP-1], the table
; itself is the caller's [BP+2] (stable across CALLs), and the
; destination address is recomputed from the index each iteration.
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

__builtin_vircon32_memcard_title:
    PUSH  BP
    MOV   BP, SP

    ;; --- 0. Tag dispatch: string or table? A non-literal argument's ---
    ;; --- type is a runtime property, so this is decided here, not in ---
    ;; --- the emitter. The dispatch doubles as the write form's first  ---
    ;; --- ever argument validation -- a wrong type used to reach       ---
    ;; --- __unbox_string unvalidated.                                   ---
    MOV   R1, [BP+2]
    AND   R1, BOXED_DATA
    IEQ   R1, BOXED_TABLE
    JT    R1, _memcard_title_table_init

    MOV   R1, [BP+2]
    AND   R1, BOXED_DATA
    IEQ   R1, BOXED_ROMSTRING
    JT    R1, _memcard_title_string_path

    MOV   R1, [BP+2]
    AND   R1, BOXED_DATA
    IEQ   R1, BOXED_RAMSTRING
    JF    R1, _memcard_title_arg_error   ; number/function/... -> error

    ;; nil/false/true share the RAM-string tag with payload < 4 -- only
    ;; payload >= 4 is a real RAM string (same check as __builtin_eq in
    ;; string.s and __table_get_non_table in table.s).
    MOV   R1, [BP+2]
    AND   R1, BOXED_PAYLOAD
    ILT   R1, 4
    JT    R1, _memcard_title_arg_error

_memcard_title_string_path:
    MOV   R0, [BP+2]
    CALL  __unbox_string           ; R0 = raw char-array address
    MOV   R1, R0                   ; R1 = source pointer

    MOV   R2, VIRCON32_MEMCARD_BASE   ; R2 = dest pointer (title start)
    MOV   R3, 0                    ; R3 = characters written so far

_memcard_title_copy_loop:
    MOV   R4, R3
    IGE   R4, 20
    JT    R4, _memcard_title_done     ; wrote all 20 -> nothing to pad either
    MOV   R4, [R1]
    IEQ   R4, 0
    JT    R4, _memcard_title_pad_loop ; hit NUL -> pad the remainder with 0
    MOV   R4, [R1]                    ; IEQ above clobbered R4 with its 0/1
                                       ; result -- reload the real character
    MOV   [R2], R4                    ; raw character word (CIF dropped)
    IADD  R1, 1
    IADD  R2, 1
    IADD  R3, 1
    JMP   _memcard_title_copy_loop

_memcard_title_pad_loop:
    MOV   R4, R3
    IGE   R4, 20
    JT    R4, _memcard_title_done
    MOV   R5, 0
    MOV   [R2], R5
    IADD  R2, 1
    IADD  R3, 1
    JMP   _memcard_title_pad_loop

_memcard_title_done:
    MOV   R0, BOXED_NIL

    MOV   SP, BP
    POP   BP
    RET

;; ---------------------------------------------------------------------------
;; TABLE path: elements 1..20 of the caller's table become the 20 title
;; words, one __builtin_table_get per word -- the mirror of the read
;; form's one __builtin_table_set per word. The table is the caller's
;; [BP+2] (stable across CALLs); the 1-based element index lives in
;; stack slot [BP-1] because table_get callee-saves only R1-R5 and
;; clobbers R6-R8 -- nothing the loop needs is trusted to survive a
;; CALL in a plain register, this file's standing rule.
;; ---------------------------------------------------------------------------
_memcard_title_table_init:
    MOV   R1, 1
    PUSH  R1                            ; [BP-1] = element index (1-based)

_memcard_title_table_loop:
    MOV   R1, [BP-1]
    IGT   R1, 20
    JT    R1, _memcard_title_done       ; SP reset below BP happens via
                                       ; MOV SP,BP at _memcard_title_done
                                       ; -- the [BP-1] slot is reclaimed
    ;; t[i] via __builtin_table_get: [BP+3] = table, [BP+2] = key. The
    ;; key is pushed as a real Lua number (CIF of the index) -- a raw
    ;; integer pushed bare would CFI (float-read) to 0, same reason as
    ;; the getter's keys.
    MOV   R1, [BP+2]
    PUSH  R1                            ; table (boxed)
    MOV   R1, [BP-1]
    CIF   R1                            ; key as a real Lua number ;#i
    PUSH  R1
    CALL  __builtin_table_get
    IADD  SP, 2                         ; R0 = t[i] (BOXED_NIL if absent)

    ;; absent element -> zero word, the table form's zero-pad
    MOV   R1, R0
    IEQ   R1, BOXED_NIL
    JT    R1, _memcard_title_store_zero

    ;; numbers are raw float bits; every other type is NaN-boxed. The
    ;; same "is it a number" test table.s's array path uses.
    MOV   R1, R0
    AND   R1, NAN_VALUE
    IEQ   R1, NAN_VALUE
    JT    R1, _memcard_title_elem_error

    ;; number -> its integer bits: the inverse of the read form's
    ;; per-element CIF, so a value read from memcard.title() round-trips
    ;; bit-exactly, signed words included.
    CFI   R0 ;#i
    JMP   _memcard_title_store_word

_memcard_title_store_zero:
    MOV   R0, 0

_memcard_title_store_word:
    MOV   R1, VIRCON32_MEMCARD_BASE     ; dest = BASE + (i-1), recomputed
    MOV   R2, [BP-1]                    ; from the index each iteration
    IADD  R1, R2
    ISUB  R1, 1
    MOV   [R1], R0

    MOV   R1, [BP-1]
    IADD  R1, 1
    MOV   [BP-1], R1
    JMP   _memcard_title_table_loop

;; --- runtime error: the argument is neither a string nor a table ---
;; --- (R0 = the offending argument for the panic below)             ---
_memcard_title_arg_error:
    MOV   R0, [BP+2]
    JMP   __runtime_error_bad_memcard_title

;; --- runtime error: t[i] holds a non-number, non-nil value ---
;; --- (R0 = the offending element, still untouched above)  ---
_memcard_title_elem_error:
    JMP   __runtime_error_bad_memcard_title


; ============================================================================
; __runtime_error_bad_memcard_title: panic for a memcard.title(...) write
; whose argument is neither a string nor a table, or whose table argument
; holds a non-number element. Same family as table.s's
; __runtime_error_not_table and exec.s's __runtime_error_not_callable: red
; screen, PANIC banner, message, the offending value, then __panic_halt.
; Never returns -- no frame unwinding needed.
; Incoming: R0 = the offending value.
; ============================================================================
__runtime_error_bad_memcard_title:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 1
    MOV   [BP-1], R0                ; the value that couldn't be a title

    MOV   R0, 0xFF000080            ; A=FF, B=00, G=00, R=80 (see hex_to_v32_color)
    OUT   GPU_ClearColor, R0
    OUT   GPU_Command, GPUCommand_ClearScreen

    MOV   R0, 20
    PUSH  R0
    MOV   R0, 0
    PUSH  R0
    MOV   R0, __const_str_panic_banner
    OR    R0, BOXED_ROMSTRING
    PUSH  R0
    CALL  __builtin_print

    MOV   R0, 20
    PUSH  R0
    MOV   R0, 20
    PUSH  R0
    MOV   R0, __const_str_err_bad_memcard_title
    OR    R0, BOXED_ROMSTRING
    PUSH  R0
    CALL  __builtin_print

    MOV   R0, 20
    PUSH  R0
    MOV   R0, 40
    PUSH  R0
    MOV   R0, [BP-1]
    PUSH  R0
    CALL  __builtin_print

    JMP   __panic_halt

;; ============================================================================
;; __builtin_vircon32_memcard_append: memcard.save(value) with NO position
;; -- auto-append through the persistent on-card cursor
;; ============================================================================
;; Stack layout relative to BP:
;; [BP+2]: value (any Lua value)
;;
;; Returns: R0 = value, unchanged (same "returns what you gave" convention
;; as memcard.save(value, position) and play()/sfx.play() elsewhere).
;;
;; THE CURSOR (VIRCON32_MEMCARD_CURSOR_ADDR, the memcard's own last title
;; word) is a raw hardware integer -- a WORD OFFSET from
;; VIRCON32_MEMCARD_DATA_BASE, NOT a Lua value -- and lives ON THE CARD
;; ITSELF, not in Vircon32 RAM. That is the entire point: it survives a
;; reboot, so repeated no-position saves keep extending a log across many
;; play sessions instead of overwriting position 0 every single run. A
;; blank/never-written card reads this word as its all-zero bit pattern,
;; which is exactly the float 0.0 -- so a fresh card's cursor starts at 0
;; with no separate "is this formatted" check needed.
;;
;; ENTRY FORMAT written at the cursor's current word:
;;   Real Lua string (ROM or RAM):  [TAG_STRING][length][char words...]
;;                                  -- 2 + length words total.
;;   Everything else (number,
;;   boolean, nil, table, function): [TAG_SCALAR][raw boxed value]
;;                                  -- 2 words total. A table/function is
;;                                  stored as a raw pointer here, same
;;                                  within-a-run-only caveat as the
;;                                  explicit-position save form -- see the
;;                                  safety note in v32lua.c.
;;
;; The classification test (real ROM/RAM string vs. everything else) is
;; the same tag+payload check __builtin_strcat uses to decide whether an
;; operand needs tostring() coercion -- see that routine above for the
;; original.
;;
;; CALL-CLOBBERS-EVERYTHING DISCIPLINE: this routine calls
;; __builtin_string_len and __unbox_string internally. Per this file's
;; standing rule (plain registers do not survive a CALL), every value that
;; must outlive one of those calls is PUSHed onto the stack as a local
;; instead of being trusted to survive in a register -- old_cursor at
;; [BP-1], base_addr at [BP-2], and (string path only) length at [BP-3].
;; These are never individually POPped; MOV SP, BP at the end discards
;; them wholesale, which is safe regardless of which path was taken.
;;
;; UNVERIFIED: written to the same standard as the rest of this file, but
;; not yet run through v32sim. Flagging per this project's usual
;; verification discipline.
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

__builtin_vircon32_memcard_append:
    PUSH  BP
    MOV   BP, SP

    ;; --- 1. Read the persistent on-card cursor ---
    ;; Stored as a real Lua number (see the CIF at the bottom of this
    ;; routine) so memcard.load(-1)/memcard[-1] can read it back directly
    ;; like any other value -- CFI it back to a raw hardware int here for
    ;; this routine's own arithmetic.
    MOV   R1, [VIRCON32_MEMCARD_CURSOR_ADDR]
    CFI   R1 ;#i
    PUSH  R1                            ; [BP-1] = old_cursor

    ;; --- 2. This entry's base address, saturated to stay on-card ---
    MOV   R2, VIRCON32_MEMCARD_DATA_BASE
    IADD  R2, R1
    MOV   R3, R2
    IGT   R3, VIRCON32_MEMCARD_END
    JF    R3, _memcard_append_addr_ok
    MOV   R2, VIRCON32_MEMCARD_END      ; card is full: keep overwriting the last slot
_memcard_append_addr_ok:
    PUSH  R2                            ; [BP-2] = base_addr

    ;; --- 3. Classify the value: real string, table, or anything else ---
    MOV   R1, [BP+2]
    MOV   R3, R1
    AND   R3, BOXED_DATA
    IEQ   R3, BOXED_ROMSTRING
    JT    R3, _memcard_append_is_string
    IEQ   R3, BOXED_RAMSTRING
    JF    R3, _memcard_append_scalar
    MOV   R3, R1
    AND   R3, BOXED_PAYLOAD
    ILT   R3, 4                         ; payload < 4 -> nil/true/false, not a real string
    JT    R3, _memcard_append_scalar
    JMP   _memcard_append_is_string

_memcard_append_scalar:
    ;; A table falls through to here from the classify block above (it
    ;; matches neither BOXED_ROMSTRING nor BOXED_RAMSTRING), so it gets one
    ;; more check before being treated as an opaque scalar -- see
    ;; _memcard_append_is_table below for its own dump format.
    MOV   R3, R1
    AND   R3, BOXED_DATA
    IEQ   R3, BOXED_TABLE
    JT    R3, _memcard_append_is_table

    ;; --- SCALAR PATH: [TAG_SCALAR][raw value] -- 2 words ---
    ;; The tag is written as a proper Lua number (CIF'd) so a caller can
    ;; compare "memcard.load(pos) == 0" directly, the same way any other
    ;; memcard word behaves -- a bare hardware-integer 0 happens to share
    ;; 0.0's all-zero bit pattern, so this CIF is a no-op for TAG_SCALAR
    ;; specifically, but it's here for symmetry with TAG_STRING below,
    ;; where the equivalent CIF is NOT a no-op.
    MOV   R5, [BP-2]                    ; base_addr
    MOV   R7, 0                         ; TAG_SCALAR
    CIF   R7 ;#i
    MOV   [R5], R7
    IADD  R5, 1
    MOV   R6, [BP+2]                    ; the value itself is already a
    MOV   [R5], R6                      ; properly boxed Lua value -- no CIF

    MOV   R1, [BP-1]                    ; old_cursor
    IADD  R1, 2                         ; new_cursor = old_cursor + 2
    JMP   _memcard_append_store_cursor

_memcard_append_is_string:
    ;; --- STRING PATH: [TAG_STRING][length][char words...] ---
    MOV   R0, [BP+2]
    PUSH  R0
    CALL  __builtin_string_len          ; R0 = length, boxed
    IADD  SP, 1
    CFI   R0                            ; R0 = length, hardware integer ;#i
    PUSH  R0                            ; [BP-3] = length (raw int -- loop counter)

    MOV   R0, [BP+2]
    CALL  __unbox_string                ; R0 = raw char-array pointer
    MOV   R4, R0                        ; R4 = source pointer (no more CALLs after this)

    MOV   R5, [BP-2]                    ; R5 = dest pointer, starts at base_addr
    MOV   R6, [BP-3]                    ; R6 = remaining char count (raw int)

    ;; TAG_STRING (1) and the length word both need CIF before storage --
    ;; unlike TAG_SCALAR's 0, a raw hardware integer 1 (0x00000001) is a
    ;; completely different bit pattern from the Lua float 1.0
    ;; (0x3F800000), so without this a caller comparing
    ;; "memcard.load(pos) == 1" against an unconverted tag would never
    ;; match.
    MOV   R7, 1
    CIF   R7                            ; TAG_STRING, as a real Lua number ;#i
    MOV   [R5], R7
    IADD  R5, 1

    MOV   R7, R6                        ; a COPY of the length -- R6 itself
    CIF   R7                            ; stays a raw int; the loop below ;#i
    MOV   [R5], R7                      ; still needs it that way
    IADD  R5, 1

_memcard_append_str_copy:
    MOV   R7, R6
    IEQ   R7, 0
    JT    R7, _memcard_append_str_done
    ;; Character words in this VM's internal string storage are raw
    ;; hardware-integer ASCII codes, NOT boxed Lua floats -- confirmed by
    ;; string.byte()'s own CIF on this exact read (see __builtin_string_
    ;; byte above). Copying them verbatim would embed that same raw-int
    ;; mismatch into the memcard; CIF each one on the way in so
    ;; memcard.load() at a char's position reads back the same value
    ;; string.byte() would report for it.
    MOV   R7, [R4]
    CIF   R7 ;#i
    MOV   [R5], R7
    IADD  R4, 1
    IADD  R5, 1
    ISUB  R6, 1
    JMP   _memcard_append_str_copy

_memcard_append_str_done:
    MOV   R1, [BP-1]                    ; old_cursor
    IADD  R1, 2                         ; +tag +length words
    MOV   R6, [BP-3]                    ; original length
    IADD  R1, R6                        ; new_cursor = old_cursor + 2 + length
    JMP   _memcard_append_store_cursor

_memcard_append_is_table:
    ;; --- TABLE PATH: [TAG_TABLE][pair_count][k1][v1]...[kN][vN] ---
    ;; A RAW DUMP of the table's hash-bucket storage -- NOT a general
    ;; recursive serializer. See the design note in v32lua.c
    ;; (intrinsics_vircon32_memcard.c's header comment) for the full
    ;; rationale; in short: this compiler's array-part fast path is
    ;; currently unreachable in practice (__builtin_table_set_reallocate
    ;; above is a TODO stub -- capacity is always 0), so every table,
    ;; array-shaped or not, already lives entirely in the hash-bucket
    ;; chain walked here. Each key/value word is copied exactly as it's
    ;; boxed -- a number/boolean/nil round-trips correctly forever, but a
    ;; string/table/function key or value is copied as its raw RAM
    ;; pointer, valid only within this run, same as the scalar path above.
    ;; Restored by __builtin_vircon32_memcard_load_table below.
    ;; Pairs are enumerated with __builtin_next (array part, then hash
    ;; part; nil-valued entries skipped). __builtin_next preserves R1 and
    ;; R3-R8, returning the key in R0 and the value in R2.

    ;; --- Pass 1: count live pairs ---
    MOV   R3, 0                         ; R3 = running pair count
    MOV   R0, BOXED_NIL
_memcard_append_table_count_loop:
    PUSH  R0                            ; key
    MOV   R1, [BP+2]
    PUSH  R1                            ; table
    CALL  __builtin_next
    IADD  SP, 2
    MOV   R4, R0
    IEQ   R4, BOXED_NIL
    JT    R4, _memcard_append_table_count_done
    IADD  R3, 1
    JMP   _memcard_append_table_count_loop

_memcard_append_table_count_done:
    ;; --- Write the header: [TAG_TABLE][pair_count] ---
    MOV   R5, [BP-2]                    ; base_addr
    MOV   R7, 2                         ; TAG_TABLE
    CIF   R7 ;#i
    MOV   [R5], R7
    IADD  R5, 1
    MOV   R7, R3
    CIF   R7 ;#i
    MOV   [R5], R7
    IADD  R5, 1

    ;; --- Pass 2: write each Key/Value pair ---
    MOV   R0, BOXED_NIL
_memcard_append_table_write_pair:
    PUSH  R0
    MOV   R1, [BP+2]
    PUSH  R1
    CALL  __builtin_next
    IADD  SP, 2
    MOV   R4, R0
    IEQ   R4, BOXED_NIL
    JT    R4, _memcard_append_table_write_done
    MOV   [R5], R0                      ; key (boxed, verbatim)
    IADD  R5, 1
    MOV   [R5], R2                      ; value
    IADD  R5, 1
    JMP   _memcard_append_table_write_pair

_memcard_append_table_write_done:
    MOV   R1, [BP-1]                    ; old_cursor
    IADD  R1, 2                         ; +tag +pair_count words
    IADD  R1, R3                        ; +pair_count words for keys
    IADD  R1, R3                        ; +pair_count words for values
    JMP   _memcard_append_store_cursor

_memcard_append_store_cursor:
    ;; Best-effort saturate: once a no-position save would run the cursor
    ;; past the end of the card, pin it at the last valid data offset so
    ;; every further no-position save just keeps overwriting that final
    ;; slot instead of the cursor wandering out of range forever. This
    ;; clamp compares raw hardware integers -- CIF happens AFTER, right
    ;; before the store.
    MOV   R3, R1
    MOV   R2, VIRCON32_MEMCARD_END
    ISUB  R2, VIRCON32_MEMCARD_DATA_BASE
    IGT   R3, R2
    JF    R3, _memcard_append_cursor_ok
    MOV   R1, R2
_memcard_append_cursor_ok:
    CIF   R1                            ; store as a real Lua number -- ;#i
    MOV   [VIRCON32_MEMCARD_CURSOR_ADDR], R1  ; see the read at the top

    ;; --- Return the original value, matching save()'s convention ---
    MOV   R0, [BP+2]

    MOV   SP, BP
    POP   BP
    RET

;; ============================================================================
;; __builtin_vircon32_memcard_load_table: reconstruct a table previously
;; written by memcard.save(a_table)'s auto-append form
;; ============================================================================
;; Stack layout relative to BP:
;; [BP+2]: position (Lua float, required -- see v32lua.c for why there's
;;         no "no position" default for this one)
;;
;; Returns: R0 = a freshly built table (boxed), or BOXED_NIL if the tag
;; word at POSITION isn't TAG_TABLE.
;;
;; Reads [TAG_TABLE][pair_count][k1][v1]...[kN][vN] starting at POSITION
;; (see _memcard_append_is_table above for how that layout gets written),
;; validates the tag, then calls __builtin_table_new once and
;; __builtin_table_set once per pair to rebuild an equivalent table. Each
;; restored key/value is used exactly as stored -- no recursive
;; reconstruction of nested tables/strings/functions; see the safety note
;; in v32lua.c.
;;
;; CALL-CLOBBERS-EVERYTHING DISCIPLINE: __builtin_table_new and
;; __builtin_table_set are both called from inside the restore loop below,
;; so nothing this routine needs afterward is trusted to survive in a
;; plain register across either call -- entry_address, pair_count, the
;; new table, the current pair pointer, and the loop counter are all kept
;; in named stack slots ([BP-1] through [BP-5]) and reloaded/rewritten
;; around every CALL, same discipline as __builtin_vircon32_memcard_append
;; above.
;;
;; UNVERIFIED: written to the same standard as the rest of this file, but
;; not yet run through v32sim.
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

__builtin_vircon32_memcard_load_table:
    PUSH  BP
    MOV   BP, SP

    ;; --- 1. Resolve + clamp the entry address (same as every other
    ;; memcard position argument in this file) ---
    MOV   R1, [BP+2]
    CFI   R1 ;#i
    IADD  R1, VIRCON32_MEMCARD_DATA_BASE
    MOV   R2, R1
    ILT   R2, VIRCON32_MEMCARD_BASE
    JF    R2, _memcard_loadtable_lo_ok
    MOV   R1, VIRCON32_MEMCARD_BASE
_memcard_loadtable_lo_ok:
    MOV   R2, R1
    IGT   R2, VIRCON32_MEMCARD_END
    JF    R2, _memcard_loadtable_hi_ok
    MOV   R1, VIRCON32_MEMCARD_END
_memcard_loadtable_hi_ok:
    PUSH  R1                            ; [BP-1] = entry address

    ;; --- 2. Validate the tag before trusting anything after it ---
    MOV   R2, [R1]
    CFI   R2 ;#i
    IEQ   R2, 2                         ; TAG_TABLE
    JF    R2, _memcard_loadtable_bad_tag

    ;; --- 3. Pair count ---
    MOV   R2, [R1+1]
    CFI   R2 ;#i
    PUSH  R2                            ; [BP-2] = pair_count

    ;; --- 4. Build a fresh table -- nothing live in registers to lose
    ;; here, so no special handling needed around this CALL ---
    CALL  __builtin_table_new
    PUSH  R0                            ; [BP-3] = the new table

    ;; --- 5. Restore each pair. The current pair pointer and the "pairs
    ;; restored so far" counter both get clobbered by __builtin_table_set,
    ;; so both live in stack slots, reloaded/rewritten around every
    ;; iteration rather than trusted to survive in R1/R3. ---
    MOV   R1, [BP-1]
    IADD  R1, 2                         ; first Key word
    PUSH  R1                            ; [BP-4] = current pair pointer
    MOV   R3, 0
    PUSH  R3                            ; [BP-5] = pairs restored so far

_memcard_loadtable_restore_loop:
    MOV   R4, [BP-5]
    MOV   R5, [BP-2]
    IGE   R4, R5
    JT    R4, _memcard_loadtable_done

    MOV   R1, [BP-4]
    MOV   R6, [R1]                      ; Key
    MOV   R7, [R1+1]                    ; Value

    MOV   R0, [BP-3]
    PUSH  R0                            ; Arg: table  (lands at [BP+4])
    PUSH  R6                            ; Arg: key    (lands at [BP+3])
    PUSH  R7                            ; Arg: value  (lands at [BP+2])
    CALL  __builtin_table_set
    IADD  SP, 3

    MOV   R1, [BP-4]
    IADD  R1, 2                         ; advance to next Key/Value pair
    MOV   [BP-4], R1

    MOV   R3, [BP-5]
    IADD  R3, 1
    MOV   [BP-5], R3

    JMP   _memcard_loadtable_restore_loop

_memcard_loadtable_done:
    MOV   R0, [BP-3]                    ; return the reconstructed table
    JMP   _memcard_loadtable_return

_memcard_loadtable_bad_tag:
    MOV   R0, BOXED_NIL

_memcard_loadtable_return:
    MOV   SP, BP
    POP   BP
    RET

;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;
;;
;; __builtin_vircon32_tilemap_get
;;
;; Stack: [BP+2]=rom_ptr  [BP+3]=ram_ptr_addr  [BP+4]=width  [BP+5]=height
;;        [BP+6]=x        [BP+7]=y
;; Returns: R0 = tile value at (x,y), boxed, or BOXED_NIL if out of bounds.
;;
;; Reads the RAM copy if this tilemap has been promoted (ram_ptr_addr's
;; word is nonzero), otherwise reads straight out of ROM. ram_ptr_addr's
;; current value is never trusted after a destructive compare -- see the
;; scratch-copy note below.
;;
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

__builtin_vircon32_tilemap_get:
    PUSH BP
    MOV  BP, SP

    MOV  R1, [BP+6]        ; x
    CFI  R1                ; R1 = round(x)

    MOV  R2, [BP+7]        ; y
    CFI  R2                ; R2 = round(y)

    MOV  R3, [BP+4]        ; width
    MOV  R4, [BP+5]        ; height

    ;; Bounds check x
    MOV  R5, R1
    ILT  R5, 0
    JT   R5, _v32_tmget_invalid
    MOV  R5, R1
    IGE  R5, R3
    JT   R5, _v32_tmget_invalid

    ;; Bounds check y
    MOV  R5, R2
    ILT  R5, 0
    JT   R5, _v32_tmget_invalid
    MOV  R5, R2
    IGE  R5, R4
    JT   R5, _v32_tmget_invalid

    ;; index = y*width + x
    MOV  R5, R3
    IMUL R2, R5
    IADD R1, R2            ; R1 = index

    ;; Promotion check. R7 must survive the IEQ below (destructive), so
    ;; the compare runs on a throwaway copy (R8), never on R7 itself.
    MOV  R6, [BP+3]        ; ram_ptr_addr
    MOV  R7, [R6]          ; current ram_ptr (0 == not promoted)
    MOV  R8, R7
    IEQ  R8, BOXED_NIL
    JT   R8, _v32_tmget_from_rom

    MOV  R0, R7
    IADD R0, R1
    MOV  R0, [R0]
    JMP  _v32_tmget_box

_v32_tmget_from_rom:
    MOV  R0, [BP+2]        ; rom_ptr
    IADD R0, R1
    MOV  R0, [R0]

_v32_tmget_box:
    CIF  R0
    JMP  _v32_tmget_done

_v32_tmget_invalid:
    MOV  R0, BOXED_NIL

_v32_tmget_done:
    MOV  SP, BP
    POP  BP
    RET

;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;
;;
;; __builtin_vircon32_tilemap_set
;;
;; Stack: [BP+2]=rom_ptr  [BP+3]=ram_ptr_addr  [BP+4]=width  [BP+5]=height
;;        [BP+6]=x        [BP+7]=y             [BP+8]=v
;; Returns: R0 = v (boxed). Out-of-bounds is a silent no-op, mirroring the
;; TIC-80 mset() convention already established.
;;
;; Promotes on first call: __malloc's width*height words, copies the ROM
;; data across, then stores the promotion pointer. R1 (index) and R9
;; (value) are the only things still needed after the CALL, so they're the
;; only things spilled across it -- width/height/rom_ptr/ram_ptr_addr are
;; our OWN stack arguments and are safe across any CALL by construction,
;; so they're just reloaded fresh afterward instead of being spilled.
;;
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

__builtin_vircon32_tilemap_set:
    PUSH BP
    MOV  BP, SP

    MOV  R1, [BP+6]
    CFI  R1                ; R1 = round(x)

    MOV  R2, [BP+7]
    CFI  R2                ; R2 = round(y)

    MOV  R3, [BP+4]        ; width
    MOV  R4, [BP+5]        ; height

    MOV  R9, [BP+8]        ; v
    CFI  R9                ; native tilemap values aren't clamped to 0-255
                            ; the way the TIC-80 layer clamps sprite ids --
                            ; region ids can run past that.

    ;; Bounds check x
    MOV  R5, R1
    ILT  R5, 0
    JT   R5, _v32_tmset_noop
    MOV  R5, R1
    IGE  R5, R3
    JT   R5, _v32_tmset_noop

    ;; Bounds check y
    MOV  R5, R2
    ILT  R5, 0
    JT   R5, _v32_tmset_noop
    MOV  R5, R2
    IGE  R5, R4
    JT   R5, _v32_tmset_noop

    ;; index = y*width + x
    MOV  R5, R3
    IMUL R2, R5
    IADD R1, R2             ; R1 = index

    MOV  R6, [BP+3]         ; ram_ptr_addr
    MOV  R7, [R6]           ; current ram_ptr (0 == not promoted)
    MOV  R8, R7
    IEQ  R8, BOXED_NIL
    JF   R8, _v32_tmset_store   ; already promoted -> store directly

    ;; --- Promote: malloc, copy ROM -> RAM, persist the pointer ---
    PUSH R1                 ; spill index across the CALL
    PUSH R9                 ; spill value across the CALL
    MOV  R10, R3
    IMUL R10, R4            ; total cell count = __malloc's argument
    PUSH R10
;#if GC_ARENA
    MOV  R0, 0               ; owner: a long-lived runtime buffer (pinned in an arena)
;#endif
    CALL __malloc_owned
    IADD SP, 1              ; clean up __malloc's own argument
    POP  R9                 ; restore value
    POP  R1                 ; restore index
    MOV  R7, R0             ; R7 = new RAM buffer

    MOV  R6, [BP+3]
    MOV  [R6], R7           ; persist the promotion pointer

    ;; Recompute total cell count fresh -- R10 is not trusted post-CALL,
    ;; but width/height (our own stack args) are.
    MOV  R10, [BP+4]
    MOV  R6,  [BP+5]
    IMUL R10, R6

    MOV  R11, 0             ; copy index
    MOV  R12, [BP+2]        ; rom_ptr

_v32_tmset_copy_loop:
    MOV  R8, R11
    ILT  R8, R10
    JF   R8, _v32_tmset_store

    MOV  R8, R12
    IADD R8, R11
    MOV  R8, [R8]

    MOV  R6, R7
    IADD R6, R11
    MOV  [R6], R8

    IADD R11, 1
    JMP  _v32_tmset_copy_loop

_v32_tmset_store:
    MOV  R6, R7
    IADD R6, R1
    MOV  [R6], R9

    CIF  R9
    MOV  R0, R9
    JMP  _v32_tmset_done

_v32_tmset_noop:
    MOV  R0, [BP+8]         ; return v unchanged, out-of-bounds writes nothing

_v32_tmset_done:
    MOV  SP, BP
    POP  BP
    RET

;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;
;;
;; __builtin_vircon32_tilemap_render
;;
;; Stack: [BP+2]=rom_ptr  [BP+3]=ram_ptr_addr  [BP+4]=width  [BP+5]=height
;;        [BP+6]=sx  [BP+7]=sy  [BP+8]=w  [BP+9]=h
;;        [BP+10]=x  [BP+11]=y  [BP+12]=tile_w  [BP+13]=tile_h
;;        [BP+14]=skip_id (boxed; BOXED_NIL means "draw every cell")
;;
;; Locals: [BP-1]=clamped sx  [BP-2]=clamped sy  [BP-3]=row  [BP-4]=col
;;
;; Read-only, never promotes. Nothing survives the per-cell CALL to
;; __builtin_vircon32_spr in a register -- loop state lives in the local
;; slots above, everything else is reloaded fresh from its stack argument
;; each time it's needed.
;;
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

__builtin_vircon32_tilemap_render:
    PUSH BP
    MOV  BP, SP
    ISUB SP, 4

    ;; ---- Clamp sx to 0 .. max(0, width-w) ----
    MOV  R1, [BP+6]
    CFI  R1
    MOV  R2, [BP+8]
    CFI  R2
    MOV  R3, [BP+4]         ; width
    MOV  R4, R3
    ISUB R4, R2             ; R4 = width - w
    MOV  R5, R4
    ILT  R5, 0
    JT   R5, _v32_tmrender_sxmax_zero
    JMP  _v32_tmrender_sx_have_max
_v32_tmrender_sxmax_zero:
    MOV  R4, 0
_v32_tmrender_sx_have_max:
    MOV  R5, R1
    ILT  R5, 0
    JT   R5, _v32_tmrender_sx_use_zero
    MOV  R5, R1
    IGT  R5, R4
    JT   R5, _v32_tmrender_sx_use_max
    JMP  _v32_tmrender_sx_done
_v32_tmrender_sx_use_zero:
    MOV  R1, 0
    JMP  _v32_tmrender_sx_done
_v32_tmrender_sx_use_max:
    MOV  R1, R4
_v32_tmrender_sx_done:
    MOV  [BP-1], R1

    ;; ---- Clamp sy to 0 .. max(0, height-h) ----
    MOV  R1, [BP+7]
    CFI  R1
    MOV  R2, [BP+9]
    CFI  R2
    MOV  R3, [BP+5]         ; height
    MOV  R4, R3
    ISUB R4, R2
    MOV  R5, R4
    ILT  R5, 0
    JT   R5, _v32_tmrender_symax_zero
    JMP  _v32_tmrender_sy_have_max
_v32_tmrender_symax_zero:
    MOV  R4, 0
_v32_tmrender_sy_have_max:
    MOV  R5, R1
    ILT  R5, 0
    JT   R5, _v32_tmrender_sy_use_zero
    MOV  R5, R1
    IGT  R5, R4
    JT   R5, _v32_tmrender_sy_use_max
    JMP  _v32_tmrender_sy_done
_v32_tmrender_sy_use_zero:
    MOV  R1, 0
    JMP  _v32_tmrender_sy_done
_v32_tmrender_sy_use_max:
    MOV  R1, R4
_v32_tmrender_sy_done:
    MOV  [BP-2], R1

    MOV  R1, 0
    MOV  [BP-3], R1         ; row = 0

_v32_tmrender_row_loop:
    MOV  R1, [BP-3]
    MOV  R2, [BP+9]         ; h
    CFI  R2
    MOV  R3, R1
    IGE  R3, R2
    JT   R3, _v32_tmrender_done

    MOV  R1, 0
    MOV  [BP-4], R1         ; col = 0

_v32_tmrender_col_loop:
    MOV  R1, [BP-4]
    MOV  R2, [BP+8]         ; w
    CFI  R2
    MOV  R3, R1
    IGE  R3, R2
    JT   R3, _v32_tmrender_row_next

    ;; map cell = (clamped_sx + col, clamped_sy + row)
    MOV  R1, [BP-1]
    MOV  R2, [BP-4]
    IADD R1, R2             ; R1 = map cell x

    MOV  R2, [BP-2]
    MOV  R3, [BP-3]
    IADD R2, R3             ; R2 = map cell y

    ;; index = mapY * width + mapX
    MOV  R3, [BP+4]         ; width
    IMUL R2, R3
    IADD R1, R2             ; R1 = index

    ;; resolve data ptr fresh (ROM or promoted RAM copy), read-only
    MOV  R4, [BP+3]         ; ram_ptr_addr
    MOV  R5, [R4]
    MOV  R6, R5
    IEQ  R6, BOXED_NIL
    JT   R6, _v32_tmrender_from_rom

    MOV  R4, R5
    IADD R4, R1
    MOV  R7, [R4]           ; R7 = tile value
    JMP  _v32_tmrender_have_tile

_v32_tmrender_from_rom:
    MOV  R4, [BP+2]         ; rom_ptr
    IADD R4, R1
    MOV  R7, [R4]

_v32_tmrender_have_tile:
    MOV  R4, [BP+14]        ; skip_id (boxed)
    MOV  R5, R4
    IEQ  R5, BOXED_NIL
    JT   R5, _v32_tmrender_draw    ; no skip_id given -> always draw

    CFI  R4
    MOV  R5, R7
    IEQ  R5, R4
    JT   R5, _v32_tmrender_col_next  ; tile == skip_id -> skip

_v32_tmrender_draw:
    ;; screen position = (x + col*tile_w, y + row*tile_h)
    MOV  R1, [BP-4]
    MOV  R2, [BP+12]        ; tile_w
    CFI  R2
    IMUL R1, R2
    MOV  R2, [BP+10]        ; x
    CFI  R2
    IADD R1, R2
    CIF  R1
    MOV  R8, R1             ; screen x, saved while y is computed

    MOV  R1, [BP-3]
    MOV  R2, [BP+13]        ; tile_h
    CFI  R2
    IMUL R1, R2
    MOV  R2, [BP+11]        ; y
    CFI  R2
    IADD R1, R2
    CIF  R1                 ; screen y

    ;; spr(tile_value, screen_x, screen_y, 1.0, 1.0, 0, 0xFFFFFFFF, ALPHA)
    MOV  R2, 32.000000      ; VIRCON32_BLEND_ALPHA
    PUSH R2
    MOV  R2, 0xFFFFFFFF     ; color_mult: raw packed RGBA word (no CFI)
    PUSH R2
    MOV  R2, 0.000000
    PUSH R2
    MOV  R2, 1.000000
    PUSH R2
    MOV  R2, 1.000000
    PUSH R2
    PUSH R1                 ; y
    PUSH R8                 ; x
    MOV  R2, R7
    CIF  R2
    PUSH R2                 ; region_id
    CALL __builtin_vircon32_spr
    IADD SP, 8

_v32_tmrender_col_next:
    MOV  R1, [BP-4]
    IADD R1, 1
    MOV  [BP-4], R1
    JMP  _v32_tmrender_col_loop

_v32_tmrender_row_next:
    MOV  R1, [BP-3]
    IADD R1, 1
    MOV  [BP-3], R1
    JMP  _v32_tmrender_row_loop

_v32_tmrender_done:
    MOV  SP, BP
    POP  BP
    RET

;; ============================================================================
;; __builtin_tonebank_sfx: tone-bank sfx(n [, channel]) with a DYNAMIC n
;; Shared by PICO-8 sfx() and TIC-80 sfx() (moved here from pico8.s so the
;; TIC-80 layer can use it too).
;; ============================================================================
;; Stack layout relative to BP:
;; [BP+2]: n         (Lua float -- raw PICO-8 sfx index; <0 means "stop")
;; [BP+3]: channel   (Lua float 0-15, or BOXED_NIL -> auto/all)
;; [BP+4]: base_id   (RAW HARDWARE INTEGER, NOT a Lua float -- this is
;;                    pico8_tone_base_id, the resource id the compiler
;;                    assigned placeholder tone 0. Tones 1-7 are
;;                    base_id+1 .. base_id+7, contiguous, since the whole
;;                    bank is registered in one shot -- see
;;                    register_pico8_tone_bank() in pico8.c. Pushed bare,
;;                    never boxed: nothing but this one routine ever reads
;;                    it, same convention as VIRCON32_SFX_CURSOR below.)
;; [BP+5]: mask      (RAW INTEGER: bank size - 1. 7 for the 8 placeholder
;;                    tones; 63 for a .p8 cart's 64 synthesized SFX.)
;;
;; Only reached for a compile-time-UNKNOWN n -- emit_tonebank_sfx_intrinsic()
;; in pico8.c folds every literal n straight into a static
;; emit_vircon32_sfx_play_intrinsic() call, no CALL at all. This routine
;; exists purely so celeste.lua's `psfx` wrapper (sfx(num), where num is a
;; parameter, not a literal) has somewhere to resolve the PICO-8 index ->
;; placeholder-tone mapping at runtime. Its channel handling and channel-
;; ownership bookkeeping mirror __builtin_vircon32_sfx_play exactly (see
;; that routine's own comments for the rationale); only the sound-id
;; resolution step is different.
;;
;; n < 0 is PICO-8's "stop" form (sfx(-1 [, channel])). PICO-8 requires an
;; explicit channel to stop just one; a bare sfx(-1) with no channel here
;; is a deliberate no-op -- the all-sfx-channels form is sfx.stop() itself,
;; reachable directly and not through this dynamic path.
;; ============================================================================
__builtin_tonebank_sfx:
    PUSH  BP
    MOV   BP, SP
    PUSH  R1
    PUSH  R2
    PUSH  R3
    PUSH  R4

    MOV   R1, [BP+2]
    CFI   R1                      ; raw PICO-8 index as a hardware integer

    MOV   R2, R1
    ILT   R2, 0
    JT    R2, _tonebank_sfx_stop_form

    ;; --- Non-negative index: map into the placeholder tone bank ---
    MOV   R2, [BP+5]              ; bank size - 1 (raw integer: 7 or 63)
    AND   R1, R2                  ; wrap into the bank
    MOV   R2, [BP+4]              ; base_id (raw integer, see header note)
    IADD  R1, R2                  ; R1 = resolved placeholder tone id

    ;; --- Resolve the channel (identical to __builtin_vircon32_sfx_play) ---
    MOV   R2, [BP+3]
    MOV   R3, R2
    IEQ   R3, BOXED_NIL
    JT    R3, _tonebank_sfx_auto_channel

    CFI   R2
    MOV   R3, R2
    ILT   R3, 0
    JT    R3, _tonebank_sfx_clamp_low
    MOV   R3, R2
    IGT   R3, 15
    JF    R3, _tonebank_sfx_channel_ready
    MOV   R2, 15
    JMP   _tonebank_sfx_channel_ready

_tonebank_sfx_clamp_low:
    MOV   R2, 0
    JMP   _tonebank_sfx_channel_ready

_tonebank_sfx_auto_channel:
    MOV   R2, [VIRCON32_SFX_CURSOR]
    MOV   R3, R2
    IADD  R3, 1
    MOV   R4, R3
    IGT   R4, 15
    JF    R4, _tonebank_sfx_store_cursor
    MOV   R3, 1

_tonebank_sfx_store_cursor:
    MOV   [VIRCON32_SFX_CURSOR], R3

_tonebank_sfx_channel_ready:
    OUT   SPU_SelectedChannel, R2

    ;; --- Stop, THEN assign (a sound only assigns to a stopped channel) ---
    OUT   SPU_Command, SPUCommand_StopSelectedChannel
    OUT   SPU_ChannelAssignedSound, R1

    ;; --- Track channel ownership: claim for sfx, release from music ---
    MOV   R3, 1
    SHL   R3, R2                        ; R3 = 1 << channel
    MOV   R4, [VIRCON32_SFX_CHANNEL_MASK]
    OR    R4, R3
    MOV   [VIRCON32_SFX_CHANNEL_MASK], R4

    MOV   R4, R3
    NOT   R4                            ; R4 = ~(1 << channel)
    MOV   R3, [VIRCON32_MUSIC_CHANNEL_MASK]
    AND   R3, R4
    MOV   [VIRCON32_MUSIC_CHANNEL_MASK], R3

    ;; --- Volume/speed: no arguments to carry them on this call shape ---
    OUT   SPU_ChannelVolume, 1.0
    OUT   SPU_ChannelSpeed, 1.0

    ;; --- Start, then clear the loop flag the command just set ---
    OUT   SPU_Command, SPUCommand_PlaySelectedChannel
    OUT   SPU_ChannelLoopEnabled, 0

    MOV   R0, R2
    CIF   R0
    JMP   _tonebank_sfx_done

_tonebank_sfx_stop_form:
    MOV   R2, [BP+3]
    MOV   R3, R2
    IEQ   R3, BOXED_NIL
    JT    R3, _tonebank_sfx_stop_done

    CFI   R2
    MOV   R3, R2
    ILT   R3, 0
    JT    R3, _tonebank_sfx_stop_clamp_low
    MOV   R3, R2
    IGT   R3, 15
    JF    R3, _tonebank_sfx_stop_channel_ready
    MOV   R2, 15
    JMP   _tonebank_sfx_stop_channel_ready

_tonebank_sfx_stop_clamp_low:
    MOV   R2, 0

_tonebank_sfx_stop_channel_ready:
    OUT   SPU_SelectedChannel, R2
    OUT   SPU_Command, SPUCommand_StopSelectedChannel

_tonebank_sfx_stop_done:
    MOV   R0, BOXED_NIL

_tonebank_sfx_done:
    POP   R4
    POP   R3
    POP   R2
    POP   R1
    MOV   SP, BP
    POP   BP
    RET


;; ============================================================================
;; __builtin_vircon32_rect: native rect() / rectfill()
;; ============================================================================
;; Stack layout relative to BP:
;; [BP+2]: x1         [BP+3]: y1        (Lua numbers)
;; [BP+4]: x2         [BP+5]: y2        (Lua numbers)
;; [BP+6]: color      (RAW packed 0xAABBGGRR word, like spr()'s color_mult)
;; [BP+7]: filled     (raw int: 1 rectfill(), 0 rect())
;; Returns BOXED_NIL in R0. Preserves R1-R13.
;;
;; The corners are opposite and INCLUSIVE, in any order; each coordinate is
;; floored (nil / non-numbers count as 0). rectfill() is ONE zoomed draw of
;; the BIOS texture's (-1) region 256 -- one white pixel, (469, 29), hotspot
;; on it, defined by the BIOS -- at scale (w, h): exact for integer sizes,
;; since the region is 1x1, and the GPU's zoom correction keeps sampling
;; inside that pixel. rect() is up to 4 non-overlapping edges -- top and
;; bottom full width, left and right between them -- so a translucent color
;; is not drawn twice at the corners.
;;
;; The GPU state used is put back afterwards (selected texture and region,
;; multiply color, drawing scale), so rect() can sit in the middle of
;; ioports.gpu.* drawing code; the blending mode is left as the program set
;; it.
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

__builtin_vircon32_rect:
    PUSH  BP
    MOV   BP, SP
    PUSH  R1
    PUSH  R2
    PUSH  R3
    PUSH  R4
    PUSH  R5
    PUSH  R6

    ;; --- GPU state to restore ---
    IN    R0, GPU_SelectedTexture
    PUSH  R0
    IN    R0, GPU_SelectedRegion
    PUSH  R0
    IN    R0, GPU_MultiplyColor
    PUSH  R0
    IN    R0, GPU_DrawingScaleX
    PUSH  R0
    IN    R0, GPU_DrawingScaleY
    PUSH  R0

    ;; --- corners -> R1 = left, R2 = top, R3 = width, R4 = height ---
    MOV   R1, [BP+4]
    CALL  __vircon32_coord
    MOV   R3, R1                  ; x2
    MOV   R1, [BP+5]
    CALL  __vircon32_coord
    MOV   R4, R1                  ; y2
    MOV   R1, [BP+3]
    CALL  __vircon32_coord
    MOV   R2, R1                  ; y1
    MOV   R1, [BP+2]
    CALL  __vircon32_coord        ; x1
    MOV   R0, R1
    IMIN  R1, R3                  ; left
    IMAX  R3, R0                  ; right
    ISUB  R3, R1
    IADD  R3, 1                   ; width  (>= 1)
    MOV   R0, R2
    IMIN  R2, R4                  ; top
    IMAX  R4, R0                  ; bottom
    ISUB  R4, R2
    IADD  R4, 1                   ; height (>= 1)

    OUT   GPU_SelectedTexture, -1    ; BIOS texture
    OUT   GPU_SelectedRegion, 256    ; its white pixel
    MOV   R0, [BP+6]
    OUT   GPU_MultiplyColor, R0   ; raw word, no CFI (see spr())

    MOV   R0, [BP+7]
    JF    R0, _vircon32_rect_outline
    CALL  __vircon32_fill         ; (left, top, w, h)
    JMP   _vircon32_rect_done

_vircon32_rect_outline:
    MOV   R5, R4                  ; h
    MOV   R6, R3                  ; w
    MOV   R4, 1
    CALL  __vircon32_fill         ; top    (x, y, w, 1)
    MOV   R0, R5
    IGT   R0, 1
    JF    R0, _vircon32_rect_done
    PUSH  R2
    IADD  R2, R5
    ISUB  R2, 1
    CALL  __vircon32_fill         ; bottom (x, y + h - 1, w, 1)
    POP   R2
    MOV   R0, R5
    IGT   R0, 2
    JF    R0, _vircon32_rect_done
    IADD  R2, 1
    MOV   R4, R5
    ISUB  R4, 2
    MOV   R3, 1
    CALL  __vircon32_fill         ; left   (x, y + 1, 1, h - 2)
    MOV   R0, R6
    IGT   R0, 1
    JF    R0, _vircon32_rect_done
    IADD  R1, R6
    ISUB  R1, 1
    CALL  __vircon32_fill         ; right  (x + w - 1, y + 1, 1, h - 2)

_vircon32_rect_done:
    POP   R0
    OUT   GPU_DrawingScaleY, R0
    POP   R0
    OUT   GPU_DrawingScaleX, R0
    POP   R0
    OUT   GPU_MultiplyColor, R0
    POP   R0
    OUT   GPU_SelectedRegion, R0
    POP   R0
    OUT   GPU_SelectedTexture, R0
    MOV   R0, BOXED_NIL
    POP   R6
    POP   R5
    POP   R4
    POP   R3
    POP   R2
    POP   R1
    MOV   SP, BP
    POP   BP
    RET

;; __vircon32_fill (internal): draws the selected 1x1 region zoomed to
;; R3 x R4 pixels at (R1, R2) -- all raw ints. Clobbers R0 only.
__vircon32_fill:
    MOV   R0, R3
    CIF   R0
    OUT   GPU_DrawingScaleX, R0
    MOV   R0, R4
    CIF   R0
    OUT   GPU_DrawingScaleY, R0
    OUT   GPU_DrawingPointX, R1
    OUT   GPU_DrawingPointY, R2
    OUT   GPU_Command, GPUCommand_DrawRegionZoomed
    RET

;; __vircon32_coord (internal): R1 = Lua number -> R1 = raw int, floored and
;; clamped to +-65536 (far past the 640x360 screen, and CFI is undefined out
;; of range -- see learnings on x86 vs ARM). nil / non-numbers -> 0.
;; Clobbers R0 only.
__vircon32_coord:
    MOV   R0, R1
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE
    JT    R0, _vircon32_coord_zero
    MOV   R0, R1
    FLT   R0, -65536.0
    JF    R0, _vircon32_coord_lo
    MOV   R1, -65536.0
_vircon32_coord_lo:
    MOV   R0, R1
    FGT   R0, 65536.0
    JF    R0, _vircon32_coord_hi
    MOV   R1, 65536.0
_vircon32_coord_hi:
    FLR   R1
    CFI   R1
    RET
_vircon32_coord_zero:
    MOV   R1, 0
    RET

