import { beforeEach, describe, expect, it, vi } from 'vitest';
import type { Conversation } from '../src/lib/types.js';
import type { Grant, Verdict } from '../src/engine/engine.js';
import { NEWLINE, storeName } from '../src/lib/config.js';
import { ALWAYS, ONCE, REFUSE, always, answers } from '../src/engine/engine.js';
import { listed as models, mcp } from './servers.js';

type Engine = typeof import('../src/engine/host.js');
type Local = typeof import('../src/lib/local.js');

// the browser database stays out: the conversations live in the page alone
vi.mock('../src/lib/db.js', () => ({
	listConversations: async () => [],
	keepConversations: async () => [],
	takeConversations: async () => ({ files: [], gone: [] })
}));

// the page as the server of its own conversations, as the page loaded last
// holds it
let local: Local;

// a page load: the engine starts over what the browser keeps, below a site
// configuration
async function page(site = ''): Promise<Engine> {
	vi.resetModules();
	const engine = await import('../src/engine/host.js');
	local = await import('../src/lib/local.js');
	engine.defaults(site);
	engine.start();
	return engine;
}

// a KiSS server at http://k/mcp that publishes its routes, each by name with
// whether it holds a key, and serves no tool; every other url answers one
// model, the headers of each request kept by url
function kiss(routes: Record<string, boolean>, sent: Record<string, Record<string, string>> = {}) {
	const server = mcp({
		resources: () =>
			Object.entries(routes).map(([name, keyed]) => ({
				uri: `kiss:proxy/${name}`,
				name,
				_meta: { 'kiss/keyed': keyed }
			}))
	});
	return vi.fn(async (input: RequestInfo | URL, init?: RequestInit) => {
		const req = new Request(input, init);
		if (new URL(req.url).pathname.endsWith('/mcp')) return server.answer(req);
		sent[req.url] = (init?.headers ?? {}) as Record<string, string>;
		return models(['m']);
	});
}

// a model list held until released, aborted with the signal of its request
function held() {
	let release = () => {};
	const fetch = vi.fn(
		(_url: string, init?: RequestInit) =>
			new Promise<Response>((resolve, reject) => {
				release = () => resolve(models(['m']));
				init?.signal?.addEventListener('abort', () => reject(init.signal!.reason));
			})
	);
	return { fetch, release: () => release() };
}

// a test runs offline: a request it does not answer itself fails as an
// unreachable host does, and never leaves the machine
beforeEach(() => {
	localStorage.clear();
	vi.unstubAllGlobals();
	vi.stubGlobal(
		'fetch',
		vi.fn(async () => {
			throw new TypeError('offline');
		})
	);
	vi.doUnmock('../src/lib/config.js');
});

describe('a batch', () => {
	it('never holds the configuration while it waits, another batch running meanwhile', async () => {
		const k = await page();
		const file = importing();
		// which of the two ends first
		const order: number[] = [];
		const slow = k.run('import', 'user', file.scope).then(() => order.push(1));
		await vi.waitFor(() => expect(file.pick).toHaveBeenCalled());
		const set = k.run('set chat system-prompt blue', 'llm').then(() => order.push(2));
		await set;
		file.release();
		await slow;
		expect(order).toEqual([2, 1]);
		expect(k.settings.get('chat system-prompt')).toBe('blue');
	});

	it('asks the network outside the queue: another batch runs meanwhile, and the answer is asked again of the configuration it left', async () => {
		const k = await page();
		const h = held();
		vi.stubGlobal('fetch', h.fetch);
		await k.run('set endpoints url a http://a/v1', 'user');
		const slow = k.run('show models', 'llm');
		await vi.waitFor(() => expect(h.fetch).toHaveBeenCalledTimes(1));
		expect((await k.run('set chat system-prompt blue', 'user')).ok).toBe(true);
		h.release();
		await vi.waitFor(() => expect(h.fetch).toHaveBeenCalledTimes(2));
		h.release();
		expect((await slow).text).toBe('! endpoints a\n! a/m');
	});
});

describe('a model list', () => {
	it('groups every endpoint at once, in order, a failed one beside the others', async () => {
		const k = await page();
		let release = () => {};
		const gate = new Promise<void>((resolve) => (release = resolve));
		const fetch = vi.fn(async (url: string) => {
			if (url.startsWith('http://a/')) throw new Error('down');
			await gate;
			return models(url.startsWith('http://b/') ? ['m', 'org/n'] : []);
		});
		vi.stubGlobal('fetch', fetch);
		await k.run('set endpoints url b http://b/v1\nset endpoints url a http://a/v1', 'user');
		await k.run('set endpoints url c http://c/v1', 'user');
		const r = k.run('show models', 'user');
		await vi.waitFor(() => expect(fetch).toHaveBeenCalledTimes(3));
		release();
		expect((await r).text).toBe(
			'! endpoints a http://a/v1 does not answer: down -> /set endpoints url <name> <url>\n! endpoints b\n! b/m\n! b/org/n'
		);
	});

	it('that never answers frees the queue after its timeout', async () => {
		const k = await page();
		vi.stubGlobal('fetch', held().fetch);
		await k.run('set endpoints url a http://a/v1\nset endpoints timeout a 0.1', 'user');
		expect((await k.run('show models', 'user')).text).toBe(
			'! endpoints a http://a/v1 does not answer: nothing within 0.1 s -> /set endpoints url <name> <url>'
		);
		expect((await k.run('set chat system-prompt blue', 'user')).ok).toBe(true);
	});

	it('whose body never ends frees the queue after its timeout', async () => {
		const k = await page();
		const fetch = vi.fn(async (_url: string, init?: RequestInit) => {
			const body = new ReadableStream({
				start(c) {
					init?.signal?.addEventListener('abort', () => c.error(init.signal!.reason));
				}
			});
			return new Response(body, { headers: { 'content-type': 'application/json' } });
		});
		vi.stubGlobal('fetch', fetch);
		await k.run('set endpoints url a http://a/v1\nset endpoints timeout a 0.1', 'user');
		expect((await k.run('show models', 'user')).text).toContain(
			'http://a/v1 sent a model list that does not read'
		);
		expect((await k.run('set chat system-prompt blue', 'user')).ok).toBe(true);
	});
});

describe('a batch that asks the user', () => {
	// a question the test answers when it likes, counting the times it is asked
	function pending() {
		const asked: string[] = [];
		let answer = (_: boolean) => {};
		const confirm = (question: string) =>
			new Promise<boolean>((settle) => {
				asked.push(question);
				answer = settle;
			});
		return { asked, confirm, answer: (yes: boolean) => answer(yes) };
	}

	it('lets the other batches run while the user thinks, then runs on the configuration as it stands', async () => {
		const k = await page();
		const q = pending();
		const copy = k.run('copy running-config startup-config', 'llm', { confirm: q.confirm });
		await vi.waitFor(() => expect(q.asked).toHaveLength(1));
		expect((await k.run('set chat system-prompt blue', 'user')).ok).toBe(true);
		q.answer(true);
		expect((await copy).ok).toBe(true);
		expect(q.asked).toEqual(['Copy running-config to startup-config?']);
		expect((await k.run('show startup-config', 'user')).text).toBe('set chat system-prompt blue');
	});

	it('saves the file it offered, figured once, whatever comes before the user saves it', async () => {
		const k = await page();
		const list = [talk('ab12-1', 'one', 1)];
		const all = shelf(list);
		const offered: string[] = [];
		let save = (_: boolean) => {};
		const offer = (name: string, text: string) =>
			new Promise<boolean>((settle) => {
				offered.push(name + NEWLINE + text);
				save = settle;
			});
		const clock = vi.spyOn(Date, 'now').mockReturnValue(Date.UTC(2026, 9, 14, 0, 38));
		const r = k.run('export conversations', 'user', { conversations: all.conversations, offer });
		await vi.waitFor(() => expect(offered).toHaveLength(1));
		clock.mockReturnValue(Date.UTC(2026, 9, 14, 0, 39));
		local.library.unpack(file([talk('cd34-2', 'two', 2)]));
		save(true);
		const told = (await r).text;
		clock.mockRestore();
		expect(offered).toHaveLength(1);
		expect(told).toBe(`! exported 1 conversation to ${offered[0].split(NEWLINE)[0]}`);
		expect(offered[0]).not.toContain('cd34-2');
	});

	it('applies nothing when the user says no', async () => {
		const k = await page();
		const q = pending();
		const copy = k.run('copy running-config startup-config', 'llm', { confirm: q.confirm });
		await vi.waitFor(() => expect(q.asked).toHaveLength(1));
		await k.run('set chat system-prompt blue', 'user');
		q.answer(false);
		expect((await copy).text).toBe('% the user copied nothing');
		expect((await k.run('show startup-config', 'user')).text).not.toContain('system-prompt');
	});
});

describe('after a stop', () => {
	it('a batch never starts', async () => {
		const k = await page();
		const stop = new AbortController();
		stop.abort();
		await expect(
			k.run('set chat system-prompt blue', 'llm', { signal: stop.signal })
		).rejects.toThrow();
		expect(k.settings.get('chat system-prompt')).toBe('');
	});

	it('a waiting batch replaces nothing', async () => {
		const k = await page();
		const h = held();
		vi.stubGlobal('fetch', h.fetch);
		await k.run('set endpoints url a http://a/v1', 'user');
		const stop = new AbortController();
		const r = k.run('set chat system-prompt blue\nshow models', 'llm', { signal: stop.signal });
		await vi.waitFor(() => expect(h.fetch).toHaveBeenCalled());
		stop.abort();
		await expect(r).rejects.toThrow();
		expect(k.settings.get('chat system-prompt')).toBe('');
	});

	it('a copy stopped while its checks ran saves nothing', async () => {
		const k = await page();
		let open = () => {};
		const gate = new Promise<void>((resolve) => (open = resolve));
		const fetch = vi.fn(async () => (await gate, models(['m'])));
		vi.stubGlobal('fetch', fetch);
		await k.run('set endpoints url a http://a/v1', 'user');
		const stop = new AbortController();
		const confirm = async () => true;
		const r = k.run('copy running-config kept', 'llm', { signal: stop.signal, confirm });
		await vi.waitFor(() => expect(fetch).toHaveBeenCalled());
		stop.abort();
		open();
		await expect(r).rejects.toThrow();
		expect((await k.run('show saves', 'user')).text).toBe('! nothing saved yet');
	});
});

describe('the display', () => {
	it('previews the description of every folded call, a tool of its own over it', async () => {
		const k = await page();
		const { display } = await import('../src/rendering/display.svelte.js');
		expect(k.settings.get('display preview-argument')).toBe('description');
		expect(display.argument).toBe('description');
		await k.run(
			'set display preview-argument query\nset tools preview-argument config lines',
			'user'
		);
		expect(display.argument).toBe('query');
		expect(display.preview).toEqual({ config: 'lines' });
		await k.run('no display preview-argument\nno tools preview-argument config', 'user');
		expect(display.argument).toBe('description');
		expect(display.preview).toEqual({});
	});
});

describe('a proxy', () => {
	it('asks its server again for the route a batch sent again names, one refused going through once the server holds it', async () => {
		const k = await page();
		const routes: Record<string, boolean> = {};
		vi.stubGlobal('fetch', kiss(routes));
		await k.run('set mcp url kiss http://k/mcp', 'user');
		const refused = await k.run('set endpoints proxy hf kiss', 'user');
		expect(refused.text).toContain('% endpoints: ');
		routes.hf = false;
		expect((await k.run('set endpoints proxy hf kiss', 'user')).text).toBe(
			'+ set endpoints proxy hf kiss'
		);
	});

	it('sends an endpoint through the route of its name on a KiSS server, the key of the server sent', async () => {
		const k = await page();
		const sent: Record<string, Record<string, string>> = {};
		const routes: Record<string, boolean> = { hf: true, claude: true, bare: false };
		vi.stubGlobal('fetch', kiss(routes, sent));
		await k.run(
			[
				'set mcp url kiss http://k/mcp',
				'set mcp key kiss K',
				'set endpoints proxy hf kiss',
				'set endpoints protocol claude messages',
				'set endpoints proxy claude kiss'
			].join(NEWLINE),
			'user'
		);
		expect((await k.run('show models', 'user')).text).toContain('hf/m');
		expect(sent['http://k/proxy/hf/models']).toEqual({ Authorization: 'Bearer K' });
		const claude = sent['http://k/proxy/claude/models?limit=1000'];
		expect(claude).toMatchObject({
			Authorization: 'Bearer K',
			'anthropic-version': expect.any(String)
		});
		expect(claude['x-api-key']).toBeUndefined();
		delete routes.claude;
		expect((await k.run('set endpoints timeout claude 5', 'user')).ok).toBe(true);
		await k.run('set endpoints url hf http://h/v1\nset endpoints key hf H', 'user');
		delete sent['http://k/proxy/hf/models'];
		await k.run('show models', 'user');
		expect(sent['http://k/proxy/hf/models']).toEqual({ Authorization: 'Bearer K' });
		expect(sent['http://h/v1/models']).toBeUndefined();
		expect((await k.run('set endpoints proxy hf nowhere', 'user')).text).toBe(
			'% endpoints: endpoints proxy hf: no mcp nowhere -> a proxy names the KiSS server holding route hf, one of mcp kiss'
		);
		expect((await k.run('set endpoints proxy nope kiss', 'user')).text).toBe(
			'% endpoints: mcp kiss has no route nope -> set proxies url nope <url> on mcp kiss'
		);
		await k.run('set endpoints url bare http://b/v1\nset endpoints key bare B', 'user');
		expect((await k.run('set endpoints proxy bare kiss', 'user')).text).toBe(
			'% endpoints: endpoints bare holds a key, route bare of mcp kiss holds none -> set proxies key bare on mcp kiss'
		);
		expect((await k.run('no endpoints proxy hf', 'llm')).ok).toBe(true);
		await k.run('show models', 'user');
		expect(sent['http://h/v1/models']).toEqual({ Authorization: 'Bearer H' });
		expect((await k.run('set endpoints proxy hf kiss', 'llm')).text).toBe(
			'% nobody is here to agree to the change'
		);
	});
});

// a user answering every change the model asks for with one verdict, the
// questions kept
function user(verdict: Verdict) {
	const asked: Grant[] = [];
	return { asked, grant: async (request: Grant) => (asked.push(request), verdict) };
}

describe('the firewall', () => {
	it('offers always for a call alone, a change asking every time', () => {
		const call: Grant = { kind: 'call', tool: 'echo', args: '{}' };
		const change: Grant = { kind: 'change', lines: [] };
		expect([always(call), answers(call)]).toEqual([
			'lets the model call echo without asking again',
			[ONCE, ALWAYS, REFUSE]
		]);
		expect([always(change), answers(change)]).toEqual([null, [ONCE, REFUSE]]);
	});

	it('refuses when nobody is here, and a stop while it asks applies nothing', async () => {
		const k = await page();
		expect((await k.run('set endpoints url z http://z/v1', 'llm')).text).toBe(
			'% nobody is here to agree to the change'
		);
		const stop = new AbortController();
		let answer: ((v: Verdict) => void) | undefined;
		const grant = () => new Promise<Verdict>((resolve) => (answer = resolve));
		const r = k.run('set endpoints url z http://z/v1', 'llm', { signal: stop.signal, grant });
		await vi.waitFor(() => expect(answer).toBeDefined());
		stop.abort();
		answer!(ONCE);
		await expect(r).rejects.toThrow();
		expect(k.settings.get('endpoints url', 'z')).toBeUndefined();
	});
});

// conversations as a file holds them
const file = (list: Conversation[]): string =>
	JSON.stringify({ kiss: 'conversations', conversations: list });

// the conversations given as those the page holds, and a user who saves every
// file offered, picks the file given and says yes to every question to
// confirm
function shelf(list: Conversation[], picked: string | null = null) {
	const offered: { name: string; text: string }[] = [];
	const held = local.library.list().map((c) => c.id);
	if (held.length) local.act('erase', { ids: held });
	local.library.unpack(file(list));
	return {
		offered,
		conversations: local.library,
		offer: async (name: string, text: string) => (offered.push({ name, text }), true),
		pick: async () => picked,
		confirm: async () => true
	};
}

// a user who picks a file of one conversation once released: the batch that
// imports it waits for them until then
function importing() {
	const all = shelf([]);
	let release = () => {};
	const gate = new Promise<void>((resolve) => (release = resolve));
	const pick = vi.fn(async () => {
		await gate;
		return file([talk('ab12-1', 'one', 1)]);
	});
	return { scope: { ...all, pick }, pick, release };
}

// a conversation titled, holding one message
function talk(id: string, title: string, updated: number): Conversation {
	const said = { role: 'user' as const, text: title, id: `${id}-u`, parent: null, time: updated };
	return { id, title, updated, entries: [said], leaf: said.id };
}

describe('the conversations', () => {
	it('export the one the batch was sent in, another by a prefix of its id, the conversations, or the configuration', async () => {
		const k = await page();
		const list = [talk('ab12-2', 'Two', 2), talk('ab34-1', 'One', 1)];
		const s = shelf(list);
		expect((await k.run('export', 'llm', { ...s, conversation: list[1] })).text).toBe(
			'! exported 1 conversation to conversation One.json'
		);
		expect((await k.run('export ab1', 'llm', s)).text).toBe(
			'! exported 1 conversation to conversation Two.json'
		);
		expect((await k.run('export conversations', 'llm', s)).text).toMatch(
			/^! exported 2 conversations to conversations \d{4}-\d\d-\d\d \d\d-\d\d\.json$/
		);
		const ids = (text: string): string[] =>
			(JSON.parse(text) as { conversations: Conversation[] }).conversations.map((c) => c.id);
		expect(s.offered.map((o) => ids(o.text))).toEqual([
			['ab34-1'],
			['ab12-2'],
			['ab12-2', 'ab34-1']
		]);
		expect((await k.run('export ab', 'llm', s)).text).toBe(
			'% ambiguous configuration or conversation "ab": ab12-2 ab34-1'
		);
		expect((await k.run('export zz', 'llm', s)).text).toBe(
			'% unknown configuration or conversation "zz"'
		);
		expect((await k.run('export', 'llm', s)).text).toBe('% no conversation here');
		expect((await k.run('export conversations\nshow conversation', 'llm', s)).text).toContain(
			'runs alone'
		);
		const refused = { ...s, offer: async () => false };
		expect((await k.run('export conversations', 'llm', refused)).text).toBe(
			'% the user saved no file'
		);
		await k.run('set endpoints url a http://a/v1\nset endpoints key a sk-a', 'user');
		const shown = await k.run('export running-config', 'llm', s);
		expect(shown.text).toMatch(
			/^! exported running-config to running-config \d{4}-\d\d-\d\d \d\d-\d\d\.conf$/
		);
		expect(shown.text).not.toContain('sk-a');
		const conf = s.offered.at(-1)!;
		expect(shown.text).toContain(conf.name);
		expect(conf.text).toContain('set endpoints url a http://a/v1\n');
		expect(conf.text).toContain('set endpoints key a sk-a\n');
		const k2 = await page();
		expect((await k2.run('import', 'user', shelf([], conf.text))).text).not.toContain('sk-a');
		expect((await k2.run('show running-config', 'user')).text).toBe(
			(await k.run('show running-config', 'user')).text
		);
		await k.run('copy run ab12', 'user');
		await k.run('set endpoints key a sk-b', 'user');
		expect((await k.run('export ab12', 'llm', s)).text).toMatch(/^! exported ab12 to ab12 /);
		expect(s.offered.at(-1)!.text).toContain('set endpoints key a sk-a\n');
		expect((await k.run('export start', 'llm', s)).text).toMatch(/^! exported startup-config /);
	});

	it('import the conversations of a file beside the others, or run a configuration whole', async () => {
		const k = await page();
		const here = talk('aaaaaaaa-1', 'Here', 1);
		const both = file([talk('bbbbbbbb-2', 'New', 2), here]);
		const list = [here];
		expect((await k.run('import', 'llm', shelf(list, both))).text).toBe(
			['+ bbbbbbbb New', '! aaaaaaaa Here is already here'].join(NEWLINE)
		);
		expect(local.library.list().map((c) => c.id)).toEqual(['bbbbbbbb-2', 'aaaaaaaa-1']);
		expect((await k.run('import', 'llm', shelf(list, '{"kiss":"save"}'))).text).toBe(
			'% file.kiss: not conversations'
		);
		expect(local.library.list()).toHaveLength(1);
		expect((await k.run('import', 'llm', shelf(list))).text).toBe('% the user picked no file');
		const conf = 'set chat system-prompt "from a file"\n! a note\n set display tool-calls open\n';
		expect((await k.run('import', 'user', shelf(list, conf))).text).toContain(
			'+ set chat system-prompt "from a file"'
		);
		expect(k.settings.get('display tool-calls')).toBe('open');
		expect((await k.run('import', 'user', shelf(list, conf))).text).toBe(
			'! ran 2 lines of the file'
		);
		expect((await k.run('import', 'user', shelf(list, '! only a note\n'))).text).toBe(
			'% the file holds no line'
		);
		expect((await k.run('import', 'user', shelf(list, file([])))).text).toBe(
			'% the file holds no conversation'
		);
		expect((await k.run('set display tool-calls open', 'user')).text).toBe('! no change');
		const broken = 'set chat system-prompt other\nbogus';
		expect((await k.run('import', 'user', shelf(list, broken))).text).toContain('file line 2:');
		expect(k.settings.get('chat system-prompt')).toBe('from a file');
	});
});

describe('the archive', () => {
	it('stays as it was when the browser refuses to store it', async () => {
		const k = await page();
		await k.run('copy running-config one', 'user');
		vi.stubGlobal('localStorage', {
			setItem() {
				throw new Error('quota');
			}
		});
		expect((await k.run('copy running-config two', 'user')).text).toContain('refuses to store');
		vi.unstubAllGlobals();
		expect((await k.run('show saves', 'user')).text).not.toContain('two');
		expect((await k.run('copy running-config three', 'user')).text).toBe(
			'! copied running-config to three'
		);
	});
});

describe('a copy', () => {
	it('warns when no model answers the chat, and once of an endpoint that fails', async () => {
		const k = await page();
		vi.stubGlobal(
			'fetch',
			vi.fn(async () => models(['m']))
		);
		await k.run('set endpoints url a http://a/v1\nset endpoints url b http://b/v1', 'user');
		expect((await k.run('copy running-config a', 'user')).text).toBe(
			'! copied running-config to a\n! chat model is not set -> /set chat model <endpoint/model>'
		);
		// one endpoint that lists several models leaves the choice to the user too
		vi.stubGlobal(
			'fetch',
			vi.fn(async () => models(['m', 'n']))
		);
		await k.run('no endpoints b', 'user');
		expect((await k.run('copy running-config a', 'user')).text).toBe(
			'! copied running-config to a\n! chat model is not set -> /set chat model <endpoint/model>'
		);
		await k.run('set endpoints url b http://b/v1', 'user');
		await k.run('set chat model b/x', 'user');
		expect((await k.run('copy running-config a', 'user')).text).toBe(
			'! copied running-config to a\n! b does not serve x -> /show models'
		);
		await k.run('set chat model b/m', 'user');
		expect((await k.run('copy running-config a', 'user')).text).toBe(
			'! copied running-config to a'
		);
		vi.stubGlobal(
			'fetch',
			vi.fn(async () => Response.json({ error: { message: 'version required' } }, { status: 400 }))
		);
		// an endpoint that fails warns once, by endpoints, never again by chat
		const warnings = (await k.run('copy running-config a', 'user')).text.split(NEWLINE).slice(1);
		expect(warnings).toHaveLength(1);
		expect(warnings[0]).toMatch(/^! endpoints a: .* version required, endpoints b: /);
	});
});

describe('style', () => {
	it('is the last style sheet of the page, its sheets by name, gone with the running-config', async () => {
		const k = await page();
		await k.run(
			`set style sheet b 'b { color: red }'\nset style sheet a 'a { color: blue }'`,
			'user'
		);
		const last = () => document.head.querySelector('style:last-of-type')!.textContent;
		expect(last()).toBe('a { color: blue }\nb { color: red }');
		await k.run('erase running-config', 'user', shelf([]));
		expect(last()).toBe('');
	});

	it('keys the variables of the page of a value of their own, the model free on them and on sheets', async () => {
		const k = await page();
		const shown = (await k.run('show style', 'user')).text;
		expect(shown).toContain('set style bg "oklch(0.17 0.005 260)"');
		expect(shown).toContain('set style size-secondary 0.8rem');
		expect(shown).not.toMatch(/style (ok|surface|text-secondary|icon) /);
		const refuse = user(REFUSE);
		expect((await k.run('set style accent red', 'llm', refuse)).ok).toBe(true);
		expect(refuse.asked).toEqual([]);
		const variables = document.head.querySelector('style:nth-last-of-type(2)')!;
		expect((variables as HTMLStyleElement).sheet!.cssRules[0].cssText).toContain('--accent: red');
		expect((await k.run(`set style sheet x '.tool { display: none }'`, 'llm', refuse)).ok).toBe(
			true
		);
		expect(refuse.asked).toEqual([]);
	});
});

describe('the stores of a page', () => {
	it('keeps the configuration of a page to the directory it is served from', async () => {
		history.replaceState(null, '', '/one/');
		const pod = await page();
		await pod.run('set chat system-prompt pod', 'user');
		expect((await pod.run('copy running-config startup-config', 'user')).ok).toBe(true);
		expect(storeName('startup')).toBe('kiss:/one/:startup');
		history.replaceState(null, '', '/two/index.html');
		const kiss = await page();
		expect(kiss.settings.get('chat system-prompt')).toBe('');
		history.replaceState(null, '', '/one/');
		const again = await page();
		expect(again.settings.get('chat system-prompt')).toBe('pod');
		history.replaceState(null, '', '/');
	});
});
