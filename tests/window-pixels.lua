local t = require("termen")
local cfg = t.module.load("./padding.lua")
cfg.main.initial_window_size_chars = nil
cfg.main.initial_window_size_pixels = "720x400"
return cfg
