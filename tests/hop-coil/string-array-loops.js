"use strict";
function count(words, n) {
    let count=0;
    for(let i=0;i<n;++i) {
        const word=words[i%words.length];
        const offset=Math.floor(i/3);
        const [prefix,suffix]=[word.slice(0,offset),word.slice(offset)];
        count+=prefix.length*3+suffix.length;
    }
    return count;
}
function edges(words) {
    let count=0;
    for(let i=0;i<words.length;i++) {
        const text=words[i];
        count+=text.slice(i-4,-1).length+text.slice(5,i).length;
    }
    return count;
}
const words=["ab","𐐀x","","012345678","abcde","!","abcdef"];
console.log(count(words,34),edges(words));
console.log(count([],0));
try { count([],2); } catch(e) { console.log(e.name); }
const mixed=["a",{slice(a,b) {return b===undefined?"three":"x";}}];
console.log(count(mixed,6));
let reads=0;
const sparse=["a",,"xyz"];
Object.defineProperty(Array.prototype,1,{get() { reads++; return "abcdef"; },configurable:true});
const inherited=count(sparse,9);
delete Array.prototype[1];
console.log(inherited,reads);
const slice=String.prototype.slice;
Object.defineProperty(String.prototype,"slice",{get() {
    reads++;
    return function() {return "custom";};
},configurable:true});
const changed=count(words,4);
Object.defineProperty(String.prototype,"slice",{value:slice,writable:true,configurable:true});
console.log(changed,reads);
const floor=Math.floor;
Math.floor=()=>1;
console.log(count(words,14));
Math.floor=floor;
const iterator=Array.prototype[Symbol.iterator];
Array.prototype[Symbol.iterator]=function() {return iterator.call([this[1],this[0]]);};
const swapped=count(words,14);
Array.prototype[Symbol.iterator]=iterator;
console.log(swapped,count(words,14));
