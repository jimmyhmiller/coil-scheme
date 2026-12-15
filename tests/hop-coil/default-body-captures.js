"use strict";
const request = "outer";
async function requestBody(options, retry = false) {
  const request = options.request;
  let response = null;
  if (request) {
    const { body } = await dispatch({ body: retry ? "retry" : "first" });
    response = body;
  }
  return response;
  function dispatch({ body }) {
    const url = request.url;
    return Promise.resolve({ body: url + ":" + body });
  }
}
function factory(n = 4) {
  let counter = n;
  return increment;
  function increment() { return ++counter; }
}
const next = factory();
console.log(request, next(), next(), factory(9)());
requestBody({ request: { url: "inner" } }).then(console.log);
requestBody({ request: { url: "inner" } }, true).then(console.log);
