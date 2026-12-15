// Each engine warms up in the same process that produces the samples.
const count = parseInt(process.argv[2]);
for (let trial = 0; trial < 8; ++trial) {
    const start = performance.now();
    const result = batch(count);
    const elapsed = performance.now() - start;
    console.log("sample " + elapsed + " " + result);
}
