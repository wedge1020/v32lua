# Usar v32lua: de un archivo .lua a un cartucho

Esta página recorre la construcción de un cartucho: la línea de órdenes,
las pistas `--#` que describen el cartucho, el archivo XML que escribe el
compilador y las herramientas de Vircon32 que terminan el trabajo. El
lenguaje y la API están en el [README](../README.es.md) y en
[API.es.md](API.es.md).

*También en: [English](USAGE.md) | [Français](USAGE.fr.md)*

---

## 1. Compilar

```bash
v32lua -o obj/game.asm game.lua
```

Esto escribe tres archivos, uno junto al otro (más los scripts de compilación, [sección 6](#6-scripts-de-compilación-makesh-y-makebat)):

* `obj/game.asm` — el programa, en ensamblador de Vircon32;
* `obj/game.xml` — la definición del cartucho que lee `packrom`;
* `obj/gameOpt.xml` — el mismo cartucho para una compilación con el
  [optimizador](#5-opcional-el-optimizador) (apunta a `gameOpt.vbin`).

Sin `-o`, la salida es `game.asm` (y `game.xml`, `gameOpt.xml`) junto al
código fuente.
Ejecuta `v32lua --help` para ver todas las opciones; las más comunes:

| Opción | Efecto |
|---|---|
| `-o ARCHIVO` | Archivo de ensamblador de salida. Se crean las carpetas que falten por encima (`-o obj/game.asm` crea `obj/`). |
| `-b` | Construye una **BIOS** de Vircon32 en lugar de un cartucho: necesita `function error_handler()` (la consola la ejecuta ante un error de hardware de la CPU), exactamente una `--#texture` y exactamente un `--#sound` (regla de `packrom`, comprobada al compilar); el XML recibe `<rom type="bios">` y los scripts de compilación usan `v32lua -b` / `assemble -b`. Solo con la API nativa de vircon32. |
| `-g` | Escribe además `ARCHIVO.debug`, que relaciona las líneas de ensamblador con las de Lua (para v32sim). |
| `-w` | Sin advertencias. |
| `-v` | Muestra las etapas del compilador mientras trabaja. |
| `--api pico8\|tic80\|vircon32` | Elige la API; por defecto se detecta a partir del archivo (`.p8`, `.tic`) o del código. |
| `--title "TEXTO"` | Título del cartucho (el XML admite como máximo 63 bytes, el límite de `packrom`; lo que sobra se corta). |
| `--titleopt "TEXTO"` | Título del cartucho optimizado (`gameOpt.xml`); por defecto, el título seguido de ` [optimized]`. |
| `--no-diff-opt-title` | Da al cartucho optimizado el mismo título que al normal. |
| `--assembler NOMBRE` | El ensamblador que ejecutan los scripts de construcción (por defecto: la pista `--#assembler`, si no `assemble`; p. ej. `v32as`; `--v32as` equivale a `--assembler v32as`). `ASSEMBLER` en el entorno de los scripts la sustituye. |
| `--no-build-scripts` | No escribe `Make.sh` / `Make.bat` ([sección 6](#6-scripts-de-compilación-makesh-y-makebat)). |
| `--rate 11025\|22050\|44100` | Frecuencia de muestreo del sonido generado a partir de un cartucho de PICO-8 o TIC-80. |
| `--bezel ARCHIVO`, `--no-bezel` | Paneles laterales de PICO-8: tu propio arte, o ninguno. |
| `--fast-circles` | PICO-8/TIC-80: dibuja más rápido los círculos rellenos grandes (bordes ligeramente distintos). |
| `--gc none\|arena` | Gestión del montón ([sección 7](#7-gestión-del-montón---gc)): `none` (por defecto) no tiene recolector (solo reutiliza los bloques que las tablas dejan al crecer); `arena` añade `arena.mark()` / `arena.release(m)`, que liberan de una vez todo lo reservado entre ambos. |
| `--gc-check` | Con `--gc arena`: se detiene cuando un valor creado en una arena abierta se guarda en algo que sobrevive a la arena. Para compilaciones de desarrollo. |
| `--allow-float-as-clearcolor` | Un número Lua dado a `ioports.gpu.clear` o al `cls()` de TIC-80 conserva sus bits float32 como color de borrado, como las versiones antiguas (borrado translúcido = estela de desenfoque). Desactivado por defecto. |
| `--xml-preserve-paths` | Conserva en el XML las rutas de `--#texture`/`--#sound` tal como se escribieron y escribe el XML en la carpeta del proyecto, junto al fuente o en su directorio padre cuando el fuente está en `src/` y la salida en una hermana como `obj/` ([sección 3](#3-el-xml-del-cartucho)). |
| `--keyboard 0-3` | Puerto de mando de un teclado v32kbd (`key()`, `keyp()`, `kbd.*`); 2 por defecto. Necesita un dispositivo v32io (ver abajo). |
| `--mouse 0-3` | Puerto de mando de un ratón v32mouse (`mouse()`, `mouse.*`, `stat(32..34)` de PICO-8); 3 por defecto. Necesita un dispositivo v32io (ver abajo). |
| `--tic80-commit` | TIC-80: pone en cola las llamadas de dibujo mientras `TIC()` se ejecuta y las dibuja de una vez al terminar, para que un `TIC()` lento no parpadee ([TIC80.md](TIC80.md#flicker---tic80-commit)). |
| `--bdr-step N`, `--skip-fn NOMBRES`, `--hook-fn FN=GANCHO` | TIC-80: llama a `BDR` solo en una de cada N filas; compila funciones con el cuerpo vacío; llama a un gancho al principio de una función. Igual que las pistas `--#` ([TIC80.md](TIC80.md)). |
| `--no-direct-calls`, `--no-inline` | Opciones de depuración: llama a las funciones con nombre a través de `__builtin_exec` como antes; no expande nunca en su sitio una función diminuta `return <expr>`. |
| `--no-hints` | Deja fuera del `.asm` las pistas `;@` para v32opt ([HINTS.md](HINTS.md)). |
| `--no-runtime-trim` | Conserva toda la biblioteca del runtime en el `.asm`. Por defecto solo se conservan las rutinas y datos del runtime que el programa puede alcanzar ([abajo](#qué-añade-el-runtime)). |
| `--runtime-trim-stats` | Muestra en stderr cuánto del runtime se conservó. |
| `--version`, `--help` | Versión, uso. |

> **El teclado y el ratón necesitan un dispositivo v32io.** Vircon32 solo
> tiene mandos. Un programa que usa las funciones de teclado o ratón solo
> recibe entrada cuando se ejecuta con el **adaptador de hardware v32io**
> (un teclado o ratón USB que el ordenador ve como un mando; cualquier
> emulador de Vircon32) o con un **emulador modificado** que lee el
> teclado y el ratón del propio ordenador (la
> [rama `v32io`](https://github.com/wedge1020/ComputerSoftware/tree/v32io)
> de wedge1020/ComputerSoftware, o el emulador original con los parches
> de v32io). Si no, se ejecuta sin ninguna entrada de teclado ni de ratón.
> Ver [API.es.md](API.es.md#teclado-y-ratón-qué-se-necesita-v32io).

### Qué añade el runtime

Cada programa lleva las partes de la biblioteca del runtime
(`src/runtime/*.s`: el gestor de memoria, tablas, cadenas, `print`,
`tostring`, las rutinas de la API...) que usa, y nada más. El compilador
emite el runtime y luego conserva solo las rutinas y datos que el código
del programa alcanza, directamente o a través de otras rutinas del
runtime, igual que un enlazador descarta los objetos que no se usan. Un
programa que solo hace aritmética y guarda números lleva unas 300
instrucciones del runtime en vez de unas 7000; uno que usa tablas y
cadenas lleva más o menos la mitad del runtime. Las rutinas conservadas no
cambian, así que el programa ejecuta las mismas instrucciones a la misma
velocidad. El `.asm` indica en un comentario encima del runtime cuánto se
conservó; `--runtime-trim-stats` lo muestra y `--no-runtime-trim` lo
conserva todo (para comparar, o para leer todo el runtime en la salida).

## 2. Describir el cartucho con pistas `--#`

Las líneas que empiezan por `--#` son comentarios normales de Lua, que el
compilador lee como ajustes del cartucho. Ponlas al principio del
archivo.

| Pista | Significado |
|---|---|
| `--#title "Texto"` | Título del cartucho. |
| `--#titleopt "Texto"` | Título del cartucho optimizado. Sin ella: el título seguido de ` [optimized]`. |
| `--#no-diff-opt-title` | El cartucho optimizado conserva el mismo título que el normal (un `--#titleopt` explícito sigue prevaleciendo). |
| `--#assembler "v32as"` | El ensamblador que ejecutan los scripts de construcción, salvo que se dé `--assembler` (`ASSEMBLER` en su entorno sigue prevaleciendo). |
| `--#version "1.2"` | Versión del cartucho. |
| `--#texture NOMBRE "ruta/imagen.png"` | Añade una textura. `NOMBRE` pasa a ser una global con su número de textura (0, 1, 2, … en orden). |
| `--#sound NOMBRE "ruta/sonido.wav"` | Añade un sonido. `NOMBRE` contiene su número de sonido (0, 1, 2, …). |
| `--#tone NOMBRE "ruta/cancion.tone"` | Música y efectos de sonido como notas (V32SYNTH): `synth.play(NOMBRE.song)`. Ver [V32SYNTH.md](V32SYNTH.md) y [API.es.md](API.es.md#sintetizador-de-tonos-synth). El compilador escribe un pequeño `.vsnd` por forma de onda junto al ensamblador y lo añade al XML. |
| `--#tilemap NOMBRE "ruta/mapa.csv"` | Incrusta un mapa de mosaicos en el programa; también `"ruta/mapa.tmx" ["Capa"]`, una capa de un mapa de Tiled, o `"ruta/mapa.vmap" ANCHO [ALTO]`, un archivo de `tiled2vircon` (ver [API.es.md](API.es.md#mapa-de-mosaicos-tilemap)). La ruta es relativa a la carpeta del archivo fuente que se compila, como las rutas de texturas y sonidos (no al directorio actual). |
| `--#include "archivo.lua"` | Inserta aquí otro archivo fuente. |
| `--#api "pico8"` / `"tic80"` / `"vircon32"` | Elige la API, con los mismos valores que `--api` (`native` y `v32` también significan `vircon32`). |
| `--#p8 "cart.p8"` | PICO-8: usa los sprites, los flags y el mapa de un archivo `.p8`. |
| `--#rate 22050`, `--#bezel off`, `--#fast-circles`, `--#keyboard 2`, `--#mouse 3`, `--#gc arena`, `--#gc-check` | Igual que las opciones de la línea de órdenes, que tienen prioridad. |
| `--#allow-float-as-clearcolor` | Igual que la opción de la línea de órdenes. |

```lua
--#title "Space Invaders Vircon32"
--#version "1.2"

--#texture bg_space   "assets/textures/background.png"   -- textura 0
--#texture spr_player "assets/textures/ship.png"         -- textura 1

--#sound sfx_laser  "assets/sounds/laser.wav"             -- sonido 0
--#sound bgm_stage1 "assets/music/stage1.wav"             -- sonido 1

function main()
    ioports.gpu.texture = bg_space
    ioports.gpu.clear()
    music.play(bgm_stage1, 0, true)          -- canal 0, en bucle
    while true do
        if btnp(5) then sfx.play(sfx_laser) end   -- botón A
        system.wait()
    end
end
```

Los nombres de los recursos se asignan antes de que se ejecute `init()` o
`main()`.

**Una directiva que el compilador no puede leer se avisa, nunca se descarta
en silencio.** Las rutas y los títulos necesitan **comillas dobles**:
`--#texture bg "bg.png"`, no `--#texture bg bg.png` ni `--#texture bg 'bg.png'`.

* Un `--#texture`, `--#sound`, `--#tilemap` o `--#include` ilegible es un
  **error** (al cartucho le faltaría un recurso, sus números se desplazarían
  o faltaría código):
  `--#texture: cannot read the hint '--#texture bg 'bg.png''; expected --#texture NAME "path" (a name, then the path in double quotes; single quotes and bare paths are not accepted)`
  (los mensajes del compilador están en inglés).
* Un `--#title`/`--#titleopt` sin texto entre comillas, una directiva que
  necesita un valor y no lo tiene (`--#rate`) y un nombre de directiva
  desconocido son **avisos**, y la directiva se ignora:
  `--#title: expected the text in double quotes, e.g. --#title "My Game"; hint ignored`,
  `--#rate: missing value; hint ignored`, `unknown hint '--#foo' ignored (known hints: ...)`.
  Para escribir un comentario normal que empiece con guiones y una almohadilla,
  ponga un espacio tras los guiones (`-- #...`); los rótulos `--###...` no se avisan.

## 3. El XML del cartucho

`packrom` lee todas las rutas del XML **relativas al propio archivo XML**.
Por eso `v32lua` escribe el XML junto al archivo de `-o` y coloca en él solo
nombres de archivo. Para el ejemplo anterior, `obj/game.xml` es:

```xml
<?xml version="1.0" encoding="UTF-8" standalone="no" ?>
<rom-definition version="1.0">
    <rom type="cartridge" title="Space Invaders Vircon32" version="1.2" />
<binary path="game.vbin" />
<textures>
    <texture path="background.vtex" /> <!-- bg_space -->
    <texture path="ship.vtex" /> <!-- spr_player -->
</textures>
<sounds>
    <sound path="laser.vsnd" /> <!-- sfx_laser -->
    <sound path="stage1.vsnd" /> <!-- bgm_stage1 -->
</sounds>
</rom-definition>
```

El XML nombra los archivos convertidos: `.vtex` para cada textura y
`.vsnd` para cada sonido, con el nombre del archivo de la pista y sin su
carpeta. El orden de las entradas es el orden de las pistas, que es lo que
hace de `bg_space` la textura 0, y así sucesivamente. Los archivos `.vbin`,
`.vtex` y `.vsnd` se esperan **junto al XML**, aquí en `obj/` (la sección
siguiente los convierte allí). Como todo es relativo al XML, el proyecto
puede construirse desde cualquier carpeta y no hay que mover ni editar nada
a mano.

**Mismos nombres en carpetas distintas.** Si dos recursos se reducen al
mismo nombre, el primero lo conserva y cada posterior conserva solo las
carpetas necesarias para ser único: `textures/ship.png` seguido de
`textures/extra/ship.png` da `ship.vtex` y `extra/ship.vtex`, el segundo
esperado en `obj/extra/`. Solo dos recursos cuyas rutas completas se reducen
a un mismo nombre (que difieren solo en la extensión, por ejemplo) siguen
provocando un aviso.

**El gemelo del optimizador.** Junto a `obj/game.xml` el compilador escribe
también `obj/gameOpt.xml`, idéntico salvo por
`<binary path="gameOpt.vbin" />` y el título, para la compilación
optimizada de la [sección 5](#5-opcional-el-optimizador). Se escribe se use
o no el optimizador.

**El título del cartucho optimizado.** Para distinguir ambos cartuchos en
una tarjeta de memoria o en un menú, el título del gemelo es el título
normal con ` [optimized]` añadido (`Space Invaders Vircon32 [optimized]`).
Elige el tuyo con `--#titleopt "Texto"` (o `--titleopt "Texto"`, que
prevalece sobre la pista), o mantén ambos títulos idénticos con
`--no-diff-opt-title` (o la pista `--#no-diff-opt-title`). Un `titleopt`
explícito siempre prevalece sobre `no-diff-opt-title`.

**`--xml-preserve-paths`** restaura las rutas tal como se escribieron en las
pistas (`assets/textures/ship.vtex`) y escribe el XML en la *carpeta del
proyecto* en lugar de junto a la salida: el directorio del archivo *fuente*
(el punto de referencia de las propias pistas) o su directorio padre, cuando
el fuente está en una carpeta llamada `src` y la salida en una hermana como
`obj/`. Así, `-o obj/game.asm src/game.lua` da `game.xml` y `gameOpt.xml`
junto a `src/` y `obj/`, el mismo lugar que los
[scripts de compilación](#6-scripts-de-compilación-makesh-y-makebat).
`<binary>` pasa a ser la ruta del `.vbin` relativa al XML (`obj/game.vbin`) y,
como el XML subió un nivel, las rutas de las pistas se rebasan sobre él
(`src/assets/textures/ship.vtex`). Los recursos que genera el propio
compilador (cartuchos PICO-8 y TIC-80, más abajo) quedan junto a la salida,
así que también se nombran relativos al XML (`obj/game_pico8.vtex`). Cuando
el fuente no está en `src/` (o la salida no está en una hermana suya), el XML
va al directorio del propio fuente y las rutas quedan tal como se escribieron
(`../obj/game.vbin`). Úsalo cuando tus recursos ya viven junto al código
fuente y quieres el XML allí.

Con `-b` (una compilación de BIOS) el elemento `<rom>` dice `type="bios"` en
lugar de `type="cartridge"`; el resto del XML es igual. Una BIOS necesita
exactamente una `--#texture` y exactamente un `--#sound` (regla de `packrom`, comprobada al compilar).

## 4. Convertir los recursos, ensamblar y empaquetar

Con las [Vircon32 DevTools](https://github.com/vircon32/ComputerSoftware/releases):

```bash
png2vircon assets/textures/background.png -o obj/background.vtex
png2vircon assets/textures/ship.png       -o obj/ship.vtex
wav2vircon assets/sounds/laser.wav        -o obj/laser.vsnd
wav2vircon assets/music/stage1.wav        -o obj/stage1.vsnd

assemble -o obj/game.vbin obj/game.asm
packrom obj/game.xml -o bin/game.v32
```

`bin/game.v32` se ejecuta en el emulador de Vircon32 o en
[v32sim](https://github.com/wedge1020/v32sim). Para `wav2vircon`, los
sonidos deben ser archivos WAV estéreo de 16 bits a 44100 Hz.

Los cartuchos de PICO-8 y TIC-80 no necesitan recursos propios: el
compilador escribe él mismo sus texturas y sonidos, junto a la salida
(`obj/game_pico8.vtex`, `obj/game_sfx00.vsnd`, ...), y los nombra en el XML.

## 5. Opcional: el optimizador

[v32opt](https://github.com/wedge1020/v32opt) reescribe el ensamblador
para que se ejecute más rápido; va entre la compilación y el ensamblado:

```bash
v32opt -L lua -O3 -o obj/gameOpt.asm obj/game.asm
assemble -o obj/gameOpt.vbin obj/gameOpt.asm
packrom obj/gameOpt.xml -o bin/gameOpt.v32
```

`obj/gameOpt.xml` es el gemelo que el compilador ya escribió (sección 3),
así que no hay que editar nada a mano. Los Makefiles de las demos
(`demos/*/Makefile`, `demos/pico8/*/Makefile`, `demos/tic80/*/Makefile`) hacen todo lo anterior, y además construyen el
cartucho optimizado cuando `v32opt` está instalado; un fallo en los pasos
optimizados no impide construir el cartucho normal. Copia uno como punto
de partida para tu propio proyecto.

## 6. Scripts de compilación: `Make.sh` y `Make.bat`

Junto con el XML, `v32lua` escribe los scripts de compilación tradicionales
de Vircon32, `Make.sh` (Linux/macOS) y `Make.bat` (Windows), de modo que un
proyecto se compile con un solo comando aunque no uses un Makefile:

```bash
./Make.sh        # o: Make.bat
```

Repiten todos los pasos de las secciones 1 a 5 para este proyecto, a partir
de la misma información con la que se hace el XML: crean `obj/` y `bin/` (y
cualquier carpeta que necesite un recurso), vuelven a ejecutar `v32lua` con
las opciones que diste, ensamblan (`assemble`), convierten cada `--#texture` / `--#sound`
(`png2vircon` / `wav2vircon`) al lugar donde lo espera el XML y empaquetan con
`packrom` hacia `bin/game.v32`. Cada comando va seguido de `|| abort_build`
(`|| goto :failed` en el archivo batch), y el script termina con
`BUILD FAILED` o `BUILD SUCCESSFUL`.

* **Comprueban las herramientas.** Si no se encuentra `v32lua`, `assemble`, `packrom` o un conversor que el proyecto necesite, el script dice `ERROR: NAME is needed to build, but was not found in PATH` y se detiene. La
  compilación optimizada (`v32opt`, `assemble`, `packrom` de `gameOpt.xml` a
  `bin/gameOpt.v32`) solo se ejecuta si se encuentra `v32opt`; si no, se
  omite y el script termina con éxito. Un fallo en los pasos optimizados es
  solo un aviso.
* **Tres variables controlan la compilación optimizada**, como en los scripts de v32as, v32cc y v32c++: `V32OPT` nombra el optimizador (por defecto
  `v32opt`, para uno que no está en el `PATH`), `V32OPT_FLAGS` sus opciones
  (por defecto `-O3`; `-L lua` se añade siempre) y `NO_OPT` (cualquier
  valor) la omite: `V32OPT_FLAGS=-Os ./Make.sh`, `NO_OPT=1 ./Make.sh`
  (`set NO_OPT=1` antes de `Make.bat`). Una compilación optimizada omitida
  o fallida también borra el `bin/gameOpt.v32` de una compilación anterior,
  así que el gemelo de `bin/` siempre es el de esta compilación.
* **Dónde van.** Junto al archivo fuente, o en su directorio padre cuando el
  fuente está en una carpeta llamada `src` y la salida en una carpeta
  hermana (`src/game.lua` con `-o obj/game.asm` los pone en la carpeta del
  proyecto, no en `src/`). Todas las rutas son relativas a la carpeta del
  script, que primero se sitúa en ella, así que se puede ejecutar desde
  cualquier lugar.
* **Tus propios scripts están a salvo.** Las primeras líneas dicen
  `Generated by v32lua`. Un `Make.sh` o `Make.bat` sin esa marca nunca se
  sobrescribe (un aviso lo indica). Los generados se reescriben en cada
  compilación, así que copia uno y quita la marca para conservar tus
  cambios. El comando `v32lua` de su interior lleva `--no-build-scripts`,
  de modo que compilar desde el script no lo reescribe.
* **Las opciones se conservan.** `--api`, `--title`, `--titleopt`,
  `--no-diff-opt-title`, `--rate`, `--bezel`, `--no-bezel`, `--fast-circles`,
  `--gc`, `--gc-check`, `--allow-float-as-clearcolor`, `--keyboard`, `--mouse`,
  `--xml-preserve-paths` y `-w` se repiten en la línea de `v32lua` del
  script; `-g` añade además `assemble -g program`, y `-b` (compilación de BIOS)
  también se repite y añade `assemble -b` (con ambos: `assemble -b -g program`).
* **Los mapas de Tiled**: un `.tmx` o `.vmap` nombrado por `--#tilemap` lo
  lee el compilador y no necesita ningún paso en el script. `tiled2vircon` no se
  ejecuta: crea antes los ficheros `.vmap`, o añade esas líneas a tu propia
  copia, antes de la línea de `v32lua`.

`--no-build-scripts` lo desactiva todo (el valor por defecto también puede
cambiarse en `inc/config.h`, `V32LUA_DEFAULT_BUILD_SCRIPTS`). Los Makefiles
de las demos y las suites de pruebas lo pasan, porque compilan a su manera.

### Makefile, otros formatos multimedia y mensajes

Lo siguiente funciona igual en los scripts de construcción de v32as, v32cc, v32c++ y v32lua.

* **Qué scripts.** `--build-scripts=sh,bat,make` admite cualquiera de los tres. Por defecto se escriben `sh,bat`. `--build-script-dir=DIR` (o `--build-script-dir DIR`) los pone en otro sitio. Se acepta `--title-opt` además de `--titleopt`. `-MD` / `-MF FICHERO` escriben un fichero de dependencias para make.
* **El Makefile** (GNU make) tiene los pasos de `Make.sh`: `make` construye, `make clean` borra lo construido. Reconstruye lo que cambió, siguiendo el fuente, los ficheros de `--#include`, los de `--#tilemap` y el arte del marco (bezel). Un `Makefile` sin la marca `Generated by v32lua` nunca se reemplaza.
* **Variables**, en el entorno de `Make.sh` / `Make.bat` o en la línea de `make`: `V32LUA`, `PACKROM`, `PNG2VIRCON`, `WAV2VIRCON`, `MEDIACONV` y `V32OPT` nombran programas; `V32OPT_FLAGS` sustituye a `-O3`; `NO_OPT=1` omite la construcción optimizada. `ASSEMBLER` nombra el ensamblador (por defecto `assemble`, o lo que fijen `--assembler` / `--#assembler`; `v32as` escribe los mismos bytes).
* **Texturas y sonidos.** Los `.png` y `.wav` los convierten `png2vircon` y `wav2vircon` de las DevTools; [MEDIAtoVIRCON](https://github.com/wedge1020/MEDIAtoVIRCON) los sustituye cuando no se encuentra el conversor oficial, o siempre con `FORCE_MEDIACONV=1`. Otros formatos (`.jpg`, `.gif`, `.bmp`, `.tga`, `.webp`, ... para texturas; `.mp3`, `.ogg`, `.flac`, `.opus`, ... para sonidos) los convierte `MEDIAtoVIRCON`, que solo necesita un proyecto que declare uno de esos ficheros. En una construcción de BIOS los sonidos que convierte reciben `--bios` (el límite de sonido de la BIOS). Un `.vtex` o `.vsnd` no necesita conversión.
* **Medios que llegan más tarde.** Una pista `--#sound` / `--#texture` puede nombrar un fichero que aún no existe (`music/theme.m4a` mientras se compone la pista) si a su lado hay un `.wav` / `.png` sin convertir con el mismo nombre. Los scripts eligen entonces al construir: el fichero de medios en cuanto existe (con `MEDIAtoVIRCON`), el fichero sin convertir hasta entonces. `Make.sh` y `Make.bat` comprueban si el fichero existe; el `Makefile` elige la regla con `$(wildcard ...)`, así que basta con dejar el fichero nuevo, sin volver a ejecutar `v32lua` para reescribir los scripts.
* **Nombres iguales.** Dos ficheros que darían el mismo fichero convertido (`a.png` y `a.jpg` en una carpeta) se escriben como `a.vtex` y `a_2.vtex`.
* **Un paso optimizado que falla** es una advertencia, y el cartucho normal se construye igualmente (`make` también sigue). Se borra el `bin/NOMBREOpt.v32` anterior.

Los mensajes:

```
note: v32opt not used -- skipping the optimized (Opt) build
warning: v32opt failed -- skipping the optimized (Opt) build
warning: the optimized code did not assemble -- skipping the optimized (Opt) build
warning: the optimized cartridge was not packed
ERROR: NAME is needed to build, but was not found in PATH
ERROR: NAME is needed to convert media other than PNG and WAV, but was not found in PATH
```

```
v32lua ... --build-scripts=sh,bat,make ...
make
make NO_OPT=1
MEDIACONV=/opt/v32/MEDIAtoVIRCON ./Make.sh
```

## 7. Gestión del montón (`--gc`)

Por defecto (`--gc none`) el montón es un asignador incremental sin
recolector: cada cadena, tabla y closure que creas permanece hasta reiniciar
la consola, así que un juego que crea otras nuevas en cada fotograma acabará
sin memoria (una pantalla roja de «out of memory»). El remedio habitual es
reutilizar tablas. Lo único que el runtime sí libera, en todos los modos de
`--gc`, es la basura que conoce: cuando una tabla supera su parte de array o
de hash, el bloque antiguo pasa a una lista libre (`__mfree`) y las
reservas posteriores de cualquier tipo (cadenas, tablas, closures) lo
reutilizan, primer ajuste por clase de tamaño; `tostring(número)` también
devuelve la cola sin usar de su búfer de texto, así que conserva unas 5
palabras en lugar de 48. Una tabla que crece elemento a elemento hasta 64
cuesta unas 75 palabras del montón en lugar de unas 128. El coste es de 23
palabras de RAM y 2 instrucciones por reserva mientras no se haya liberado
nada. Las tablas, cadenas y closures muertas siguen sin liberarse, y `stat(0)`
en modo PICO-8 sigue informando del tope del montón, de modo que las palabras
reutilizables cuentan como usadas. Las alternativas opcionales son **`--gc arena`** (marcas un
punto, reservas libremente y liberas de una vez todo lo reservado desde la
marca) y **`--gc marksweep`** (un recolector de basura libera lo que el
programa ya no puede alcanzar; ver [más abajo](#marcado-y-barrido---gc-marksweep)).

```lua
local m = arena.mark()   -- abre una arena: devuelve el tope actual del montón
-- ... reserva libremente: cadenas, tablas, closures ...
arena.release(m)         -- libera todo lo creado desde la marca m (y cierra
                         -- todas las arenas abiertas después)
arena.used()             -- palabras del montón en uso ahora mismo
```

`arena.*` funciona en todos los modos de API (nativo, PICO-8, TIC-80) y
necesita `--gc arena` (o `--#gc arena`); sin él, usar `arena.*` es un error
de compilación. Las marcas se anidan, hasta 16 abiertas a la vez; liberar una
marca externa cierra también las internas. Liberar algo que no es una marca
abierta (nunca abierta, o ya liberada) o abrir una marca 17 detiene el
programa con una pantalla roja `ARENA ERROR`. Mark, release y used cuestan
unas pocas instrucciones cada una, y el tiempo de un release no depende de
cuánto se reservó. Con `--gc arena`, la reutilización de bloques se
detiene mientras hay una arena abierta (los objetos creados en una arena deben
quedar por encima de su marca) y un bloque liberado dentro de una arena abierta
no se conserva, porque el release lo libera de todos modos; los bloques
liberados fuera de las arenas, o por debajo de la marca abierta más externa,
se reutilizan cuando ya no queda ninguna arena abierta. Sin `--gc arena` no
hay arenas y el montón solo reutiliza los bloques que se quedan pequeños.

```lua
--#gc arena

function _draw()
  local m = arena.mark()
  cls()
  print("score: " .. score .. "  " .. tostring(time()), 4, 4, 7)  -- cadenas temporales
  arena.release(m)            -- todas liberadas de una vez
end
```

En un programa nativo de Vircon32, envuelve igual el cuerpo del bucle de
`main`, alrededor del trabajo hecho antes de `system.wait()`.

Con `--tic80-commit`, las llamadas de dibujo que hace `TIC()` se encolan y
se reproducen cuando termina, y un `print()` encolado sigue apuntando a su
cadena. Si se libera un arena dentro de `TIC()`, esas cadenas se liberan
antes de dibujarse. Libere en su lugar el arena del fotograma *anterior* al
principio del siguiente `TIC()`, cuando la cola ya se ha dibujado:

```lua
--#gc arena
local frame_mark
function TIC()
  if frame_mark then arena.release(frame_mark) end
  frame_mark = arena.mark()    -- un número: se puede guardar en un upvalue
  cls(0)
  print("t=" .. time(), 4, 4)
end
```

**Qué es seguro automáticamente.** Una tabla creada *antes* de la arena que
crece *dentro* de ella (`bullets[#bullets+1] = b` sobre una lista duradera,
una clave nueva en una tabla antigua) tiene su nuevo almacenamiento
*fijado* (pinned): el release conserva el montón hasta ese bloque, de modo
que la tabla antigua nunca apunta a memoria liberada. El precio es que el
resto de la basura de la arena por debajo del bloque fijado sigue reservado
(como mucho el equivalente a una arena por cada fijado, y las tablas crecen
duplicándose, así que los fijados son raros). Los búferes duraderos del
propio runtime (RAM emulada de PICO-8 y TIC-80, búferes `pmem` y de bancos de
TIC-80, un tilemap promovido) se fijan siempre.

**La regla.** Un valor creado dentro de la arena no debe ser referenciado,
tras el release, desde nada que sobreviva a la arena: una global, una tabla
creada antes de la marca, un upvalue (variable local capturada) declarado
antes de la marca, o una local de una función exterior. Esa referencia
apuntaría a memoria liberada (valores basura, cuelgues). Crea las cosas
duraderas antes de la marca o fuera de la arena, copia lo que deba
sobrevivir (por ejemplo un número en lugar de una cadena), o no pongas ese
código en una arena.

**`--gc-check`** (o `--#gc-check`; solo con `--gc arena`, si no se ignora con
un aviso) detecta las infracciones de la regla durante el desarrollo: se
detiene en el propio almacenamiento con `ARENA ERROR: A VALUE MADE IN THE
OPEN ARENA / WAS STORED IN SOMETHING OLDER (--gc-check)`, con la dirección
del valor, la del contenedor (0 = una global) y dónde empieza la arena.
Comprueba los almacenamientos en globales, las escrituras en upvalues, todo
almacenamiento en tablas (`t[k]=v`, `t.k=v`, constructores, `rawset`,
`table.insert`, `add()` de PICO-8, ...; tanto el valor como la clave) y
`setmetatable`. Comprueba contra todas las arenas abiertas, no solo la más interna: un valor de una arena exterior guardado en una global (o en una tabla más antigua) con una arena interior abierta también se informa, y la dirección mostrada es el inicio de la arena a la que pertenece el valor. No comprueba las locales de funciones exteriores, y los
números, booleanos, nil, literales de cadena y funciones simples (que no son
closures) siempre pasan. Añade una llamada a cada uno de esos
almacenamientos (alrededor de un 9 % más de ciclos en un cartucho de PICO-8
con muchas tablas), por lo que está pensado para compilaciones de desarrollo.

### Marcado y barrido (`--gc marksweep`)

**`--gc marksweep`** (o `--#gc marksweep`) añade un recolector de basura: las
cadenas, tablas y closures a las que ya nada se refiere se liberan, sin
cambiar el programa. Está desactivado por defecto.

```lua
--#gc marksweep

function _update()
  local msg = "score: " .. score    -- una cadena nueva cada fotograma: se libera después
  ...
end
```

Una recolección se ejecuta al final de un fotograma (el bucle del juego,
`_update`/`_draw`, `TIC()`, `system.wait()`) cuando el programa ha reservado,
desde la anterior, tantas palabras como seguían en uso tras ella (como mínimo
65536 palabras, 256 KB), y también cuando una reserva se quedaría sin memoria:
así también se recolecta un `main()` que nunca espera. Solo si el montón sigue
lleno tras esa recolección aparece la pantalla roja de memoria agotada.

```lua
collectgarbage()              -- o "collect": una recolección completa ahora; 0
collectgarbage("count")       -- montón en uso, en KB (un float, como en Lua)
collectgarbage("step")        -- una recolección completa ahora; true
collectgarbage("stop")        -- sin recolecciones de fin de fotograma hasta "restart"
collectgarbage("restart")
collectgarbage("isrunning")   -- false tras "stop"
```

`collectgarbage()` necesita `--gc marksweep`; en otros modos es un error de
compilación (salvo que el programa defina su propio `collectgarbage`). La
opción debe ser un literal de cadena; opciones de Lua como `"incremental"`,
`"generational"` o `"setpause"` no existen. `"stop"` solo detiene las
recolecciones de fin de fotograma: una reserva que fallaría sigue recolectando
antes.

**Cómo funciona.** Cada bloque del montón lleva una cabecera de 2 palabras
(una palabra de control y su tamaño con unos bits de estado), así que el
montón es una fila de bloques que el recolector puede recorrer. *Marcado*:
desde las raíces -- cada palabra fija de RAM bajo el montón (globales, locales
del nivel del fragmento, los punteros propios del runtime) y toda la pila
(locales, temporales y los registros, que el recolector apila primero) --,
cada palabra que parece una referencia a un bloque (una tabla, una cadena en
RAM, el registro de un closure o la dirección cruda de un bloque) marca ese
bloque, y las palabras de cada bloque marcado se examinan igual. El
recolector es *conservador*: no sabe qué palabras son referencias, así que un
número que casualmente tiene el patrón de bits de la dirección de un bloque lo
mantiene vivo. Eso solo puede retener algo de basura; nunca libera nada en
uso. *Barrido*: una pasada por el montón convierte cada tramo de bloques sin
marcar en un único bloque libre (los vecinos se unen) en las mismas listas
libres que usa `__mfree`, y un tramo que acaba en la cima del montón la baja.

**Costes.** 2 palabras por bloque reservado (los bloques tienen al menos 2
palabras), un montón que empieza en la palabra 256 o más arriba, y unas
instrucciones más por reserva. Una recolección tarda en proporción a los
datos vivos más una pasada por el montón; en el fotograma en que se ejecuta,
se suma a su trabajo. Las tablas, closures y cadenas nunca se mueven, así que
las referencias siguen siendo válidas.

**Las arenas y el recolector son alternativas**: `--gc` toma un solo modo, y
`arena.*` es un error de compilación con `--gc marksweep`. `--gc-check` es de
las arenas y se ignora con un aviso. Para probar el propio recolector,
**`--gc-stress`** (con `--gc marksweep`) recolecta antes de cada reserva: muy
lento, pero una referencia que el recolector no ve se nota enseguida.

La línea de órdenes tiene prioridad sobre la pista, y un modo
desconocido es un error. El modo por defecto puede cambiarse al compilar
(`-DV32LUA_DEFAULT_GC=1` para arenas, `2` para marcado y barrido, y
`V32LUA_DEFAULT_GC_CHECK`, en `inc/config.h`).

**Medir el montón.** v32sim 20261124-dev y posteriores pueden vigilar el
montón mientras corre un cartucho: `v32sim --heap=PROG.asm PROG.v32`, o sin
pantalla `v32orun --heap -a PROG.asm PROG.vbin`. Ambos imprimen las mismas
líneas:

```
HEAP F<n> ptr=0x... used=N peak=N free=N blocks=N floor=0x... pin=0x... depth=N stack=...|-
HEAP PEAK used=N ptr=0x... frame=F
HEAP END ptr=0x... used=N peak=N free=N blocks=N frame=F ...
```

`used` es la cima del montón menos `HEAP_START`, así que también cuenta los
bloques que esperan en las listas libres; `free`/`blocks` suman esas listas
(bloques que las tablas dejaron al crecer, a la espera de reutilizarse), de
modo que `used - free` es la memoria realmente en uso. `floor`, `pin`,
`depth` y `stack` aparecen con `--gc arena`. Con `--gc marksweep`, `used`
cuenta también las cabeceras de 2 palabras de los bloques, y `free` es lo
que la última recolección (o `__mfree`) dejó en las listas libres. `free=? blocks=?` significa que
una lista parecía corrupta: avísenos. La numeración de fotogramas difiere:
v32sim cuenta desde el encendido (con los fotogramas de la BIOS) y v32orun
sin pantalla desde 0.

Un `used - free` que sube fotograma tras fotograma es una fuga. En modo
arena, busque un `pin=` que no deja de subir (una tabla anterior que crece
dentro del arena) o un `depth=` mayor que 0 al final de un fotograma (un
arena que nunca se liberó). El pico indica cuánto montón necesita un nivel
o un menú.

## 8. Modo entero (`--int`)

Por defecto cada número de v32lua es un float de 32 bits, como en el resto
de este manual. `--int` (o una pista `--#int` en el código; `--float`
anula la pista) compila el programa con **números enteros**: un número es
un entero de 32 bits en complemento a dos, y un float solo existe donde el
programa lo pide. El modo float no cambia: sin `--int` el compilador
escribe exactamente el mismo ensamblador que antes.

```
v32lua --int game.lua -o game.asm
```

El modo entero es para la API nativa de Vircon32. Los programas PICO-8 y
TIC-80 necesitan floats y se rechazan con `--int`.

**Rango.** Los enteros van de `math.mininteger` (-2147483648) a
`math.maxinteger` (2130706431, `0x7EFFFFFF`). Las palabras `0x7F000000` a
`0x7FFFFFFF` guardan cadenas, tablas, funciones, `nil` y booleanos, así
que un número ahí no se lee como número. Un literal en ese rango da un
aviso; la aritmética da la vuelta en 32 bits como `IADD`/`IMUL` y también
puede caer ahí. El caso habitual es un color: un alfa de exactamente 127 da
`0x7Fxxxxxx`. `rgba()` convierte ese alfa en 126 en modo entero; un programa
que empaqueta los colores por su cuenta (`a << 24 | ...`) debe hacer lo mismo.
`math.huge` es `math.maxinteger`. Los literales se toman
módulo 2^32: `0xFFFFFFFF` es -1, `0x80000000` es `math.mininteger`.

**De dónde salen los floats.** Un valor es float cuando el programa lo dice:

- un literal float (`1.5`, `2.0`, `1e3`), `float(x)` o `asfloat(n)`;
- `math.sin`, `cos`, `tan`, `asin`, `acos`, `atan`, `atan2`, `sqrt`,
  `exp`, `log`, `log10`, `pow`, `deg`, `rad`, `sinh`, `cosh`, `tanh`,
  `ldexp`, `math.pi`, `math.e` y `math.random()` sin argumento;
- leer un puerto float: `ioports.gpu.scaleX`, `scaleY`, `angle`,
  `ioports.spu.volume`, `chanvolume`, `chanspeed`;
- aritmética o una comparación con un operando float (`n * 0.5`);
- `cond and x or y` cuando `x` e `y` son números que el compilador reconoce (literales, aritmética, floats)
  y uno de ellos es un float (`big and n * 0.5 or 1`);
- un local que recibe un float (`local speed = 1.5`), y un `for` numérico
  cuyo inicio, límite o paso es float.

En todo lo demás el valor es entero. Un float que se guarda en una
global, una tabla, un local entero, un argumento o un valor devuelto se
**trunca hacia cero** (como `int x = 2.7;` en C): globales, tablas,
parámetros y resultados siempre guardan enteros. `int(x)` trunca
explícitamente, `asint(x)` da los bits de un float y `asfloat(n)` lee
unos bits como float. `tostring`, `print`, `..` y `%f`, `%e`, `%g` y `%s`
de `string.format` muestran un float con su parte decimal
(`string.format("%.2f", float(1) / 3)` es `"0.33"`; para un argumento
float solo se conservan la marca `-` y el ancho).

**Aritmética.** Con dos enteros, `/` divide y trunca hacia cero (`-7 / 2`
es -3, como en C); `//` redondea hacia abajo (-4) y `%` es el módulo de
Lua (`-7 % 3` es 2). `x / 0` y `x // 0` dan `math.maxinteger`
(`math.mininteger` si `x` es negativo) y `x % 0` da 0 en vez de un error.
`^` es una potencia entera (`2 ^ 10` es 1024; un exponente negativo da
`1 / x^n` truncado). Los operadores de bits usan los 32 bits y dan
resultados con signo (`~0` es -1). `math.floor` y `math.ceil` de un
entero lo devuelven, de un float redondean primero; `math.abs`, `min`,
`max` y `fmod` trabajan con enteros (con floats si un argumento es
float); `math.random(n)` y `math.random(m, n)` dan enteros. `math.modf` y
`math.frexp` son errores de compilación. `tonumber("1.5")` es 1.

**Tablas.** Una clave entera va directa a la parte de array, sin
conversión; una clave float se trunca (`t[2.5]` es `t[2]`).

**La API de Vircon32.** Las lecturas y escrituras de `ioports`, la
tarjeta de memoria, `system.date`/`time`, `system.frames`/`cycles` y
`color()` toman y dan enteros directamente. Las funciones de dibujo,
sonido y entrada (`spr`, `rect`, `rectfill`, `btn`, `key`, `mouse`,
`kbd.*`, `music.*`, `sfx.*`, `tilemap.*`,
`ioports.gpu.clear`/`draw`/`blending`, ...) trabajan con floats
por dentro: un argumento entero se convierte en la llamada (exacto hasta
2^24) y sus resultados vuelven como enteros. `rgba()` limita un
componente entero a 0-255 con dos instrucciones enteras (`IMAX`/`IMIN`,
sin conversión); un componente float (`rgba(0.5 * x, ...)`) se limita y
trunca en float como antes. El resultado es el mismo.

**Memoria.** `--gc none`, `arena` y `marksweep` funcionan. El recolector
de marcado y barrido trata un número que coincide con la dirección de un
bloque del montón como una referencia (es conservador), así que ese
bloque vive hasta que el número cambie. `collectgarbage("count")` da KB
enteros.
En modo entero una recolección es más rápida que en modo float: las tablas
de números pequeños se saltan de ocho en ocho palabras, así que un programa
cuyos datos vivos son sobre todo números (un mapa de casillas) se detiene
menos de la mitad del tiempo.

**A tener en cuenta.** El código `__rawasm__` ve enteros, no floats. Las
funciones Lua reciben parámetros enteros, así que los envoltorios al
estilo C de `lib/math.lua` (`sin(x)` que llama a `math.sin(x)`) truncan
un argumento float; llame a `math.*` directamente. Un programa se puede
probar en los dos modos con el ejecutor de pruebas:
`EXTRA_CFLAGS=--int ../run_tests.sh FILE.lua` (añada `OPT="v32opt -L lua -O3"`
para pasarlo también por el optimizador).

**El optimizador.** v32opt 20261214-dev lee el `num=int` de la línea
`;@hints` y quita las comprobaciones de número enteras que puede probar
innecesarias (el valor sale de un contador de bucle con límites conocidos,
de una constante pequeña, de una comprobación anterior, ...). La aritmética
entera da la vuelta en la CPU, así que por defecto un resultado que pueda
dar la vuelta hasta los valores encajonados (`0x7F000000`-`0x7FFFFFFF`)
conserva su comprobación. Si su programa nunca se sale de
`math.mininteger`..`math.maxinteger` (sin hashes ni generadores aleatorios
que cuenten con el desbordamiento), `v32opt -L lua -O3
-fint-assume-no-tag-wrap` quita más comprobaciones; la opción está
desactivada en todos los niveles. En los guiones de construcción:
`V32OPT_FLAGS="-O3 -fint-assume-no-tag-wrap" ./Make.sh`.
