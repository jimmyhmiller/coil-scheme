function trimAll(x) {
    console.log(JSON.stringify([x.trim(), x.trimStart(), x.trimEnd()]));
}
for (const line of ['', 'a', '!~', 'a b', '\r\nx\t', '\ufeffword\u00a0',
                    'x\u3000', '\t\u2000', '\u2028y', '🦊', '\0x\0']) trimAll(line);
let calls = 0;
function method(x) { return x.trim(++calls, ++calls); }
console.log(method(' ab '), calls);
console.log(method({ trim(a, b) { return a + ':' + b; } }), calls);
const orig = String.prototype.trim;
String.prototype.trim = function(a, b) { return 'replaced' + a + b; };
const overridden = method('xy');
String.prototype.trim = orig;
console.log(overridden, method('xy'), calls);
