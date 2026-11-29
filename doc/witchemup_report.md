# Witchem Up's CRT-streak blur: how it works, and how to reuse it

**Short version:**  it's a  *translucent screen  clear*. Every  frame the
game calls `cls(c1)` with `c1 = 8`. v32lua turns that into a clear colour
of **black at  about 25% alpha**, and the Vircon32  emulator draws "clear
screen" as a  full-screen quad through the normal alpha  blender. So each
frame darkens  the previous one  by 25%  instead of erasing  it. Anything
that moved  leaves a trail  that fades over  about 10 frames.  The game's
art, palette and drawing code have nothing to do with it.

Game: `demos/tic80/witchem_up/witchem_up.lua` (v32lua project).

## The chain, step by step

1. **The game.** The whole frame loop is:

   ```lua
   c1=8                  -- line 9: meant as TIC-80 palette index 8
   function TIC()
       cls(c1)           -- line 1900
       update()
       draw()
   end
   ```

   In the  cart's palette,  index 8  is `000000`  (black), so  the author
   clearly meant "clear to black".

2. **v32lua's             `cls()`**            (`src/intrinsics/tic80.c`,
   `emit_tic80_cls_intrinsic`) has three paths:

   - a **literal** 0-15  is looked up in the TIC-80  palette, so `cls(8)`
     gives the opaque `0xFF000000`;

   - a **string** is parsed as a hex colour;

   - **anything  else,  such  as  a variable**,  is  passed  straight  to
     `GPU_ClearColor` as a raw colour word, with no palette lookup.

   `cls(c1)`  takes the  third path.  The compiled  assembly (checked  by
   compiling the game) shows it:

   ```
   MOV R2, 0x41000000 ; 8  <- c1 = 8, stored as a Lua number (a float)
   ...
   MOV R2, [var_c1]
   MOV R1, R2 ; Color from expression
   OUT GPU_ClearColor, R1
   OUT GPU_Command, GPUCommand_ClearScreen
   ```

   The float 8.0 has the bit pattern `0x41000000`.

3. **Vircon32  colour  words  are  `0xAABBGGRR`**  (`make_color_rgba`  is
   `(a<<24)|(b<<16)|(g<<8)|r`)   So  `0x41000000`   is  R=0,   G=0,  B=0,
   **A=0x41=65**, which is 25.5% opaque black.

4. **The    emulator's     clear    is     a    blended     quad.**    In
   `DesktopEmulator/Emulator/VideoOutput.cpp`, `VideoOutput::ClearScreen`
   sets the multiply  colour to the clear colour, binds  a white texture,
   and draws a full-screen quad with  the *current blending mode*. In the
   default alpha  mode that is `GL_SRC_ALPHA,  GL_ONE_MINUS_SRC_ALPHA`. A
   clear  colour with  alpha <  255 therefore  *composites over*  the old
   frame:

   `new = old × (1 − A/255) + clear × A/255`

   With A=65 and a black clear, each frame keeps 74.5% of the one before.

5. **What you see.** The static background and sprites are redrawn opaque
   every frame, so  only things that *moved* leave a  ghost: enemy ships,
   the witch's broom, bullets, and the edges of the scrolling clouds. The
   ghost decays with a half-life of about 2.4 frames and is gone in about
   10 frames, which is the soft smear of a CRT phosphor.

## Evidence

I built the cartridge with v32lua, packed  it, and ran it headless on the
emulator's own  console logic  with `tools/vircon32/v32shot`,  twice: the
original, and a control with `cls(c1)` changed to `cls(8)`, which gives a
fully  opaque black.  I had  to patch  a scratch  copy of  v32shot first,
because the  stock tool's  clear is  opaque and  ignores alpha.  The copy
blends the clear the way the emulator's `ClearScreen` does.

- `witchem_up_blur_trail.png`: left is  the opaque-clear control (crisp),
  right is the real game, with a long red streak behind a moving enemy.

- `witchem_up_blur_gameplay.png`:  same  comparison  in play,  with  dark
  fringes on the trailing edges of the clouds and a smear on the broom.

Caveat: this is the project's software rasteriser plus a read of the real
emulator's source, not  a run of the OpenGL desktop  emulator itself. The
blending rule  is the same, but  exact pixel values on  screen may differ
slightly.

## Tuning: pick your streak length

Persistence per frame is `1 − A/255` (black clear):

| Clear alpha A | kept per frame | half-life (frames) | gone (5%) after |
| --- | --- | --- | --- |
| 192 | 0.25 | 0.5 | 2 |
| 128 | 0.50 | 1.0 | 4 |
| 96  | 0.62 | 1.5 | 6 |
| **65 (Witchem Up)** | **0.745** | **2.4** | **10** |
| 48  | 0.81 | 3.3 | 14 |
| 32  | 0.875 | 5.2 | 22 |
| 16  | 0.94 | 10.7 | 46 |
| 8   | 0.97 | 21.8 | 94 |

Notes:

- The clear colour sets the colour the trails fade *towards*. Black gives
  a dim fade, and a dark blue or green gives a tinted phosphor glow.

- The framebuffer is 8-bit,  so at very low alpha a  faint ghost can stop
  fading and linger.  Pixels below roughly `255 / (2A)`  levels no longer
  change after rounding. At A=65 that  is 2 levels out of 255, invisible,
  but at A≤16 expect a persistent faint residue.

- Blending mode  matters. This only works  in the default alpha  mode. In
  Add or Subtract mode the clear behaves differently.

- A normal  `clear_screen` costs the same  GPU budget either way,  so the
  effect is free.

## Replicating it on purpose

**Vircon32 C** (and plain C through v32c++):

```c
#include "video.h"

void main( void )
{
    while( true )
    {
        // translucent black: A=65 reproduces Witchem Up
        clear_screen( make_color_rgba( 0, 0, 0, 65 ) );

        /* ... draw the frame, opaque as usual ... */

        end_frame();
    }
}
```

Make it a variable (`int fade_alpha = 65;`) to animate it: a harder clear
(alpha 255) on a scene cut for a crisp frame, a low alpha for slow-motion
or hit-stun smear.

**v32c++:**    the    C    call   above    passes    straight    through.
`v32::clear_screen_rgb(r, g, b)`  is opaque only, so it can't  do this; a
small veneer  such as  `v32::clear_screen_fade(r, g, b,  alpha)` wrapping
`clear_screen( make_color_rgba( r, g, b, alpha  ) )` would be the natural
addition.

**v32lua, TIC-80 mode.** Witchem Up's accident relies on a variable being
passed as a raw word. A literal  `cls(8)` is looked up in the palette and
gives an opaque clear. Lua numbers are  floats, so the colour word is the
float's  bit  pattern. Values  with  a  zero  mantissa give  clean  black
translucent  clears:  `2.0`  (`0x40000000`, A=64),  `8.0`  (`0x41000000`,
A=65), `0.5` (`0x3F000000`, A=63). Other  values change the RGB bytes too
(`1.0`  is `0x3F800000`,  which  gives A=63  plus a  blue  tint). I  only
compiled and ran  `8`; the others come from reading  the bit patterns. It
is clearer to say so in the code:

```lua
FADE = 8   -- NOT a palette index: raw colour word 0x41000000, black at ~25% alpha
function TIC()
    cls(FADE)   -- must be a variable, not a literal, to skip the palette lookup
    ...
end
```

Note this means  the effect disappears if anyone  "tidies" `cls(c1)` into
`cls(8)`, and  in a  game meant for  a real TIC-80  the same  code simply
clears to  black. A first-class `cls_fade(alpha)`  (or a `GPU_ClearColor`
setter taking RGBA) in v32lua would make it explicit and portable.

## Possible follow-ups

- Add a documented `cls`-with-alpha path to v32lua's TIC-80 layer, so the
  trick isn't an accident of a variable.

- Check  what v32lua's  hex-string  `cls("0xRRGGBB")` path  does: it  ORs
  `0xFF` into the *low* byte, which is red in `0xAABBGGRR`, not alpha. It
  looks like an RGBA/ABGR mix-up, and it is unrelated to this effect.

- Try the effect with `Add` blending for a glow, or a tinted clear colour
  for coloured phosphor.
