#include <termole/script.h>
#include "script/plugin.h"
#include "script/runtime.h"
#include <lauxlib.h>
#include <stdlib.h>
#include <string.h>

struct termole_script {
    script_vm* vm;
    char* name;
    char* label;
    const char* selection;
    size_t selection_length;
};

static char* copy_bytes(const char* bytes, size_t length)
{
    if (length == SIZE_MAX) return NULL;
    char* copy = malloc(length + 1);
    if (!copy) return NULL;
    memcpy(copy, bytes, length);
    copy[length] = '\0';
    return copy;
}


termole_status TERMOLE_CALL termole_script_create(const termole_script_options* options,
                                                  termole_script** out_script)
{
    if (!out_script) return TERMOLE_STATUS_INVALID_ARGUMENT;
    *out_script = NULL;
    if (!options) return TERMOLE_STATUS_INVALID_ARGUMENT;
    if (options->size < sizeof(termole_script_options) ||
        options->abi_version != TERMOLE_SCRIPT_ABI_VERSION) {
        return TERMOLE_STATUS_ABI_MISMATCH;
    }
    termole_script* script = calloc(1, sizeof(*script));
    if (!script) return TERMOLE_STATUS_OUT_OF_MEMORY;

    const char* name = options->name ? options->name : "<termen>";
    script->name = copy_bytes(name, strlen(name));
    script->vm = script_vm_open();
    if (!script->name || !script->vm) {
        termole_script_destroy(script);
        return TERMOLE_STATUS_OUT_OF_MEMORY;
    }
    *out_script = script;
    return TERMOLE_STATUS_OK;
}

void TERMOLE_CALL termole_script_destroy(termole_script* script)
{
    if (!script) return;
    script_vm_close(script->vm);
    free(script->name);
    free(script->label);
    free(script);
}

static termole_status result_status(termole_script* script, int result, char** out_error)
{
    if (!result) return TERMOLE_STATUS_OK;
    lua_State* L = script_vm_state(script->vm);
    if (out_error) {
        const char* message = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "Lua error";
        *out_error = copy_bytes(message, strlen(message));
    }
    lua_pop(L, 1);
    if (out_error && !*out_error) return TERMOLE_STATUS_OUT_OF_MEMORY;
    return TERMOLE_STATUS_SYSTEM_ERROR;
}

termole_status TERMOLE_CALL termole_script_eval(termole_script* script, const char* source,
                                                size_t length, char** out_error)
{
    if (out_error) *out_error = NULL;
    if (!script || (!source && length != 0)) return TERMOLE_STATUS_INVALID_ARGUMENT;
    if (length > 1024 * 1024) return TERMOLE_STATUS_INVALID_ARGUMENT;
    int result = script_vm_eval(script->vm, script->name, source ? source : "", length, 0, 1000);
    return result_status(script, result, out_error);
}

static int get_selection(lua_State* L)
{
    termole_script* plugin = lua_touserdata(L, lua_upvalueindex(1));
    if (!plugin->selection) return luaL_error(L, "no active view");
    lua_pushlstring(L, plugin->selection, plugin->selection_length);
    return 1;
}

termole_status termole_plugin_load(const char* name, const char* source, size_t length,
                                  termole_script** out_plugin, char** out_error)
{
    if (out_error) *out_error = NULL;
    termole_script_options options = TERMOLE_SCRIPT_OPTIONS_INIT;
    options.name = name;
    termole_status status = termole_script_create(&options, out_plugin);
    if (status != TERMOLE_STATUS_OK) return status;
    termole_script* plugin = *out_plugin;
    static const char bootstrap[] =
        "return function(selection, chunk)\n"
        "  local label, callback, active, text\n"
        "  local view = {selection = selection}\n"
        "  local t = {command = {}, clipboard = {}, session = {current = function() return view end}}\n"
        "  local assert, type, find = assert, type, string.find\n"
        "  function require(name) assert(name == 'termen', 'unknown module') return t end\n"
        "  function t.command.create(name, fn, title)\n"
        "    assert(not callback and type(fn) == 'function', 'expected one command')\n"
        "    label, callback = title or name, fn\n"
        "    assert(type(label) == 'string' and #label > 0 and #label <= 256 and not find(label, '%z'), 'invalid menu label')\n"
        "  end\n"
        "  function t.clipboard.set(value)\n"
        "    assert(active and type(value) == 'string' and not find(value, '%z'), 'invalid clipboard text')\n"
        "    text = value\n"
        "  end\n"
        "  local plugin = chunk()\n"
        "  if plugin ~= nil then plugin.setup({}) end\n"
        "  return function()\n"
        "    active, text = true, nil\n"
        "    callback()\n"
        "    active = false\n"
        "    return text\n"
        "  end, label\n"
        "end";
    lua_State* L = script_vm_state(plugin->vm);
    if ((!source && length) || length > 1024 * 1024) {
        status = TERMOLE_STATUS_INVALID_ARGUMENT;
    } else {
        int result = script_vm_eval(plugin->vm, "=selection", bootstrap, sizeof(bootstrap) - 1, 1, 1000);
        if (!result) {
            lua_pushlightuserdata(L, plugin);
            lua_pushcclosure(L, get_selection, 1);
            result = luaL_loadbufferx(L, source ? source : "", length, plugin->name, "t");
            if (!result) result = script_vm_call(plugin->vm, 2, 2, 1000);
        }
        status = result_status(plugin, result, out_error);
        if (!result && lua_type(L, -1) == LUA_TSTRING) {
            plugin->label = copy_bytes(lua_tostring(L, -1), lua_objlen(L, -1));
            lua_pop(L, 1);
            if (!plugin->label) status = TERMOLE_STATUS_OUT_OF_MEMORY;
        }
    }
    if (status == TERMOLE_STATUS_OK && !plugin->label) {
        const char message[] = "plugin did not register a command";
        if (out_error) *out_error = copy_bytes(message, sizeof(message) - 1);
        status = TERMOLE_STATUS_INVALID_ARGUMENT;
    }
    if (status != TERMOLE_STATUS_OK) {
        termole_script_destroy(plugin);
        *out_plugin = NULL;
    }
    return status;
}

const char* termole_plugin_label(const termole_script* plugin)
{
    return plugin ? plugin->label : NULL;
}

termole_status termole_plugin_invoke(termole_script* plugin, const char* selection, size_t length,
                                    char** out_clipboard, char** out_error)
{
    if (out_error) *out_error = NULL;
    if (!out_clipboard || out_clipboard == out_error) return TERMOLE_STATUS_INVALID_ARGUMENT;
    *out_clipboard = NULL;
    if (!plugin || !plugin->label || (!selection && length)) return TERMOLE_STATUS_INVALID_ARGUMENT;
    plugin->selection = selection ? selection : "";
    plugin->selection_length = length;
    lua_State* L = script_vm_state(plugin->vm);
    lua_pushvalue(L, 1);
    int result = script_vm_call(plugin->vm, 0, 1, 1000);
    plugin->selection = NULL;
    if (result) return result_status(plugin, result, out_error);
    if (!lua_isnil(L, -1)) {
        *out_clipboard = copy_bytes(lua_tostring(L, -1), lua_objlen(L, -1));
        lua_pop(L, 1);
        if (!*out_clipboard) return TERMOLE_STATUS_OUT_OF_MEMORY;
    } else {
        lua_pop(L, 1);
    }
    return TERMOLE_STATUS_OK;
}
