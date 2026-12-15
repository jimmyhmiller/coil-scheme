// Keep several destructuring iterators live across suspensions. Resume
// them in a different order, including from inside another loop.
const log = [];
function sequence(label,items,fail) {
    let pos = 0;
    return {
        [Symbol.iterator]() {return this;},
        next() {
            log.push(label+" next");
            if (pos === items.length) return {done:true};
            return {value:items[pos++]};
        },
        return() {
            log.push(label+" close");
            if (fail) throw new RangeError(label);
            return {done:true};
        }
    };
}
function* readPair(name,fail) {
    try {
        const [[a = yield name,b],c] = sequence(name,[sequence(name+" inner",[undefined,3],fail),4]);
        log.push([a,b,c].join("+"));
        return a+b+c;
    } catch (e) {
        log.push(name+" caught "+e.name);
    } finally {
        log.push(name+" finally");
    }
}
const left = readPair("a"),right = readPair("b",true),other = readPair("c",true);
for (const g of [left,right,other]) log.push(g.next().value);
for (const n of sequence("outer",[10,20])) {
    log.push(right.return(5).value);
    log.push(left.next(n).value);
    other.throw(new TypeError());
    break;
}
console.log(log.join(","));
log.length = 0;
function* put() {
    const obj = {};
    [obj[yield "key"]] = sequence("target",[7,9]);
    return obj.answer;
}
const p = put();
log.push(p.next().value);
log.push(p.next("answer").value);
async function task(id) {
    const [x=await Promise.resolve(id),y] = sequence(id,[undefined,8,9]);
    return x+y;
}
Promise.all([task("m"),task("n")]).then(values=>console.log(log.join(","), values.join(",")));
