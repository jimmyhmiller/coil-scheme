"use strict";
const { EventEmitter }=require("node:events");
const events=new EventEmitter();
const seen=[];
function second(value) { seen.push("B"+value); }
function first(value) {
    seen.push("A"+value);
    if (value===1) {
        events.off("x",second);
        events.on("x",v=>seen.push("C"+v));
        events.emit("x",2);
    }
}
events.on("x",second);
events.prependListener("x",first);
events.once("x",function (value) { seen.push((this===events?"once":"?")+value); });
console.log(events.listenerCount("x"),events.emit("x",1),events.emit("x",3),events.listenerCount("x"));
console.log(seen.join(":"));
events.removeAllListeners("x");
console.log(events.emit("x"),events.listenerCount("x"));
try { events.emit("error",new Error("expected")); } catch (e) { console.log(e.message); }
