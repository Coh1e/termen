file(WRITE empty.toml "[main]\n")
function(check name flag source status expected)
  file(WRITE "${name}.js" "${source}")
  execute_process(COMMAND "${exe}" "${flag}" -c empty.toml --script "${name}.js" ${ARGN}
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err ENCODING UTF-8 TIMEOUT 5)
  if(NOT code STREQUAL status OR NOT out STREQUAL "" OR NOT err STREQUAL expected)
    message(SEND_ERROR "${name}: status ${code}, stdout [${out}], stderr [${err}], expected [${expected}]")
  endif()
endfunction()
set(prefix "termole: ScriptEvaluation")
check(reject -C [=[throw new Error('配置\n错误\x1b[31m');]=] 230 "${prefix}: 配置 错误 [31m\n")
check(detached --check-config [=[Promise.resolve().then(() => { throw new Error('detached failure'); });]=]
  230 "${prefix}: detached failure\n")
check(controls -C [=[throw '中文\x00\x1b\r\nend';]=] 230 "${prefix}: 中文    end\n")
check(lines -C [=[throw 'a\x7f\x80\x9f\u2028\u2029b';]=] 230 "${prefix}: a     b\n")
string(REPEAT "🦀" 47 crabs)
check(long -C [=[throw Error('🦀'.repeat(300));]=] 230 "${prefix}: ${crabs}\n")
check(getter -C [=[const e=Error('old'); Object.defineProperty(e,'message',{get(){return 'invoked'}}); throw e;]=]
  230 "${prefix}\n")
check(object -C [=[throw {toString(){throw Error('invoked')}};]=] 230 "${prefix}\n")
check(surrogate -C [=[throw 'before\ud800after';]=] 230 "${prefix}\n")
file(WRITE 插件.js "globalThis.loaded=true; export const n=1;")
check(dynamic -C [=[let caught=0;
for (const name of ['./插件.js\0.other','./插件.js\u0000']) {
  try { await import(name); } catch (e) { if (e instanceof ReferenceError) caught++; }
}
if (caught!==2 || globalThis.loaded) throw Error('truncated dynamic import');
await import('./插件.js');
if (!globalThis.loaded) throw Error('valid import failed');]=] 0 "")
check(static -C [=[import './插件.js\u0000.other';]=] 230 "${prefix}: NUL in module specifier\n")
check(valid -C [=[function check(x) { return typeof x === 'boolean'; }
if (!check(true) || check('false')) throw Error('typeof');
termole.set('key-bindings.clipboard-copy','Control+Shift+v');]=] 0 ""
  --override=key-bindings.clipboard-paste=F9 -o resize-by-cells=no --override scrollback.lines=42 -o colors.background=123456)
