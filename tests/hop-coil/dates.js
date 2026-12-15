"use strict";
process.env.TZ="America/New_York";
function show(d) {
    console.log(d.toISOString(),d.getTimezoneOffset(),d.getHours(),d.getDay(),d.getUTCDate(),+d);
}
show(new Date(0));
show(new Date(-1));
show(new Date(2024,2,10,2,30));
show(new Date(2024,2,10,9,30));
show(new Date(2024,10,3,1,30));
show(new Date(2024,10,3,9,30));
var d=new Date("2024-03-10T06:30:00.123Z");
d.setUTCMinutes(d.getUTCMinutes()+60);
show(d);
d.setMinutes(10,30,17);
show(d);
d.setMonth(12,1);
show(d);
d.setUTCFullYear(2000,2,0);
show(d);
d.setUTCHours(-1,59,59,999);
show(d);
show(new Date(Date.UTC(99,12,0,0,0,0)));
show(new Date(Date.UTC(2024,2,1,12)));
show(new Date("2024-01-15T19:59:00-05:00"));
var bad=new Date(NaN);
console.log(Number.isNaN(bad.getTime()),JSON.stringify([bad,d]),d < new Date(8640000000000000));
try { bad.toISOString(); } catch(e) {console.log(e.name);}
process.env.TZ="UTC";
show(new Date("1970-01-01T00:00:00"));

// Months are zero based. Cover the March boundary of a complete
// Gregorian cycle, clipping, signed years and sub-second negative time.
for(const t of [-8640000000000000,-62198755200000,-62167219200000,-86400001,-86400000,-1,0,1,
                951782400000,4107542400000,8640000000000000]) {
    const d=new Date(t);
    console.log(d.toISOString(),d.getUTCDay(),d.getUTCFullYear(),d.getUTCMilliseconds(),d.toDateString(),d.toUTCString());
    console.log(Date.parse(d.toISOString())===t);
}
for(const name of ["UTC","America/New_York","Australia/Lord_Howe","Asia/Kathmandu","Europe/London","Pacific/Apia"]){
    process.env.TZ=name;
    for(const t of [0,Date.UTC(2011,11,30,10),Date.UTC(2024,2,10,7),Date.UTC(2024,10,3,6),Date.UTC(2039,8,4,17)]) {
        const d=new Date(t);
        console.log(name,d.getTimezoneOffset(),d.toDateString(),d.toTimeString().split(" (")[0],
                    Date.parse(d.toString())===t,Date.parse(d.toUTCString())===t);
    }
}
process.env.TZ="UTC";
const invalid=new Date(NaN);
const side={valueOf(){invalid.setTime(77);return 2;}};
console.log(invalid.setHours(side),+invalid,Date.prototype.toGMTString===Date.prototype.toUTCString);
console.log(new Date(0).setYear(15),new Date(0).getYear());
const convert=Date.prototype[Symbol.toPrimitive];
console.log(convert.call({valueOf(){return 6;},toString(){return "ok";}},"number"),
    convert.call({valueOf(){return 6;},toString(){return "ok";}},"default"));
for(const hint of ["invalid",new String("number"),{},35,null,undefined]) {
    try { convert.call({},hint); } catch(e) {console.log(e.name);}
}
for(const name of ["toLocaleString","toLocaleTimeString","toLocaleDateString"]) {
    console.log(typeof d[name](),d[name]().length>0,new Date(NaN)[name]());
}
const r=[new Date(321),new Date(123),new Date(10)];
function sorted(v){return v.sort((a,b)=>+a-+b).map(x=>x.getTime()).join();}
console.log(sorted(r));
const old=Date.prototype.valueOf;
Date.prototype.valueOf=function(){return -this.getTime();};
console.log(sorted(r));
Date.prototype.valueOf=old;
Object.defineProperty(r[0],Symbol.toPrimitive,{value(){return -55;}});
console.log(sorted(r));
