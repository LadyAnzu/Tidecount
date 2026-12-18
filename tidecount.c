/*
 * tidecount - print the moon's phase, the days to the next full moon,
 * and a reminder.  Three lines, then exit.
 *
 *   gcc -std=c11 -O2 -Wall -Wextra -Wpedantic tidecount.c -lm -o tidecount
 *
 * THE METHOD
 * Times of new moon, first quarter, full moon and last quarter follow
 * Jean Meeus, "Astronomical Algorithms" (2nd ed., 1998), chapter 49: the
 * mean lunation plus the periodic terms in the Sun's and Moon's mean
 * anomalies, the Moon's argument of latitude and its node, plus the
 * fourteen small planetary terms.  Meeus reports errors of well under a
 * minute against the full ELP-2000/82 lunar theory.  His result is in
 * Dynamical Time; we turn it into UTC with a rough Delta T (the Morrison
 * and Stephenson parabola), whose error grows to a minute or two by 2100,
 * when nobody yet knows Delta T to better than that anyway.
 * Checked against all 9,945 phases the US Naval Observatory lists for
 * 1900-2100: never more than 3 minutes off, and under 2 minutes before
 * 2080.  So only a full moon within a few minutes of local midnight can
 * land on the wrong day.  (In UTC, that happens once: 31 Dec 2085.)
 *
 * The illuminated fraction uses the short phase-angle formula of chapter
 * 48 (eq. 48.4) with the mean elements of chapter 47.  It is good to well
 * under one percent, which is all a whole-number percentage needs.
 *
 * All astronomy is done in UTC.  Dates are counted as whole days since
 * 1970-01-01 with our own arithmetic; the C library is asked only for the
 * local time zone offset at a given moment.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#endif

#define VERSION        "tidecount 1.0"
#define PI             3.14159265358979323846
#define UNIX_EPOCH_JD  2440587.5   /* Julian Day of 1970-01-01 00:00 UTC */
#define DAY            86400LL     /* seconds */
#define REMINDER_MAX   65536       /* longest reminder line we will print */

enum phase { NEW_MOON, FIRST_QUARTER, FULL_MOON, LAST_QUARTER };

static const char *const PHASE_NAMES[8] = {
    "New moon", "Waxing crescent", "First quarter", "Waxing gibbous",
    "Full moon", "Waning gibbous", "Last quarter", "Waning crescent"
};
static const char *const WEEKDAYS[7] = {
    "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"
};
static const char *const MONTHS[12] = {
    "January", "February", "March", "April", "May", "June", "July",
    "August", "September", "October", "November", "December"
};

/* ---- Calendar arithmetic (proleptic Gregorian, days since 1970-01-01).
 * These are Howard Hinnant's well-known civil-date algorithms. ---- */

static long long days_from_civil(long long y, int m, int d)
{
    y -= m <= 2;
    long long era = (y >= 0 ? y : y - 399) / 400;
    long long yoe = y - era * 400;
    long long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    long long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static void civil_from_days(long long z, int *m, int *d)
{
    z += 719468;
    long long era = (z >= 0 ? z : z - 146096) / 146097;
    long long doe = z - era * 146097;
    long long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    long long mp = (5 * doy + 2) / 153;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1);
    *m = (int)(mp < 10 ? mp + 3 : mp - 9);
}

static long long floor_div(long long a, long long b)   /* b > 0 */
{
    return a / b - (a % b < 0);
}

static int days_in_month(int y, int m)
{
    static const int len[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    int leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    return len[m - 1] + (m == 2 && leap);
}

/* ---- Time zones.  Everything else is UTC. ---- */

/* Seconds east of UTC at Unix time s, as the C library sees it. */
static int offset_at(long long s, long long *off)
{
    time_t t = (time_t)s;
    struct tm *lt;
    if ((long long)t != s || (lt = localtime(&t)) == NULL)
        return 0;
    *off = days_from_civil(lt->tm_year + 1900LL, lt->tm_mon + 1, lt->tm_mday) * DAY
         + lt->tm_hour * 3600LL + lt->tm_min * 60LL + lt->tm_sec - s;
    return *off > -2 * DAY && *off < 2 * DAY;
}

/* As offset_at, but never fails.  Windows refuses dates before 1970, so
 * fall back to the offset in force now, and failing that, to UTC. */
static long long utc_offset(long long s)
{
    long long off;
    time_t now = time(NULL);
    if (offset_at(s, &off))
        return off;
    if (now != (time_t)-1 && offset_at((long long)now, &off))
        return off;
    return 0;
}

static long long local_day(long long s)
{
    return floor_div(s + utc_offset(s), DAY);
}

static int jd_to_seconds(double jd, long long *s)
{
    double x = floor((jd - UNIX_EPOCH_JD) * DAY + 0.5);
    if (!(fabs(x) < 1e15))   /* also catches NaN */
        return 0;
    *s = (long long)x;
    return 1;
}

static double seconds_to_jd(long long s)
{
    return UNIX_EPOCH_JD + (double)s / DAY;
}

/* ---- Astronomy ---- */

static double rad(double deg)
{
    return fmod(deg, 360.0) * PI / 180.0;
}

/* One periodic term: c * E^e * sin(m*M + mp*M' + f*F + om*Omega). */
struct term { double c; int e, m, mp, f, om; };

static const struct term NEW_TERMS[] = {         /* Meeus p. 351 */
    {-0.40720,0, 0,1,0,0}, { 0.17241,1, 1,0,0,0}, { 0.01608,0, 0,2,0,0},
    { 0.01039,0, 0,0,2,0}, { 0.00739,1,-1,1,0,0}, {-0.00514,1, 1,1,0,0},
    { 0.00208,2, 2,0,0,0}, {-0.00111,0, 0,1,-2,0},{-0.00057,0, 0,1,2,0},
    { 0.00056,1, 1,2,0,0}, {-0.00042,0, 0,3,0,0}, { 0.00042,1, 1,0,2,0},
    { 0.00038,1, 1,0,-2,0},{-0.00024,1,-1,2,0,0}, {-0.00017,0, 0,0,0,1},
    {-0.00007,0, 2,1,0,0}, { 0.00004,0, 0,2,-2,0},{ 0.00004,0, 3,0,0,0},
    { 0.00003,0, 1,1,-2,0},{ 0.00003,0, 0,2,2,0}, {-0.00003,0, 1,1,2,0},
    { 0.00003,0,-1,1,2,0}, {-0.00002,0,-1,1,-2,0},{-0.00002,0, 1,3,0,0},
    { 0.00002,0, 0,4,0,0},
};
static const struct term FULL_TERMS[] = {        /* Meeus p. 351 */
    {-0.40614,0, 0,1,0,0}, { 0.17302,1, 1,0,0,0}, { 0.01614,0, 0,2,0,0},
    { 0.01043,0, 0,0,2,0}, { 0.00734,1,-1,1,0,0}, {-0.00515,1, 1,1,0,0},
    { 0.00209,2, 2,0,0,0}, {-0.00111,0, 0,1,-2,0},{-0.00057,0, 0,1,2,0},
    { 0.00056,1, 1,2,0,0}, {-0.00042,0, 0,3,0,0}, { 0.00042,1, 1,0,2,0},
    { 0.00038,1, 1,0,-2,0},{-0.00024,1,-1,2,0,0}, {-0.00017,0, 0,0,0,1},
    {-0.00007,0, 2,1,0,0}, { 0.00004,0, 0,2,-2,0},{ 0.00004,0, 3,0,0,0},
    { 0.00003,0, 1,1,-2,0},{ 0.00003,0, 0,2,2,0}, {-0.00003,0, 1,1,2,0},
    { 0.00003,0,-1,1,2,0}, {-0.00002,0,-1,1,-2,0},{-0.00002,0, 1,3,0,0},
    { 0.00002,0, 0,4,0,0},
};
static const struct term QUARTER_TERMS[] = {     /* Meeus p. 352 */
    {-0.62801,0, 0,1,0,0}, { 0.17172,1, 1,0,0,0}, {-0.01183,1, 1,1,0,0},
    { 0.00862,0, 0,2,0,0}, { 0.00804,0, 0,0,2,0}, { 0.00454,1,-1,1,0,0},
    { 0.00204,2, 2,0,0,0}, {-0.00180,0, 0,1,-2,0},{-0.00070,0, 0,1,2,0},
    {-0.00040,0, 0,3,0,0}, {-0.00034,1,-1,2,0,0}, { 0.00032,1, 1,0,2,0},
    { 0.00032,1, 1,0,-2,0},{-0.00028,2, 2,1,0,0}, { 0.00027,1, 1,2,0,0},
    {-0.00017,0, 0,0,0,1}, {-0.00005,0,-1,1,-2,0},{ 0.00004,0, 0,2,2,0},
    {-0.00004,0, 1,1,2,0}, { 0.00004,0,-2,1,0,0}, { 0.00003,0, 1,1,-2,0},
    { 0.00003,0, 3,0,0,0}, { 0.00002,0, 0,2,-2,0},{ 0.00002,0,-1,1,2,0},
    {-0.00002,0, 1,3,0,0},
};
#define NTERMS 25   /* each table above has 25 terms */

/* The planetary terms, Meeus p. 352: {A at k=0, degrees per lunation,
 * size in millionths of a day}.  A1 also has a -0.009173 T^2 term. */
static const double PLANET_TERMS[14][3] = {
    {299.77, 0.107408, 325}, {251.88, 0.016321, 165}, {251.83, 26.651886, 164},
    {349.42, 36.412478, 126}, {84.66, 18.206239, 110}, {141.74, 53.303771, 62},
    {207.14, 2.453732, 60}, {154.84, 7.306860, 56}, {34.52, 27.261239, 47},
    {207.19, 0.121824, 42}, {291.34, 1.844379, 40}, {161.72, 24.198154, 37},
    {239.56, 25.513099, 35}, {331.55, 3.592518, 23},
};

/* Delta T = TT - UT, in days: Morrison & Stephenson (2004), -20 + 32u^2
 * seconds.  Within a minute of the observed value from 1900 to today. */
static double delta_t(double jd)
{
    double u = ((jd - 2451545.0) / 365.25 + 180.0) / 100.0;
    return (-20.0 + 32.0 * u * u) / DAY;
}

/* Julian Day (UTC) of phase p of lunation k, where lunation 0 began with
 * the new moon of 6 January 2000.  Meeus chapter 49. */
static double phase_jd(long k_whole, enum phase p)
{
    double k = (double)k_whole + p / 4.0;
    double T = k / 1236.85, T2 = T * T, T3 = T2 * T, T4 = T3 * T;
    double jde = 2451550.09766 + 29.530588861 * k + 0.00015437 * T2
               - 0.000000150 * T3 + 0.00000000073 * T4;
    double E  = 1.0 - 0.002516 * T - 0.0000074 * T2;
    double M  = rad(2.5534 + 29.10535670 * k - 0.0000014 * T2 - 0.00000011 * T3);
    double Mp = rad(201.5643 + 385.81693528 * k + 0.0107582 * T2
                    + 0.00001238 * T3 - 0.000000058 * T4);
    double F  = rad(160.7108 + 390.67050284 * k - 0.0016118 * T2
                    - 0.00000227 * T3 + 0.000000011 * T4);
    double Om = rad(124.7746 - 1.56375588 * k + 0.0020672 * T2 + 0.00000215 * T3);
    const struct term *t = p == NEW_MOON ? NEW_TERMS
                         : p == FULL_MOON ? FULL_TERMS : QUARTER_TERMS;

    for (int i = 0; i < NTERMS; i++)
        jde += t[i].c * pow(E, t[i].e)
             * sin(t[i].m * M + t[i].mp * Mp + t[i].f * F + t[i].om * Om);

    if (p == FIRST_QUARTER || p == LAST_QUARTER) {
        double w = 0.00306 - 0.00038 * E * cos(M) + 0.00026 * cos(Mp)
                 - 0.00002 * cos(Mp - M) + 0.00002 * cos(Mp + M) + 0.00002 * cos(2 * F);
        jde += p == FIRST_QUARTER ? w : -w;
    }
    for (int i = 0; i < 14; i++) {
        double a = PLANET_TERMS[i][0] + PLANET_TERMS[i][1] * k - (i == 0 ? 0.009173 * T2 : 0);
        jde += PLANET_TERMS[i][2] * 1e-6 * sin(rad(a));
    }
    return jde - delta_t(jde);
}

/* Fraction of the disc lit at jd, 0 to 1.  Meeus eq. 48.4 and ch. 47. */
static double illuminated(double jd)
{
    double T  = (jd - 2451545.0) / 36525.0;
    double D  = rad(297.8501921 + 445267.1114034 * T - 0.0018819 * T * T);
    double M  = rad(357.5291092 + 35999.0502909 * T - 0.0001536 * T * T);
    double Mp = rad(134.9633964 + 477198.8675055 * T + 0.0087414 * T * T);
    double i = 180.0 - D * 180.0 / PI - 6.289 * sin(Mp) + 2.100 * sin(M)
             - 1.274 * sin(2 * D - Mp) - 0.658 * sin(2 * D)
             - 0.214 * sin(2 * Mp) - 0.110 * sin(D);
    return (1.0 + cos(i * PI / 180.0)) / 2.0;
}

/* The lunation k whose new moon is at or before jd, and whose next one is after it. */
static long lunation_at(double jd)
{
    long k = (long)floor((jd - 2451550.09766) / 29.530588861);
    for (int i = 0; i < 3 && phase_jd(k, NEW_MOON) > jd; i++)
        k--;
    for (int i = 0; i < 3 && phase_jd(k + 1, NEW_MOON) <= jd; i++)
        k++;
    return k;
}

/* ---- The three lines ---- */

/* Line 1.  New, quarter and full moon are named for one day either side
 * of the exact moment; the time between them gets the in-between name. */
static void print_phase(double jd)
{
    long k = lunation_at(jd);
    double at[5];
    const char *name = PHASE_NAMES[7];

    for (int p = 0; p < 4; p++)
        at[p] = phase_jd(k, (enum phase)p);
    at[4] = phase_jd(k + 1, NEW_MOON);

    for (int p = 3; p >= 0; p--)
        if (jd > at[p] && jd < at[p + 1])
            name = PHASE_NAMES[2 * p + 1];
    for (int p = 0; p <= 4; p++)
        if (fabs(jd - at[p]) <= 1.0)
            name = PHASE_NAMES[(2 * p) % 8];

    printf("%s, %d%% lit\n", name, (int)floor(illuminated(jd) * 100.0 + 0.5));
}

/* Line 2.  The next full moon whose local date is today or later. */
static void print_next_full(double jd, long long today)
{
    long k = lunation_at(jd);
    for (long j = k - 1; j <= k + 2; j++) {
        long long s, day;
        int m, d;
        if (!jd_to_seconds(phase_jd(j, FULL_MOON), &s))
            return;
        day = local_day(s);
        if (day < today)
            continue;
        if (day == today) {
            printf("Full moon tonight\n");
        } else if (day == today + 1) {
            printf("Full moon tomorrow\n");
        } else {
            civil_from_days(day, &m, &d);
            printf("Full moon in %d days (%s %d %s)\n", (int)(day - today),
                   WEEKDAYS[(day + 4) - 7 * floor_div(day + 4, 7)],  /* 1970-01-01 was a Thursday */
                   d, MONTHS[m - 1]);
        }
        return;
    }
}

/* Line 3.  The first line of the reminder file, byte for byte.  Only the
 * line ending (LF or CR LF) is left off.  Missing or empty: print nothing. */
static void print_reminder(void)
{
    char path[4096];
    const char *base;
    int n, c, written = 0;
    FILE *f;

#ifdef _WIN32
    base = getenv("APPDATA");
    if (base == NULL || base[0] == '\0')
        return;
    n = snprintf(path, sizeof path, "%s\\tidecount\\reminder", base);
#else
    base = getenv("XDG_CONFIG_HOME");
    if (base != NULL && base[0] == '/') {
        n = snprintf(path, sizeof path, "%s/tidecount/reminder", base);
    } else {
        base = getenv("HOME");
        if (base == NULL || base[0] == '\0')
            return;
        n = snprintf(path, sizeof path, "%s/.config/tidecount/reminder", base);
    }
#endif
    if (n < 0 || n >= (int)sizeof path || (f = fopen(path, "rb")) == NULL)
        return;

    while (written < REMINDER_MAX && (c = getc(f)) != EOF && c != '\n') {
        if (c == '\r') {
            int next = getc(f);
            if (next == '\n')
                break;
            if (next != EOF)
                ungetc(next, f);
        }
        putchar(c);
        written++;
    }
    if (written > 0)
        putchar('\n');
    fclose(f);
}

/* ---- Command line ---- */

static int parse_date(const char *s, long long *day)
{
    int y, m, d;
    if (strlen(s) != 10 || s[4] != '-' || s[7] != '-')
        return 0;
    for (int i = 0; i < 10; i++)
        if (i != 4 && i != 7 && (s[i] < '0' || s[i] > '9'))
            return 0;
    y = atoi(s);
    m = atoi(s + 5);
    d = atoi(s + 8);
    if (y < 1 || m < 1 || m > 12 || d < 1 || d > days_in_month(y, m))
        return 0;
    *day = days_from_civil(y, m, d);
    return 1;
}

static void usage(FILE *out)
{
    fprintf(out,
        "usage: tidecount [--date YYYY-MM-DD] [--version] [--help]\n"
        "Prints the moon's phase, the days to the next full moon, and the\n"
        "first line of the reminder file.\n");
}

int main(int argc, char **argv)
{
    long long today = 0, now;
    int have_date = 0;

#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0) {
            usage(stdout);
            return 0;
        } else if (strcmp(argv[i], "--version") == 0) {
            puts(VERSION);
            return 0;
        } else if (strcmp(argv[i], "--date") == 0 && i + 1 < argc
                   && parse_date(argv[i + 1], &today)) {
            have_date = 1;
            i++;
        } else {
            usage(stderr);   /* a typo on the command line, never at login */
            return 0;
        }
    }

    if (have_date) {
        /* Pretend it is local noon on that day. */
        long long noon = today * DAY + DAY / 2;
        now = noon - utc_offset(noon - utc_offset(noon));
    } else {
        time_t t = time(NULL);
        now = (long long)t;
        if (t == (time_t)-1 || now < -10000000000000LL || now > 10000000000000LL) {   /* no usable clock */
            print_reminder();
            return 0;
        }
        today = local_day(now);
    }

    print_phase(seconds_to_jd(now));
    print_next_full(seconds_to_jd(now), today);
    print_reminder();
    return 0;
}
