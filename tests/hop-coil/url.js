import { URL as Url } from "node:url";
const u=new Url("../a b?key=2#hash","https://MÜNICH.example:443/root/inner");
console.log(Url===URL,u.origin,u.protocol,u.pathname,u.search,u.hash);
u.port="8080";
u.search="key=dog";
u.hash="";
console.log(String(u),u.host,u.hostname,u.port,JSON.stringify(u));
const f=new URL(import.meta.url);
console.log(f.protocol,f.pathname.endsWith("url.js"),URL.canParse("http://a/b"));
try { new URL("bad"); } catch (e) { console.log(e.name); }
