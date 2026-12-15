// Every field contributes two operands to a checked layout. Cross the
// direct-vector limit and exercise the fallback after a shape transition.
function fields(row) {
  return [
    row.f0, row.f1, row.f2, row.f3, row.f4,
    row.f5, row.f6, row.f7, row.f8, row.f9,
    row.f10, row.f11, row.f12, row.f13, row.f14,
    row.f15, row.f16, row.f17, row.f18, row.f19,
    row.f20, row.f21, row.f22, row.f23, row.f24,
    row.f25, row.f26, row.f27, row.f28, row.f29,
    row.f30, row.f31, row.f32, row.f33, row.f34,
    row.f35, row.f36, row.f37,
  ].join('.');
}
const record = {
    f0: 0, f1: 1, f2: 2, f3: 3, f4: 4,
    f5: 5, f6: 6, f7: 7, f8: 8, f9: 9,
    f10: 10, f11: 11, f12: 12, f13: 13, f14: 14,
    f15: 15, f16: 16, f17: 17, f18: 18, f19: 19,
    f20: 20, f21: 21, f22: 22, f23: 23, f24: 24,
    f25: 25, f26: 26, f27: 27, f28: 28, f29: 29,
    f30: 30, f31: 31, f32: 32, f33: 33, f34: 34,
    f35: 35, f36: 36, f37: 37,
};
console.log(fields(record));
Object.defineProperty(record, 'f35', {get() { return 'getter'; }});
console.log(fields(record));
