#include "ui/expr.hpp"

#include <lua.hpp>

#include <charconv>
#include <cmath>
#include <memory>

namespace mf::ui {

namespace {

void budgetHook(lua_State* L, lua_Debug*) { luaL_error(L, "the expression runs too long"); }

std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
    return s;
}

}  // namespace

std::optional<double> evalNumber(std::string_view text, std::string* err) {
    text = trim(text);
    if (text.empty()) {
        if (err) *err = "no value";
        return std::nullopt;
    }
    // Plain numbers skip Lua.
    {
        std::string_view s = text.front() == '+' ? text.substr(1) : text;
        double d = 0;
        auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), d);
        if (ec == std::errc() && p == s.data() + s.size()) return d;
    }

    std::unique_ptr<lua_State, void (*)(lua_State*)> state(luaL_newstate(), lua_close);
    lua_State* L = state.get();
    if (!L) {
        if (err) *err = "cannot start Lua";
        return std::nullopt;
    }
    lua_pushcfunction(L, luaopen_math);
    lua_pushstring(L, LUA_MATHLIBNAME);
    lua_call(L, 1, 0);
    // The environment: math's fields as globals, and nothing else.
    lua_newtable(L);
    lua_getglobal(L, "math");
    lua_pushnil(L);
    while (lua_next(L, -2) != 0) {
        lua_pushvalue(L, -2);
        lua_insert(L, -2);
        lua_settable(L, -5);
    }
    lua_pop(L, 1);
    int env = lua_gettop(L);

    std::string code = "return (" + std::string(text) + ")";
    if (luaL_loadbuffer(L, code.data(), code.size(), "=value") != 0) {
        if (err) *err = "not a number or expression";
        return std::nullopt;
    }
    lua_pushvalue(L, env);
    lua_setfenv(L, -2);
    lua_sethook(L, budgetHook, LUA_MASKCOUNT, 100000);
    if (lua_pcall(L, 0, 1, 0) != 0) {
        if (err) {
            const char* msg = lua_tostring(L, -1);
            *err = msg ? msg : "the expression failed";
        }
        return std::nullopt;
    }
    if (lua_type(L, -1) != LUA_TNUMBER) {
        if (err) *err = "the expression is not a number";
        return std::nullopt;
    }
    double v = lua_tonumber(L, -1);
    if (!std::isfinite(v)) {
        if (err) *err = "the result is not finite";
        return std::nullopt;
    }
    return v;
}

}  // namespace mf::ui
