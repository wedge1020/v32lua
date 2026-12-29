# Utiliser v32lua : d'un fichier .lua à une cartouche

Cette page parcourt la construction d'une cartouche : la ligne de
commande, les indications `--#` qui décrivent la cartouche, le fichier XML
qu'écrit le compilateur et les outils Vircon32 qui terminent le travail.
Le langage et l'API sont décrits dans le [README](../README.fr.md) et dans
[API.fr.md](API.fr.md).

*Aussi en : [English](USAGE.md) | [Español](USAGE.es.md)*

---

## 1. Compiler

```bash
v32lua -o obj/game.asm game.lua
```

Cela écrit trois fichiers, l'un à côté de l'autre (plus les scripts de compilation, [section 6](#6-scripts-de-compilation--makesh-et-makebat)) :

* `obj/game.asm` — le programme, en assembleur Vircon32 ;
* `obj/game.xml` — la définition de cartouche que lit `packrom` ;
* `obj/gameOpt.xml` — la même cartouche pour une compilation avec
  l'[optimiseur](#5-facultatif--loptimiseur) (elle pointe vers `gameOpt.vbin`).

Sans `-o`, la sortie est `game.asm` (et `game.xml`, `gameOpt.xml`) à côté
du source.
Lancez `v32lua --help` pour voir toutes les options ; les plus courantes :

| Option | Effet |
|---|---|
| `-o FICHIER` | Fichier assembleur de sortie. Les dossiers manquants au-dessus sont créés (`-o obj/game.asm` crée `obj/`). |
| `-b` | Construit une **BIOS** Vircon32 au lieu d'une cartouche : exige `function error_handler()` (la console l'exécute lors d'une erreur matérielle du processeur), exactement une `--#texture` et exactement un `--#sound` (règle de `packrom`, vérifiée à la compilation) ; le XML reçoit `<rom type="bios">` et les scripts de compilation utilisent `v32lua -b` / `assemble -b`. API native vircon32 uniquement. |
| `-g` | Écrit aussi `FICHIER.debug`, qui associe les lignes d'assembleur aux lignes Lua (pour v32sim). |
| `-w` | Aucun avertissement. |
| `-v` | Affiche les étapes du compilateur pendant qu'il travaille. |
| `--api pico8\|tic80\|vircon32` | Choisit l'API ; par défaut, elle est détectée d'après le fichier (`.p8`, `.tic`) ou le source. |
| `--title "TEXTE"` | Titre de la cartouche (le XML contient au plus 63 octets, la limite de `packrom` ; au-delà, il est coupé). |
| `--titleopt "TEXTE"` | Titre de la cartouche optimisée (`gameOpt.xml`) ; par défaut, le titre suivi de ` [optimized]`. |
| `--no-diff-opt-title` | Donne à la cartouche optimisée le même titre qu'à la normale. |
| `--assembler NOM` | L'assembleur que lancent les scripts de construction (par défaut : l'indice `--#assembler`, sinon `assemble` ; p. ex. `v32as` ; `--v32as` équivaut à `--assembler v32as`). `ASSEMBLER` dans l'environnement des scripts le remplace. |
| `--no-build-scripts` | N'écrit pas `Make.sh` / `Make.bat` ([section 6](#6-scripts-de-compilation--makesh-et-makebat)). |
| `--rate 11025\|22050\|44100` | Fréquence d'échantillonnage du son produit à partir d'une cartouche PICO-8 ou TIC-80. |
| `--bezel FICHIER`, `--no-bezel` | Panneaux latéraux PICO-8 : vos propres images, ou aucun. |
| `--fast-circles` | PICO-8/TIC-80 : dessine plus vite les grands cercles pleins (bords légèrement différents). |
| `--gc none\|arena` | Gestion du tas ([section 7](#7-gestion-du-tas---gc)) : `none` (par défaut) n'a pas de ramasse-miettes (il ne réutilise que les blocs que les tables laissent en grandissant) ; `arena` ajoute `arena.mark()` / `arena.release(m)`, qui libèrent d'un coup tout ce qui a été alloué entre les deux. |
| `--gc-check` | Avec `--gc arena` : s'arrête quand une valeur créée dans une arène ouverte est rangée dans quelque chose qui lui survit. Pour les compilations de développement. |
| `--allow-float-as-clearcolor` | Un nombre Lua donné à `ioports.gpu.clear` ou au `cls()` TIC-80 garde ses bits float32 comme couleur d'effacement, comme les anciennes versions (effacement translucide = traînée de flou). Désactivé par défaut. |
| `--xml-preserve-paths` | Conserve dans le XML les chemins de `--#texture`/`--#sound` tels qu'écrits et écrit le XML dans le dossier du projet, à côté de la source ou dans son parent quand la source est dans `src/` et la sortie dans un dossier voisin comme `obj/` ([section 3](#3-le-xml-de-la-cartouche)). |
| `--keyboard 0-3` | Port de manette d'un clavier v32kbd (`key()`, `keyp()`, `kbd.*`) ; 2 par défaut. Demande un périphérique v32io (voir plus bas). |
| `--mouse 0-3` | Port de manette d'une souris v32mouse (`mouse()`, `mouse.*`, `stat(32..34)` de PICO-8) ; 3 par défaut. Demande un périphérique v32io (voir plus bas). |
| `--tic80-commit` | TIC-80 : met en file les appels de dessin pendant que `TIC()` s'exécute et les dessine d'un coup à son retour, pour qu'un `TIC()` lent ne scintille pas ([TIC80.md](TIC80.md#flicker---tic80-commit)). |
| `--bdr-step N`, `--skip-fn NOMS`, `--hook-fn FN=CROCHET` | TIC-80 : n'appelle `BDR` que sur une ligne sur N ; compile des fonctions avec un corps vide ; appelle un crochet au début d'une fonction. Comme les indications `--#` ([TIC80.md](TIC80.md)). |
| `--no-direct-calls`, `--no-inline` | Options de débogage : appelle les fonctions nommées par `__builtin_exec` comme avant ; ne développe jamais sur place une petite fonction `return <expr>`. |
| `--no-hints` | Laisse hors du `.asm` les indications `;@` pour v32opt ([HINTS.md](HINTS.md)). |
| `--no-runtime-trim` | Garde toute la bibliothèque du runtime dans le `.asm`. Par défaut, seules les routines et données du runtime que le programme peut atteindre sont gardées ([plus bas](#ce-que-le-runtime-ajoute)). |
| `--runtime-trim-stats` | Affiche sur stderr la part du runtime gardée. |
| `--version`, `--help` | Version, utilisation. |

> **Le clavier et la souris demandent un périphérique v32io.** Vircon32
> n'a que des manettes. Un programme qui utilise les fonctions clavier ou
> souris ne reçoit d'entrées que s'il tourne avec l'**adaptateur
> matériel v32io** (un clavier ou une souris USB que l'ordinateur voit
> comme une manette ; n'importe quel émulateur Vircon32) ou avec un
> **émulateur modifié** qui lit le clavier et la souris de l'ordinateur
> (la [branche `v32io`](https://github.com/wedge1020/ComputerSoftware/tree/v32io)
> de wedge1020/ComputerSoftware, ou l'émulateur d'origine avec les
> correctifs v32io). Sinon, il tourne sans aucune entrée clavier ni
> souris. Voir
> [API.fr.md](API.fr.md#clavier-et-souris--ce-quil-faut-v32io).

### Ce que le runtime ajoute

Chaque programme reçoit les parties de la bibliothèque du runtime
(`src/runtime/*.s` : l'allocateur, les tables, les chaînes, `print`,
`tostring`, les routines de l'API...) qu'il utilise, et rien d'autre. Le
compilateur émet le runtime puis ne garde que les routines et données que
le code du programme atteint, directement ou par d'autres routines du
runtime, comme un éditeur de liens écarte les objets inutilisés. Un
programme qui ne fait que de l'arithmétique et range des nombres emporte
environ 300 instructions du runtime au lieu d'environ 7000 ; un programme
qui utilise tables et chaînes en emporte à peu près la moitié. Les
routines gardées sont inchangées : le programme exécute les mêmes
instructions à la même vitesse. Le `.asm` indique dans un commentaire
au-dessus du runtime la part gardée ; `--runtime-trim-stats` l'affiche et
`--no-runtime-trim` garde tout (pour comparer, ou pour lire tout le
runtime dans la sortie).

## 2. Décrire la cartouche avec les indications `--#`

Les lignes qui commencent par `--#` sont des commentaires Lua ordinaires,
que le compilateur lit comme des réglages de cartouche. Placez-les en
haut du fichier.

| Indication | Signification |
|---|---|
| `--#title "Texte"` | Titre de la cartouche. |
| `--#titleopt "Texte"` | Titre de la cartouche optimisée. Sans elle : le titre suivi de ` [optimized]`. |
| `--#no-diff-opt-title` | La cartouche optimisée garde le même titre que la normale (un `--#titleopt` explicite l'emporte toujours). |
| `--#assembler "v32as"` | L'assembleur que lancent les scripts de construction, sauf si `--assembler` est donné (`ASSEMBLER` dans leur environnement l'emporte toujours). |
| `--#version "1.2"` | Version de la cartouche. |
| `--#texture NOM "chemin/image.png"` | Ajoute une texture. `NOM` devient une globale contenant son numéro de texture (0, 1, 2, … dans l'ordre). |
| `--#sound NOM "chemin/son.wav"` | Ajoute un son. `NOM` contient son numéro de son (0, 1, 2, …). |
| `--#tone NOM "chemin/morceau.tone"` | Musique et effets sonores en notes (V32SYNTH) : `synth.play(NOM.song)`. Voir [V32SYNTH.md](V32SYNTH.md) et [API.fr.md](API.fr.md#synthétiseur-de-sons--synth). Le compilateur écrit un petit `.vsnd` par forme d'onde à côté de l'assembleur et l'ajoute au XML. |
| `--#tilemap NOM "chemin/carte.csv"` | Intègre une carte de tuiles au programme ; aussi `"chemin/carte.tmx" ["Calque"]`, un calque d'une carte Tiled, ou `"chemin/carte.vmap" LARGEUR [HAUTEUR]`, un fichier de `tiled2vircon` (voir [API.fr.md](API.fr.md#tilemap--tilemap)). Le chemin est relatif au dossier du fichier source compilé, comme les chemins des textures et des sons (et non au répertoire courant). |
| `--#include "fichier.lua"` | Insère ici un autre fichier source. |
| `--#api "pico8"` / `"tic80"` / `"vircon32"` | Choisit l'API, avec les mêmes valeurs que `--api` (`native` et `v32` signifient aussi `vircon32`). |
| `--#p8 "cart.p8"` | PICO-8 : utilise les sprites, les drapeaux et la carte d'un fichier `.p8`. |
| `--#rate 22050`, `--#bezel off`, `--#fast-circles`, `--#keyboard 2`, `--#mouse 3`, `--#gc arena`, `--#gc-check` | Comme les options de la ligne de commande, qui ont priorité. |
| `--#allow-float-as-clearcolor` | Comme l'option de la ligne de commande. |

```lua
--#title "Space Invaders Vircon32"
--#version "1.2"

--#texture bg_space   "assets/textures/background.png"   -- texture 0
--#texture spr_player "assets/textures/ship.png"         -- texture 1

--#sound sfx_laser  "assets/sounds/laser.wav"             -- son 0
--#sound bgm_stage1 "assets/music/stage1.wav"             -- son 1

function main()
    ioports.gpu.texture = bg_space
    ioports.gpu.clear()
    music.play(bgm_stage1, 0, true)          -- canal 0, en boucle
    while true do
        if btnp(5) then sfx.play(sfx_laser) end   -- bouton A
        system.wait()
    end
end
```

Les noms des ressources sont définis avant l'exécution de `init()` ou de
`main()`.

**Une directive que le compilateur ne peut pas lire est signalée, jamais
ignorée en silence.** Les chemins et les titres demandent des **guillemets
doubles** : `--#texture bg "bg.png"`, pas `--#texture bg bg.png` ni
`--#texture bg 'bg.png'`.

* Un `--#texture`, `--#sound`, `--#tilemap` ou `--#include` illisible est une
  **erreur** (il manquerait une ressource à la cartouche, ses numéros seraient
  décalés ou du code manquerait) :
  `--#texture: cannot read the hint '--#texture bg 'bg.png''; expected --#texture NAME "path" (a name, then the path in double quotes; single quotes and bare paths are not accepted)`
  (les messages du compilateur sont en anglais).
* Un `--#title`/`--#titleopt` sans texte entre guillemets, une directive qui
  demande une valeur et n'en a pas (`--#rate`) et un nom de directive inconnu
  sont des **avertissements**, et la directive est ignorée :
  `--#title: expected the text in double quotes, e.g. --#title "My Game"; hint ignored`,
  `--#rate: missing value; hint ignored`, `unknown hint '--#foo' ignored (known hints: ...)`.
  Pour écrire un commentaire ordinaire qui commence par des tirets et un dièse,
  mettez une espace après les tirets (`-- #...`) ; les bandeaux `--###...` ne sont pas signalés.

## 3. Le XML de la cartouche

`packrom` lit tous les chemins du XML **relativement au fichier XML
lui-même**. `v32lua` écrit donc le XML à côté du fichier de `-o` et n'y
place que des noms de fichiers. Pour l'exemple ci-dessus, `obj/game.xml`
est :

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

Le XML nomme les fichiers convertis : `.vtex` pour chaque texture et
`.vsnd` pour chaque son, avec le nom du fichier de l'indication et sans son
dossier. L'ordre des entrées est celui des indications, ce qui fait de
`bg_space` la texture 0, et ainsi de suite. Les fichiers `.vbin`, `.vtex`
et `.vsnd` sont attendus **à côté du XML**, ici dans `obj/` (la section
suivante les y convertit). Tout étant relatif au XML, le projet peut être
construit depuis n'importe quel dossier, sans rien déplacer ni modifier à
la main.

**Mêmes noms dans des dossiers différents.** Si deux ressources se
réduisent au même nom, la première le garde et chaque suivante ne garde que
les dossiers nécessaires pour être unique : `textures/ship.png` suivi de
`textures/extra/ship.png` donne `ship.vtex` et `extra/ship.vtex`, le second
étant attendu dans `obj/extra/`. Seules deux ressources dont les chemins
complets se réduisent au même nom (ne différant que par l'extension, par
exemple) provoquent encore un avertissement.

**Le jumeau de l'optimiseur.** À côté de `obj/game.xml`, le compilateur
écrit aussi `obj/gameOpt.xml`, identique sauf `<binary path="gameOpt.vbin" />`
et le titre, pour la compilation optimisée de la
[section 5](#5-facultatif--loptimiseur). Il est écrit que vous utilisiez
l'optimiseur ou non.

**Le titre de la cartouche optimisée.** Pour distinguer les deux cartouches
sur une carte mémoire ou dans un menu, le titre du jumeau est le titre
normal suivi de ` [optimized]` (`Space Invaders Vircon32 [optimized]`).
Choisissez le vôtre avec `--#titleopt "Texte"` (ou `--titleopt "Texte"`, qui
l'emporte sur l'indication), ou gardez les deux titres identiques avec
`--no-diff-opt-title` (ou l'indication `--#no-diff-opt-title`). Un
`titleopt` explicite l'emporte toujours sur `no-diff-opt-title`.

**`--xml-preserve-paths`** rétablit les chemins tels qu'écrits dans les
indications (`assets/textures/ship.vtex`) et écrit le XML dans le *dossier du
projet* au lieu de le placer à côté de la sortie : le répertoire du fichier
*source* (le point de référence des indications elles-mêmes) — ou son parent,
quand la source est dans un dossier nommé `src` et la sortie dans un dossier
voisin comme `obj/`. Ainsi, `-o obj/game.asm src/game.lua` donne `game.xml` et
`gameOpt.xml` à côté de `src/` et de `obj/`, au même endroit que les
[scripts de compilation](#6-scripts-de-compilation--makesh-et-makebat).
`<binary>` devient le chemin du `.vbin` relatif au XML (`obj/game.vbin`) et,
le XML ayant monté d'un niveau, les chemins des indications sont rebasés sur
lui (`src/assets/textures/ship.vtex`). Les ressources que le compilateur
génère lui-même (cartouches PICO-8 et TIC-80, ci-dessous) restent à côté de la
sortie ; elles sont donc elles aussi nommées par rapport au XML
(`obj/game_pico8.vtex`). Quand la source n'est pas dans `src/` (ou que la
sortie n'est pas dans un dossier voisin), le XML va dans le répertoire de la
source elle-même et les chemins restent exactement tels qu'écrits
(`../obj/game.vbin`). Utilisez-le quand vos ressources vivent déjà à côté du
code source et que vous voulez le XML là.

Avec `-b` (une compilation de BIOS) l'élément `<rom>` indique `type="bios"` au
lieu de `type="cartridge"` ; le reste du XML est identique. Une BIOS exige
exactement une `--#texture` et exactement un `--#sound` (règle de `packrom`, vérifiée à la compilation).

## 4. Convertir les ressources, assembler et empaqueter

Avec les [Vircon32 DevTools](https://github.com/vircon32/ComputerSoftware/releases) :

```bash
png2vircon assets/textures/background.png -o obj/background.vtex
png2vircon assets/textures/ship.png       -o obj/ship.vtex
wav2vircon assets/sounds/laser.wav        -o obj/laser.vsnd
wav2vircon assets/music/stage1.wav        -o obj/stage1.vsnd

assemble -o obj/game.vbin obj/game.asm
packrom obj/game.xml -o bin/game.v32
```

`bin/game.v32` tourne dans l'émulateur Vircon32 ou dans
[v32sim](https://github.com/wedge1020/v32sim). Pour `wav2vircon`, les sons
doivent être des fichiers WAV stéréo 16 bits à 44100 Hz.

Les cartouches PICO-8 et TIC-80 n'ont pas besoin de ressources propres :
le compilateur écrit lui-même leurs textures et leurs sons, à côté de la
sortie (`obj/game_pico8.vtex`, `obj/game_sfx00.vsnd`, ...), et les nomme
dans le XML.

## 5. Facultatif : l'optimiseur

[v32opt](https://github.com/wedge1020/v32opt) réécrit l'assembleur pour
qu'il s'exécute plus vite ; il se place entre la compilation et
l'assemblage :

```bash
v32opt -L lua -O3 -o obj/gameOpt.asm obj/game.asm
assemble -o obj/gameOpt.vbin obj/gameOpt.asm
packrom obj/gameOpt.xml -o bin/gameOpt.v32
```

`obj/gameOpt.xml` est le jumeau que le compilateur a déjà écrit (section 3),
donc rien n'est à modifier à la main. Les Makefiles des démos
(`demos/*/Makefile`, `demos/pico8/*/Makefile`, `demos/tic80/*/Makefile`) font tout cela, et construisent aussi la
cartouche optimisée quand `v32opt` est installé ; un échec dans les
étapes optimisées n'empêche pas de construire la cartouche normale.
Copiez-en un comme point de départ pour votre propre projet.

## 6. Scripts de compilation : `Make.sh` et `Make.bat`

Avec le XML, `v32lua` écrit les scripts de compilation traditionnels de
Vircon32, `Make.sh` (Linux/macOS) et `Make.bat` (Windows), afin qu'un projet
se compile en une seule commande même sans Makefile :

```bash
./Make.sh        # ou : Make.bat
```

Ils reprennent toutes les étapes des sections 1 à 5 pour ce projet, à partir
des mêmes informations que le XML : ils créent `obj/` et `bin/` (et tout
dossier nécessaire à une ressource), relancent `v32lua` avec les options
données, assemblent (`assemble`), convertissent chaque `--#texture` / `--#sound`
(`png2vircon` / `wav2vircon`) à l'endroit où le XML l'attend, puis empaquettent
avec `packrom` vers `bin/game.v32`. Chaque commande est suivie de `|| abort_build`
(`|| goto :failed` dans le fichier batch), et le script se termine par
`BUILD FAILED` ou `BUILD SUCCESSFUL`.

* **Ils vérifient les outils.** Si `v32lua`, `assemble`, `packrom` ou un convertisseur nécessaire au projet est introuvable, le script dit `ERROR: NAME is needed to build, but was not found in PATH` et s'arrête.
  La compilation optimisée (`v32opt`, `assemble`, `packrom` de `gameOpt.xml`
  vers `bin/gameOpt.v32`) ne s'exécute que si `v32opt` est trouvé ; sinon
  elle est ignorée et le script réussit quand même. Un échec dans les
  étapes optimisées n'est qu'un avertissement.
* **Trois variables contrôlent la compilation optimisée**, comme dans les scripts de v32as, v32cc et v32c++ : `V32OPT` nomme l'optimiseur (par défaut
  `v32opt`, pour un optimiseur absent du `PATH`), `V32OPT_FLAGS` ses options
  (par défaut `-O3` ; `-L lua` est toujours ajouté) et `NO_OPT` (n'importe
  quelle valeur) la saute : `V32OPT_FLAGS=-Os ./Make.sh`, `NO_OPT=1 ./Make.sh`
  (`set NO_OPT=1` avant `Make.bat`). Une compilation optimisée sautée ou
  échouée supprime aussi le `bin/gameOpt.v32` d'une compilation antérieure :
  le jumeau de `bin/` est donc toujours celui de cette compilation.
* **Où ils vont.** À côté du fichier source, ou dans son parent quand la
  source est dans un dossier nommé `src` et la sortie dans un dossier voisin
  (`src/game.lua` avec `-o obj/game.asm` les place dans le dossier du
  projet, pas dans `src/`). Tous les chemins sont relatifs au dossier du
  script, dans lequel il se place d'abord, il peut donc être lancé de
  n'importe où.
* **Vos propres scripts sont à l'abri.** Les premières lignes disent
  `Generated by v32lua`. Un `Make.sh` ou `Make.bat` sans cette marque n'est
  jamais écrasé (un avertissement le signale). Les scripts générés sont
  réécrits à chaque compilation : copiez-en un et retirez la marque pour
  garder vos modifications. La commande `v32lua` qu'ils contiennent passe
  `--no-build-scripts`, donc compiler depuis le script ne le réécrit pas.
* **Les options sont reprises.** `--api`, `--title`, `--titleopt`,
  `--no-diff-opt-title`, `--rate`, `--bezel`, `--no-bezel`, `--fast-circles`,
  `--gc`, `--gc-check`, `--allow-float-as-clearcolor`, `--keyboard`, `--mouse`,
  `--xml-preserve-paths` et `-w` sont répétées dans la ligne `v32lua` du
  script ; `-g` ajoute aussi `assemble -g program`, et `-b` (compilation de BIOS)
  est répété lui aussi et ajoute `assemble -b` (avec les deux : `assemble -b -g program`).
* **Les cartes Tiled** : un `.tmx` ou un `.vmap` nommé par `--#tilemap`
  est lu par le compilateur et ne demande aucune étape dans le script.
  `tiled2vircon` n'est pas lancé : créez d'abord les fichiers `.vmap`, ou ajoutez
  ces lignes à votre copie, avant la ligne `v32lua`.

`--no-build-scripts` désactive tout cela (la valeur par défaut peut aussi
être changée dans `inc/config.h`, `V32LUA_DEFAULT_BUILD_SCRIPTS`). Les
Makefiles des démos et les suites de tests l'utilisent, car ils compilent à
leur manière.

### Makefile, autres formats multimédia et messages

Ce qui suit fonctionne de la même façon dans les scripts de construction de v32as, v32cc, v32c++ et v32lua.

* **Quels scripts.** `--build-scripts=sh,bat,make` accepte n'importe lesquels des trois. `sh,bat` sont écrits par défaut. `--build-script-dir=DIR` (ou `--build-script-dir DIR`) les place ailleurs. `--title-opt` est accepté comme `--titleopt`. `-MD` / `-MF FICHIER` écrivent un fichier de dépendances pour make.
* **Le Makefile** (GNU make) reprend les étapes de `Make.sh` : `make` construit, `make clean` supprime ce qui a été construit. Il reconstruit ce qui a changé, en suivant le source, les fichiers `--#include`, ceux de `--#tilemap` et l'image du cadre (bezel). Un `Makefile` sans la marque `Generated by v32lua` n'est jamais remplacé.
* **Variables**, dans l'environnement de `Make.sh` / `Make.bat` ou sur la ligne de `make` : `V32LUA`, `PACKROM`, `PNG2VIRCON`, `WAV2VIRCON`, `MEDIACONV` et `V32OPT` désignent des programmes ; `V32OPT_FLAGS` remplace `-O3` ; `NO_OPT=1` saute la construction optimisée. `ASSEMBLER` désigne l'assembleur (par défaut `assemble`, ou ce que fixent `--assembler` / `--#assembler` ; `v32as` écrit les mêmes octets).
* **Textures et sons.** Les `.png` et `.wav` sont convertis par `png2vircon` et `wav2vircon` des DevTools ; [MEDIAtoVIRCON](https://github.com/wedge1020/MEDIAtoVIRCON) les remplace quand le convertisseur officiel est introuvable, ou toujours avec `FORCE_MEDIACONV=1`. Les autres formats (`.jpg`, `.gif`, `.bmp`, `.tga`, `.webp`, ... pour les textures ; `.mp3`, `.ogg`, `.flac`, `.opus`, ... pour les sons) sont convertis par `MEDIAtoVIRCON`, nécessaire seulement à un projet qui déclare un tel fichier. Dans une construction de BIOS, les sons qu'il convertit reçoivent `--bios` (la limite de son du BIOS). Un `.vtex` ou `.vsnd` ne demande aucune conversion.
* **Médias qui arrivent plus tard.** Un indice `--#sound` / `--#texture` peut nommer un fichier qui n'existe pas encore (`music/theme.m4a` pendant que la piste est composée) si un `.wav` / `.png` brut du même nom se trouve à côté. Les scripts choisissent alors au moment de la construction : le fichier média dès qu'il existe (via `MEDIAtoVIRCON`), le fichier brut jusque-là. `Make.sh` et `Make.bat` testent la présence du fichier ; le `Makefile` choisit la règle avec `$(wildcard ...)`, il suffit donc de déposer le nouveau fichier, sans relancer `v32lua` pour réécrire les scripts.
* **Noms identiques.** Deux fichiers qui donneraient le même fichier converti (`a.png` et `a.jpg` dans un dossier) deviennent `a.vtex` et `a_2.vtex`.
* **Une étape optimisée qui échoue** est un avertissement, et la cartouche normale est tout de même construite (`make` continue aussi). L'ancien `bin/NOMOpt.v32` est supprimé.

Les messages :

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

## 7. Gestion du tas (`--gc`)

Par défaut (`--gc none`) le tas est un allocateur linéaire sans
ramasse-miettes : chaque chaîne, table et closure créée reste jusqu'à la
réinitialisation de la console, donc un jeu qui en crée de nouvelles à chaque
image finira par manquer de mémoire (un écran rouge « out of memory »). Le
remède habituel est de réutiliser les tables. La seule chose que le runtime
libère, dans tous les modes `--gc`, est la poubelle qu'il connaît : quand une
table dépasse sa partie tableau ou sa partie hachage, l'ancien bloc passe à
une liste libre (`__mfree`) et les allocations suivantes de tout type
(chaînes, tables, closures) le réutilisent, premier ajustement par classe de
taille ; `tostring(nombre)` rend aussi la fin inutilisée de son tampon de
texte, et ne garde donc qu'environ 5 mots au lieu de 48. Une table qui grandit
élément par élément jusqu'à 64 coûte environ 75 mots de tas au lieu
d'environ 128. Le coût est de 23 mots de RAM et 2 instructions par allocation tant que
rien n'a été libéré. Les tables, chaînes et closures mortes ne sont toujours
pas libérées, et `stat(0)` en mode PICO-8 indique toujours le sommet du tas :
les mots réutilisables y comptent comme utilisés. Les alternatives facultatives sont
**`--gc arena`** (vous posez une marque, allouez librement, puis libérez en
une fois tout ce qui a été alloué depuis la marque) et **`--gc marksweep`**
(un ramasse-miettes libère ce que le programme ne peut plus atteindre ; voir
[plus bas](#marquage-et-balayage---gc-marksweep)).

```lua
local m = arena.mark()   -- ouvre une arène : renvoie le sommet actuel du tas
-- ... allouez librement : chaînes, tables, closures ...
arena.release(m)         -- libère tout ce qui a été créé depuis la marque m
                         -- (et ferme toutes les arènes ouvertes après)
arena.used()             -- mots du tas utilisés en ce moment
```

`arena.*` fonctionne dans tous les modes d'API (natif, PICO-8, TIC-80) et
demande `--gc arena` (ou `--#gc arena`) ; sans cela, utiliser `arena.*` est
une erreur de compilation. Les marques s'imbriquent, 16 ouvertes au plus à la
fois ; libérer une marque extérieure ferme aussi les intérieures. Libérer
quelque chose qui n'est pas une marque ouverte (jamais ouverte, ou déjà
libérée) ou ouvrir une 17e marque arrête le programme sur un écran rouge
`ARENA ERROR`. Mark, release et used coûtent quelques instructions chacun, et
le temps d'un release ne dépend pas de la quantité allouée. Avec
`--gc arena`, la réutilisation des blocs s'interrompt tant qu'une arène est
ouverte (les objets créés dans une arène doivent se trouver au-dessus de sa
marque) et un bloc libéré dans une arène ouverte n'est pas conservé, puisque
le release le libère de toute façon ; les blocs libérés hors des arènes, ou
sous la marque ouverte la plus extérieure, sont réutilisés dès qu'aucune
arène n'est ouverte. Sans `--gc arena`, il n'y a pas d'arènes et le tas ne
réutilise que les blocs devenus trop petits.

```lua
--#gc arena

function _draw()
  local m = arena.mark()
  cls()
  print("score: " .. score .. "  " .. tostring(time()), 4, 4, 7)  -- chaînes temporaires
  arena.release(m)            -- toutes libérées d'un coup
end
```

Dans un programme Vircon32 natif, enveloppez de la même façon le corps de la
boucle de `main`, autour du travail fait avant `system.wait()`.

Avec `--tic80-commit`, les appels de dessin faits par `TIC()` sont mis en
file et rejoués quand elle se termine, et un `print()` en file pointe encore
sur sa chaîne. Libérer une arène à l'intérieur de `TIC()` libère ces chaînes
avant qu'elles soient dessinées. Libérez plutôt l'arène de l'image
*précédente* au début du `TIC()` suivant, quand la file a été dessinée :

```lua
--#gc arena
local frame_mark
function TIC()
  if frame_mark then arena.release(frame_mark) end
  frame_mark = arena.mark()    -- un nombre : il peut rester dans un upvalue
  cls(0)
  print("t=" .. time(), 4, 4)
end
```

**Ce qui est sûr automatiquement.** Une table créée *avant* l'arène qui
grandit *dans* l'arène (`bullets[#bullets+1] = b` sur une liste durable, une
nouvelle clé dans une ancienne table) voit son nouveau stockage *épinglé*
(pinned) : le release conserve le tas jusqu'à ce bloc, si bien que l'ancienne
table ne pointe jamais vers de la mémoire libérée. Le prix : le reste des
déchets de l'arène sous le bloc épinglé reste alloué (au plus l'équivalent
d'une arène par épinglage, et les tables grandissent par doublement, donc les
épinglages sont rares). Les tampons durables du runtime lui-même (RAM émulée
de PICO-8 et TIC-80, tampons `pmem` et de banques de TIC-80, une tilemap
promue) sont toujours épinglés.

**La règle.** Une valeur créée dans l'arène ne doit pas être référencée,
après le release, par quoi que ce soit qui survive à l'arène : une globale,
une table créée avant la marque, un upvalue (variable locale capturée)
déclaré avant la marque, ou une locale d'une fonction englobante. Cette
référence pointerait vers de la mémoire libérée (valeurs aberrantes, plantages).
Créez les choses durables avant la marque ou hors de l'arène, copiez ce qui
doit survivre (par exemple un nombre plutôt qu'une chaîne), ou ne mettez pas
ce code dans une arène.

**`--gc-check`** (ou `--#gc-check` ; seulement avec `--gc arena`, sinon
ignoré avec un avertissement) détecte les violations de la règle pendant le
développement : il s'arrête au stockage fautif avec `ARENA ERROR: A VALUE
MADE IN THE OPEN ARENA / WAS STORED IN SOMETHING OLDER (--gc-check)`, avec
l'adresse de la valeur, celle du conteneur (0 = une globale) et le début de
l'arène. Il vérifie les stockages dans les globales, les écritures dans les
upvalues, tout stockage dans une table (`t[k]=v`, `t.k=v`, constructeurs,
`rawset`, `table.insert`, `add()` de PICO-8, ... ; la valeur comme la clé) et
`setmetatable`. Il vérifie toutes les arènes ouvertes, pas seulement la plus interne : une valeur d'une arène extérieure rangée dans une globale (ou une table plus ancienne) pendant qu'une arène intérieure est ouverte est aussi signalée, et l'adresse affichée est le début de l'arène à laquelle la valeur appartient. Il ne vérifie pas les locales des fonctions englobantes, et
les nombres, booléens, nil, littéraux de chaîne et fonctions simples (non
closures) passent toujours. Il ajoute un appel à chacun de ces stockages
(environ 9 % de cycles en plus dans une cartouche PICO-8 riche en tables) :
il est donc destiné aux compilations de développement.

### Marquage et balayage (`--gc marksweep`)

**`--gc marksweep`** (ou `--#gc marksweep`) ajoute un ramasse-miettes : les
chaînes, tables et closures que plus rien ne référence sont libérées, sans
changer le programme. Il est désactivé par défaut.

```lua
--#gc marksweep

function _update()
  local msg = "score: " .. score    -- une nouvelle chaîne à chaque image : libérée plus tard
  ...
end
```

Une collecte a lieu en fin d'image (la boucle de jeu, `_update`/`_draw`,
`TIC()`, `system.wait()`) dès que le programme a alloué, depuis la
précédente, autant de mots qu'il en restait en usage après elle (au moins
65536 mots, 256 Ko), et aussi quand une allocation manquerait de mémoire :
un `main()` qui n'attend jamais est donc collecté lui aussi. L'écran rouge de
mémoire épuisée n'apparaît que si le tas est encore plein après cette
collecte.

```lua
collectgarbage()              -- ou "collect" : une collecte complète maintenant ; 0
collectgarbage("count")       -- tas utilisé, en Ko (un float, comme en Lua)
collectgarbage("step")        -- une collecte complète maintenant ; true
collectgarbage("stop")        -- plus de collecte en fin d'image jusqu'à "restart"
collectgarbage("restart")
collectgarbage("isrunning")   -- false après "stop"
```

`collectgarbage()` demande `--gc marksweep` ; dans les autres modes c'est une
erreur de compilation (sauf si le programme définit son propre
`collectgarbage`). L'option doit être un littéral de chaîne ; les options de
Lua comme `"incremental"`, `"generational"` ou `"setpause"` n'existent pas.
`"stop"` n'arrête que les collectes de fin d'image : une allocation qui
échouerait collecte toujours d'abord.

**Fonctionnement.** Chaque bloc du tas porte un en-tête de 2 mots (un mot de
contrôle et sa taille avec quelques bits d'état) : le tas est une rangée de
blocs que le ramasse-miettes peut parcourir. *Marquage* : à partir des
racines -- chaque mot fixe de RAM sous le tas (globales, locales du niveau du
fragment, pointeurs propres au runtime) et toute la pile (locales,
temporaires et les registres, que le ramasse-miettes empile d'abord) --,
chaque mot qui ressemble à une référence à un bloc (une table, une chaîne en
RAM, l'enregistrement d'une closure ou l'adresse brute d'un bloc) marque ce
bloc, et les mots de chaque bloc marqué sont examinés de la même façon. Le
ramasse-miettes est *conservateur* : il ne sait pas quels mots sont des
références, donc un nombre qui a par hasard le motif binaire de l'adresse
d'un bloc garde ce bloc en vie. Cela peut seulement retenir un peu de
déchets ; rien d'utilisé n'est jamais libéré. *Balayage* : un passage sur le
tas transforme chaque suite de blocs non marqués en un seul bloc libre (les
voisins fusionnent) dans les mêmes listes libres que `__mfree`, et une suite
qui finit au sommet du tas l'abaisse.

**Coûts.** 2 mots par bloc alloué (un bloc fait au moins 2 mots), un tas qui
commence au mot 256 ou plus haut, et quelques instructions de plus par
allocation. Une collecte prend un temps proportionnel aux données vivantes
plus un passage sur le tas ; dans l'image où elle a lieu, elle s'ajoute à son
travail. Les tables, closures et chaînes ne bougent jamais : les références
restent valides.

**Les arènes et le ramasse-miettes sont des alternatives** : `--gc` prend un
seul mode, et `arena.*` est une erreur de compilation avec `--gc marksweep`.
`--gc-check` appartient aux arènes et il est ignoré avec un avertissement.
Pour tester le ramasse-miettes lui-même, **`--gc-stress`** (avec
`--gc marksweep`) collecte avant chaque allocation : très lent, mais une
référence que le ramasse-miettes ne voit pas se remarque tout de suite.

La ligne de commande l'emporte sur l'indication, et un mode inconnu
est une erreur. Le mode par défaut peut être changé à la compilation
(`-DV32LUA_DEFAULT_GC=1` pour les arènes, `2` pour le marquage et balayage, et
`V32LUA_DEFAULT_GC_CHECK`, dans `inc/config.h`).

**Mesurer le tas.** v32sim 20261124-dev et suivants peuvent surveiller le
tas pendant qu'une cartouche tourne : `v32sim --heap=PROG.asm PROG.v32`, ou
sans écran `v32orun --heap -a PROG.asm PROG.vbin`. Les deux affichent les
mêmes lignes :

```
HEAP F<n> ptr=0x... used=N peak=N free=N blocks=N floor=0x... pin=0x... depth=N stack=...|-
HEAP PEAK used=N ptr=0x... frame=F
HEAP END ptr=0x... used=N peak=N free=N blocks=N frame=F ...
```

`used` est le sommet du tas moins `HEAP_START` : il compte donc aussi les
blocs en attente dans les listes libres ; `free`/`blocks` totalisent ces
listes (des blocs que les tables ont laissés en grandissant, en attente de
réutilisation), si bien que `used - free` est la mémoire réellement
utilisée. `floor`, `pin`, `depth` et `stack` apparaissent avec
`--gc arena`. Avec `--gc marksweep`, `used` compte aussi les en-têtes de 2
mots des blocs, et `free` est ce que la dernière collecte (ou `__mfree`) a mis
dans les listes libres. `free=? blocks=?` signifie qu'une liste semblait corrompue :
signalez-le. La numérotation des images diffère : v32sim compte depuis la
mise sous tension (images du BIOS comprises), v32orun sans écran depuis 0.

Un `used - free` qui monte d'image en image est une fuite. En mode arène,
cherchez un `pin=` qui ne cesse de monter (une table plus ancienne qui
grandit dans l'arène) ou un `depth=` supérieur à 0 en fin d'image (une
arène jamais libérée). Le pic indique combien de tas un niveau ou un menu
demande.

## 8. Mode entier (`--int`)

Par défaut, chaque nombre de v32lua est un flottant de 32 bits, comme dans
le reste de ce manuel. `--int` (ou une indication `--#int` dans le source ;
`--float` l'annule) compile le programme avec des **nombres entiers** : un
nombre est un entier de 32 bits en complément à deux, et un flottant
n'existe que là où le programme le demande. Le mode flottant n'en est pas
touché : sans `--int`, le compilateur écrit exactement le même assembleur
qu'avant.

```
v32lua --int game.lua -o game.asm
```

Le mode entier est fait pour l'API native de Vircon32. Les programmes
PICO-8 et TIC-80 ont besoin de flottants et sont refusés avec `--int`.

**Plage.** Les entiers vont de `math.mininteger` (-2147483648) à
`math.maxinteger` (2130706431, `0x7EFFFFFF`). Les mots `0x7F000000` à
`0x7FFFFFFF` contiennent les chaînes, tables, fonctions, `nil` et
booléens : un nombre dans cette plage ne se relit pas comme un nombre. Un
littéral dans cette plage donne un avertissement ; l'arithmétique boucle
sur 32 bits comme `IADD`/`IMUL` et peut aussi y tomber. Le cas habituel est
une couleur : un alpha de 127 exactement donne `0x7Fxxxxxx`. `rgba()`
remplace cet alpha par 126 en mode entier ; un programme qui compose ses
couleurs lui-même (`a << 24 | ...`) doit faire de même. `math.huge` vaut
`math.maxinteger`. Les littéraux sont pris modulo 2^32 : `0xFFFFFFFF` vaut
-1, `0x80000000` vaut `math.mininteger`.

**D'où viennent les flottants.** Une valeur est un flottant quand le
programme le dit :

- un littéral flottant (`1.5`, `2.0`, `1e3`), `float(x)` ou `asfloat(n)` ;
- `math.sin`, `cos`, `tan`, `asin`, `acos`, `atan`, `atan2`, `sqrt`,
  `exp`, `log`, `log10`, `pow`, `deg`, `rad`, `sinh`, `cosh`, `tanh`,
  `ldexp`, `math.pi`, `math.e` et `math.random()` sans argument ;
- la lecture d'un port flottant : `ioports.gpu.scaleX`, `scaleY`, `angle`,
  `ioports.spu.volume`, `chanvolume`, `chanspeed` ;
- un calcul ou une comparaison avec un opérande flottant (`n * 0.5`) ;
- `cond and x or y` quand `x` et `y` sont des nombres que le compilateur reconnaît (littéraux, calculs, flottants)
  et que l'un d'eux est un flottant (`big and n * 0.5 or 1`) ;
- une locale qui reçoit un flottant (`local speed = 1.5`), et un `for`
  numérique dont le début, la limite ou le pas est flottant.

Partout ailleurs, la valeur est entière. Un flottant rangé dans une
globale, une table, une locale entière, un argument ou une valeur de
retour est **tronqué vers zéro** (comme `int x = 2.7;` en C) : globales,
tables, paramètres et résultats contiennent toujours des entiers.
`int(x)` tronque explicitement, `asint(x)` donne les bits d'un flottant et
`asfloat(n)` relit des bits comme un flottant. `tostring`, `print`, `..`
et les `%f`, `%e`, `%g` et `%s` de `string.format` affichent un flottant
avec sa partie décimale (`string.format("%.2f", float(1) / 3)` donne
`"0.33"` ; pour un argument flottant, seuls le drapeau `-` et la largeur
sont gardés).

**Arithmétique.** Avec deux entiers, `/` divise et tronque vers zéro
(`-7 / 2` vaut -3, comme en C) ; `//` arrondit vers le bas (-4) et `%` est
le modulo de Lua (`-7 % 3` vaut 2). `x / 0` et `x // 0` donnent
`math.maxinteger` (`math.mininteger` pour un `x` négatif) et `x % 0` donne
0 au lieu d'une erreur. `^` est une puissance entière (`2 ^ 10` vaut 1024 ;
un exposant négatif donne `1 / x^n` tronqué). Les opérateurs binaires
utilisent les 32 bits et leurs résultats sont signés (`~0` vaut -1).
`math.floor` et `math.ceil` d'un entier le rendent tel quel, d'un flottant
arrondissent d'abord ; `math.abs`, `min`, `max` et `fmod` travaillent sur
des entiers (sur des flottants si un argument est flottant) ;
`math.random(n)` et `math.random(m, n)` donnent des entiers. `math.modf` et
`math.frexp` sont des erreurs de compilation. `tonumber("1.5")` vaut 1.

**Tables.** Une clé entière va directement à la partie tableau, sans
conversion ; une clé flottante est tronquée (`t[2.5]` est `t[2]`).

**L'API Vircon32.** Les lectures et écritures de `ioports`, la carte
mémoire, `system.date`/`time`, `system.frames`/`cycles` et `color()`
prennent et rendent directement des entiers. Les fonctions de dessin, de
son et d'entrée (`spr`, `rect`, `rectfill`, `btn`, `key`, `mouse`,
`kbd.*`, `music.*`, `sfx.*`, `tilemap.*`,
`ioports.gpu.clear`/`draw`/`blending`, ...) travaillent en
flottants : un argument entier est converti à l'appel (exact jusqu'à
2^24) et leurs résultats reviennent en entiers. `rgba()` borne une
composante entière à 0-255 avec deux instructions entières
(`IMAX`/`IMIN`, sans conversion) ; une composante flottante
(`rgba(0.5 * x, ...)`) est bornée et tronquée en flottant comme avant.
Le résultat est le même.

**Mémoire.** `--gc none`, `arena` et `marksweep` fonctionnent. Le
ramasse-miettes par marquage et balayage traite un nombre égal à
l'adresse d'un bloc du tas comme une référence (il est conservateur) : ce
bloc vit tant que le nombre ne change pas. `collectgarbage("count")` donne
des Ko entiers.
En mode entier, une collecte est plus rapide qu'en mode flottant : les
tableaux de petits nombres sont sautés huit mots à la fois, si bien qu'un
programme dont les données vivantes sont surtout des nombres (une carte de
cases) s'arrête moins de la moitié du temps.

**À savoir.** Le code `__rawasm__` voit des entiers, pas des flottants.
Les fonctions Lua reçoivent des paramètres entiers, donc les enveloppes
façon C de `lib/math.lua` (`sin(x)` qui appelle `math.sin(x)`) tronquent
un argument flottant ; appelez `math.*` directement. Un programme peut
être testé dans les deux modes avec le lanceur de tests :
`EXTRA_CFLAGS=--int ../run_tests.sh FILE.lua` (ajoutez `OPT="v32opt -L lua -O3"`
pour le passer aussi par l'optimiseur).

**L'optimiseur.** v32opt 20261214-dev lit le `num=int` de la ligne
`;@hints` et retire les vérifications de nombre entières qu'il peut
prouver inutiles (la valeur vient d'un compteur de boucle aux bornes
connues, d'une petite constante, d'une vérification précédente, ...).
L'arithmétique entière boucle sur le CPU, donc par défaut un résultat qui
pourrait déborder jusqu'aux valeurs encapsulées (`0x7F000000`-`0x7FFFFFFF`)
garde sa vérification. Si votre programme ne sort jamais de
`math.mininteger`..`math.maxinteger` (pas de hachages ni de générateurs
aléatoires qui comptent sur le débordement), `v32opt -L lua -O3
-fint-assume-no-tag-wrap` retire plus de vérifications ; l'option est
désactivée à tous les niveaux. Dans les scripts de construction :
`V32OPT_FLAGS="-O3 -fint-assume-no-tag-wrap" ./Make.sh`.
