#define _POSIX_C_SOURCE 200809L
#include "tasks.h"
#include "services.h"
#include "../json/host.h"
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum { TASK_LIMIT = 64, ARGUMENT_LIMIT = 128, ARGUMENT_BYTES = 65536 };

typedef struct {
  int id;
  pid_t pid;
  char *path;
  int exited;
  int status;
} Task;

struct ZxTasks {
  ZxTaskConfig config;
  Task tasks[TASK_LIMIT];
  int next_id;
};

static ZxValue field(ZxRuntime *runtime, ZxValue value, const char *name) {
  return zx_get(runtime, value, zx_utf8(runtime, name));
}

static ZxValue object(ZxRuntime *runtime, size_t count, const char **names,
                      ZxValue *values) {
  ZxValue keys[8];
  for (size_t i = 0; i < count; i++) {
    keys[i] = zx_utf8(runtime, names[i]);
  }
  return zx_object(runtime, keys, values, count);
}

static ZxValue error(ZxRuntime *runtime, const char *code, const char *message) {
  const char *names[] = {"ok", "error", "message"};
  ZxValue values[] = {zx_boolean(0), zx_utf8(runtime, code), zx_utf8(runtime, message)};
  return object(runtime, 3, names, values);
}

static char *text(ZxRuntime *runtime, ZxValue value, size_t maximum, size_t *size) {
  if (value.type != ZX_STRING || value.heap->length > maximum) {
    return NULL;
  }
  for (size_t i = 0; i < value.heap->length; i++) {
    uint16_t unit = value.heap->text[i];
    if (unit >= 0xd800 && unit <= 0xdfff) {
      if (unit >= 0xdc00 || ++i == value.heap->length || value.heap->text[i] < 0xdc00 ||
          value.heap->text[i] > 0xdfff) {
        return NULL;
      }
    }
  }
  char *bytes = zx_to_utf8_bytes(runtime, value, size);
  if (*size > maximum || memchr(bytes, 0, *size)) {
    free(bytes);
    return NULL;
  }
  return bytes;
}

static int exit_status(int status) {
  if (WIFEXITED(status)) {
    return WEXITSTATUS(status);
  }
  return WIFSIGNALED(status) ? 128 + WTERMSIG(status) : 255;
}

static void observe(Task *task, int block) {
  if (!task->id || task->exited) {
    return;
  }
  int status;
  pid_t result;
  do {
    result = waitpid(task->pid, &status, block ? 0 : WNOHANG);
  } while (result < 0 && errno == EINTR);
  if (result == task->pid) {
    task->exited = 1;
    task->status = exit_status(status);
  } else if (result < 0 && errno == ECHILD) {
    task->exited = 1;
    task->status = 255;
  }
}

static void terminate(Task *task) {
  observe(task, 0);
  if (task->exited) {
    return;
  }
  kill(task->pid, SIGTERM);
  const struct timespec pause = {.tv_nsec = 10000000};
  for (int i = 0; i < 50 && !task->exited; i++) {
    nanosleep(&pause, NULL);
    observe(task, 0);
  }
  if (!task->exited) {
    kill(task->pid, SIGKILL);
    observe(task, 1);
  }
}

static ZxValue describe(ZxRuntime *runtime, const Task *task) {
  const char *names[] = {"id", "pid", "path", "state", "status"};
  ZxValue values[] = {
      zx_number(task->id), zx_number(task->pid), zx_utf8(runtime, task->path),
      zx_utf8(runtime, task->exited ? "exited" : "running"), zx_number(task->status)};
  return object(runtime, 5, names, values);
}

static Task *available(ZxTasks *host) {
  Task *oldest = NULL;
  for (int i = 0; i < TASK_LIMIT; i++) {
    Task *task = &host->tasks[i];
    observe(task, 0);
    if (!task->id) {
      return task;
    }
    if (task->exited && (!oldest || task->id < oldest->id)) {
      oldest = task;
    }
  }
  return oldest;
}

static ZxValue spawn(ZxRuntime *runtime, ZxTasks *host, ZxValue request) {
  size_t path_size;
  char *path = text(runtime, field(runtime, request, "path"), 4096, &path_size);
  if (!path || !path_size) {
    free(path);
    return error(runtime, "invalid", "Expected a nonempty application path");
  }
  ZxValue arguments = field(runtime, request, "args");
  ZxValue background = field(runtime, request, "background");
  if (arguments.type != ZX_ARRAY || arguments.heap->length > ARGUMENT_LIMIT ||
      background.type != ZX_BOOLEAN) {
    free(path);
    return error(runtime, "invalid", "Expected bounded arguments and background flag");
  }
  char *copies[ARGUMENT_LIMIT] = {0};
  size_t count = arguments.heap->length;
  size_t total = 0;
  for (size_t i = 0; i < count; i++) {
    size_t size;
    copies[i] = text(runtime, arguments.heap->items[i], ARGUMENT_BYTES, &size);
    if (!copies[i] || size > ARGUMENT_BYTES - total) {
      for (size_t j = 0; j <= i; j++) {
        free(copies[j]);
      }
      free(path);
      return error(runtime, "limit", "Task arguments must fit in 64 KiB without NUL");
    }
    total += size;
  }
  Task *task = available(host);
  int image = -1;
  ZxValue result;
  if (!task || host->next_id == INT_MAX) {
    result = error(runtime, "limit", "Managed task capacity reached");
  } else if ((image = host->config.open_image(host->config.context, path)) < 0) {
    result =
        error(runtime, "not_found", "Cannot open that application in this namespace");
  } else {
    fflush(NULL);
    pid_t parent = getpid();
    pid_t pid = fork();
    if (pid == 0) {
      signal(SIGINT, SIG_DFL);
      signal(SIGTERM, SIG_DFL);
#ifdef __linux__
      if (prctl(PR_SET_PDEATHSIG, SIGTERM) || getppid() != parent) {
        _exit(125);
      }
#else
      (void)parent;
#endif
      int status =
          host->config.execute(host->config.context, image, path, copies, count);
      close(image);
      fflush(NULL);
      _exit(status >= 0 && status <= 255 ? status : 125);
    }
    if (pid < 0) {
      result = error(runtime, "system", strerror(errno));
    } else {
      free(task->path);
      *task = (Task){.id = ++host->next_id, .pid = pid, .path = path};
      path = NULL;
      observe(task, !zx_truth(background));
      const char *names[] = {"ok", "id", "pid", "status"};
      ZxValue values[] = {zx_boolean(1), zx_number(task->id), zx_number(pid),
                          zx_number(task->status)};
      result = object(runtime, 4, names, values);
    }
  }
  if (image >= 0) {
    close(image);
  }
  for (size_t i = 0; i < count; i++) {
    free(copies[i]);
  }
  free(path);
  return result;
}

static ZxValue dispatch(ZxRuntime *runtime, ZxTasks *host, ZxValue request) {
  if (request.type != ZX_OBJECT) {
    return error(runtime, "invalid", "Expected a task request object");
  }
  size_t size;
  char *operation = text(runtime, field(runtime, request, "op"), 16, &size);
  if (!operation) {
    return error(runtime, "invalid", "Expected a task operation");
  }
  ZxValue result;
  if (!strcmp(operation, "spawn")) {
    result = spawn(runtime, host, request);
  } else if (!strcmp(operation, "list")) {
    ZxValue tasks[TASK_LIMIT];
    size_t count = 0;
    for (int i = 0; i < TASK_LIMIT; i++) {
      Task *task = &host->tasks[i];
      if (task->id) {
        observe(task, 0);
        tasks[count++] = describe(runtime, task);
      }
    }
    const char *names[] = {"ok", "tasks"};
    ZxValue values[] = {zx_boolean(1), zx_array(runtime, tasks, count)};
    result = object(runtime, 2, names, values);
  } else if (!strcmp(operation, "wait") || !strcmp(operation, "stop")) {
    ZxValue id = field(runtime, request, "id");
    Task *found = NULL;
    if (id.type == ZX_NUMBER && isfinite(id.number) && id.number >= 1 &&
        id.number <= INT_MAX && floor(id.number) == id.number) {
      for (int i = 0; i < TASK_LIMIT; i++) {
        if (host->tasks[i].id == (int)id.number) {
          found = &host->tasks[i];
          break;
        }
      }
    }
    if (!found) {
      result = error(runtime, "not_found", "Unknown managed task ID");
    } else {
      if (!strcmp(operation, "stop")) {
        terminate(found);
      } else {
        observe(found, 1);
      }
      const char *names[] = {"ok", "id", "status"};
      ZxValue values[] = {zx_boolean(1), zx_number(found->id),
                          zx_number(found->status)};
      result = object(runtime, 3, names, values);
    }
  } else {
    result = error(runtime, "invalid", "Unknown task operation");
  }
  free(operation);
  return result;
}

/* Replies are raw JSON data. A value with no RFC 8259 form is a defect in
 * this provider: fail with its name instead of dropping it. */
static ZxValue tasks_wire(ZxRuntime *r, ZxValue data) {
  ZiranJsonHostResult written = ziran_json_host_write(r, data);
  if (written.error) {
    zx_error("tasks JSON data: %s", written.error);
  }
  return written.value;
}

static ZxValue call(ZxRuntime *runtime, void *state, ZxValue request) {
  if (request.type != ZX_STRING || request.heap->length > 131072) {
    return tasks_wire(runtime, error(runtime, "limit", "Task request is too large"));
  }
  ZxValue decoded = ziran_json_host_read(runtime, request).value;
  return tasks_wire(runtime, dispatch(runtime, state, decoded));
}

static void dispose(void *state) {
  ZxTasks *host = state;
  for (int i = 0; i < TASK_LIMIT; i++) {
    Task *task = &host->tasks[i];
    if (task->id) {
      terminate(task);
      free(task->path);
    }
  }
  free(host);
}

ZxTasks *zx_tasks_prepare(ZxRuntime *runtime, const ZxTaskConfig *config) {
  if (!config || !config->open_image || !config->execute) {
    return NULL;
  }
  ZxTasks *host = calloc(1, sizeof *host);
  if (!host) {
    return NULL;
  }
  host->config = *config;
  zx_register_service(runtime, "tasks", call, host, dispose);
  return host;
}
