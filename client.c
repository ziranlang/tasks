#include "zx/json.h"

static ZxValue request(ZxRuntime *r, ZxValue transport, ZxValue body) {
  ZxValue wire = zx_json_stringify(r, body);
  ZxValue reply = zx_call(r, transport, &wire, 1);
  if (reply.type == ZX_VOID) {
    ZxValue keys[] = {zx_utf8(r, "ok"), zx_utf8(r, "error"), zx_utf8(r, "message")};
    ZxValue values[] = {zx_boolean(0), zx_utf8(r, "unavailable"),
                        zx_utf8(r, "Task host is unavailable")};
    return zx_object(r, keys, values, 3);
  }
  return zx_json_parse(r, reply, 0);
}

static ZxValue spawn_task(ZxRuntime *r, ZxValue self, const ZxValue *args,
                          size_t count) {
  (void)self;
  if (count != 4) {
    return zx_void();
  }
  ZxValue keys[] = {zx_utf8(r, "op"), zx_utf8(r, "path"), zx_utf8(r, "args"),
                    zx_utf8(r, "background")};
  ZxValue values[] = {zx_utf8(r, "spawn"), zx_lua_text(r, args[1]), args[2], args[3]};
  return request(r, args[0], zx_object(r, keys, values, 4));
}

static ZxValue list_tasks(ZxRuntime *r, ZxValue self, const ZxValue *args,
                          size_t count) {
  (void)self;
  if (count != 1) {
    return zx_void();
  }
  ZxValue key = zx_utf8(r, "op");
  ZxValue value = zx_utf8(r, "list");
  return request(r, args[0], zx_object(r, &key, &value, 1));
}

static ZxValue request_task(ZxRuntime *r, const ZxValue *args, size_t count,
                            const char *op) {
  if (count != 2) {
    return zx_void();
  }
  ZxValue keys[] = {zx_utf8(r, "op"), zx_utf8(r, "id")};
  ZxValue values[] = {zx_utf8(r, op), args[1]};
  return request(r, args[0], zx_object(r, keys, values, 2));
}

static ZxValue wait_task(ZxRuntime *r, ZxValue self, const ZxValue *args,
                         size_t count) {
  (void)self;
  return request_task(r, args, count, "wait");
}

static ZxValue stop_task(ZxRuntime *r, ZxValue self, const ZxValue *args,
                         size_t count) {
  (void)self;
  return request_task(r, args, count, "stop");
}

void zx_tasks_register(ZxRuntime *r, void *platform) {
  (void)platform;
  zx_register_native(r, "tasks.spawn", spawn_task);
  zx_register_native(r, "tasks.list", list_tasks);
  zx_register_native(r, "tasks.wait", wait_task);
  zx_register_native(r, "tasks.stop", stop_task);
}
