let calls=0;
termen.registerCommand("mark",()=>++calls);
termen.bind("F7",()=>termen.set("scrollback.multiplier",10+termen.executeCommand("mark")));
termen.on("ready",()=>{
  let invalid=0;
  for (const url of ["file:///bad","http://a:b@localhost/","http://bad\0url","http://a b/","https://bad\\host/"]) {
    try { termen.httpGet(url,()=>{}); } catch { invalid++; }
  }
  if (invalid!==5) throw Error("URL validation");
  const url="http://127.0.0.1:"+termen.getenv("TERMOLE_HTTP_PORT")+"/probe?q=2#ignored";
  const mode=termen.getenv("TERMOLE_HTTP_MODE");
  const id=termen.httpGet(url,r=>{
    if (mode==="failure" || mode==="truncated" || mode==="limit") {
      if (!r.error || r.status!==0 || r.body.byteLength!==0) throw Error("failure");
      if (mode==="limit" && r.error!=="ResponseTooLarge") throw Error("response limit");
    } else {
      if (r.error!==null || r.status!==404 || new Uint8Array(r.body).join()!=="0,255,65")
        throw Error("response");
      const other=termen.httpGet(url,()=>{throw Error("canceled");});
      if (!termen.cancelHttp(other) || termen.cancelHttp(other)) throw Error("cancel");
    }
    termen.set("scrollback.multiplier",8);
  });
  clearTimeout(id);
  if (termen.cancelProcess(id)) throw Error("wrong task");
});
