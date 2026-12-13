#ifndef __V32LUA_CONFIG_H
#define __V32LUA_CONFIG_H

// ============================================================================
// v32lua build-time configuration
// ----------------------------------------------------------------------------
// Installation-dependent defaults live here. Every value is wrapped in an
// #ifndef guard so it can be overridden at build time without editing this
// file, e.g.:
//     make CFLAGS="-Wall -Wextra -g -I ../inc -DV32LUA_INCLUDE_PATH='\"/opt/v32lua/include\"'"
// ============================================================================

// ----------------------------------------------------------------------------
// --#include search path
// ----------------------------------------------------------------------------
// A --#include "name" directive whose target is not found next to the file
// that wrote it (see inc/internals.h for the full search order) falls back
// to the directories configured here. This is where an installed copy of
// the v32lua standard-library ports (lib/audio.lua, lib/math.lua, ...) is
// expected to live, so a program can --#include "string.lua" from any
// project directory without copying the library around.
//
// The environment variable named by V32LUA_INCLUDE_ENV_VAR (a colon-
// separated list of directories) is searched BEFORE this default, letting
// individual projects point at their own library copies without installing
// anything system-wide.
//
// A library that is found nowhere else is finally looked for next to the
// compiler itself: in include/v32lua beside the executable (the Windows
// install layout, and the release zips), then in ../Vircon32/v32tools/
// include/v32lua (a Unix install under some other prefix).
//
// The base Makefile's `make sysinstall` reads the quoted Unix path below
// (keep that #define on one line, in this shape); the CMake build passes
// its own -DV32LUA_INCLUDE_PATH computed from the install prefix.
#ifndef V32LUA_INCLUDE_PATH
#ifdef _WIN32
#define V32LUA_INCLUDE_PATH  V32LUA_WIN32_INCLUDE_PATH
#else
#define V32LUA_INCLUDE_PATH "/usr/local/Vircon32/v32tools/include/v32lua"
#endif
#endif

// The Windows default: where `cmake --install` puts the library with its
// default prefix (<Program Files>/Vircon32).
#ifndef V32LUA_WIN32_INCLUDE_PATH
#define V32LUA_WIN32_INCLUDE_PATH "C:/Program Files/Vircon32/v32tools/include/v32lua"
#endif

#ifndef V32LUA_INCLUDE_ENV_VAR
#define V32LUA_INCLUDE_ENV_VAR "V32LUA_INCLUDE"
#endif

// ============================================================================
// Compiler defaults
// ----------------------------------------------------------------------------
// What the compiler does when neither the command line nor a --# hint in
// the source says otherwise. Precedence, highest first:
//     command-line option  >  --# hint in the source  >  these defaults
// Change a value here and rebuild (make clean; make), or override one at
// build time without editing this file, e.g.:
//     make CFLAGS="-Wall -Wextra -g -I ../inc -DV32LUA_DEFAULT_PICO8_RATE=11025"
// ============================================================================

// Sample rate (Hz) of the sounds synthesized from a PICO-8 cart's
// __sfx__/__music__ and from a TIC-80 cart's <SFX>/<WAVES>/<PATTERNS>/
// <TRACKS>: 11025, 22050 or 44100. Lower rates make much smaller carts
// (22050 is about half of 44100); the sounds are played back at the right
// pitch either way. Overridden by --rate / --#rate.
#ifndef V32LUA_DEFAULT_PICO8_RATE
#define V32LUA_DEFAULT_PICO8_RATE   22050
#endif
#ifndef V32LUA_DEFAULT_TIC80_RATE
#define V32LUA_DEFAULT_TIC80_RATE   22050
#endif

// TIC-80 / PICO-8: draw filled circles larger than the shape atlas (radius
// 31) as the largest disc scaled up -- one draw instead of about 1.2 per
// unit of radius, with about 1.5% of the edge pixels differing from the
// console's. 0 = exact (default), 1 = fast. --fast-circles / --#fast-circles
// turn it on for one cart.
#ifndef V32LUA_DEFAULT_FAST_CIRCLES
#define V32LUA_DEFAULT_FAST_CIRCLES 0
#endif

// Heap management (src/gc.c). 0 = none: the bump allocator, which never
// frees (the console has no OS, and a cart that allocates once has nothing
// to reclaim) -- the generated code is the same as before any GC support.
// 1 = arena: arena.mark() / arena.release(m) free everything allocated
// between them in one step. 2 = marksweep: a mark-and-sweep collector frees
// what the program can no longer reach. --gc / --#gc pick one for one cart.
#ifndef V32LUA_DEFAULT_GC
#define V32LUA_DEFAULT_GC 0
#endif
// --gc-check / --#gc-check (arena mode only): panic when a value made
// inside an open arena is stored into a global, an older table or an
// upvalue -- the reference that would dangle after the release. Costs a
// call per such store; meant for development builds. 0 = off (default).
#ifndef V32LUA_DEFAULT_GC_CHECK
#define V32LUA_DEFAULT_GC_CHECK 0
#endif

// TIC-80: cls(c) with a VARIABLE c is a palette index, like every other
// TIC-80 color argument (floored, & 15, looked up in the cart's palette).
// Before 20261015-dev the value was handed to the GPU as the clear color
// word, so a Lua number went in as its float32 bit pattern: cls(c) with
// c = 8 cleared to black at about 25% alpha (0x41000000), and the GPU
// draws a clear as a blended quad, so every frame faded the one before
// (witchem_up's CRT streaks). 1 keeps that old behaviour (the number's bit
// pattern is the clear color, for cls(variable) and for
// ioports.gpu.clear(<number expression>)); 0 = palette index (default).
// --allow-float-as-clearcolor / --#allow-float-as-clearcolor turn it on
// for one cart.
#ifndef V32LUA_DEFAULT_ALLOW_FLOAT_CLEARCOLOR
#define V32LUA_DEFAULT_ALLOW_FLOAT_CLEARCOLOR 0
#endif

// PICO-8: the side panels ("bezel") beside the 128x128 screen. 1 = on
// (default), 0 = black margins. --no-bezel / --#bezel off, --bezel FILE.
#ifndef V32LUA_DEFAULT_PICO8_BEZEL
#define V32LUA_DEFAULT_PICO8_BEZEL  1
#endif

// PICO-8: custom side-panel art used when a cart doesn't name its own
// (--bezel FILE / --#bezel "FILE"): a path to a PNG or .vtex with both
// panels side by side (see doc/PICO8.md, "Side panels"), or NULL for the
// built-in panels. A relative path is taken from the directory the
// compiler runs in.
#ifndef V32LUA_DEFAULT_PICO8_BEZEL_FILE
#define V32LUA_DEFAULT_PICO8_BEZEL_FILE NULL
#endif

// Print compiler warnings (1, default) or not (0, as with -w).
#ifndef V32LUA_DEFAULT_WARNINGS
#define V32LUA_DEFAULT_WARNINGS     1
#endif

#if V32LUA_DEFAULT_PICO8_RATE != 11025 && V32LUA_DEFAULT_PICO8_RATE != 22050 && V32LUA_DEFAULT_PICO8_RATE != 44100
#error "V32LUA_DEFAULT_PICO8_RATE must be 11025, 22050 or 44100"
#endif
#if V32LUA_DEFAULT_TIC80_RATE != 11025 && V32LUA_DEFAULT_TIC80_RATE != 22050 && V32LUA_DEFAULT_TIC80_RATE != 44100
#error "V32LUA_DEFAULT_TIC80_RATE must be 11025, 22050 or 44100"
#endif

// Gamepad port (0-3) a v32kbd keyboard is expected in, for key()/keyp()/
// kbd.*  (native  and  TIC-80  modes).  2 is  the  third  port,  leaving
// the  first  two  for  regular gamepads.  Overridden  by  --keyboard  /
// --#keyboard, and at run time by kbd.port(n).
//
// Write Make.sh / Make.bat beside the source (1) or not (0); --no-build-scripts
// turns them off on the command line.
#ifndef V32LUA_DEFAULT_BUILD_SCRIPTS
#define V32LUA_DEFAULT_BUILD_SCRIPTS  1
#endif

#ifndef V32LUA_DEFAULT_KEYBOARD_PORT
#define V32LUA_DEFAULT_KEYBOARD_PORT  2
#endif

// Gamepad   port  (0-3)   a   v32mouse  mouse   is   expected  in,   for
// mouse()/mouse.* (and PICO-8's stat(32..34)). 3  is the fourth port, as
// in the v32io mouse demo. Overridden  by --mouse / --#mouse, and at run
// time by mouse.port(n).
//
#ifndef V32LUA_DEFAULT_MOUSE_PORT
#define V32LUA_DEFAULT_MOUSE_PORT     3
#endif

#endif
