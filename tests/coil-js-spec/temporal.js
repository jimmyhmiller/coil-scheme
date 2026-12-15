function eq(actual, expected) {
  if (!Object.is(actual, expected)) throw new Error(String(actual) + " != " + String(expected));
}
const { Duration, Instant, PlainDate, PlainDateTime, PlainTime, PlainMonthDay, PlainYearMonth, ZonedDateTime } = Temporal;
const one = Instant.from('1969-12-31T23:59:59.999999999Z');
eq(one.epochNanoseconds, -1n);
eq(one.epochMilliseconds, -1);
eq(one.add({nanoseconds: 1}).toString(), '1970-01-01T00:00:00Z');
eq(new Date(-1).toTemporalInstant().epochNanoseconds, -1000000n);
eq(PlainDate.from('2024-01-31').add({months: 1}).toString(), '2024-02-29');
eq(PlainDate.from('2021-01-01').yearOfWeek, 2020);
eq(PlainDateTime.from('2024-02-29T23:59:59.999999999').round('minute').toString(), '2024-03-01T00:00:00');
eq(PlainTime.from('05:06:07').subtract('PT6H').toString(), '23:06:07');
eq(PlainMonthDay.from('02-29').toPlainDate({year: 2025}).day, 28);
eq(PlainYearMonth.from('2024-01').add('P13M').toString(), '2025-02');
const minimum = new PlainYearMonth(-271821, 4);
eq(minimum.since(minimum).blank, true);
eq(new PlainYearMonth(275760, 8).until('+275760-09').months, 1);
let readOverflow = 0;
const options = { get overflow() { ++readOverflow; return 'constrain'; } };
for (const action of [
  () => minimum.add({months: 1}, options),
  () => new PlainYearMonth(-271821, 5).subtract({months: 1}, options),
  () => minimum.until('2000-01'),
  () => new PlainYearMonth(1970, 1).since(minimum),
]) {
  let threw = false;
  try { action(); } catch (e) { if (!(e instanceof RangeError)) throw e; threw = true; }
  eq(threw, true);
}
eq(readOverflow, 2);
eq(Duration.from('PT2.5H').minutes, 30);
eq(Duration.from('P1M').total({unit: 'day', relativeTo: '2024-02-01'}), 29);
const before = ZonedDateTime.from('2024-03-09T12:00-05:00[America/New_York]');
const after = before.add({days: 1});
eq(after.hoursInDay, 23);
eq(before.until(after).hours, 23);
eq(before.until(after, {largestUnit: 'day'}).days, 1);
eq(after.offset, '-04:00');
eq(before.getTimeZoneTransition('next').hour, 3);
eq(after.withTimeZone('UTC').toPlainTime().hour, 16);
eq(typeof Temporal.Now.instant().epochNanoseconds, 'bigint');
console.log('pass');
