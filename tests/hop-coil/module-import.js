import { join as combine, sep } from "node:path";
import * as path from "node:path";
import { existsSync } from "node:fs";
console.log(combine("a","b","..","c"),sep,combine===path.join,typeof existsSync);
console.log(Object.getPrototypeOf(path)===null, Object.isExtensible(path));
