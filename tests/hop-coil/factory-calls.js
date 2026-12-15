// A function installed by a callback may escape through several closures.
// Replacing it before or during argument evaluation must preserve the
// old callee, evaluation order, and its particular environment.
function make(install) {
    const target = {};
    install(target);
    return function read() { return target.value; };
}
function choose(left, right) {
    const read = make(t => {
        const yes = { label: left }, no = { label: right };
        t.value = x => x ? yes : no;
    });
    return read;
}
function apply() {
    const read = make(t => {
        const inc = 11;
        t.value = n => n + inc;
    });
    let fn = read();
    const initial = fn;
    let counter = 0;
    function change() {
        fn = n => n * 2;
        return ++counter;
    }
    console.log(fn(change()), fn(++counter), counter);
    fn = initial;
    console.log(fn(++counter), initial(4));
    fn = choose('left', 'right')();
    console.log(fn(true).label, fn(false).label);
}
apply();
function readValue(tag) {
    const factory = make(t => {
        const a = { tag }, b = { tag: 'other' };
        t.value = value => value ? a : b;
    });
    const fn = factory();
    return function run(x) { return fn(x).tag; };
}
const a = readValue('first'), b = readValue('second');
console.log(a(true), b(true), b(false), a(true));
