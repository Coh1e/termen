local load_module, native = ...
local t = { json = native.json }
t.api = { version = 1, context = native.tty and (native.request and "confirmation" or "app")
    or (native.checking and "check" or "window") }
local loaded = { termen = t, ["termen.json"] = t.json }
local loading, files = {}, {}

local assert, type, match, find, gsub = assert, type, string.match, string.find, string.gsub
local protected = pcall
local function import(name, direct)
    local cache = direct and files or loaded
    if cache[name] ~= nil then return cache[name] end
    local path = direct and name or (gsub(name, "%.", "/"))
    local chunk, meta = load_module(path, false, false, direct)
    local id = meta.filename
    if files[id] ~= nil then return files[id] end
    assert(not loading[id], "recursive require: " .. name)
    loading[id] = true
    local ok, value = protected(chunk, name, meta)
    loading[id] = nil
    if not ok then error(value, 0) end
    if value == nil then value = true end
    files[id], cache[name] = value, value
    return value
end

function require(name)
    assert(type(name) == "string" and not match(name, "[^%w_.%-\128-\255]")
        and #name > 0 and not match(name, "^%.") and not match(name, "%.$")
        and not find(name, "..", 1, true), "invalid module name")
    return import(name, false)
end

t.module = { entry = native.entry }
function t.module.load(path)
    assert(type(path) == "string" and not find(path, "\0", 1, true), "invalid module path")
    return import(path, true)
end

function t.config()
    return {}
end

t.fs = {
    read_file = function(path) return native.read(path, false) end,
    read_text_file = function(path) return native.read(path, true) end,
    write_file = native.write_file,
    write_text_file = function(path, value)
        assert(type(value) == "string" and native.valid_utf8(value), "invalid UTF-8")
        return native.write_file(path, value)
    end,
}
t.path = {}
for _, kind in ipairs { "config", "data", "cache", "state" } do
    t.path[kind] = function() return native.path(kind) end
end

local next_id, active = 0, {}
local plugins, owner = {}, nil
local commands, keys, events = {}, {}, {}
local timers, queue, first, last = {}, {}, 1, 0
local resize
for _, name in ipairs {
    "ready", "reload", "focus", "blur", "resize", "bell", "notification",
    "notificationClick", "promptStart", "inputStart", "commandStart", "commandEnd"
} do
    events[name] = {}
end

local function check_owner()
    assert(not owner or not owner.closed, "plugin unloaded")
end

local function register(group, key, fn)
    check_owner()
    assert(type(fn) == "function", "expected a function")
    assert(not group[key], "duplicate registration")
    next_id = next_id + 1
    local entry = { id = next_id, group = group, key = key, fn = fn, owner = owner }
    active[next_id], group[key] = entry, entry
    return next_id
end

function t.off(id)
    assert(type(id) == "number" and id >= 1 and id <= 2147483647 and id % 1 == 0, "invalid registration id")
    local entry = active[id]
    if not entry then return false end
    active[id], entry.group[entry.key] = nil, nil
    return true
end

function t.on(name, fn)
    local group = assert(events[name], "unknown event")
    local count = 0
    for _ in pairs(group) do count = count + 1 end
    assert(count < 1024, "too many event listeners")
    return register(group, next_id + 1, fn)
end

t.command = {}
function t.command.create(name, fn)
    assert(type(name) == "string" and #name > 0 and native.valid_utf8(name) and not find(name, "[%s%c]"), "invalid command")
    return register(commands, name, fn)
end

local function restore(previous, ok, ...)
    owner = previous
    if not ok then error((...), 0) end
    return ...
end

function t.command.execute(name, ...)
    local entry = assert(commands[name], "unknown command")
    local previous = owner
    owner = entry.owner
    return restore(previous, protected(entry.fn, ...))
end

t.keymap = {}
function t.keymap.set(chord, action)
    local fn = action
    if type(action) == "string" then fn = function() return t.command.execute(action) end end
    local code = native.chord(chord)
    assert(native.available(code), "shortcut already assigned")
    return register(keys, code, fn)
end

local function timer(ms, fn, repeat_ms)
    assert(type(ms) == "number" and ms >= 0 and ms <= 2147483647 and ms % 1 == 0, "invalid delay")
    local id = register(timers, next_id + 1, fn)
    timers[id].due, timers[id].period = native.now() + ms, repeat_ms
    return { stop = function() return t.off(id) end }
end

t.timer = {
    now = native.now,
    after = function(ms, fn) return timer(ms, fn) end,
    every = function(ms, fn)
        assert(ms > 0, "expected a positive interval")
        return timer(ms, fn, ms)
    end,
}
t.async = { defer = function(fn) return timer(0, fn) end }
t.set = native.set
t.getenv = native.getenv
local reloading
function t.reload()
    assert(not reloading, "cannot reload from a reload callback")
    return native.reload()
end
t.log = { info = native.log, error = native.log }
t.clipboard = { set = native.copy }
local session = {}
local function handle(id)
    return setmetatable({ id = id }, { __index = session })
end
function session:send(text) return native.request(self.id, "send", text) end
function session:selection() return self:text("selection") end
function session:text(source) return native.request(self.id, "read", source or "visible") end
function session:select(...) return native.request(self.id, "select", false, ...) end
function session:select_block(...) return native.request(self.id, "select", true, ...) end
function session:info() return native.info(self.id) end
function session:cwd() return self:info().directory end
function session:close() return native.action(self.id, "close") end
function session:launch(cmd)
    if type(cmd) == "table" then cmd = native.command_line(cmd) end
    return native.action(self.id, "launch", cmd)
end
function session:set_mode(mode, ...)
    assert(select("#", ...) == 0, "expected one window mode")
    return native.action(self.id, "mode", mode)
end
function session:reload()
    assert(self.id == native.current(), "can only reload the current window")
    return t.reload()
end
t.session = {}
function t.session.current() return handle(native.current()) end
function t.session.get(id, ...)
    assert(select("#", ...) == 0, "expected one session id")
    return handle(native.info(id).id)
end
function t.session.list(...)
    assert(select("#", ...) == 0, "expected no arguments")
    local ids = native.sessions()
    for i = 1, #ids do ids[i] = handle(ids[i]) end
    return ids
end
t.window = { current = t.session.current, get = t.session.get, list = t.session.list }
local sort, pairs, ipairs = table.sort, pairs, ipairs
local function enqueue(entry, event)
    last = last + 1
    queue[last] = { entry = entry, event = event }
end

local dispatch = {}
local shared = {}
t.shared = {}
function t.shared.set(key, value)
    assert(type(key) == "string", "expected a string key")
    local bytes = t.json.encode(value)
    if not native.shared(key, bytes) then shared[key] = bytes end
end

function t.shared.get(key)
    assert(type(key) == "string", "expected a string key")
    local hosted, bytes = native.shared(key)
    if not hosted then bytes = shared[key] end
    if bytes then return t.json.decode(bytes) end
end
function dispatch.clear_shared() shared = {} end

function dispatch.check_keys()
    for code in pairs(keys) do
        assert(native.available(code), "shortcut already assigned")
    end
    return true
end
local co, pending = native.coroutine, {}
local function resume(task, result)
    owner = task.owner
    local ok, id = co.resume(task.thread, result)
    if not ok then error(id) end
    if co.status(task.thread) == "suspended" then
        task.id = id
        pending[id] = task
    end
end

function t.async.run(fn)
    local task = { thread = co.create(fn), owner = owner }
    local start = t.async.defer(function() resume(task) end)
    function task:cancel()
        if start:stop() then return true end
        if self.id and pending[self.id] == self then
            pending[self.id] = nil
            return native.cancel(self.id)
        end
        return false
    end
    return task
end

local function start(http, command, input, callback, stream)
    check_owner()
    if callback == nil then
        assert(co.running(), "use termen.async.run for asynchronous work")
        return co.yield(native.start(http, command, input))
    end
    assert(type(callback) == "function", "invalid task callback")
    local id = native.start(http, command, input, stream)
    local task = { owner = owner, callback = callback, id = id, stream = stream ~= nil }
    pending[id] = task
    function task:cancel()
        assert(self == task, "invalid task")
        if pending[id] ~= self then return false end
        pending[id] = nil
        return native.cancel(id)
    end
    if task.stream then
        function task:write(data, notify) return native.pipe(id, data, notify) end
        function task:write_text(data, notify)
            assert(type(data) == "string" and native.valid_utf8(data), "invalid UTF-8")
            return self:write(data, notify)
        end
        function task:finish() native.pipe(id) end
        function task:attach(fn)
            assert(pending[id] == self and type(fn) == "function", "invalid pipe callback")
            self.callback = fn
        end
    end
    return task
end

t.process = { run = function(argv, input, callback) return start(false, argv, input, callback) end }
function t.process.open(argv, options, callback)
    assert(type(options) == "table" and type(callback) == "function", "expected pipe options and callback")
    for name, value in pairs(options) do
        assert(name == "stderr" and type(value) == "boolean", "invalid pipe option")
    end
    return start(false, argv, nil, callback, options.stderr or false)
end
function t.process.pipes()
    local ids = native.pipe()
    for i = 1, #ids do ids[i] = pending[ids[i]] end
    return ids
end
t.http = { get = function(url, callback) return start(true, url, nil, callback) end }

function t.clipboard.get(...)
    check_owner()
    assert(co.running(), "use termen.async.run for clipboard reads")
    local id, err = native.paste(...)
    if not id then return nil, err end
    local text = co.yield(id)
    if text == nil then return nil, "clipboard read denied or cancelled" end
    return text
end

function dispatch.complete(id, result)
    reloading = false
    local task = pending[id]
    if not task then return end
    if not task.stream or result.done then pending[id] = nil end
    if task.callback then
        owner = task.owner
        task.callback(result)
    else
        resume(task, result)
    end
end

local rawget, rawset, next = rawget, rawset, next
local function list_size(list)
    local count = 0
    for index in next, list do
        assert(type(index) == "number" and index >= 1 and index % 1 == 0, "invalid array index")
        count = count + 1
    end
    for i = 1, count do assert(rawget(list, i) ~= nil, "missing array entry") end
    return count
end

local function normalize_window(config)
    local window = rawget(config, "window")
    if window == nil then return end
    assert(type(window) == "table", "expected a window table")
    for key, value in next, window do
        assert(key == "columns" or key == "rows", "invalid window field")
        assert(type(value) == "number" and value > 0 and value <= 1000 and value % 1 == 0,
            "invalid window dimensions")
    end
    local cols, rows = rawget(window, "columns"), rawget(window, "rows")
    assert(cols and rows, "specify columns and rows")
    assert(rawget(config, "initial_window_size_chars") == nil, "duplicate window dimensions")
    rawset(config, "initial_window_size_chars", cols .. "x" .. rows)
    rawset(config, "window", nil)
end

t.plugin = {}
function t.plugin.load(name, opts)
    assert(type(name) == "string" and #name > 0 and not find(name, "[^%w_%-\128-\255]"),
        "invalid plugin name")
    assert(opts == nil or type(opts) == "table", "invalid plugin options")
    assert(not plugins[name], "duplicate plugin: " .. name)
    local chunk = load_module(name, true, native.checking)
    local instance = {}
    plugins[name] = instance
    if native.checking then return end
    local previous = owner
    owner = instance
    local ok, err = protected(function()
        local plugin = chunk(name)
        assert(type(plugin) == "table" and type(plugin.setup) == "function", "expected plugin.setup")
        assert(plugin.dispose == nil or type(plugin.dispose) == "function", "invalid plugin.dispose")
        instance.dispose = plugin.dispose
        plugin.setup(opts or {})
    end)
    owner = previous
    if not ok then
        if plugins[name] == instance then protected(t.plugin.unload, name) end
        error(err, 0)
    end
end

function t.plugin.unload(name)
    local plugin = plugins[name]
    if not plugin then return false end
    if plugin.closing then return false end
    plugin.closing = true
    local previous = owner
    owner = plugin
    local ok, err = true
    if plugin.dispose then ok, err = protected(plugin.dispose) end
    owner = previous
    plugin.closed = true
    plugins[name] = nil
    for id, entry in pairs(active) do
        if entry.owner == plugin then t.off(id) end
    end
    for _, task in pairs(pending) do
        if task.owner == plugin then task:cancel() end
    end
    if not ok then error(err, 0) end
    return true
end

function dispatch.prepare(config)
    assert(type(config) == "table", "return a configuration table")
    normalize_window(config)
    local shell = rawget(config, "shell")
    if type(shell) == "table" then
        assert(list_size(shell) > 0, "empty shell command")
        rawset(config, "shell", native.command_line(shell))
    end
    local list = rawget(config, "plugins")
    if list ~= nil then
        assert(type(list) == "table", "expected a plugin list")
        local count = list_size(list)
        for index = 1, count do
            local spec = rawget(list, index)
            if type(spec) == "string" then
                t.plugin.load(spec)
            else
                assert(type(spec) == "table", "invalid plugin entry")
                for key in next, spec do
                    assert(key == "name" or key == "opts", "unknown plugin option")
                end
                t.plugin.load(spec.name, spec.opts)
            end
        end
        rawset(config, "plugins", nil)
    end
    local rows, seen = {}, {}
    local function normalize(key)
        assert(type(key) == "string", "expected a setting name")
        return (gsub(key, "_", "-"))
    end
    local function add(section, key, value)
        if section ~= "environment" and section ~= "text-bindings" then key = normalize(key) end
        if section == "main" and key == "scrollback-lines" then section, key = "scrollback", "lines" end
        local group = seen[section] or {}
        seen[section] = group
        assert(not group[key], "duplicate setting")
        group[key] = true
        rows[#rows + 1] = { section, key, value }
    end
    for key, value in next, config do
        local name = normalize(key)
        if name == "include" then
            add("main", name, value)
        elseif name == "selection-plugins" then
            add(name, "paths", value)
        elseif type(value) == "table" then
            if match(key, "^regex:") then name = key end
            assert(next(value) ~= nil, "empty configuration section")
            for field, item in next, value do add(name, field, item) end
        else
            add("main", name, value)
        end
    end
    local function order(group)
        if group == "main" then return "" end
        return group
    end
    sort(rows, function(a, b)
        if a[1] == b[1] then
            if a[1] == "main" and (a[2] == "include" or b[2] == "include") then
                return a[2] == "include" and b[2] ~= "include"
            end
            if a[1] == "text-bindings" and (a[3] == "none") ~= (b[3] == "none") then
                return b[3] == "none"
            end
            return a[2] < b[2]
        end
        return order(a[1]) < order(b[1])
    end)
    return rows
end

function dispatch.dispose()
    local failed
    for name in pairs(plugins) do
        local ok, err = protected(t.plugin.unload, name)
        if not ok then failed = err or "plugin disposal failed" end
    end
    if failed then error(failed, 0) end
end

function dispatch.event(name, event)
    if name == "resize" and resize then
        resize.cols, resize.rows = event.cols, event.rows
        return true
    end
    local ids = {}
    for id in pairs(events[name]) do ids[#ids + 1] = id end
    if #ids == 0 then return true end
    if last - first + 1 + #ids > 1024 then return name ~= "ready" and name ~= "reload" end
    sort(ids)
    if name == "resize" then resize = event end
    for _, id in ipairs(ids) do enqueue(active[id], event) end
    return true
end

function dispatch.key(code)
    local entry = keys[code]
    if not entry then return false end
    if last - first < 1023 then enqueue(entry) end
    return true
end

local function earliest()
    local best
    for _, entry in pairs(timers) do
        if not best or entry.due < best.due or (entry.due == best.due and entry.id < best.id) then
            best = entry
        end
    end
    return best
end

function dispatch.wait(maximum)
    while first <= last and not active[queue[first].entry.id] do
        if queue[first].event == resize then resize = nil end
        queue[first], first = nil, first + 1
    end
    if first > last then first, last = 1, 0 end
    if first <= last then return 0 end
    local entry = earliest()
    if entry then return math.max(0, math.min(maximum, entry.due - native.now())) end
    return maximum
end

function dispatch.tick()
    reloading = false
    owner = nil
    if first <= last then
        local task = queue[first]
        queue[first], first = nil, first + 1
        if first > last then first, last = 1, 0 end
        if task.event == resize then resize = nil end
        if active[task.entry.id] then
            owner = task.entry.owner
            reloading = task.event and task.event.type == "reload"
            task.entry.fn(t.window.current(), task.event)
            return
        end
        return dispatch.tick()
    end
    local entry = earliest()
    local now = native.now()
    if not entry or entry.due > now then return end
    if entry.period then entry.due = now + entry.period else t.off(entry.id) end
    owner = entry.owner
    entry.fn()
end

if native.tty then
    loaded.ffi = native.ffi
    t.set, t.config, t.reload, t.on = nil, nil, nil, nil
    t.session, t.window, t.keymap, t.clipboard, t.shared, t.plugin = nil, nil, nil, nil, nil, nil
    if not native.start then t.process, t.http = nil, nil end
    local function log(text) native.stderr(tostring(text) .. "\n") end
    t.log = { info = log, error = log }
    t.getenv = function(key) return native.env[key] end
    local handlers = {}
    local function listen(event)
        return function(fn)
            assert(type(fn) == "function", "expected an event handler")
            handlers[event] = fn
        end
    end
    t.tty = {
        size = native.size, write = native.write,
        on_key = listen("key"), on_mouse = listen("mouse"), on_resize = listen("resize"),
    }
    t.app = { isolated = native.isolated, jit = native.jit, exit = native.exit, args = function() return native.args end,
        env = native.env, request = function() return native.request end }
    t.text = { width = native.width, wrap = native.wrap, slice_cells = native.slice,
        truncate = function(text, cols) return native.slice(text, 0, cols) end }
    t.stdin = { on_data = listen("data"), on_end = listen("eof") }
    t.stdout = { write = native.stdout }
    t.stderr = { write = native.stderr }
    t.ui = native.ui(t)
    loaded["termen.ui"] = t.ui
    function dispatch.input(event, data)
        if handlers[event] then handlers[event](data) end
    end
    function dispatch.interactive()
        return handlers.key ~= nil or handlers.mouse ~= nil or earliest() ~= nil
    end
end

return dispatch
