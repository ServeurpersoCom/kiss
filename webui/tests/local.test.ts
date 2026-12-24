import { beforeEach, describe, expect, it, vi } from 'vitest';
import type { Assistant, Conversation } from '../src/lib/types.js';
import { ALWAYS, ONCE } from '../src/engine/engine.js';
import { calling, listed, mcp, streamed } from './servers.js';
import { storeName } from '../src/lib/config.js';

// what the browser keeps of the conversations, by id, the text of a
// conversation it takes no write of, none when it takes them all, and whether
// it lets none go
const browser = vi.hoisted(() => ({
	kept: new Map<string, object>(),
	full: null as string | null,
	stuck: false,
	refused: 0,
	// the conversations another tab stored since the page read them
	theirs: new Set<string>(),
	// whether another tab stores them again each time the page reads them
	stubborn: false,
	// whether the browser refuses to read what another tab stored
	unread: false
}));

vi.mock('../src/lib/db.js', () => ({
	listConversations: async () =>
		[...browser.kept.values()].map((c) =>
			JSON.stringify({ kiss: 'conversations', conversations: [c] })
		),
	keepConversations: async (owed: { id: string; text: string | null }[]) => {
		if (owed.some((f) => browser.full !== null && f.text?.includes(browser.full)))
			throw new Error('the quota is spent');
		if (browser.stuck && owed.some((f) => f.text === null)) {
			browser.refused++;
			throw new Error('the browser lets nothing go');
		}
		const mine = owed.filter((f) => !browser.theirs.has(f.id));
		for (const f of mine) {
			if (f.text === null) browser.kept.delete(f.id);
			else browser.kept.set(f.id, JSON.parse(f.text).conversations[0]);
		}
		return owed.filter((f) => browser.theirs.has(f.id)).map((f) => f.id);
	},
	takeConversations: async (ids: string[]) => {
		if (browser.unread) throw new Error('the transaction was aborted');
		if (!browser.stubborn) for (const id of ids) browser.theirs.delete(id);
		return {
			files: ids
				.filter((id) => browser.kept.has(id))
				.map((id) =>
					JSON.stringify({ kiss: 'conversations', conversations: [browser.kept.get(id)] })
				),
			gone: ids.filter((id) => !browser.kept.has(id))
		};
	}
}));

// a page load, detached: the engine starts on what the browser keeps, below a
// site configuration, and the page follows its own conversations
async function page(site = '') {
	vi.resetModules();
	const engine = await import('../src/engine/host.js');
	const state = await import('../src/lib/state.svelte.js');
	const sync = await import('../src/lib/sync.js');
	engine.defaults(site);
	engine.start();
	await state.restore();
	const { app } = state;
	// the answer a conversation ends on
	const last = (id: string): Assistant => {
		const c = app.conversations.find((x) => x.id === id)!;
		return c.entries.find((e) => e.id === c.leaf) as Assistant;
	};
	// a message in a new conversation, the conversation it opened, open: the
	// one that was not there, as two opened within a second sort either way
	const say = async (text: string): Promise<string> => {
		state.newChat();
		const before = new Set(app.conversations.map((c) => c.id));
		await state.send(text);
		const { id } = app.conversations.find((c) => !before.has(c.id))!;
		await vi.waitFor(() => expect(app.current?.id).toBe(id));
		return id;
	};
	// the turn of a conversation is over
	const over = (id: string) =>
		vi.waitFor(() => expect(app.conversations.find((c) => c.id === id)?.turn).toBeUndefined());
	return { ...engine, ...state, sync, last, say, over };
}

// what the page sent, by url, and what answers it: a request no answer is
// given for finds no network
type Answer = (req: Request, init: RequestInit) => Response | Promise<Response>;
function network(answers: Record<string, Answer>) {
	const sent: { url: string; init: RequestInit }[] = [];
	vi.stubGlobal('fetch', async (url: string, init: RequestInit = {}) => {
		sent.push({ url, init });
		const answer = answers[url];
		if (!answer) throw new TypeError('offline');
		return answer(new Request(url, init), init);
	});
	return sent;
}

// an endpoint e serving the model m, which answers the text given
const E = 'http://e/v1';
const endpoint = (...rounds: object[][]): Record<string, Answer> => ({
	[`${E}/models`]: () => listed(['m']),
	[`${E}/chat/completions`]: () => streamed(rounds.shift() ?? [{ content: 'done' }])
});
const WITH_E = `set endpoints url e ${E}\nset endpoints key e sk-e\nset model e/m`;

beforeEach(() => {
	localStorage.clear();
	sessionStorage.clear();
	browser.kept.clear();
	browser.full = null;
	browser.stuck = false;
	browser.refused = 0;
	browser.theirs.clear();
	browser.stubborn = false;
	browser.unread = false;
	vi.unstubAllGlobals();
	history.pushState(null, '', location.pathname);
});

describe('a detached page', () => {
	it('refreshes an open conversation when a key is added, replaced or removed', async () => {
		const k = await page();
		network(endpoint());
		await k.run(WITH_E, 'user');
		const id = await k.say('llama.cpp sk-next');
		await k.over(id);
		const reads = (text: string) => expect(k.app.current?.entries[0]).toMatchObject({ text });
		reads('llama.cpp sk-next');
		await k.run('set endpoints key e llama.cpp', 'user');
		reads('<removed> sk-next');
		await k.run('set endpoints key e sk-next', 'user');
		reads('llama.cpp <removed>');
		await k.run('no endpoints key e', 'user');
		reads('llama.cpp sk-next');
	});

	it('answers a message through its core: the request leaves as written, following no redirect, the answer streams into the thread, and the browser keeps it as it settled', async () => {
		const k = await page();
		const sent = network(endpoint([{ content: 'hel' }, { content: 'lo' }]));
		await k.run(WITH_E, 'user');
		const id = await k.say('hi there');
		await k.over(id);
		const asked = sent.find((r) => r.url === `${E}/chat/completions`)!;
		expect(asked.init.redirect).toBe('error');
		expect(asked.init.method).toBe('POST');
		expect((asked.init.headers as Record<string, string>).Authorization).toBe('Bearer sk-e');
		expect(JSON.parse(String(asked.init.body)).messages.at(-1)).toEqual({
			role: 'user',
			content: 'hi there'
		});
		expect(k.app.conversations[0].title).toBe('hi there');
		expect(k.last(id).rounds.map((r) => r.text)).toEqual(['hello']);
		expect(k.last(id).stats?.tokens).toBe(2);
		expect(k.app.replies).toEqual({});
		await vi.waitFor(() => {
			const kept = browser.kept.get(id) as Conversation;
			expect(kept.entries.map((e) => e.role)).toEqual(['user', 'assistant']);
			expect(JSON.stringify(kept)).toContain('hello');
		});
	});

	it('shows the conversations the browser kept as it opens, one that does not read told and left out', async () => {
		const k = await page();
		network(endpoint());
		await k.run(WITH_E, 'user');
		const id = await k.say('kept');
		await k.over(id);
		await vi.waitFor(() => expect(browser.kept.size).toBe(1));
		browser.kept.set('bad', { id: 'bad', title: 1 });
		const told = vi.spyOn(console, 'error').mockImplementation(() => undefined);
		const again = await page();
		expect(again.app.conversations.map((c) => c.id)).toEqual([id]);
		expect(told.mock.calls.join()).toContain('file.conversations[0].title');
		told.mockRestore();
	});

	it('names its conversations and entries without randomUUID, which a page served over plain HTTP lacks', async () => {
		const k = await page();
		const random = globalThis.crypto;
		vi.stubGlobal('crypto', {
			getRandomValues: (a: BigUint64Array<ArrayBuffer>) => random.getRandomValues(a)
		});
		const id = await k.say('one');
		await k.over(id);
		const ids = [id, ...k.app.conversations[0].entries.map((e) => e.id)];
		for (const each of ids)
			expect(each).toMatch(/^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/);
		expect(new Set(ids).size).toBe(3);
	});

	it('runs a line typed with the rights of the user, in its conversation, kept without the secret it writes', async () => {
		const k = await page();
		await k.send('/set endpoints url e http://e/v1\nset endpoints key e sk-typed');
		const [c] = k.app.conversations;
		await k.over(c.id);
		expect(k.settings.reveal('endpoints key', 'e')).toBe('sk-typed');
		const [line] = k.app.conversations[0].entries;
		expect(line).toMatchObject({ role: 'cli', ok: true });
		expect(JSON.stringify(k.app.conversations[0])).not.toContain('sk-typed');
		expect(c.title).toBe('');
	});

	it('runs the lines its model calls its config tool with, with the rights of a model, once the user lets the call, each time', async () => {
		const k = await page();
		const lines = {
			description: 'blue',
			lines: 'set system-prompt blue\nset conversation title Blue'
		};
		const sent = network(
			endpoint([calling('config', lines)], [{ content: 'done' }], [calling('config', lines)])
		);
		await k.run(`${WITH_E}\nset tools use config ask`, 'user');
		const id = await k.say('go');
		await vi.waitFor(() => expect(k.askOf(id)?.kind).toBe('grant'));
		expect(k.settings.get('system-prompt')).toBe('');
		const ask = k.askOf(id)!;
		if (ask.kind === 'grant') ask.settle(ONCE);
		await k.over(id);
		expect(k.settings.get('system-prompt')).toBe('blue');
		expect(k.app.conversations[0].title).toBe('Blue');
		const [call] = k.last(id).rounds[0].calls;
		expect(call).toMatchObject({ name: 'config', ok: true });
		expect(call.result).toContain('+ set system-prompt blue');
		expect(k.last(id).rounds[1].text).toBe('done');
		// the tool is told as the one of this page, no mark of its text left
		const asked = String(sent.find((r) => r.url === `${E}/chat/completions`)!.init.body);
		expect(asked).toContain('Configures the KiSS client, this chat page');
		expect(asked).not.toContain('{conversation}');
		await k.send('again');
		await vi.waitFor(() => expect(k.askOf(id)?.kind).toBe('grant'));
		k.stop(id);
		expect(k.app.asks).toEqual([]);
		expect(k.last(id).rounds).toEqual([]);
	});

	it('takes a message while a turn runs: it waits under the thread, edited or taken back as it waits, enters once the calls of the round ran, the turn answering it in a new reply, and is dropped when the turn stops first', async () => {
		const k = await page();
		const lines = { description: 'v', lines: 'show version' };
		const sent = network(
			endpoint([calling('config', lines)], [{ content: 'steered' }], [calling('config', lines)])
		);
		await k.run(`${WITH_E}\nset tools use config ask\nno automation 2`, 'user');
		const id = await k.say('go');
		const c = () => k.app.conversations.find((x) => x.id === id)!;
		await vi.waitFor(() => expect(k.askOf(id)?.kind).toBe('grant'));
		expect(await k.send('rather this')).toBe(true);
		expect(await k.send('and never')).toBe(true);
		const waiting = () => c().waiting?.map((w) => w.text);
		await vi.waitFor(() => expect(waiting()).toEqual(['rather this', 'and never']));
		const [first, second] = c().waiting!;
		await k.edit(first.id, 'rather that');
		await k.dismiss(second.id);
		await vi.waitFor(() => expect(waiting()).toEqual(['rather that']));
		expect(c().entries).toHaveLength(2);
		expect(k.askOf(id)?.kind).toBe('grant');
		const ask = k.askOf(id)!;
		if (ask.kind === 'grant') ask.settle(ONCE);
		await k.over(id);
		expect(c().entries.map((e) => e.role)).toEqual(['user', 'assistant', 'user', 'assistant']);
		expect(c().entries[1]).toMatchObject({ rounds: [{ calls: [{ name: 'config', ok: true }] }] });
		expect(c().entries[2]).toMatchObject({ text: 'rather that', id: first.id });
		expect(c().entries[3].parent).toBe(first.id);
		expect(k.last(id).rounds.map((r) => r.text)).toEqual(['steered']);
		expect(c().waiting).toBeUndefined();
		const asked = sent.filter((r) => r.url === `${E}/chat/completions`);
		expect(asked).toHaveLength(2);
		expect(JSON.parse(String(asked[1].init.body)).messages.at(-1)).toEqual({
			role: 'user',
			content: 'rather that'
		});
		expect(JSON.stringify(c().entries)).not.toContain('and never');

		await k.send('again');
		await vi.waitFor(() => expect(k.askOf(id)?.kind).toBe('grant'));
		await k.send('too late');
		await vi.waitFor(() => expect(c().waiting).toHaveLength(1));
		k.stop(id);
		await k.over(id);
		expect(c().waiting).toBeUndefined();
		expect(JSON.stringify(c().entries)).not.toContain('too late');
	});

	it('has a model write to a conversation it opens, whose answer comes back to it', async () => {
		const k = await page();
		const lines = (l: string) => calling('config', { description: 'v', lines: l });
		const sent = network(
			endpoint([lines('send new look')], [{ content: 'asked' }], [{ content: 'seen' }])
		);
		await k.run(`${WITH_E}\nset tools use config always\nno automation 2`, 'user');
		const id = await k.say('go');
		await k.over(id);
		const there = k.app.conversations.find((c) => c.id !== id)!;
		await k.over(there.id);
		expect(k.last(id).rounds[0].calls[0].result).toBe(
			`+ conversation ${there.id.slice(0, 8)} look`
		);
		expect(there.entries[0]).toMatchObject({ role: 'user', text: 'look', from: id });
		const asked = sent
			.filter((r) => r.url === `${E}/chat/completions`)
			.map((r) => String(r.init.body));
		expect(asked.some((body) => body.includes(`run send ${id.slice(0, 8)} <message>`))).toBe(true);
		expect((await k.run('send new hi', 'llm')).text).toBe('% no conversation here');
	});

	it('asks in the conversation of a turn what its lines ask the user, the time they take leaving its clock', async () => {
		const k = await page();
		const { host } = await import('../src/lib/shared.js');
		const held = vi.spyOn(host, 'held');
		const lines = { description: 'a key', lines: 'set endpoints key e' };
		network(endpoint([calling('config', lines)]));
		await k.run(`${WITH_E}\nset tools use config always`, 'user');
		const id = await k.say('go');
		await vi.waitFor(() => expect(k.askOf(id)?.kind).toBe('secret'));
		const ask = k.askOf(id)!;
		if (ask.kind === 'secret') ask.settle('sk-new');
		await k.over(id);
		expect(k.settings.reveal('endpoints key', 'e')).toBe('sk-new');
		expect(held).toHaveBeenCalledTimes(1);
		expect(held.mock.calls[0][1]).toBeGreaterThanOrEqual(0);
		expect(JSON.stringify(k.app.conversations)).not.toContain('sk-new');
	});

	it('logs what a command does to the engine under the request that sent it', async () => {
		const info = vi.spyOn(console, 'info').mockImplementation(() => {});
		const k = await page();
		await k.send('/set system-prompt red');
		await k.over(k.app.conversations[0].id);
		const lines = info.mock.calls.map(([line]) => String(line));
		info.mockRestore();
		const context = (event: string) =>
			lines.find((line) => line.endsWith(event))?.match(/local req=\d+ c=\S+ t=\S+/)?.[0];
		expect(context('Command started')).toBeDefined();
		expect(context('Configured by the administrator')).toBe(context('Command started'));
	});

	it('shows the head of a reply before its body and the start of a message before its text', async () => {
		const debug = vi.spyOn(console, 'debug').mockImplementation(() => {});
		const info = vi.spyOn(console, 'info').mockImplementation(() => {});
		const k = await page();
		let body!: ReadableStreamDefaultController<Uint8Array>;
		const stream = new ReadableStream<Uint8Array>({
			start(controller) {
				body = controller;
			}
		});
		network({
			[`${E}/models?limit=1000`]: () => Response.json({ data: [{ id: 'm', max_tokens: 1024 }] }),
			[`${E}/messages`]: () =>
				new Response(stream, { headers: { 'Content-Type': 'text/event-stream' } })
		});
		await k.run(
			`set endpoints url e ${E}\nset endpoints protocol e messages\nset model e/m`,
			'user'
		);
		const id = await k.say('go');
		const phase = () => k.sync.turnOf(id)?.phase;
		const send = (event: object) =>
			body.enqueue(new TextEncoder().encode(`data: ${JSON.stringify(event)}\n\n`));
		await vi.waitFor(() => expect(phase()).toBe('waiting'));
		send({ type: 'message_start', message: {} });
		await vi.waitFor(() => expect(phase()).toBe('generating'));
		send({ type: 'content_block_delta', index: 0, delta: { type: 'text_delta', text: 'hi' } });
		await vi.waitFor(() => expect(phase()).toBe('writing'));
		send({
			type: 'content_block_delta',
			index: 0,
			delta: { type: 'text_delta', text: 'private-fragment' }
		});
		send({ type: 'message_stop' });
		body.close();
		await k.over(id);
		expect(k.last(id).rounds[0].text).toBe('hiprivate-fragment');
		const events = debug.mock.calls.map(([line]) => String(line));
		const phases = events
			.filter((line) => line.includes('c=' + id + ' t='))
			.map((line) => line.match(/phase=(\w+)/)?.[1])
			.filter(Boolean);
		expect(phases.slice(-4)).toEqual(['connecting', 'waiting', 'generating', 'writing']);
		expect(events.some((line) => line.includes('Z debug local req='))).toBe(true);
		const summary = info.mock.calls
			.map(([line]) => String(line))
			.find((line) => line.includes('headers='));
		expect(summary).toMatch(
			/model=e\/m attempt=1 headers=\d+ms body=\d+ms start=\d+ms first=\d+ms/
		);
		expect(JSON.stringify([...events, ...info.mock.calls])).not.toContain('private-fragment');
		debug.mockRestore();
		info.mockRestore();
	});

	it('stops a turn at once, the request it sent closing, its questions answered no', async () => {
		const k = await page();
		let closed = false;
		network({
			[`${E}/models`]: () => listed(['m']),
			[`${E}/chat/completions`]: (_, init) =>
				new Promise((_resolve, reject) =>
					init.signal!.addEventListener('abort', () => {
						closed = true;
						reject(init.signal!.reason);
					})
				)
		});
		await k.run(WITH_E, 'user');
		const id = await k.say('go');
		await vi.waitFor(() => expect(k.sync.turnOf(id)?.phase).toBe('connecting'));
		k.stop(id);
		expect(k.app.conversations[0].turn).toBeUndefined();
		expect(k.last(id).error).toBe('Stopped');
		expect(closed).toBe(true);
	});

	it('tells why an endpoint gives no answer the page may read, and one that hangs past its seconds', async () => {
		const k = await page();
		network({});
		await k.run(`${WITH_E}\nset endpoints timeout e 0.1`, 'user');
		const id = await k.say('go');
		await k.over(id);
		expect(k.last(id).error).toBe(
			`${E} does not answer: a network or CORS failure, or a redirect -> set endpoints url <name> <url>`
		);
		vi.stubGlobal(
			'fetch',
			(_: string, init: RequestInit) =>
				new Promise((_resolve, reject) =>
					init.signal!.addEventListener('abort', () => reject(init.signal!.reason))
				)
		);
		await k.send('again');
		await k.over(id);
		expect(k.last(id).error).toContain(`${E} does not answer: nothing within 0.1 s`);
	});

	it('adds to a request the headers a browser needs of its protocol, unless the endpoint names them', async () => {
		const k = await page();
		const sent = network({});
		await k.run(
			'set endpoints url a http://a/v1\nset endpoints protocol a messages\nset model a/m',
			'user'
		);
		const id = await k.say('go');
		await k.over(id);
		const listed = sent.find((r) => r.url.startsWith('http://a/v1/models'))!;
		const named = 'anthropic-dangerous-direct-browser-access';
		expect((listed.init.headers as Record<string, string>)[named]).toBe('true');
		await k.run(`set endpoints headers a "${named}: no"`, 'user');
		await k.send('again');
		await k.over(id);
		expect((sent.at(-1)!.init.headers as Record<string, string>)[named]).toBe('no');
	});

	it('sends a turn through the route of a proxy, with the key of the KiSS server and never that of the item', async () => {
		const k = await page();
		const kiss = mcp({ resources: () => [{ uri: 'kiss:proxy/e', _meta: { 'kiss/keyed': true } }] });
		const sent = network({
			'http://k/mcp': (req) => kiss.answer(req),
			'http://k/proxy/e/models': () => listed(['m']),
			'http://k/proxy/e/chat/completions': () => streamed([{ content: 'through' }])
		});
		await k.run('set mcp url k http://k/mcp\nset mcp key k K', 'user');
		await k.run('set endpoints key e sk-own\nset endpoints proxy e k\nset model e/m', 'user');
		const id = await k.say('go');
		await k.over(id);
		expect(k.last(id).rounds.at(-1)?.text).toBe('through');
		const asked = sent.find((r) => r.url === 'http://k/proxy/e/chat/completions')!;
		expect((asked.init.headers as Record<string, string>).Authorization).toBe('Bearer K');
		expect(JSON.stringify(sent)).not.toContain('sk-own');
	});

	it('reaches an MCP server at a url relative to the page, calls its tool once the user lets it, always opening it for good, and shows the call by the item of that tool', async () => {
		const k = await page('set mcp url near mcp');
		const near = mcp({
			tools: [{ name: 'echo' }],
			call: (_, args) => ({ content: [{ type: 'text', text: `pong ${args.say}` }] }),
			info: { title: 'KiSS Operating System', description: 'server near 1 on linux' }
		});
		network({
			...endpoint([calling('echo', { say: 'hi' })]),
			[new URL('mcp', location.href).href]: (req) => near.answer(req)
		});
		await k.run(`${WITH_E}\nset tools use near/echo ask`, 'user');
		const id = await k.say('go');
		await vi.waitFor(() => expect(k.askOf(id)?.kind).toBe('grant'));
		const ask = k.askOf(id)!;
		if (ask.kind === 'grant') ask.settle(ALWAYS);
		await k.over(id);
		expect(k.settings.get('tools use', 'near/echo')).toBe('always');
		expect(k.last(id).rounds[0].calls[0]).toMatchObject({
			name: 'echo',
			ok: true,
			result: 'pong hi'
		});
		const { display } = await import('../src/rendering/display.svelte.js');
		await vi.waitFor(() => expect(display.items).toEqual({ config: 'config', echo: 'near/echo' }));
		expect((await k.run('show version', 'user')).text).toContain('! server near 1 on linux');
	});

	it('asks each call of a round in its turn, the yes to one answering no other', async () => {
		const k = await page();
		const two = {
			tool_calls: [0, 1].map((index) => ({
				index,
				id: `c${index}`,
				function: {
					name: 'config',
					arguments: JSON.stringify({ description: 'the version', lines: 'show version' })
				}
			}))
		};
		network(endpoint([two], [{ content: 'done' }]));
		await k.run(`${WITH_E}\nset tools use config ask`, 'user');
		const id = await k.say('go');
		await vi.waitFor(() => expect(k.askOf(id)?.kind).toBe('grant'));
		const first = k.askOf(id)!;
		if (first.kind === 'grant') first.settle(ONCE);
		// the second call asks in its turn, and waits for its own answer
		await vi.waitFor(() => expect(k.askOf(id) && k.askOf(id) !== first).toBeTruthy());
		await new Promise((r) => setTimeout(r, 50));
		const second = k.askOf(id)!;
		expect(second?.kind).toBe('grant');
		if (second.kind === 'grant') second.settle(ONCE);
		await k.over(id);
		expect(k.last(id).rounds[0].calls.map((c) => c.ok)).toEqual([true, true]);
	});

	it('asks the user the key an MCP server takes no request without, again while the key is wrong', async () => {
		const k = await page();
		const locked = mcp({ key: 'right' });
		network({ 'http://l/mcp': (req) => locked.answer(req) });
		await k.run('set mcp url l http://l/mcp\nset system-prompt unsaved', 'user');
		const asked: string[] = [];
		const notes: (string | undefined)[] = [];
		const unlocking = k.unlock();
		for (const key of ['wrong', 'right']) {
			await vi.waitFor(() => expect(k.app.asks).toHaveLength(1));
			const [ask] = k.app.asks;
			if (ask.kind !== 'secret') throw new Error('no key asked');
			asked.push(ask.key);
			notes.push(ask.note);
			ask.settle(key);
			await vi.waitFor(() => expect(k.app.asks).toEqual([]));
		}
		await unlocking;
		expect(asked).toEqual(['mcp key l', 'mcp key l']);
		// the card tells why it asks, and where the key goes
		expect(notes).toEqual([
			'The server l takes no request without its key\nIt is sent to http://l/mcp',
			'The server l refused that key\nIt is sent to http://l/mcp'
		]);
		expect(k.settings.reveal('mcp key', 'l')).toBe('right');
		expect(k.app.conversations).toEqual([]);
		// the browser keeps the server that took its key, typed once, and nothing
		// else the running configuration leaves unsaved
		expect((await k.run('show startup-config', 'user')).text).toBe(
			'! mcp key l is set\nset mcp url l http://l/mcp'
		);
	});

	it('tells where a key goes as the whole address a url relative to the page names', async () => {
		const k = await page();
		network({});
		const notes: (string | undefined)[] = [];
		const secret = async (_: string, note?: string) => (notes.push(note), 'k');
		await k.run('set mcp url r r/mcp\nset mcp key r', 'user', { secret });
		expect(notes).toEqual([`It is sent to ${location.origin}/r/mcp`]);
	});

	it('keeps no key of a server that answers anything but its tools once it has it', async () => {
		const k = await page();
		// down, or answering what is no list of tools
		const answers = [
			() => new Response('down', { status: 500 }),
			() => Response.json({ jsonrpc: '2.0', id: 1, result: {} }),
			() => Response.json({ jsonrpc: '2.0', id: 1, result: { tools: 'oops' } })
		];
		for (const [i, answer] of answers.entries()) {
			const url = `http://l${i}/mcp`;
			network({
				[url]: (req) =>
					req.headers.get('authorization') ? answer() : new Response('no key', { status: 401 })
			});
			await k.run(`set mcp url l${i} ${url}`, 'user');
			const unlocking = k.unlock();
			await vi.waitFor(() => expect(k.app.asks).toHaveLength(1));
			const [ask] = k.app.asks;
			if (ask.kind !== 'secret') throw new Error('no key asked');
			ask.settle('typed');
			await unlocking;
			expect((await k.run('show startup-config', 'user')).text).not.toContain('mcp');
			await k.run(`no mcp url l${i}\nno mcp key l${i}`, 'user');
		}
	});

	it('keeps the url and the key of a server in one write, both or neither', async () => {
		const k = await page();
		const locked = mcp({ key: 'right' });
		network({ 'http://l/mcp': (req) => locked.answer(req) });
		await k.run('set mcp url l http://l/mcp', 'user');
		// the browser takes one write of the configurations, then no other
		const real = localStorage;
		let writes = 0;
		vi.stubGlobal('localStorage', {
			getItem: (key: string) => real.getItem(key),
			setItem: (key: string, value: string) => {
				if (key === storeName('configs') && ++writes > 1) throw new Error('quota');
				real.setItem(key, value);
			}
		});
		const errors = vi.spyOn(console, 'error').mockImplementation(() => {});
		const unlocking = k.unlock();
		await vi.waitFor(() => expect(k.app.asks).toHaveLength(1));
		const [ask] = k.app.asks;
		if (ask.kind !== 'secret') throw new Error('no key asked');
		ask.settle('right');
		await unlocking;
		vi.stubGlobal('localStorage', real);
		errors.mockRestore();
		// what the browser holds for the next start: the server whole, in the
		// one write it took
		const kept = localStorage.getItem(storeName('configs')) ?? '';
		expect(writes).toBe(1);
		expect(kept).toContain('mcp url l');
		expect(kept).toContain('mcp key l');
	});

	it('keeps no server named anew while it answered for the one it was', async () => {
		const k = await page();
		const locked = mcp({ key: 'right' });
		network({
			'http://l/mcp': async (req) => {
				// its url changes while it lists its tools with the key typed
				const { method } = await req.clone().json();
				if (req.headers.get('authorization') && method === 'tools/list')
					await k.run('set mcp url l http://other/mcp', 'user');
				return locked.answer(req);
			}
		});
		await k.run('set mcp url l http://l/mcp', 'user');
		const unlocking = k.unlock();
		await vi.waitFor(() => expect(k.app.asks).toHaveLength(1));
		const [ask] = k.app.asks;
		if (ask.kind !== 'secret') throw new Error('no key asked');
		ask.settle('right');
		await unlocking;
		expect((await k.run('show startup-config', 'user')).text).not.toContain('mcp');
	});

	it('keeps no key its server did not take', async () => {
		const k = await page();
		const locked = mcp({ key: 'right' });
		network({ 'http://l/mcp': (req) => locked.answer(req) });
		await k.run('set mcp url l http://l/mcp', 'user');
		const unlocking = k.unlock();
		for (const key of ['wrong', null]) {
			await vi.waitFor(() => expect(k.app.asks).toHaveLength(1));
			const [ask] = k.app.asks;
			if (ask.kind !== 'secret') throw new Error('no key asked');
			ask.settle(key);
			await vi.waitFor(() => expect(k.app.asks).toEqual([]));
		}
		await unlocking;
		expect((await k.run('show startup-config', 'user')).text).not.toContain('mcp');
	});

	it('asks again the key its server refuses for, by a click on how it stands, and keeps it as one typed as it started', async () => {
		const k = await page();
		const locked = mcp({ key: 'right' });
		network({ 'http://l/mcp': (req) => locked.answer(req) });
		await k.run('set mcp url l http://l/mcp', 'user');
		// a page that stands well attaches or detaches, whatever a server refuses
		k.app.link = { attached: false, problem: '' };
		await k.toggle();
		expect(k.app.asks).toEqual([]);
		k.app.link = { attached: true, problem: 'http://l/mcp refuses: the key is missing or wrong' };
		const asking = k.toggle();
		await vi.waitFor(() => expect(k.app.asks).toHaveLength(1));
		const [ask] = k.app.asks;
		if (ask.kind !== 'secret') throw new Error('no key asked');
		ask.settle('right');
		expect(await asking).toBe(true);
		expect(k.settings.reveal('mcp key', 'l')).toBe('right');
		expect((await k.run('show startup-config', 'user')).text).toContain('! mcp key l is set');
		// a page whose servers take its keys attaches or detaches
		k.app.link = { attached: false, problem: 'down' };
		await k.toggle();
		expect(k.app.asks).toEqual([]);
	});

	it('stops the turn of a conversation a line erases, so no turn of a conversation gone holds the page', async () => {
		const k = await page();
		const local = await import('../src/lib/local.js');
		const lines = { description: 'blue', lines: 'set system-prompt blue' };
		network(endpoint([calling('config', lines)]));
		await k.run(`${WITH_E}\nset tools use config ask`, 'user');
		const id = await k.say('go');
		await vi.waitFor(() => expect(k.askOf(id)?.kind).toBe('grant'));
		const erased = await k.run(`erase ${id}`, 'user', { confirm: async () => true });
		expect(erased.text).toContain(`- ${id.slice(0, 8)}`);
		await vi.waitFor(() => expect(local.busy()).toBe(false));
		expect(k.app.conversations).toEqual([]);
		expect(k.app.asks).toEqual([]);
	});

	it('owes the browser a conversation it could not let go, until it lets it go', async () => {
		const k = await page();
		const local = await import('../src/lib/local.js');
		network(endpoint([{ content: 'hello' }]));
		await k.run(WITH_E, 'user');
		const id = await k.say('one');
		await k.over(id);
		await vi.waitFor(() => expect(browser.kept.has(id)).toBe(true));
		const errors = vi.spyOn(console, 'error').mockImplementation(() => {});
		vi.useFakeTimers({ toFake: ['setTimeout'] });
		browser.stuck = true;
		await k.remove([id]);
		await vi.waitFor(() => expect(errors).toHaveBeenCalled());
		expect(browser.kept.has(id)).toBe(true);
		// with nothing else changing on the page, it tries again by itself
		browser.stuck = false;
		await vi.advanceTimersByTimeAsync(0);
		expect(browser.kept.has(id)).toBe(true);
		await vi.advanceTimersByTimeAsync(local.KEEP_RETRY_MS);
		vi.useRealTimers();
		await vi.waitFor(() => expect(browser.kept.has(id)).toBe(false));
		errors.mockRestore();
		// and owes it no more: nothing is asked of the browser again
		const { host } = await import('../src/lib/shared.js');
		await vi.waitFor(() => expect(host.owed()).toEqual([]));
		expect(host.owed()).toEqual([]);
	});

	it('lets go a conversation a batch erased though another it erased went since', async () => {
		const k = await page();
		const local = await import('../src/lib/local.js');
		network(endpoint([{ content: 'hello' }, { content: 'hello' }]));
		await k.run(WITH_E, 'user');
		const one = await k.say('one');
		await k.over(one);
		const two = await k.say('two');
		await k.over(two);
		await k.remove([one]);
		local.erase([one, two]);
		expect(k.app.conversations).toEqual([]);
	});

	it('asks the browser once, then once at each pace, to let go what a batch erased', async () => {
		const k = await page();
		const local = await import('../src/lib/local.js');
		network(endpoint([{ content: 'hello' }, { content: 'hello' }, { content: 'hello' }]));
		await k.run(WITH_E, 'user');
		const ids: string[] = [];
		for (const text of ['one', 'two', 'three']) {
			ids.push(await k.say(text));
			await k.over(ids[ids.length - 1]);
		}
		await vi.waitFor(() => expect(browser.kept.size).toBe(3));
		const errors = vi.spyOn(console, 'error').mockImplementation(() => {});
		vi.useFakeTimers({ toFake: ['setTimeout'] });
		browser.stuck = true;
		local.erase(ids.slice(0, 2));
		await vi.advanceTimersByTimeAsync(0);
		expect(browser.refused).toBe(1);
		// the turns tended again, as when the turn of the line ends, ask the
		// browser nothing before the try
		local.tend();
		await vi.advanceTimersByTimeAsync(0);
		expect(browser.refused).toBe(1);
		// another erase refused meanwhile waits for the same try
		await k.remove([ids[2]]);
		await vi.advanceTimersByTimeAsync(0);
		expect(browser.refused).toBe(2);
		await vi.advanceTimersByTimeAsync(local.KEEP_RETRY_MS);
		expect(browser.refused).toBe(3);
		browser.stuck = false;
		await vi.advanceTimersByTimeAsync(local.KEEP_RETRY_MS);
		vi.useRealTimers();
		errors.mockRestore();
		expect(browser.kept.size).toBe(0);
	});

	it('keeps drafts for this tab across a reload, apart from the shared configuration', async () => {
		const { keep, draftOf } = await import('../src/lib/drafts.js');
		keep('one', 'mine');
		expect(localStorage.getItem(storeName('drafts'))).toBeNull();
		vi.resetModules();
		const reloaded = await import('../src/lib/drafts.js');
		expect(reloaded.draftOf('one')).toBe('mine');
		sessionStorage.clear();
		expect(draftOf('one')).toBe('');
	});

	it('lets a conversation go from the browser though the browser refuses to write the drafts', async () => {
		const k = await page();
		const id = await k.say('one');
		await k.over(id);
		await vi.waitFor(() => expect(browser.kept.has(id)).toBe(true));
		const real = sessionStorage;
		const errors = vi.spyOn(console, 'error').mockImplementation(() => {});
		vi.stubGlobal('sessionStorage', {
			getItem: (key: string) => real.getItem(key),
			setItem: (key: string, value: string) => {
				if (key === storeName('drafts')) throw new Error('quota');
				real.setItem(key, value);
			}
		});
		await k.remove([id]);
		await vi.waitFor(() => expect(browser.kept.has(id)).toBe(false));
		vi.stubGlobal('sessionStorage', real);
		expect(errors).toHaveBeenCalledWith(expect.stringContaining('quota'));
		errors.mockRestore();
	});

	it('takes what another tab stored of a conversation, and what it erased, storing neither', async () => {
		const k = await page();
		const id = await k.say('one');
		await k.over(id);
		const gone = await k.say('two');
		await k.over(gone);
		await vi.waitFor(() => expect(browser.kept.has(gone)).toBe(true));
		const theirs = { ...browser.kept.get(id), title: 'theirs' };
		browser.kept.set(id, theirs);
		browser.kept.delete(gone);
		const tab = new BroadcastChannel(storeName('library'));
		tab.postMessage([id, gone]);
		await vi.waitFor(() =>
			expect(k.app.conversations.map((c) => [c.id, c.title])).toEqual([[id, 'theirs']])
		);
		tab.close();
		expect(browser.kept.get(id)).toBe(theirs);
		expect(browser.kept.has(gone)).toBe(false);
	});

	it('leaves a conversation as another tab stored it since, and takes it so', async () => {
		const k = await page();
		const id = await k.say('one');
		await k.over(id);
		await vi.waitFor(() => expect(browser.kept.has(id)).toBe(true));
		const theirs = { ...browser.kept.get(id), title: 'theirs' };
		browser.kept.set(id, theirs);
		browser.theirs.add(id);
		await k.pin(id);
		await vi.waitFor(() => expect(k.app.conversations[0].title).toBe('theirs'));
		expect(k.app.conversations[0].pinned).toBeFalsy();
		expect(k.app.conversations[0].unwritten).toContain('another tab stored this conversation');
		expect(browser.kept.get(id)).toBe(theirs);
	});

	// a turn that asks to let a call of config go, in a conversation the
	// browser keeps
	const asking = async (k: Awaited<ReturnType<typeof page>>) => {
		const call = {
			tool_calls: [
				{
					index: 0,
					id: 'c0',
					function: {
						name: 'config',
						arguments: JSON.stringify({
							description: 'the prompt',
							lines: 'set system-prompt changed'
						})
					}
				}
			]
		};
		network(endpoint([call], [{ content: 'done' }]));
		await k.run(`${WITH_E}\nset tools use config ask`, 'user');
		const id = await k.say('go');
		await vi.waitFor(() => expect(k.askOf(id)?.kind).toBe('grant'));
		await vi.waitFor(() => expect(browser.kept.has(id)).toBe(true));
		return id;
	};

	it('goes on with the turn of a conversation another tab pinned, the pin kept', async () => {
		const k = await page();
		const id = await asking(k);
		browser.kept.set(id, { ...browser.kept.get(id), pinned: true });
		const tab = new BroadcastChannel(storeName('library'));
		tab.postMessage([id]);
		await vi.waitFor(() => expect(k.app.conversations[0].pinned).toBe(true));
		tab.close();
		const ask = k.askOf(id);
		expect(ask?.kind).toBe('grant');
		if (ask?.kind === 'grant') ask.settle(ONCE);
		await k.over(id);
		expect(k.last(id).rounds[0].calls.map((c) => c.ok)).toEqual([true]);
		expect(k.last(id).rounds[1].text).toBe('done');
		await vi.waitFor(() => expect(JSON.stringify(browser.kept.get(id))).toContain('"text":"done"'));
		expect((browser.kept.get(id) as Conversation).pinned).toBe(true);
	});

	it('runs no call before the browser keeps it, over what another tab stored unheard', async () => {
		const k = await page();
		const id = await asking(k);
		browser.kept.set(id, { ...browser.kept.get(id), pinned: true });
		browser.theirs.add(id);
		// what the browser keeps of the conversation once the call ran, as the
		// model is asked again
		let kept = '';
		network({
			[`${E}/models`]: () => listed(['m']),
			[`${E}/chat/completions`]: () => {
				kept = JSON.stringify(browser.kept.get(id));
				return streamed([{ content: 'done' }]);
			}
		});
		const ask = k.askOf(id);
		if (ask?.kind === 'grant') ask.settle(ONCE);
		await k.over(id);
		expect(kept).toContain('"pinned":true');
		expect(kept).toContain('system-prompt changed');
		expect(k.last(id).rounds[0].calls.map((c) => c.ok)).toEqual([true]);
		await vi.waitFor(() => expect(JSON.stringify(browser.kept.get(id))).toContain('"text":"done"'));
		expect((browser.kept.get(id) as Conversation).pinned).toBe(true);
		expect(k.app.conversations[0].unwritten).toBeUndefined();
		expect((await k.run('show running-config', 'user')).text).toContain('system-prompt changed');
	});

	it('stops a turn the browser never keeps the call of, the call not run', async () => {
		const k = await page();
		const id = await asking(k);
		browser.theirs.add(id);
		browser.stubborn = true;
		const ask = k.askOf(id);
		if (ask?.kind === 'grant') ask.settle(ONCE);
		await k.over(id);
		expect((await k.run('show running-config', 'user')).text).not.toContain('system-prompt');
		expect(k.app.conversations[0].unwritten).toContain('another tab stored this conversation');
	});

	it('runs no call of a conversation another tab stored that the browser does not read back', async () => {
		const k = await page();
		const id = await asking(k);
		browser.theirs.add(id);
		browser.unread = true;
		const errors = vi.spyOn(console, 'error').mockImplementation(() => {});
		const ask = k.askOf(id);
		if (ask?.kind === 'grant') ask.settle(ONCE);
		await k.over(id);
		expect(errors.mock.calls.flat().join()).toContain('the transaction was aborted');
		errors.mockRestore();
		expect((await k.run('show running-config', 'user')).text).not.toContain('system-prompt');
		expect(k.app.conversations[0].unwritten).toContain('another tab stored this conversation');
	});

	it('tells the other tabs the conversations it stored', async () => {
		const k = await page();
		const tab = new BroadcastChannel(storeName('library'));
		const told: string[][] = [];
		tab.onmessage = (e) => told.push(e.data);
		const id = await k.say('one');
		await k.over(id);
		await vi.waitFor(() => expect(told.flat()).toContain(id));
		tab.close();
	});

	it('lets a conversation go from the page, the browser and the URL, its draft with it', async () => {
		const k = await page();
		const { draftOf, keep } = await import('../src/lib/drafts.js');
		const id = await k.say('one');
		await k.over(id);
		await vi.waitFor(() => expect(browser.kept.has(id)).toBe(true));
		k.open(id);
		keep(id, 'half typed');
		await k.remove([id]);
		expect(k.app.conversations).toEqual([]);
		expect(k.app.current).toBeNull();
		expect(location.hash).toBe('');
		expect(draftOf(id)).toBe('');
		await vi.waitFor(() => expect(browser.kept.has(id)).toBe(false));
	});

	it('tells under its thread a conversation the browser does not store, until it stores it again, a call never reaching its tool while it is not', async () => {
		const k = await page();
		const lines = { description: 'blue', lines: 'set system-prompt blue' };
		network(endpoint([calling('config', lines)]));
		await k.run(WITH_E, 'user');
		// the browser stores the conversation but while it holds a call sent
		browser.full = 'Stopped before it answered';
		const id = await k.say('one');
		await k.over(id);
		expect(k.last(id).rounds[0].calls[0]).toMatchObject({
			ok: false,
			result: 'The conversation is not written: the quota is spent'
		});
		expect(k.settings.get('system-prompt')).toBe('');
		await vi.waitFor(() => expect(k.app.conversations[0].unwritten).toBeUndefined());
		browser.full = '"pinned":true';
		await k.pin(id);
		await vi.waitFor(() => expect(k.app.conversations[0].unwritten).toBe('the quota is spent'));
		browser.full = null;
		await k.send('/show conversation');
		await vi.waitFor(() => expect(k.app.conversations[0].unwritten).toBeUndefined());
		expect((browser.kept.get(id) as Conversation).pinned).toBe(true);
	});

	it('attaches once the turn of the line that attaches it left, keeps as a draft a line its server does not take, and shows its own conversations again once it detaches', async () => {
		const k = await page();
		vi.stubGlobal(
			'WebSocket',
			class {
				close() {}
			}
		);
		await k.run('set mcp url backend http://kiss/mcp', 'user');
		await k.run('detach', 'user');
		const id = await k.say('mine');
		await k.over(id);
		await k.send('/attach');
		await vi.waitFor(() => expect(k.sync.attached()).toBe(true));
		expect(k.app.conversations).toEqual([]);
		// a line its server does not take stays the draft of where it was typed
		const { NEW_DRAFT, draftOf, keep } = await import('../src/lib/drafts.js');
		vi.stubGlobal('fetch', vi.fn().mockRejectedValue(new Error('down')));
		expect(await k.send('kept for later')).toBe(false);
		expect(draftOf(NEW_DRAFT)).toBe('kept for later');
		expect(await k.send('typed since')).toBe(false);
		expect(draftOf(NEW_DRAFT)).toBe('kept for later');
		keep(NEW_DRAFT, '');
		await k.send('/detach');
		expect(k.sync.attached()).toBe(false);
		expect(k.app.conversations.map((c) => c.id)).toEqual([id]);
		expect(k.app.conversations[0].entries.at(-1)).toMatchObject({ role: 'cli', input: 'attach' });
	});
});
