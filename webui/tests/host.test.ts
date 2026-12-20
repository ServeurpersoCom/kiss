import { beforeEach, describe, expect, it, vi } from 'vitest';
import type { Grant, Verdict } from '../src/engine/engine.js';
import { ONCE, REFUSE } from '../src/engine/engine.js';
import { storeName } from '../src/lib/config.js';

type Host = typeof import('../src/engine/host.js');

// a page load: the hosted engine starts over what the browser keeps, below a
// site configuration
async function page(site = ''): Promise<Host & { skipped: string[] }> {
	vi.resetModules();
	const host = await import('../src/engine/host.js');
	const skipped = host.defaults(site);
	return { ...host, skipped: [...skipped, ...host.start()] };
}

// a user answering every change the model asks for with one verdict, the
// questions kept
function user(verdict: Verdict) {
	const asked: Grant[] = [];
	return { asked, grant: async (request: Grant) => (asked.push(request), verdict) };
}

beforeEach(() => {
	localStorage.clear();
	vi.unstubAllGlobals();
});

describe('the engine of the server, hosting the page', () => {
	it('starts on the factory configuration and the one of the site, telling what stays out', async () => {
		const k = await page('set chat system-prompt site\nset nothing x');
		expect(k.skipped).toEqual(['line 2: unknown key "nothing"']);
		expect((await k.run('show chat', 'user')).text).toBe(
			'set chat model ""\nset chat system-prompt site'
		);
		expect(k.settings.get('chat system-prompt')).toBe('site');
	});

	it('runs a batch of the user and mirrors what it changed into the page', async () => {
		const k = await page();
		const { display } = await import('../src/rendering/display.svelte.js');
		expect((await k.run('set display thinking open', 'user')).text).toBe(
			'- set display thinking inference\n+ set display thinking open'
		);
		expect(display.thinking).toBe('open');
		expect(k.settings.get('display thinking')).toBe('open');
		expect(await k.run('set display thinking nowhere', 'user')).toMatchObject({ ok: false });
		expect(display.thinking).toBe('open');
	});

	it('asks the user on one card what the model opens, once or refuse', async () => {
		const k = await page();
		const lines =
			'set endpoints url f http://f/v1\nset tools use config off\nset mcp url a http://a/mcp';
		const refuse = user(REFUSE);
		expect((await k.run(lines, 'llm', refuse)).text).toBe('% the user refused the change');
		expect(refuse.asked).toEqual([
			{
				kind: 'change',
				lines: ['+ set endpoints url f http://f/v1', '+ set mcp url a http://a/mcp']
			}
		]);
		expect(k.settings.get('endpoints url', 'f')).toBeUndefined();
		expect((await k.run(lines, 'llm')).text).toBe('% nobody is here to agree to the change');
		const once = user(ONCE);
		expect((await k.run(lines, 'llm', once)).ok).toBe(true);
		expect(once.asked).toHaveLength(1);
		expect(k.settings.get('endpoints url', 'f')).toBe('http://f/v1');
		expect(k.settings.get('tools use', 'config')).toBe('off');
	});

	it('asks the value of a secret in its field, which never shows', async () => {
		const k = await page();
		await k.run('set mcp url a http://a/mcp', 'user');
		const asked: string[] = [];
		const secret = async (key: string) => (asked.push(key), 'sk-typed');
		expect((await k.run('set mcp key a', 'llm', { secret })).text).toBe(
			'! the user typed mcp key a\n+ ! mcp key a is set'
		);
		expect(asked).toEqual(['mcp key a']);
		expect(k.settings.get('mcp key', 'a')).toBe('<removed>');
		expect(k.settings.reveal('mcp key', 'a')).toBe('sk-typed');
		expect((await k.run('set mcp key a', 'llm', { secret: async () => null })).text).toBe(
			'% mcp key a misses its value'
		);
		expect((await k.run('set mcp key a', 'llm')).text).toBe('% nobody is here to give mcp key a');
		expect((await k.run('set mcp key a sk-model', 'llm')).ok).toBe(false);
	});

	it('lists the items its modules serve, asked of the network between two attempts', async () => {
		const k = await page();
		const fetch = vi.fn(
			async () =>
				new Response(JSON.stringify({ data: [{ id: 'm1' }] }), {
					headers: { 'content-type': 'application/json' }
				})
		);
		vi.stubGlobal('fetch', fetch);
		await k.run('set endpoints url e http://e/v1', 'user');
		expect((await k.run('show models', 'user')).text).toBe('! endpoints e\n! e/m1');
		expect((await k.run('set models top_p e/m1 0.5', 'user')).text).toBe(
			'+ set models top_p e/m1 0.5'
		);
		expect((await k.run('set models top_p e/m2 0.5', 'user')).text).toBe(
			'% unknown models "e/m2", did you mean e/m1'
		);
	});

	it('keeps a save in the browser, the next load reading it back, an erase asking whoever sends it', async () => {
		const k = await page();
		await k.run('set chat system-prompt blue', 'user');
		expect((await k.run('copy running-config lab', 'user')).text).toBe(
			'! copied running-config to lab'
		);
		expect(JSON.parse(localStorage.getItem(storeName('configs'))!).lab.text).toBe(
			'set chat system-prompt blue\n'
		);
		await k.run('write', 'user');
		const next = await page();
		expect(next.settings.get('chat system-prompt')).toBe('blue');
		await next.run('no chat system-prompt', 'user');
		expect((await next.run('copy lab running-config', 'user')).text).toBe(
			'- set chat system-prompt ""\n+ set chat system-prompt blue'
		);
		expect((await next.run('erase lab', 'user')).text).toBe(
			'% nobody is here to confirm the erase'
		);
		const asked: string[] = [];
		const confirm = async (question: string) => (asked.push(question), asked.length > 1);
		expect((await next.run('erase lab', 'user', { confirm })).text).toBe(
			'% the user erased nothing'
		);
		expect((await next.run('erase lab', 'user', { confirm })).text).toBe('! erased lab');
		expect(asked).toEqual(['Erase lab?', 'Erase lab?']);
		expect(JSON.parse(localStorage.getItem(storeName('configs'))!).lab).toBeUndefined();
	});

	it('completes the first argument of a command of the page with what the page offers, no word after it', async () => {
		const k = await page();
		const scope = { conversation: { id: 'c', title: 'Trip' } };
		expect(k.suggest('title ', 'user', {}, scope)).toEqual(['Trip', '<title>']);
		expect(k.suggest('title t', 'user', {}, scope)).toEqual(['Trip']);
		expect(k.suggest('title Trip ', 'user', {}, scope)).toEqual([]);
		expect(k.suggest('title ', 'user')).toEqual(['<title>']);
		expect(k.suggest('export s', 'user')).toEqual(['startup-config']);
		expect(k.suggest('exp', 'user')).toEqual(['export']);
	});

	it('completes a line as far as the words that follow agree, on a whole character, and names a word by its start', async () => {
		await page();
		const { engine } = await import('../src/lib/shared.js');
		expect(engine.extend('show ru', ['running-config'])).toBe('show running-config ');
		expect(engine.extend('show s', ['saves', 'startup-config', 'style'])).toBe('show s');
		expect(engine.extend('copy st', ['startup-config', 'start-b'])).toBe('copy start');
		expect(engine.extend('title ', ['<title>'])).toBe('title ');
		expect(engine.extend('title ', ['Étude', 'Ètre'])).toBe('title ');
		expect(engine.extend('show x | in', ['include'])).toBe('show x | include ');
		expect(engine.choose('run', ['running-config', 'startup-config'], 'configuration')).toBe(
			'running-config'
		);
		expect(() => engine.choose('rum', ['running-config'], 'configuration')).toThrow(
			'unknown configuration "rum"'
		);
		expect(() => engine.choose('s', ['saves', 'style'], 'word')).toThrow(
			'ambiguous word "s": saves style'
		);
	});

	it('lists what may follow a command of the page that misses words, and refuses words past one that takes none', async () => {
		const k = await page();
		const scope = { conversation: { id: 'c', title: 'Trip' } };
		expect((await k.run('title', 'user', scope)).text).toBe('! Trip <title>');
		expect((await k.run('title', 'user')).text).toBe('! <title>');
		expect((await k.run('show title extra', 'user', scope)).text).toBe(
			'% nothing goes after show title: extra'
		);
		expect((await k.run('show title', 'user', scope)).ok).toBe(true);
		const batch = await k.run('set chat system-prompt blue\ntitle', 'user', scope);
		expect(batch.text).toBe(
			'% line 2: "title" misses words, it may go on with: Trip <title>\n% nothing applied'
		);
		expect(k.settings.get('chat system-prompt')).toBe('');
	});

	it('lets the engine forget what a batch stopped while the network answered had asked', async () => {
		const k = await page();
		const { engine } = await import('../src/lib/shared.js');
		const stop = new AbortController();
		vi.stubGlobal(
			'fetch',
			vi.fn(
				(_: unknown, init?: RequestInit) =>
					new Promise<Response>((_, fail) => {
						init?.signal?.addEventListener('abort', () => fail(new Error('stopped')));
						stop.abort();
					})
			)
		);
		expect((await k.run('set endpoints url hf http://hf/v1', 'user')).ok).toBe(true);
		const forgot = vi.spyOn(engine, 'forget');
		await expect(k.run('show models', 'user', { signal: stop.signal })).rejects.toThrow();
		expect(forgot).toHaveBeenCalledTimes(1);
		expect(forgot.mock.calls[0][0]).toHaveLength(1);
	});

	it('tells the command a line spells, a start of each word being enough, none when it spells none', async () => {
		await page();
		const { engine } = await import('../src/lib/shared.js');
		expect(engine.path('det')).toEqual(['detach']);
		expect(engine.path('sh ver')).toEqual(['show', 'version']);
		expect(engine.path('set chat model m/x')).toEqual(['set']);
		expect(engine.path('')).toEqual([]);
		expect(engine.path('nothing here')).toEqual([]);
	});

	it('removes from the lines of a model the value of a secret, and completes a line from what its modules serve', async () => {
		const k = await page();
		expect(k.redact('set mcp key a sk-x\nshow mcp\nset mcp key a\nset mcp key a "sk')).toBe(
			'set mcp key a <removed>\nshow mcp\nset mcp key a\nset mcp key a <removed>'
		);
		vi.stubGlobal(
			'fetch',
			vi.fn(
				async () =>
					new Response(JSON.stringify({ data: [{ id: 'qwen' }, { id: 'glm' }] }), {
						headers: { 'content-type': 'application/json' }
					})
			)
		);
		await k.run('set endpoints url hf http://hf/v1', 'user');
		const known = await k.known('user');
		expect(k.suggest('set chat model hf/q', 'user', known)).toEqual(['hf/qwen']);
		expect(k.suggest('show chat |inc', 'user')).toEqual(['include']);
		expect(k.settings.get('tools use', 'nowhere')).toBe('consent');
	});

	it('offers a configuration as a file, its secrets in it, and runs the lines of a file it is given', async () => {
		const k = await page();
		await k.run('set mcp url a http://a/mcp\nset mcp key a sk-a', 'user');
		const offered: { name: string; text: string }[] = [];
		const offer = async (name: string, text: string) => (offered.push({ name, text }), true);
		expect((await k.run('export run', 'user', { offer })).text).toMatch(
			/^! exported running-config to /
		);
		expect(offered[0].text).toBe('set mcp key a sk-a\nset mcp url a http://a/mcp\n');
		const next = await page();
		const conversations = { list: () => [], unpack: async () => ({ added: [], skipped: [] }) };
		const picked = { pick: async () => offered[0].text, conversations: conversations as never };
		expect((await next.run('import', 'user', picked)).text).toBe(
			'! ran 2 lines of the file\n+ ! mcp key a is set\n+ set mcp url a http://a/mcp'
		);
		expect(next.settings.reveal('mcp key', 'a')).toBe('sk-a');
	});

	it('verifies a module against the network before a batch that changes it applies', async () => {
		const k = await page();
		const { default: endpoints } = await import('../src/modules/endpoints.js');
		const seen: (string | undefined)[] = [];
		vi.spyOn(endpoints, 'verify').mockImplementation(async (config) => {
			seen.push(config.get('endpoints url', 'e'));
			return config.get('endpoints url', 'e') === 'http://bad/v1' ? 'the network says no' : null;
		});
		expect((await k.run('set endpoints url e http://bad/v1', 'user')).text).toBe(
			'% endpoints: the network says no'
		);
		expect(k.settings.get('endpoints url', 'e')).toBeUndefined();
		expect((await k.run('set endpoints url e http://e/v1', 'user')).ok).toBe(true);
		expect(seen).toEqual(['http://bad/v1', 'http://e/v1']);
		await k.run('set chat system-prompt blue', 'user');
		expect(seen).toHaveLength(2);
	});

	it('runs the commands of the page within a batch, a title taken once the batch holds', async () => {
		const k = await page();
		const conversation = { id: 'c1', title: 'old' };
		const failing = 'title new one\nset chat nothing x';
		expect((await k.run(failing, 'user', { conversation })).ok).toBe(false);
		expect(conversation.title).toBe('old');
		expect((await k.run('title new one\nshow title', 'user', { conversation })).text).toBe(
			'title "new one"\n- title old\n+ title "new one"'
		);
		expect(conversation.title).toBe('new one');
		expect((await k.run('show title', 'user')).text).toBe('% no conversation here');
		expect((await k.run('attach', 'llm')).text).toBe('% attach is reserved to the user');
	});
});
