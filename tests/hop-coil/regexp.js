var patterns = [
  "^\\w*$", "(\\D+)", "^\\W+(\\w*)$", "^\\d+\\D+$", "^(\\w+)\\W",
  "[\\x00-\\x1f\\x7f]|[\\u2000-\\u20ff]|(?:[^a]|^)[A-F]",
  "(?:^|[ab]*)(?:[A-D]\\d+|[!._]?[c-f])", "^(?!a?\\w)(?:b|z)+",
  "^(?:[abc]|(?=\\w))?[1-9]+", "(?:[0-9]{0,2}|^)[a-f]$", "^(?:\\d|$)*",
  "^(?:a|b?c|Z)[0-9]{2,}", "^(?:^|[^a])\\ba\\B", "^(?:\\D|\\s)+\\w$",
  "(?:[\\x41-\\x5A]+\\d+|[\\u03bb])(?=A|$)", "(?:[^\\x20-\\x7f]|\\w\\s+)",
  "a|ab|b", "(a|ab|ba)", "(?:a|ab|b)", "(\\r\\n|\\n)", "(ab)",
  "^[A-Za-z]+$", "^([^!]+?)(!?)$", "^(\\d{1,3})-([a-c]+)$",
  "^((a)?b)?c$", "^a?b+c*$", "^[^\\x00-\\x1f]+$", "^(.+)$",
  "^(a+?)(a*)$", "^([^c]+?)(?:c([0-9]+))$", "^((ab)([0-9]{0,3}))$",
  "^([a-b]*)$", "^[a-b]*?c?", "[0-9]+", "((?:abc|ab)*)", "(?:[abc])+",
  "[^b]", "([abc])", "^(a+?)", "(a)?b", "(?=a)", "^([^a]+)(a)?$"
];
var samples = ["\x00", "\x0b", "\x7f", "\u2001", "a2c", "Z37", "12x", "dA", "C\x00","", "abc", "ABc", "_09", "\u212a", "\u017f", "aB_!", "ab", "cab", "aaaa", "12-bc", "b", "!", "9-A", "bc01", "ab7", "b\r\na\n", "x!", "\u03bb", "\ud83d\ude00a"];
var flags = ["g","ig","y"];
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
