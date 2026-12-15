"use strict";
const fs=require("node:fs");
const path=require("node:path");
const os=require("node:os");
const dir=fs.mkdtempSync(path.join(os.tmpdir(),"aot-test-"));
const file=path.join(dir,"sub","..","payload.txt");
try {
    console.log(require("fs")===fs,fs.existsSync(file),fs.statSync(dir).isDirectory());
    fs.writeFileSync(file,"åæ☃",{encoding:"utf8",flag:"wx"});
    fs.appendFileSync(file,Buffer.from([65,66,67]));
    var b=fs.readFileSync(file);
    console.log(fs.existsSync(Buffer.from(file)),fs.statSync(file).size,fs.statSync(file).isFile());
    console.log(Buffer.isBuffer(b),b instanceof Uint8Array,b.toString("hex"),b.toString("utf8"));
    console.log(b.slice(-3).toString(),Buffer.from("7a41","hex").toString());
    process.stdout.write(fs.readFileSync(file,"utf-8")+"\n");
    fs.unlinkSync(file);
    try { fs.readFileSync(file); } catch(e) { console.log(e.code,e.syscall,e.path===file); }
    console.log(fs.statSync(file,{throwIfNoEntry:false}));
} finally {
    fs.rmSync(dir,{recursive:true,force:true});
}
