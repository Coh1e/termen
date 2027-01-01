local prefix = require("termen").module.load("./prefix.lua")
load_count = (load_count or 0) + 1
return {title=prefix.name .. " configuration test"}
