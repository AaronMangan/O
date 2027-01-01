#!/usr/bin/env bash
set -euo pipefail

OC="./bin/oc"
TMP_DIR="$(mktemp -d)"
trap 'rm -f "$TMP_DIR/dates.o" "$TMP_DIR/dates" "$TMP_DIR/dates.cpp" "$TMP_DIR/plain.o" "$TMP_DIR/plain.cpp"; rmdir "$TMP_DIR"' EXIT

cat > "$TMP_DIR/dates.o" <<'EOF'
use Lib.Dates;

function main() {
    DateTime date = new DateTime("2024-01-31T12:34:56", "UTC");
    print date.format("%F %T %Z %z");
    print date.format("%a %A %b %B %j %u %I %p %%");
    print date.year();
    print date.month();
    print date.day();
    print date.hour();
    print date.minute();
    print date.second();
    print date.weekday();
    print date.dayOfYear();
    print date.isLeapYear();
    date.addMonths(1);
    print date.toString();
    print date.daysInMonth();
    date.addYears(1);
    print date.toString();
    date.addDays(-1).addHours(-1).addMinutes(-2).addSeconds(-3);
    print date.toString();

    DateTime before = new DateTime("2024-03-09T12:00:00", "America/New_York");
    DateTime next = new DateTime("2024-03-09T12:00:00", "America/New_York");
    next.addDays(1);
    print next.toString();
    print next.differenceSeconds(before);
    print next.differenceHours(before);
    print next.differenceDays(before);
    before.addHours(24);
    print before.toString();
    print next.compare(before);
    DateTime repeated = new DateTime("2024-11-03T01:30:00", "America/New_York");
    print repeated.toString();
    DateTime overlapArithmetic = new DateTime("2024-11-02T01:30:00", "America/New_York");
    overlapArithmetic.addDays(1);
    print overlapArithmetic.toString();
    DateTime reverseOverlap = new DateTime("2024-11-04T01:30:00", "America/New_York");
    reverseOverlap.addDays(-1);
    print reverseOverlap.toString();
    DateTime laterOverlap = new DateTime("2024-11-03T01:30:00-05:00", "America/New_York");
    laterOverlap.addDays(0);
    print laterOverlap.toString();
    DateTime skipped = new DateTime("2024-03-10T02:30:00", "America/New_York");
    print skipped.toString();
    DateTime gapArithmetic = new DateTime("2024-03-09T02:30:00", "America/New_York");
    gapArithmetic.addDays(1);
    print gapArithmetic.toString();
    DateTime reverseGap = new DateTime("2024-03-11T02:30:00", "America/New_York");
    reverseGap.addDays(-1);
    print reverseGap.toString();
    DateTime offset = new DateTime("1970-01-01T10:00:00+10:00", "Australia/Brisbane");
    print offset.timestamp();
    offset.setTimezone("UTC");
    print offset.toString();
    DateTime negative = dateFromTimestamp(-1);
    print negative.toString();
    print negative.timestamp();
    print dateFromTimestamp(0).compare(new DateTime("1970-01-01"));
    print dateNow().timestamp() > 0;
    DateTime old = new DateTime("1500-02-28");
    old.addDays(1);
    print old.toString();
    DateTime historical = new DateTime("1880-01-01", "America/New_York");
    DateTime roundtrip = new DateTime(historical.toString(), "America/New_York");
    print historical.compare(roundtrip);
    print dateFromTimestamp(-62135596800).toString();
    print dateFromTimestamp(253402300799).toString();

    try { DateTime bad = new DateTime("2023-02-29"); } catch (string error) { print error; }
    try { DateTime bad = new DateTime("2024-01-01junk"); } catch (string error) { print error; }
    try { DateTime bad = new DateTime("2024-01-01", "Unknown/Place"); } catch (string error) { print error; }
    try { DateTime bad = new DateTime("2024-01-01T00:00:00+24:00"); } catch (string error) { print error; }
    try { date.format("%Q"); } catch (string error) { print error; }
    try { dateFromTimestamp(253402300800); } catch (string error) { print error; }
    try { date.addSeconds(9223372036854775807); } catch (string error) { print error; }
    try { date.compare(null); } catch (string error) { print error; }
}
EOF

"$OC" "$TMP_DIR/dates.o" -c config.json -o "$TMP_DIR/dates"
actual="$("$TMP_DIR/dates")"
expected=$'2024-01-31 12:34:56 UTC +00:00\nWed Wednesday Jan January 031 3 12 PM %\n2024\n1\n31\n12\n34\n56\n3\n31\ntrue\n2024-02-29T12:34:56+00:00\n29\n2025-02-28T12:34:56+00:00\n2025-02-27T11:32:53+00:00\n2024-03-10T12:00:00-04:00\n82800\n23\n0\n2024-03-10T13:00:00-04:00\n-1\n2024-11-03T01:30:00-04:00\n2024-11-03T01:30:00-04:00\n2024-11-03T01:30:00-04:00\n2024-11-03T01:30:00-05:00\n2024-03-10T03:00:00-04:00\n2024-03-10T03:00:00-04:00\n2024-03-10T03:00:00-04:00\n0\n1970-01-01T00:00:00+00:00\n1969-12-31T23:59:59+00:00\n-1\n0\ntrue\n1500-03-01T00:00:00+00:00\n0\n0001-01-01T00:00:00+00:00\n9999-12-31T23:59:59+00:00\nInvalid ISO date: 2023-02-29\nInvalid ISO date: 2024-01-01junk\nUnknown time zone: Unknown/Place\nInvalid ISO offset: +24:00\nUnknown date format token: %Q\nDate is outside the supported years 1 through 9999\nDate arithmetic out of range\nCannot compare a null date'
if [ "$actual" != "$expected" ]; then
    echo "FAIL: date/time library"
    diff -u <(printf '%s\n' "$expected") <(printf '%s\n' "$actual")
    exit 1
fi
echo "PASS: date/time library"

actual_tz="$(TZ=Pacific/Honolulu "$TMP_DIR/dates")"
if [ "$actual_tz" != "$expected" ]; then
    echo "FAIL: date/time behavior depends on the process time zone"
    diff -u <(printf '%s\n' "$expected") <(printf '%s\n' "$actual_tz")
    exit 1
fi
echo "PASS: explicit date time zones"

"$OC" "$TMP_DIR/dates.o" -c config.json --emit-cpp -o "$TMP_DIR/dates.cpp"
if ! grep -q '#include <unicode/ucal.h>' "$TMP_DIR/dates.cpp"; then
    echo "FAIL: ICU headers missing from emitted dates program"
    exit 1
fi
cat > "$TMP_DIR/plain.o" <<'EOF'
function main() { Date date = new Date("2020-01-01"); print date.toString(); }
EOF
"$OC" "$TMP_DIR/plain.o" -c config.json --emit-cpp -o "$TMP_DIR/plain.cpp"
if grep -q '#include <unicode/ucal.h>' "$TMP_DIR/plain.cpp"; then
    echo "FAIL: ICU was included without importing Lib.Dates"
    exit 1
fi
echo "PASS: ICU emitted only for Lib.Dates"
