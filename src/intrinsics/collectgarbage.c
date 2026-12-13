// ============================================================================
//  collectgarbage([opt]) -- the mark-and-sweep collector, with --gc marksweep
//  (src/gc.c, runtime/marksweep.s)
//
//    collectgarbage()              -- same as "collect"
//    collectgarbage("collect")     -- a full collection now; returns 0
//    collectgarbage("count")       -- heap in use, in KB (a float, as Lua)
//    collectgarbage("step")        -- a full collection now; returns true
//    collectgarbage("stop")        -- no more frame-end collections (an
//                                  -- allocation that would fail still
//                                  -- collects first); returns 0
//    collectgarbage("restart")     -- frame-end collections again; returns 0
//    collectgarbage("isrunning")   -- false after "stop", true otherwise
//
//  The option must be a string literal. Without --gc marksweep the call is
//  refused at compile time (there is nothing to collect: the heap only
//  grows, or is freed by arena.release()).
// ============================================================================
#include "v32lua.h"

int emit_collectgarbage_intrinsic (ASTNode *node, int dest_reg)
{
    // The CALLs are written out in full so that tools/check_clobbers.py
    // finds these routines and gives them their clobbers= hints.
    static const struct { const char *opt; const char *call; } k_opts[] = {
        { "collect",   "    CALL __gc_api_collect   ; collectgarbage(\"collect\")\n"   },
        { "count",     "    CALL __gc_api_count     ; collectgarbage(\"count\")\n"     },
        { "step",      "    CALL __gc_api_step      ; collectgarbage(\"step\")\n"      },
        { "stop",      "    CALL __gc_api_stop      ; collectgarbage(\"stop\")\n"      },
        { "restart",   "    CALL __gc_api_restart   ; collectgarbage(\"restart\")\n"   },
        { "isrunning", "    CALL __gc_api_isrunning ; collectgarbage(\"isrunning\")\n" },
    };
    if (g_gc_mode != GC_MARKSWEEP) {
        compiler_error (ERR_SEMANTIC, node->line_number,
            "collectgarbage() needs the collector: compile with --gc marksweep or add a "
            "--#gc marksweep hint");
        return 0;
    }

    const char *opt = "collect";
    ASTNode    *arg = node->as.call.args_head;
    if (arg != NULL) {
        if (arg->type != NODE_STRING || arg->next != NULL) {
            compiler_error (ERR_SEMANTIC, node->line_number,
                "collectgarbage() takes one string literal: \"collect\", \"count\", \"step\", "
                "\"stop\", \"restart\" or \"isrunning\"");
            return 0;
        }
        opt = arg->as.string_val.value;
    }
    for (size_t i = 0; i < sizeof k_opts / sizeof k_opts[0]; i++) {
        if (strcmp (opt, k_opts[i].opt) == 0) {
            emit_asm ("%s", k_opts[i].call);
            if (dest_reg != 0) emit_asm ("    MOV R%d, R0\n", dest_reg);
            return 1;
        }
    }
    compiler_error (ERR_SEMANTIC, node->line_number,
        "collectgarbage(\"%s\") is not supported (there are \"collect\", \"count\", \"step\", "
        "\"stop\", \"restart\" and \"isrunning\")", opt);
    return 0;
}
