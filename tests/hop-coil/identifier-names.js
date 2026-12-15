"use strict";
const π=3, 𐐀=4, ℘=5, ZW_‌_NJ=6, Á=7;
console.log(\u03c0,\u{10400},\u{2118},ZW_\u200C_NJ,A\u0301);
class Box {
    #\u{6F}=1;
    #℘=2;
    #π=3;
    #𐐀=4;
    [\u03c0]() { return this.#o + this.#\u2118 + this.#π + this.#\u{10400}; }
    static has(x) { return #o in x && #\u{2118} in x; }
}
const box=new Box();
console.log(box[3](),Box.has(box),Box.has({}),Object.keys(box).length);
