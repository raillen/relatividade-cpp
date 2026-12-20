#include "script.h"

#include <SDL3/SDL.h>

#include <lua.h>
#include <luacode.h>
#include <lualib.h>

#include <cstdlib>

namespace rel {

Scripts::Scripts() = default;
Scripts::~Scripts() { shutdown(); }

int Scripts::lua_log(lua_State* L) {
    auto* self = static_cast<Scripts*>(lua_touserdata(L, lua_upvalueindex(1)));
    const char* text = luaL_checkstring(L, 1);
    self->log_.emplace_back(text);
    SDL_Log("[luau] %s", text);
    return 0;
}

bool Scripts::init() {
    vm_ = luaL_newstate();
    if (!vm_) return false;
    luaL_openlibs(vm_);

    // Tabela `relatividade`: tudo que o jogo oferece aos scripts.
    lua_newtable(vm_);
    lua_pushlightuserdata(vm_, this);
    lua_pushcclosure(vm_, &Scripts::lua_log, "log", 1);
    lua_setfield(vm_, -2, "log");
    lua_setglobal(vm_, "relatividade");

    // Sandbox: bibliotecas e globais ficam somente leitura.
    luaL_sandbox(vm_);

    // Uma thread com globais proprias (que herdam as de cima) para os scripts.
    thread_ = lua_newthread(vm_);
    thread_ref_ = lua_ref(vm_, -1);
    lua_pop(vm_, 1);
    luaL_sandboxthread(thread_);
    return true;
}

void Scripts::shutdown() {
    if (!vm_) return;
    lua_unref(vm_, thread_ref_);
    lua_close(vm_);
    vm_ = nullptr;
    thread_ = nullptr;
}

bool Scripts::run_source(const std::string& chunk_name, const std::string& source, std::string* error) {
    if (!thread_) return false;
    size_t bytecode_size = 0;
    char* bytecode = luau_compile(source.data(), source.size(), nullptr, &bytecode_size);
    const std::string name = "=" + chunk_name;
    const int load = luau_load(thread_, name.c_str(), bytecode, bytecode_size, 0);
    std::free(bytecode);
    if (load != 0 || lua_pcall(thread_, 0, 0, 0) != LUA_OK) {
        if (error) *error = lua_tostring(thread_, -1) ? lua_tostring(thread_, -1) : "erro desconhecido";
        lua_pop(thread_, 1);
        return false;
    }
    return true;
}

bool Scripts::run_file(const std::filesystem::path& path, std::string* error) {
    size_t size = 0;
    void* data = SDL_LoadFile(path.string().c_str(), &size);
    if (!data) {
        if (error) *error = "nao encontrei " + path.string();
        return false;
    }
    const std::string source(static_cast<const char*>(data), size);
    SDL_free(data);
    return run_source(path.filename().string(), source, error);
}

std::optional<std::string> Scripts::gravity_changed(const std::string& name, const glm::vec3& up) {
    if (!thread_) return std::nullopt;
    lua_getglobal(thread_, "on_gravity_changed");
    if (!lua_isfunction(thread_, -1)) {
        lua_pop(thread_, 1);
        return std::nullopt;
    }
    lua_pushstring(thread_, name.c_str());
    lua_pushvector(thread_, up.x, up.y, up.z);  // tipo vector nativo do Luau
    if (lua_pcall(thread_, 2, 1, 0) != LUA_OK) {
        SDL_Log("[luau] erro em on_gravity_changed: %s", lua_tostring(thread_, -1));
        lua_pop(thread_, 1);
        return std::nullopt;
    }
    std::optional<std::string> result;
    if (lua_isstring(thread_, -1)) result = lua_tostring(thread_, -1);
    lua_pop(thread_, 1);
    return result;
}

std::optional<double> Scripts::eval_number(const std::string& expression) {
    if (!thread_) return std::nullopt;
    const std::string source = "return " + expression;
    size_t bytecode_size = 0;
    char* bytecode = luau_compile(source.data(), source.size(), nullptr, &bytecode_size);
    const int load = luau_load(thread_, "=eval", bytecode, bytecode_size, 0);
    std::free(bytecode);
    if (load != 0 || lua_pcall(thread_, 0, 1, 0) != LUA_OK) {
        lua_pop(thread_, 1);
        return std::nullopt;
    }
    std::optional<double> result;
    if (lua_isnumber(thread_, -1)) result = lua_tonumber(thread_, -1);
    lua_pop(thread_, 1);
    return result;
}

}  // namespace rel
