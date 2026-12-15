function sloppy(param) {
    let readers=[];
    for (let i of [1,2,3]) {
        const local=i*3;
        readers.push(read);
        function read(){ return local; }
        function param(){ return local; }
    }
    console.log(typeof read,read(),readers.map(f=>f()).join(),param);
    let shadow=9;
    { function shadow() { return 3; } console.log(shadow()); }
    console.log(shadow);
}
sloppy(4);
function strict() {
    "use strict";
    for (let i of [1,2,3]) {
        const local=i*4;
        console.log(read());
        function read(){ return local; }
    }
    console.log(typeof read);
}
strict();
