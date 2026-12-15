"use strict";
const seen=[];
function Cursor(input,stop) {
    this.input=input;
    this.offset=0;
    this.boundary=stop;
    this.extra=0;
}
function double(c) {
    var ch, pos=c.offset;
    ch=c.input.charCodeAt(pos);
    if ((ch===64 || ch===38) && c.input.charCodeAt(pos+1)===ch) {
        seen.push('pair',pos);
        return true;
    }
    return false;
}
function scan(c) {
    var left=0,right=0;
    var ch=c.input.charCodeAt(c.offset);
    while(ch!==0) {
        if(ch===36) {
            right=c.input.charCodeAt(c.offset+1);
            if(right===120) break;
        } else if (ch===33) {
            left=c.input.charCodeAt(c.offset-1);
            if(left===120) break;
        } else if (c.offset===c.boundary && double(c)) break;
        if(ch===10) break;
        ch=c.input.charCodeAt(++c.offset);
    }
    seen.push(ch,c.offset,left,right,c.boundary,c.extra);
}
for(const line of ['a$b!\0','a$x\0','x!\0','!abc\0','a$!abc\0','b@@\0','b&b\0','bb\n','\0','abc\0']) {
    const cursor=new Cursor(line,1);
    scan(cursor);
}
let position=0;
const custom={
    get offset() { seen.push('pos'); return position++; },
    get input() { seen.push('input',position); position++; return '@@a&&'; }
};
seen.push(double(custom),double(custom));
const orig=String.prototype.charCodeAt;
String.prototype.charCodeAt=function(i){seen.push("read",i);return orig.call(this,i);};
scan(new Cursor('x$b\0',0));
String.prototype.charCodeAt=orig;
console.log(JSON.stringify(seen));
