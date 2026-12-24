// LuaJIT calls that src/engine cannot make itself: a hook needs a C function, and the JIT switch
// has no lua_* name.
#include <lauxlib.h>
#include <lua.h>
#include <luajit.h>
#include <stdint.h>
#include <time.h>

// Each thread runs its own Lua state.
static _Thread_local double deadline;

static double now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static void on_count(lua_State *L, lua_Debug *ar) {
    (void)ar;
    if (now() > deadline) luaL_error(L, "time budget exceeded (infinite loop?)");
}

// Lets Lua run for this many seconds from now; 0 removes the limit.
void mf_lua_budget(lua_State *L, double seconds) {
    if (seconds > 0) {
        deadline = now() + seconds;
        lua_sethook(L, on_count, LUA_MASKCOUNT, 10000);
    } else {
        lua_sethook(L, NULL, 0, 0);
    }
}

void mf_lua_jit(lua_State *L, int32_t on) { luaJIT_setmode(L, 0, LUAJIT_MODE_ENGINE | (on ? LUAJIT_MODE_ON : LUAJIT_MODE_OFF)); }

// Reads items 1..n of the table at `index`; anything but a number reads as 0.
void mf_lua_numbers(lua_State *L, int32_t index, double *out, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        lua_rawgeti(L, index, (int)i + 1);
        out[i] = lua_tonumber(L, -1);
        lua_pop(L, 1);
    }
}
