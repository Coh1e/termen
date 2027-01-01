local t = require("termen")

local function quote()
    local text = t.session.current():selection()
    text = text:gsub("\r\n", "\n"):gsub("\r", "\n")
    text = text:gsub(" *\n", "\r\n> ")
    t.clipboard.set("> " .. text)
end

return {
    setup = function(opts)
        t.command.create("MarkdownQuote", quote, "复制为 Markdown 引用")
        if opts.key then t.keymap.set(opts.key, "MarkdownQuote") end
    end,
}
