for (const key of ["type","title","cols","button","buttons"])
    Object.defineProperty(Object.prototype,key,{set(){throw Error("inherited event setter");}});
Object.defineProperty(Array.prototype,0,{set(){throw Error("inherited button setter");}});
const id=termole.on("notificationClick",event=>{
    if (event.type!=="notificationClick" || event.cols!==90 || event.rows!==32) throw Error("dimensions");
    if (event.title!=="A" || event.body!=="B") throw Error("content");
    if (event.appName!=="工具" || event.category!=="job,done") throw Error("metadata");
    if (event.button!==2 || event.buttons.join(",")!=="A&B,打开🦀") throw Error("buttons");
    termole.off(id);
    termole.set("main.title","clicked");
});
