const values = [1n, -98422222221111222n, -0, Symbol("x"), Symbol()];
console.log(...values);
console.error(...values);
console.log("raw string", ["quoted", 21n], { x: true, y: Symbol("y") });
console.log(String(1n), String(-0), JSON.stringify(-0));
