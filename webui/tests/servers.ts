// servers.ts: the servers the laws answer for, by hand, no law reaching a
// network: an MCP server of the 2026-07-28 era, and an endpoint that streams

// the era the MCP server of the laws speaks
const ERA = '2026-07-28';

const json = (body: unknown, status = 200): Response =>
	new Response(JSON.stringify(body), { status, headers: { 'content-type': 'application/json' } });

// what an MCP server of the laws serves: its tools, what a call of one
// answers, the resources it lists, what it says of itself, and the key it
// takes no request without
interface Mcp {
	tools?: { name: string; description?: string; inputSchema?: object }[];
	call?: (name: string, args: Record<string, unknown>, params: Record<string, unknown>) => object;
	resources?: () => object[];
	info?: object;
	key?: string;
}

// an MCP server of the 2026-07-28 era: what it answers a request, each
// answer one JSON object; the requests it took kept, with their headers
export function mcp(serves: Mcp = {}) {
	const took: { method: string; params: Record<string, unknown>; headers: Headers }[] = [];
	const answer = async (req: Request): Promise<Response> => {
		const key = req.headers.get('authorization');
		if (serves.key && key !== `Bearer ${serves.key}`)
			return new Response('no key', { status: 401 });
		const { id, method, params } = await req.json();
		took.push({ method, params, headers: req.headers });
		const result = (): object => {
			switch (method) {
				case 'server/discover':
					return { supportedVersions: [ERA], serverInfo: serves.info ?? { name: 'law' } };
				case 'tools/list':
					return { tools: (serves.tools ?? []).map((t) => ({ inputSchema: {}, ...t })) };
				case 'resources/list':
					return { resources: serves.resources?.() ?? [] };
				case 'tools/call':
					return serves.call!(params.name, params.arguments, params);
				default:
					throw new Error(`no ${method}`);
			}
		};
		try {
			return json({ jsonrpc: '2.0', id, result: result() });
		} catch (e) {
			return json({ jsonrpc: '2.0', id, error: { code: -32601, message: (e as Error).message } });
		}
	};
	return { answer, took };
}

// the model list an endpoint answers
export const listed = (ids: string[]): Response => json({ data: ids.map((id) => ({ id })) });

// the stream of a chat endpoint: its deltas, each an event, then the event
// that ends it
export function streamed(deltas: object[], usage?: number): Response {
	const events = deltas.map((delta) => ({ choices: [{ delta }] }));
	if (usage !== undefined)
		events.push({ choices: [], usage: { completion_tokens: usage } } as never);
	const body = [...events.map((e) => JSON.stringify(e)), '[DONE]'].map((d) => `data: ${d}\n\n`);
	return new Response(body.join(''), { headers: { 'content-type': 'text/event-stream' } });
}

// a call of a tool as a chat endpoint streams it
export const calling = (name: string, args: object, id = 'c1'): object => ({
	tool_calls: [{ index: 0, id, function: { name, arguments: JSON.stringify(args) } }]
});
