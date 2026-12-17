#include <ctype.h>
#include "v32lua.h"

// ============================================================================
// --- Internal IO Port Mapping Table ---
// ============================================================================
const IOPortMap ioports[] = {
    { "ioports.tim.date",      "TIM_CurrentDate",          IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.tim.time",      "TIM_CurrentTime",          IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.tim.frames",    "TIM_FrameCounter",         IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "system.frames",         "TIM_FrameCounter",         IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.tim.cycles",    "TIM_CycleCounter",         IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "system.cycles",         "TIM_CycleCounter",         IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.rng.value",     "RNG_CurrentValue",         IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.rng.seed",      "RNG_CurrentValue",         IOPORT_WRITE,                IOPORT_TYPE_INTEGER },
    { "ioports.gpu.pixels",    "GPU_RemainingPixels",      IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.gpu.bgcolor",   "GPU_ClearColor",           IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_INTEGER },
    { "ioports.gpu.multiply",  "GPU_MultiplyColor",        IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_INTEGER },
    { "ioports.gpu.blending",  "GPU_ActiveBlending",       IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_INTEGER },
    { "ioports.gpu.texture",   "GPU_SelectedTexture",      IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_INTEGER },
    { "ioports.gpu.region",    "GPU_SelectedRegion",       IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_INTEGER },
    { "ioports.gpu.x",         "GPU_DrawingPointX",        IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_INTEGER },
    { "ioports.gpu.y",         "GPU_DrawingPointY",        IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_INTEGER },
    { "ioports.gpu.scaleX",    "GPU_DrawingScaleX",        IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_FLOAT   },
    { "ioports.gpu.scaleY",    "GPU_DrawingScaleY",        IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_FLOAT   },
    { "ioports.gpu.angle",     "GPU_DrawingAngle",         IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_FLOAT   },
    { "ioports.gpu.minX",      "GPU_RegionMinX",           IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_INTEGER },
    { "ioports.gpu.minY",      "GPU_RegionMinY",           IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_INTEGER },
    { "ioports.gpu.maxX",      "GPU_RegionMaxX",           IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_INTEGER },
    { "ioports.gpu.maxY",      "GPU_RegionMaxY",           IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_INTEGER },
    { "ioports.gpu.hotX",      "GPU_RegionHotSpotX",       IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_INTEGER },
    { "ioports.gpu.hotY",      "GPU_RegionHotSpotY",       IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_INTEGER },
    { "ioports.spu.volume",    "SPU_GlobalVolume",         IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_FLOAT   },
    { "ioports.spu.sound",     "SPU_SelectedSound",        IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_INTEGER },
    { "ioports.spu.channel",   "SPU_SelectedChannel",      IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_INTEGER },
    { "ioports.spu.length",    "SPU_SoundLength",          IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.spu.soundloop", "SPU_SoundPlayWithLoop",    IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_BOOLEAN },
    { "ioports.spu.loopstart", "SPU_SoundLoopStart",       IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_INTEGER },
    { "ioports.spu.loopend",   "SPU_SoundLoopEnd",         IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_INTEGER },
    { "ioports.spu.state",     "SPU_ChannelState",         IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.spu.chansound", "SPU_ChannelAssignedSound", IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_INTEGER },
    { "ioports.spu.chanvolume", "SPU_ChannelVolume",       IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_FLOAT   },
    { "ioports.spu.chanspeed", "SPU_ChannelSpeed",         IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_FLOAT   },
    { "ioports.spu.chanloop",  "SPU_ChannelLoopEnabled",   IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_BOOLEAN },
    { "ioports.spu.chanpos",   "SPU_ChannelPosition",      IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_INTEGER },
    { "ioports.inp.gamepad",   "INP_SelectedGamepad",      IOPORT_READ | IOPORT_WRITE,  IOPORT_TYPE_INTEGER },
    { "ioports.inp.status",    "INP_GamepadConnected",     IOPORT_READ,                 IOPORT_TYPE_BOOLEAN },
    { "ioports.inp.inputs",    "ioports.inp.inputs",       IOPORT_READ | IOPORT_ACTION, IOPORT_TYPE_INTEGER },
    { "ioports.inp.left",      "INP_GamepadLeft",          IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.inp.right",     "INP_GamepadRight",         IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.inp.up",        "INP_GamepadUp",            IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.inp.down",      "INP_GamepadDown",          IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.inp.START",     "INP_GamepadButtonStart",   IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.inp.A",         "INP_GamepadButtonA",       IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.inp.B",         "INP_GamepadButtonB",       IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.inp.X",         "INP_GamepadButtonX",       IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.inp.Y",         "INP_GamepadButtonY",       IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.inp.L",         "INP_GamepadButtonL",       IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.inp.R",         "INP_GamepadButtonR",       IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.car.connected", "CAR_Connected",            IOPORT_READ,                 IOPORT_TYPE_BOOLEAN },
    { "ioports.car.romsize",   "CAR_ProgramROMSize",       IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.car.numvtex",   "CAR_NumberOfTextures",     IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.car.numvsnd",   "CAR_NumberOfSounds",       IOPORT_READ,                 IOPORT_TYPE_INTEGER },
    { "ioports.mem.connected", "MEM_Connected",            IOPORT_READ,                 IOPORT_TYPE_BOOLEAN },
    { NULL, NULL, 0, 0 } // Sentinel
};

// ============================================================================
// --- Intrinsic Path Validation ---
// ============================================================================

const char *valid_ioports_categories[] = {
    "tim", "rng", "gpu", "spu", "inp", "car", "mem", NULL
};

bool is_valid_ioports_category (const char *category)
{
    for (int  index = 0; valid_ioports_categories[index] != NULL; index++)
    {
        if (strcmp (category, valid_ioports_categories[index]) == 0)
        {
            return (true);
        }
    }
    return (false);
}

void validate_ioports_path(const char* base_path, const char* key, int line_num) {
    // Extract category from base_path (e.g., "tim" from "ioports.tim")
    if (strncmp(base_path, "ioports.", 8) == 0) {
        char* category = (char*)base_path + 8;

        // Check if category is valid
        if (!is_valid_ioports_category(category)) {
            char available[256] = "";
            for (int i = 0; valid_ioports_categories[i] != NULL; i++) {
                strcat(available, valid_ioports_categories[i]);
                if (valid_ioports_categories[i+1] != NULL) {
                    strcat(available, ", ");
                }
            }
            compiler_error(ERR_SEMANTIC, line_num,
                "Unknown ioports category '%s'. Available categories: %s", category, available);
            return;
        }

        // Build full path and validate property exists in the ioports table
        char full_path[512];
        snprintf(full_path, sizeof(full_path), "%s.%s", base_path, key);

        bool found = false;
        for (int i = 0; ioports[i].lua_path != NULL; i++) {
            if (strcmp(full_path, ioports[i].lua_path) == 0) {
                found = true;
                break;
            }
        }

        if (!found) {
            compiler_error(ERR_SEMANTIC, line_num,
                "Unknown ioports property '%s.%s'", base_path, key);
        }
    }
}

// ============================================================================
// --- Public Interceptor Implementations ---
// ============================================================================

// variables that are backed by functions
// PICO-8 builtins whose arguments are all numbers (see the call site).
static const char *pico8_numeric_builtins[] = {
    "rnd", "srand", "flr", "ceil", "abs", "min", "max", "mid", "sgn", "sin",
    "cos", "tan", "sqrt", "atan2", "sfx", "music", "spr", "sspr", "map",
    "mget", "mset", "fget", "fset", "pset", "pget", "rect", "rectfill",
    "circ", "circfill", "line", "cls", "color", "camera", "btn", "btnp",
    "pal", "palt", "clip", "fillp", NULL
};

// `rectfill(...)` in a variadic function (a cart's drawing wrapper): the
// builtins take a fixed argument list, counted at compile time, so a final
// `...` is spread into explicit arguments -- vararg #0, #1, ... up to the
// builtin's largest arity. Each reads nil when the caller passed fewer,
// which the builtins take as "omitted", as PICO-8 does.
static const struct { const char *name; int max_args; } pico8_arity[] = {
    { "spr", 7 }, { "sspr", 10 }, { "map", 7 }, { "rectfill", 5 }, { "rect", 5 },
    { "circfill", 4 }, { "circ", 4 }, { "line", 5 }, { "pset", 3 }, { "pget", 2 },
    { "print", 4 }, { "mget", 2 }, { "mset", 3 }, { "fget", 2 }, { "fset", 3 },
    { "sget", 2 }, { "sset", 3 }, { "sfx", 4 }, { "music", 3 }, { "camera", 2 },
    { "color", 1 }, { "cls", 1 }, { "btn", 2 }, { "btnp", 2 }, { "pal", 3 },
    { "palt", 2 }, { "clip", 5 }, { "fillp", 1 }, { NULL, 0 }
};

static void pico8_spread_vararg_args (ASTNode *node, const char *func_name)
{
    int max_args = 0;
    for (int i = 0; pico8_arity[i].name; i++)
        if (strcmp (pico8_arity[i].name, func_name) == 0) max_args = pico8_arity[i].max_args;
    if (max_args == 0) return;

    ASTNode *prev = NULL, *last = node->as.call.args_head;
    int before = 0;
    if (last == NULL) return;
    while (last->next != NULL) { prev = last; last = last->next; before++; }
    if (last->type != NODE_VARIADIC_EXPR || last->as.vararg.index != 0) return;

    ASTNode *head = NULL, *tail = NULL;
    for (int k = 0; k < max_args - before; k++) {
        ASTNode *v = make_node (NODE_VARIADIC_EXPR);
        v->line_number     = last->line_number;
        v->as.vararg.index = k;
        if (tail) tail->next = v; else head = v;
        tail = v;
    }
    if (head == NULL) {                  // no room left: drop the `...`
        if (prev) prev->next = NULL; else node->as.call.args_head = NULL;
        return;
    }
    if (prev) prev->next = head; else node->as.call.args_head = head;
}

// A call to a runtime routine taking exactly nargs values, pushed in order
// (the last at [BP+2]): missing ones are nil, extra ones are evaluated and
// dropped. -> dest_reg = R0.
bool emit_runtime_call_intrinsic (ASTNode *node, int dest_reg, int nargs, const char *routine)
{
    int n = 0;
    int r = allocate_pinned_register ();
    for (ASTNode *a = node->as.call.args_head; a != NULL; a = a->next, n++) {
        generate_asm (a, r);
        ensure_in_register (r);
        if (n < nargs) emit_asm ("    PUSH R%d\n", r);
    }
    for (; n < nargs; n++) {
        emit_asm ("    MOV R%d, BOXED_NIL\n", r);
        emit_asm ("    PUSH R%d\n", r);
    }
    unlock_pinned_register (r);
    emit_asm ("    CALL %s\n", routine);
    emit_asm ("    IADD SP, %d\n", nargs);
    if (dest_reg != 0) emit_asm ("    MOV R%d, R0\n", dest_reg);
    return true;
}

// TIC-80 reset() / PICO-8 run([param]): hardware back to its defaults, a
// black frame, then the cart from its first instruction with a fresh stack
// (exec.s __builtin_cart_restart). Arguments are evaluated for their side
// effects (run()'s parameter string isn't passed on).
bool emit_cart_restart_intrinsic (ASTNode *node, int dest_reg, const char *name)
{
    (void) dest_reg;
    emit_asm ("    ;; --- %s(): restart the cart ---\n", name);
    for (ASTNode *a = node->as.call.args_head; a != NULL; a = a->next) {
        int r = allocate_register ();
        generate_asm (a, r);
        unlock_register (r);
    }
    emit_asm ("    JMP __builtin_cart_restart ; never returns\n");
    return true;
}

// The 16.16 fixed-point value of a PICO-8 literal: the nearest multiple of
// 1/65536 (PICO-8 rounds: 0.1 is 0x0.199a). Values outside PICO-8's range
// are left alone.
double pico8_fix_literal (double v)
{
    if (!(v > -32768.0 && v < 32768.0)) return v;
    return round (v * 65536.0) / 65536.0;
}

// Parses a whole string as a PICO-8 number literal (decimal, 0x hex,
// optional sign). Returns false if anything but the number is present.
static bool pico8_parse_number_string (const char *str, double *out)
{
    if (str == NULL || *str == '\0') return false;
    const char *p = str;
    int sign = 1;
    if (*p == '-') { sign = -1; p++; }
    else if (*p == '+') p++;
    char *end = NULL;
    double v;
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
        if (!isxdigit ((unsigned char) p[2])) return false;
        v = (double) strtoul (p + 2, &end, 16);
    } else {
        if (!isdigit ((unsigned char) *p) && *p != '.') return false;
        v = strtod (p, &end);
    }
    if (end == NULL || *end != '\0') return false;
    *out = sign * v;
    return true;
}

// unpack(split"a,b,c") as the LAST argument of a builtin call (a common
// PICO-8 token-saving idiom: sspr(unpack(split"72,32,56,32,36,32"))) is
// expanded at compile time into the literal values. A computed table can't
// be expanded -- only its first value would be passed -- so that's an error.
static void pico8_expand_unpack_arg (ASTNode *node, const char *func_name)
{
    // only for the drawing/sound builtins (a user function's unpack()
    // argument is spread at run time, node/multivalue.c)
    if (node->as.call.is_method_call || strchr (func_name, '.') || strchr (func_name, ':') ||
        resolve_symbol (func_name) != NULL) return;
    if (!pico8_prelude_builtin ("unpack")) return;   // the cart's own unpack
    ASTNode **link = &node->as.call.args_head;
    while (*link != NULL && (*link)->next != NULL) link = &(*link)->next;
    ASTNode *last = *link;
    if (last == NULL || last->type != NODE_FUNCTION_CALL ||
        last->as.call.target == NULL || last->as.call.target->type != NODE_IDENTIFIER ||
        strcmp (last->as.call.target->as.id.name, "unpack") != 0) return;
    ASTNode *src = last->as.call.args_head;
    if (src != NULL && src->type == NODE_FUNCTION_CALL && src->as.call.target &&
        src->as.call.target->type == NODE_IDENTIFIER &&
        strcmp (src->as.call.target->as.id.name, "split") == 0 &&
        src->as.call.args_head && src->as.call.args_head->type == NODE_STRING &&
        (src->as.call.args_head->next == NULL ||
         src->as.call.args_head->next->type == NODE_STRING)) {
        const char *text = src->as.call.args_head->as.string_val.value;
        char sep = ',';
        if (src->as.call.args_head->next)
            sep = src->as.call.args_head->next->as.string_val.value[0];
        ASTNode *head = NULL, **tail = &head;
        const char *p = text;
        for (;;) {
            const char *e = sep ? strchr (p, sep) : NULL;
            size_t len = e ? (size_t)(e - p) : strlen (p);
            char *item = strndup (p, len);
            double v;
            ASTNode *n;
            if (pico8_parse_number_string (item, &v)) {
                n = make_node (NODE_NUMBER);
                n->as.number.val = pico8_fix_literal (v);
                free (item);
            } else {
                n = make_node_string (item);
            }
            n->line_number = node->line_number;
            *tail = n;
            tail = &n->next;
            if (!e) break;
            p = e + 1;
        }
        *link = head;
        return;
    }
    compiler_error (ERR_SEMANTIC, node->line_number,
        "unpack() as a builtin's argument is only supported on a literal split\"...\"; "
        "index the table instead (t[1], t[2], ...)");
}

// poke(a, unpack(t)) / poke2 / poke4 with a table only known at run time
// (a custom font: `poke(0x5600, unpack(split(font)))`): becomes the prelude's
// __p8_pokeu(width, a, t), which writes t's values one after another.
// Returns true when the call was rewritten into that ordinary call.
static bool pico8_rewrite_poke_unpack (ASTNode *node, const char *func_name)
{
    int w = strcmp (func_name, "poke")  == 0 ? 1 :
            strcmp (func_name, "poke2") == 0 ? 2 :
            strcmp (func_name, "poke4") == 0 ? 4 : 0;
    if (w == 0) return false;
    ASTNode *a = node->as.call.args_head;
    if (a == NULL || a->next == NULL || a->next->next != NULL) return false;
    ASTNode *u = a->next;
    if (u->type != NODE_FUNCTION_CALL || u->as.call.target == NULL ||
        u->as.call.target->type != NODE_IDENTIFIER ||
        strcmp (u->as.call.target->as.id.name, "unpack") != 0 ||
        u->as.call.args_head == NULL || u->as.call.args_head->next != NULL) return false;
    ASTNode *t = u->as.call.args_head;
    // a literal split"..." is expanded at compile time instead
    if (t->type == NODE_FUNCTION_CALL && t->as.call.target &&
        t->as.call.target->type == NODE_IDENTIFIER &&
        strcmp (t->as.call.target->as.id.name, "split") == 0 &&
        t->as.call.args_head && t->as.call.args_head->type == NODE_STRING) return false;

    ASTNode *wn = make_node (NODE_NUMBER);
    wn->as.number.val = w;
    wn->line_number = node->line_number;
    wn->next = a;
    a->next = t;
    t->next = NULL;
    node->as.call.args_head = wn;
    node->as.call.target = make_node_ident ("__p8_pokeu");
    node->as.call.target->line_number = node->line_number;
    return true;
}

bool pico8_fold_numeric_string_args (ASTNode *node, const char *func_name)
{
    if (pico8_rewrite_poke_unpack (node, func_name)) return true;
    pico8_expand_unpack_arg (node, func_name);

    bool numeric = false;
    for (int i = 0; pico8_numeric_builtins[i] != NULL; i++) {
        if (strcmp (func_name, pico8_numeric_builtins[i]) == 0) { numeric = true; break; }
    }
    if (!numeric) return false;
    for (ASTNode *a = node->as.call.args_head; a != NULL; a = a->next) {
        double v;
        if (a->type == NODE_STRING && pico8_parse_number_string (a->as.string_val.value, &v)) {
            ASTNode *next = a->next;
            a->type = NODE_NUMBER;
            a->as.number.val = pico8_fix_literal (v);
            a->next = next;
        }
    }
    return false;
}

int try_emit_action_intrinsic (const char *action, int  dest_reg)
{
    if (strcmp (action, "ioports.inp.inputs") == 0) {
        emit_get_gamepad_inputs_intrinsic (dest_reg);
        return (1);
    }

    return (0);
}

// ============================================================================
// --- Helper: Check if an AST node produces a raw hardware integer ---
// ============================================================================
// A call to the native-mode intrinsic `name` (not a function the program
// defines itself)
static bool is_native_intrinsic_call (ASTNode *node, const char *name)
{
    return node != NULL && node->type == NODE_FUNCTION_CALL &&
           node->as.call.target != NULL && node->as.call.target->type == NODE_IDENTIFIER &&
           strcmp (node->as.call.target->as.id.name, name) == 0 &&
           runtime_req.needs_vircon32 && !runtime_req.needs_pico8 && !runtime_req.needs_tic80 &&
           resolve_symbol (name) == NULL;
}

// rgba(...) in native Vircon32 mode
bool is_rgba_intrinsic_call (ASTNode *node)
{
    return is_native_intrinsic_call (node, "rgba");
}

// color(n) in native Vircon32 mode
bool is_color_intrinsic_call (ASTNode *node)
{
    return is_native_intrinsic_call (node, "color");
}

bool is_raw_integer_expression (ASTNode *node) {
    // rgba() and color() give a raw word too
    if (is_rgba_intrinsic_call (node) || is_color_intrinsic_call (node)) return true;
    if (node != NULL)
    {
        // 1. Check if the expression is a direct call to the hex() intrinsic
        if (node -> type    == NODE_FUNCTION_CALL) {
            ASTNode *target  = node -> as.call.target;
            if (target && target -> type == NODE_IDENTIFIER) {
                if (strcmp (target -> as.id.name, "hex") == 0) {
                    return (true);
                }
            }
        }
    }

    // (Future expansion: add checks here for bitwise operators like &, |, <<, etc.)

    return (false);
}

/*
int try_emit_call_vircon32_intrinsic(ASTNode *node, int dest_reg) {
}

int try_emit_call_pico8_intrinsic(ASTNode *node, int dest_reg) {
}

int try_emit_call_tic80_intrinsic(ASTNode *node, int dest_reg) {
}
*/

int try_emit_call_intrinsic(ASTNode *node, int dest_reg) {
    char func_name[256] = {0};
    if (!resolve_static_path(node->as.call.target, func_name)) {
        return 0; // Dynamic call, not an intrinsic
    }

    // A compile-time alias ("play = music.play") is resolved here, before
    // any dispatch, so an aliased call is indistinguishable from the real
    // path from this point on.
    {
        const char *aliased = resolve_intrinsic_alias(func_name);
        if (aliased != NULL) {
            snprintf(func_name, sizeof(func_name), "%s", aliased);
        }
        // A function the program defines itself shadows the built-in of
        // the same name, as in Lua: witchem_up.lua defines its own fget(),
        // fset() and pal(), and PICO-8/TIC-80 carts routinely redefine
        // helpers like these. So does a local of that name.
        else if (strchr(func_name, '.') == NULL) {
            SymbolNode *own = resolve_function_symbol(func_name);
            if (own != NULL && ((own->is_function && own->def_node != NULL && !own->is_c_native) ||
                                own->type != SYM_GLOBAL)) {
                return 0;
            }
        }
    }

    // --int: float(), int(), asfloat(), asint() and the math functions that
    // work differently on integers (intmode.c)
    if (g_int_mode || g_intmode_floatemu) {
        int handled = intmode_call_intrinsic (node, func_name, dest_reg);
        if (handled) return handled;
    }

    // =========================================================================
    // IOPorts Method Validation (e.g., ioports.gpu.clear())
    // =========================================================================
    if (strncmp(func_name, "ioports.", 8) == 0) {
        // FIX: Find the dot AFTER "ioports." (separates category from method)
        char* dot_pos = strchr(func_name + 8, '.');
        if (dot_pos) {
            // SAFE: Extract category with bounds checking
            char category[64];
            int cat_len = (int)(dot_pos - (func_name + 8));
            if (cat_len >= (int)sizeof(category)) cat_len = sizeof(category) - 1;
            if (cat_len > 0) {
                snprintf(category, sizeof(category), "%.*s", cat_len, func_name + 8);
            } else {
                category[0] = '\0';
            }

            // Validate category
            if (!is_valid_ioports_category(category)) {
                char available[256] = "";
                for (int i = 0; valid_ioports_categories[i] != NULL; i++) {
                    strcat(available, valid_ioports_categories[i]);
                    if (valid_ioports_categories[i+1] != NULL) {
                        strcat(available, ", ");
                    }
                }
                compiler_error(ERR_SEMANTIC, node->line_number,
                    "Unknown ioports category '%s'. Available categories: %s", category, available);
                return 0;
            }

            // SAFE: Extract method with bounds checking
            char method[64];
            snprintf(method, sizeof(method), "%s", dot_pos + 1);

            bool handled = false;

            // Handle known ioports methods
            if (strcmp(func_name, "ioports.gpu.clear") == 0) {
                emit_gpu_clear_intrinsic(node, dest_reg);
                handled = true;
            } else if (strcmp(func_name, "ioports.gpu.draw") == 0) {
                emit_gpu_draw_intrinsic(node, dest_reg);
                handled = true;
            } else if (strcmp(func_name, "ioports.gpu.blending") == 0) {
                emit_gpu_blending_intrinsic(node, dest_reg);
                handled = true;
            } else if (strcmp(func_name, "ioports.spu.command") == 0 ||
                       strcmp(func_name, "ioports.spu.cmd")     == 0) {
                emit_spu_cmd_intrinsic(node, dest_reg);
                handled = true;
            }
            else if (strcmp(func_name, "ioports.gpu.sync") == 0) {
                emit_system_wait_intrinsic();
                handled = true;
            }

            if (handled) {
                return 1;
            }

            // Category valid but method not found
            compiler_error(ERR_SEMANTIC, node->line_number,
                "Unknown ioports method '%s'", func_name);
            return 0;
        }
    }

    // =========================================================================
    // Non-ioports Intrinsics
    // =========================================================================

    // system.date()
    if (strcmp (func_name, "system.date") == 0) {
        int  ret_count  = emit_system_date_intrinsic (node, dest_reg);
        if (ret_count  > 0)
        {
            node -> as.call.return_count   = ret_count;
            return ret_count;
        }
        return 0;
    }

    // system.time()
    if (strcmp (func_name, "system.time") == 0) {
        int  ret_count = emit_system_time_intrinsic (node, dest_reg);
        if (ret_count > 0) {
            node -> as.call.return_count   = ret_count;
            return ret_count;
        }
        return 0;
    }

    // system.halt
    if (strcmp(func_name, "system.halt") == 0) {
        emit_system_halt_intrinsic();
        return 1;
    }

    // system.frames() / system.cycles(): the same read as the properties
    // system.frames / system.cycles (TIM_FrameCounter / TIM_CycleCounter)
    if (strcmp(func_name, "system.frames") == 0 || strcmp(func_name, "system.cycles") == 0) {
        if (node->as.call.args_head != NULL) {
            compiler_error(ERR_SEMANTIC, node->line_number, "%s() takes no arguments", func_name);
            return 0;
        }
        if (dest_reg != 0) {
            emit_asm("IN R%d, %s ; %s()\n", dest_reg,
                     func_name[7] == 'f' ? "TIM_FrameCounter" : "TIM_CycleCounter", func_name);
            if (!g_int_mode) emit_asm("CIF R%d\n", dest_reg);
        }
        return 1;
    }

    // system.wait / ioports.gpu.sync
    if (strcmp(func_name, "system.wait") == 0 ) {
        emit_system_wait_intrinsic();
        return 1;
    }

    // NEW: hard error for any other system.* call. Without this, an
    // unrecognized system.foo() -- like every other dotted call --
    // desugars to a NODE_TABLE_GET target, which skips the generic
    // "Undeclared function" check in node_function_call() and silently
    // miscompiles into a dynamic lookup against a "system" global table
    // that doesn't exist. See AUDIT_string_functionality.md section 2 for
    // the full explanation (written against string.*, but the mechanism
    // is identical for every dotted prefix handled in this function).
    if (strncmp(func_name, "system.", 7) == 0) {
        compiler_error(ERR_SEMANTIC, node->line_number,
            "Unknown system function '%s'", func_name);
        return 0;
    }

    // synth.* -- V32SYNTH (--#tone, synth.c, runtime/synth.s). A program's
    // own `synth` global or function keeps the name.
    if (strncmp(func_name, "synth.", 6) == 0 && resolve_symbol ("synth") == NULL &&
        resolve_function_symbol ("synth") == NULL) {
        return emit_synth_intrinsic (node, dest_reg, func_name);
    }

    // arena.* -- --gc arena (gc.c, runtime/arena.s), every API mode. A
    // program's own `arena` global or table keeps the name.
    if (strncmp(func_name, "arena.", 6) == 0 && resolve_symbol ("arena") == NULL &&
        resolve_function_symbol ("arena") == NULL) {
        return emit_arena_intrinsic (node, dest_reg, func_name);
    }

    // collectgarbage([opt]) -- --gc marksweep (gc.c, runtime/marksweep.s),
    // every API mode. A program's own collectgarbage keeps the name.
    if (strcmp(func_name, "collectgarbage") == 0 && resolve_symbol ("collectgarbage") == NULL &&
        resolve_function_symbol ("collectgarbage") == NULL) {
        return emit_collectgarbage_intrinsic (node, dest_reg);
    }

    // kbd.* -- v32kbd keyboard, every API mode (v32kbd.c)
    if (strncmp(func_name, "kbd.", 4) == 0 && resolve_symbol ("kbd") == NULL) {
        return try_emit_kbd_namespace_intrinsic (node, dest_reg, func_name);
    }

    // mouse() / mouse.* -- v32mouse mouse, every API mode (v32mouse.c).
    // (A function or global of the program's own named mouse replaces
    // them; a bare mouse() of its own never gets here.)
    if (strcmp(func_name, "mouse") == 0 && resolve_symbol ("mouse") == NULL) {
        return emit_v32mouse_intrinsic (node, dest_reg);
    }
    if (strncmp(func_name, "mouse.", 6) == 0 && resolve_symbol ("mouse") == NULL &&
        resolve_function_symbol ("mouse") == NULL) {
        return try_emit_mouse_namespace_intrinsic (node, dest_reg, func_name);
    }

    // hex("0x...")
    if (strcmp(func_name, "hex") == 0) {
        return emit_hex_intrinsic(node, dest_reg);
    }

    //////////////////////////////////////////////////////////////////////////
    //
    // Vircon32 Fantasy console API intrinsics: spr(), btn(), btnp(), ...
    //
    //////////////////////////////////////////////////////////////////////////

    if ((runtime_req.needs_vircon32 == true)  &&
        (runtime_req.needs_pico8    == false) &&
        (runtime_req.needs_tic80    == false))
    {
        //try_emit_call_vircon32_instinsic (node, dest_reg);

        // color(n) -> the number as a raw 32-bit word (gpu.c)
        if (strcmp (func_name, "color") == 0)
        {
            return (emit_color_intrinsic (node, dest_reg));
        }

        // rgba(r, g, b [, a]) -> raw packed 0xAABBGGRR word (gpu.c)
        if (strcmp (func_name, "rgba") == 0)
        {
            return (emit_rgba_intrinsic (node, dest_reg));
        }

        // spr()
        if (strcmp (func_name, "spr") == 0)
        {
            return (emit_vircon32_spr_intrinsic (node, dest_reg));
        }

        // btn()
        if (strcmp (func_name, "btn") == 0)
        {
            return (emit_vircon32_btn_intrinsic (node, dest_reg));
        }

        // btnp()
        if (strcmp (func_name, "btnp") == 0)
        {
            return (emit_vircon32_btnp_intrinsic (node, dest_reg));
        }

        // rect() / rectfill() -- rectangle outline / filled, from 2 corners
        if (strcmp (func_name, "rect") == 0)
        {
            return (emit_vircon32_rect_intrinsic (node, dest_reg, false));
        }
        if (strcmp (func_name, "rectfill") == 0)
        {
            return (emit_vircon32_rect_intrinsic (node, dest_reg, true));
        }

        // key() / keyp() -- v32kbd keyboard, native key codes (v32kbd.c)
        if (strcmp (func_name, "key") == 0 || strcmp (func_name, "keyp") == 0)
        {
            return (emit_v32kbd_key_intrinsic (node, dest_reg, func_name, false));
        }

        // music.* / sfx.* -- native Vircon32 sound API
        if (strncmp(func_name, "music.", 6) == 0 ||
            strncmp(func_name, "sfx.",   4) == 0) {
            return try_emit_sound_namespace_intrinsic (node, dest_reg, func_name);
        }

        // memcard.* -- native Vircon32 persistent memory card
        if (strncmp(func_name, "memcard.", 8) == 0) {
            return try_emit_memcard_namespace_intrinsic (node, dest_reg, func_name);
        }

        // tilemap.* -- native Vircon32 tilemap
        if (strncmp(func_name, "tilemap.", 8) == 0) {
            if (strcmp(func_name, "tilemap.get") == 0) {
                return emit_vircon32_tilemap_get_intrinsic(node, dest_reg);
            }
            if (strcmp(func_name, "tilemap.set") == 0) {
                return emit_vircon32_tilemap_set_intrinsic(node, dest_reg);
            }
            if (strcmp(func_name, "tilemap.render") == 0) {
                return emit_vircon32_tilemap_render_intrinsic(node, dest_reg);
            }
            compiler_error(ERR_SEMANTIC, node -> line_number,
                           "Unknown tilemap method: %s", func_name);
            return false;
        }
    }

    //////////////////////////////////////////////////////////////////////////
    //
    // PICO-8 Fantasy console intrinsics: spr(), btn(), btnp(), ...
    //
    //////////////////////////////////////////////////////////////////////////

    else if (runtime_req.needs_pico8 == true)
    {
        //try_emit_call_pico8_intrinsic (node, dest_reg);

        // PICO-8 coerces numeric strings wherever a number is expected, and
        // token-saving carts lean on it: rnd"128", sfx"38", music"-1".
        // Literal arguments are folded to numbers here; a runtime string
        // reaching a numeric argument is converted by the runtime helpers.
        if (pico8_fold_numeric_string_args (node, func_name)) {
            return 0;       // rewritten into an ordinary call (see above)
        }
        pico8_spread_vararg_args (node, func_name);

        // spr()
        if (strcmp (func_name, "spr") == 0)
        {
            return (emit_pico8_spr_intrinsic (node, dest_reg));
        }

        // btn()
        if (strcmp (func_name, "btn") == 0)
        {
            return (emit_pico8_btn_intrinsic (node, dest_reg));
        }

        // btnp()
        if (strcmp (func_name, "btnp") == 0)
        {
            return (emit_pico8_btnp_intrinsic (node, dest_reg));
        }

        //////////////////////////////////////////////////////////////////////////
        //
        // PICO-8 bare math globals: flr/ceil/abs/min/max/rnd/srand/sgn/mid
        // Aliases onto the existing math.* intrinsics where semantics match
        // exactly; rnd()/sgn()/mid() get their own bodies below where
        // PICO-8 diverges from Lua's math library.
        //
        //////////////////////////////////////////////////////////////////////////

        if (strcmp (func_name, "flr")   == 0)
        {
            return (emit_math_floor_intrinsic (node, dest_reg));
        }

        if (strcmp (func_name, "ceil")  == 0)
        {
            return (emit_math_ceil_intrinsic (node, dest_reg));
        }

        if (strcmp (func_name, "abs")   == 0)
        {
            return (emit_math_abs_intrinsic (node, dest_reg));
        }

        if (strcmp (func_name, "sqrt")  == 0)
        {
            runtime_req.needs_math = true;
            return (emit_pico8_sqrt_intrinsic (node, dest_reg));
        }

        if (strcmp (func_name, "flip")  == 0)
        {
            return (emit_pico8_flip_intrinsic (node, dest_reg));
        }

        // PICO-8 treats a missing min()/max() argument as 0: max(x) == max(x, 0)
        if ((strcmp (func_name, "min") == 0 || strcmp (func_name, "max") == 0) &&
            node->as.call.args_head != NULL && node->as.call.args_head->next == NULL)
        {
            ASTNode *zero = make_node (NODE_NUMBER);
            zero->as.number.val = 0.0;
            node->as.call.args_head->next = zero;
        }

        if (strcmp (func_name, "min")   == 0)
        {
            return (emit_math_min_intrinsic (node, dest_reg));
        }

        if (strcmp (func_name, "max")   == 0)
        {
            return (emit_math_max_intrinsic (node, dest_reg));
        }

        if (strcmp (func_name, "srand") == 0)
        {
            return (emit_math_randomseed_intrinsic (node, dest_reg));
        }
    
        if (strcmp (func_name, "rnd")   == 0)
        {
            return (emit_pico8_rnd_intrinsic (node, dest_reg));
        }

        if (strcmp (func_name, "sgn")   == 0)
        {
            return (emit_pico8_sgn_intrinsic (node, dest_reg));
        }

        if (strcmp (func_name, "mid")   == 0)
        {
            return (emit_pico8_mid_intrinsic (node, dest_reg));
        }

        // sin() -- PICO-8 turns-based, inverted
        if (strcmp (func_name, "sin") == 0)
        {
            return (emit_pico8_sin_intrinsic (node, dest_reg));
        }

        // cos() -- PICO-8 turns-based, NOT inverted
        if (strcmp (func_name, "cos") == 0)
        {
            return (emit_pico8_cos_intrinsic (node, dest_reg));
        }

        // the pause menu's plumbing (pico8_prelude.c __p8_pausemenu)
        if (strcmp (func_name, "__p8_menu_hook") == 0)
        {
            return (emit_pico8_menu_hook_intrinsic (node, dest_reg));
        }
        if (strcmp (func_name, "__p8_start_pressed") == 0)
        {
            return (emit_pico8_start_pressed_intrinsic (node, dest_reg));
        }

        // run([param]) -- start the cart over (exec.s __builtin_cart_restart)
        if (strcmp (func_name, "run") == 0)
        {
            return (emit_cart_restart_intrinsic (node, dest_reg, "run"));
        }

        // the prelude stat(): the devkit mouse, stat(32..34) (v32mouse.c)
        if (strcmp (func_name, "__p8_stat") == 0)
        {
            return (emit_pico8_stat_intrinsic (node, dest_reg));
        }

        // the prelude cursor()'s state access (pico8.s)
        if (strcmp (func_name, "__p8_cursor_get") == 0)
        {
            return (emit_pico8_cursor_get_intrinsic (node, dest_reg));
        }
        if (strcmp (func_name, "__p8_cursor_set") == 0)
        {
            return (emit_pico8_cursor_set_intrinsic (node, dest_reg));
        }

        // __p8_split1(s, sep, conv) -- the prelude split()'s native fast path
        if (strcmp (func_name, "__p8_split1") == 0)
        {
            return (emit_pico8_split1_intrinsic (node, dest_reg));
        }

        // atan2(dx, dy) -- PICO-8 turns-based, screen space
        if (strcmp (func_name, "atan2") == 0)
        {
            return (emit_pico8_atan2_intrinsic (node, dest_reg));
        }

        // tan() -- PICO-8 turns-based, inverted via sin/cos
        if (strcmp (func_name, "tan") == 0)
        {
            return (emit_pico8_tan_intrinsic (node, dest_reg));
        }

        // add()
        if (strcmp (func_name, "add")   == 0)
        {
            return (emit_pico8_add_intrinsic (node, dest_reg));
        }

        // cls()
        if (strcmp (func_name, "cls") == 0)
        {
            return (emit_pico8_cls_intrinsic (node, dest_reg));
        }

        // mget()
        if (strcmp (func_name, "mget") == 0)
        {
            return (emit_pico8_mget_intrinsic(node, dest_reg));
        }

        // mset()
        if (strcmp (func_name, "mset") == 0)
        {
            return (emit_pico8_mset_intrinsic (node, dest_reg));
        }

        // map()
        if (strcmp (func_name, "map") == 0)
        {
            return (emit_pico8_map_intrinsic (node, dest_reg));
        }

        // foreach()
        if (strcmp (func_name, "foreach") == 0)
        {
            return (emit_pico8_foreach_intrinsic (node, dest_reg));
        }

        // music()
        if (strcmp (func_name, "music") == 0)
        {
            return (emit_pico8_music_intrinsic (node, dest_reg));
        }

        // sfx()
        if (strcmp (func_name, "sfx") == 0)
        {
            return (emit_pico8_sfx_intrinsic (node, dest_reg));
        }

        // count()
        if (strcmp (func_name, "count") == 0)
        {
            return (emit_pico8_count_intrinsic (node, dest_reg));
        }

        // del()
        if (strcmp (func_name, "del") == 0)
        {
            return (emit_pico8_del_intrinsic (node, dest_reg));
        }

        // camera()
        if (strcmp (func_name, "camera") == 0)
        {
            return (emit_pico8_camera_intrinsic (node, dest_reg));
        }

            // rectfill()
        if (strcmp (func_name, "rectfill") == 0)
        {
            return (emit_pico8_rectfill_intrinsic (node, dest_reg));
        }

        // circfill()
        if (strcmp (func_name, "circfill") == 0)
        {
            return (emit_pico8_circfill_intrinsic (node, dest_reg));
        }

        // line()
        if (strcmp (func_name, "line") == 0)
        {
            return (emit_pico8_line_intrinsic (node, dest_reg));
        }

        // print() -- PICO-8 coordinate/color wrapper over __builtin_print
        if (strcmp (func_name, "print") == 0)
        {
            runtime_req.needs_print   = true;
            runtime_req.needs_strings = true;
            return (emit_pico8_print_intrinsic (node, dest_reg));
        }

        if (strcmp (func_name, "sspr")  == 0) return (emit_pico8_sspr_intrinsic  (node, dest_reg));
        // time() / t() -- seconds, counted in PICO-8 frames
        if (strcmp (func_name, "time") == 0 || strcmp (func_name, "t") == 0)
        {
            return (emit_pico8_time_intrinsic (node, dest_reg));
        }

        // peek/poke family, memcpy, memset, reload, cstore, sget/sset,
        // cartdata/dget/dset -- emulated 64 KB RAM (pico8mem.c)
        if (emit_pico8_memory_intrinsic (node, func_name, dest_reg))
        {
            return true;
        }
        if (strcmp (func_name, "rect")  == 0) return (emit_pico8_rect_intrinsic  (node, dest_reg));
        if (strcmp (func_name, "pset")  == 0) return (emit_pico8_pset_intrinsic  (node, dest_reg));
        if (strcmp (func_name, "circ")  == 0) return (emit_pico8_circ_intrinsic  (node, dest_reg));
        if (strcmp (func_name, "color") == 0) return (emit_pico8_color_intrinsic (node, dest_reg));
        if (strcmp (func_name, "fget")  == 0) return (emit_pico8_fget_intrinsic  (node, dest_reg));
        if (strcmp (func_name, "fset")  == 0) return (emit_pico8_fset_intrinsic  (node, dest_reg));
        if (strcmp (func_name, "pal")   == 0) return (emit_pico8_pal_intrinsic   (node, dest_reg, "pal"));
        if (strcmp (func_name, "palt")  == 0) return (emit_pico8_pal_intrinsic   (node, dest_reg, "palt"));
        if (strcmp (func_name, "clip")  == 0) return (emit_pico8_pal_intrinsic   (node, dest_reg, "clip"));
        if (strcmp (func_name, "fillp") == 0) return (emit_pico8_pal_intrinsic   (node, dest_reg, "fillp"));

        // sub(s, i [, j]) -- PICO-8's bare name for string.sub
        if (strcmp (func_name, "sub") == 0)
        {
            runtime_req.needs_strings = true;
            return (emit_string_sub_intrinsic (node, dest_reg));
        }

        // all(t): `for v in all(t)` is lowered inline by node_for_generic
        // (node/loop.c) and never reaches here. Any other use is a call of
        // the prelude's all() function (pico8_prelude.c), which returns
        // PICO-8's iterator closure, so it is an ordinary call.
    }

    //////////////////////////////////////////////////////////////////////////
    //
    // TIC80 Fantasy console intrinsics: spr(), btn(), btnp(), ...
    //
    //////////////////////////////////////////////////////////////////////////

    else if (runtime_req.needs_tic80 == true)
    {
        //try_emit_call_tic80_intrinsic (node, dest_reg);

        // spr()
        if (strcmp (func_name, "spr") == 0)
        {
            return (emit_tic80_spr_intrinsic (node));
        }

        // btn()
        if (strcmp (func_name, "btn") == 0)
        {
            return (emit_tic80_btn_intrinsic (node, dest_reg));
        }

        // btnp()
        if (strcmp (func_name, "btnp") == 0)
        {
            return (emit_tic80_btnp_intrinsic (node, dest_reg));
        }

        // cls()
        if (strcmp (func_name, "cls") == 0)
        {
            return (emit_tic80_cls_intrinsic (node));
        }

        // mget()
        if (strcmp (func_name, "mget") == 0)
        {
            return (emit_tic80_mget_intrinsic(node, dest_reg));
        }

        // mset()
        if (strcmp (func_name, "mset") == 0)
        {
            return (emit_tic80_mset_intrinsic (node, dest_reg));
        }

        // map()
        if (strcmp (func_name, "map") == 0)
        {
            return (emit_tic80_map_intrinsic (node));
        }

        // play()
        if (strcmp (func_name, "play") == 0)
        {
            return (emit_tic80_play_intrinsic (node, dest_reg));
        }

        // sfx()
        if (strcmp (func_name, "sfx") == 0)
        {
            return (emit_tic80_sfx_intrinsic (node, dest_reg));
        }

        // music()
        if (strcmp (func_name, "music") == 0)
        {
            return (emit_tic80_music_intrinsic (node, dest_reg));
        }

        if (strcmp (func_name, "trace") == 0)
        {
            return emit_tic80_stub_intrinsic (node, func_name, dest_reg);
        }

        // key() / keyp() -- v32kbd keyboard, TIC-80 key codes (v32kbd.c)
        if (strcmp (func_name, "key") == 0 || strcmp (func_name, "keyp") == 0)
        {
            return (emit_v32kbd_key_intrinsic (node, dest_reg, func_name, true));
        }

        // peek/poke family, memcpy, memset -- emulated 96 KB RAM
        if (strncmp (func_name, "peek", 4) == 0 || strncmp (func_name, "poke", 4) == 0 ||
            strcmp (func_name, "memcpy") == 0 || strcmp (func_name, "memset") == 0)
        {
            if (emit_tic80_memory_intrinsic (node, func_name, dest_reg)) return true;
        }

        // pmem() - persistent memory
        if (strcmp (func_name, "pmem") == 0)
        {
            return (emit_tic80_pmem_intrinsic (node, dest_reg));
        }

        // fget() - sprite flags
        if (strcmp (func_name, "fget") == 0)
        {
            return (emit_tic80_fget_intrinsic (node, dest_reg));
        }

        // fset() - sprite flags
        if (strcmp (func_name, "fset") == 0)
        {
            return (emit_tic80_fset_intrinsic (node, dest_reg));
        }

        // sync() - adjust memory banks
        if (strcmp (func_name, "sync") == 0)
        {
            return (emit_tic80_sync_intrinsic (node, dest_reg));
        }

        // pix() -- set/read a single pixel
        if (strcmp (func_name, "pix") == 0)
        {
            return (emit_tic80_pix_intrinsic (node, dest_reg));
        }

        // line()
        if (strcmp (func_name, "line") == 0)
        {
            return (emit_tic80_line_intrinsic (node, dest_reg));
        }

        // rect() -- filled rectangle
        if (strcmp (func_name, "rect") == 0)
        {
            return (emit_tic80_rect_intrinsic (node, dest_reg));
        }

        // tri() -- filled triangle
        if (strcmp (func_name, "tri") == 0)
        {
            return (emit_tic80_tri_intrinsic (node, dest_reg));
        }

        // rectb() -- rectangle border
        if (strcmp (func_name, "rectb") == 0)
        {
            return (emit_tic80_rectb_intrinsic (node, dest_reg));
        }

        // circ() -- filled circle
        if (strcmp (func_name, "circ") == 0)
        {
            return (emit_tic80_circ_intrinsic (node, dest_reg));
        }

        // circb() -- circle border only
        if (strcmp (func_name, "circb") == 0)
        {
            return (emit_tic80_circb_intrinsic (node, dest_reg));
        }

        // time() -- returns milliseconds since cartridge began execution
        if (strcmp (func_name, "time") == 0)
        {
            return (emit_tic80_time_intrinsic (node, dest_reg));
        }

        // reset() -- start the cart over (exec.s __builtin_cart_restart)
        if (strcmp (func_name, "reset") == 0)
        {
            return (emit_cart_restart_intrinsic (node, dest_reg, "reset"));
        }

        // exit() -- request the cart stop after the current frame
        if (strcmp (func_name, "exit") == 0)
        {
            return (emit_tic80_exit_intrinsic (node, dest_reg));
        }
    }

    // print()
    if (strcmp (func_name, "print")  == 0) {
        runtime_req.needs_print       = true;
        runtime_req.needs_strings     = true;

        if (runtime_req.needs_tic80  == true)
        {
            return (emit_tic80_print_intrinsic (node, dest_reg));
        }
        else
        {
            emit_print_intrinsic (node);
            return (1);
        }
    }

    // printf()
    // There is no printf runtime routine: the call used to compile to a
    // CALL of an undefined label and fail only in the assembler. A user
    // function named printf is still called normally.
    if (strcmp(func_name, "printf") == 0 && resolve_function_symbol ("printf") == NULL
        && resolve_symbol ("printf") == NULL) {
        compiler_error (ERR_SEMANTIC, node->line_number,
            "printf() is not available: use print(x, y, string.format(fmt, ...))");
    }

    //////////////////////////////////////////////////////////////////////////
    //
    // string library intrinsics
    //
    //////////////////////////////////////////////////////////////////////////

    // check if strings are used (include runtime routines)
    if (strncmp (func_name, "string.", 7) == 0)
    {
        runtime_req.needs_strings          = true;
    }

    // string.byte(s [, i [, j]])
    if (strcmp (func_name, "string.byte") == 0)
    {
        return emit_string_byte_intrinsic(node, dest_reg);
    }

    // string.char(b1, b2, ..., bn)
    if (strcmp (func_name, "string.char") == 0)
    {
        return emit_string_char_intrinsic(node, dest_reg);
    }

    // Core type conversion
    if (strcmp (func_name, "tostring")    == 0)
    {
        runtime_req.needs_strings          = true;
        return emit_tostring_intrinsic(node, dest_reg);
    }

    if (strcmp(func_name, "tonumber") == 0)
    {
        runtime_req.needs_strings          = true;
        return emit_tonumber_intrinsic(node, dest_reg);
    }

    // Metatables (table.s): setmetatable / getmetatable / rawget / rawset /
    // rawlen / rawequal
    {
        static const struct { const char *name; int nargs; const char *routine; } mt[] = {
            { "setmetatable", 2, "__builtin_setmetatable" },
            { "getmetatable", 1, "__builtin_getmetatable" },
            { "rawget",       2, "__builtin_rawget" },
            { "rawset",       3, "__builtin_rawset" },
            { "rawlen",       1, "__builtin_rawlen" },
            { "rawequal",     2, "__builtin_eq" },
        };
        for (size_t i = 0; i < sizeof (mt) / sizeof (mt[0]); i++) {
            if (strcmp (func_name, mt[i].name) == 0) {
                if (strcmp (mt[i].name, "rawequal") == 0) runtime_req.needs_strings = true;
                return emit_runtime_call_intrinsic (node, dest_reg, mt[i].nargs, mt[i].routine);
            }
        }
    }

    // string.format(format, ...)
    if (strcmp(func_name, "string.format") == 0)
    {
        runtime_req.needs_strings = true;
        return emit_string_format_intrinsic(node, dest_reg);
    }

    // NEW: string.len(s) -- the runtime routine (__builtin_string_len)
    // already existed and is correct (it's what the # operator calls);
    // it was simply never reachable from string.len(...) call syntax.
    if (strcmp(func_name, "string.len") == 0)
    {
        return emit_string_len_intrinsic(node, dest_reg);
    }

    // NEW: string.sub(s, i [, j])
    if (strcmp(func_name, "string.sub") == 0)
    {
        return emit_string_sub_intrinsic(node, dest_reg);
    }

    // NEW: string.upper(s)
    if (strcmp(func_name, "string.upper") == 0)
    {
        return emit_string_upper_intrinsic(node, dest_reg);
    }

    // NEW: string.lower(s)
    if (strcmp(func_name, "string.lower") == 0)
    {
        return emit_string_lower_intrinsic(node, dest_reg);
    }

    // NEW: string.rep(s, n)
    if (strcmp(func_name, "string.rep") == 0)
    {
        return emit_string_rep_intrinsic(node, dest_reg);
    }

    // NEW: string.reverse(s)
    if (strcmp(func_name, "string.reverse") == 0)
    {
        return emit_string_reverse_intrinsic(node, dest_reg);
    }

    // NEW: string.find(s, pattern) -- PLAIN substring search only, no Lua
    // pattern magic characters, no init/plain-flag arguments. See the
    // header comment on emit_string_find_intrinsic() below.
    if (strcmp(func_name, "string.find") == 0)
    {
        return emit_string_find_intrinsic(node, dest_reg);
    }

    // NEW: string.gsub(s, pattern, repl) -- PLAIN substring replacement
    // only, single return value (no substitution count, no n-limit). See
    // the header comment on emit_string_gsub_intrinsic() below.
    if (strcmp(func_name, "string.gsub") == 0)
    {
        return emit_string_gsub_intrinsic(node, dest_reg);
    }

    // NEW: hard error for any remaining string.* call -- covers typos,
    // and (until they're implemented) string.match/string.gmatch. See
    // AUDIT_string_functionality.md section 2. This must stay AFTER every
    // recognized string.* case above and BEFORE the math.* section below.
    if (strncmp(func_name, "string.", 7) == 0)
    {
        compiler_error(ERR_SEMANTIC, node->line_number,
            "Unknown string method '%s'", func_name);
        return 0;
    }

    //////////////////////////////////////////////////////////////////////////
    //
    // math library intrinsics
    //
    //////////////////////////////////////////////////////////////////////////

    // check if math is used (include runtime routines)
    if (strncmp (func_name, "math.", 5) == 0)
    {
        runtime_req.needs_math           = true;
    }

    // math.sin(x)
    if (strcmp(func_name, "math.sin")   == 0) {
        return emit_math_sin_intrinsic(node, dest_reg);
    }

    // math.abs(x)
    if (strcmp(func_name, "math.abs")   == 0) {
        return emit_math_abs_intrinsic(node, dest_reg);
    }

    // math.ceil(x)
    if (strcmp(func_name, "math.ceil")  == 0) {
        return emit_math_ceil_intrinsic(node, dest_reg);
    }

    // math.acos(x)
    if (strcmp(func_name, "math.acos")  == 0) {
        return emit_math_acos_intrinsic(node, dest_reg);
    }

    // math.log(x)
    if (strcmp(func_name, "math.log")   == 0) {
        return emit_math_log_intrinsic(node, dest_reg);
    }

    // math.pow(x, y)
    if (strcmp(func_name, "math.pow")   == 0) {
        return emit_math_pow_intrinsic(node, dest_reg);
    }

    // math.atan2(y, x)
    if (strcmp(func_name, "math.atan2") == 0) {
        return emit_math_atan2_intrinsic(node, dest_reg);
    }

    // math.floor(x)
    if (strcmp(func_name, "math.floor") == 0) {
        return emit_math_floor_intrinsic(node, dest_reg);
    }

    // math.sqrt(x)
    if (strcmp(func_name, "math.sqrt")   == 0) {
        return emit_math_sqrt_intrinsic(node, dest_reg);
    }

    // math.random([m[, n]])
    if (strcmp(func_name, "math.random") == 0) {
        return emit_math_random_intrinsic(node, dest_reg);
    }

    // math.randomseed(x)
    if (strcmp(func_name, "math.randomseed") == 0) {
        return emit_math_randomseed_intrinsic(node, dest_reg);
    }

    // math.cos(x)
    if (strcmp(func_name, "math.cos") == 0) {
        return emit_math_cos_intrinsic(node, dest_reg);
    }

    // math.atan(x)
    if (strcmp(func_name, "math.atan") == 0) {
        return emit_math_atan_intrinsic(node, dest_reg);
    }

    // math.exp(x)
    if (strcmp(func_name, "math.exp") == 0) {
        return emit_math_exp_intrinsic(node, dest_reg);
    }

    // math.fmod(x, y)
    if (strcmp(func_name, "math.fmod") == 0) {
        return emit_math_fmod_intrinsic(node, dest_reg);
    }

    // math.max(x, y)
    if (strcmp(func_name, "math.max") == 0) {
        return emit_math_max_intrinsic(node, dest_reg);
    }

    // math.min(x, y)
    if (strcmp(func_name, "math.min") == 0) {
        return emit_math_min_intrinsic(node, dest_reg);
    }

    // math.asin(x)
    if (strcmp(func_name, "math.asin") == 0) {
        return emit_math_asin_intrinsic(node, dest_reg);
    }

    // math.tan(x)
    if (strcmp(func_name, "math.tan") == 0) {
        return emit_math_tan_intrinsic(node, dest_reg);
    }

    // math.deg(x)
    if (strcmp(func_name, "math.deg") == 0) {
        return emit_math_deg_intrinsic(node, dest_reg);
    }

    // math.rad(x)
    if (strcmp(func_name, "math.rad") == 0) {
        return emit_math_rad_intrinsic(node, dest_reg);
    }

    // math.log10(x)
    if (strcmp(func_name, "math.log10") == 0) {
        return emit_math_log10_intrinsic(node, dest_reg);
    }

    // math.cosh(x)
    if (strcmp(func_name, "math.cosh") == 0) {
        return emit_math_cosh_intrinsic(node, dest_reg);
    }

    // math.sinh(x)
    if (strcmp(func_name, "math.sinh") == 0) {
        return emit_math_sinh_intrinsic(node, dest_reg);
    }

    // math.tanh(x)
    if (strcmp(func_name, "math.tanh") == 0) {
        return emit_math_tanh_intrinsic(node, dest_reg);
    }

    // math.frexp(x)
    if (strcmp(func_name, "math.frexp") == 0) {
        int ret_count = emit_math_frexp_intrinsic(node, dest_reg);
        if (ret_count > 0) {
            // Store return count in node for multiple assignment handling
            node->as.call.return_count = ret_count;
            return ret_count;
        }
        return 0;
    }

    // math.ldexp(x)
    if (strcmp(func_name, "math.ldexp") == 0) {
        int ret_count = emit_math_ldexp_intrinsic(node, dest_reg);
        if (ret_count > 0) {
            // Store return count in node for multiple assignment handling
            node->as.call.return_count = ret_count;
            return ret_count;
        }
        return 0;
    }

    // math.modf(x)
    if (strcmp(func_name, "math.modf") == 0) {
        int ret_count = emit_math_modf_intrinsic(node, dest_reg);
        if (ret_count > 0) {
            // Store return count in node for multiple assignment handling
            node->as.call.return_count = ret_count;
            return ret_count;
        }
        return 0;
    }

    // NEW: hard error for any remaining math.* call -- same rationale as
    // the string.* guard above. Must stay AFTER every recognized math.*
    // case and BEFORE pairs/ipairs/type/table.* below.
    if (strncmp(func_name, "math.", 5) == 0)
    {
        compiler_error(ERR_SEMANTIC, node->line_number,
            "Unknown math function '%s'", func_name);
        return 0;
    }

    // loop iters
    if (strcmp(func_name, "pairs") == 0) {
        return emit_pairs_intrinsic(node);
    }
    if (strcmp(func_name, "ipairs") == 0) {
        return emit_ipairs_intrinsic(node);
    }

    // type(x)
    if (strcmp(func_name, "type") == 0) {
        return emit_type_intrinsic(node, dest_reg);
    }

    // tables

    if (strcmp(func_name, "table.insert") == 0) {
        return emit_table_insert_intrinsic(node, dest_reg);
    }

    if (strcmp(func_name, "table.remove") == 0) {
        return emit_table_remove_intrinsic(node, dest_reg);
    }

    if (strcmp(func_name, "table.move") == 0) {
        return emit_table_move_intrinsic(node, dest_reg);
    }

    if (strcmp(func_name, "table.concat") == 0) {
        return emit_table_concat_intrinsic(node, dest_reg);
    }

    if (strcmp(func_name, "table.sort") == 0) {
        return emit_table_sort_intrinsic(node, dest_reg);
    }

    if (strcmp(func_name, "table.pack") == 0) {
        return emit_table_pack_intrinsic(node, dest_reg);
    }

    if (strcmp(func_name, "table.unpack") == 0) {
        return emit_table_unpack_intrinsic(node, dest_reg);
    }

    // NEW: hard error for any remaining table.* call -- same rationale as
    // the string.* guard above.
    if (strncmp(func_name, "table.", 6) == 0)
    {
        //compiler_error(ERR_SEMANTIC, node->line_number,
        //               "Unknown table function '%s'", func_name);
        return 0;
    }

    return 0; // Not an intrinsic
}

int  try_emit_table_set_intrinsic (ASTNode *table_expr, ASTNode *key_expr, ASTNode *val_node) {
    char base_path[256] = {0};

    if (!resolve_static_path(table_expr, base_path)) {
        return 0;
    }

    // memcard[position] = value -- bracket sugar for memcard.save(value,
    // position). Checked here, before the NODE_STRING requirement below,
    // since position is a number/expression, not a string key like every
    // other path this function handles. Restricted to a non-string key so
    // this never intercepts memcard.save(...)/.load(...)/.title(...)
    // themselves, which also parse as base_path == "memcard" but with a
    // NODE_STRING key ("save"/"load"/"title") -- those still fall through
    // to try_emit_call_intrinsic()'s dispatch untouched.
    if (strcmp(base_path, "memcard") == 0 &&
        (key_expr == NULL || key_expr->type != NODE_STRING)) {
        if (runtime_req.needs_pico8 || runtime_req.needs_tic80) {
            compiler_error(ERR_SEMANTIC, yylineno,
                "'memcard[...]' is the native Vircon32 memory card API and is not "
                "available under the pico8/tic80 API modes");
            return 1;
        }
        // Always "handled" past this point, success or failure -- a
        // compiler_error() inside emit_vircon32_memcard_write() has
        // already flagged the build; falling through to 0 here would let
        // the generic dynamic-table-assignment path also emit code for
        // the same statement, which is not what we want after an error.
        emit_vircon32_memcard_write(val_node, key_expr, 0, yylineno);
        return 1;
    }

    // FIX: Add NULL checks for key_expr and val_node
    if (key_expr == NULL || key_expr->type != NODE_STRING || val_node == NULL) {
        return 0;
    }

    // Validate ioports path structure
    validate_ioports_path(base_path, key_expr->as.string_val.value, (key_expr->line_number > 0 ? key_expr->line_number : yylineno));

    char full_path[512];
    snprintf(full_path, sizeof(full_path), "%s.%s", base_path, key_expr->as.string_val.value);

    // ioports.gpu.minX/minY default ioports.gpu.hotX/hotY to the same
    // value, since a region defined without an explicit hotspot is the
    // single most common cause of visually-wrong sprite placement. This
    // is purely a convenience default applied at the point minX/minY is
    // written: a later, separate assignment to hotX/hotY (the documented
    // way to ask for a different hotspot) still emits its own OUT and
    // simply overwrites the port afterward, since codegen is linear in
    // source order. No effect on minX/minY's own read/write behavior.
    const char *paired_hotspot_port                  = NULL;
    if      (strcmp (full_path, "ioports.gpu.minX") == 0)
        paired_hotspot_port                          = "GPU_RegionHotSpotX";
    else if (strcmp (full_path, "ioports.gpu.minY") == 0)
        paired_hotspot_port                          = "GPU_RegionHotSpotY";

    // ioports.inp.gamepad = n: selected through v32io.s __v32io_select,
    // which remembers it -- the emulator can't read INP_SelectedGamepad
    // back (see v32io.s), and the keyboard/pause code must restore it.
    if (strcmp (full_path, "ioports.inp.gamepad") == 0) {
        int reg = allocate_register ();
        register_pinned[reg] = 1;
        double lit;
        if (spu_static_number (val_node, &lit)) {
            emit_asm ("MOV R%d, %d ; ioports.inp.gamepad = %g\n", reg, (int) trunc (lit), lit);
        } else {
            generate_asm (val_node, reg);
            if (!is_raw_integer_expression (val_node) && !g_int_mode) {
                emit_asm ("CFI R%d ; Cast Lua Float to Hardware Integer\n", reg);
            }
        }
        emit_asm ("PUSH R1\n");
        emit_asm ("MOV  R1, R%d\n", reg);
        emit_asm ("CALL __v32io_select ; INP_SelectedGamepad (0-3), remembered\n");
        emit_asm ("POP  R1\n");
        register_pinned[reg] = 0;
        unlock_register (reg);
        return 1;
    }

    for (int i = 0; ioports[i].lua_path != NULL; i++) {
        if (strcmp(full_path, ioports[i].lua_path)  == 0) {
            if ((ioports[i].mode & IOPORT_WRITE)    != IOPORT_WRITE) {
                compiler_error (ERR_SEMANTIC, (key_expr->line_number > 0 ? key_expr->line_number : yylineno),
                                "%s: port cannot be written to", full_path);
            }

            bool is_raw  = is_raw_integer_expression (val_node);

            // Handle immediate operands or allocate register for value
            char imm_str[64];
            if (is_raw && try_get_immediate_operand(val_node, imm_str, sizeof(imm_str))) {
                emit_asm("    ;; --- Intrinsic: Direct Immediate Hardware Write (%s) ---\n", full_path);
                emit_asm("OUT %s, %s\n", ioports[i].asm_port, imm_str);
                if (paired_hotspot_port != NULL) {
                    emit_asm("    ;; --- Intrinsic: Default hotspot from %s ---\n", full_path);
                    emit_asm("OUT %s, %s\n", paired_hotspot_port, imm_str);
                }
                return 1;
            }

            // A literal true/false/nil into a boolean port is resolvable
            // right here: emit the bare 0/1 immediate, no register, no
            // branch. This is the common case -- "chanloop = true" and
            // "chanloop = false" both land here.
            if ((ioports[i].type & IOPORT_TYPE_BOOLEAN) == IOPORT_TYPE_BOOLEAN &&
                (val_node->type == NODE_BOOLEAN || val_node->type == NODE_NIL)) {

                int truth = (val_node->type == NODE_BOOLEAN && val_node->as.boolean.val) ? 1 : 0;

                emit_asm("    ;; --- Intrinsic: Literal Boolean Hardware Write (%s) ---\n", full_path);
                emit_asm("OUT %s, %d ; %s\n", ioports[i].asm_port, truth,
                         truth ? "true" : (val_node->type == NODE_NIL ? "nil -> false" : "false"));
                return 1;
            }

            // A numeric literal into an integer port: the word, folded here.
            // (A float32 CFI of 0xFF003366 is out of range -- host-dependent,
            // 0x80000000 on x86 -- so `ioports.gpu.bgcolor = 0xFF003366`
            // used to set the wrong color.) Truncated toward zero like CFI;
            // negative values are two's complement, 2^31..2^32-1 unsigned.
            double lit;
            if ((ioports[i].type & IOPORT_TYPE_INTEGER) == IOPORT_TYPE_INTEGER &&
                spu_static_number (val_node, &lit)) {
                double t = trunc (lit);
                unsigned int word;
                if (t >= 4294967296.0 || t < -2147483648.0) {
                    word = (t < 0.0) ? 0x80000000u : 0xFFFFFFFFu;
                    compiler_warning (ERR_SEMANTIC, val_node->line_number,
                        "%s = %g does not fit in 32 bits; saturated to 0x%08X", full_path, lit, word);
                } else if (t < 0.0) {
                    word = (unsigned int) (long long) (t + 4294967296.0);
                } else {
                    word = (unsigned int) (long long) t;
                }
                emit_asm("    ;; --- Intrinsic: Literal Hardware Write (%s = %g) ---\n", full_path, lit);
                emit_asm("OUT %s, 0x%08X\n", ioports[i].asm_port, word);
                if (paired_hotspot_port != NULL)
                    emit_asm("OUT %s, 0x%08X\n", paired_hotspot_port, word);
                return 1;
            }

            // On-demand register evaluation
            int val_reg = allocate_register();
            register_pinned[val_reg] = 1;
            // --int: a float port takes the value as a float; an integer
            // port takes the integer as it is (intmode.c)
            bool int_float_port = g_int_mode && (ioports[i].type & IOPORT_TYPE_FLOAT) == IOPORT_TYPE_FLOAT;
            if (int_float_port) intmode_gen_float(val_node, val_reg);
            else generate_asm(val_node, val_reg);

            int needs_cast = !is_raw && (ioports[i].type & (IOPORT_TYPE_INTEGER | IOPORT_TYPE_BOOLEAN));
            if (g_int_mode && (ioports[i].type & IOPORT_TYPE_INTEGER) == IOPORT_TYPE_INTEGER) {
                needs_cast = 0;
            }
            int out_reg = val_reg;

            if (needs_cast) {
                out_reg = allocate_register();
                register_pinned[out_reg] = 1;
                emit_asm("MOV R%d, R%d ; Copy value for hardware type cast\n", out_reg, val_reg);

                if ((ioports[i].type & IOPORT_TYPE_INTEGER) == IOPORT_TYPE_INTEGER &&
                    (strcmp(ioports[i].asm_port, "GPU_ClearColor")    == 0 ||
                     strcmp(ioports[i].asm_port, "GPU_MultiplyColor") == 0)) {
                    // A color word is 32 bits (0xAABBGGRR): from 0x80000000 on
                    // (alpha >= 128) a bare CFI is out of range, which is
                    // host-dependent -- 0x80000000 on x86-64, 0x7FFFFFFF on
                    // ARM64 -- so a number goes through floor + wrap, as color(n).
                    emit_asm("    ;; --- Intrinsic: Cast Lua Number to 32-bit Color Word ---\n");
                    emit_number_to_color_word(out_reg);
                } else if ((ioports[i].type & IOPORT_TYPE_INTEGER) == IOPORT_TYPE_INTEGER) {
                    emit_asm("    ;; --- Intrinsic: Cast Lua Float to Hardware Integer ---\n");
                    emit_asm("CFI R%d\n", out_reg);
                } else if ((ioports[i].type & IOPORT_TYPE_BOOLEAN) == IOPORT_TYPE_BOOLEAN) {
                    // Decode Lua truthiness rather than asking CFB whether
                    // the bits happen to be a non-zero float. Only nil and
                    // false are falsy; every number, 0 included, is truthy.
                    int         lbl = get_next_label();
                    const char *ctx = get_current_function_name();

                    char false_label[192], end_label[192];
                    snprintf(false_label, sizeof(false_label), "__%s_ioport_bool_false_%d", ctx, lbl);
                    snprintf(end_label,   sizeof(end_label),   "__%s_ioport_bool_end_%d",   ctx, lbl);

                    int scratch = allocate_register();
                    register_pinned[scratch] = 1;

                    emit_asm("    ;; --- Intrinsic: Decode Lua Truthiness to Hardware Boolean ---\n");
                    emit_asm("MOV R%d, R%d\n", scratch, out_reg);
                    emit_asm("IEQ R%d, BOXED_NIL ; nil is falsy\n", scratch);
                    emit_asm("JT  R%d, %s\n", scratch, false_label);
                    emit_asm("MOV R%d, R%d\n", scratch, out_reg);
                    emit_asm("IEQ R%d, BOXED_FALSE ; false is falsy\n", scratch);
                    emit_asm("JT  R%d, %s\n", scratch, false_label);
                    emit_asm("MOV R%d, 1 ; everything else is truthy\n", out_reg);
                    emit_asm("JMP %s\n", end_label);
                    emit_asm("%s:\n", false_label);
                    emit_asm("MOV R%d, 0\n", out_reg);
                    emit_asm("%s:\n", end_label);

                    register_pinned[scratch] = 0;
                    unlock_register(scratch);
                }
            }

            if (is_raw) {
                emit_asm("    ;; --- Intrinsic: Direct Raw Hardware Write (%s) ---\n", full_path);
            }
            emit_asm("OUT %s, R%d\n", ioports[i].asm_port, out_reg);

            if (paired_hotspot_port != NULL) {
                emit_asm("    ;; --- Intrinsic: Default hotspot from %s ---\n", full_path);
                emit_asm("OUT %s, R%d\n", paired_hotspot_port, out_reg);
            }

            if (needs_cast) {
                register_pinned[out_reg] = 0;
                unlock_register(out_reg);
            }
            register_pinned[val_reg] = 0;
            unlock_register(val_reg);

            return 1;
        }
    }

    // Category was valid but property not found - emit specific error
    if (strncmp(base_path, "ioports.", 8) == 0) {
        compiler_error(ERR_SEMANTIC, (key_expr->line_number > 0 ? key_expr->line_number : yylineno),
            "Unknown ioports property '%s.%s'", base_path, key_expr->as.string_val.value);
    }

    // Not a hardware port; fall back to dynamic heap table assignment
    return 0;
}

int  try_emit_table_get_intrinsic (ASTNode *table_expr, ASTNode *key_expr, int dest_reg)
{
    char base_path[256];

    if (!resolve_static_path(table_expr, base_path)) {
        return 0;
    }

    // memcard[position] -- bracket sugar for memcard.load(position).
    // Checked before the NODE_STRING requirement below, for the same
    // reason as the matching branch in try_emit_table_set_intrinsic: a
    // non-string key here means an actual bracket index, so this can
    // never collide with memcard.load/.save/.title, which use a
    // NODE_STRING key and fall through untouched to try_emit_call_
    // intrinsic()'s dispatch.
    if (strcmp(base_path, "memcard") == 0 &&
        (key_expr == NULL || key_expr->type != NODE_STRING)) {
        if (runtime_req.needs_pico8 || runtime_req.needs_tic80) {
            compiler_error(ERR_SEMANTIC, yylineno,
                "'memcard[...]' is the native Vircon32 memory card API and is not "
                "available under the pico8/tic80 API modes");
            return 1;
        }
        emit_vircon32_memcard_read(key_expr, dest_reg, yylineno);
        return 1;
    }

    if (key_expr == NULL || key_expr->type != NODE_STRING) {
        return 0;
    }

    // --#tone NAME: NAME.song / NAME.sfx / NAME.instrument are compile-time
    // numbers (synth.c). A program's own NAME global keeps the name.
    if (strchr(base_path, '.') == NULL && synth_is_bank(base_path) &&
        resolve_symbol(base_path) == NULL) {
        synth_emit_member(base_path, key_expr->as.string_val.value, dest_reg,
                          key_expr->line_number > 0 ? key_expr->line_number : yylineno);
        return 1;
    }

    // --- Compile-time math constants: math.pi / math.e / math.huge ---
    // These are plain property reads, not function calls, so they never
    // went through the math.* dispatcher used for math.sin()/math.cos().
    // Without this branch they'd fall through to the generic dynamic
    // table lookup below, which tries to read a "math" table out of the
    // global var_math slot -- a slot nothing in this compiler ever
    // initializes, since there's no real Lua table backing the math
    // library. That read fails __builtin_table_get's type check and
    // traps the whole VM (__runtime_error_not_table -> HLT). Resolve
    // these directly as ROM constant loads instead, the same way
    // math.sin()/math.cos() are resolved as intrinsics rather than real
    // function calls.
    if (strcmp (base_path, "math") == 0) {
        const char *key = key_expr->as.string_val.value;

        if (intmode_math_constant (key, dest_reg)) return 1;   // --int (intmode.c)

        if (strcmp (key, "pi") == 0 || strcmp (key, "e") == 0 || strcmp (key, "huge") == 0) {
            runtime_req.needs_math = true;

            if (dest_reg != 0) {
                emit_asm ("    ;; --- Intrinsic: math.%s (constant) ---\n", key);
                emit_asm ("    MOV R%d, [__const_math_%s]\n", dest_reg, key);
            }
            return 1;
        }

        // --- Bare reference to a math function (not a call): box a real
        // callable label instead of falling through to a table lookup
        // against a "math" table that doesn't actually exist at runtime.
        // See __mathfn_sin / __mathfn_log / __mathfn_atan2 in runtime_s.txt.
        // math.cos reuses __builtin_cos directly -- same calling
        // convention already, no wrapper needed.
        const char *label = NULL;
        if      (strcmp (key, "sin")    == 0) label = "__mathfn_sin";
        else if (strcmp (key, "log")    == 0) label = "__mathfn_log";
        else if (strcmp (key, "atan2")  == 0) label = "__mathfn_atan2";
        else if (strcmp (key, "cos")    == 0) label = "__builtin_cos";
        else if (strcmp (key, "sqrt")   == 0) label = "__builtin_sqrt";
        else if (strcmp (key, "max")    == 0) label = "__builtin_max";
        else if (strcmp (key, "min")    == 0) label = "__builtin_min";
        else if (strcmp (key, "rad")    == 0) label = "__builtin_rad";
        else if (strcmp (key, "random") == 0) label = "__builtin_random";
        else if (strcmp (key, "floor")  == 0) label = "__builtin_floor";
        else if (strcmp (key, "abs")    == 0) label = "__builtin_abs";
        else if (strcmp (key, "pow")    == 0) label = "__mathfn_pow";
        else if (strcmp (key, "ceil")   == 0) label = "__mathfn_ceil";
        else if (strcmp (key, "fmod")   == 0) label = "__builtin_fmod";
        else if (strcmp (key, "acos")   == 0) label = "__builtin_acos";
        else if (strcmp (key, "log10")  == 0) label = "__builtin_log10";

        // --int: a call through a value passes and returns integers, so the
        // float routines are reached through integer wrappers (math.s)
        if (label != NULL && g_int_mode && strcmp (key, "random") != 0) {
            static char intlabel[32];
            if (strcmp (key, "ceil") == 0) snprintf (intlabel, sizeof intlabel, "__intfn_floor");
            else snprintf (intlabel, sizeof intlabel, "__intfn_%s", key);
            label = intlabel;
        }
        if (label != NULL) {
            runtime_req.needs_math = true;

            if (dest_reg != 0) {
                emit_asm ("    ;; --- math.%s (function value, not called) ---\n", key);
                emit_asm ("    MOV R%d, %s\n", dest_reg, label);
                emit_asm ("    OR  R%d, BOXED_FUNCTION ; Box as Function\n", dest_reg);
            }
            return 1;
        }
    }

    // --- string.byte as a function value (`local byte = string.byte`) ---
    // A callable label that returns the full multi-value list; other
    // string.* functions keep their existing handling.
    if (strcmp (base_path, "string") == 0 &&
        strcmp (key_expr->as.string_val.value, "byte") == 0) {
        runtime_req.needs_strings = true;
        if (dest_reg != 0) {
            emit_asm ("    ;; --- string.byte (function value, not called) ---\n");
            emit_asm ("    MOV R%d, __strfn_byte\n", dest_reg);
            emit_asm ("    OR  R%d, BOXED_FUNCTION ; Box as Function\n", dest_reg);
        }
        return 1;
    }

    // Build full path first
    char full_path[512];
    snprintf(full_path, sizeof(full_path), "%s.%s", base_path, key_expr->as.string_val.value);

    // Validate ioports path structure (for error messages only)
    validate_ioports_path(base_path, key_expr->as.string_val.value, (key_expr->line_number > 0 ? key_expr->line_number : yylineno));

    // Scan ENTIRE IOPortMap table for a match
    for (int i = 0; ioports[i].lua_path != NULL; i++) {
        if (strcmp(full_path, ioports[i].lua_path) == 0) {
            if ((ioports[i].mode & IOPORT_READ) != IOPORT_READ) {
                compiler_error(ERR_SEMANTIC, (key_expr->line_number > 0 ? key_expr->line_number : yylineno), "%s: port cannot be read from", full_path);
            }

            if ((ioports[i].mode & IOPORT_ACTION) == IOPORT_ACTION) {
                try_emit_action_intrinsic(ioports[i].asm_port, dest_reg);
                return 1;
            }

            if (dest_reg != 0 && strcmp (full_path, "ioports.inp.gamepad") == 0) {
                // not the port: the emulator returns garbage for it (v32io.s)
                emit_asm("    ;; --- Intrinsic: selected gamepad, as last set (V32IO_GAMEPAD) ---\n");
                emit_asm("    MOV R%d, [V32IO_GAMEPAD]\n", dest_reg);
                if (!g_int_mode) emit_asm("    CIF R%d\n", dest_reg);
            }
            else if (dest_reg != 0) {
                if ((ioports[i].type & IOPORT_TYPE_INTEGER) == IOPORT_TYPE_INTEGER) {
                    emit_asm("    ;; --- Intrinsic: Read Hardware Integer (%s) ---\n", full_path);
                    emit_asm("    IN R%d, %s\n", dest_reg, ioports[i].asm_port);
                    if (!g_int_mode)   // --int: the integer as it is
                        emit_asm("    CIF R%d ; Cast hardware int to Lua float\n", dest_reg);
                }
                else if ((ioports[i].type & IOPORT_TYPE_BOOLEAN) == IOPORT_TYPE_BOOLEAN) {
                    // Produce a real Lua boolean, not the float 0.0/1.0 that
                    // CIF yields -- 0.0 is truthy in Lua, so the old form
                    // made every boolean port read as true.
                    //
                    // IEQ is destructive and 2-operand, overwriting its
                    // destination with the 0/1 result. That is fine here:
                    // the port value is not needed after the test, so
                    // dest_reg doubles as the scratch and no second
                    // register is allocated.
                    int         lbl = get_next_label();
                    const char *ctx = get_current_function_name();

                    char false_label[192], end_label[192];
                    snprintf(false_label, sizeof(false_label), "__%s_ioport_read_false_%d", ctx, lbl);
                    snprintf(end_label,   sizeof(end_label),   "__%s_ioport_read_end_%d",   ctx, lbl);

                    emit_asm("    ;; --- Intrinsic: Read Hardware Boolean (%s) ---\n", full_path);
                    emit_asm("    IN  R%d, %s\n", dest_reg, ioports[i].asm_port);
                    emit_asm("    IEQ R%d, 0 ; hardware 0 -> Lua false\n", dest_reg);
                    emit_asm("    JT  R%d, %s\n", dest_reg, false_label);
                    emit_asm("    MOV R%d, BOXED_TRUE\n", dest_reg);
                    emit_asm("    JMP %s\n", end_label);
                    emit_asm("%s:\n", false_label);
                    emit_asm("    MOV R%d, BOXED_FALSE\n", dest_reg);
                    emit_asm("%s:\n", end_label);
                }
                else {
                    emit_asm("    ;; --- Intrinsic: Read Hardware Float (%s) ---\n", full_path);
                    emit_asm("    IN R%d, %s\n", dest_reg, ioports[i].asm_port);
                    if (g_int_mode)    // --int: truncated where an integer is wanted
                        emit_asm("    CFI R%d ; float port -> integer\n", dest_reg);
                }
            }
            return 1;
        }
    }

    // ioports-specific error for invalid properties
    if (strncmp(base_path, "ioports.", 8) == 0) {
        compiler_error(ERR_SEMANTIC, (key_expr->line_number > 0 ? key_expr->line_number : yylineno),
            "Unknown ioports property '%s.%s'", base_path, key_expr->as.string_val.value);
        return 0;
    }

    return 0; // Not a hardware port; fallback to dynamic lookup
}

bool emit_type_intrinsic(ASTNode *node, int dest_reg) {
    ASTNode *arg = node->as.call.args_head;

    // === DEBUG: Show what we actually parsed ===
    if (g_verbose_debug) fprintf(stderr, "[debug] emit_type_intrinsic(): args_head = %p\n", (void*)arg);
    if (arg && g_verbose_debug) {
        fprintf(stderr, "[debug] emit_type_intrinsic(): arg->type = %d, arg->next = %p\n",
                arg->type, (void*)arg->next);
    }

    if (!arg || arg->next != NULL) {
        compiler_error(ERR_SYNTAX, node->line_number,
            "type() expects exactly 1 argument");
        return false;
    }

    emit_asm("    ;; --- Intrinsic: type(value) ---\n");

    int arg_reg = allocate_register();  // Regular register is fine
    generate_asm(arg, arg_reg);

    emit_asm("    PUSH R%d             ; Arg 1: Value to check\n", arg_reg);
    emit_asm("    CALL __builtin_type\n");
    emit_asm("    IADD SP, 1           ; Clean up 1 argument\n");

    if (dest_reg != 0) {
        emit_asm("    MOV R%d, R0         ; Store string result\n", dest_reg);
    }

    unlock_register(arg_reg);
    return true;
}
