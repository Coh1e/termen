let calls=0;
termole.registerCommand("mark",()=>++calls);
termole.bind("F7",()=>termole.set("scrollback.multiplier",10+termole.executeCommand("mark")));
termole.on("ready",()=>{
  let invalid=0;
  for (const url of ["file:///bad","http://a:b@localhost/","http://bad\0url","http://a b/","https://bad\\host/"]) {
    try { termole.httpGet(url,()=>{}); } catch { invalid++; }
  }
  if (invalid!==5) throw Error("URL validation");
  const url="http://127.0.0.1:"+termole.getenv("TERMOLE_HTTP_PORT")+"/probe?q=2#ignored";
  const mode=termole.getenv("TERMOLE_HTTP_MODE");
  const id=termole.httpGet(url,r=>{
    if (mode==="failure" || mode==="truncated" || mode==="limit") {
      if (!r.error || r.status!==0 || r.body.byteLength!==0) throw Error("failure");
      if (mode==="limit" && r.error!=="ResponseTooLarge") throw Error("response limit");
    } else {
      if (r.error!==null || r.status!==404 || new Uint8Array(r.body).join()!=="0,255,65")
        throw Error("response");
      const other=termole.httpGet(url,()=>{throw Error("canceled");});
      if (!termole.cancelHttp(other) || termole.cancelHttp(other)) throw Error("cancel");
    }
    termole.set("scrollback.multiplier",8);
  });
  clearTimeout(id);
  if (termole.cancelProcess(id)) throw Error("wrong task");
});
