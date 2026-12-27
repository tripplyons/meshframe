// Threads for src/h264, which share the memory of its frames. Blood's own tasks may not touch memory that
// others write. Only the threads and what they do next are here; the work itself is in src/h264/rows.blood.
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach/mach.h>
#include <mach/mach_host.h>
#include <mach/processor_info.h>
#include <pthread/qos.h>
#include <sys/resource.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#endif
// Not as assembly, since Blood remembers no test results of a package that has some.
#ifdef __aarch64__
#define PAUSE() __builtin_arm_isb(15)
#else
#define PAUSE() __builtin_ia32_pause()
#endif

// In src/h264/rows.blood: does one piece of the job at an address. Returns 0 when it is done, and else
// goes on where it stopped when called again, after what it gave to `mf_cores_park` has come true.
uint64_t mf_h264_work(uint64_t job, uint64_t index);

enum { JOBS = 256, THREADS = 256, PARKED = 192 };

typedef struct {
    uint64_t at, count, next, left;
} Job;

typedef struct {
    Job *job;
    uint64_t index, age, at;
    int64_t need;
} Piece;

typedef struct {
    pthread_mutex_t lock;
    pthread_cond_t more, done;
    Job jobs[2][JOBS]; // Rings of jobs, the urgent ones first.
    uint64_t first[2], end[2], taken;
    Piece parked[PARKED + THREADS]; // Pieces that wait for others, the oldest first.
    int waiting, asleep, threads, stop;
    pthread_t thread[THREADS];
} Cores;

static _Thread_local uint64_t park_at;
static _Thread_local int64_t park_need;
static _Thread_local Cores *mine;

static int64_t count_at(uint64_t at) { return atomic_load_explicit((_Atomic int64_t *)(uintptr_t)at, memory_order_acquire); }

// Behind each count is the least that a parked piece needs it to be, or 0. Whoever raises the count that far
// wakes a thread. One side writes the count and then reads this, and the other the reverse, so one of them
// sees that the piece can go on.
static _Atomic int64_t *wanted_at(uint64_t at) { return (_Atomic int64_t *)(uintptr_t)(at + 8); }

// Puts a piece that has to wait where its age belongs. The lock must be held.
static void park(Cores *c, Piece p) {
    int i = c->waiting++;
    for (; i > 0 && c->parked[i - 1].age > p.age; --i) c->parked[i] = c->parked[i - 1];
    c->parked[i] = p;
    int64_t least = atomic_load(wanted_at(p.at));
    if (!least || p.need < least) atomic_store(wanted_at(p.at), p.need);
}

// Wakes a thread for each parked piece that can go on now that the count at `at` is `done`.
static void unpark(Cores *c, uint64_t at, int64_t done) {
    int free = 0;
    int64_t least = 0;
    pthread_mutex_lock(&c->lock);
    for (int i = 0; i < c->waiting; ++i) {
        if (c->parked[i].at != at) continue;
        int64_t need = c->parked[i].need;
        if (need <= done) ++free;
        else if (!least || need < least) least = need;
    }
    atomic_store(wanted_at(at), least);
    for (; free > 0 && c->asleep > 0; --free) pthread_cond_signal(&c->more);
    pthread_mutex_unlock(&c->lock);
}

// Finds what to do next: an urgent piece, the oldest one that can go on, or the next new one.
static int choose(Cores *c, Piece *out) {
    for (int k = 0; k < 2; ++k) {
        if (k == 1) {
            for (int i = 0; i < c->waiting; ++i) {
                if (count_at(c->parked[i].at) < c->parked[i].need) continue;
                *out = c->parked[i];
                memmove(&c->parked[i], &c->parked[i + 1], (size_t)(--c->waiting - i) * sizeof(Piece));
                return 1;
            }
            if (c->waiting >= PARKED) return 0;
        }
        for (uint64_t i = c->first[k]; i < c->end[k]; ++i) {
            Job *j = &c->jobs[k][i % JOBS];
            if (j->next == j->count) continue;
            *out = (Piece){j, j->next++, c->taken++, 0, 0};
            return 1;
        }
    }
    return 0;
}

static void *serve(void *context) {
    Cores *c = context;
    mine = c;
    pthread_mutex_lock(&c->lock);
    for (;;) {
        Piece p;
        if (!choose(c, &p)) {
            if (c->stop) break;
            ++c->asleep;
            pthread_cond_wait(&c->more, &c->lock);
            --c->asleep;
            continue;
        }
        pthread_mutex_unlock(&c->lock);
        uint64_t more = mf_h264_work(p.job->at, p.index);
        pthread_mutex_lock(&c->lock);
        if (more) {
            p.at = park_at;
            p.need = park_need;
            park(c, p);
        } else if (--p.job->left == 0) {
            for (int k = 0; k < 2; ++k)
                while (c->first[k] < c->end[k] && !c->jobs[k][c->first[k] % JOBS].left) ++c->first[k];
            pthread_cond_broadcast(&c->done);
        }
    }
    pthread_mutex_unlock(&c->lock);
    return NULL;
}

void mf_cores_close(uint64_t cores) {
    Cores *c = (Cores *)(uintptr_t)cores;
    pthread_mutex_lock(&c->lock);
    c->stop = 1;
    pthread_cond_broadcast(&c->more);
    pthread_mutex_unlock(&c->lock);
    for (int i = 0; i < c->threads; ++i) pthread_join(c->thread[i], NULL);
    pthread_cond_destroy(&c->more);
    pthread_cond_destroy(&c->done);
    pthread_mutex_destroy(&c->lock);
    free(c);
}

// Starts a thread for each core. Returns 0 when none can be had.
uint64_t mf_cores_open(void) {
    Cores *c = calloc(1, sizeof *c);
    if (!c) return 0;
    pthread_mutex_init(&c->lock, NULL);
    pthread_cond_init(&c->more, NULL);
    pthread_cond_init(&c->done, NULL);
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    if (n < 1) n = 1;
    if (n > THREADS) n = THREADS;
    pthread_attr_t how;
    pthread_attr_init(&how);
    pthread_attr_setstacksize(&how, 1 << 20);
#ifdef __APPLE__
    pthread_attr_set_qos_class_np(&how, QOS_CLASS_USER_INITIATED, 0);
#endif
    while (c->threads < n && !pthread_create(&c->thread[c->threads], &how, serve, c)) ++c->threads;
    pthread_attr_destroy(&how);
    if (!c->threads) {
        mf_cores_close((uint64_t)(uintptr_t)c);
        return 0;
    }
    return (uint64_t)(uintptr_t)c;
}

// Adds a job of `count` pieces. Returns its number.
uint64_t mf_cores_queue(uint64_t cores, uint64_t at, uint64_t count, int64_t urgent) {
    Cores *c = (Cores *)(uintptr_t)cores;
    int k = urgent ? 0 : 1;
    pthread_mutex_lock(&c->lock);
    while (c->end[k] - c->first[k] == JOBS) pthread_cond_wait(&c->done, &c->lock);
    uint64_t number = c->end[k]++;
    c->jobs[k][number % JOBS] = (Job){at, count, 0, count};
    pthread_cond_broadcast(&c->more);
    pthread_mutex_unlock(&c->lock);
    return number * 2 + (uint64_t)k;
}

// Waits until a job is done.
void mf_cores_finish(uint64_t cores, uint64_t number) {
    Cores *c = (Cores *)(uintptr_t)cores;
    int k = number & 1;
    number /= 2;
    pthread_mutex_lock(&c->lock);
    while (number >= c->first[k] && c->jobs[k][number % JOBS].left) pthread_cond_wait(&c->done, &c->lock);
    pthread_mutex_unlock(&c->lock);
}

// Says how far something has come whose count is at `at`. The 8 bytes after it are for `wanted_at`.
void mf_cores_reach(uint64_t at, int64_t done) {
    atomic_store((_Atomic int64_t *)(uintptr_t)at, done);
    int64_t need = atomic_load(wanted_at(at));
    if (need && need <= done) unpark(mine, at, done);
}

// The count at `at`, after a moment for it to come to `need`.
int64_t mf_cores_seen(uint64_t at, int64_t need) {
    int64_t done;
    for (int tries = 0; (done = count_at(at)) < need && tries < 100; ++tries) PAUSE();
    return done;
}

// Says that the piece which this thread works on can go on when the count at `at` is `need`.
void mf_cores_park(uint64_t at, int64_t need) {
    park_at = at;
    park_need = need;
}

void mf_cores_copy_in(uint64_t to, const uint8_t *from, uint64_t n) { memcpy((void *)(uintptr_t)to, from, n); }

void mf_cores_copy_out(uint8_t *to, uint64_t from, uint64_t n) { memcpy(to, (const void *)(uintptr_t)from, n); }

#ifdef __APPLE__
// Seconds that all cores together were busy so far, without those of this program.
static double others_busy(void) {
    // The sum that host_statistics gives is often some 100 ms old.
    natural_t cores;
    processor_info_array_t info;
    mach_msg_type_number_t count;
    mach_port_t host = mach_host_self();
    kern_return_t rc = host_processor_info(host, PROCESSOR_CPU_LOAD_INFO, &cores, &info, &count);
    mach_port_deallocate(mach_task_self(), host);
    if (rc != KERN_SUCCESS) return 0;
    double ticks = 0;
    const processor_cpu_load_info_t load = (processor_cpu_load_info_t)info;
    for (natural_t i = 0; i < cores; ++i) ticks += (double)load[i].cpu_ticks[CPU_STATE_USER] + load[i].cpu_ticks[CPU_STATE_SYSTEM] + load[i].cpu_ticks[CPU_STATE_NICE];
    vm_deallocate(mach_task_self(), (vm_address_t)info, count * sizeof *info);
    struct rusage own;
    getrusage(RUSAGE_SELF, &own);
    return ticks / sysconf(_SC_CLK_TCK) - (double)(own.ru_utime.tv_sec + own.ru_stime.tv_sec) - (own.ru_utime.tv_usec + own.ru_stime.tv_usec) / 1e6;
}

static int cores_of(const char *name) {
    int n = 0;
    size_t size = sizeof n;
    return sysctlbyname(name, &n, &size, NULL, 0) ? 0 : n;
}

static double now(void) {
    struct timeval t;
    gettimeofday(&t, NULL);
    return (double)t.tv_sec + t.tv_usec / 1e6;
}

// When and what was last looked at.
static double looked, seen_busy;
#endif

// Remembers how busy the cores were until now, for `mf_cores_free`. A program that starts calls it, so that there
// is nothing to wait for later. Not a constructor, since Blood remembers no test results of a package that has one.
void mf_cores_look(void) {
#ifdef __APPLE__
    looked = now();
    seen_busy = others_busy();
#endif
}

// How many cores other programs leave free, in tenths of a fast one. A slow core does about 0.4 of the work
// of a fast one. Takes 20 ms when the last look was long ago. Not for more than one thread at a time.
int64_t mf_cores_free(void) {
#ifdef __APPLE__
    int fast = cores_of("hw.perflevel0.logicalcpu"), slow = cores_of("hw.perflevel1.logicalcpu");
    if (!fast) fast = (int)sysconf(_SC_NPROCESSORS_ONLN);
    double past = now() - looked;
    if (past < 0.015 || past > 1) {
        mf_cores_look();
        usleep(20000);
    }
    double from = looked, before = seen_busy;
    mf_cores_look();
    double busy = (seen_busy - before) / (looked - from);
    double left = fast + 0.4 * slow - (busy > 0 ? busy : 0);
    return left > 0 ? (int64_t)(left * 10) : 0;
#else
    return sysconf(_SC_NPROCESSORS_ONLN) * 10;
#endif
}
