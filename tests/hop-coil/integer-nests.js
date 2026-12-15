"use strict";
// The inner interval starts at a moving offset. Both limits and the
// backing vectors are supplied by the caller. Keep the final indices
// observable, including zero-trip and negative ranges.
function scaleRows(out,x,y,n,m) {
    var i=n,j=0,carry=0;
    while(i--) {
        j=m+i;
        carry=0;
        while(j>i) {
            carry=out[j]+x[j-i-1]*y[i]+carry;
            out[j--]=carry%13;
            carry=(carry/13)|0;
        }
        out[j]=carry;
    }
    return [out,i,j,carry];
}
function rowSum(out,input,n,m) {
    var i=0,j=0;
    for(;i<n;i++) {
        j=0;
        while(j<m) {
            out[i]=(out[i]+input[j])%29;
            j++;
        }
    }
    return [out,i,j];
}
function check(out,x,y,n,m) {
    console.log(JSON.stringify(scaleRows(out,x,y,n,m)));
}
for(var n=0;n<7;n++) {
    for(var m=0;m<7;m++) {
        check([2,3,4,5,6,7,8,9,10,11,12,13],[0,255,13,14,23,17],[255,7,13,0,5,2],n,m);
        console.log(JSON.stringify(rowSum([1,2,3,4,5,6],[9,8,7,6,5,4],n,m)));
    }
}
check([1,16777215,16777215],[255,255],[255],1,2);
check([1,16777216,0],[2,-1],[255],1,2);
check([1,1.5,0],[256,65535],[0],1,2);
check([1,2,3,4],[4,3],[4],1,-1);
check([4,3],[4],[5],2,4);
const alias=[1,2,3,4,5];
check(alias,alias,alias,2,3);
const data=[4,7,5,6];
const x=[4,,3];
let effects=0;
Object.defineProperty(x,"1",{get:function(){effects++; data[1]++; return 2;}});
check(data,x,[2],1,3);
console.log(effects);
check(data,x,[2],0,3);
console.log(effects);
const frozen=Object.freeze([1,2,3]);
try {check(frozen,[1,2],[1],1,2);} catch(e) {console.log(e.name);}
