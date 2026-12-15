import {step, state} from "../hop-modules/delayed.mjs";
import data from "../hop-modules/data.json" with {type: "json"};
console.log(state, step(), state);
const dir = "../hop-modules/";
const name = "delayed.mjs";
const first = import(dir + name);
const second = import("../hop-modules/delayed.mjs");
console.log(first !== second, (await first) === (await second), (await first).state);
data.items.push(3);
const json = await import("../hop-modules/data.json", {with: {type: "json"}});
console.log(json.default === data, data.__proto__, Object.getPrototypeOf(data) === Object.prototype, data.items.join(","));
const bad = "../hop-modules/failure.mjs";
let saved;
try { await import(bad); } catch (e) { saved = e; console.log(e.name, e.message); }
try { await import(bad); } catch (e) { console.log(e === saved); }
