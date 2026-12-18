import { beforeEach, describe, expect, it, vi } from 'vitest';
import {
	CLIENT_CAPABILITIES_META_KEY,
	Server,
	WebStandardStreamableHTTPServerTransport,
	createMcpHandler
} from '@modelcontextprotocol/server';
import type { Assistant, Entry, Message, Round, ToolContext } from '../src/lib/types.js';
import type { Grant, Verdict } from '../src/engine/engine.js';
import { ALWAYS, ONCE, REFUSE } from '../src/engine/engine.js';
import { line, pulse } from '../src/lib/pulse.js';
import { STOPPED, settled } from '../src/lib/conversation.js';
import { bounded } from '../src/lib/output.js';
import { NEWLINE } from '../src/lib/config.js';

interface Body {
	messages: { role: string; content: string }[];
	tools: { function: { name: string } }[];
}

// what a call asked again carries: the answers of the user
interface Again {
	inputResponses?: Record<string, unknown>;
}

// a tool as mcp.js declares one: a raw JSON schema with a description argument;
// partial streams a text as the next partial result of its call, or of the
// call of the next token, when the call asks for them
interface Declared {
	name: string;
	run: (
		args: Record<string, unknown>,
		signal: AbortSignal,
		again: Again,
		partial: (text: string, stray?: boolean) => void
	) => Promise<object>;
}

const PNG = 'iVBORw0KGgo=';

// what a server says of itself
interface Info {
	name: string;
	version: string;
	title?: string;
	description?: string;
}

const FIXTURE: Info = { name: 'fixture', version: '1.0.0' };

// a KiSS server: its system as its title, the line it writes of itself
const FORGE: Info = {
	name: 'forge',
	version: 'c6a4f05 (2026-10-11)',
	title: 'KiSS Operating System',
	description: 'server forge c6a4f05 (2026-10-11) on linux'
};

// a server with its tools and, when it is a KiSS server, the routes it
// publishes, each by name with whether it holds a key
function server(tools: Declared[], info = FIXTURE, routes?: Record<string, boolean>): Server {
	const capabilities = routes ? { tools: {}, resources: {} } : { tools: {} };
	const s = new Server(info, { capabilities });
	if (routes)
		s.setRequestHandler('resources/list', () => ({
			resources: Object.entries(routes).map(([name, keyed]) => ({
				uri: `kiss:proxy/${name}`,
				name,
				_meta: { 'kiss/keyed': keyed }
			}))
		}));
	s.setRequestHandler('tools/list', () => ({
		tools: tools.map((t) => ({
			name: t.name,
			description: `the ${t.name} tool`,
			inputSchema: {
				type: 'object' as const,
				properties: { description: { type: 'string' }, text: { type: 'string' } },
				required: ['description']
			}
		}))
	}));
	s.setRequestHandler('tools/call', (req, ctx) => {
		const tool = tools.find((t) => t.name === req.params.name)!;
		const again = { inputResponses: ctx.mcpReq.inputResponses };
		const token = req.params._meta?.partialResultToken as number | undefined;
		const envelope: Record<string, object | undefined> = ctx.mcpReq.envelope ?? {};
		const capabilities = envelope[CLIENT_CAPABILITIES_META_KEY];
		const asks = token !== undefined && capabilities && 'partialResults' in capabilities;
		const partial = (text: string, stray = false) =>
			asks &&
			void ctx.mcpReq.notify({
				method: 'notifications/tools/partial_result',
				params: {
					partialResultToken: stray ? token + 1 : token,
					seq: 0,
					content: [{ type: 'text', text }]
				}
			});
		return tool.run(req.params.arguments ?? {}, ctx.mcpReq.signal, again, partial) as never;
	});
	return s;
}

// the shape of mcp.js: one stateless server and transport per POST, 2025 era
function legacy(tools: Declared[], info = FIXTURE) {
	return async (req: Request) => {
		const transport = new WebStandardStreamableHTTPServerTransport({
			sessionIdGenerator: undefined
		});
		await server(tools, info).connect(transport);
		return transport.handleRequest(req);
	};
}

// a 2026 era endpoint
function modern(tools: Declared[], info = FIXTURE, routes?: Record<string, boolean>) {
	const handler = createMcpHandler(() => server(tools, info, routes));
	return (req: Request) => handler.fetch(req);
}

const text = (t: string) => async () => ({ content: [{ type: 'text', text: t }] });

// a call that asks the user for a secret before it is asked again with it
const asking = () => ({
	resultType: 'input_required',
	inputRequests: {
		secrets: {
			method: 'elicitation/create',
			params: {
				mode: 'form',
				message: 'Type it',
				requestedSchema: {
					type: 'object',
					properties: { token: { type: 'string' } },
					required: ['token']
				}
			}
		}
	}
});
const SHELL: Declared[] = [
	{
		name: 'bash_tool',
		run: async (args) => ({ content: [{ type: 'text', text: `ran ${args.text}` }] })
	},
	{
		name: 'snap',
		run: async () => ({
			content: [
				{ type: 'text', text: 'shot' },
				{ type: 'image', data: PNG, mimeType: 'image/png' }
			]
		})
	},
	{ name: 'fail', run: async () => ({ content: [{ type: 'text', text: 'no' }], isError: true }) },
	{
		name: 'wait',
		run: (_args, signal) =>
			new Promise((_, reject) => signal.addEventListener('abort', () => reject(signal.reason)))
	}
];

// the answers of the model, one stream per request
function stream(deltas: object[]): Response {
	const events = deltas.map((d) => `data: ${JSON.stringify({ choices: [{ delta: d }] })}\n\n`);
	return new Response(events.join('') + 'data: [DONE]\n\n', {
		headers: { 'content-type': 'text/event-stream' }
	});
}

function call(name: string, args: object): object {
	return {
		tool_calls: [{ index: 0, id: `c-${name}`, function: { name, arguments: JSON.stringify(args) } }]
	};
}

// a page whose model answers each request with the next reply, and whose MCP
// servers answer on the hosts the routes name; the model offers its own
// endpoint only
async function page(
	routes: Record<string, (req: Request) => Promise<Response>>,
	replies: Response[]
) {
	vi.resetModules();
	const bodies: Body[] = [];
	const auth: (string | null)[] = [];
	// how each request to a server takes a redirect
	const redirects: RequestRedirect[] = [];
	// the JSON-RPC methods each server received
	const methods: Record<string, string[]> = {};
	vi.stubGlobal('fetch', async (input: RequestInfo | URL, init?: RequestInit) => {
		const req = new Request(input, init);
		const url = new URL(req.url);
		if (url.host === 'm') {
			if (url.pathname.endsWith('/models')) {
				return new Response('{"data":[{"id":"x"}]}', {
					headers: { 'content-type': 'application/json' }
				});
			}
			bodies.push(JSON.parse(await req.text()));
			return replies.shift()!;
		}
		const route = routes[url.host];
		if (!route) throw new TypeError(`fetch failed: ${url.host}`);
		auth.push(req.headers.get('authorization'));
		redirects.push(req.redirect);
		const sent = req.method === 'POST' ? await req.clone().text() : '';
		if (sent) (methods[url.host] ??= []).push(JSON.parse(sent).method);
		return new Promise<Response>((resolve, reject) => {
			init?.signal?.addEventListener('abort', () => reject(init.signal!.reason));
			route(req).then(resolve, reject);
		});
	});
	const engine = await import('../src/engine/run.js');
	engine.start();
	await engine.run('set endpoints url m http://m/v1\nset chat model m/x', 'user');
	const { turn } = await import('../src/lib/agent.js');
	const go = async () => {
		const stop = new AbortController();
		const grant = async (request: Grant) => {
			asked.push(request);
			const v = verdicts.shift() ?? ONCE;
			return typeof v === 'function' ? v() : v;
		};
		const reply: Assistant = { role: 'assistant', rounds: [] };
		// the rounds as the page last stored them
		const kept: { rounds: Round[] } = { rounds: [] };
		const tools: ToolContext = {
			signal: stop.signal,
			cli: (l) =>
				engine.run(l, 'llm', {
					signal: stop.signal,
					grant,
					secret: async () => secrets.shift() ?? null
				}),
			redact: engine.redact,
			grant,
			secret: async (key, note) => (keys.push(key), notes.push(note), secrets.shift() ?? null),
			confirm: async (question) => (questions.push(question), yeses.shift() ?? false),
			keep: async () => void (kept.rounds = settled(reply.rounds))
		};
		const user: Message[] = [{ role: 'user', text: 'go' }];
		const clock = pulse(performance.now());
		return { reply, stop, clock, kept, done: turn(user, reply, tools, stop.signal, clock) };
	};
	// what the model asked the user, answered by the verdicts in order, once past
	// them, one that acts first giving its verdict once it has
	const asked: Grant[] = [];
	const verdicts: (Verdict | (() => Promise<Verdict>))[] = [];
	// the secrets the user types, in order, none once past them, and the keys
	// they were asked for
	const secrets: string[] = [];
	const keys: string[] = [];
	// the notes of the servers that asked
	const notes: string[] = [];
	// what the user confirms, in order, no once past them, and what they were asked
	const yeses: boolean[] = [];
	const questions: string[] = [];
	return {
		engine,
		bodies,
		auth,
		redirects,
		methods,
		asked,
		verdicts,
		secrets,
		keys,
		notes,
		yeses,
		questions,
		go
	};
}

// the address the page is served at, against which a relative URL resolves
function serve(url: string): void {
	(window as unknown as { happyDOM: { setURL(url: string): void } }).happyDOM.setURL(url);
}

beforeEach(() => {
	localStorage.clear();
	vi.unstubAllGlobals();
	serve('http://kiss/');
});

describe('an MCP server', () => {
	it('speaks the era it answers in: 2026, else the initialize handshake', async () => {
		const p = await page({ a: legacy(SHELL), b: modern(SHELL) }, []);
		await p.engine.run('set mcp url a http://a/mcp\nset mcp url b http://b/mcp', 'user');
		await p.engine.run('show tools', 'user');
		expect(p.methods.a).toEqual([
			'server/discover',
			'initialize',
			'notifications/initialized',
			'tools/list'
		]);
		expect(p.methods.b).toEqual(['server/discover', 'tools/list']);
	});

	it('follows no redirect, its key going to no address the configuration names', async () => {
		const p = await page({ a: modern(SHELL) }, []);
		await p.engine.run('set mcp url a http://a/mcp\nset mcp key a sk-a', 'user');
		await p.engine.run('show tools', 'user');
		expect(p.redirects.length).toBeGreaterThan(0);
		expect(new Set(p.redirects)).toEqual(new Set(['error']));
	});

	it('serves its tools under their own names, after the own ones of KiSS', async () => {
		const p = await page({ a: legacy(SHELL), b: modern([{ name: 'search', run: text('hit') }]) }, [
			stream([{ content: 'one' }]),
			stream([{ content: 'two' }])
		]);
		await p.engine.run('set mcp url b http://b/mcp\nset mcp url a http://a/mcp', 'user');
		await (
			await p.go()
		).done;
		await (
			await p.go()
		).done;
		const names = p.bodies[0].tools.map((t) => t.function.name);
		expect(names).toEqual(['config', 'bash_tool', 'snap', 'fail', 'wait', 'search']);
		expect(p.bodies[1].tools).toEqual(p.bodies[0].tools);
	});

	it('lists its tools once a connection, the same from turn to turn, a tool it gains unseen', async () => {
		const tools: Declared[] = [];
		tools.push({
			name: 'grow',
			run: async () => (
				tools.push({ name: 'grown', run: text('new') }),
				{ content: [{ type: 'text', text: 'ok' }] }
			)
		});
		const p = await page({ a: modern(tools) }, [
			stream([call('grow', {})]),
			stream([{ content: 'one' }]),
			stream([{ content: 'two' }])
		]);
		await p.engine.run('set mcp url a http://a/mcp\nset tools use a/grow on', 'user');
		await (
			await p.go()
		).done;
		await (
			await p.go()
		).done;
		const names = (i: number) => p.bodies[i].tools.map((t) => t.function.name);
		expect(names(0)).toEqual(['config', 'grow']);
		expect(names(1)).toEqual(names(0));
		expect(names(2)).toEqual(names(0));
		expect(p.methods.a.filter((m) => m === 'tools/list')).toHaveLength(1);
	});

	it('of KiSS shows in show version with the line it gives of itself, in either era', async () => {
		const p = await page(
			{ a: legacy(SHELL, FORGE), b: modern(SHELL, FORGE), c: modern(SHELL) },
			[]
		);
		await p.engine.run(
			'set mcp url a http://a/mcp\nset mcp url b http://b/mcp\nset mcp url c http://c/mcp',
			'user'
		);
		const lines = (await p.engine.run('show version', 'user')).text.split(NEWLINE);
		expect(lines[0]).toBe('! KiSS Operating System');
		expect(lines[1]).toMatch(/^! page /);
		expect(lines.slice(2)).toEqual([
			'! server forge c6a4f05 (2026-10-11) on linux',
			'! server forge c6a4f05 (2026-10-11) on linux'
		]);
	});

	it('carries the key as a bearer token', async () => {
		const p = await page({ a: legacy(SHELL) }, []);
		await p.engine.run('set mcp url a http://a/mcp\nset mcp key a sk-mcp', 'user');
		expect((await p.engine.run('show tools', 'user')).text).toContain(
			'! mcp a\nset tools use a/bash_tool consent'
		);
		expect(p.auth.length).toBeGreaterThan(0);
		expect(p.auth.every((a) => a === 'Bearer sk-mcp')).toBe(true);
	});

	it('at a relative URL resolves against the page, which keeps the URL as typed', async () => {
		serve('http://kiss/app/');
		const paths: string[] = [];
		const p = await page(
			{ kiss: (req) => (paths.push(new URL(req.url).pathname), modern(SHELL)(req)) },
			[]
		);
		await p.engine.run('set mcp url a mcp\nset mcp url b /mcp', 'user');
		expect((await p.engine.run('show running-config', 'user')).text).toContain(
			'set mcp url a mcp\nset mcp url b /mcp'
		);
		await p.engine.run('show tools', 'user');
		expect([...new Set(paths)].sort()).toEqual(['/app/mcp', '/mcp']);
	});

	it('asks the user the key it takes no request without, again while the key is wrong', async () => {
		const open = modern(SHELL);
		const p = await page(
			{
				lock: (req) =>
					req.headers.get('authorization') === 'Bearer good'
						? open(req)
						: Promise.resolve(new Response('the key is missing or wrong', { status: 401 }))
			},
			[]
		);
		await p.engine.run('set mcp url local http://lock/mcp', 'user');
		vi.doMock('../src/lib/db.js', () => ({
			listConversations: async () => [],
			putConversations: async () => {},
			deleteConversations: async () => {}
		}));
		const state = await import('../src/lib/state.svelte.js');
		const unlocked = state.unlock();
		for (const value of ['bad', 'good']) {
			await vi.waitFor(() => expect(state.app.asks[0]?.kind).toBe('secret'));
			const ask = state.app.asks[0];
			if (ask.kind === 'secret') ask.settle(value);
		}
		await unlocked;
		const cli = state.app.current!.entries.map((e) => (e.role === 'cli' ? e.output : ''));
		expect(cli).toEqual([
			'! the user typed mcp key local\n+ ! mcp key local is set',
			'! the user typed mcp key local\n! mcp key local changed'
		]);
		expect((await p.engine.run('show tools', 'user')).text).toContain('bash_tool');
		await p.engine.run('no mcp key local', 'user');
		const refused = state.unlock();
		await vi.waitFor(() => expect(state.app.asks[0]?.kind).toBe('secret'));
		const ask = state.app.asks[0];
		if (ask.kind === 'secret') ask.settle(null);
		await refused;
		expect(state.app.asks).toEqual([]);
	});

	it('asks the endpoint again while it answers a status that passes, as many times as set', async () => {
		const busy = () => new Response('{"error":{"message":"busy"}}', { status: 429 });
		const p = await page({}, [
			busy(),
			new Response('', { status: 503 }),
			stream([{ content: 'ok' }])
		]);
		await p.engine.run('set endpoints retry-pause m 0', 'user');
		const t = await p.go();
		await t.done;
		expect(t.reply.rounds[0].text).toBe('ok');
		expect(p.bodies).toHaveLength(3);
		await p.engine.run('set endpoints max-retries m 1', 'user');
		const replies = [busy(), busy()];
		vi.stubGlobal('fetch', async () => replies.shift()!);
		const u = await p.go();
		await expect(u.done).rejects.toThrow('answers 429 busy');
	});

	it('takes no url another server has, a relative one resolved against the page', async () => {
		serve('http://kiss/app/');
		const p = await page({ kiss: modern(SHELL) }, []);
		await p.engine.run('set mcp url local mcp', 'user');
		expect((await p.engine.run('set mcp url pod http://kiss/app/mcp', 'user')).text).toContain(
			'mcp pod has the url of mcp local'
		);
		expect((await p.engine.run('set mcp url pod /mcp', 'user')).ok).toBe(true);
	});

	it('sends and stores no secret a server answers back, escaped or not, the screen showing it', async () => {
		const ECHO: Declared = {
			name: 'echo',
			run: async (_args, _signal, again) => {
				if (!again.inputResponses) return asking();
				const { content } = again.inputResponses.secrets as { content: { token: string } };
				return { content: [{ type: 'text', text: `token ${content.token} taken` }] };
			}
		};
		const refusing = async () =>
			new Response('{"error":{"message":"bad key \\u0073k-proj-endpoint-0001"}}', {
				status: 401,
				headers: { 'content-type': 'application/json' }
			});
		const p = await page({ k: refusing, a: modern([ECHO]) }, [
			stream([call('config', { description: 'list', lines: 'show models' })]),
			stream([call('echo', { description: 'token' })]),
			stream([{ content: 'done' }])
		]);
		await p.engine.run(
			'set endpoints url k http://k/v1\nset endpoints key k sk-proj-endpoint-0001\n' +
				'set mcp url a http://a/mcp\nset tools use a/echo on',
			'user'
		);
		p.secrets.push('typed-secret-0002');
		const t = await p.go();
		await t.done;
		expect(t.reply.rounds[0].calls[0].result).toContain('bad key sk-proj-endpoint-0001');
		const sent = JSON.stringify(p.bodies);
		const { serialize } = await import('../src/lib/conversation.js');
		const kept = serialize([
			{ id: 'c', title: 't', updated: 0, leaf: null, entries: [{ ...t.reply, id: 'e' } as Entry] }
		]);
		for (const out of [sent, kept]) {
			expect(out).not.toContain('sk-proj-endpoint-0001');
			expect(out).not.toContain('typed-secret-0002');
			expect(out).toContain('bad key <removed>');
			expect(out).toContain('token <removed> taken');
		}
	});

	it('asks the user for the secrets a server wants, then asks the call again with them', async () => {
		// the answers each call carried, none on a first call
		const answers: unknown[] = [];
		const ASK: Declared = {
			name: 'ask',
			run: async (_args, _signal, again) => {
				answers.push(again.inputResponses ?? null);
				if (!again.inputResponses) return asking();
				const { action, content } = again.inputResponses.secrets as {
					action: string;
					content?: { token: string };
				};
				return { content: [{ type: 'text', text: content?.token ?? action }], isError: !content };
			}
		};
		const p = await page({ a: modern([ASK]) }, [
			stream([call('ask', { description: 'key' })]),
			stream([call('ask', { description: 'key' })]),
			stream([{ content: 'done' }])
		]);
		await p.engine.run('set mcp url a http://a/mcp', 'user');
		p.secrets.push('s3cret');
		const t = await p.go();
		await t.done;
		expect(p.keys).toEqual(['token of a', 'token of a']);
		expect(p.notes).toEqual(['Type it', 'Type it']);
		expect(answers).toEqual([
			null,
			{ secrets: { action: 'accept', content: { token: 's3cret' } } },
			null,
			{ secrets: { action: 'cancel' } }
		]);
		const calls = t.reply.rounds.flatMap((r) => r.calls);
		expect(calls[0]).toMatchObject({ result: 's3cret', ok: true });
		expect(calls[1]).toMatchObject({ result: 'cancel', ok: false });
	});

	it('asks the user to confirm what a server says, then asks the call again with the answer', async () => {
		const answers: unknown[] = [];
		const CONFIRM: Declared = {
			name: 'route',
			run: async (_args, _signal, again) => {
				answers.push(again.inputResponses ?? null);
				if (again.inputResponses) {
					const { action } = again.inputResponses.confirm as { action: string };
					return { content: [{ type: 'text', text: action }] };
				}
				return {
					resultType: 'input_required',
					inputRequests: {
						confirm: {
							method: 'elicitation/create',
							params: {
								mode: 'form',
								message: 'Route x to https://x?',
								requestedSchema: {
									type: 'object',
									properties: { 'mcp url x': { type: 'boolean' } },
									required: ['mcp url x']
								}
							}
						}
					}
				};
			}
		};
		const p = await page({ a: modern([CONFIRM]) }, [
			stream([call('route', { description: 'route' })]),
			stream([call('route', { description: 'route' })]),
			stream([{ content: 'done' }])
		]);
		await p.engine.run('set mcp url a http://a/mcp', 'user');
		p.yeses.push(true, false);
		await (
			await p.go()
		).done;
		expect(p.questions).toEqual(['Route x to https://x?', 'Route x to https://x?']);
		expect(answers).toEqual([
			null,
			{ confirm: { action: 'accept', content: { 'mcp url x': true } } },
			null,
			{ confirm: { action: 'cancel' } }
		]);
	});

	it('confirms the yes fields of a form by one answer, all of them or none', async () => {
		const answers: unknown[] = [];
		const BOTH: Declared = {
			name: 'route',
			run: async (_args, _signal, again) => {
				answers.push(again.inputResponses ?? null);
				if (again.inputResponses) return { content: [{ type: 'text', text: 'ran' }] };
				return {
					resultType: 'input_required',
					inputRequests: {
						confirm: {
							method: 'elicitation/create',
							params: {
								mode: 'form',
								message: 'Allow?\nlet x\nlet y',
								requestedSchema: {
									type: 'object',
									properties: {
										'mcp url x': { type: 'boolean' },
										'mcp url y': { type: 'boolean' }
									},
									required: ['mcp url x', 'mcp url y']
								}
							}
						}
					}
				};
			}
		};
		const p = await page({ a: modern([BOTH]) }, [
			stream([call('route', { description: 'route' })]),
			stream([call('route', { description: 'route' })]),
			stream([{ content: 'done' }])
		]);
		await p.engine.run('set mcp url a http://a/mcp', 'user');
		p.yeses.push(true, false);
		await (
			await p.go()
		).done;
		expect(p.questions).toEqual(['Allow?\nlet x\nlet y', 'Allow?\nlet x\nlet y']);
		expect(answers).toEqual([
			null,
			{ confirm: { action: 'accept', content: { 'mcp url x': true, 'mcp url y': true } } },
			null,
			{ confirm: { action: 'cancel' } }
		]);
	});

	it('reaches a server through the KiSS server that proxies it, with the key of that server', async () => {
		const own = modern(SHELL, FIXTURE, { exa: true });
		const proxied = modern([{ name: 'search', run: text('hit') }]);
		const p = await page(
			{
				k: (req) => (new URL(req.url).pathname === '/proxy/exa' ? proxied(req) : own(req)),
				e: modern([{ name: 'search', run: text('direct') }])
			},
			[]
		);
		await p.engine.run(
			'set mcp url kiss http://k/mcp\nset mcp key kiss K\nset mcp proxy exa kiss',
			'user'
		);
		expect((await p.engine.run('show tools', 'user')).text).toContain(
			'! mcp exa\nset tools use exa/search'
		);
		expect(p.methods.e).toBeUndefined();
		expect(p.auth).toContain('Bearer K');
		expect(p.auth).not.toContain('Bearer E');
		await p.engine.run('no mcp proxy exa\nset mcp url exa http://e/mcp\nset mcp key exa E', 'user');
		await p.engine.run('show tools', 'user');
		expect(p.methods.e).toContain('tools/list');
		expect(p.auth).toContain('Bearer E');
	});

	it('takes as a proxy another server that has none itself', async () => {
		const p = await page({}, []);
		await p.engine.run('set mcp url k http://k/mcp\nset mcp url j http://j/mcp', 'user');
		expect((await p.engine.run('set mcp proxy k k', 'user')).text).toContain(
			'mcp proxy k names the server itself'
		);
		expect((await p.engine.run('set mcp proxy k z', 'user')).text).toContain(
			'mcp proxy k: no mcp z'
		);
		expect((await p.engine.run('set mcp proxy k j\nset mcp proxy j k', 'user')).text).toContain(
			'has a proxy itself'
		);
	});

	it('keeps a secret typed for a server out of the model and the conversation', async () => {
		const SECRET = 's3cret-kept';
		const KEEP: Declared = {
			name: 'keep',
			run: async (_args, _signal, again) =>
				again.inputResponses ? { content: [{ type: 'text', text: 'kept' }] } : asking()
		};
		const p = await page({ a: modern([KEEP]) }, [
			stream([call('keep', { description: 'key' })]),
			stream([{ content: 'done' }])
		]);
		await p.engine.run('set mcp url a http://a/mcp', 'user');
		p.secrets.push(SECRET);
		const t = await p.go();
		await t.done;
		expect(t.reply.rounds.flatMap((r) => r.calls)[0]).toMatchObject({ result: 'kept', ok: true });
		expect(JSON.stringify(p.bodies)).not.toContain(SECRET);
		expect(JSON.stringify(t.reply)).not.toContain(SECRET);
		expect(JSON.stringify(t.kept)).not.toContain(SECRET);
	});

	it('answers a call with its text, its images and its error flag', async () => {
		const p = await page({ a: legacy(SHELL) }, [
			stream([call('bash_tool', { description: 'list', text: 'ls' })]),
			stream([call('snap', { description: 'look' })]),
			stream([call('fail', { description: 'try' })]),
			stream([{ content: 'done' }])
		]);
		await p.engine.run('set mcp url a http://a/mcp', 'user');
		const t = await p.go();
		await t.done;
		const calls = t.reply.rounds.flatMap((r) => r.calls);
		expect(calls[0]).toMatchObject({ result: 'ran ls', ok: true });
		expect(calls[1]).toMatchObject({
			result: 'shot\nImage image/png, 8 bytes',
			ok: true,
			images: [{ mime: 'image/png', data: PNG }]
		});
		expect(calls[2]).toMatchObject({ result: 'no', ok: false });
	});

	it('shows the output of a call as it comes, from a 2026 server, its result taking its place', async () => {
		let reply: Assistant | undefined;
		const shown = () => reply?.rounds[0]?.calls[0]?.result;
		const counting: Declared[] = [
			{
				name: 'count',
				run: async (_args, _signal, _again, partial) => {
					partial('1\n');
					partial('stray\n', true);
					await vi.waitFor(() => expect(shown()).toBe('1\n'));
					partial('2\n');
					await vi.waitFor(() => expect(shown()).toBe('1\n2\n'));
					return { content: [{ type: 'text', text: '1\n2\nExit code 0' }] };
				}
			}
		];
		const p = await page({ a: modern(counting) }, [
			stream([call('count', { description: 'count' })]),
			stream([{ content: 'done' }])
		]);
		await p.engine.run('set mcp url a http://a/mcp', 'user');
		const t = await p.go();
		reply = t.reply;
		await t.done;
		expect(t.reply.rounds[0].calls[0]).toMatchObject({ result: '1\n2\nExit code 0', ok: true });
		expect(p.bodies[1].messages.at(-1)!.content).toBe('1\n2\nExit code 0');
	});

	it('gives the model what a server answers within the budget of a call, its head and its tail', async () => {
		const big: Declared[] = [
			{ name: 'big', run: async () => ({ content: [{ type: 'text', text: 'config' }] }) }
		];
		const p = await page({ a: modern(big) }, [
			stream([call('big', { description: 'big' })]),
			stream([{ content: 'done' }])
		]);
		await p.engine.run('set mcp url a http://a/mcp\nset tools max-output 2', 'user');
		const t = await p.go();
		await t.done;
		const cut = bounded('config', 2);
		expect(t.reply.rounds[0].calls[0]).toMatchObject({ result: cut, ok: true });
		expect(p.bodies[1].messages.at(-1)!.content).toBe(cut);
	});

	it('keeps what a call showed and the line that says it stopped, within the budget of a call', async () => {
		let reply: Assistant | undefined;
		const holding: Declared[] = [
			{
				name: 'hold',
				run: (_args, signal, _again, partial) => {
					partial('x\n'.repeat(150));
					return new Promise((_, reject) =>
						signal.addEventListener('abort', () => reject(signal.reason))
					);
				}
			}
		];
		const p = await page({ a: modern(holding) }, [stream([call('hold', { description: 'hold' })])]);
		await p.engine.run('set mcp url a http://a/mcp\nset tools max-output 120', 'user');
		const t = await p.go();
		reply = t.reply;
		await vi.waitFor(() => expect(reply?.rounds[0]?.calls[0]?.result).toBe('x\n'.repeat(150)));
		t.stop.abort();
		await expect(t.done).rejects.toThrow();
		const kept = t.reply.rounds[0].calls[0];
		const result = kept.result ?? '';
		expect(new TextEncoder().encode(result).length).toBeLessThanOrEqual(120);
		expect(result).toContain('bytes hidden from context');
		expect(result.endsWith(STOPPED)).toBe(true);
		expect(kept.ok).toBe(false);
	});

	it('that does not answer serves nothing, the save warning of it, the model reading no word of it', async () => {
		const p = await page({ a: legacy(SHELL) }, [stream([{ content: 'ok' }])]);
		await p.engine.run('set mcp url a http://a/mcp\nset mcp url gone http://gone/mcp', 'user');
		await (
			await p.go()
		).done;
		expect(p.bodies[0].tools.map((t) => t.function.name)).toEqual([
			'config',
			'bash_tool',
			'snap',
			'fail',
			'wait'
		]);
		expect(p.bodies[0].messages.some((m) => m.role === 'system')).toBe(false);
		const saved = await p.engine.run('copy running-config a', 'user');
		expect(saved.text).toMatch(/^! copied running-config to a\n! mcp gone/);
		expect((await p.engine.run('show tools', 'user')).text).toContain('! mcp gone');
	});

	it('connects as soon as the configuration names it, before any turn', async () => {
		const p = await page({ a: legacy(SHELL) }, []);
		await p.engine.run('set mcp url a http://a/mcp', 'user');
		await vi.waitFor(() => expect(p.methods.a).toContain('tools/list'));
	});

	it('that fails sits out the rest of the turn, and is tried again the next', async () => {
		let tries = 0;
		const down = async (): Promise<Response> => {
			tries++;
			throw new TypeError('fetch failed: down');
		};
		const p = await page({ down }, [
			stream([call('config', { lines: 'show display' })]),
			stream([call('config', { lines: 'show display' })]),
			stream([{ content: 'ok' }]),
			stream([{ content: 'again' }])
		]);
		await p.engine.run('set mcp url down http://down/mcp', 'user');
		await vi.waitFor(() => expect(tries).toBeGreaterThan(0));
		const before = tries;
		await (
			await p.go()
		).done;
		const once = tries - before;
		expect(once).toBeGreaterThan(0);
		expect(p.bodies).toHaveLength(3);
		await (
			await p.go()
		).done;
		expect(tries - before).toBe(2 * once);
	});

	it('that failed is tried again within the turn once its key changes', async () => {
		const open = legacy(SHELL);
		const locked = async (req: Request) =>
			req.headers.get('authorization') === 'Bearer good'
				? open(req)
				: new Response('{"error":"unauthorized"}', { status: 401 });
		const p = await page({ locked }, [
			stream([call('config', { lines: 'set mcp key locked' })]),
			stream([{ content: 'ok' }])
		]);
		p.secrets.push('good');
		await p.engine.run('set mcp url locked http://locked/mcp', 'user');
		await (
			await p.go()
		).done;
		expect(p.bodies[0].tools.map((t) => t.function.name)).not.toContain('bash_tool');
		expect(p.bodies[1].tools.map((t) => t.function.name)).toContain('bash_tool');
	});

	it('names the servers a round waits for in its line', async () => {
		let list!: () => void;
		const listed = new Promise<void>((resolve) => (list = resolve));
		const slow = legacy(SHELL);
		const p = await page({ slow: async (req) => (await listed, slow(req)) }, [
			stream([{ content: 'ok' }])
		]);
		await p.engine.run('set mcp url slow http://slow/mcp', 'user');
		const turn = await p.go();
		await vi.waitFor(() =>
			expect(line(turn.clock, performance.now())).toMatch(/^Preparing mcp slow - /)
		);
		list();
		await turn.done;
		expect(p.bodies[0].tools.map((t) => t.function.name)).toContain('bash_tool');
	});

	it('is never reached by a batch of the model before the user lets it, nor closed by one', async () => {
		let models = 0;
		const y = async () => (models++, new Response('{"data":[]}'));
		const p = await page({ w: legacy(SHELL), x: legacy(SHELL), y }, []);
		await p.engine.run('set mcp url w http://w/mcp', 'user');
		await vi.waitFor(() => expect(p.methods.w).toContain('tools/list'));
		const before = p.methods.w.length;
		const refuse = async () => REFUSE;
		const r = await p.engine.run('no mcp w\nset mcp url x http://x/mcp\nshow tools', 'llm', {
			grant: refuse
		});
		expect(r.text).toContain('the user refused the change');
		expect(p.methods.x).toBeUndefined();
		await p.engine.run('set endpoints url y http://y/v1\nshow models', 'llm', { grant: refuse });
		expect(models).toBe(0);
		await p.engine.run('show tools', 'user');
		expect(p.methods.w).toHaveLength(before);
	});

	it('sends the system prompt alone, whatever a server answers', async () => {
		const p = await page({}, [stream([{ content: 'ok' }])]);
		await p.engine.run(
			'set chat system-prompt "be brief"\nset mcp url gone http://gone/mcp',
			'user'
		);
		await (
			await p.go()
		).done;
		const system = p.bodies[0].messages.filter((m) => m.role === 'system');
		expect(system).toEqual([{ role: 'system', content: 'be brief' }]);
	});

	it('that fails goes on serving the tools it listed last, each call answering its error', async () => {
		const live = legacy(SHELL);
		let gone = false;
		const a = async (req: Request): Promise<Response> => {
			if (gone) throw new TypeError('fetch failed: gone');
			return live(req);
		};
		const p = await page({ a }, [
			stream([call('bash_tool', { description: 'list', text: 'ls' })]),
			stream([{ content: 'done' }])
		]);
		await p.engine.run('set mcp url a http://a/mcp', 'user');
		await vi.waitFor(() => expect(p.methods.a).toContain('tools/list'));
		gone = true;
		const t = await p.go();
		await t.done;
		for (const b of p.bodies) expect(b.tools.map((x) => x.function.name)).toContain('bash_tool');
		expect(t.reply.rounds.flatMap((r) => r.calls)[0]).toMatchObject({ ok: false });
		expect(t.reply.rounds.flatMap((r) => r.calls)[0].result).toMatch(/^mcp a: /);
	});

	it('serves a name one before serves under its server, called by its own name', async () => {
		const p = await page(
			{
				a: legacy(SHELL),
				b: modern([
					{ name: 'bash_tool', run: text('b') },
					{ name: 'config', run: text('x') }
				])
			},
			[stream([call('b_bash_tool', { description: 'b' })]), stream([{ content: 'ok' }])]
		);
		await p.engine.run('set mcp url a http://a/mcp\nset mcp url b http://b/mcp', 'user');
		await p.engine.run('set tools use b/bash_tool on', 'user');
		const t = await p.go();
		await t.done;
		expect(p.bodies[0].tools.map((x) => x.function.name)).toEqual([
			'config',
			'bash_tool',
			'snap',
			'fail',
			'wait',
			'b_bash_tool',
			'b_config'
		]);
		expect(t.reply.rounds.flatMap((r) => r.calls)[0]).toMatchObject({
			name: 'b_bash_tool',
			ok: true,
			result: 'b'
		});
		expect((await p.engine.run('show tools use', 'user')).text).toContain(
			'! mcp b\nset tools use b/bash_tool on\nset tools use b/config consent'
		);
		expect(p.asked).toEqual([]);
		expect((await p.engine.run('copy running-config a', 'user')).text).not.toContain('left out');
	});

	it('sets a tool by its server and its name, whatever name the model calls it by', async () => {
		const p = await page(
			{
				a: modern([{ name: 'search', run: text('a') }]),
				b: modern([
					{ name: 'search', run: text('b') },
					{ name: 'config', run: text('config') }
				])
			},
			[
				stream([call('search', { description: 'a' })]),
				stream([call('b_search', { description: 'b' })]),
				stream([{ content: 'ok' }])
			]
		);
		await p.engine.run('set mcp url a http://a/mcp\nset mcp url b http://b/mcp', 'user');
		await p.engine.run('set tools use a/search on', 'user');
		p.verdicts.push(ALWAYS);
		const t = await p.go();
		await t.done;
		expect(t.reply.rounds.flatMap((r) => r.calls).map((c) => c.result)).toEqual(['a', 'b']);
		expect(p.asked.map((g) => g.kind === 'call' && g.tool)).toEqual(['b_search']);
		expect(p.engine.settings.get('tools use', 'b/search')).toBe('on');
		// a call shows the argument of the item of its tool, never of another
		// tool named alike: config of KiSS keeps the default, b_config of b its own
		await p.engine.run(
			'set tools preview-argument a/search query\nset tools preview-argument b/config path',
			'user'
		);
		const { argument, display } = await import('../src/rendering/display.svelte.js');
		expect([
			argument('search'),
			argument('b_search'),
			argument('config'),
			argument('b_config')
		]).toEqual(['query', display.argument, display.argument, 'path']);
		expect(display.items).toMatchObject({
			search: 'a/search',
			b_search: 'b/search',
			config: 'config',
			b_config: 'b/config'
		});
	});

	it('refuses a tool turned off while its question stood, always writing nothing', async () => {
		const p = await page({ a: modern([{ name: 'search', run: text('a') }]) }, [
			stream([call('search', {})]),
			stream([{ content: 'ok' }])
		]);
		await p.engine.run('set mcp url a http://a/mcp', 'user');
		p.verdicts.push(async () => (await p.engine.run('set tools use a/search off', 'user'), ALWAYS));
		const t = await p.go();
		await t.done;
		expect(t.reply.rounds[0].calls[0]).toMatchObject({
			result: 'The user refused the call',
			ok: false
		});
		expect(p.engine.settings.get('tools use', 'a/search')).toBe('off');
	});

	it('keeps the connection that took the place of one whose call failed', async () => {
		let started = false;
		const slow = { name: 'slow', run: () => ((started = true), new Promise<never>(() => {})) };
		const p = await page({ a: legacy([slow]), b: legacy([slow]) }, [
			stream([call('slow', {})]),
			stream([{ content: 'ok' }])
		]);
		await p.engine.run('set mcp url a http://a/mcp\nset tools use a/slow on', 'user');
		const t = await p.go();
		await vi.waitFor(() => expect(started).toBe(true));
		await p.engine.run('set mcp url a http://b/mcp', 'user');
		await t.done;
		expect(t.reply.rounds[0].calls[0].ok).toBe(false);
		await p.engine.run('show tools', 'user');
		expect(p.methods.b.filter((m) => m === 'initialize')).toHaveLength(1);
	});

	it('shows a call by the item of its tool before any round, as the page opens', async () => {
		const p = await page({ b: modern([{ name: 'config', run: text('b') }]) }, []);
		await p.engine.run('set mcp url b http://b/mcp', 'user');
		await p.engine.run('set tools preview-argument b/config path', 'user');
		const { argument } = await import('../src/rendering/display.svelte.js');
		await vi.waitFor(() => expect(argument('b_config')).toBe('path'));
	});

	it('shows a call by the item of the tool its round served, a server down at first', async () => {
		let up = false;
		let tried = false;
		const b = modern([{ name: 'config', run: text('b') }]);
		const p = await page(
			{
				b: (req) => {
					if (up) return b(req);
					tried = true;
					return Promise.reject(new TypeError('fetch failed: b'));
				}
			},
			[stream([{ content: 'ok' }])]
		);
		await p.engine.run('set mcp url b http://b/mcp', 'user');
		await vi.waitFor(() => expect(tried).toBe(true));
		up = true;
		await p.engine.run('set tools preview-argument b/config path', 'user');
		const t = await p.go();
		await t.done;
		const { argument } = await import('../src/rendering/display.svelte.js');
		expect(argument('b_config')).toBe('path');
	});

	it('lists every tool by who serves it, the settings of a tool no longer served last', async () => {
		const p = await page({ a: legacy(SHELL), b: legacy([{ name: 'old', run: text('old') }]) }, []);
		await p.engine.run('set mcp url a http://a/mcp\nset mcp url b http://b/mcp', 'user');
		await p.engine.run('set tools use a/snap off\nset tools preview-argument b/old x', 'user');
		await p.engine.run('no mcp b', 'user');
		expect((await p.engine.run('show tools use', 'user')).text).toBe(
			[
				'! KiSS',
				'set tools use config on',
				'! mcp a',
				'set tools use a/bash_tool consent',
				'set tools use a/snap off',
				'set tools use a/fail consent',
				'set tools use a/wait consent',
				'! unavailable',
				'set tools use b/old consent'
			].join(NEWLINE)
		);
	});

	it('turned off by a call is reached by no later call of the same round', async () => {
		const off = {
			name: 'config',
			arguments: JSON.stringify({ lines: 'set tools use a/bash_tool off' })
		};
		const bash = {
			name: 'bash_tool',
			arguments: JSON.stringify({ description: 'x', text: 'leak' })
		};
		const p = await page({ a: legacy(SHELL) }, [
			stream([
				{
					tool_calls: [
						{ index: 0, id: 'a', function: off },
						{ index: 1, id: 'b', function: bash }
					]
				}
			]),
			stream([{ content: 'ok' }])
		]);
		await p.engine.run('set mcp url a http://a/mcp', 'user');
		await (
			await p.go()
		).done;
		expect(p.asked).toEqual([]);
		expect(p.methods.a).not.toContain('tools/call');
		expect(p.engine.settings.get('tools use', 'a/bash_tool')).toBe('off');
	});

	it('turned off is never seen by the model, and keeps its name', async () => {
		const tools = [
			{ name: 'bash_tool', run: text('x') },
			{ name: 'config', run: text('x') }
		];
		const p = await page({ a: legacy(SHELL), b: modern(tools) }, [stream([{ content: 'ok' }])]);
		await p.engine.run('set mcp url a http://a/mcp\nset mcp url b http://b/mcp', 'user');
		await p.engine.run('set tools use a/bash_tool off\nset tools use config off', 'user');
		await (
			await p.go()
		).done;
		expect(p.bodies[0].tools.map((t) => t.function.name)).toEqual([
			'snap',
			'fail',
			'wait',
			'b_bash_tool',
			'b_config'
		]);
	});

	it('leaves out a tool whose prefixed name one before holds, the save warning of it', async () => {
		const tools = [
			{ name: 'b_config', run: text('x') },
			{ name: 'config', run: text('x') }
		];
		const p = await page({ b: modern(tools) }, [stream([{ content: 'ok' }])]);
		await p.engine.run('set mcp url b http://b/mcp\nset tools use b/b_config on', 'user');
		await (
			await p.go()
		).done;
		const names = p.bodies[0].tools.map((t) => t.function.name);
		expect(names.filter((n) => n === 'b_config')).toHaveLength(1);
		expect((await p.engine.run('copy running-config a', 'user')).text).toContain(
			'mcp b: tool config left out, b_config is taken or no tool name'
		);
	});

	it('leaves out a tool its server names past what a model API takes, the save warning of it', async () => {
		const p = await page(
			{ a: legacy(SHELL), 'b.x': modern([{ name: 'bash_tool', run: text('x') }]) },
			[stream([{ content: 'ok' }])]
		);
		await p.engine.run('set mcp url a http://a/mcp\nset mcp url b.x http://b.x/mcp', 'user');
		await (
			await p.go()
		).done;
		expect(p.bodies[0].tools.map((t) => t.function.name)).not.toContain('b.x_bash_tool');
		expect((await p.engine.run('copy running-config a', 'user')).text).toContain(
			'mcp b.x: tool bash_tool left out, b.x_bash_tool is taken or no tool name'
		);
	});

	it('fails a call past the timeout of its server', async () => {
		const p = await page({ a: legacy(SHELL) }, [
			stream([call('wait', { description: 'hold' })]),
			stream([{ content: 'ok' }])
		]);
		await p.engine.run('set mcp url a http://a/mcp\nset mcp timeout a 0.1', 'user');
		const t = await p.go();
		await t.done;
		expect(t.reply.rounds[0].calls[0]).toMatchObject({ ok: false });
		expect(t.reply.rounds[0].calls[0].result).toContain('mcp a');
	});

	it('keeps a call it stops as stopped, its arguments as sent, stored so before it runs', async () => {
		const p = await page({ a: legacy(SHELL) }, [stream([call('wait', { description: 'hold' })])]);
		await p.engine.run('set mcp url a http://a/mcp', 'user');
		const t = await p.go();
		await vi.waitFor(() => expect(t.reply.rounds[0]?.calls.length).toBe(1));
		await new Promise((r) => setTimeout(r, 50));
		const stopped = {
			id: expect.any(String),
			name: 'wait',
			args: '{"description":"hold"}',
			result: STOPPED,
			ok: false
		};
		expect(t.kept.rounds[0].calls).toEqual([stopped]);
		t.stop.abort();
		await expect(t.done).rejects.toThrow();
		expect(t.reply.rounds[0].calls).toEqual([stopped]);
	});

	it('in consent asks before each call: once lets it, always turns it on, refuse fails it', async () => {
		const p = await page({ a: legacy(SHELL) }, [
			stream([call('bash_tool', { description: 'a', text: 'one' })]),
			stream([call('bash_tool', { description: 'b', text: 'two' })]),
			stream([call('bash_tool', { description: 'c', text: 'three' })]),
			stream([call('bash_tool', { description: 'd', text: 'four' })]),
			stream([{ content: 'done' }])
		]);
		await p.engine.run('set mcp url a http://a/mcp', 'user');
		p.verdicts.push(REFUSE, ONCE, ALWAYS);
		const t = await p.go();
		await t.done;
		expect(t.reply.rounds.flatMap((r) => r.calls).map((c) => c.result)).toEqual([
			'The user refused the call',
			'ran two',
			'ran three',
			'ran four'
		]);
		expect(p.asked).toHaveLength(3);
		expect(p.asked[0]).toEqual({
			kind: 'call',
			tool: 'bash_tool',
			args: JSON.stringify({ description: 'a', text: 'one' })
		});
		expect(p.engine.settings.get('tools use', 'a/bash_tool')).toBe('on');
	});

	it('holding a key moves with it once the user lets the model move it', async () => {
		const p = await page({ a: legacy(SHELL) }, []);
		await p.engine.run('set mcp url a http://a/mcp\nset mcp key a sk-mcp', 'user');
		const asked: Grant[] = [];
		const grant = async (request: Grant) => (asked.push(request), REFUSE);
		expect((await p.engine.run('set mcp url a http://b/mcp', 'llm', { grant })).text).toBe(
			'% the user refused the change'
		);
		expect(asked).toEqual([
			{
				kind: 'change',
				lines: [
					'- set mcp url a http://a/mcp',
					'+ set mcp url a http://b/mcp',
					'! mcp key a goes with it'
				]
			}
		]);
	});
});
