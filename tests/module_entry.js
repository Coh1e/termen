import {n} from './lib/theme.js';
import './value.js';
const win=import.meta.filename.includes('\\');
const sep=win?'\\':'/';
if (win) await import('./VALUE.JS');
if (import.meta.main!==true || !import.meta.url.endsWith('/init.js')) throw Error('entry');
const theme=await import(import.meta.url.slice(0,-7)+'lib/first%20load.js');
if (theme.value!==n || theme!==await import('./lib/first load.js')) throw Error('URL first');
const {location}=await import('./lib/色 #%.js');
const aliases=[location.url,location.filename,'./lib/../lib/色 #%.js'];
if (win) aliases.push('.\\lib\\色 #%.js','./LIB/色 #%.JS');
for (const specifier of aliases)
    if ((await import(specifier)).location!==location) throw Error('duplicate module');
for (const suffix of ['?x','#fragment','%','%00','%2F','%ff',...(win?['%5c']:[])]) {
    let rejected=false;
    try { await import(location.url+suffix); } catch (e) { rejected=e instanceof ReferenceError; }
    if (!rejected) throw Error('invalid URL accepted');
}
if (!location.url.endsWith('/lib/%E8%89%B2%20%23%25.js') || location.main!==false ||
    location.dirname!==import.meta.dirname+sep+'lib' ||
    location.filename!==location.dirname+sep+'色 #%.js') throw Error('dynamic');
termole.set('scrollback.multiplier',n);
setTimeout(()=>{
    if (termole.readTextFile('lib/配色.txt')!=='blue' ||
        new Uint8Array(termole.readFile('./lib/配色.txt')).join()!=='98,108,117,101') throw Error('resource');
    const data=new Uint8Array(termole.readFile('limit.bin'));
    if (data.length!==1048576 || data[1048575]!==255) throw Error('binary limit');
    let invalid=false;
    try {termole.readTextFile('limit.bin');} catch(e) {invalid=e instanceof TypeError;}
    if (!invalid) throw Error('expected invalid UTF-8');
    for (const path of ['large.bin','', 'missing', 'lib/配色.txt\0', 'lib/配色.txt/', 'lib/配色.txt/..']) {
        let failed=false;
        try {termole.readFile(path);} catch {failed=true;}
        if (!failed) throw Error('invalid file');
    }
    termole.set('main.title','read');
},0);
