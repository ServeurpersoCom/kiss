import { beforeEach, describe, expect, it, vi } from 'vitest';
import type { Assistant, Message, Request, Round, ToolContext } from '../src/lib/types.js';
import type { Grant, Verdict } from '../src/engine/engine.js';
import { ONCE } from '../src/engine/engine.js';
import { pulse } from '../src/lib/pulse.js';
import { STOPPED } from '../src/lib/conversation.js';
import { protocols } from '../src/lib/shared.js';
import served from './bodies.jsonl?raw';
import compaction from './compaction.jsonl?raw';
import compact from './compact.jsonl?raw';
import prompts from '../src/prompts.json';
import { NEWLINE } from '../src/lib/config.js';

const [chat, messages, responses] = protocols;

interface Body {
	tools: { function: { name: string } }[];
	messages: { role: string; content?: string; reasoning_content?: string; tool_calls?: object[] }[];
}

// the answer to one request, given the signal of that request
type Reply = (signal: AbortSignal) => Response;

// one streamed answer: closed by [DONE], cut short, or left open; like the body
// of a real fetch, an open one fails once its request aborts
function stream(deltas: object[], end: 'done' | 'cut' | 'open' = 'done'): Reply {
	const events = deltas.map((d) => `data: ${JSON.stringify({ choices: [{ delta: d }] })}\n\n`);
	const text = events.join('') + (end === 'done' ? 'data: [DONE]\n\n' : '');
	return (signal) =>
		new Response(
			new ReadableStream({
				start(c) {
					c.enqueue(new TextEncoder().encode(text));
					if (end === 'open') signal.addEventListener('abort', () => c.error(signal.reason));
					else c.close();
				}
			}),
			{ headers: { 'content-type': 'text/event-stream' } }
		);
}

function calls(...lines: [string, string][]): object {
	return {
		tool_calls: lines.map(([id, l], index) => ({
			index,
			id,
			function: { name: 'config', arguments: JSON.stringify({ lines: l }) }
		}))
	};
}

// one streamed answer of named events, the event that ends it included
function events(list: object[]): Reply {
	const text = list
		.map((e) => `event: ${(e as { type: string }).type}\ndata: ${JSON.stringify(e)}\n\n`)
		.join('');
	return () => new Response(text, { headers: { 'content-type': 'text/event-stream' } });
}

// a page talking to a model that answers each request with the next reply,
// configured by the lines given after its endpoint and model; the endpoint
// lists the models given, x and y unless told otherwise
async function page(replies: Reply[], lines = '', listed: object[] = [{ id: 'x' }, { id: 'y' }]) {
	vi.resetModules();
	const bodies: Body[] = [];
	const requests: { url: string; headers: Record<string, string>; redirect?: RequestRedirect }[] =
		[];
	// the lists of models asked, by url
	const lists: string[] = [];
	vi.stubGlobal(
		'fetch',
		vi.fn(async (url: string, init: RequestInit) => {
			if (init.method !== 'POST') return (lists.push(url), Response.json({ data: listed }));
			bodies.push(JSON.parse(String(init.body)));
			requests.push({
				url,
				headers: init.headers as Record<string, string>,
				redirect: init.redirect
			});
			return replies.shift()!(init.signal!);
		})
	);
	const engine = await import('../src/engine/host.js');
	engine.start();
	const set = await engine.run(
		`set endpoints url m http://m/v1\nset chat model m/x\n${lines}`,
		'user'
	);
	if (!set.ok) throw new Error(set.text);
	const { turn } = await import('../src/lib/agent.js');
	const { settled } = await import('../src/lib/conversation.js');
	const stop = new AbortController();
	// what the model asked the user, answered by the verdicts in order, once past them
	const asked: Grant[] = [];
	const verdicts: Verdict[] = [];
	const grant = async (request: Grant) => (asked.push(request), verdicts.shift() ?? ONCE);
	const reply: Assistant = { role: 'assistant', rounds: [] };
	// the rounds as the page last stored them
	const kept: { rounds: Round[] } = { rounds: [] };
	const tools: ToolContext = {
		signal: stop.signal,
		cli: (l) => engine.run(l, 'llm', { signal: stop.signal, grant }),
		redact: engine.redact,
		grant,
		secret: async () => null,
		confirm: async () => false,
		keep: async () => void (kept.rounds = settled(reply.rounds))
	};
	const user: Message[] = [{ role: 'user', text: 'go' }];
	return {
		engine,
		bodies,
		requests,
		lists,
		stop,
		tools,
		reply,
		asked,
		verdicts,
		settled,
		kept,
		go: () => turn(user, reply, tools, stop.signal, pulse(performance.now()))
	};
}

beforeEach(() => {
	localStorage.clear();
	vi.unstubAllGlobals();
});

describe('a turn', () => {
	it('asks the tokens counted, and keeps what it spent, the count of the endpoint first', async () => {
		// the count of the endpoint on a last chunk of its own, before [DONE]
		const usage: Reply = () => {
			const chunks = [
				...['a', 'b', 'c'].map((content) => ({ choices: [{ delta: { content } }] })),
				{ choices: [], usage: { completion_tokens: 7 } }
			];
			const text =
				chunks.map((c) => `data: ${JSON.stringify(c)}\n\n`).join('') + 'data: [DONE]\n\n';
			return new Response(text, { headers: { 'content-type': 'text/event-stream' } });
		};
		const p = await page([usage]);
		await p.go();
		expect(p.bodies[0]).toMatchObject({ stream: true, stream_options: { include_usage: true } });
		expect(p.reply.stats).toMatchObject({ tokens: 7 });
		expect(p.reply.rounds[0].text).toBe('abc');
		// what the list says of the model, whether it sees images, goes with the request
		expect(p.lists).toEqual(['http://m/v1/models']);
	});

	it('counts one token per chunk when the endpoint gives no count', async () => {
		const p = await page([
			stream([{ content: 'a' }, { reasoning_content: 'r' }, { content: 'b' }])
		]);
		await p.go();
		expect(p.reply.stats).toMatchObject({ tokens: 3 });
	});

	it('sends the parameters set for its model only, numbers as numbers, never what compacts its history', async () => {
		const p = await page([stream([{ content: 'ok' }])]);
		await p.engine.run(
			'set models temperature m/x 0.5\nset models reasoning_effort m/x high\nset models top_k m/y 3\n' +
				'set models compaction-trigger-tokens m/x 100000\nset models compaction-preserve-steps m/x 2',
			'user'
		);
		await p.go();
		expect(p.bodies[0]).toMatchObject({ temperature: 0.5, reasoning_effort: 'high' });
		expect(p.bodies[0]).not.toHaveProperty('top_k');
		expect(Object.keys(p.bodies[0]).filter((k) => k.startsWith('compaction'))).toEqual([]);
	});

	it('reads the configuration as it stands every round', async () => {
		const p = await page([
			stream([calls(['a', 'set models temperature m/x 0.3\nset tools max-rounds 2'])]),
			stream([calls(['b', 'set tools use config off'])]),
			stream([calls(['c', 'show version'])])
		]);
		await p.engine.run('set tools max-rounds 3', 'user');
		await p.go();
		expect(p.bodies[0]).not.toHaveProperty('temperature');
		expect(p.bodies[1]).toMatchObject({ temperature: 0.3 });
		expect(p.bodies).toHaveLength(2);
		expect(p.reply.error).toBe('Stopped after 2 tool rounds');
	});

	it('hides a tool turned off from the next round, and refuses its calls', async () => {
		const p = await page([
			stream([calls(['a', 'set tools use config off'])]),
			stream([calls(['b', 'show version'])]),
			stream([{ content: 'done' }])
		]);
		await p.go();
		const names = (i: number) => p.bodies[i].tools.map((t) => t.function.name);
		expect(names(0)).toContain('config');
		expect(names(1)).not.toContain('config');
		expect(p.reply.rounds[1].calls[0]).toMatchObject({
			result: 'Unknown tool "config"',
			ok: false
		});
	});

	it('stops after the rounds set', async () => {
		const p = await page([stream([calls(['a', 'show version'])])]);
		await p.engine.run('set tools max-rounds 1', 'user');
		await p.go();
		expect(p.bodies).toHaveLength(1);
		expect(p.reply.error).toBe('Stopped after 1 tool rounds');
	});

	it('sends every round as one assistant message and its results', async () => {
		const p = await page([
			stream([calls(['a', 'show version'])]),
			stream([calls(['b', 'show display thinking'])]),
			stream([{ content: 'done' }])
		]);
		await p.go();
		const roles = p.bodies[2].messages.map((m) => m.role + (m.tool_calls ? '+calls' : ''));
		expect(roles).toEqual(['user', 'assistant+calls', 'tool', 'assistant+calls', 'tool']);
		expect(p.reply.rounds.map((r) => r.calls.map((c) => c.id))).toEqual([['a'], ['b'], []]);
	});

	it('sends the reasoning back with its round', async () => {
		const p = await page([
			stream([{ reasoning_content: 'think' }, calls(['a', 'show version']), { content: 'after' }]),
			stream([{ content: 'done' }])
		]);
		await p.go();
		expect(p.bodies[1].messages[1]).toMatchObject({
			role: 'assistant',
			content: 'after',
			reasoning_content: 'think'
		});
	});

	it('runs no call after a stop, and keeps the calls sent before it, the one it cut as stopped', async () => {
		const p = await page([
			stream([
				calls(
					['a', 'show version'],
					['b', 'show display thinking'],
					['c', 'set display thinking open']
				)
			])
		]);
		const cli = vi.fn(async (l: string) => {
			if (cli.mock.calls.length === 2) p.stop.abort();
			return { ok: true, text: l };
		});
		p.tools.cli = cli;
		await expect(p.go()).rejects.toThrow();
		expect(cli).toHaveBeenCalledTimes(2);
		expect(p.reply.rounds[0].calls).toMatchObject([
			{ id: 'a', ok: true },
			{ id: 'b', args: '{"lines":"show display thinking"}', ok: false, result: STOPPED }
		]);
		expect(p.engine.settings.get('display thinking')).toBe('inference');
	});

	it('stores no secret the model writes, from before its call is sent, even in arguments that read as no object', async () => {
		const config = (id: string, args: string) => ({
			tool_calls: [{ index: 0, id, function: { name: 'config', arguments: args } }]
		});
		const p = await page([
			stream([calls(['a', 'set endpoints key m sk-model'])]),
			stream([config('b', '{"lines":"set endpoints key m sk-broken')]),
			stream([
				config('c', JSON.stringify(JSON.stringify({ lines: 'set endpoints key m sk-dbl' })))
			]),
			stream([{ content: 'done' }])
		]);
		await p.go();
		expect(p.kept.rounds[0].calls[0].args).toBe('{"lines":"set endpoints key m <removed>"}');
		for (const r of [1, 2])
			expect(p.reply.rounds[r].calls[0]).toMatchObject({ args: '{}', ok: false });
		expect(JSON.stringify(p.reply.rounds)).not.toMatch(/sk-model|sk-broken|sk-dbl/);
	});

	it('settles, even mid stream, to what streamed and the calls that ran', async () => {
		const p = await page([stream([{ content: 'hi' }, calls(['a', 'set display thi'])], 'open')]);
		const turn = p.go();
		await vi.waitFor(() => expect(p.reply.rounds[0]?.calls.length).toBe(1));
		expect(p.settled(p.reply.rounds)).toEqual([{ reasoning: '', text: 'hi', calls: [] }]);
		p.stop.abort();
		await expect(turn).rejects.toThrow();
	});

	it('runs nothing from a stream closed before [DONE]', async () => {
		const p = await page([stream([calls(['a', 'set display thinking open'])], 'cut')]);
		await expect(p.go()).rejects.toThrow('ended before [DONE]');
		expect(p.reply.rounds).toEqual([]);
		expect(p.engine.settings.get('display thinking')).toBe('inference');
	});

	it('names the endpoint and the event of a stream that does not read, and closes it', async () => {
		let closed = false;
		const garbled = () =>
			new Response(
				new ReadableStream({
					start: (c) => c.enqueue(new TextEncoder().encode('data: {"choices"\n\n')),
					cancel: () => void (closed = true)
				}),
				{ headers: { 'content-type': 'text/event-stream' } }
			);
		const p = await page([garbled]);
		await expect(p.go()).rejects.toThrow(
			'http://m/v1 sent an event that does not read: {"choices"'
		);
		await vi.waitFor(() => expect(closed).toBe(true));
	});

	it('reads an event once closed, its data lines joined, never one the stream leaves open', async () => {
		const text =
			'data: {"choices":[{"delta":\r\ndata: {"content":"hi"}}]}\r\n\r\n' +
			'data: {"choices":[{"delta":{"content":"sk-left-open"}}]}\n';
		const open = () => new Response(text, { headers: { 'content-type': 'text/event-stream' } });
		const p = await page([open]);
		await expect(p.go()).rejects.toThrow('ended before [DONE]');
		expect(JSON.stringify(p.reply)).toContain('hi');
		expect(JSON.stringify(p.reply)).not.toContain('sk-left-open');
	});

	it('reads lines that end in CR alone as those that end in LF', async () => {
		const text =
			['data: {"choices":[{"delta":{"content":"hi"}}]}', '', 'data: [DONE]', ''].join('\r') + '\r';
		const cr = () => new Response(text, { headers: { 'content-type': 'text/event-stream' } });
		const p = await page([cr]);
		await p.go();
		expect(JSON.stringify(p.reply)).toContain('hi');
	});

	it('follows no redirect, the key going to no address the configuration names', async () => {
		const p = await page([stream([{ content: 'hi' }])], 'set endpoints key m sk-a');
		await p.go();
		expect(p.requests[0].redirect).toBe('error');
	});

	it('sends no key to the url of another configuration while a reply is asked again', async () => {
		const busy = () => new Response('', { status: 503 });
		const p = await page(
			[busy, stream([{ content: 'hi' }])],
			'set endpoints key m sk-old\nset endpoints max-retries m 1\nset endpoints retry-pause m 0.2'
		);
		const turn = p.go();
		await vi.waitFor(() => expect(p.requests.length).toBe(1));
		await p.engine.run('set endpoints url m http://n/v1\nset endpoints key m sk-new', 'user');
		await expect(turn).rejects.toThrow('endpoints url m changed');
		expect(p.requests).toHaveLength(1);
		expect(JSON.stringify(p.requests)).not.toContain('sk-new');
	});
});

describe('the messages protocol', () => {
	const MESSAGES = 'set endpoints protocol m messages\nset models max_tokens m/x 1000';
	const block = (index: number, content_block: object) => ({
		type: 'content_block_start',
		index,
		content_block
	});
	const delta = (index: number, d: object) => ({ type: 'content_block_delta', index, delta: d });
	const stop = (index: number) => ({ type: 'content_block_stop', index });
	const answer = (list: object[]) => events([...list, { type: 'message_stop' }]);

	it('carries the key in its own header, the thinking summarized and dropped once its prefix changes, the prompt cached, every tool streaming its input', async () => {
		const p = await page(
			[
				answer([block(0, { type: 'text', text: '' }), delta(0, { type: 'text_delta', text: 'ok' })])
			],
			`${MESSAGES}\nset endpoints key m sk-a\nset chat system-prompt be brief\nset endpoints headers m 'Anthropic-Beta: other'`
		);
		await p.go();
		expect(p.requests[0].url).toBe('http://m/v1/messages');
		expect(p.requests[0].headers).toMatchObject({
			'x-api-key': 'sk-a',
			'anthropic-beta': 'thinking-binding-controls-2026-08-01,other'
		});
		expect(p.requests[0].headers).not.toHaveProperty('Anthropic-Beta');
		expect(p.requests[0].headers).not.toHaveProperty('Authorization');
		const body = p.bodies[0] as unknown as Record<string, unknown>;
		expect(body).toMatchObject({
			max_tokens: 1000,
			system: 'be brief',
			thinking: {
				type: 'adaptive',
				display: 'summarized',
				block_binding: { prefix_mismatch_behavior: 'drop_block' }
			},
			cache_control: { type: 'ephemeral' },
			tools: [{ name: 'config', eager_input_streaming: true }]
		});
		expect(p.reply.rounds[0].text).toBe('ok');
	});

	it('streams thinking, text and calls by block, and sends the thinking back signed before them, their results in the user turn after', async () => {
		const p = await page(
			[
				answer([
					block(0, { type: 'thinking', thinking: '', signature: '' }),
					delta(0, { type: 'thinking_delta', thinking: 'thi' }),
					delta(0, { type: 'thinking_delta', thinking: 'nk' }),
					delta(0, { type: 'signature_delta', signature: 'sig' }),
					stop(0),
					block(1, { type: 'text', text: '' }),
					delta(1, { type: 'text_delta', text: 'after' }),
					stop(1),
					block(2, { type: 'tool_use', id: 'a', name: 'config', input: {} }),
					delta(2, { type: 'input_json_delta', partial_json: '{"lines":' }),
					delta(2, { type: 'input_json_delta', partial_json: '"show version"}' }),
					stop(2),
					{ type: 'message_delta', delta: { stop_reason: 'tool_use' }, usage: { output_tokens: 9 } }
				]),
				answer([
					block(0, { type: 'text', text: '' }),
					delta(0, { type: 'text_delta', text: 'done' })
				])
			],
			MESSAGES
		);
		await p.go();
		const thinking = { type: 'thinking', thinking: 'think', signature: 'sig' };
		expect(p.reply.rounds[0]).toMatchObject({
			reasoning: 'think',
			text: 'after',
			calls: [{ id: 'a', name: 'config', args: '{"lines":"show version"}', ok: true }],
			opaque: { protocol: 'messages', items: [thinking] }
		});
		expect((p.bodies[1] as unknown as { messages: object[] }).messages).toEqual([
			{ role: 'user', content: [{ type: 'text', text: 'go' }] },
			{
				role: 'assistant',
				content: [
					thinking,
					{ type: 'text', text: 'after' },
					{ type: 'tool_use', id: 'a', name: 'config', input: { lines: 'show version' } }
				]
			},
			{
				role: 'user',
				content: [{ type: 'tool_result', tool_use_id: 'a', content: expect.any(String) }]
			}
		]);
	});

	it('sends no thinking a round kept for another protocol', async () => {
		const p = await page([answer([])], MESSAGES);
		const reply: Message = {
			role: 'assistant',
			rounds: [
				{
					reasoning: 'r',
					text: 't',
					calls: [],
					opaque: { protocol: 'chat', items: [{ type: 'thinking' }] }
				}
			]
		};
		const { turn } = await import('../src/lib/agent.js');
		const history: Message[] = [{ role: 'user', text: 'a' }, reply, { role: 'user', text: 'b' }];
		const next: Assistant = { role: 'assistant', rounds: [] };
		await turn(history, next, p.tools, p.stop.signal, pulse(performance.now()));
		expect((p.bodies[0] as unknown as { messages: object[] }).messages[1]).toEqual({
			role: 'assistant',
			content: [{ type: 'text', text: 't' }]
		});
	});

	it('takes from the list of its endpoint the tokens a model may write, and whether it thinks', async () => {
		const p = await page([answer([]), answer([])], 'set endpoints protocol m messages', [
			{
				id: 'x',
				max_tokens: 64000,
				capabilities: { thinking: { types: { adaptive: { supported: false } } } }
			},
			{
				id: 'y',
				max_tokens: 128000,
				capabilities: { thinking: { types: { adaptive: { supported: true } } } }
			}
		]);
		await p.go();
		await p.engine.run('set chat model m/y\nset models max_tokens m/y 500', 'user');
		await p.go();
		const [x, y] = p.bodies as unknown as Record<string, unknown>[];
		expect(x.max_tokens).toBe(64000);
		expect(x).not.toHaveProperty('thinking');
		expect(y).toMatchObject({ max_tokens: 500, thinking: { type: 'adaptive' } });
		expect(p.lists).toContain('http://m/v1/models?limit=1000');
	});

	it('needs the tokens a reply may take', async () => {
		const p = await page([], 'set endpoints protocol m messages');
		await expect(p.go()).rejects.toThrow('messages needs models max_tokens');
		expect(p.bodies).toHaveLength(0);
	});
});

describe('the responses protocol', () => {
	const RESPONSES = 'set endpoints protocol m responses';
	const added = (output_index: number, item: object) => ({
		type: 'response.output_item.added',
		output_index,
		item
	});
	const done = (output_index: number, item: object) => ({
		type: 'response.output_item.done',
		output_index,
		item
	});
	const completed = (output_tokens: number) => ({
		type: 'response.completed',
		response: { usage: { output_tokens } }
	});
	const text = (delta: string) => ({ type: 'response.output_text.delta', delta });

	it('sends the system as instructions, nothing stored, the summary of the reasoning asked, every tool as it is', async () => {
		const p = await page(
			[events([text('ok'), completed(1)])],
			`${RESPONSES}\nset endpoints key m sk-a\nset chat system-prompt be brief\nset models max_tokens m/x 500\nset models reasoning_effort m/x high`
		);
		await p.go();
		expect(p.requests[0].url).toBe('http://m/v1/responses');
		expect(p.requests[0].headers).toMatchObject({ Authorization: 'Bearer sk-a' });
		const body = p.bodies[0] as unknown as Record<string, unknown>;
		expect(body).toMatchObject({
			instructions: 'be brief',
			input: [{ role: 'user', content: 'go' }],
			max_output_tokens: 500,
			reasoning: { effort: 'high', summary: 'auto' },
			store: false,
			tools: [{ type: 'function', name: 'config', strict: false }]
		});
		expect(p.reply.rounds[0].text).toBe('ok');
		expect(p.reply.stats).toMatchObject({ tokens: 1 });
	});

	it('streams the summary, the text and the calls by item, and sends the reasoning back as it came before them, their outputs after', async () => {
		const reasoning = {
			type: 'reasoning',
			id: 'rs_1',
			summary: [{ type: 'summary_text', text: 'one' }],
			encrypted_content: 'enc'
		};
		const p = await page(
			[
				events([
					added(0, { type: 'reasoning', id: 'rs_1', summary: [] }),
					{ type: 'response.reasoning_summary_part.added', output_index: 0, summary_index: 0 },
					{ type: 'response.reasoning_summary_text.delta', output_index: 0, delta: 'one' },
					{ type: 'response.reasoning_summary_part.added', output_index: 0, summary_index: 1 },
					{ type: 'response.reasoning_summary_text.delta', output_index: 0, delta: 'two' },
					done(0, reasoning),
					added(1, { type: 'message', id: 'msg_1', phase: 'commentary' }),
					text('after'),
					done(1, { type: 'message', id: 'msg_1', phase: 'commentary', content: [] }),
					added(2, { type: 'function_call', id: 'fc_1', call_id: 'a', name: 'config' }),
					{ type: 'response.function_call_arguments.delta', output_index: 2, delta: '{"lines":' },
					{
						type: 'response.function_call_arguments.delta',
						output_index: 2,
						delta: '"show version"}'
					},
					completed(9)
				]),
				events([text('done'), completed(1)])
			],
			RESPONSES
		);
		await p.go();
		expect(p.reply.rounds[0]).toMatchObject({
			reasoning: 'one\n\ntwo',
			text: 'after',
			calls: [{ id: 'a', name: 'config', args: '{"lines":"show version"}', ok: true }],
			opaque: {
				protocol: 'responses',
				items: [reasoning, { type: 'message', phase: 'commentary' }]
			}
		});
		expect((p.bodies[1] as unknown as { input: object[] }).input).toEqual([
			{ role: 'user', content: 'go' },
			reasoning,
			{ role: 'assistant', content: 'after', phase: 'commentary' },
			{
				type: 'function_call',
				call_id: 'a',
				name: 'config',
				arguments: '{"lines":"show version"}'
			},
			{ type: 'function_call_output', call_id: 'a', output: expect.any(String) }
		]);
		expect(p.reply.stats).toMatchObject({ tokens: 10 });
	});

	it('sends back every reasoning item a round kept, one with nothing after it too', async () => {
		const p = await page([events([text('ok'), completed(1)])], RESPONSES);
		const reply: Message = {
			role: 'assistant',
			rounds: [
				{
					reasoning: 'r',
					text: '',
					calls: [],
					opaque: { protocol: 'responses', items: [{ type: 'reasoning', id: 'rs' }] }
				}
			]
		};
		const { turn } = await import('../src/lib/agent.js');
		const history: Message[] = [{ role: 'user', text: 'a' }, reply, { role: 'user', text: 'b' }];
		await turn(history, { role: 'assistant', rounds: [] }, p.tools, p.stop.signal, pulse(0));
		expect((p.bodies[0] as unknown as { input: object[] }).input).toEqual([
			{ role: 'user', content: 'a' },
			{ type: 'reasoning', id: 'rs' },
			{ role: 'user', content: 'b' }
		]);
	});

	it('fails with the message of a response that failed', async () => {
		const p = await page(
			[
				events([
					text('par'),
					{ type: 'response.failed', response: { error: { message: 'the model failed' } } }
				])
			],
			RESPONSES
		);
		await expect(p.go()).rejects.toThrow('the model failed');
	});
});

describe('the images of a call', () => {
	// a history whose one call answered with text and an image, for a model
	// whose list says what is given
	const request = (info?: Record<string, unknown>): Request => ({
		model: 'x',
		system: '',
		parameters: { max_tokens: 10 },
		tools: [],
		info,
		messages: [
			{ role: 'user', text: 'look' },
			{
				role: 'assistant',
				rounds: [
					{
						reasoning: '',
						text: '',
						calls: [
							{
								id: 'c1',
								name: 'shot',
								args: '{}',
								result: 'Image image/png, 3 bytes',
								ok: true,
								images: [{ mime: 'image/png', data: 'AAAA' }]
							}
						]
					}
				]
			}
		]
	});
	const URL = 'data:image/png;base64,AAAA';

	it('go to a model that sees them, in the form its protocol takes, and never to one that does not', () => {
		type Sent = { messages: object[] };
		const tail = (info?: Record<string, unknown>) =>
			(chat.body(request(info)) as unknown as Sent).messages.slice(-2);
		const shown = { role: 'user', content: [{ type: 'image_url', image_url: { url: URL } }] };
		expect(tail()[1]).toEqual(shown);
		expect(tail({ architecture: { input_modalities: ['text', 'image'] } })[1]).toEqual(shown);
		expect(tail({ architecture: { input_modalities: ['text'] } })[1]).toMatchObject({
			role: 'tool',
			content: 'Image image/png, 3 bytes'
		});

		const result = (info?: Record<string, unknown>) =>
			(
				messages.body(request(info)) as unknown as {
					messages: { content: { content: unknown }[] }[];
				}
			).messages[2].content[0].content;
		expect(result()).toEqual([
			{ type: 'text', text: 'Image image/png, 3 bytes' },
			{ type: 'image', source: { type: 'base64', media_type: 'image/png', data: 'AAAA' } }
		]);
		expect(result({ capabilities: { image_input: { supported: false } } })).toBe(
			'Image image/png, 3 bytes'
		);

		const input = (
			responses.body(request()) as unknown as { input: { type?: string; output?: unknown }[] }
		).input;
		expect(input.find((i) => i.type === 'function_call_output')?.output).toEqual([
			{ type: 'input_text', text: 'Image image/png, 3 bytes' },
			{ type: 'input_image', image_url: URL }
		]);
	});
});

describe('the twins of the server', () => {
	// one history with every kind of round, as tests/protocol.cpp of the server
	// writes it; bodies.jsonl holds what both write, a line per body
	const png = { mime: 'image/png', data: 'AAAA' };
	const history = (protocol: string, items: object[]): Message[] => [
		{ role: 'user', text: 'look' },
		{ role: 'cli', input: 'show version', output: 'v', ok: true },
		{
			role: 'assistant',
			rounds: [
				{
					reasoning: 'think',
					text: 'here',
					calls: [
						{
							id: 'c1',
							name: 'view',
							args: '{"path":"a.png"}',
							result: 'seen',
							ok: true,
							images: [png]
						}
					],
					opaque: { protocol, items }
				},
				{
					reasoning: '',
					text: '',
					calls: [{ id: 'c2', name: 'bash', args: 'not json', result: 'boom', ok: false }]
				},
				{ reasoning: '', text: 'done', calls: [] }
			]
		},
		{ role: 'user', text: 'again' }
	];
	const request = (over: Partial<Request>): Request => ({
		model: 'm',
		system: 'be brief',
		parameters: { temperature: 0.2, top_k: 40, max_tokens: 1024, reasoning_effort: 'low' },
		tools: [
			{
				name: 'view',
				description: 'views',
				input: { type: 'object' },
				run: async () => ({ ok: true, text: '' })
			}
		],
		messages: [],
		...over
	});
	const bodies = served.trim().split(NEWLINE);

	it('write the very bodies the protocols of the server write', () => {
		const sees = (yes: boolean) => ({
			id: 'm',
			max_tokens: 64000,
			capabilities: {
				image_input: { supported: yes },
				thinking: { types: { adaptive: { supported: yes } } }
			}
		});
		const thought = [{ type: 'thinking', thinking: 'think', signature: 's' }];
		const reasoned = [
			{ type: 'reasoning', id: 'r1', encrypted_content: 'x', summary: [] },
			{ type: 'message', phase: 'final_answer' }
		];
		expect(bodies).toEqual([
			JSON.stringify(
				messages.body(request({ info: sees(true), messages: history('messages', thought) }))
			),
			JSON.stringify(
				responses.body(
					request({
						parameters: { temperature: 0.2, max_tokens: 1024, reasoning_effort: 'low' },
						messages: history('responses', reasoned)
					})
				)
			),
			JSON.stringify(
				messages.body(
					request({ parameters: {}, info: sees(false), messages: history('responses', []) })
				)
			),
			JSON.stringify(
				chat.body(request({ info: sees(true), messages: history('messages', thought) }))
			)
		]);
	});
});

// one streamed answer of text, the endpoint counting the tokens of the
// request, its prompt and what it generated, on a last chunk of its own
function counted(content: string, prompt: number, completion: number): Reply {
	const chunks = [
		{ choices: [{ delta: { content } }] },
		{ choices: [], usage: { prompt_tokens: prompt, completion_tokens: completion } }
	];
	const text = chunks.map((c) => `data: ${JSON.stringify(c)}\n\n`).join('') + 'data: [DONE]\n\n';
	return () => new Response(text, { headers: { 'content-type': 'text/event-stream' } });
}

describe('the tokens a request holds', () => {
	it('come as its prompt and what it generated, in every protocol, the cache of messages counted', () => {
		const c = chat.reader();
		expect(c('{"choices":[],"usage":{"prompt_tokens":5,"completion_tokens":2}}')).toEqual({
			usage: 2,
			context: 7
		});
		const m = messages.reader();
		m(
			JSON.stringify({
				type: 'message_start',
				message: {
					usage: { input_tokens: 3, cache_read_input_tokens: 4, cache_creation_input_tokens: 1 }
				}
			})
		);
		expect(m('{"type":"message_delta","usage":{"output_tokens":2}}')).toEqual({
			usage: 2,
			context: 10
		});
		const r = responses.reader();
		expect(
			r('{"type":"response.completed","response":{"usage":{"input_tokens":5,"output_tokens":2}}}')
		).toEqual({ usage: 2, context: 7, end: true });
	});
});

describe('an answer the output limit cuts', () => {
	it('says so, in every protocol', () => {
		const c = chat.reader();
		expect(c('{"choices":[{"delta":{},"finish_reason":"length"}]}')).toMatchObject({ cut: true });
		expect(c('{"choices":[{"delta":{},"finish_reason":"stop"}]}')).not.toHaveProperty('cut');
		const m = messages.reader();
		expect(
			m('{"type":"message_delta","delta":{"stop_reason":"max_tokens"},"usage":{"output_tokens":2}}')
		).toMatchObject({ cut: true });
		expect(m('{"type":"message_delta","usage":{"output_tokens":2}}')).not.toHaveProperty('cut');
		const r = responses.reader();
		expect(r('{"type":"response.incomplete","response":{}}')).toEqual({ cut: true, end: true });
		expect(r('{"type":"response.completed","response":{}}')).toEqual({ end: true });
	});
});

describe('a history compacted', () => {
	const COMPACT =
		"set chat system-prompt 'be brief'\nset models compaction-trigger-tokens m/x 100\n" +
		'set models compaction-preserve-steps m/x 2';
	// the turn the server answers the same way: a question asked after a turn
	// whose last request held 150 tokens
	const before: Message[] = [
		{ role: 'user', text: 'one' },
		{
			role: 'assistant',
			rounds: [{ reasoning: '', text: 'first', calls: [] }],
			stats: { tokens: 1, generation: 1, system: 1, context: 150 }
		},
		{ role: 'user', text: 'two' }
	];

	it('folds before the first request the steps but the preserved ones, as the server does', async () => {
		const p = await page([counted('S', 20, 5), counted('done', 130, 10)], COMPACT, [{ id: 'x' }]);
		const { turn } = await import('../src/lib/agent.js');
		await turn(before, p.reply, p.tools, p.stop.signal, pulse(performance.now()));
		expect(p.bodies.map((b) => JSON.stringify(b.messages))).toEqual(
			compaction.trim().split(NEWLINE)
		);
		expect(p.reply.rounds.map((r) => [r.text, r.kept])).toEqual([
			['S', 2],
			['done', undefined]
		]);
		// the summary spent its tokens, the request that answered held them
		expect(p.reply.stats).toMatchObject({ tokens: 15, context: 140 });
		// the next turn reads from the summary, under a trigger it does not reach
		const q = await page([counted('later', 150, 5)], COMPACT.replace('m/x 100', 'm/x 1000'), [
			{ id: 'x' }
		]);
		const next = await import('../src/lib/agent.js');
		const after: Message[] = [...before, p.reply, { role: 'user', text: 'three' }];
		await next.turn(after, q.reply, q.tools, q.stop.signal, pulse(0));
		expect(q.bodies.map((b) => b.messages.map((m) => m.content))).toEqual([
			[
				'be brief',
				prompts.compaction.summary.replace('{summary}', () => 'S'),
				'first',
				'two',
				'done',
				'three'
			]
		]);
	});

	it('folds in the middle of a turn, the rounds before the summary kept as written', async () => {
		// a call, the request holding 150 tokens once answered
		const call: Reply = () => {
			const chunks = [
				{ choices: [{ delta: calls(['c1', 'show version']) }] },
				{ choices: [], usage: { prompt_tokens: 140, completion_tokens: 10 } }
			];
			const text =
				chunks.map((c) => `data: ${JSON.stringify(c)}\n\n`).join('') + 'data: [DONE]\n\n';
			return new Response(text, { headers: { 'content-type': 'text/event-stream' } });
		};
		const p = await page(
			[call, counted('S', 20, 5), counted('done', 60, 5)],
			COMPACT.replace('preserve-steps m/x 2', 'preserve-steps m/x 1'),
			[{ id: 'x' }]
		);
		const { turn } = await import('../src/lib/agent.js');
		await turn([{ role: 'user', text: 'go' }], p.reply, p.tools, p.stop.signal, pulse(0));
		const sent = (i: number) => p.bodies[i].messages.map((m) => m.role + ':' + (m.content ?? ''));
		expect(sent(1)).toEqual([
			'system:be brief',
			'user:go',
			expect.stringMatching(/^user:Summarize/)
		]);
		expect(sent(2)).toEqual([
			'system:be brief',
			expect.stringMatching(/^user:The conversation so far, summarized:\n\nS$/),
			'assistant:',
			expect.stringMatching(/^tool:/)
		]);
		expect(p.reply.rounds.map((r) => [r.text, r.kept, r.calls.length])).toEqual([
			['', undefined, 1],
			['S', 1, 0],
			['done', undefined, 0]
		]);
		// the summary asked once: the next request held fewer tokens than the trigger
		expect(p.bodies).toHaveLength(3);
		expect(p.reply.stats).toMatchObject({ context: 65 });
	});

	it('never folds a model without a trigger, nor once its endpoint counts nothing', async () => {
		const p = await page([counted('done', 130, 10)], "set chat system-prompt 'be brief'", [
			{ id: 'x' }
		]);
		const { turn } = await import('../src/lib/agent.js');
		await turn(before, p.reply, p.tools, p.stop.signal, pulse(0));
		expect(p.bodies).toHaveLength(1);
		const q = await page([stream([{ content: 'done' }])], COMPACT, [{ id: 'x' }]);
		const unknown: Message[] = before.map((m) =>
			m.role === 'assistant' ? { ...m, stats: { tokens: 1, generation: 1, system: 1 } } : m
		);
		const again = await import('../src/lib/agent.js');
		await again.turn(unknown, q.reply, q.tools, q.stop.signal, pulse(0));
		expect(q.bodies).toHaveLength(1);
		expect(q.reply.stats).not.toHaveProperty('context');
		// once folded, the tokens held are those the next request tells
		const r = await page([counted('S', 20, 5), stream([{ content: 'done' }])], COMPACT, [
			{ id: 'x' }
		]);
		const third = await import('../src/lib/agent.js');
		await third.turn(before, r.reply, r.tools, r.stop.signal, pulse(0));
		expect(r.bodies).toHaveLength(2);
		expect(r.reply.stats).not.toHaveProperty('context');
	});

	it('fails the turn when the summary comes back empty, the history left as it was', async () => {
		const p = await page([counted('', 20, 0)], COMPACT, [{ id: 'x' }]);
		const { turn } = await import('../src/lib/agent.js');
		await expect(turn(before, p.reply, p.tools, p.stop.signal, pulse(0))).rejects.toThrow(
			'Endpoint m wrote no summary'
		);
		expect(p.reply.rounds).toEqual([]);
		expect(p.bodies).toHaveLength(1);
	});
});

describe('a compaction asked', () => {
	const ONE = "set chat system-prompt 'be brief'\nset models compaction-preserve-steps m/x 1";
	const conversation = { id: 'c', title: '' };
	// a turn answered, then the line that asks to compact, the summary it
	// asks the same on the server
	const before: Message[] = [
		{ role: 'user', text: 'one' },
		{ role: 'assistant', rounds: [{ reasoning: '', text: 'first', calls: [] }] },
		{ role: 'cli', input: 'compact', output: '', ok: true }
	];

	it('runs only in a conversation, its batch holding first', async () => {
		await page([]);
		const { run } = await import('../src/engine/host.js');
		expect(await run('compact', 'user')).toEqual({
			ok: false,
			text: '% no conversation here'
		});
		expect(await run('compact', 'user', { conversation })).toEqual({
			ok: true,
			text: '',
			compact: true
		});
		const both = await run("compact\nset chat system-prompt 'x'", 'llm', { conversation });
		expect(both.compact).toBe(true);
		expect(both.text).toContain('+ set chat system-prompt x');
		const failed = await run('compact\nset chat nope 1', 'user', { conversation });
		expect(failed.ok).toBe(false);
		expect(failed).not.toHaveProperty('compact');
		expect((await run('compact now', 'user', { conversation })).ok).toBe(false);
	});

	it('writes the summary alone in a turn of its own, as the server does', async () => {
		const p = await page([counted('S', 20, 5)], ONE, [{ id: 'x' }]);
		const { turn } = await import('../src/lib/agent.js');
		await turn(before, p.reply, p.tools, p.stop.signal, pulse(0), true);
		expect(p.bodies.map((b) => JSON.stringify(b.messages))).toEqual(compact.trim().split(NEWLINE));
		expect(p.reply.rounds.map((r) => [r.text, r.kept])).toEqual([['S', 1]]);
		expect(p.reply.stats).not.toHaveProperty('context');
	});

	it('fails the turn when the output limit cuts the summary, never a boundary', async () => {
		const cut: Reply = () => {
			const text =
				'data: {"choices":[{"delta":{"content":"S"},"finish_reason":"length"}]}\n\n' +
				'data: [DONE]\n\n';
			return new Response(text, { headers: { 'content-type': 'text/event-stream' } });
		};
		const p = await page([cut], ONE, [{ id: 'x' }]);
		const { turn } = await import('../src/lib/agent.js');
		await expect(turn(before, p.reply, p.tools, p.stop.signal, pulse(0), true)).rejects.toThrow(
			'Endpoint m cut the summary at its output limit'
		);
		expect(p.reply.rounds).toEqual([]);
	});

	it('fails the turn when no step lies past the preserved ones, asking nothing', async () => {
		const p = await page([], ONE.replace('m/x 1', 'm/x 2'), [{ id: 'x' }]);
		const { turn } = await import('../src/lib/agent.js');
		await expect(turn(before, p.reply, p.tools, p.stop.signal, pulse(0), true)).rejects.toThrow(
			'Nothing to compact'
		);
		expect(p.bodies).toHaveLength(0);
		expect(p.reply.rounds).toEqual([]);
	});

	it('folds before the next request once a batch of the model asks it', async () => {
		const p = await page(
			[stream([calls(['c1', 'compact'])]), counted('S', 20, 5), counted('done', 40, 5)],
			ONE,
			[{ id: 'x' }]
		);
		const engine = await import('../src/engine/host.js');
		const { turn } = await import('../src/lib/agent.js');
		const tools = {
			...p.tools,
			cli: (l: string) => engine.run(l, 'llm', { signal: p.stop.signal, conversation })
		};
		await turn([{ role: 'user', text: 'go' }], p.reply, tools, p.stop.signal, pulse(0));
		const sent = (i: number) => p.bodies[i].messages.map((m) => m.role + ':' + (m.content ?? ''));
		expect(sent(1)).toEqual([
			'system:be brief',
			'user:go',
			expect.stringMatching(/^user:Summarize/)
		]);
		expect(sent(2)).toEqual([
			'system:be brief',
			expect.stringMatching(/^user:The conversation so far, summarized:\n\nS$/),
			'assistant:',
			expect.stringMatching(/^tool:/)
		]);
		expect(p.reply.rounds.map((r) => [r.text, r.kept, r.calls.length])).toEqual([
			['', undefined, 1],
			['S', 1, 0],
			['done', undefined, 0]
		]);
	});
});
