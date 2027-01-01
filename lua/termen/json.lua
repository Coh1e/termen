local valid_utf8 = ...
local array = {}
local json = { null = {} }

function json.array(values)
    return setmetatable(values or {}, array)
end

local escapes = { ['"'] = '\\"', ["\\"] = "\\\\", ["\n"] = "\\n", ["\r"] = "\\r", ["\t"] = "\\t" }
local function quote(s)
    assert(valid_utf8(s), "invalid UTF-8")
    return '"' .. s:gsub('[%z\1-\31"\\]', function(c)
        return escapes[c] or ("\\u%04x"):format(c:byte())
    end) .. '"'
end

local function finite(n)
    assert(n and n == n and math.abs(n) < math.huge, "invalid JSON number")
    return n
end

function json.encode(value)
    local seen = {}
    local function write(v, depth)
        if v == json.null then return "null" end
        local kind = type(v)
        if kind == "string" then return quote(v) end
        if kind == "boolean" then return v and "true" or "false" end
        if kind == "number" then return ("%.17g"):format(finite(v)) end
        assert(kind == "table" and not seen[v] and depth < 128, "invalid or recursive JSON value")
        seen[v] = true
        local fields, keys = {}, {}
        local list = getmetatable(v) == array or rawget(v, 1) ~= nil
        for key in next, v do
            if list then
                assert(type(key) == "number" and key % 1 == 0 and key >= 1, "invalid array index")
            else
                assert(type(key) == "string", "expected a string key")
            end
            keys[#keys + 1] = key
        end
        if not list then table.sort(keys) end
        for i, key in ipairs(keys) do
            if list then
                fields[i] = write(rawget(v, i), depth + 1)
            else
                fields[i] = quote(key) .. ":" .. write(rawget(v, key), depth + 1)
            end
        end
        seen[v] = nil
        return (list and "[" or "{") .. table.concat(fields, ",") .. (list and "]" or "}")
    end
    return write(value, 0)
end

local unescape = { ['"'] = '"', ["\\"] = "\\", ["/"] = "/", b = "\b", f = "\f", n = "\n", r = "\r", t = "\t" }
local function utf8(n)
    local char, floor = string.char, math.floor
    if n < 128 then return char(n) end
    local last = 128 + n % 64
    if n < 2048 then return char(192 + floor(n / 64), last) end
    local mid = 128 + floor(n / 64) % 64
    if n < 65536 then return char(224 + floor(n / 4096), mid, last) end
    return char(240 + floor(n / 262144), 128 + floor(n / 4096) % 64, mid, last)
end

function json.decode(text)
    assert(type(text) == "string" and valid_utf8(text), "invalid JSON text")
    local pos = 1
    local function skip()
        pos = text:match("^[ \t\r\n]*()", pos)
    end
    local function take(s)
        if text:sub(pos, pos + #s - 1) ~= s then return false end
        pos = pos + #s
        return true
    end
    local function hex()
        local n = assert(text:match("^%x%x%x%x", pos), "invalid Unicode escape")
        pos = pos + 4
        return tonumber(n, 16)
    end
    local function read_string()
        assert(take('"'), "expected a string")
        local parts = {}
        while true do
            local at = assert(text:find('[%z\1-\31"\\]', pos), "unterminated string")
            parts[#parts + 1] = text:sub(pos, at - 1)
            pos = at
            if take('"') then return table.concat(parts) end
            assert(take("\\"), "unescaped control character")
            if take("u") then
                local n = hex()
                if n >= 0xd800 and n <= 0xdbff then
                    assert(take("\\u"), "missing low surrogate")
                    local low = hex()
                    assert(low >= 0xdc00 and low <= 0xdfff, "invalid low surrogate")
                    n = 65536 + (n - 0xd800) * 1024 + low - 0xdc00
                end
                assert(n < 0xdc00 or n > 0xdfff, "unexpected low surrogate")
                parts[#parts + 1] = utf8(n)
            else
                parts[#parts + 1] = assert(unescape[text:sub(pos, pos)], "invalid escape")
                pos = pos + 1
            end
        end
    end
    local function digits()
        pos = assert(text:match("^%d+()", pos), "expected a digit")
    end
    local function read(depth)
        skip()
        if take("true") then return true end
        if take("false") then return false end
        if take("null") then return json.null end
        if text:sub(pos, pos) == '"' then return read_string() end
        local list = take("[")
        if list or take("{") then
            assert(depth < 128, "JSON nesting limit")
            local result = list and json.array() or {}
            local close = list and "]" or "}"
            skip()
            if take(close) then return result end
            repeat
                skip()
                local key = #result + 1
                if not list then
                    key = read_string()
                    skip()
                    assert(take(":") and result[key] == nil, "invalid or duplicate member")
                end
                result[key] = read(depth + 1)
                skip()
            until not take(",")
            assert(take(close), "missing closing delimiter")
            return result
        end
        local start = pos
        take("-")
        if not take("0") then digits() end
        if take(".") then digits() end
        if take("e") or take("E") then
            if not take("-") then take("+") end
            digits()
        end
        return finite(tonumber(text:sub(start, pos - 1)))
    end
    local result = read(0)
    skip()
    assert(pos > #text, "trailing JSON data")
    return result
end

return json
