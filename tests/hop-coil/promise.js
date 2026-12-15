var x = new Promise(function(ok, fail) { ok(20); fail(99); });
x.then(function(n) { return n + 22; }).then(function(y) { console.log("resolved", y); });
Promise.reject("problem").catch(function(msg) { console.log("caught", msg); });
Promise.resolve(2).then(function(n) { throw n+3; }).catch(function(n) { console.log("thrown", n); });
console.log("sync");
