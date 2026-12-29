# Managed tasks

The portable C99 client imports as `ziran/tasks`. The POSIX service manages
child processes that run compiled ZX images. The embedding supplies an image
resolver and execution callback through `zx_tasks_prepare`. The package
declares `tasks` as an external service so an app can also supply its provider
under `[services]` in `ziran.toml`. Calls return
`error: "unavailable"` on hosts without the service, including browsers.

## Embedding

Link `posix.c`, the Ziran runtime and `ziran/host` service registry. Supply a
`ZxTaskConfig` with `open_image`, which returns an owned read-only descriptor,
and `execute`, which runs the selected compiled image in the child and returns an
exit status from 0 through 255. The provider closes the descriptor. The resolver
owns path and filesystem policy; Taiji uses the rooted namespace module.

Prepare and invoke this provider from a single-threaded host. The execution
callback runs after `fork`, so a multithreaded embedding needs a different
process-launch backend. No automatic provider is installed: the host must
supply these explicit callbacks. A future native backend can implement the
same service contract without POSIX processes.

The runtime owns the returned provider until `zx_dispose`. Disposal terminates
and reaps its children; Linux also requests termination when the parent dies.
The embedding must not independently reap these child PIDs. This module is the
sole lifecycle owner of tasks that it creates.

## Service protocol

The `tasks` service exchanges JSON strings. Every response includes `ok`.
Failure responses include `error` and `message`.

| Operation | Request fields | Success fields |
| --- | --- | --- |
| `spawn` | `path`, `args` string array, `background` boolean | `id`, `pid`, `status` |
| `list` | none | `tasks`: `id`, `pid`, `path`, `state`, `status` per task |
| `wait` | `id` | `id`, `status` |
| `stop` | `id` | `id`, `status` |

Task IDs belong to one provider instance and increase monotonically. Foreground
spawn returns the actual exit status. Background spawn returns immediately;
its initial status is zero while running. `list` reports `running` or `exited`.
A signal exit is `128 + signal`. `stop` sends SIGTERM, waits up to roughly half
a second, then uses SIGKILL if necessary. Only an owned task ID can be stopped.

There are at most 64 active tasks or retained records. Once the table is full,
a new spawn reuses the oldest exited record. Old IDs may therefore become
unknown. Requests are bounded to 131072 UTF-16 code units, paths to 4096 UTF-8
bytes, arguments to 128 strings and 65536 total UTF-8 bytes. Paths and arguments
reject NUL and unpaired surrogates. The embedding may impose stricter limits.

## Security scope

The process boundary and argument checks do not establish a complete security
sandbox. Children inherit host-user authority and process descriptors; there
are no per-task CPU, memory or instruction quotas. The resolver and execution
callback are trusted embedding code. Source audit findings belong in
[audit/](audit/), separate from tests and performance measurements.

## Shared-memory workers

`fibers.h` schedules up to 64 guest workers on the ZX image's owning executor.
Each worker has a ZX fiber stack, a completion result and an optional exit hook.
The scheduler keeps suspended fibers rooted until they finish. A joinable slot
remains allocated until collected. Detached slots are released on return.
Wait keys identify objects in guest memory. Notification wakes one or all current
waiters and never stores a permit. The scheduler checks absolute deadlines and
sleeps on the clock provider when all executions are parked.

The C99 pthread adapter uses these operations because the POSIX task service
runs separate images and the host executor cannot enter one ZX heap concurrently.
Workers make progress at cooperative scheduling points, including joins,
condition waits, contended mutexes, clock sleeps, `poll`, `waitpid` and `sched_yield`.
For providers without wake callbacks, `ztask_io_pause` parks each waiter for
up to 2 ms between nonblocking probes, respecting its original timeout. CPU loops
without scheduling points and blocking host calls can delay all other workers.
The scheduler uses existing ZX fiber and clock bindings and adds no host library.
See `src/compiler/frontends/c99/tests/pthread_workers.c` in the SDK.
