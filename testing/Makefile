# --- Testing Directory Makefile ---
# Find all subdirectories containing a Makefile
# This dynamically filters out folders that do not need to be compiled
SUBDIRS := $(dir $(wildcard */Makefile))

# Path to the compiler binary relative to this testing directory
COMPILER = ../bin/v32lua

# Automatically find all .lua files in this directory
LUA_SRCS = $(wildcard *.lua)

# Translate the list of .lua source files into target .asm files
ASM_OUTS = $(LUA_SRCS:.lua=.asm)

# Translate the list of .lua source files into target .xml files
XML_OUTS = $(LUA_SRCS:.lua=.xml)

.PHONY: all clean asmcheck

# Default target builds all the .asm files
all: $(ASM_OUTS)

# Pattern rule: How to convert a .lua file into a .asm file
%.asm: %.lua $(COMPILER)
	@echo "Compiling test case: $< -> $@"
	$(COMPILER) --no-build-scripts -g $< -o $@

# Assembly verification: Attempt to assemble all .asm files without halting on errors
vbin: $(ASM_OUTS)
	@echo "--- Verifying Vircon32 Assembly ---"
	@for f in $(ASM_OUTS); do \
		out=$${f%.asm}.vbin; \
		if assemble -g program -o $$out $$f > /dev/null 2>&1; then \
			printf "[  OK  ] %-25s -> %s\n" "$$f" "$$out"; \
		else \
			printf "[ FAIL ] %-25s\n" "$$f"; \
		fi; \
	done

# CART verification: Attempt to pack all .vbin files without halting on errors (testing XML)
v32: $(XML_OUTS)
	@echo "--- Verifying Vircon32 CART packing and XML config validity ---"
	@for f in $(XML_OUTS); do \
		vbin=$${f%.xml}.vbin; \
		out=$${f%.xml}.v32; \
		if packrom $$f > /dev/null 2>&1; then \
			printf "[  OK  ] %-25s -> %s\n" "$$vbin" "$$out"; \
		else \
			printf "[ FAIL ] %-25s\n" "$$f"; \
		fi; \
	done

# --- Monolithic Source Generation Rule ---
monofiles:
	@rm -f ../put/monofile_luatests.txt
	@echo "-- ==========================================================================" >> ../put/monofile_luatests.txt
	@echo "--              MONOLITHIC SOURCE: TESTS & PROBUCED ASSEMBLY                 " >> ../put/monofile_luatests.txt
	@echo "-- ==========================================================================" >> ../put/monofile_luatests.txt
	@echo "" >> ../put/monofile_luatests.txt
	@for file in *.lua; do \
		if [ -f "$$file" ]; then \
			echo "-- --------------------------------------------------------------------------" >> ../put/monofile_luatests.txt; \
			echo "-- TEST FILE: $$file" >> ../put/monofile_luatests.txt; \
			echo "-- --------------------------------------------------------------------------" >> ../put/monofile_luatests.txt; \
			cat "$$file" >> ../put/monofile_luatests.txt; \
			echo "" >> ../put/monofile_luatests.txt; \
			echo "-- --------------------------------------------------------------------------" >> ../put/monofile_luatests.txt; \
			echo "" >> ../put/monofile_luatests.txt; \
		fi; \
	done
	@echo "Successfully generated consolidated file: ../put/monofile_luatests.txt"
	@echo "" >> ../put/monofile_assembly.txt
	@for file in *.asm; do \
		if [ -f "$$file" ]; then \
			echo "-- --------------------------------------------------------------------------" >> ../put/monofile_assembly.txt; \
			echo "-- PRODUCED ASSEMBLY FILE: $$file" >> ../put/monofile_assembly.txt; \
			echo "-- --------------------------------------------------------------------------" >> ../put/monofile_assembly.txt; \
			cat "$$file" >> ../put/monofile_assembly.txt; \
			echo "" >> ../put/monofile_assembly.txt; \
			echo "-- --------------------------------------------------------------------------" >> ../put/monofile_assembly.txt; \
			echo "" >> ../put/monofile_assembly.txt; \
		fi; \
	done
	@echo "Successfully generated consolidated file: ../put/monofile_assembly.txt"

tests:
	@$(MAKE) -C basics tests
	@$(MAKE) -C selection tests
	@$(MAKE) -C loops tests
	@$(MAKE) -C functions tests
	@$(MAKE) -C math tests
	@$(MAKE) -C strings tests
	@$(MAKE) -C tables tests
	@$(MAKE) -C special tests
	@$(MAKE) -C api tests
	@$(MAKE) -C v32stdapi tests
	@$(MAKE) -C gc tests
	@$(MAKE) -C intmode tests
	@$(MAKE) -C synth tests

# Clean target drops all generated assembly and binary test files
clean:
	@for dir in $(SUBDIRS); do \
		echo "========================================"; \
		echo "Cleaning directory: $$dir"; \
		echo "========================================"; \
		$(MAKE) -C $$dir clean; \
	done
	@rm -f *.asm *.vbin *.xml *.v32 *.debug *.txt *.vtex *.vsnd textures/*.vtex
