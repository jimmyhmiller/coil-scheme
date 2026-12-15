let log=[];
class Reader {
    get item() { log.push("get"); return 3; }
}
{
    log.push("before");
    const reader=new Reader();
    const value=reader.item;
    console.log(log.join(),value);
}
{
    log=[];
    const reader=new Reader();
    const value=reader.item;
    console.log(log.join(),value);
}
{
    console.log("effect");
    const one=log.length;
    console.log(one);
}
