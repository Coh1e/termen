const ignored=Promise.reject("caught");
Promise.reject(Error("candidate failure"));
ignored.catch(()=>{});
setInterval(()=>{},1);
