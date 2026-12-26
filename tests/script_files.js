if (termole.getenv('TERMOLE_FILE_FIXTURE')!=='中=文' || termole.getenv('TERMOLE_MISSING_2FEA763')!==null)
    throw Error('environment');
const file='./插件.bin';
termole.writeFile(file,'');
if (termole.readFile(file).byteLength || termole.readTextFile(file)!=='') throw Error('empty');
termole.writeFile(file,new ArrayBuffer(1048576));
if (termole.readFile(file).byteLength!==1048576) throw Error('limit');
termole.writeFile(file,new Uint8Array([40,0,255,128,50]).subarray(1,4));
for (const bad of [
    ()=>termole.readTextFile(file), ()=>termole.readFile('missing'),
    ()=>termole.writeFile(file,new ArrayBuffer(1048577)), ()=>termole.writeFile(file,42),
    ()=>termole.writeFile(file,"x\ud800"), ()=>termole.readFile(file+"\0"),
    ()=>termole.getenv("X=Y"), ()=>termole.getenv(''), ()=>termole.getenv('x\0'),
    ()=>termole.writeFile(file+'\0x','wrong'), ()=>termole.writeFile('missing/dir/file','wrong'),
    ()=>termole.readFile(file+"/"), ()=>termole.readTextFile(file+"/.."),
    ()=>termole.writeFile(file+".","lost"), ()=>termole.writeFile(file+" ","lost")
]) {
    let failed=false;
    try { bad(); } catch { failed=true; }
    if (!failed) throw Error('accepted invalid operation: '+bad);
}
if (new Uint8Array(termole.readFile(file)).join()!=='0,255,128') throw Error('binary view');
termole.writeFile(file,"中\0文");
const path="long-plugin-directory/".repeat(13)+"状态.txt";
if (termole.readTextFile(path)!=='before') throw Error('long read');
if (import.meta.filename.includes('\\')) {
    let rejected=false;
    try {termole.writeFile(path,'locked');}
    catch(e) { if (!String(e).includes('FileReplaceFailed')) throw e; rejected=true; }
    if (!rejected || termole.readTextFile(path)!=='before') throw Error('locked replacement');
}
setTimeout(()=>{
    for (const suffix of ["/","\\","/.","/sub/..","."," "]) {
        let failed=false;
        try {termole.writeFile(path+suffix,'wrong');} catch {failed=true;}
        if (!failed || termole.readTextFile(path)!=='before') throw Error('directory path replaced file');
    }
    termole.writeFile('./'+path,'after');
    if (termole.readTextFile(path)!=='after') throw Error('long replace');
    termole.writeFile(import.meta.dirname+'/copy.bin',termole.readFile(file));
    if (termole.readTextFile('copy.bin')==="中\0文") termole.set('main.title','ok');
},0);
