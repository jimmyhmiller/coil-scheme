import * as shared from "./shared-counter.mjs";
export * from "./shared-counter.mjs";
export { shared };
export function read() { return shared.value; }
export const nested = () => import("./counter-consumer.mjs");
console.log("reader", shared.value);
