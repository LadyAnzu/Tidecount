#!/bin/sh
# test_tidecount.sh - check tidecount against published full moon dates.
#
#   ./test_tidecount.sh [path/to/tidecount]
#
# REFERENCE SOURCE for every expected date below: the US Naval Observatory,
# "Phases of the Moon", times in UT, from its data service:
#   https://aa.usno.navy.mil/api/moon/phases/year?year=YYYY
#   (the year of each case is given beside it; for January 2101, which the
#   yearly table does not cover, the same service's date query:
#   https://aa.usno.navy.mil/api/moon/phases/date?date=2100-12-20&nump=6)
# Human-readable page: https://aa.usno.navy.mil/data/MoonPhases
#
# --date means local noon on that day.  TZ is set for each case so the
# results do not depend on this machine: UTC0 is UTC, EST5EDT is US
# Eastern (UTC-5 in winter), JST-9 is Japan (UTC+9).  These are POSIX TZ
# strings, so they work without the time zone database.

PROG=${1:-./tidecount}
WORK=$(mktemp -d) || exit 1
trap 'rm -rf "$WORK"' EXIT
FAIL=0
COUNT=0

# check TZ DATE LINE1_START LINE2
# LINE1_START is the phase name; the percentage after it is not checked.
check() {
    COUNT=$((COUNT + 1))
    out=$(TZ=$1 XDG_CONFIG_HOME=$WORK/none HOME=$WORK/none "$PROG" --date "$2")
    line1=$(printf '%s\n' "$out" | sed -n 1p)
    line2=$(printf '%s\n' "$out" | sed -n 2p)
    case $line1 in
        "$3, "*"% lit") ;;
        *) echo "FAIL $2 ($1) line 1: got '$line1', want '$3, N% lit'"; FAIL=$((FAIL + 1)) ;;
    esac
    if [ "$line2" != "$4" ]; then
        echo "FAIL $2 ($1) line 2: got '$line2', want '$4'"; FAIL=$((FAIL + 1))
    fi
}

# USNO 2025: full moon 4 Dec 23:14 UT (35 h after noon on the 3rd, so not
# yet named "Full moon" then); next 3 Jan 2026 10:03 UT.
check UTC0 2025-12-03 "Waxing gibbous" "Full moon tomorrow"
check UTC0 2025-12-04 "Full moon" "Full moon tonight"
check UTC0 2025-12-05 "Full moon" "Full moon in 29 days (Saturday 3 January)"

# USNO 2026: new moon 18 Jan 19:52 UT; full moon 1 Feb 22:09 UT.
check UTC0 2026-01-18 "New moon" "Full moon in 14 days (Sunday 1 February)"

# USNO 2026: full moon 24 Dec 01:28 UT, which is 23 Dec 20:28 in New York.
check UTC0    2026-12-18 "Waxing gibbous" "Full moon in 6 days (Thursday 24 December)"
check EST5EDT 2026-12-18 "Waxing gibbous" "Full moon in 5 days (Wednesday 23 December)"
check UTC0    2026-12-23 "Full moon"     "Full moon tomorrow"
check EST5EDT 2026-12-23 "Full moon"     "Full moon tonight"

# USNO 2025: full moon 13 Jan 22:27 UT, which is 14 Jan 07:27 in Tokyo.
check UTC0  2025-01-13 "Full moon" "Full moon tonight"
check JST-9 2025-01-13 "Full moon" "Full moon tomorrow"
check JST-9 2025-01-14 "Full moon" "Full moon tonight"

# USNO 2024: full moon 24 Feb 12:30 UT, last quarter 3 Mar 15:23 UT,
# full moon 25 Mar 07:00 UT.  29 Feb is a leap day.
check UTC0 2024-02-29 "Waning gibbous" "Full moon in 25 days (Monday 25 March)"

# USNO 2000: full moon 21 Jan 04:40 UT.
check UTC0 2000-01-21 "Full moon" "Full moon tonight"

# USNO 1900: new moon 1 Jan 13:52 UT; full moon 15 Jan 19:07 UT.
check UTC0 1900-01-01 "New moon" "Full moon in 14 days (Monday 15 January)"

# USNO 2100: new moon 30 Dec 23:58 UT; full moon 15 Jan 2101 10:52 UT.
check UTC0 2100-12-31 "New moon" "Full moon in 15 days (Saturday 15 January)"

# USNO 2100: full moon 24 Feb 14:53 UT.
check UTC0 2100-02-24 "Full moon" "Full moon tonight"

# ---- The reminder file ----

mkdir -p "$WORK/cfg/tidecount"
REM=$WORK/cfg/tidecount/reminder

# line3 CONTENTS EXPECTED: write CONTENTS (printf format) to the reminder
# file, run tidecount, and compare everything after line 2 byte for byte.
line3() {
    COUNT=$((COUNT + 1))
    printf "$1" > "$REM"
    printf "$2" > "$WORK/want"
    TZ=UTC0 XDG_CONFIG_HOME=$WORK/cfg "$PROG" --date 2025-12-04 | tail -n +3 > "$WORK/got"
    if ! cmp -s "$WORK/got" "$WORK/want"; then
        echo "FAIL reminder '$1'"; od -c "$WORK/got"; FAIL=$((FAIL + 1))
    fi
}

# Invented spelling, odd spacing, non-ASCII UTF-8, a tab: all kept as is.
line3 '  Ghee  thaa\tmoo\303\253n  \342\200\224 ny\303\270rk  \nsecond line\n' \
      '  Ghee  thaa\tmoo\303\253n  \342\200\224 ny\303\270rk  \n'
line3 'Crlf ending\r\nsecond\r\n' 'Crlf ending\n'      # line ending only
line3 'no newline at all' 'no newline at all\n'
line3 '' ''                                             # empty file
line3 '\nsecond line\n' ''                              # empty first line
rm -f "$REM"
line3_missing=$(TZ=UTC0 XDG_CONFIG_HOME=$WORK/cfg "$PROG" --date 2025-12-04 | wc -l)
COUNT=$((COUNT + 1))
[ "$line3_missing" -eq 2 ] || { echo "FAIL missing reminder: $line3_missing lines"; FAIL=$((FAIL + 1)); }

# ---- Options and bad input: never an error status ----

for args in "--version" "--help" "--date" "--date 2025-02-30" "--date 1900-1-1" "--bogus"; do
    COUNT=$((COUNT + 1))
    # shellcheck disable=SC2086
    "$PROG" $args > /dev/null 2>&1 || { echo "FAIL exit status for '$args'"; FAIL=$((FAIL + 1)); }
done

echo "$COUNT checks, $FAIL failures"
[ "$FAIL" -eq 0 ]
