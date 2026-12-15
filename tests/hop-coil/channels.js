import { MessageChannel, MessagePort } from "node:worker_threads";
const c=new MessageChannel();
const msg={value:24};
c.port2.postMessage(msg);
msg.value=12;
console.log(c instanceof MessageChannel,c.port1 instanceof MessagePort);
c.port1.once("message",m=>{
    console.log(m.value,m===msg);
    c.port1.postMessage(m.value+1);
});
c.port2.on("message",x=>{
    console.log(x);
    c.port2.close();
});
