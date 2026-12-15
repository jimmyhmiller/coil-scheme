"use strict";
class Point {
    constructor(x){this.x=x;this.state={value:3};}
    add(delta){this.x+=delta;return this;}
}
class Colored extends Point {
    constructor(x,color){super(x);this.color=color;}
}
function update(points,n) {
    let sum=0;
    for(let i=0;i<n;i++) {
        const p=points[i&3];
        const old=p.x;
        p.state.value=(p.state.value+1)%11;
        const q=p.add(i&3);
        sum+=Math.abs(q.x-old)+p.state.value;
        if(q.x>200) q.x=0;
    }
    return sum;
}
function points() { return [new Colored(3,"r"),new Point(6),new Point(-7),new Colored(1,"b")]; }
function check(a,n=67) {
    try {
        console.log(update(a,n));
    } catch(e) {
        console.log(e.name);
    }
    console.log(a.map(p=>p.x+"/"+p.state.value).join());
}
check(points());
const aliases=points();
aliases[2]=aliases[1];
check(aliases);
const nested=points();
nested[0].state=nested[3].state;
check(nested);
const limit=points();
limit[3].x=16382;
check(limit);
const negative=points();
negative[3].state.value=-9;
check(negative);
const locked=points();
Object.freeze(locked[2]);
check(locked);
const setter=points();
let v=3;
Object.defineProperty(setter[3].state,"value",{get(){return ++v;},set(x){v=x*2;}});
check(setter);
const slow=points();
slow[2].add=function(delta){this.x+=3*delta;return slow[1];};
check(slow);
const arr=points();
let pulls=0;
const a=arr[2];
Object.defineProperty(arr,2,{get(){pulls++;return a;}});
check(arr);
console.log(pulls);
const native=Math.abs;
Math.abs=function(v){return native(v)+1;};
check(points());
Math.abs=native;
const original=Point.prototype.add;
Point.prototype.add=function(d){this.x-=d;return this;};
check(points());
Point.prototype.add=original;
check(points(),8000);
const proxy=points();
let calls=0;
proxy[1]=new Proxy(proxy[1],{get(o,k){calls++;return o[k];}});
check(proxy);
console.log(calls);
function pair(a,b,n) {
    let s=0;
    for(let i=0;i<n;i++) {
        const first=a[i&3],second=b[i&3];
        const prior=first.x;
        first.x=second.x+3;
        s+=second.x+prior;
    }
    return s;
}
const same=points(),distinct=points();
console.log(pair(same,distinct,42),pair(same,same,42),same.map(p=>p.x).join());

// Constant property names passed to a helper are usable as column keys.
// Guard every assignment to the private copy, including late overflows.
function addField(row,key,value) {
    row[key]=row[key]+value;
}
function updateKeys(table,n) {
    let result=0;
    for(let i=0;i<n;i++) {
        const row=table[i&1];
        if(i&2) addField(row,"left",12);
        else addField(row,"right",3);
        result+=row.left-row.right;
    }
    return result;
}
function exercise(first,second,n) {
    const table=[first,second];
    try {
        console.log(updateKeys(table,n));
    } catch(e) { console.log(e.name); }
    console.log(JSON.stringify(table));
}
const row=(left=65537,right=-32767)=>({left,right});
exercise(row(),row(2,3),300);
exercise(row(2147483600),row(15),50);
exercise(row(-2147483648),row(),3);
const shared=row();
exercise(shared,shared,12);
let observed=5;
exercise({left:3,get right(){return ++observed;},set right(x){observed=x;}},row(),10);
console.log(observed);
exercise(row(),Object.freeze(row()),8);

// The polymorphic call may read different properties of each receiver.
// Only used fields may be touched, and nested calls see the latest write.
class Base {
    value() {return 0;}
    compute() {return this.value()+this.phase+this.weight;}
}
class Rate extends Base {
    constructor(rate) {super();this.rate=rate;this.phase=1;this.weight=3;}
    value() {return 1.25*this.rate*this.rate;}
}
class Product extends Base {
    constructor(a,b) {super();this.a=a;this.b=b;this.phase=0;this.weight=1;}
    value() {return this.a*this.b;}
}
function mix(items,rounds,length) {
    let sum=0;
    for(let k=0;k<rounds;k++) {
        for(let i=0;i<length;i++) {
            const cur=items[i];
            cur.phase=(cur.phase+2)%9;
            sum+=cur.compute();
        }
    }
    return sum;
}
function fresh() {return [new Rate(3),new Product(2,5),new Product(2,1),new Rate(7)];}
function runMix(items) {
    try {console.log(mix(items,5,items.length));}
    catch (e) {console.log(e.name);}
    console.log(items.map(item=>item.phase).join(','));
}
runMix(fresh());
const aliasMix=fresh();
aliasMix[3]=aliasMix[0];
runMix(aliasMix);
const extra=fresh();
Object.defineProperty(extra[0],'a',{get(){throw Error('inactive branch');}});
Object.defineProperty(extra[2],'rate',{get(){throw Error('inactive branch');}});
runMix(extra);
const huge=fresh();
huge[3].rate=1e30;
runMix(huge);
const neg=fresh();
neg[1].a=-17;
neg[0].phase=-4;
runMix(neg);
const fraction=fresh();
fraction[1].weight=0.75;
fraction[2].a=-0;
runMix(fraction);
const shadow=fresh();
shadow[1].value=function(){return 22;};
runMix(shadow);
const prior=Product.prototype.value;
Product.prototype.value=Rate.prototype.value;
runMix(fresh());
Product.prototype.value=prior;
let hit=0;
const get=fresh();
Object.defineProperty(get[1],"a",{get(){return ++hit;}});
runMix(get);
console.log(hit);
const denied=fresh();
Object.freeze(denied[2]);
runMix(denied);
const short=fresh();
console.log(mix(short,0,200),mix(short,2,0));
console.log(mix(fresh(),1.25,3.2));
