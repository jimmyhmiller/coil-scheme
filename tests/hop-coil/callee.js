// Each sloppy function is the callee of its own arguments object.
// Rebinding the outer name or creating another closure cannot change it.
function first(a,b) {
    return arguments.callee;
}
const alias=first;
console.log(first()===first,first(2,3)===alias,first.name,first.length);
first=0;
console.log(alias(1)===alias,Reflect.apply(alias,null,[2])===alias);
function create() {
    return function named(a) {
        if(a>0) return arguments.callee(a-1);
        return arguments;
    };
}
const left=create(), right=create();
const leftArgs=left(5),rightArgs=right(2);
console.log(leftArgs.callee===left,rightArgs.callee===right,leftArgs.callee===right);
console.log(left.name,left.length,leftArgs.length,leftArgs[0]);
const plain=function() {return arguments.callee;};
console.log(plain()===plain,plain.name);
function Direct(){return arguments.callee;}
console.log(Direct()===Direct());
function Box(a){this.target=new.target;this.self=arguments.callee;this.x=a;}
const box=new Box(4);
console.log(box instanceof Box,box.self===Box,box.target===Box,box.x);
const obj={method(){return [this,arguments.callee];}};
const pair=obj.method();
console.log(pair[0]===obj,pair[1]===obj.method);
function* gen(){yield arguments.callee;yield this;}
const iter=gen.call(obj);
console.log(iter.next().value===gen,iter.next().value===obj);
async function active() {await 0;return arguments.callee;}
active().then(c=>console.log(c===active));
