var patterns = [
  // A reference can only constrain a lazy scan after a nonempty
  // capture on every path, including inside positive lookaheads.
  "(?=(ab|b))[ab]*?[^#]\\1", "^(a|b)[ab]*?b\\1$", "(?:(a)|b)+[ab]*?b\\1$",
  "(?:(a)?b)+[ab]*?a\\1", "(?!(a))b.*?b\\1$", "\\1.*?a(a)", "((a)\\2|b).*?b\\1",
  "(?:(a)|b)?[ab]*?b\\1", "(a*)[ab]*?b\\1$", "(?:(a)+\\1)*.*?a\\1",
  "(?=(?:ab|b){0})[a-z]", "(?=((?:ab|b){0}))[\\s\\S]*?\\1",
  "(\\1a)", "\\1(a)", "(?:(a)|b)+\\1", "(?:(a)|b\\1)*", "(?:(ab?)\\1?)*a",
  "(a)?(?:b|\\1)*", "^(a)?\\1$", "(a)(b)(c)(d)(e)(f)(g)(h)(i)(j)\\10",
  "((?=(\\w+))\\2)*\\2", "(\\1)*", "(?=(.+))\\1", "^(a?)(b?)\\2\\1$",
  "^\\2(.)(a)(b)\\1", "(?:((a)|b)\\2)+", "(?!([ab])\\1)\\1.",
  "^(#+)([^#]|[^#][\\s\\S]*?[^#])\\1(?!#)", "^(.+?)\\1$"
];
var samples=["", "b", "aaab", "aa", "bb", "abab", "a", "aab", "aba", "abcdefghijj", "ababab", "##x##", "#x###", "##a#b##", "abbb", "bbba", "baabb", "aaabaa", "ababbaa", "😀😀"];
var flags = ["","u","gy"];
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
