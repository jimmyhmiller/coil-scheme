"use strict";
function adjust(entries, scale) {
    var size = entries.length;
    for (var k=0; k<size; k++) {
        var record = entries[k];
        record.amount = record.amount * scale + record.change;
        record.tax += record.amount / 8;
    }
}
function invoice(n, scale, mode) {
    var entries = [{amount:8,change:0.5,tax:0},{amount:2,change:5,tax:1},{amount:1,change:3,tax:2}];
    var v = 0;
    if(mode===1) entries[2] = entries[0];
    if(mode===2) Object.defineProperty(entries[1],"tax",{
        get:function(){return v;},
        set:function(newValue){v=newValue+1;},
        enumerable:true
    });
    if(mode===3) entries[0].change = "s";
    if(mode===4) entries.pop();
    if(mode===5) Object.freeze(entries[2]);
    for (var j=0; j<n; ++j) adjust(entries,scale);
    return JSON.stringify(entries);
}
for(var mode=0;mode<5;mode++) console.log(invoice(4,1.25,mode));
console.log(invoice(0,2,0),invoice(2.5,2,0));
try {invoice(3,2,5);} catch(e){console.log(e.name, e instanceof TypeError);}
