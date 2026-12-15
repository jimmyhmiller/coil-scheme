'use strict';
const events = [];
class Lookup {
    first(input, fallback = 'empty') {
        const match = this.select(input);
        if (!match) return;
        events.push('hit', input);
        return match === true ? fallback : match;
    }
    second(input) {
        let seen;
        if ((seen = this.select(input)) || (seen = this.other(input)))
            return 'value:' + seen;
    }
    select(input) { events.push('select', input); return input.length > 2; }
    other(input) { events.push('other'); return input.length; }
}
function all(obj, x) {
    events.push(obj.first(x), obj.first(x, 0), obj.second(x));
}
const a = new Lookup();
all(a, '');
all(a, 'ab');
all(a, 'abc');
a.select = s => s[1];
all(a, 'cd');
Object.defineProperty(a, 'select', { get() { events.push('getter'); return () => false; } });
all(a, 'x');
const orig = a.first;
a.first = (x, y = 12) => x + y;
all(a, 'z');
a.first = orig;
all(a, 'k');
console.log(JSON.stringify(events));
