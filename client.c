#include <ziran_value.h>

static zx_value task_request(const char *op) {
  zx_value body = zxv_object();
  zxv_set(body, zxv_string("op"), zxv_string(op));
  return body;
}

static zx_value send_request(zx_value transport, zx_value parse, zx_value body) {
  zx_value reply = zxv_call1(transport, zxv_json_stringify(body));
  if (!zxv_equal(reply, zxv_undefined())) {
    return zxv_call1(parse, reply);
  }
  zx_value unavailable = zxv_object();
  zxv_set(unavailable, zxv_string("ok"), zxv_boolean(0));
  zxv_set(unavailable, zxv_string("error"), zxv_string("unavailable"));
  zxv_set(unavailable, zxv_string("message"), zxv_string("Task host is unavailable"));
  return unavailable;
}

zx_value tasks_spawn(zx_value transport, zx_value parse, zx_value path, zx_value args,
                     zx_value background) {
  zx_value body = task_request("spawn");
  zxv_set(body, zxv_string("path"), path);
  zxv_set(body, zxv_string("args"), args);
  zxv_set(body, zxv_string("background"), background);
  return send_request(transport, parse, body);
}

zx_value tasks_list(zx_value transport, zx_value parse) {
  return send_request(transport, parse, task_request("list"));
}

static zx_value request_task(zx_value transport, zx_value parse, const char *op,
                             zx_value id) {
  zx_value body = task_request(op);
  zxv_set(body, zxv_string("id"), id);
  return send_request(transport, parse, body);
}

zx_value tasks_wait(zx_value transport, zx_value parse, zx_value id) {
  return request_task(transport, parse, "wait", id);
}

zx_value tasks_stop(zx_value transport, zx_value parse, zx_value id) {
  return request_task(transport, parse, "stop", id);
}
