local t = require("termen")
local ui, choices = t.ui, t.app.args()
if #choices == 0 then choices = { "Amber", "Blue", "Cyan", "Green", "Red", "Violet" } end

local function choose(item)
    if not item then return end
    t.stdout.write(item .. "\n")
    t.app.exit(0)
end

local results = ui.list { items = choices, on_select = choose }
local status = ui.status { height = 1 }
local function filter(query)
    query = query:lower()
    local matches = {}
    for _, item in ipairs(choices) do
        if item:lower():find(query, 1, true) then matches[#matches + 1] = item end
    end
    results.index, results.offset, results.items = 1, 0, matches
    status.text = #matches .. " matches   Tab: focus   Enter: choose   Esc: cancel"
end

filter("")
ui.run(ui.border {
    title = "Filter",
    ui.column {
        ui.input {
            height = 1,
            on_change = filter,
            on_submit = function() choose(results.items[results.index]) end,
        },
        results,
        status,
    },
})
