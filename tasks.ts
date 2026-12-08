import { service } from "ziran/host";

export interface TaskInfo {
  id: number;
  pid: number;
  path: string;
  state: "running" | "exited";
  status: number;
}

export interface TaskReply {
  ok: boolean;
  error?: string;
  message?: string;
  id?: number;
  pid?: number;
  status?: number;
  tasks?: TaskInfo[];
}

const provider = service("tasks");

function request(value: unknown): TaskReply {
  const reply = provider(JSON.stringify(value));
  if (reply === undefined) {
    return { ok: false, error: "unavailable", message: "Task host is unavailable" };
  }
  return JSON.parse(reply) as TaskReply;
}

export function spawn(path: string, args: string[], background: boolean): TaskReply {
  return request({ op: "spawn", path, args, background });
}

export function list(): TaskReply {
  return request({ op: "list" });
}

export function wait(id: number): TaskReply {
  return request({ op: "wait", id });
}

export function stop(id: number): TaskReply {
  return request({ op: "stop", id });
}
