type Transport = (request: string) => string | undefined;
type ParseReply = (reply: string) => unknown;

export function tasks_spawn(
  transport: Transport,
  parse: ParseReply,
  path: string,
  args: string[],
  background: boolean
): unknown;

export function tasks_list(transport: Transport, parse: ParseReply): unknown;

export function tasks_wait(
  transport: Transport,
  parse: ParseReply,
  id: number
): unknown;

export function tasks_stop(
  transport: Transport,
  parse: ParseReply,
  id: number
): unknown;
