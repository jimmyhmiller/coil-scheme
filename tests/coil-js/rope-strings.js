function combine(a,b){return a+b}
function check(ok){if(!ok)throw new Error('string invariant')}
function build(n) {
  let s='α'.repeat(1024);
  for(let i=0;i<n;++i) {
    const leaf=i%2 ? 'lΩ' : '😀'
    s=i%3 ? combine(s,leaf) : combine(leaf,s);
  }
  return s
}
function flat(s) {
  const a=[];
  for (let c of s) a.push(c);
  return a.join('');
}
function verify() {
  const left=build(258);
  const saved=combine(left,'\ud800');
  const right=combine('\udc00',left);
  const joined=[left,saved,right].join('');
  const both=combine(combine(left,saved),right);
  const middle=joined.slice(780,joined.length-4);
  check(joined.length===left.length*3+2);
  check(typeof joined==='string' && joined && joined===both);
  check(joined.includes('𐀀') && /𐀀/u.test(joined));
  check(joined.charCodeAt(left.length*2)===0xd800);
  check(joined.charCodeAt(left.length*2+1)===0xdc00);
  check(middle===flat(joined).substring(780,joined.length-4));
  check([0,1,joined].includes(flat(both)));
  const owner={}; const ref=new WeakMap([[owner,[left,joined,combine(both,left)]]]);
  const map=new Map([[both,'ok']]);
  const table={[joined]:true};
  for (let i=0;i<100;i++) combine(joined,joined).indexOf('Ω');
  const names=ref.get(owner);
  check(map.get(flat(joined))==='ok' && table[flat(both)]);
  check(JSON.parse(JSON.stringify(names))[2]===both+left);
  console.log(names[0].length,names[1].length,names[2].length,middle[10]);
}
verify();
function ranges() {
  let a='x'.repeat(1024), b='y'.repeat(1024);
  let l=0, r=0;
  for(let i=0;i<800;++i){
    const c=String.fromCharCode(65+i%22);
    a=combine(a,c);
    b=combine(c,b);
    l+=a.charCodeAt(a.length-1);
    r+=b.codePointAt(0);
  }
  check(l===r);
  const pair=combine(combine(a,'\ud83d'),combine('\ude07',b));
  const at=a.length;
  check(pair.codePointAt(at)===0x1f607);
  check(pair.slice(at-2,at+4)===a.slice(-2)+'😇'+b.slice(0,2));
  check(pair.slice(at,at)==='' && pair.at(-1)==='y');
  check(pair[at+1]==='\ude07' && Object(pair)[at]==='\ud83d');
  check(pair.substring(0,at)===a && pair.substr(at+2)===b);
  // Share both subtrees. No operation below needs a contiguous copy.
  let big=pair;
  for(let i=0;i<12;++i) big=combine(big,big);
  const middle=big.length/2;
  check(big.slice(middle-8,middle+8)==='yyyyyyyyxxxxxxxx');
  check(big.slice(-11)==='y'.repeat(11));
  console.log(l,big.length,big.charAt(middle));
}
ranges();
let huge='a'.repeat(1024);
for(let i=0;i<18;++i) huge=combine(huge,huge);
console.log(huge.length);
try {combine(huge,huge); console.log('missing range check')} catch(e){console.log(e.name)}
