var patterns = [
    "^([\\p{L}\\p{N}]*)", "\\p{P}+", "\\P{Sc}", "[^\\P{Z}]", "(\\p{S})(?=\\p{P}|$)",
    "x([\\p{S}\\p{P}]*)", "\\\\([\\p{P}\\p{S}])", "^(.+)$", "x+", "\\u{1f600}"
];
var samples = ["a9", "$1?;", " _", "x*", "\\+", "\\β", "\u2002", "😀", "🍇x☃", "x😀", "", "\0!"];
var flags = ["u","gu","yu","iu"];
for(var i=0;i<patterns.length;i++) {
  for(var j=0;j<flags.length;j++) {
    var rx = new RegExp(patterns[i],flags[j]);
    for(var k=0;k<samples.length;k++) {
      rx.lastIndex=k%2;
      var success=rx.test(samples[k]);
      var end=rx.lastIndex;
      rx.lastIndex=k%2;
      var match=rx.exec(samples[k]);
      if (success !== (match !== null) || rx.lastIndex !== end) {
        throw new Error("RegExp.test differs from exec for " + rx + " at " + k);
      }
      console.log(match ? JSON.stringify([match.index, match, rx.lastIndex]) : "miss");
    }
  }
}
for(const source of ["(?=\\P{Cc}).", "^(.+)$", "^([.$^]+)", "\\.$", "(?=\\p{Z})$", "^\\p{L}"]) {
    for(const flags of ["u", "mu", "msu"]) {
        const pattern=new RegExp(source, flags);
        for(const s of ["\u2028", "a\rb", "\u2029X", ".$^\r\n", "a.\n", "\n\rb", "\x0b", "\u0085"]) {
            console.log(JSON.stringify(pattern.exec(s)));
        }
    }
}
