local t = require("termen")
local ui = require("termen.ui")
assert(t.ui == ui)
assert(t.text.width("a中") == 3)
assert(t.text.slice_cells("a中b", 1, 2) == "中")
assert(t.text.slice_cells("a中b", 2, 2) == "b")
assert(t.text.truncate("a中b", 2) == "a")
assert(t.text.truncate("éx", 1) == "é")
assert(table.concat(t.text.wrap("a中b\nc", 3), "|") == "a中|b|c")
local screen = ui.screen()
screen:text(-2, 0, "ab" .. ("x"):rep(screen.cols))
assert(screen.lines[0][1]:sub(-screen.cols) == ("x"):rep(screen.cols))
do
    local real, keypress, selected = t.tty
    local size = {cols = 30, rows = 2}
    t.tty = {
        size = function() return size end,
        write = function() end,
        on_resize = function() end,
        on_mouse = function() end,
        on_key = function(fn) keypress = fn end,
    }
    local redraw = ui.run(ui.column {
        ui.button {height = 1, text = "A", on_press = function() selected = "A" end},
        ui.button {height = 1, text = "B", on_press = function() selected = "B" end},
    })
    keypress("Tab")
    keypress("Enter")
    assert(selected == "B")
    size.rows = 1
    redraw()
    keypress("Enter")
    assert(selected == "A")
    t.tty = real
end
local list = ui.list {
    items = { "first", "second", "third" },
    on_select = function(_, index) t.app.exit(index) end,
}
ui.run(ui.border {
    title = "Menu",
    ui.column {
        ui.label { text = "Choose", height = 1 },
        list,
        ui.row { height = 1, ui.status "Ready", ui.progress { value = 0.5 } },
    },
})
