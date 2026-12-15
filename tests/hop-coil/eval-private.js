"use strict";
let count=0;
class Box {
    #x;
    static #sum=3;
    constructor(x){this.#x=x;}
    #add(y){return this.#x+y;}
    get #doubled(){return 2*this.#x;}
    snapshot=eval("Box.#sum");
    update(other){
        const src="other.#x += this.#x";
        console.log(eval("#x in other"),eval(src),eval("other.#add(4)"),eval("other.#doubled"));
        return eval("() => this.#x++");
    }
    invalid(){
        try {eval("count++; this.#unknown");} catch(e){console.log(e.name,count);}
        try {(0,eval)("count++; this.#x");} catch(e){console.log(e.name,count);}
    }
    nested(){
        return eval("(new (class Inner { #x=77; read(){return this.#x;} })).read()");
    }
}
const x=new Box(7), y=new Box(11);
const read=x.update(y);
console.log(read(),read(),x.snapshot,x.nested());
x.invalid();
try {x.update({});} catch(e) {console.log(e.name);}
try {eval("count++; x.#x");} catch(e){console.log(e.name,count);}
