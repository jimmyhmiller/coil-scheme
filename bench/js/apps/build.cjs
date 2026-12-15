const fs = require("node:fs");
const esbuild = require("esbuild");

function build(name, source) {
    const result = esbuild.buildSync({
        stdin: {contents: source + '\n' + fs.readFileSync("measure.js","utf8"), resolveDir: process.cwd()},
        bundle: true, format: "esm", platform: "node", target: "es2017", write: false
    });
    const bundle = result.outputFiles[0].text;
    fs.writeFileSync(name + "-bundle.js", bundle);
}

build("orders", fs.readFileSync("orders.js", "utf8"));
for (const file of fs.readdirSync("libraries").filter(f => f.endsWith(".js"))) {
    build(file.slice(0,-3), fs.readFileSync("libraries/"+file,"utf8") + '\n' + fs.readFileSync("driver.js","utf8"));
}
