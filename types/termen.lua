---@meta

---@class TermenConfig
---@field title? string
---@field font? string
---@field font_size? number
---@field scrollback_lines? integer
---@field window? {columns: integer, rows: integer}
---@field main? table
---@field shell? string|string[]
---@field colors? table<string,string>
---@field environment? table<string,string>
---@field plugins? (string|{name: string, opts?: table})[]
---@field selection_plugins? string[]
---@field [string] any

---@class TermenSession
---@field id integer
---@field info fun(self: TermenSession): table
---@field cwd fun(self: TermenSession): string
---@field send fun(self: TermenSession, bytes: string)
---@field selection fun(self: TermenSession): string
---@field text fun(self: TermenSession, source?: string): string
---@field select fun(self: TermenSession, x1?: integer, y1?: integer, x2?: integer, y2?: integer)
---@field select_block fun(self: TermenSession, x1: integer, y1: integer, x2: integer, y2: integer)
---@field launch fun(self: TermenSession, command: string|string[])
---@field set_mode fun(self: TermenSession, mode: string)
---@field close fun(self: TermenSession)
---@field reload fun(self: TermenSession)

---@class TermenSessions
---@field current fun(): TermenSession
---@field list fun(): TermenSession[]
---@field get fun(id: integer): TermenSession

---@class TermenResult
---@field done? boolean
---@field error? string
---@field code? integer
---@field stdout? string
---@field stderr? string
---@field status? integer
---@field body? string

---@alias TermenCallback fun(result: TermenResult)
---@class TermenTask
---@field cancel fun(self: TermenTask): boolean

---@class TermenPipe: TermenTask
---@field write fun(self: TermenPipe, data: string, notify?: boolean)
---@field write_text fun(self: TermenPipe, text: string, notify?: boolean)
---@field finish fun(self: TermenPipe)
---@field attach fun(self: TermenPipe, callback: TermenCallback)

---@class TermenProcess
---@field run (fun(argv: string[], input?: string): TermenResult)|(fun(argv: string[], input: string?, callback: TermenCallback): TermenTask)
---@field open fun(argv: string[], options: {stderr?: boolean}, callback: TermenCallback): TermenPipe
---@field pipes fun(): TermenPipe[]

---@class TermenTimer
---@field stop fun(): boolean

---@class TermenScreen
---@field cols integer
---@field rows integer
---@field clear fun(self: TermenScreen)
---@field text fun(self: TermenScreen, x: integer, y: integer, text: string, style?: TermenStyle, limit?: integer)
---@field present fun(self: TermenScreen)

---@class TermenStyle
---@field fg? string
---@field bg? string
---@field bold? boolean
---@field reverse? boolean

---@class TermenNode
---@field [integer] TermenNode
---@field text? string
---@field title? string
---@field style? TermenStyle
---@field width? integer
---@field height? integer
---@field checked? boolean
---@field items? string[]
---@field index? integer
---@field offset? integer
---@field value? string|number
---@field on_change? fun(value: string|boolean)
---@field on_press? fun()
---@field on_submit? fun(value: string)
---@field on_select? fun(value: string, index: integer)
---@field on_key? fun(key: string): boolean?

---@alias TermenWidget fun(props?: TermenNode|string): TermenNode
---@class TermenUI
---@field screen fun(): TermenScreen
---@field run fun(root: TermenNode): fun()
---@field row TermenWidget
---@field column TermenWidget
---@field stack TermenWidget
---@field label TermenWidget
---@field text TermenWidget
---@field border TermenWidget
---@field input TermenWidget
---@field button TermenWidget
---@field checkbox TermenWidget
---@field list TermenWidget
---@field menu TermenWidget
---@field select TermenWidget
---@field scroll TermenWidget
---@field dialog TermenWidget
---@field status TermenWidget
---@field progress TermenWidget

---@class TermenTTY
---@field write fun(text: string)
---@field size fun(): {cols: integer, rows: integer}
---@field on_resize fun(callback: fun(size: {cols: integer, rows: integer}))
---@field on_key fun(callback: fun(key: string))
---@field on_mouse fun(callback: fun(event: {x: integer, y: integer, type: string}))

---@class TermenApp
---@field args fun(): string[]
---@field env table<string,string>
---@field exit fun(code: integer)
---@field request fun(): table?
---@field isolated boolean
---@field jit boolean

---@class Termen
---@field api {version: integer, context: "check"|"window"|"app"|"confirmation"}
---@field module {entry: table, load: fun(path: string): any}
---@field config fun(): TermenConfig
---@field set fun(key: string, value: any)
---@field reload fun()
---@field on fun(name: string, callback: fun(window: TermenSession, event: table)): integer
---@field off fun(id: integer): boolean
---@field getenv fun(key: string): string?
---@field window TermenSessions
---@field session TermenSessions
---@field command {create: fun(name: string, fn: function, label?: string): integer, execute: fun(name: string, ...: any): any}
---@field keymap {set: fun(chord: string, action: string|function): integer}
---@field plugin {load: fun(name: string, opts?: table), unload: fun(name: string): boolean}
---@field clipboard {get: fun(): string?, set: fun(text: string)}
---@field shared {get: fun(key: string): any, set: fun(key: string, value: any)}
---@field fs {read_file: fun(path: string): string, read_text_file: fun(path: string): string, write_file: fun(path: string, bytes: string), write_text_file: fun(path: string, text: string)}
---@field path {config: fun(): string, data: fun(): string, state: fun(): string, cache: fun(): string}
---@field json {encode: fun(value: any): string, decode: fun(text: string): any, array: fun(values?: table): table, null: any}
---@field log {info: fun(text: string), error: fun(text: string)}
---@field timer {now: fun(): integer, after: fun(ms: integer, fn: function): TermenTimer, every: fun(ms: integer, fn: function): TermenTimer}
---@field async {run: fun(fn: function): TermenTask, defer: fun(fn: function): TermenTimer}
---@field process TermenProcess
---@field http {get: fun(url: string, callback?: TermenCallback): TermenTask|TermenResult}
---@field app TermenApp
---@field tty TermenTTY
---@field ui TermenUI
---@field text {width: fun(text: string): integer, truncate: fun(text: string, cols: integer): string, wrap: fun(text: string, cols: integer): string[], slice_cells: fun(text: string, start: integer, cols: integer): string}
---@field stdin {on_data: fun(callback: fun(bytes: string)), on_end: fun(callback: fun())}
---@field stdout {write: fun(bytes: string)}
---@field stderr {write: fun(bytes: string)}
local termen = {}
return termen
