# --- Toolchain ---
# You can freely change this to: CC = clang
CC = cc
LEX = flex
YACC = bison

# --- Flags ---
CFLAGS = -Wall -Wextra -g -I ../inc -DYYDEBUG=1
# -MMD -MP: record each object's header dependencies (*.d, included at the
# end), so editing a header such as context.h rebuilds every object that
# uses it. Without this, changing a struct left stale objects with the old
# layout linked in -- a silent miscompile until the next `make clean`.
DEPFLAGS = -MMD -MP
CLIBS = -lm

# --- Output Executable ---
# Written to bin/ at the project root. On Windows (MSYS2/MinGW, where make
# sees OS=Windows_NT) the compiler names the file v32lua.exe; naming the
# target the same way keeps make from relinking it on every run.
ifeq ($(OS),Windows_NT)
EXE = .exe
endif
TARGET = ../bin/v32lua$(EXE)
# v32tone: check, preview (WAV), bake (VSND) and import (MIDI) .tone files
TONE   = ../bin/v32tone$(EXE)

# --- Object Files ---

# Core sources
CORE_SRCS = parser.o lexer.o main.o context.o ffi.o closures.o generator.o ast.o emit.o internals.o register.o table.o tilemap.o tmx.o pico8_assets.o pico8_shorthand.o pico8_audio.o pico8_prelude.o pico8_bezel.o png.o tic80_assets.o tic80_cart.o tic80_audio.o tic80_commit.o vtex_generator.o pathutil.o buildscript.o shapes.o v32kbd.o v32mouse.o synth.o v32synth.o gc.o intmode.o rtrim.o runtime_embed.o

# generate cases - automatically include all .c files in generate/
NODE_DIR = node
NODE_SRCS := $(wildcard $(NODE_DIR)/*.c)
NODE_OBJS := $(NODE_SRCS:$(NODE_DIR)/%.c=$(NODE_DIR)/%.o)

# intrinsics - automatically include all .c files in intrinsics
INTRINSICS_DIR = intrinsics
INTRINSICS_SRCS := $(wildcard $(INTRINSICS_DIR)/*.c)
INTRINSICS_OBJS := $(INTRINSICS_SRCS:$(INTRINSICS_DIR)/%.c=$(INTRINSICS_DIR)/%.o)

# All sources
SRCS = $(CORE_SRCS) $(NODE_SRCS) $(INTRINSICS_SRCS)
OBJS = $(SRCS:.c=.o)

# --- Build Rules ---
all: $(TARGET) $(TONE)

$(TONE): v32tone.o v32synth.o
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -o $@ $^ $(CLIBS)

$(TARGET): $(OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -o $@ $^ $(CLIBS)

parser.c ../inc/parser.h: parser.y
	$(YACC) -v --output=parser.c --defines=../inc/parser.h parser.y -t

lexer.c: lexer.l ../inc/parser.h
	$(LEX) --outfile=lexer.c lexer.l

# Rule for standard C files
%.o: %.c
	$(CC) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

# Rule for Assembly files (the non-executable-stack note is in runtime_embed.S itself)
%.o: %.S
	$(CC) $(CFLAGS) -c $< -o $@

# runtime_embed.S .incbin's every runtime unit, so those sources are real
# prerequisites -- without this, editing runtime/*.s alone leaves a stale
# runtime_embed.o in place and the change silently never reaches the build.
runtime_embed.o: runtime_embed.S $(wildcard runtime/*.s)

context:
	@cp -v runtime/memory.s   runtime/memory.s.txt
	@cp -v runtime/datetime.s runtime/datetime.s.txt
	@cp -v runtime/exec.s     runtime/exec.s.txt
	@cp -v runtime/table.s    runtime/table.s.txt
	@cp -v runtime/math.s     runtime/math.s.txt
	@cp -v runtime/string.s   runtime/string.s.txt
	@cp -v runtime/print.s    runtime/print.s.txt
	@cp -v runtime/iters.s    runtime/iters.s.txt
	@cp -v runtime/pico8.s    runtime/pico8.s.txt
	@cp -v runtime/tic80.s    runtime/tic80.s.txt
	@cp -v runtime/vircon32.s runtime/vircon32.s.txt
	@cp -v runtime/v32io.s    runtime/v32io.s.txt
	@cp -v runtime/v32kbd.s   runtime/v32kbd.s.txt
	@cp -v runtime/v32mouse.s runtime/v32mouse.s.txt
	@cp -v runtime/arena.s    runtime/arena.s.txt
	@cp -v runtime/synth.s    runtime/synth.s.txt
	@cp -v runtime/constant.s runtime/constant.s.txt
	@cp -v Makefile           Makefile.txt
	@cp -v lexer.l            lexer.l.txt
	@cp -v parser.y           parser.y.txt
	@cp -v runtime_embed.S    runtime_embed.S.txt

clean:
	rm -f $(TARGET) $(TONE) v32tone.o v32tone.d $(OBJS) $(OBJS:.o=.d) ../monolithic_source.c *.txt runtime/*.txt intrinsics/*.txt node/*.txt *.output

.PHONY: all clean monorule

-include $(wildcard *.d node/*.d intrinsics/*.d)
