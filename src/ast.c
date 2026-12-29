#include "v32lua.h"
#include "intrinsics.h"

// Global state for XML generation
char          cart_version[64]    = "1.0";
char          cart_title[128]     = "Vircon32 Program";
bool          cart_title_was_set  = false;
char          cart_title_opt[128] = "";
bool          cart_title_opt_set  = false;
bool          g_no_diff_opt_title = false;
bool          g_cli_titleopt_set  = false;
bool          g_cli_api_set       = false;
bool          g_cli_rate_set    = false;
bool          g_cli_title_set     = false;
// The assembler the build scripts run: --assembler, else --#assembler, else "assemble"
char          g_assembler[64]     = "assemble";
bool          g_cli_assembler_set = false;

// Switches the compiler into one API mode: shared by the --#api hint, the
// --api command-line option and API auto-detection. False for an unknown name.
bool apply_api_mode (const char *api_name)
{
    if (strcmp(api_name, "pico8") == 0) {
        runtime_req.needs_pico8           = true;
        runtime_req.needs_tic80           = false;
        runtime_req.needs_vircon32        = false;
        runtime_req.needs_tables          = true;
        // PICO-8's bare math globals (rnd/flr/min/max/tan/...) alias onto
        // math.* emitters that CALL __builtin_* routines in math.s, but
        // needs_math is otherwise only set for a literal "math." prefix
        // -- tan()/rnd() in a PICO-8 cart failed to assemble without it.
        runtime_req.needs_math            = true;
    } else if (strcmp(api_name, "tic80") == 0) {
        runtime_req.needs_tic80           = true;
        runtime_req.needs_pico8           = false;
        runtime_req.needs_vircon32        = false;
        runtime_req.needs_tables          = true;
    } else if (strcmp(api_name, "vircon32") == 0 || strcmp(api_name, "native") == 0) {
        runtime_req.needs_tic80           = false;
        runtime_req.needs_pico8           = false;
        runtime_req.needs_vircon32        = true;
    } else {
        return false;
    }
    return true;
}
CARTresource *textures_head       = NULL;
CARTresource *sounds_head         = NULL;
CARTresource *textures_tail       = NULL;
CARTresource *sounds_tail         = NULL;
int           next_texture_id     = 0;
int           next_sound_id       = 0;

// A zeroed node that knows its source line (the debug map and the ';@src'
// markers need one; malloc left the line number uninitialised).
static ASTNode *ast_alloc (void)
{
    ASTNode *n = (ASTNode *) calloc (1, sizeof (ASTNode));
    n->line_number = yylineno;
    return n;
}

ASTNode *make_node (NodeType type)
{
    ASTNode* n = (ASTNode*)calloc(1, sizeof(ASTNode));
    n->type = type;
    n->next = NULL;
    n->line_number = yylineno;
    return n;
}

ASTNode *make_node_ident (const char* name)
{
    ASTNode* node = make_node(NODE_IDENTIFIER);
    // Use strdup to ensure the AST owns the memory for the string,
    // protecting it from being overwritten by the lexer's buffer.
    node->as.id.name = strdup(name);

    return node;
}

ASTNode *make_node_string (const char* str_value)
{
    ASTNode* node = make_node(NODE_STRING);
    // strdup protects the string from being overwritten by the lexer
    node->as.string_val.value = strdup(str_value);
    return node;
}

/*
void handle_compiler_directive(const char *line) {
    // 1. Manual user override: --#config FFI_RAM_RESERVE 262144
    if (sscanf(line, "--#config FFI_RAM_RESERVE %d", &o_config.ffi_ram_reserve_words) == 1) {
        return;
    }

    // 2. Auto-generated toolchain header: ;;FFI_MAX_MEM 4096
    int detected_addr = 0;
    if (sscanf(line, ";;FFI_MAX_MEM %d", &detected_addr) == 1) {
        if (detected_addr > o_config.ffi_max_mem_detected) {
            o_config.ffi_max_mem_detected = detected_addr;
        }
    }
}*/

// Append one resource, keeping id == list position == XML position.
// Returns the new node, or NULL if allocation failed.
CARTresource *cart_resource_append (CARTresource **head, CARTresource **tail,
                                    int id, const char *var_name, const char *filename)
{
    CARTresource *res = (CARTresource *) malloc (sizeof (CARTresource));

    if (res == NULL) {
        compiler_error (ERR_INTERNAL, -1,
                        "Memory allocation failed registering cart resource '%s'",
                        (var_name != NULL) ? var_name : "<unnamed>");
        return NULL;
    }

    res->id       = id;
    res->var_name = (var_name != NULL) ? strdup (var_name) : NULL;
    res->filename = (filename != NULL) ? strdup (filename) : NULL;
    res->generated = false;
    res->next     = NULL;

    if (*tail != NULL) {
        (*tail)->next = res;
    } else {
        *head = res;
    }
    *tail = res;

    return res;
}

// Same, for a file the compiler itself writes (a PICO-8/TIC-80 sprite sheet,
// synthesized sound, ...): it sits beside the output file, which is what the
// cartridge XML needs to know to name it correctly.
CARTresource *cart_resource_append_generated (CARTresource **head, CARTresource **tail,
                                              int id, const char *var_name, const char *filename)
{
    CARTresource *res = cart_resource_append (head, tail, id, var_name, filename);

    if (res != NULL) res->generated = true;
    return res;
}

// ---------------------------------------------------------------------------
// Malformed --# hints
//
// A hint the parser below cannot read used to be dropped without a word: an
// unquoted or single-quoted path left an empty <textures /> in the XML and
// the NAME global undefined. Now:
//   * --#texture / --#sound / --#tilemap / --#include that cannot be read are
//     an ERROR (the cartridge would be broken or the code missing);
//   * any other known hint without its value, a --#title without a quoted
//     title, and a hint name nobody knows are WARNINGS (the hint is ignored).
// ---------------------------------------------------------------------------
static const char *const k_known_hints[] = {
    "api", "p8", "rate", "p8rate", "bezel", "keyboard", "mouse", "gc", "gc-check",
    "int", "float", "fast-circles", "skip-fn", "hook-fn", "bdr-step", "allow-float-as-clearcolor",
    "version", "title", "titleopt", "no-diff-opt-title", "assembler",
    "texture", "sound", "tilemap", "tone", "include", NULL
};
// Hints that need a value after their name.
static const char *const k_valued_hints[] = {
    "api", "p8", "rate", "p8rate", "bezel", "keyboard", "mouse", "gc",
    "skip-fn", "hook-fn", "bdr-step", "version", "assembler", NULL
};

static bool hint_in_list (const char *const *list, const char *name)
{
    for (int i = 0; list[i] != NULL; i++) if (strcmp (list[i], name) == 0) return true;
    return false;
}

// True when `raw` is exactly: action, whitespace, NAME, whitespace, "path"
// with a closing double quote and a non-empty path.
static bool hint_has_quoted_path (const char *raw)
{
    const char *p = raw;
    while (*p && !isspace ((unsigned char) *p)) p++;       // action
    while (*p && isspace ((unsigned char) *p)) p++;
    if (*p == '\0' || *p == '"') return false;              // no NAME
    while (*p && !isspace ((unsigned char) *p)) p++;       // NAME
    while (*p && isspace ((unsigned char) *p)) p++;
    if (*p != '"') return false;
    const char *close = strchr (p + 1, '"');
    return close != NULL && close > p + 1;
}

static void check_hint_syntax (const char *action, int tokens, const char *raw_hint)
{
    if (strcmp (action, "texture") == 0 || strcmp (action, "sound") == 0 ||
        strcmp (action, "tilemap") == 0 || strcmp (action, "tone") == 0)
    {
        if (!hint_has_quoted_path (raw_hint)) {
            compiler_error (ERR_SEMANTIC, yylineno,
                "--#%s: cannot read the hint '--#%s'; expected --#%s NAME \"path\" "
                "(a name, then the path in double quotes; single quotes and bare paths are not accepted)",
                action, raw_hint, action);
        }
    }
    else if (strcmp (action, "include") == 0)
    {
        compiler_error (ERR_SEMANTIC, yylineno,
            "--#include: cannot read the hint '--#%s'; expected --#include \"file.lua\" "
            "(the path in quotes, on a line of its own)", raw_hint);
    }
    else if (strcmp (action, "title") == 0 || strcmp (action, "titleopt") == 0)
    {
        char buf[8];
        if (sscanf (raw_hint, "%*s \"%7[^\"]\"", buf) != 1) {
            compiler_warning (ERR_SEMANTIC, yylineno,
                "--#%s: expected the text in double quotes, e.g. --#%s \"My Game\"; hint ignored (got '--#%s')",
                action, action, raw_hint);
        }
    }
    else if (hint_in_list (k_known_hints, action))
    {
        if (tokens < 2 && hint_in_list (k_valued_hints, action)) {
            compiler_warning (ERR_SEMANTIC, yylineno,
                "--#%s: missing value; hint ignored", action);
        }
    }
    else if (isalpha ((unsigned char) action[0]))
    {
        compiler_warning (ERR_SEMANTIC, yylineno,
            "unknown hint '--#%s' ignored (known hints: api, p8, title, titleopt, version, texture, "
            "sound, tilemap, tone, include, rate, bezel, keyboard, mouse, gc, gc-check, int, float, fast-circles, "
            "skip-fn, hook-fn, bdr-step, allow-float-as-clearcolor, no-diff-opt-title, assembler); "
            "to write a plain comment, put a space after the dashes: -- #...", action);
    }
}

// The optional "Layer" after a .tmx path: a new string, or NULL if there is
// none (a "--" comment may follow instead). Anything else there is an error,
// not quietly the first layer.
static char *tilemap_hint_layer (const char *raw_hint, const char *name)
{
    const char *p = strchr (strchr (raw_hint, '"') + 1, '"') + 1;   // past the path
    while (isspace ((unsigned char) *p)) p++;
    if (*p == '\0' || strncmp (p, "--", 2) == 0) return NULL;

    const char *close = (*p == '"') ? strchr (p + 1, '"') : NULL;
    if (close == NULL) {
        compiler_error (ERR_SEMANTIC, yylineno,
            "--#tilemap '%s': the layer name goes in double quotes: "
            "--#tilemap %s \"level.tmx\" \"Layer\" (got '--#%s')", name, name, raw_hint);
    }
    char *layer = (char *) calloc (1, (size_t) (close - p));
    memcpy (layer, p + 1, (size_t) (close - p - 1));
    return layer;
}

// The WIDTH [HEIGHT] after a .vmap path, in tiles; 0 for one that is not there
// (a "--" comment may follow). Anything else there is an error.
static void tilemap_hint_size (const char *raw_hint, const char *name, int *width, int *height)
{
    const char *p = strchr (strchr (raw_hint, '"') + 1, '"') + 1;   // past the path
    int        *size[2] = { width, height };
    int         i = 0;

    *width = *height = 0;
    for (;; i++) {
        while (isspace ((unsigned char) *p)) p++;
        if (*p == '\0' || strncmp (p, "--", 2) == 0) return;

        long value = 0;
        const char *from = p;
        while (isdigit ((unsigned char) *p)) {
            if (value <= 0x100000) value = value * 10 + (*p - '0');
            p++;
        }
        bool ends = *p == '\0' || isspace ((unsigned char) *p) || strncmp (p, "--", 2) == 0;
        if (i == 2 || p == from || !ends || value < 1 || value > 0x100000) {
            compiler_error (ERR_SEMANTIC, yylineno,
                "--#tilemap '%s': after a .vmap path goes the size of the map in tiles, as one or two "
                "whole numbers above 0: --#tilemap %s \"ground.vmap\" WIDTH [HEIGHT] (got '--#%s')",
                name, name, raw_hint);
        }
        *size[i] = (int) value;
    }
}

// True when `path` ends in `extension` (".tmx"), in upper or lower case.
static bool path_has_extension (const char *path, const char *extension)
{
    size_t n = strlen (path), e = strlen (extension);
    if (n <= e) return false;
    for (size_t i = 0; i < e; i++) {
        if (tolower ((unsigned char) path[n - e + i]) != extension[i]) return false;
    }
    return true;
}

ASTNode *make_node_cart_hint (const char *raw_hint)
{
    ASTNode* node = make_node(NODE_CART_HINT);

    char action[64] = {0};
    char param1[128] = {0};
    char param2[256] = {0};

    // Parse commands like: texture background "filename.png"
    int tokens = sscanf(raw_hint, "%63s %127s \"%255[^\"]\"", action, param1, param2);

    check_hint_syntax (action, tokens, raw_hint);

    node->as.cart_hint.action = strdup(action);
    node->as.cart_hint.resource_id = -1;

    // Handle API selection hint
    if (strcmp(action, "api") == 0 && tokens >= 2) {
        // Strip surrounding quotes from param1 if present
        char api_name[128];
        size_t param1_len = strlen(param1);

        if (param1_len >= 2 && param1[0] == '"' && param1[param1_len-1] == '"') {
            // Copy without quotes
            strncpy(api_name, param1 + 1, param1_len - 2);
            api_name[param1_len - 2] = '\0';
        } else {
            strncpy(api_name, param1, sizeof(api_name) - 1);
            api_name[sizeof(api_name) - 1] = '\0';
        }

        if (g_cli_api_set) {
            // --api on the command line wins over the source's own hint
        } else if (strcmp(api_name, "pico8") != 0 && strcmp(api_name, "tic80") != 0 &&
                   strcmp(api_name, "vircon32") != 0 && strcmp(api_name, "native") != 0 &&
                   strcmp(api_name, "v32") != 0) {
            compiler_error(ERR_SEMANTIC, yylineno, "--#api: unknown API '%s'. Use pico8, tic80 or vircon32 "
                           "(native and v32 also work, as for --api)", api_name);
        } else {
            // the same spellings --api takes: native / v32 mean vircon32
            if (strcmp(api_name, "native") == 0 || strcmp(api_name, "v32") == 0)
                snprintf(api_name, sizeof(api_name), "vircon32");
            apply_api_mode(api_name);
        }
        node->as.cart_hint.value = strdup(api_name);
    }
    else if (strcmp(action, "p8") == 0 && tokens >= 2) {
        // --#p8 "cart.p8" -- take __gfx__/__gff__/__map__ from a .p8 file
        // (a stripped .lua export carries none of them). Implies pico8.
        char path[128];
        size_t n = strlen(param1);
        if (n >= 2 && param1[0] == '"' && param1[n-1] == '"') {
            snprintf(path, sizeof(path), "%.*s", (int)(n - 2), param1 + 1);
        } else {
            snprintf(path, sizeof(path), "%s", param1);
        }
        if (!pico8_load_cart_assets(path, g_lua_filename)) {
            compiler_error(ERR_SEMANTIC, yylineno, "--#p8: cannot read cartridge '%s'", path);
        }
        // same effect as --#api pico8 (put this hint first, like --#api,
        // so PICO-8-only syntax later in the file is recognised)
        if (!g_cli_api_set) {
            apply_api_mode("pico8");
        }
        node->as.cart_hint.value = strdup(path);
    }
    else if ((strcmp(action, "rate") == 0 || strcmp(action, "p8rate") == 0) && tokens >= 2) {
        // --#rate 11025 | 22050 | 44100 -- sample rate of the sounds
        // synthesized from a PICO-8 cart's __sfx__ (pico8_audio.c) or a
        // TIC-80 cart's <SFX>/<WAVES> (tic80_audio.c). --#p8rate: old name.
        int rate = atoi(param1[0] == '"' ? param1 + 1 : param1);
        if (rate != 11025 && rate != 22050 && rate != 44100) {
            compiler_error(ERR_SEMANTIC, yylineno, "--#%s: use 11025, 22050 or 44100 (got '%s')", action, param1);
        }
        if (!g_cli_rate_set) {      // --rate on the command line wins
            synth_audio_rate = rate;
        }
        node->as.cart_hint.value = strdup(param1);
    }
    else if (strcmp(action, "bezel") == 0 && tokens >= 2) {
        // --#bezel off | on -- PICO-8 side panels (pico8_bezel.c)
        // --#bezel "art.png" -- custom panel art (see pico8_bezel.c)
        const char *v = param1[0] == '"' ? param1 + 1 : param1;
        if (!g_cli_bezel_set) {
            if (strncmp (v, "off", 3) == 0) {
                pico8_bezel_enabled = false;
            } else if (strncmp (v, "on", 2) == 0 && (v[2] == '\0' || v[2] == '"')) {
                pico8_bezel_enabled = true;
            } else {
                char file[256];
                snprintf (file, sizeof file, "%s", v);
                size_t n = strlen (file);
                if (n > 0 && file[n - 1] == '"') file[n - 1] = '\0';
                pico8_bezel_enabled = true;
                pico8_bezel_file = strdup (file);
            }
        }
        node->as.cart_hint.value = strdup (param1);
    }
    else if (strcmp(action, "keyboard") == 0 && tokens >= 2) {
        // --#keyboard 0-3 -- gamepad port of a v32kbd keyboard (v32kbd.c)
        const char *v = param1[0] == '"' ? param1 + 1 : param1;
        if (v[0] < '0' || v[0] > '3' || (v[1] != '\0' && v[1] != '"')) {
            compiler_error(ERR_SEMANTIC, yylineno, "--#keyboard: use a gamepad port 0-3 (got '%s')", param1);
        }
        if (!g_cli_keyboard_set) {  // --keyboard on the command line wins
            v32kbd_default_port = v[0] - '0';
        }
        node->as.cart_hint.value = strdup(param1);
    }
    else if (strcmp(action, "mouse") == 0 && tokens >= 2) {
        // --#mouse 0-3 -- gamepad port of a v32mouse mouse (v32mouse.c)
        const char *v = param1[0] == '"' ? param1 + 1 : param1;
        if (v[0] < '0' || v[0] > '3' || (v[1] != '\0' && v[1] != '"')) {
            compiler_error(ERR_SEMANTIC, yylineno, "--#mouse: use a gamepad port 0-3 (got '%s')", param1);
        }
        if (!g_cli_mouse_set) {     // --mouse on the command line wins
            v32mouse_default_port = v[0] - '0';
        }
        node->as.cart_hint.value = strdup(param1);
    }
    else if (strcmp(action, "gc") == 0 && tokens >= 2) {
        // --#gc none | arena | marksweep -- heap management (gc.c); --gc wins
        char v[128];
        snprintf (v, sizeof v, "%s", param1[0] == '"' ? param1 + 1 : param1);
        size_t n = strlen (v);
        if (n > 0 && v[n - 1] == '"') v[n - 1] = '\0';
        int mode = gc_parse_mode (v);
        if (mode < 0) {
            compiler_error(ERR_SEMANTIC, yylineno, "--#gc: use none, arena or marksweep (got '%s')", param1);
        } else if (!g_cli_gc_set) {
            g_gc_mode = mode;
        }
        node->as.cart_hint.value = strdup (param1);
    }
    else if (strcmp(action, "int") == 0 || strcmp(action, "float") == 0) {
        // --#int: integer mode (intmode.c); --#float: the default. --int /
        // --float on the command line win.
        if (!g_cli_numbers_set) {
            g_int_mode = action[0] == 'i';
        }
    }
    else if (strcmp(action, "gc-check") == 0) {
        // --#gc-check: the arena escape check (gc.c), as --gc-check
        g_gc_check = true;
    }
    else if (strcmp(action, "fast-circles") == 0) {
        // --#fast-circles: filled circles above the shape atlas's largest
        // radius are drawn as that disc, scaled (1 draw; ~1.5% of the edge
        // pixels differ from the console's). Outlines are always exact.
        shapes_fast = true;
    }
    else if (strcmp(action, "skip-fn") == 0 && tokens >= 2) {
        // --#skip-fn updateMusic[, other]: those functions get an empty body
        skip_fn_add (raw_hint + strlen ("skip-fn"));
    }
    else if (strcmp(action, "hook-fn") == 0 && tokens >= 2) {
        // --#hook-fn fn=hook[, fn2=hook2]
        hook_fn_add (raw_hint + strlen ("hook-fn"));
    }
    else if (strcmp(action, "bdr-step") == 0 && tokens >= 2) {
        // --#bdr-step n: TIC-80 BDR(row) runs on every nth screen row
        tic80_bdr_step = atoi (param1);
    }
    else if (strcmp(action, "allow-float-as-clearcolor") == 0) {
        // --#allow-float-as-clearcolor: cls(variable) / ioports.gpu.clear(<number>)
        // pass the number's float32 bit pattern to the GPU as the clear
        // color, as before 20261015-dev (see config.h). The command-line
        // option does the same.
        allow_float_clearcolor = true;
    }
    else if (strcmp(action, "version") == 0 && tokens >= 2) {
        // e.g., --#version 1.1
        snprintf(cart_version, sizeof(cart_version), "%.*s", (int) sizeof(cart_version) - 1, param1);
        node->as.cart_hint.value = strdup(param1);
    }
    else if (strcmp(action, "title") == 0) {
        // e.g., --#title "My Awesome Game"
        char title_buf[128] = {0};
        if (sscanf(raw_hint, "%*s \"%127[^\"]\"", title_buf) == 1) {
            if (!g_cli_title_set) {    // --title on the command line wins
                cart_title_was_set = true;
                snprintf(cart_title, sizeof(cart_title), "%.*s", (int) sizeof(cart_title) - 1, title_buf);
            }
            node->as.cart_hint.value = strdup(title_buf);
        }
    }
    else if (strcmp(action, "titleopt") == 0) {
        // e.g., --#titleopt "My Awesome Game (optimized)": the title of the
        // optimized cart (the Opt XML). Without it: the title + " [optimized]".
        char title_buf[128] = {0};
        if (sscanf(raw_hint, "%*s \"%127[^\"]\"", title_buf) == 1) {
            if (!g_cli_titleopt_set) {    // --titleopt on the command line wins
                cart_title_opt_set = true;
                snprintf(cart_title_opt, sizeof(cart_title_opt), "%.*s", (int) sizeof(cart_title_opt) - 1, title_buf);
            }
            node->as.cart_hint.value = strdup(title_buf);
        }
    }
    else if (strcmp(action, "assembler") == 0) {
        // e.g., --#assembler "v32as": the assembler Make.sh / Make.bat / the
        // Makefile run (their ASSEMBLER variable still overrides it)
        char name_buf[64] = {0};
        if (sscanf(raw_hint, "%*s \"%63[^\"]\"", name_buf) == 1 || sscanf(raw_hint, "%*s %63s", name_buf) == 1) {
            if (!g_cli_assembler_set)     // --assembler on the command line wins
                snprintf(g_assembler, sizeof(g_assembler), "%s", name_buf);
            node->as.cart_hint.value = strdup(name_buf);
        }
    }
    else if (strcmp(action, "no-diff-opt-title") == 0) {
        // --#no-diff-opt-title: the optimized cart keeps the same title
        // (no " [optimized]" added). The command-line option does the same.
        g_no_diff_opt_title = true;
    }
    else if (strcmp(action, "texture") == 0 && tokens == 3) {
        // e.g., --#texture background "filename.png"
        int assigned_id = next_texture_id++;

        node->as.cart_hint.name = strdup(param1);        // Variable name: background
        node->as.cart_hint.value = strdup(param2);       // Filename: filename.png
        node->as.cart_hint.resource_id = assigned_id;    // ID: 0, 1, 2...

        // Register in our XML linked list
        cart_resource_append (&textures_head, &textures_tail,
                              assigned_id, param1, param2);
    }
    // In make_node_cart_hint(), after texture handling:
    else if (strcmp (action, "sound") == 0 && tokens == 3) {
        int  assigned_id                  = next_sound_id++;

        node -> as.cart_hint.name         = strdup (param1); // Variable name
        node -> as.cart_hint.value        = strdup (param2); // Filename (e.g., "explosion.vsnd")
        node -> as.cart_hint.resource_id  = assigned_id;

        // Register in sound linked list
        cart_resource_append (&sounds_head, &sounds_tail,
                              assigned_id, param1, param2);
    }
    else if (strcmp (action, "tilemap") == 0 && tokens == 3) {
        for (TilemapAsset *existing = tilemaps_head; existing != NULL; existing = existing->next) {
            if (strcmp (existing->name, param1) == 0) {
                compiler_error (ERR_SEMANTIC, yylineno,
                                "--#tilemap '%s' is declared more than once", param1);
            }
        }

        TilemapAsset *asset;
        if (path_has_extension (param2, ".tmx")) {
            char *layer = tilemap_hint_layer (raw_hint, param1);
            asset = parse_tilemap_tmx (param2, param1, layer, yylineno);
            free (layer);
        } else if (path_has_extension (param2, ".vmap")) {
            int width, height;
            tilemap_hint_size (raw_hint, param1, &width, &height);
            asset = parse_tilemap_vmap (param2, param1, width, height, yylineno);
        } else {
            asset = parse_tilemap_csv (param2, param1, yylineno);
        }
        if (tilemaps_tail != NULL) { tilemaps_tail->next = asset; } else { tilemaps_head = asset; }
        tilemaps_tail = asset;

        // Reserve this tilemap's RAM promotion-pointer word now, through the
        // compiler's own global allocator -- same mechanism as
        // TIC80_MAP_BUFFER_PTR. 0 == not yet promoted; nonzero == a __malloc'd
        // RAM pointer, written the first time tilemap.set() runs.
        char ram_ptr_name[160];
        snprintf (ram_ptr_name, sizeof (ram_ptr_name),
                  "VIRCON32_TILEMAP_%s_RAM_PTR", param1);
        register_global (ram_ptr_name);

        // No node->as.cart_hint.name/.resource_id set -- NAME stays a
        // compile-time-only token, never a Lua-visible value.
    }
    // --#tone NAME "music.tone": a V32SYNTH bank (src/synth.c). NAME.member
    // is a compile-time number, like a tilemap's name.
    else if (strcmp (action, "tone") == 0 && tokens == 3) {
        synth_hint (param1, param2, yylineno);
    }

    return node;
}

ASTNode *make_node_do_block (ASTNode *body)
{
    ASTNode *node = make_node (NODE_DO_BLOCK);
    node -> as.do_block.body = body;
    return node;
}

ASTNode *make_node_function_def (const char *name, ASTNode *params, ASTNode *body)
{
    ASTNode *node = make_node(NODE_FUNCTION_DEF);
    node->as.function_def.name = strdup(name);
    node->as.function_def.params = params;
    node->as.function_def.body = body;
    return node;
}

ASTNode *make_node_method_def (ASTNode *table_expr, const char *method_name, int is_colon, ASTNode *params, ASTNode *body)
{
    // 1. Resolve a static base path for name mangling (e.g., "Player" + "move" -> "Player_move")
    char base_path[256] = "table";
    resolve_static_path(table_expr, base_path);
    
    char mangled_name[512];
    snprintf(mangled_name, sizeof(mangled_name), "%s_%s", base_path, method_name);

    // 2. If colon syntax was used (Table:method), inject implicit 'self' as the first parameter
    if (is_colon) {
        ASTNode *self_param = make_node_ident("self");
        self_param->next = params;
        params = self_param;
    }

    // 3. Create the underlying assembly subroutine definition node
    ASTNode *func_def = make_node_function_def(mangled_name, params, body);

    // 4. Create a function pointer node targeting the mangled assembly label
    ASTNode *func_ptr = make_node(NODE_FUNCTION_POINTER);
    func_ptr->as.func_ptr.mangled_name = strdup(mangled_name);

    // 5. Create the table assignment: table_expr["method_name"] = func_ptr
    ASTNode *key_str   = make_node_string(method_name);
    ASTNode *table_set = make_node_table_set(table_expr, key_str, func_ptr);

    // 6. Chain the nodes together:
    // Pass 1 of generate_program() will compile func_def and ignore table_set.
    // Pass 2 of generate_program() (in generate_global_setup) will ignore func_def and execute table_set!
    func_def->next = table_set;

    return func_def;
}

ASTNode *make_node_unary (Operator  op, ASTNode *operand)
{
    // -<number literal> is just the negated literal: `-1`, `-(2)`, `- -3`. The
    // result is the same bit pattern __builtin_unm returned (it flips the sign
    // bit, and so does negating the float, 0 -> -0 included), and a literal
    // step, start or limit then reaches the numeric `for` as a constant.
    // (-"2" and -x are not literals and still call __builtin_unm.)
    if (op == OP_UNM && operand != NULL && operand->type == NODE_NUMBER) {
        operand->as.number.val = -operand->as.number.val;
        return operand;
    }

    ASTNode* node = ast_alloc ();
    node->type = NODE_UNARY;
    node->next = NULL;
    node->as.unary.operator = op;
    node->as.unary.operand = operand;
    return node;
}

void generate_binary_op (ASTNode* node)
{
    if (node->type == NODE_CONCAT) {
        // --- Step 1: Evaluate Left Operand ---
        // Generates assembly for left child and leaves result in R0 (register index 0)
        generate_asm(node->as.binary.left, 0);

        // Push left operand to stack (Sits at SP+1 relative to call)
        emit_asm ("PUSH R0             ; Save left string operand");

        // --- Step 2: Evaluate Right Operand ---
        // Generates assembly for right child and leaves result in R0 (register index 0)
        generate_asm(node->as.binary.right, 0);

        // Push right operand to stack (Sits at SP+0 relative to call)
        emit_asm ("PUSH R0             ; Save right string operand");

        // --- Step 3: Invoke Built-in ---
        emit_asm ("CALL __builtin_strcat ; Execute NaN-boxed string concatenation");

        // --- Step 4: Stack Cleanup ---
        emit_asm ("IADD SP, 2          ; Pop concatenation arguments");
        return;
    }

    // ... handle other binary operators (+, -, *, /) using node->as.binary.operator ...
}

ASTNode *make_node_binary (NodeType  type, ASTNode *left, ASTNode *right)
{
    // 1. Allocate memory for the new node
    ASTNode* node = ast_alloc ();
    if (node == NULL) {
        fprintf(stderr, "Compiler Error: Out of memory during AST node allocation.\n");
        exit(1);
    }

    // 2. Set the node type (e.g., NODE_ADD, NODE_AND, NODE_OR)
    node->type = type;

    // 3. Assign the left and right child expressions
    node->as.binary.left = left;
    node->as.binary.right = right;
    node->as.binary.operator = 0; // Default/unused unless using NODE_RELATIONAL

    // 4. CRITICAL: Always explicitly initialize the sibling pointer to NULL.
    // If left uninitialized, it will contain garbage data and trigger segfaults
    // during code generation traversals!
    node->next = NULL;

    return node;
}

ASTNode *make_node_table_constructor (ASTNode *initializers_head)
{
    ASTNode *node                                   = ast_alloc ();
    node -> type                                    = NODE_TABLE_CONSTRUCTOR;
    node -> next                                    = NULL;
    node -> as.table_constructor.initializers_head  = initializers_head;
    return (node);
}

ASTNode *make_node_table_get (ASTNode *table_expr, ASTNode *key_expr)
{
    ASTNode* node = ast_alloc ();
    node->type = NODE_TABLE_GET;
    node->next = NULL;
    node->as.table_get.table_expr = table_expr;
    node->as.table_get.key = key_expr;
    return node;
}

ASTNode *make_node_table_set (ASTNode *table_expr, ASTNode *key_expr, ASTNode *value_expr)
{
    ASTNode* node = ast_alloc ();
    node->type = NODE_TABLE_SET;
    node->next = NULL;
    node->as.table_set.table_expr = table_expr;
    node->as.table_set.key = key_expr;
    node->as.table_set.value = value_expr;
    return node;
}

ASTNode *make_node_boolean (bool  value)
{
    ASTNode *node           = make_node (NODE_BOOLEAN);
    node -> as.boolean.val  = value;
    return (node);
}

ASTNode *make_node_nil (void)
{
    return (make_node (NODE_NIL));
}

// Returns true if the node is a compile-time literal that can be used as an immediate operand.
bool try_get_immediate_operand(ASTNode *node, char *imm_buffer, size_t buf_size)
{
    if (node == NULL) return false;

    // CASE 1b: rgba() with literal components -> its packed word
    if (is_rgba_intrinsic_call(node)) {
        ASTNode *args[5] = { NULL };
        int argc = 0;
        for (ASTNode *a = node->as.call.args_head; a != NULL; a = a->next) {
            if (argc < 5) args[argc] = a;
            argc++;
        }
        unsigned int word;
        if (rgba_static_word(args, argc, &word)) {
            snprintf(imm_buffer, buf_size, "0x%08X", word);
            return true;
        }
        return false;
    }

    // CASE 1c: color() of a literal -> its word
    if (is_color_intrinsic_call(node)) {
        unsigned int word;
        ASTNode *arg = node->as.call.args_head;
        if (arg != NULL && arg->next == NULL && color_static_word(arg, &word)) {
            snprintf(imm_buffer, buf_size, "0x%08X", word);
            return true;
        }
        return false;
    }

    // CASE 1: The node is a function call like hex("0xFF000000")
    if (node->type == NODE_FUNCTION_CALL)
    {
        // 1. Verify the target is an identifier named "hex"
        if (node->as.call.target != NULL &&
            node->as.call.target->type == NODE_IDENTIFIER &&
            strcmp(node->as.call.target->as.id.name, "hex") == 0)
        {
            // 2. Step inside the call's argument list to get the actual literal
            ASTNode *arg = node->as.call.args_head;

            if (arg != NULL && arg->type == NODE_STRING)
            {
                // Correctly extract from the ARGUMENT's string union!
                snprintf(imm_buffer, buf_size, "%s", arg->as.string_val.value);
                return true;
            }
        }
        return false;
    }

    // CASE 2: The node is already a raw string AST node
    if (node->type == NODE_STRING && is_raw_integer_expression(node))
    {
        snprintf(imm_buffer, buf_size, "%s", node->as.string_val.value);
        return true;
    }

    // CASE 3: BONUS! Fold whole integer number literals (e.g., ioports.gpu.clear = 0)
    // If your Vircon32 hardware ports accept plain integer immediates:
    if (node->type == NODE_NUMBER)
    {
        // Check if the float has no fractional component (e.g., 0.0, 1.0, 255.0)
        if (node->as.number.val == (int)node->as.number.val) {
            snprintf(imm_buffer, buf_size, "%d", (int)node->as.number.val);
            return true;
        }
    }

    return false;
}
