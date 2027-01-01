local t = require("termen")
local theme = t.module.load("./modules/主题.lua")
assert(t.module.load("./modules/../modules/主题.lua") == theme and load_count == 1)
t.set("main.title", "Before script")
t.set("main.initial-window-size-chars", "80x24")
t.set("colors.background", "000000")
t.set("main.font-size-adjustment", "7.5%")
for _, step in ipairs({0, -1, "0px", "nan%", "%", "10em", false}) do
    assert(not pcall(t.set, "main.font-size-adjustment", step))
end
return {
    title = theme.title, mouse = {hide_when_typing=true},
    font = "monospace:pixelsize=18", font_bold = "monospace:pixelsize=18.5:weight=semibold",
    resize_keep_grid = false, dpi_aware = true, font_size_adjustment = 0.75,
    window = { columns=93, rows=27 }, colors = {background="123456"},
}
