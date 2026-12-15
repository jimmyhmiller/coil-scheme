// Optional zero-width iterations cannot overwrite earlier captures, and
// a new iteration must clear the captures of its nested alternatives.
const cases = [
  // A match can terminate before EOF or at a later start. Optional
  // zero-length paths must allow the next alternative to consume.
  ["^(?:a*|b+)?", "bb!"], ["^(?:a*|b+)", "bb!"], ["^(?:a*|b+)??", "bb!"],
  ["^(a{0,3})(?:b|$)", "aaabbb"], ["^(a{0,3}?)(b?)", "aaabbb"],
  ["^(a*?)(a*)", "aaaa!"], ["^(a*)(a*?)", "aaaa!"], ["^(ab?)(a|$)", "aba!"],
  ["^(a?)(a|$)", "a"], ["^(a?)(?:$|ab)", "aabx"],
  ["(?:ab(c*)|xy(z+))", "abccxyz"], ["([a-z]+)\\d", "abcd 2 foo3 test4"],
  ["\\{([^{}]*)\\}|\\[([^\\[\\]]*)\\]", "{unclosed [hit] {ok}"],
  ["^(?:a|aa)+b", "aaaab!"], ["(a|ab)", "baa"], ["(ab|a)", "bab"],
  ["^( *)(\\t+)", "                 no tabs here"],
  ["^([\\s\\S]*?)([a-z](?=:)|(?=end)|$)", "a-bceqq:tail"],
  ["^([\\s\\S]*?)(?=([a-z]+)@)", "00abcd x@host"],
  ["^([\\s\\S]*?)([a-z](?!xy)[a-z]|$)", "123axyz"],
  ["^([^]*?)(?:[a-z]:(x)|(?!q)[a-z]-(b)|$)", "a:y p-b"],
  ["^[a-z]{1,8}?([a-z](?=[0-9]{2}))", "abcde12"],
  ["^(.+?)(?:([a-z])(?= )|(?=[a-z]{2,4}@))", "a\\nbcd zz@host"],
  ["^([^]*?)(?:(?=\\s{2,}!)|[^ ](?=\\s{2,}!)|$)", "a\u00a0\u2028!"],
  ["^([^]*?)(?:(?:[ab]?)*[a-z]:|$)", "12aaabbc:"],
  ["^((a*)?)$", ""], ["^((a*){1,3})$", "aa"],
  ["^((a?){0,2})$", "a"], ["^((a)|(b))*$", "aab"],
  ["^((a)?b)+$", "abb"], ["^(?:(a)|(b))*?$", "ba"],
  ["^((a*?)(a+))?$", "aa"], ["^(.)(?:.|\\n)*$", "\r"],
  ["^(a|ab)(b?)$", "ab"], ["^(ab|a)(b?)$", "ab"],
  ["(?!(a)c).", "ab"], ["(?=(a|ab))a(b)", "ab"],
  ["^(?:(?=(a))b|a)$", "a"], ["(?=(a+))a*b", "aaab"],
  ["(?:\\b[a-z]+)+", "_left right"], ["\\B[a-z]+", "xyz"],
  ["^\\s+?(?:[\\t]?|[a-z]{0})+$", "\u00a0"], ["^\\s+$", " \u2029\ufeff"],
  ["^(.+)$", "a\rb\u2028c"], ["^([^]+?)$", "A\r\n\u2028"],
  ["^((?:(?:x)|(?:y{2,4}))*)(z?)$", "xyyxz"],
  ["^([+-]?)([0-9]+)(?:\\.([0-9]*))?(e[+-]?[0-9]+)?$", "-20.5E2"],
  ["^([A-F]{1,3})(?:\\.([0-9]+)|:([a-c]+))?$", "AF:bb"]
];
for (const pair of cases) {
  for (const flags of ["", "gi", "sm", "im", "y"]) {
    const re = new RegExp(pair[0], flags);
    for(let n=0;n<2;++n) {
      const match = re.exec(pair[1]);
      console.log(match && match.index, JSON.stringify(match), re.lastIndex);
    }
  }
}
