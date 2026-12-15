globalThis.initializations = (globalThis.initializations || 0) + 1;
let count = 0;
await Promise.resolve();
export const origin = globalThis.marker;
export function advance() {
  return ++count;
}
export const record = {private: true};
