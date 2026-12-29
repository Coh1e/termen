if (termen.getenv('TERMOLE_FILE_FIXTURE')!=='中=文' || termen.getenv('TERMOLE_MISSING_2FEA763')!==null)
    throw Error('environment');
const file='./插件.bin';
termen.writeFile(file,'');
if (termen.readFile(file).byteLength || termen.readTextFile(file)!=='') throw Error('empty');
termen.writeFile(file,new ArrayBuffer(1048576));
if (termen.readFile(file).byteLength!==1048576) throw Error('limit');
termen.writeFile(file,new Uint8Array([40,0,255,128,50]).subarray(1,4));
for (const bad of [
    ()=>termen.readTextFile(file), ()=>termen.readFile('missing'),
    ()=>termen.writeFile(file,new ArrayBuffer(1048577)), ()=>termen.writeFile(file,42),
    ()=>termen.writeFile(file,"x\ud800"), ()=>termen.readFile(file+"\0"),
    ()=>termen.getenv("X=Y"), ()=>termen.getenv(''), ()=>termen.getenv('x\0'),
    ()=>termen.writeFile(file+'\0x','wrong'), ()=>termen.writeFile('missing/dir/file','wrong'),
    ()=>termen.readFile(file+"/"), ()=>termen.readTextFile(file+"/.."),
    ()=>termen.writeFile(file+".","lost"), ()=>termen.writeFile(file+" ","lost")
]) {
    let failed=false;
    try { bad(); } catch { failed=true; }
    if (!failed) throw Error('accepted invalid operation: '+bad);
}
if (new Uint8Array(termen.readFile(file)).join()!=='0,255,128') throw Error('binary view');
termen.writeFile(file,"中\0文");
const path="long-plugin-directory/".repeat(13)+"状态.txt";
if (termen.readTextFile(path)!=='before') throw Error('long read');
if (import.meta.filename.includes('\\')) {
    let rejected=false;
    try {termen.writeFile(path,'locked');}
    catch(e) { if (!String(e).includes('FileReplaceFailed')) throw e; rejected=true; }
    if (!rejected || termen.readTextFile(path)!=='before') throw Error('locked replacement');
}
setTimeout(()=>{
    for (const suffix of ["/","\\","/.","/sub/..","."," "]) {
        let failed=false;
        try {termen.writeFile(path+suffix,'wrong');} catch {failed=true;}
        if (!failed || termen.readTextFile(path)!=='before') throw Error('directory path replaced file');
    }
    termen.writeFile('./'+path,'after');
    if (termen.readTextFile(path)!=='after') throw Error('long replace');
    termen.writeFile(import.meta.dirname+'/copy.bin',termen.readFile(file));
    if (termen.readTextFile('copy.bin')==="中\0文") termen.set('main.title','ok');
},0);
