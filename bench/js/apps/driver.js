// The timed loop sees the same inputs as the full result audit.
const cases = [];
for (let i=0;i<256;++i) {
    const input = prepare(i);
    cases.push(input);
    console.log('check ' + JSON.stringify(work(input)));
}
function batch(n) {
    let sum=0;
    for(let i=0;i<n;++i) sum+=score(work(cases[i%cases.length]));
    return sum;
}
