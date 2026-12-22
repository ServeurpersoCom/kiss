import { afterEach, describe, expect, it, vi } from 'vitest';
import { ATTACHED_STORAGE_KEY, NEWLINE, storeName } from '../src/lib/config.js';
import { app } from '../src/lib/app.svelte.js';
import { restore, send, edit, dismiss, stop } from '../src/lib/state.svelte.js';
import * as local from '../src/lib/local.js';
import { run } from '../src/engine/host.js';
import {
	SYNC_RETRY_MS,
	SYNC_SILENCE_MS,
	act,
	attach,
	attached,
	home,
	serve,
	follow,
	turnOf
} from '../src/lib/sync.js';

// the browser database stays out: the conversations live in the page alone
vi.mock('../src/lib/db.js', () => ({
	listConversations: async () => [],
	keepConversations: async () => [],
	takeConversations: async () => ({ files: [], gone: [] })
}));

// the configuration that runs names the KiSS server backend, with its key
// and the headers given, which a page neither attached nor detached attaches
// to, or names none
async function config(backend: boolean, headers = ''): Promise<void> {
	const lines = backend
		? [
				'set mcp url backend http://kiss/mcp',
				'set mcp key backend k',
				headers ? `set mcp headers backend '${headers}'` : 'no mcp headers backend'
			]
		: ['no mcp backend'];
	await run(lines.join(NEWLINE), 'user');
}

const conversation = (id: string, title: string, updated: number) => ({
	id,
	title,
	updated,
	leaf: `${id}-a`,
	entries: [
		{ role: 'user' as const, text: 'hi', id: `${id}-u`, parent: null, time: updated },
		{ role: 'assistant' as const, rounds: [], id: `${id}-a`, parent: `${id}-u`, time: updated }
	]
});

// a server whose stream, a WebSocket, gives the events the test pushes, and
// what the page sent it: each stream it opened, with the headers of its first
// message, and each action
function server() {
	const sent: { url: string; init?: RequestInit; first?: Record<string, string> }[] = [];
	let say: (data: string) => void = () => {};
	let refuse: (reason: string) => void = () => {};
	class Socket {
		onopen?: () => void;
		onmessage?: (m: { data: string }) => void;
		onclose?: (e: { code: number; reason: string }) => void;
		private opened: (typeof sent)[number];
		constructor(url: URL) {
			this.opened = { url: String(url) };
			sent.push(this.opened);
			say = (data) => this.onmessage?.({ data });
			refuse = (reason) => this.onclose?.({ code: 1008, reason });
			queueMicrotask(() => this.onopen?.());
		}
		send(data: string) {
			this.opened.first ??= JSON.parse(data);
		}
		close() {
			queueMicrotask(() => this.onclose?.({ code: 1000, reason: '' }));
		}
	}
	vi.stubGlobal('WebSocket', Socket);
	// the actions alone are kept: the page asks the server for its tools too,
	// as an MCP server, each time the configuration names it
	vi.stubGlobal('fetch', async (url: URL, init?: RequestInit) => {
		if (String(url).includes('/conversations/')) sent.push({ url: String(url), init });
		return new Response(JSON.stringify({ id: 'n' }), {
			headers: { 'content-type': 'application/json' }
		});
	});
	return {
		sent,
		push: (e: object) => say(JSON.stringify(e)),
		say: (data: string) => say(data),
		refuse: (reason: string) => refuse(reason)
	};
}

// the moment of the server as the first event of a stream gives it
const NOW = 1_760_000_000_000;

afterEach(async () => {
	localStorage.clear();
	sessionStorage.clear();
	await config(false);
	follow();
	vi.unstubAllGlobals();
});

describe('the conversations of a KiSS server', () => {
	it('follow the stream: every one, each change whole, what a turn grows, a call running, the turn, one gone', async () => {
		const s = server();
		const turn = {
			id: 'turn-a',
			entry: 'a-a',
			round: 2,
			phase: 'writing',
			name: '',
			status: 0,
			attempt: 0,
			attempts: 0,
			since: NOW - 1500,
			first: NOW - 1000,
			last: NOW - 200,
			tokens: 9
		};
		app.conversations = [];
		await config(true);
		follow();
		await vi.waitFor(() => expect(s.sent[0]?.url).toBe('ws://kiss/conversations/events'));
		await vi.waitFor(() => expect(s.sent[0].first?.Authorization).toBe('Bearer k'));
		s.push({
			set: [],
			value: {
				protocol: 2,
				now: NOW,
				conversations: [conversation('a', 'A', 1), conversation('b', 'B', 2)]
			}
		});
		await vi.waitFor(() => expect(app.conversations.map((c) => c.id)).toEqual(['b', 'a']));
		expect(attached()).toBe(true);
		s.push({ set: ['a', 'updated'], value: 3 });
		await vi.waitFor(() => expect(app.conversations.map((c) => c.id)).toEqual(['a', 'b']));

		s.push({ set: ['a', 'turn'], value: turn });
		s.push({ add: ['a', 'entries', 1, 'rounds'], value: { reasoning: '', text: '', calls: [] } });
		s.push({ add: ['a', 'entries', 1, 'rounds', 0, 'text'], text: 'Hel' });
		s.push({ add: ['a', 'entries', 1, 'rounds', 0, 'text'], text: 'lo' });
		await vi.waitFor(() => expect(app.replies.a?.rounds[0]?.text).toBe('Hello'));
		// the output a running call gives, its result not there yet
		s.push({
			add: ['a', 'entries', 1, 'rounds', 0, 'calls'],
			value: { id: 'c1', name: 'bash', args: '{}' }
		});
		s.push({ add: ['a', 'entries', 1, 'rounds', 0, 'calls', 0, 'result'], text: '1\n' });
		s.push({ add: ['a', 'entries', 1, 'rounds', 0, 'calls', 0, 'result'], text: '2\n' });
		await vi.waitFor(() => expect(app.replies.a?.rounds[0]?.calls[0]?.result).toBe('1\n2\n'));
		// the moments of the server read on the clock of the page, its moment
		// NOW the time the first event came
		const p = turnOf('a')!;
		expect([p.round, p.phase, p.tokens, p.last - p.first]).toEqual([2, 'writing', 9, 800]);
		expect(performance.now() - p.since).toBeGreaterThanOrEqual(1500);
		expect(performance.now() - p.since).toBeLessThan(2500);
		expect(app.replies.a).toBe(app.conversations.find((c) => c.id === 'a')!.entries[1]);
		// a round whose endpoint counts its tokens itself tells none meanwhile
		s.push({ set: ['a', 'turn'], value: { ...turn, tokens: null } });
		await vi.waitFor(() => expect(turnOf('a')!.tokens).toBeNaN());

		s.push({ set: ['a', 'turn'], value: null });
		await vi.waitFor(() => expect('a' in app.replies).toBe(false));
		expect(turnOf('a')).toBeUndefined();
		s.push({ set: ['a', 'title'], value: 'A2' });
		s.push({ set: ['a', 'pinned'], value: true });
		await vi.waitFor(() =>
			expect(app.conversations[0]).toMatchObject({ id: 'a', title: 'A2', pinned: true })
		);
		s.push({ set: ['a', 'pinned'], value: null });
		await vi.waitFor(() => expect('pinned' in app.conversations[0]).toBe(false));
		s.push({ set: ['b'], value: null });
		await vi.waitFor(() => expect(app.conversations.map((c) => c.id)).toEqual(['a']));
	});

	it('hold why the server does not write a conversation, until it writes it again', async () => {
		const s = server();
		app.conversations = [];
		await config(true);
		follow();
		s.push({ set: [], value: { protocol: 2, now: 0, conversations: [conversation('a', 'A', 1)] } });
		s.push({ set: ['a', 'unwritten'], value: 'disk full' });
		await vi.waitFor(() => expect(app.conversations[0]?.unwritten).toBe('disk full'));
		s.push({ set: ['a', 'unwritten'], value: null });
		await vi.waitFor(() => expect('unwritten' in app.conversations[0]).toBe(false));
	});

	it('ask what a turn of the server asks, the answer going to the server, the question leaving with it', async () => {
		const s = server();
		app.conversations = [];
		app.asks = [];
		await config(true);
		follow();
		s.push({ set: [], value: { protocol: 2, now: 0, conversations: [conversation('a', 'A', 1)] } });
		const request = { kind: 'call', tool: 'web_search_exa', args: '{"q":"x"}', question: 1 };
		s.push({ set: ['a', 'asking'], value: request });
		await vi.waitFor(() => expect(app.asks.map((q) => q.from)).toEqual(['a']));
		const ask = app.asks[0];
		expect(ask.kind === 'grant' && ask.request).toEqual(request);
		if (ask.kind === 'grant') ask.settle('always');
		await vi.waitFor(() =>
			expect(s.sent.some((r) => r.url.endsWith('/conversations/answer'))).toBe(true)
		);
		const post = s.sent.find((r) => r.url.endsWith('/conversations/answer'))!;
		expect(JSON.parse(String(post.init?.body))).toEqual({
			id: 'a',
			question: 1,
			verdict: 'always'
		});
		s.push({ set: ['a', 'asking'], value: null });
		s.push({ set: ['a', 'asking'], value: { ...request, question: 2 } });
		await vi.waitFor(() => expect(app.asks.length).toBe(1));
		s.push({ set: ['a', 'asking'], value: null });
		await vi.waitFor(() => expect(app.asks).toEqual([]));
	});

	it('targets the turn whose queue the page sees and never restores a lost steering acknowledgement', async () => {
		const { draftOf } = await import('../src/lib/drafts.js');
		const s = server();
		await config(true);
		follow();
		const c = conversation('a', 'A', 1);
		location.hash = 'a';
		s.push({ set: [], value: { protocol: 2, now: NOW, conversations: [c] } });
		const turn = {
			id: 'first',
			entry: 'a-a',
			round: 1,
			phase: 'writing',
			name: '',
			status: 0,
			attempt: 0,
			attempts: 0,
			since: NOW,
			first: null,
			last: null,
			tokens: 0
		};
		s.push({ set: ['a', 'turn'], value: turn });
		s.push({ set: ['a', 'waiting'], value: [{ id: 'w', text: 'one' }] });
		await vi.waitFor(() => expect(app.current?.turn?.id).toBe('first'));
		await send('two');
		await edit('w', 'changed');
		await dismiss('w');
		stop('a');
		expect(s.sent.filter((x) => x.init?.body).map((x) => JSON.parse(String(x.init?.body)))).toEqual(
			[
				{ id: 'a', turn: 'first', text: 'two' },
				{ id: 'a', turn: 'first', entry: 'w', text: 'changed' },
				{ id: 'a', turn: 'first', entry: 'w' },
				{ id: 'a', turn: 'first' }
			]
		);
		const errors = vi.spyOn(console, 'error').mockImplementation(() => {});
		vi.stubGlobal('fetch', async () => {
			throw new TypeError('offline');
		});
		expect(await send('uncertain')).toBe(false);
		expect(draftOf('a')).toBe('');
		s.push({ set: ['a'], value: c });
		const sent = send('gone');
		s.push({ set: ['a'], value: null });
		expect(await sent).toBe(false);
		expect(draftOf('a')).toBe('');
		errors.mockRestore();
		history.replaceState(null, '', location.pathname);
	});

	it('keep the drafts of the conversations of the page while a conversation of the server goes', async () => {
		const { draftOf, keep } = await import('../src/lib/drafts.js');
		const s = server();
		app.conversations = [];
		keep('of-the-page', 'half typed');
		keep('a', 'to the server');
		await config(true);
		follow();
		s.push({ set: [], value: { protocol: 2, now: 0, conversations: [conversation('a', 'A', 1)] } });
		await vi.waitFor(() => expect(app.conversations).toHaveLength(1));
		s.push({ set: ['a'], value: null });
		await vi.waitFor(() => expect(app.conversations).toHaveLength(0));
		expect(draftOf('a')).toBe('');
		expect(draftOf('of-the-page')).toBe('half typed');
	});

	it('leave as it stands the question of a conversation the server sends whole, or sends again with all of them', async () => {
		const s = server();
		app.conversations = [];
		app.asks = [];
		await config(true);
		follow();
		const whole = { protocol: 2, now: 0, conversations: [conversation('a', 'A', 1)] };
		s.push({ set: [], value: whole });
		const request = { kind: 'call', tool: 'bash', args: '{}', question: 1 };
		s.push({ set: ['a', 'asking'], value: request });
		await vi.waitFor(() => expect(app.asks).toHaveLength(1));
		const [shown] = app.asks;
		const said = (events: object[]) => s.say(events.map((e) => JSON.stringify(e)).join('\n'));
		// a pin leaves the question in place, as does a replacement tree
		s.push({ set: ['a', 'pinned'], value: true });
		expect(app.asks[0]).toBe(shown);
		said([
			{ set: ['a'], value: conversation('a', 'A', 1) },
			{ set: ['a', 'asking'], value: request }
		]);
		expect(app.asks).toEqual([shown]);
		expect(app.asks[0]).toBe(shown);
		// the stream opened anew sends every conversation, then the question
		said([
			{ set: [], value: whole },
			{ set: ['a', 'asking'], value: request }
		]);
		expect(app.asks[0]).toBe(shown);
		// gone with all of them, it leaves
		said([{ set: [], value: whole }]);
		expect(app.asks).toEqual([]);
		// as does the one of a conversation that comes no more
		s.push({ set: ['a', 'asking'], value: { ...request, question: 2 } });
		expect(app.asks).toHaveLength(1);
		said([{ set: [], value: { ...whole, conversations: [] } }]);
		expect(app.asks).toEqual([]);
	});

	it('keep no clock of a turn for a conversation the server sends whole without one', async () => {
		const s = server();
		app.conversations = [];
		await config(true);
		follow();
		s.push({ set: [], value: { protocol: 2, now: 0, conversations: [conversation('a', 'A', 1)] } });
		const turn = {
			id: 'turn-a',
			entry: 'a-a',
			round: 1,
			phase: 'writing',
			name: '',
			status: '',
			attempt: 0,
			attempts: 0,
			since: 0,
			first: null,
			last: null,
			tokens: 0,
			generation: 0
		};
		s.push({ set: ['a', 'turn'], value: turn });
		await vi.waitFor(() => expect(turnOf('a')).toBeDefined());
		s.push({ set: ['a'], value: conversation('a', 'A', 1) });
		expect(turnOf('a')).toBeUndefined();
	});

	it('let go what it kept of a conversation erased while the stream was cut', async () => {
		const { draftOf, keep } = await import('../src/lib/drafts.js');
		const s = server();
		app.conversations = [];
		await config(true);
		follow();
		const whole = { protocol: 2, now: 0, conversations: [conversation('a', 'A', 1)] };
		s.push({ set: [], value: whole });
		await vi.waitFor(() => expect(app.conversations).toHaveLength(1));
		keep('a', 'half typed');
		keep('of-the-page', 'kept');
		history.pushState(null, '', '#a');
		s.push({ set: [], value: { ...whole, conversations: [] } });
		expect(draftOf('a')).toBe('');
		expect(draftOf('of-the-page')).toBe('kept');
		expect(location.hash).toBe('');
	});

	it('ask again a question whose answer did not reach the server, which still asks it', async () => {
		const s = server();
		app.conversations = [];
		app.asks = [];
		await config(true);
		follow();
		s.push({ set: [], value: { protocol: 2, now: 0, conversations: [conversation('a', 'A', 1)] } });
		const request = { kind: 'call', tool: 'web_search_exa', args: '{"q":"x"}', question: 1 };
		s.push({ set: ['a', 'asking'], value: request });
		await vi.waitFor(() => expect(app.asks.map((q) => q.from)).toEqual(['a']));
		const errors = vi.spyOn(console, 'error').mockImplementation(() => {});
		const taking = globalThis.fetch;
		vi.stubGlobal('fetch', vi.fn().mockRejectedValue(new Error('down')));
		const [ask] = app.asks;
		if (ask.kind === 'grant') ask.settle('once');
		await vi.waitFor(() => expect(errors).toHaveBeenCalled());
		vi.stubGlobal('fetch', taking);
		await vi.waitFor(() => expect(app.asks.map((q) => q.from)).toEqual(['a']));
		const [again] = app.asks;
		if (again.kind === 'grant') again.settle('once');
		await vi.waitFor(() =>
			expect(s.sent.some((r) => r.url.endsWith('/conversations/answer'))).toBe(true)
		);
		errors.mockRestore();
	});

	it('ask the next question of a turn the server asks once the one before it settled, unseen by the page', async () => {
		const s = server();
		app.conversations = [];
		app.asks = [];
		await config(true);
		follow();
		s.push({ set: [], value: { protocol: 2, now: 0, conversations: [conversation('a', 'A', 1)] } });
		const call = (question: number) => ({ kind: 'call', tool: 'bash', args: '{}', question });
		s.push({ set: ['a', 'asking'], value: call(1) });
		await vi.waitFor(() => expect(app.asks.length).toBe(1));
		s.push({ set: ['a', 'asking'], value: call(2) });
		await vi.waitFor(() =>
			expect(app.asks.map((q) => q.kind === 'grant' && q.request)).toEqual([call(2)])
		);
		const ask = app.asks[0];
		if (ask.kind === 'grant') ask.settle('once');
		await vi.waitFor(() =>
			expect(s.sent.some((r) => r.url.endsWith('/conversations/answer'))).toBe(true)
		);
		const post = s.sent.find((r) => r.url.endsWith('/conversations/answer'))!;
		expect(JSON.parse(String(post.init?.body))).toEqual({ id: 'a', question: 2, verdict: 'once' });
	});

	it('fill a form a turn of the server asks field by field, the response going to the server, a form taken back asking no more', async () => {
		const s = server();
		app.conversations = [];
		app.asks = [];
		await config(true);
		follow();
		s.push({ set: [], value: { protocol: 2, now: 0, conversations: [conversation('a', 'A', 1)] } });
		const form = (fields: Record<string, string>, question: number) => ({
			kind: 'form',
			question,
			server: 'forge',
			input: {
				method: 'elicitation/create',
				params: {
					mode: 'form',
					message: 'Type it',
					requestedSchema: {
						type: 'object',
						properties: Object.fromEntries(Object.entries(fields).map(([k, type]) => [k, { type }]))
					}
				}
			}
		});
		s.push({
			set: ['a', 'asking'],
			value: form({ 'endpoints key hf': 'string', 'mcp url x': 'boolean' }, 1)
		});
		await vi.waitFor(() => expect(app.asks.map((q) => q.kind)).toEqual(['secret']));
		const typed = app.asks[0];
		expect(typed.kind === 'secret' && [typed.key, typed.note]).toEqual([
			'endpoints key hf of forge',
			'Type it'
		]);
		if (typed.kind === 'secret') typed.settle('hf_x');
		await vi.waitFor(() => expect(app.asks.map((q) => q.kind)).toEqual(['confirm']));
		const yes = app.asks[0];
		if (yes.kind === 'confirm') yes.settle(true);
		await vi.waitFor(() =>
			expect(s.sent.some((r) => r.url.endsWith('/conversations/answer'))).toBe(true)
		);
		const post = s.sent.find((r) => r.url.endsWith('/conversations/answer'))!;
		expect(JSON.parse(String(post.init?.body))).toEqual({
			id: 'a',
			question: 1,
			response: { action: 'accept', content: { 'endpoints key hf': 'hf_x', 'mcp url x': true } }
		});

		s.push({ set: ['a', 'asking'], value: null });
		s.push({ set: ['a', 'asking'], value: form({ one: 'string', two: 'string' }, 2) });
		await vi.waitFor(() => expect(app.asks.length).toBe(1));
		const first = app.asks[0];
		s.push({ set: ['a', 'asking'], value: null });
		await vi.waitFor(() => expect(app.asks).toEqual([]));
		if (first.kind === 'secret') first.settle('late');
		await new Promise((resolve) => setTimeout(resolve, 10));
		expect(app.asks).toEqual([]);
		expect(s.sent.filter((r) => r.url.endsWith('/conversations/answer')).length).toBe(1);
	});

	it('send the actions of the user to the server, the conversations of the page leaving as it attaches and coming back as it detaches', async () => {
		const s = server();
		const mine = conversation('m', 'M', 1);
		local.library.unpack(JSON.stringify({ kiss: 'conversations', conversations: [mine] }));
		home();
		expect(app.conversations.map((c) => c.id)).toEqual(['m']);
		await config(true);
		follow();
		expect(app.conversations).toEqual([]);
		// what changes in the browser meanwhile stays out of the page
		local.act('pin', { id: 'm', pinned: true });
		expect(app.conversations).toEqual([]);
		s.push({ set: [], value: { protocol: 2, now: 0, conversations: [conversation('a', 'A', 1)] } });
		await vi.waitFor(() => expect(app.conversations.length).toBe(1));
		expect(await act('send', { text: 'hi' })).toEqual({ id: 'n' });
		const post = s.sent.find((r) => r.url === 'http://kiss/conversations/send')!;
		expect(post.init?.method).toBe('POST');
		expect(JSON.parse(String(post.init?.body))).toEqual({ text: 'hi' });
		await config(false);
		follow();
		expect(attached()).toBe(false);
		expect(app.conversations).toEqual([{ ...mine, pinned: true }]);
		local.act('erase', { ids: ['m'] });
		expect(app.conversations).toEqual([]);
	});

	it('follow the server again once its headers change, its stream and its actions sending the new ones', async () => {
		const s = server();
		serve({ run: async () => ({ ok: true, text: '' }) });
		const streams = () => s.sent.filter((r) => r.url.endsWith('/conversations/events'));
		await config(true, 'X-Tag: one');
		follow();
		await vi.waitFor(() => expect(streams()[0]?.first?.['X-Tag']).toBe('one'));
		await config(true, 'X-Tag: one');
		follow();
		await config(true, 'X-Tag: two');
		follow();
		await vi.waitFor(() => expect(streams()[1]?.first?.['X-Tag']).toBe('two'));
		expect(streams().length).toBe(2);
		// a stream left before it opened sends nothing, the key least of all
		attach(false);
		attach(true);
		attach(false);
		attach(true);
		await vi.waitFor(() => expect(streams()[3]?.first?.['X-Tag']).toBe('two'));
		expect(streams()[2].first).toBeUndefined();
		expect(streams().length).toBe(4);
		await act('send', { text: 'hi' });
		const post = s.sent.find((r) => r.url === 'http://kiss/conversations/send')!;
		expect((post.init?.headers as Record<string, string>)['X-Tag']).toBe('two');
	});

	it('run the lines the server asks of the pages, what they answer going to the server with the secrets of the page sealed', async () => {
		const s = server();
		await run(
			'set endpoints url local http://local/v1\nset endpoints key local sk-page-only',
			'user'
		);
		const ran: string[] = [];
		serve({
			run: async (id, lines) => (
				ran.push(`${id} ${lines}`),
				{ ok: true, text: '+ ran with sk-page-only' }
			)
		});
		app.conversations = [];
		await config(true);
		follow();
		s.push({ set: [], value: { protocol: 2, now: 0, conversations: [conversation('a', 'A', 1)] } });
		s.push({ set: ['a', 'asking'], value: { kind: 'run', lines: 'show version', question: 2 } });
		await vi.waitFor(() =>
			expect(s.sent.some((r) => r.url.endsWith('/conversations/answer'))).toBe(true)
		);
		expect(ran).toEqual(['a show version']);
		const post = s.sent.find((r) => r.url.endsWith('/conversations/answer'))!;
		expect(JSON.parse(String(post.init?.body))).toEqual({
			id: 'a',
			question: 2,
			output: '+ ran with <removed>',
			ok: true
		});
		expect(app.asks).toEqual([]);
		await run('no endpoints local', 'user');
	});

	it('send again what the lines answered when it did not reach the server, the lines run once', async () => {
		const s = server();
		let ran = 0;
		serve({ run: async () => (ran++, { ok: true, text: '+ ran' }) });
		app.conversations = [];
		await config(true);
		follow();
		s.push({ set: [], value: { protocol: 2, now: 0, conversations: [conversation('a', 'A', 1)] } });
		const errors = vi.spyOn(console, 'error').mockImplementation(() => {});
		const taking = globalThis.fetch;
		vi.stubGlobal('fetch', vi.fn().mockRejectedValue(new Error('down')));
		vi.useFakeTimers({ toFake: ['setTimeout'] });
		s.push({ set: ['a', 'asking'], value: { kind: 'run', lines: 'show version', question: 2 } });
		await vi.waitFor(() => expect(errors).toHaveBeenCalled());
		vi.stubGlobal('fetch', taking);
		await vi.advanceTimersByTimeAsync(SYNC_RETRY_MS);
		vi.useRealTimers();
		await vi.waitFor(() =>
			expect(s.sent.some((r) => r.url.endsWith('/conversations/answer'))).toBe(true)
		);
		errors.mockRestore();
		expect(ran).toBe(1);
	});

	it('run once the lines of a question the server shows again, as it does a conversation it sends whole', async () => {
		const s = server();
		let ran = 0;
		let done: (out: { ok: boolean; text: string }) => void = () => {};
		serve({
			run: () => (ran++, new Promise<{ ok: boolean; text: string }>((resolve) => (done = resolve)))
		});
		app.conversations = [];
		await config(true);
		follow();
		const whole = { protocol: 2, now: 0, conversations: [conversation('a', 'A', 1)] };
		s.push({ set: [], value: whole });
		const asking = { kind: 'run', lines: 'show version', question: 2 };
		s.push({ set: ['a', 'asking'], value: asking });
		await vi.waitFor(() => expect(ran).toBe(1));
		const said = (events: object[]) => s.say(events.map((e) => JSON.stringify(e)).join('\n'));
		// while they run, the conversation pinned comes whole, then its
		// question again, in one message; then the stream opens anew
		said([
			{ set: ['a'], value: conversation('a', 'A', 1) },
			{ set: ['a', 'asking'], value: asking }
		]);
		said([
			{ set: [], value: whole },
			{ set: ['a', 'asking'], value: asking }
		]);
		done({ ok: true, text: '+ ran' });
		const answers = () => s.sent.filter((r) => r.url.endsWith('/conversations/answer'));
		await vi.waitFor(() => expect(answers()).toHaveLength(1));
		expect(ran).toBe(1);
		// the question gone, the same lines of a question of that number run
		// anew
		s.push({ set: ['a', 'asking'], value: null });
		s.push({ set: ['a', 'asking'], value: asking });
		await vi.waitFor(() => expect(ran).toBe(2));
		done({ ok: true, text: '+ ran' });
		await vi.waitFor(() => expect(answers()).toHaveLength(2));
	});

	it('answer no to what the lines the server takes back ask the page', async () => {
		const s = server();
		await restore();
		app.conversations = [];
		app.asks = [];
		await config(true);
		follow();
		s.push({ set: [], value: { protocol: 2, now: 0, conversations: [conversation('a', 'A', 1)] } });
		const lines = 'set mcp url z http://z/mcp';
		s.push({ set: ['a', 'asking'], value: { kind: 'run', lines, question: 3 } });
		await vi.waitFor(() => expect(app.asks.map((q) => [q.kind, q.from])).toEqual([['grant', 'a']]));
		s.push({ set: ['a', 'asking'], value: null });
		await vi.waitFor(() => expect(app.asks).toEqual([]));
	});

	it('send every line of the CLI to the server but attach and detach, which the page runs itself, typed short too', async () => {
		const s = server();
		app.conversations = [];
		await config(true);
		follow();
		expect(attached()).toBe(true);
		const { send } = await import('../src/lib/state.svelte.js');
		const commands = () => s.sent.filter((r) => r.url.endsWith('/conversations/command'));
		await send('/show version');
		expect(commands()).toHaveLength(1);
		await send('/det');
		expect(attached()).toBe(false);
		expect(commands()).toHaveLength(1);
	});

	it('stay detached once detach ran, the backend there or not, until attach runs', async () => {
		const s = server();
		app.conversations = [];
		await config(true);
		follow();
		expect(attached()).toBe(true);
		attach(false);
		expect(attached()).toBe(false);
		await config(true);
		follow();
		expect(attached()).toBe(false);
		attach(true);
		expect(attached()).toBe(true);
		await vi.waitFor(() => expect(s.sent.length).toBe(2));
	});

	it('attach no page where a turn of its own runs, but for the turn of the line that attaches it', async () => {
		server();
		attach(false);
		await config(true);
		// a turn of the page whose endpoint never answers
		vi.stubGlobal('fetch', () => new Promise(() => undefined));
		await run('set endpoints url e http://e/v1', 'user');
		const { id } = local.act('send', { text: 'hi' });
		expect(() => attach(true)).toThrow('a turn answers on the page -> stop it first');
		expect(() => attach(true, 'another')).toThrow('a turn answers on the page');
		expect(attached()).toBe(false);
		localStorage.removeItem(storeName(ATTACHED_STORAGE_KEY));
		await config(true);
		follow();
		expect(attached()).toBe(false);
		attach(true, id);
		expect(attached()).toBe(false);
		local.act('erase', { ids: [id] });
		await config(true);
		follow();
		expect(attached()).toBe(true);
		await run('no endpoints e', 'user');
	});

	it('read every event a message holds, one per line, an empty one telling the server is there', async () => {
		vi.useFakeTimers({ shouldAdvanceTime: true });
		const s = server();
		app.conversations = [];
		await config(true);
		follow();
		const first = {
			set: [],
			value: { protocol: 2, now: 0, conversations: [conversation('a', 'A', 1)] }
		};
		s.say(
			JSON.stringify(first) +
				NEWLINE +
				JSON.stringify({ set: ['a', 'pinned'], value: true }) +
				NEWLINE
		);
		await vi.waitFor(() => expect(app.conversations[0]?.pinned).toBe(true));
		for (let i = 0; i < 4; i++) {
			await vi.advanceTimersByTimeAsync(SYNC_SILENCE_MS - 1000);
			s.say('');
		}
		expect(s.sent.length).toBe(1);
		vi.useRealTimers();
	});

	it('tell a server that refuses the stream, and ask it again', async () => {
		vi.useFakeTimers({ shouldAdvanceTime: true });
		const s = server();
		const errors = vi.spyOn(console, 'error').mockImplementation(() => {});
		app.conversations = [];
		await config(true);
		follow();
		await vi.waitFor(() => expect(s.sent.length).toBe(1));
		s.refuse('the key is missing or wrong');
		await vi.waitFor(() =>
			expect(errors).toHaveBeenCalledWith(expect.stringContaining('the key is missing or wrong'))
		);
		await vi.advanceTimersByTimeAsync(SYNC_RETRY_MS + 100);
		expect(s.sent.length).toBe(2);
		errors.mockRestore();
		vi.useRealTimers();
	});

	it('tell the whole address of a server named by a url relative to the page', async () => {
		const s = server();
		await run('set mcp url backend mcp\nset mcp key backend k', 'user');
		await vi.waitFor(() =>
			expect(s.sent[0]?.url).toBe(`ws://${location.host}/conversations/events`)
		);
		s.refuse('the key is missing or wrong');
		await vi.waitFor(() =>
			expect(app.link?.problem).toBe(`${location.origin}/mcp refuses: the key is missing or wrong`)
		);
	});

	it('tell every view how the page stands: no server, detached, attached, and what keeps the stream from coming until it comes', async () => {
		vi.useFakeTimers({ shouldAdvanceTime: true });
		const s = server();
		const errors = vi.spyOn(console, 'error').mockImplementation(() => {});
		await config(false);
		follow();
		expect(app.link).toBeNull();
		attach(false);
		await config(true);
		expect(app.link).toEqual({ attached: false, problem: '' });
		attach(true);
		expect(app.link).toEqual({ attached: true, problem: '' });
		await vi.waitFor(() => expect(s.sent.length).toBe(1));
		s.refuse('the key is missing or wrong');
		await vi.waitFor(() =>
			expect(app.link).toEqual({
				attached: true,
				problem: 'http://kiss/mcp refuses: the key is missing or wrong'
			})
		);
		await vi.advanceTimersByTimeAsync(SYNC_RETRY_MS + 100);
		s.push({ set: [], value: { protocol: 2, now: NOW, conversations: [] } });
		expect(app.link).toEqual({ attached: true, problem: '' });
		await config(false);
		follow();
		expect(app.link).toBeNull();
		errors.mockRestore();
		vi.useRealTimers();
	});

	it('follow no server that speaks another protocol', async () => {
		vi.useFakeTimers({ shouldAdvanceTime: true });
		const s = server();
		const errors = vi.spyOn(console, 'error').mockImplementation(() => {});
		app.conversations = [];
		await config(true);
		follow();
		s.push({
			set: [],
			value: { protocol: 99, now: 0, conversations: [conversation('a', 'A', 1)] }
		});
		await vi.waitFor(() =>
			expect(errors).toHaveBeenCalledWith(expect.stringContaining('protocol 99'))
		);
		await vi.advanceTimersByTimeAsync(SYNC_SILENCE_MS + SYNC_RETRY_MS + 100);
		expect(app.conversations).toEqual([]);
		expect(s.sent.length).toBe(1);
		errors.mockRestore();
		vi.useRealTimers();
	});

	it('open the stream again once it stays silent', async () => {
		vi.useFakeTimers({ shouldAdvanceTime: true });
		const s = server();
		app.conversations = [];
		await config(true);
		follow();
		s.push({ set: [], value: { protocol: 2, now: 0, conversations: [conversation('a', 'A', 1)] } });
		await vi.waitFor(() => expect(app.conversations.length).toBe(1));
		await vi.advanceTimersByTimeAsync(SYNC_SILENCE_MS - 500);
		s.push({ set: ['a', 'pinned'], value: true });
		await vi.advanceTimersByTimeAsync(SYNC_SILENCE_MS - 500);
		expect(s.sent.length).toBe(1);
		await vi.advanceTimersByTimeAsync(500 + SYNC_RETRY_MS + 100);
		expect(s.sent.length).toBe(2);
		vi.useRealTimers();
	});
});
