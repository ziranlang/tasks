import { service } from "ziran";
import { tasks_list, tasks_spawn, tasks_stop, tasks_wait } from "./client.c";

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

function parseReply(reply: string): unknown {
  return JSON.parse(reply);
}

export function spawn(path: string, args: string[], background: boolean): TaskReply {
  return tasks_spawn(provider, parseReply, path, args, background) as TaskReply;
}

export function list(): TaskReply {
  return tasks_list(provider, parseReply) as TaskReply;
}

export function wait(id: number): TaskReply {
  return tasks_wait(provider, parseReply, id) as TaskReply;
}

export function stop(id: number): TaskReply {
  return tasks_stop(provider, parseReply, id) as TaskReply;
}
