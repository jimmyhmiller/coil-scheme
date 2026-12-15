"use strict";
const m = new Map(), s = new Set();
function lookup(map,key) { return map.get(key); }
function replace(map,key,value) { return map.set(key,value); }
function has(collection,key) { return collection.has(key); }
function test(key,n) {
    console.log(has(m,key),has(s,key),lookup(m,key)?.n);
    s.add(key);
    console.log(replace(m,key,n)===m,has(m,key),has(s,key),lookup(m,key)?.n);
    const box={n};
    console.log(replace(m,key,box)===m,lookup(m,key)===box,m.size);
}
test(undefined,10);
test("a",11);
test(null,12);
test(-0,13);
test(NaN,14);
test(false,15);
test(42n,16);
test({},17);
m.delete(undefined);
console.log(has(m,undefined),lookup(m,undefined));
test(0,18);
test(undefined,19);
test(0/0,20);
test("ab".slice(0,1),21);
test("extra",22);
m.clear();
s.clear();
for(let i=0;i<18;i++) test(i,i);
m.delete(0);
s.delete(0);
test(0,0);
m.clear();
m.set("old",3);
const it = m.entries();
function change() {m.clear();m.set("new",99);return 4;}
m.set("old",change());
console.log(m.get("old"),it.next().value.join(),it.next().value.join());
const get = m.get;
function reassign() {m.get = () => 44; return "old";}
console.log(m.get(reassign()),lookup(m,"old"));
m.get = get;
console.log(lookup(m,"old"));
const fake={get(k){return k+"!";},set(k,v){return k+v;}, has(){return 1;}};
console.log(lookup(fake,"abc"),replace(fake,1,2),has(fake,0));
Object.defineProperty(m, "set", {get(){return function(k,v){return [this===m,k,v,arguments.length].join();};}});
console.log(replace(m,"test",7));
try { lookup(new Proxy(m,{}),1); } catch(e) { console.log(e instanceof TypeError); }

// Numeric keys may collide, be deleted and be reinserted. Probe with
// negative values, exact integers outside int32, and both zero signs.
function probes() {
    const m=new Map(), s=new Set();
    const keys=[0, -0, -1, 104, -99, 2**37+13, 2**47-1, -(2**42), Number.MAX_SAFE_INTEGER, 7.5, 1/0];
    for(let i=0;i<360;i++) keys.push((i*19%499)*16-173);
    let total=0, count=0;
    for(let pass=0;pass<6;pass++) {
        for(let i=0;i<keys.length;i++) {
            const k=keys[i];
            if((i+pass)%3===0) { m.delete(k); s.delete(k); }
            else { m.set(k,i+pass); s.add(k); }
        }
        for(const k of keys) {
            if(m.has(k)!==s.has(k)) throw new Error("presence");
            total+=m.get(k)??-1;
            if(s.has(k+1)) count++;
            if(m.has(k)) m.set(k,m.get(k)+1);
        }
        console.log(total,count,m.size,s.size);
    }
}
probes();

// Use both representations for insert, lookup and updates, including
// after a rehash. Distinct JS primitive types must stay distinct.
function numericKeys(base) {
    const m=new Map(),s=new Set();
    for(let i=0;i<64;++i) {
        const k=base+i;
        m.set(k,i); s.add(k);
    }
    m.set("1000",70);
    m.set(1000n,71);
    m.set(1000.25,72);
    m.set(NaN,73);
    let sum=0;
    for(let i=0;i<64;++i) {
        const k=1000+i;
        if(!s.has(k)||!m.has(k)) throw Error("Missing integer");
        sum+=m.get(k);
        m.set(k,-i);
        sum+=m.get(base+i);
    }
    console.log(sum,m.size,m.get("1000"),m.get(1000n),m.get(1000.25),m.get(0/0));
}
numericKeys(1e3);
numericKeys(1000);
// Metadata after the actual arguments must never be visible as extra
// arguments to a replacement or an unrelated method of the same name.
const other={
    get(a,b,c,d){return [a,b,c,d].map(String).join();},
    set(a,b,c,d){return [a,b,c,d].map(String).join();},
    has(a,b,c){return [arguments.length,a,b,c].map(String).join();}
};
console.log(lookup(other,"x"),replace(other,"x",42),has(other,"x"));

// Both the compiled probe and the runtime must use the same identity
// across packed-to-indexed growth, deletion, compaction and collections.
function mixKeys() {
    const map=new Map(), set=new Set(), keys=[];
    const get=Map.prototype.get, put=Map.prototype.set, add=Set.prototype.add;
    for(let i=0;i<240;i++) {
        const key=i%5===0?Symbol("x"):i%5===1?[]:i%5===2?()=>i:i%5===3?Object.freeze({i}):{};
        keys.push(key);
        if(i%3===0){put.call(map,key,{i}); add.call(set,key);}
        else if(map.set(key,{i})!==map||set.add(key)!==set) throw Error("bad receiver");
    }
    let seen=0;
    for(let j=0;j<5;j++) {
        const it=map.keys(), first=it.next().value;
        for(let i=0;i<keys.length;i++) {
            const key=keys[i];
            if(!set.has(key)||!map.has(key)||get.call(map,key)!==map.get(key)) throw Error("lost identity");
            seen+=map.get(key).i;
            if((i+j)%3===0) {
                set.delete(key);
                map.delete(key);
                if(map.has(key)||set.has(key)) throw Error("stale key");
            }
            if(Array.isArray(key)) key[50000+i]=j;
            set.add(key);
            map.set(key,{i:i+j});
        }
        console.log(map.size,set.size,seen,keys.indexOf(first),Array.from(it).length);
    }
    const fresh={};
    console.log(map.has(fresh),set.has(fresh),map.get(fresh),map.has(2n**100n));
    set.add(2n**100n); map.set(2n**100n,6);
    console.log(set.has(1n<<100n),map.get(1n<<100n));
    const custom={add(a,b){return [a,b,arguments.length,this===custom].join();}};
    console.log(custom.add("only"));
}
mixKeys();

// Compare equal strings with different storage and near misses of
// every length around the two-code-unit load and tail boundaries.
function stringKeys() {
    const keys = ["", "x", "\ud800y", "123", "1234", "12345", "1234567", "12345678",
        "123456789", "long".repeat(50)];
    for(const str of keys) {
        const map = new Map([[0,1], [null,2], [true,3], [{},4], [Symbol(),5]]);
        const set = new Set([1, 2, "z", {}]);
        const copy = ("!" + str + "!").slice(1, -1);
        const miss = str.slice(0, -1) + "!";
        map.set(str, "old");
        set.add(copy);
        console.log(map.has(copy), map.get(copy), map.has(miss), set.has(str), set.has(miss));
        map.set(copy, "new");
        set.add(str);
        console.log(map.size, map.get(str), set.size, map.delete(copy), set.delete(str));
    }
}
stringKeys();
