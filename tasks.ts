import { native, service } from "ziran";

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
type Transport = (request: string) => string | undefined;
const spawnTask: (
  transport: Transport,
  path: string,
  args: string[],
  background: boolean
) => TaskReply = native("tasks.spawn");
const listTasks: (transport: Transport) => TaskReply = native("tasks.list");
const waitTask: (transport: Transport, id: number) => TaskReply = native("tasks.wait");
const stopTask: (transport: Transport, id: number) => TaskReply = native("tasks.stop");

export function spawn(path: string, args: string[], background: boolean): TaskReply {
  return spawnTask(provider, path, args, background);
}

export function list(): TaskReply {
  return listTasks(provider);
}

export function wait(id: number): TaskReply {
  return waitTask(provider, id);
}

export function stop(id: number): TaskReply {
  return stopTask(provider, id);
}
