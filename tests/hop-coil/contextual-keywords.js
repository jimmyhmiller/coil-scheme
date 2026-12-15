// Yield and Await are parameters of the current grammar production.
let yield = 4, await = 5;
function* source() {
    function nested(yield = 8, await = 2) {
        return yield + await;
    }
    const arrow = () => yield + await;
    yield nested();
    yield arrow();
    yield await;
    yield 0 && 100;
    yield "" && true;
    yield null && 99;
    yield undefined && 88;
}
const methods = {
    *values() {yield await; yield* source();},
    async add(x) {return yield + await x;},
    async *iterate(it) {
        function inner() {return yield + await;}
        for await (const item of it) yield item + inner();
    }
};
async function test() {
    for await (const [a=yield, b=yield, c=yield, d=yield, e=yield] of [[0,null,false,""]]) {
        console.log(a,b,c,d,e);
    }
    const single = async x => yield + await x;
    const pair = async (x,y) => await x + await y;
    console.log(await single(9),await pair(3,4),await methods.add(14));
    for await(const value of methods.iterate([0,1,2])) console.log(value);
}
console.log([...methods.values()].map(x=>String(x)).join(","));
test();
