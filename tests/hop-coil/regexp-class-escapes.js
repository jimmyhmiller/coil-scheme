"use strict";
const samples = ["", "7", "72:3", "444-90", "::", "eF34", "xy_Z", " ", "\t", "\u2009", "\u03a9", "𝌆", "\udc00"];
const sets = ["[\\d:]", "[a-f\\d]", "[^\\D_]", "[\\w-]", "[\\S\\s]", "[\\s_]", "[^\\W]", "[^\\S\\d]", "[\\D\\W]"];
for (const source of sets) {
    const re = new RegExp("^(" + source + "+)$", "i");
    const answers = [];
    for (const s of samples) {
        const result = re.exec(s);
        answers.push(result === null ? null : result[1]);
    }
    console.log(JSON.stringify(answers));
}
const pattern = /^(\d{2})-([0-9\d]+)\s+([\w-]+)$/g;
for (const s of ["42-090 hello", "42-090 hello", "33-89\u2009Z-42", "11-x\rno"]) {
    const value = pattern.exec(s);
    console.log(value && value.join(","), pattern.lastIndex);
}
