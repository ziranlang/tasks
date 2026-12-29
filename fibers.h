#ifndef ZIRAN_TASKS_FIBERS_H
#define ZIRAN_TASKS_FIBERS_H
#include <__clock_host.h>

/* Slot zero is the original execution. Only it resumes workers, so a worker
 * can park indefinitely without tying up another worker's call stack. */
#define ZTASK_SLOTS 65

struct ztask_slot {
  int id, finished, detached, joining, saved_errno;
  void *(*run)(void *);
  void *argument, *result;
  void (*cleanup)(void);
  const void *waiting;
  const struct timespec *deadline;
  clockid_t clock;
  int status;
};
/* The names mark library state, which a package file keeps for itself. */
struct ztask_slot __ztask_pool[ZTASK_SLOTS];
int __ztask_current, __ztask_serial, __ztask_live;
zx_value __ztask_fibers;

static inline void ztask_notify(const void *key, int all) {
  for (int i = 0; i < ZTASK_SLOTS; ++i) {
    if (__ztask_pool[i].waiting == key) {
      __ztask_pool[i].waiting = NULL;
      if (!all) {
        break;
      }
    }
  }
}

static inline zx_value ztask_entry(zx_value input) {
  (void)input;
  struct ztask_slot *s = &__ztask_pool[__ztask_current];
  s->result = s->run(s->argument);
  if (s->cleanup) {
    s->cleanup();
  }
  return zxv_undefined();
}

static inline int ztask_start(void *(*run)(void *), void *arg, int detached,
                              void (*cleanup)(void)) {
  for (int i = 1; i < ZTASK_SLOTS; i++) {
    struct ztask_slot *s = &__ztask_pool[i];
    if (s->id) {
      continue;
    }
    if (!__ztask_serial) {
      __ztask_fibers = zxv_array();
    }
    if (__ztask_serial == 2147483647) {
      return 0;
    }
    zxv_set(__ztask_fibers, zxv_number(i), zxv_fiber_new(zxv_callback(ztask_entry)));
    s->id = ++__ztask_serial;
    s->run = run;
    s->argument = arg;
    s->cleanup = cleanup;
    s->detached = detached;
    s->finished = s->joining = s->saved_errno = 0;
    __ztask_live++;
    return s->id;
  }
  return 0;
}

static inline void ztask_resume(int i) {
  struct ztask_slot *s = &__ztask_pool[i];
  int saved = errno;
  errno = s->saved_errno;
  __ztask_current = i;
  zx_value key = zxv_number(i);
  zx_value pair = zxv_fiber_resume(zxv_get(__ztask_fibers, key), zxv_undefined());
  __ztask_current = 0;
  s->saved_errno = errno;
  errno = saved;
  int outcome = (int)zxv_as_number(zxv_get(pair, zxv_number(0)));
  if (outcome == 2) {
    zxv_throw(zxv_get(pair, zxv_number(1)));
  }
  if (outcome == 1) {
    zxv_set(__ztask_fibers, key, zxv_undefined());
    s->finished = 1;
    __ztask_live--;
    ztask_notify(s, 1);
    if (s->detached) {
      s->id = 0;
    }
  }
}

/* Check absolute deadlines on their own clock. Sleep only when every
 * execution is parked, bounded by the earliest outstanding timer. */
static inline int ztask_park(const void *key, clockid_t clock,
                             const struct timespec *deadline) {
  struct ztask_slot *self = &__ztask_pool[__ztask_current];
  self->waiting = key;
  self->clock = clock;
  self->deadline = deadline;
  self->status = 0;
  if (__ztask_current) {
    zxv_fiber_yield(zxv_undefined());
  } else {
    do {
      int progress = 0;
      long nap = 10000000;
      for (int i = 0; i < ZTASK_SLOTS; ++i) {
        struct ztask_slot *s = &__ztask_pool[i];
        if (i && (!s->id || s->finished)) {
          continue;
        }
        if (s->waiting && s->deadline) {
          struct timespec now;
          if (clock_gettime(s->clock, &now)) {
            s->status = errno;
            s->waiting = NULL;
          } else if (s->deadline->tv_sec <= now.tv_sec + 1) {
            long left = s->deadline->tv_sec < now.tv_sec
                            ? 0
                            : (s->deadline->tv_sec - now.tv_sec) * 1000000000L +
                                  s->deadline->tv_nsec - now.tv_nsec;
            if (left <= 0) {
              s->status = ETIMEDOUT;
              s->waiting = NULL;
            } else if (left < nap) {
              nap = left;
            }
          }
        }
        if (i && !s->waiting) {
          ztask_resume(i);
          progress = 1;
        }
      }
      if (!progress && self->waiting) {
        struct timespec delay = {0, nap};
        __c_host_sleep(CLOCK_MONOTONIC, 0, &delay, NULL);
      }
    } while (self->waiting);
  }
  self->deadline = NULL;
  return self->status;
}

/* Providers without a wake callback are sampled nonblocking. Park the caller
 * between probes so other fibers run and an idle image sleeps. A finite
 * budget is measured from the original start, never restarted on resumption. */
static inline int ztask_io_pause(const struct timespec *start,
                                 const struct timespec *budget) {
  struct timespec next;
  if (clock_gettime(CLOCK_MONOTONIC, &next)) {
    return -1;
  }
  long ns = 2000000;
  if (budget) {
    time_t elapsed = next.tv_sec - start->tv_sec;
    long fraction = next.tv_nsec - start->tv_nsec;
    if (fraction < 0) {
      --elapsed;
      fraction += 1000000000;
    }
    time_t seconds = budget->tv_sec - elapsed;
    if (seconds < 0 || (!seconds && budget->tv_nsec <= fraction)) {
      return 0;
    }
    if (seconds <= 1) {
      long left = seconds * 1000000000L + budget->tv_nsec - fraction;
      if (left < ns) {
        ns = left;
      }
    }
  }
  next.tv_nsec += ns;
  if (next.tv_nsec >= 1000000000) {
    next.tv_nsec -= 1000000000;
    next.tv_sec++;
  }
  int error = ztask_park(&next, CLOCK_MONOTONIC, &next);
  if (error && error != ETIMEDOUT) {
    errno = error;
    return -1;
  }
  return 1;
}
#endif
