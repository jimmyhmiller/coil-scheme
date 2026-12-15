"use strict";
const fs=require("node:fs");
const os=require("node:os");
const path=require("node:path");
const readline=require("node:readline");
const dir=fs.mkdtempSync(path.join(os.tmpdir(),"aot-lines-"));
const file=path.join(dir,"input");
fs.writeFileSync(file,"abc\r\n☃\n\nδ\rxyz\r\n👋");
const src=fs.createReadStream(file,{highWaterMark:1});
const lines=readline.createInterface({input:src,crlfDelay:Infinity});
lines.on("line",s=>console.log(s.length,s));
lines.on("close",()=>{
    console.log("end");
    fs.rmSync(dir,{recursive:true,force:true});
});
