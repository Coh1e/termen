local t = require("termen")
local cfg = t.module.load("./clipboard-conflict.lua")
cfg.key_bindings.clipboard_paste = "Control+Shift+c"
cfg.text_bindings["\\x61bc"] = "none"
return cfg
