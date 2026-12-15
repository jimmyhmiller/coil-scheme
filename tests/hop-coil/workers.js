import {Worker,isMainThread,parentPort,workerData,threadId} from "node:worker_threads";
if(isMainThread) {
    const s=new SharedArrayBuffer(16);
    const cells=new Int32Array(s);
    const options={workerData:{s,one:42},argv:["extra"]};
    const w=new Worker(new URL(import.meta.url),options);
    options.workerData.one=24;
    w.on("message",m=>{
        console.log(m.message,m.id===w.threadId,m.one,m.second,m.arg,m.num,m.same===m.again,m.large.length,m.large[50000]);
        console.log("shared",cells[1],m.bytes.buffer!==s,m.bytes[4]);
    });
    w.on("exit",code=>console.log("exit",code,w.threadId));
    const a={k:"copy"};
    const b=new Uint8Array(100001);
    b[50000]=211;
    w.postMessage({text:"hi",number:4321,same:a,again:a,large:b});
    b[50000]=12;
} else {
    const cells=new Int32Array(workerData.s);
    Atomics.store(cells,1,144);
    parentPort.once("message",m=>{
        parentPort.postMessage({message:m.text,id:threadId,one:workerData.one,second:m.same.k,arg:process.argv[2],num:m.number,same:m.same,again:m.again,large:m.large,bytes:new Uint8Array(workerData.s)});
    });
}
