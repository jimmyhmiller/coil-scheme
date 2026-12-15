function nested(n) {
    var out = "";
    for(var i=0;i<5;i++){
        try {
            if (n===1 && i===2) return out+"R";
            if(i===0) continue;
            if(n===2 && i===3) break;
            if(i===2) throw {i:i};
            out+=i;
        } catch(e) {
            if (n===3) throw {reason:"again"+e.i};
            out+="C"+e.i;
        } finally {
            out+="!";
            if(n===4 && i===1) return out;
        }
    }
    return out;
}
for (var k=0;k<5;k++){
    try { console.log(nested(k)); }
    catch(e) { console.log("caught",e.reason); }
}
try {
    [1,2,3].forEach(function(x){
        try { if(x===2) throw "from "+x; }
        finally { console.log("done "+x); }
    });
} catch (e) { console.log("outer",e); }
