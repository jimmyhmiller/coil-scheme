function factory(op) {
    return new Function("x","y","return x "+op+" y;");
}
const add=factory("+");
const sub=factory("-");
const second=factory("+");
console.log(add(4,6),sub(4,6),add("a","b"),add.name,add.length,
            add===second,add.prototype===second.prototype);
const build=Function("x","this.value=x+1;");
console.log(new build(12).value);
const makeClass=new Function("return class Derived extends Int16Array { size(){return this.byteLength;} }");
const Derived=makeClass();
const obj=new Derived(4);
console.log(obj.size(),obj instanceof Derived,obj instanceof Int16Array,Derived!==makeClass());
console.log(eval(" (2 + 3) * 4 "),eval("3; 19.5 - 4.5;"),eval(17),eval(),eval("({})")===eval("({})"));
let count=0;
console.log(eval("6 / 2",++count),count);
try { eval("1+"); } catch (e) { console.log(e.name); }
try { new Function("a b","return 0;"); } catch (e) { console.log(e.name); }
const methods={one(){},two:function(){}};
console.log(typeof methods.one.prototype,typeof methods.two.prototype);
try { new methods.one(); } catch(e) { console.log(e.name); }
console.log((new methods.two()) instanceof methods.two);
