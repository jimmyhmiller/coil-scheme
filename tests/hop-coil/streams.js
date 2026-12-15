"use strict";
const {Readable,Writable}=require("node:stream");
const items=new Readable({objectMode:true,highWaterMark:2,read(){}});
console.log(items.push({v:2}),items.push({v:3}),items.push(null),items.readableLength);
items.on("readable",()=>{
    let it;
    while ((it=items.read())!==null) console.log(it.v,items.readableLength);
});
items.on("end",()=>{
    const stream=new Readable({read(){}});
    stream.push("abc");
    stream.push(Buffer.from("def"));
    stream.push(null);
    console.log(stream.read(4).toString(),stream.read().toString(),stream.read());
    const source=new Readable({read(){}});
    source.push(Buffer.from([1,2,3]));
    source.push("test");
    source.push(null);
    const result=[];
    const sink=new Writable({
        highWaterMark:1,
        write(chunk,enc,cb) {
            result.push(enc+"="+chunk.toString("hex"));
            Promise.resolve().then(()=>cb());
        }
    });
    sink.on("finish",()=>console.log("done",result.join(","),sink.writableLength,sink.writableFinished));
    source.pipe(sink);
});
