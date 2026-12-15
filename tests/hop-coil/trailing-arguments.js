"use strict";
function arity(...xs) {return xs.length;}
class Record {
    constructor(...args) {this.fields=args;}
    count(...args) {return args.length;}
}
const record=new Record(1,2,);
const args=[2,3];
console.log(arity(1,),arity(1,undefined,),arity(1,...args,),record.fields.join(),record.count(1,2,3,4,));
console.log(Array.of(1,2,3,4,5,).length,Math.max(9,3,),Array(4,).length);
