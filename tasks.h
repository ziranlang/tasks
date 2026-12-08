#ifndef ZIRAN_TASKS_H
#define ZIRAN_TASKS_H

#include "zx/runtime.h"

/* Callbacks run only for explicitly requested ZX applications. open_image
 * returns a caller-owned read-only descriptor. execute runs in a forked child
 * and returns its exit status; the process host owns the descriptor. */
typedef struct {
  void *context;
  int (*open_image)(void *context, const char *path);
  int (*execute)(void *context, int image_fd, const char *path, char *const *arguments,
                 size_t count);
} ZxTaskConfig;

typedef struct ZxTasks ZxTasks;

/* Prepare and call this provider only in a single-threaded POSIX host.
 * The runtime owns this context until zx_dispose; disposal reaps all its
 * children. Only tasks created by this context can be stopped or waited for. */
ZxTasks *zx_tasks_prepare(ZxRuntime *runtime, const ZxTaskConfig *config);

#endif
