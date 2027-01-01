local m=require('termen').module assert(m.load('./prefix.lua') == m.load('./PREFIX.lua')) return m.load('./window.lua')
