const events = [];
function* items(id) {
  try { yield 1; yield 2; }
  finally { events.push("close" + id); }
}
async function run() {
  first: outer: for (const i of items(0)) {
    for (const j of items(i)) {
      await using x = { async [Symbol.asyncDispose]() { events.push("dispose" + i); } };
      try {
        switch (await i) {
          default: events.push("default"); break;
          case await 1: events.push("continue"); continue first;
          case await 2: events.push("break"); break outer;
        }
      } finally {
        await 0;
        events.push("finally" + i);
      }
      events.push("unreachable");
    }
  }
  exit: {
    if (events.length) break exit;
    await using unused = null;
  }
  for (const n of [1,2,3]) {
    switch (await n) {
      case 1: events.push("a");
      default: events.push("b");
      case await 2: events.push("c");
    }
  }
  console.log(events.join(" "));
}
run();
