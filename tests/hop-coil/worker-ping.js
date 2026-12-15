import {Worker,isMainThread,parentPort} from "node:worker_threads";
if (isMainThread) {
    const worker=new Worker(new URL(import.meta.url));
    worker.on("message",v=>{
        if (v<6) worker.postMessage(v+1);
        else {
            console.log(v);
            worker.terminate().then(code=>console.log("terminated",code));
        }
    });
    worker.postMessage(1);
} else {
    parentPort.on("message",v=>parentPort.postMessage(2*v));
}
