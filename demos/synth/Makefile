# --- Configuration ---
DEMO          = synthdemo
LUA_COMPILER  = ../../bin/v32lua
ASSEMBLER     = assemble
PACKER        = packrom

# This variable is empty by default, but is set to -g during a debug build
DEBUG_FLAGS   =
ASM_DEBUG_FLAGS =

# --- Phony Targets ---
.PHONY: all asm vbin v32 debug clean wav

# Default target: Performs all steps in order
all: prep asm vbin v32

# Debug target: Sets the debug flags and builds all targets
debug: DEBUG_FLAGS = -g
debug: ASM_DEBUG_FLAGS = -g program
debug: all

# --- Build Rules ---
prep:
	@mkdir -p bin obj

# Compile Lua to Assembly
asm: obj/$(DEMO).asm

obj/$(DEMO).asm: $(DEMO).lua
	@mkdir -p bin obj
	$(LUA_COMPILER) --no-build-scripts $(DEBUG_FLAGS) -o obj/$(DEMO).asm $(DEMO).lua

# The compiler writes one short looped sound per waveform chiptune.tone uses
# (obj/synthdemo_synth_*.vsnd) and names them in the XML: no sound tools needed.
obj/$(DEMO).asm: chiptune.tone

# Preview the song and the effects as WAV files, without a cartridge
wav: prep
	../../bin/v32tone render chiptune.tone theme obj/theme.wav --loops 2
	for s in coin jump hit; do ../../bin/v32tone render chiptune.tone $$s obj/$$s.wav; done

# Assemble Assembly to Binary
vbin: obj/$(DEMO).vbin

obj/$(DEMO).vbin: obj/$(DEMO).asm
	$(ASSEMBLER) $(ASM_DEBUG_FLAGS) -o obj/$(DEMO).vbin obj/$(DEMO).asm

# Pack ROM cartridge
v32: bin/$(DEMO).v32

bin/$(DEMO).v32: obj/$(DEMO).vbin
	$(PACKER) obj/$(DEMO).xml -o bin/$(DEMO).v32

# --- Clean Up ---
clean:
	rm -f bin/*.v32 obj/*
