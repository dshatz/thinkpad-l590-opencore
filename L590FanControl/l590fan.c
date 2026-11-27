/*
 * l590fan - temperature-based fan control for a ThinkPad whose EC auto mode is broken.
 *
 * Talks to YogaSMC's user client (needs YogaSMC.kext + SSDT-ECRW-L590.aml so the
 * kext reports "EC Capability" = RW). Reads CPU temp from EC 0x78 and writes the
 * fan level (0-7) to EC 0x2F (HFSP).
 *
 * Do NOT run YogaSMCNC.app at the same time: YogaSMC only allows one client.
 *
 * Build:  clang -O2 -Wall -o l590fan l590fan.c -framework IOKit -framework CoreFoundation
 * Test:   sudo ./l590fan -v      (Ctrl-C to stop; fan goes to level 7 on exit)
 * Auto:   sudo ./l590fan -a      (hand fan back to EC auto mode and exit)
 */
#include <IOKit/IOKitLib.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum { kOpen = 0, kClose = 1, kReadEC = 2, kWriteEC = 3 };

#define EC_TEMP_CPU 0x78
#define EC_FAN_LVL  0x2F
#define EC_FAN_RPM  0x84
#define EC_FAN_AUTO 0x80  /* HFSP bit 7: EC automatic fan control */
#define FAILSAFE    7
#define POLL_SEC    1
#define SMOOTH      0.25  /* temperature smoothing per sample (~4 s time constant) */
#define DWELL_SEC   20    /* hold a level at least this long before stepping down */

/* Curve: level, temp to step up into it (C), temp to drop back below it (C). */
static const struct { int level, up, down; } curve[] = {
    {0,  0,  0},   /* fan off                */
    {1, 45, 40},
    {2, 50, 45},
    {3, 55, 50},
    {4, 60, 55},
    {5, 65, 60},
    {7, 70, 64},   /* max (level 6 skipped)  */
};
#define NSTEPS (int)(sizeof(curve) / sizeof(curve[0]))

static io_connect_t conn;
static volatile sig_atomic_t stop;
static int verbose;

static void on_signal(int s) { (void)s; stop = 1; }

static time_t now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec;
}

static int ec_read(uint64_t off, uint8_t *buf, size_t n) {
    size_t sz = n;
    kern_return_t kr = IOConnectCallMethod(conn, kReadEC, &off, 1, NULL, 0, NULL, NULL, buf, &sz);
    return (kr == KERN_SUCCESS && sz == n) ? 0 : -1;
}

static int ec_write(uint64_t off, uint8_t val) {
    return IOConnectCallMethod(conn, kWriteEC, &off, 1, &val, 1, NULL, NULL, NULL, NULL) == KERN_SUCCESS ? 0 : -1;
}

static int connect_yoga(void) {
    io_iterator_t it;
    if (IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceMatching("YogaVPC"), &it) != KERN_SUCCESS)
        return -1;
    io_service_t svc;
    int ok = -1;
    while ((svc = IOIteratorNext(it))) {
        if (IOServiceOpen(svc, mach_task_self(), 0, &conn) == KERN_SUCCESS) {
            if (IOConnectCallScalarMethod(conn, kOpen, NULL, 0, NULL, NULL) == KERN_SUCCESS) {
                ok = 0;
                IOObjectRelease(svc);
                break;
            }
            IOServiceClose(conn);
        }
        IOObjectRelease(svc);
    }
    IOObjectRelease(it);
    return ok;
}

int main(int argc, char **argv) {
    verbose = (argc > 1 && strcmp(argv[1], "-v") == 0);
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    /* Kext may load after launchd starts us: retry for ~60s. */
    for (int i = 0; connect_yoga() != 0; i++) {
        if (i >= 30) {
            fprintf(stderr, "l590fan: cannot open YogaSMC (kext missing, or YogaSMCNC.app running?)\n");
            return 1;
        }
        sleep(2);
    }

    /* -a: hand the fan back to the EC's automatic mode and exit. */
    if (argc > 1 && strcmp(argv[1], "-a") == 0) {
        int rc = ec_write(EC_FAN_LVL, EC_FAN_AUTO);
        if (rc != 0) fprintf(stderr, "l590fan: fan write failed\n");
        else printf("fan set to EC auto mode\n");
        IOConnectCallScalarMethod(conn, kClose, NULL, 0, NULL, NULL);
        IOServiceClose(conn);
        return rc ? 1 : 0;
    }

    int idx = NSTEPS - 1;   /* start at max, step down as temps allow */
    double avg = -1;        /* smoothed temperature, <0 = no sample yet */
    time_t last_change = now_sec(), last_override_log = 0;
    int overrides = 0, last_written = -1;
    while (!stop) {
        uint8_t t = 0, cur = 0xFF, rpm[2] = {0, 0};
        int level;
        time_t now = now_sec();
        if (ec_read(EC_TEMP_CPU, &t, 1) != 0 || t == 0 || t >= 0x80) {
            level = FAILSAFE;  /* bad/no reading: be safe */
            idx = NSTEPS - 1;
            avg = -1;
            last_change = now;
            fprintf(stderr, "l590fan: temp read failed (0x%02x), forcing level %d\n", t, FAILSAFE);
        } else {
            /* Smooth out sensor jitter so the level doesn't flip on 1-degree blips. */
            avg = avg < 0 ? t : avg + SMOOTH * (t - avg);
            int prev = idx;
            /* Step up immediately (as many levels as needed)... */
            while (idx < NSTEPS - 1 && avg >= curve[idx + 1].up) idx++;
            /* ...but step down only one level at a time, after holding for DWELL_SEC. */
            if (idx == prev && idx > 0 && avg < curve[idx].down && now - last_change >= DWELL_SEC)
                idx--;
            if (idx != prev) {
                last_change = now;
                fprintf(stderr, "l590fan: cpu %.0f C -> level %d\n", avg, curve[idx].level);
            }
            level = curve[idx].level;
        }
        /* Write only when the EC's value differs: rewriting the same level every
         * cycle makes some ECs restart their fan ramp (audible pulsing). Reading it
         * back still catches the EC resetting it, e.g. after sleep/wake. */
        int read_ok = ec_read(EC_FAN_LVL, &cur, 1) == 0;
        if (read_ok && last_written >= 0 && cur != last_written)
            overrides++;  /* someone else (the EC) changed it since our last write */
        if (read_ok && cur == level)
            last_written = level;  /* already correct: track it for override detection */
        else {
            if (ec_write(EC_FAN_LVL, (uint8_t)level) != 0)
                fprintf(stderr, "l590fan: fan write failed\n");
            else
                last_written = level;
        }
        if (overrides && now - last_override_log >= 60) {
            fprintf(stderr, "l590fan: EC changed the fan level behind our back %d time(s) in the last minute\n", overrides);
            overrides = 0;
            last_override_log = now;
        }
        if (verbose) {
            ec_read(EC_FAN_RPM, rpm, 2);
            printf("cpu %3d C (avg %4.1f)  level %d  ec 0x%02x  fan %4d rpm\n",
                   t, avg, level, cur, rpm[0] | rpm[1] << 8);
            fflush(stdout);
        }
        sleep(POLL_SEC);
    }

    ec_write(EC_FAN_LVL, FAILSAFE);  /* never leave the fan off when we exit */
    IOConnectCallScalarMethod(conn, kClose, NULL, 0, NULL, NULL);
    IOServiceClose(conn);
    return 0;
}
