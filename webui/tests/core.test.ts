import { describe, expect, it, vi } from 'vitest';
import { engine, type Given, type Said } from '../src/lib/shared.js';

const nothing: Given = { kept: {} };

describe('the engine of the server, hosted by the page', () => {
	it('starts on a factory configuration and runs a batch', () => {
		engine.boot('set chat system-prompt factory', '', 'test', nothing);
		expect(engine.attempt('show chat system-prompt', 'admin', nothing).text).toBe(
			'set chat system-prompt factory'
		);
		expect(engine.attempt('set chat system-prompt blue', 'admin', nothing).text).toBe(
			'- set chat system-prompt factory\n+ set chat system-prompt blue'
		);
		expect(engine.attempt('set chat nothing x', 'admin', nothing)).toMatchObject({
			ok: false,
			text: '% unknown key "chat nothing"'
		});
		expect(() => engine.boot('set chat nothing x', '', 'test', nothing)).toThrow('unknown key');
	});

	it('reads a value through its layers: what is set, the site, the factory, a no taking each back', () => {
		const kept = { 'startup-config': { text: 'set chat nothing y\n', date: 1 } };
		const skipped = engine.boot(
			'set chat system-prompt factory',
			'set chat system-prompt site\nset chat nothing x',
			'test',
			{ kept }
		);
		expect(skipped).toEqual([
			'client.conf skips line 2: unknown key "chat nothing"',
			'startup-config skips line 1: unknown key "chat nothing"'
		]);
		const run = (lines: string) => engine.attempt(lines, 'admin', nothing).text;
		expect(run('show chat system-prompt')).toBe('set chat system-prompt site');
		expect(run('set chat system-prompt blue')).toBe(
			'- set chat system-prompt site\n+ set chat system-prompt blue'
		);
		expect(run('no chat system-prompt')).toBe(
			'- set chat system-prompt blue\n+ set chat system-prompt site'
		);
		expect(run('no chat system-prompt')).toBe(
			'- set chat system-prompt site\n+ set chat system-prompt ""'
		);
		expect(run('show running-config')).toBe('no chat system-prompt');
		expect(engine.attempt('erase running-config', 'admin', nothing).asks).toEqual([
			{
				key: 'erase running-config',
				to: '',
				kind: 'command',
				along: [],
				question: 'erase running-config',
				absent: 'nobody is here to confirm the erase',
				refused: 'the user erased nothing',
				shows: []
			}
		]);
		const yes = { 'erase running-config': 'true' };
		expect(engine.attempt('erase running-config', 'admin', nothing, yes).text).toBe(
			'- set chat system-prompt ""\n+ set chat system-prompt site'
		);
	});

	it('takes a url relative to its site, which the engine of a server refuses', () => {
		expect(engine.boot('', 'set mcp url backend mcp', 'test', nothing)).toEqual([]);
		expect(engine.values().values['mcp url backend']).toBe('mcp');
		engine.boot('', '', 'test', nothing);
		const run = (lines: string) => engine.attempt(lines, 'admin', nothing).text;
		expect(run('set mcp url backend mcp/')).toBe('+ set mcp url backend mcp');
		expect(run('set mcp url far ftp://far.example')).toBe(
			'% mcp url: "ftp://far.example" is not http or https'
		);
	});

	it('takes the modules the page declares, a css key checked by the browser, and names what a batch changed', () => {
		const modules = [
			{
				name: 'style',
				keys: [
					{ name: 'accent', kind: 'css' as const, property: 'color', default: 'red' },
					{ name: 'sheet', kind: 'string' as const, named: true }
				]
			},
			{ name: 'mcp', keys: [{ name: 'proxy', kind: 'string' as const, named: true, guard: true }] }
		];
		vi.stubGlobal('CSS', {
			supports: (property: string, value: string) => property === 'color' && value !== '12px'
		});
		engine.boot('', '', 'test', nothing, modules);
		const run = (lines: string) => engine.attempt(lines, 'admin', nothing);
		expect(run('set style accent blue')).toMatchObject({
			text: '- set style accent red\n+ set style accent blue',
			changed: ['style']
		});
		expect(run('set style accent 12px').text).toBe('% style accent: "12px" is not a color');
		expect(run('set mcp url k http://k/mcp').changed).toEqual(['mcp']);
		expect(run('show style').changed).toEqual([]);
		engine.boot('', '', 'test', nothing);
		expect(run('set style accent blue').text).toBe('% unknown key "style"');
		expect(run('set mcp proxy k x').text).toContain('unknown key "mcp proxy"');
	});

	it('waits for the commands the page runs itself, then prints what they said or fails on it', () => {
		const commands = [
			{ path: ['show', 'title'] },
			{ path: ['attach'], alone: true, reserved: 'user' }
		];
		engine.boot('', '', 'test', nothing, [], commands);
		const run = (lines: string, role: 'admin' | 'mcp', said: Said[] = []) =>
			engine.attempt(lines, role, nothing, {}, [], '', said);
		const lines = 'set chat system-prompt blue\nshow title | include one';
		const waiting = run(lines, 'admin');
		expect(waiting).toMatchObject({ calls: [['show', 'title']], changed: [] });
		expect(
			run(lines, 'admin', [{ words: ['show', 'title'], ok: true, text: 'title one\n! two' }]).text
		).toBe('title one\n- set chat system-prompt ""\n+ set chat system-prompt blue');
		engine.attempt('no chat system-prompt', 'admin', nothing);
		expect(
			run(lines, 'admin', [{ words: ['show', 'title'], ok: false, text: 'no conversation here' }])
				.text
		).toBe('% line 2: no conversation here\n% nothing applied');
		expect(run('attach', 'mcp').text).toBe('% attach is reserved to the user');
		expect(run('set chat system-prompt x\nattach', 'admin').text).toBe(
			'% line 2: attach runs alone: send it as the only line\n% nothing applied'
		);
		expect(run('attach now', 'admin').calls).toEqual([['attach', 'now']]);
	});

	it('gives the page the configuration that runs, and completes a line', () => {
		engine.boot('set chat system-prompt factory', '', 'test', nothing);
		const run = (lines: string) => engine.attempt(lines, 'admin', nothing).text;
		run('set mcp url a http://a/mcp\nset mcp key a sk-a');
		const now = engine.values();
		expect(now.names.mcp).toEqual(['a']);
		expect(now.values).toMatchObject({
			'chat system-prompt': 'factory',
			'mcp url a': 'http://a/mcp',
			'mcp key a': 'sk-a',
			'mcp timeout a': '310'
		});
		expect(now.values['chat model']).toBe('');
		expect(engine.complete('set chat s')).toEqual(['system-prompt']);
		expect(engine.complete('set tools use ', { tools: ['echo'] })).toContain('echo');
		expect(engine.complete('sh')).toEqual(['show']);
	});

	it('lets an item go through a proxy, a key the page declares, in place of a url', () => {
		const proxy = { name: 'proxy', kind: 'string' as const, named: true, guard: true };
		const modules = [
			{ name: 'mcp', keys: [proxy] },
			{ name: 'endpoints', keys: [proxy] }
		];
		engine.boot('', '', 'test', nothing, modules);
		const run = (lines: string) => engine.attempt(lines, 'admin', nothing).text;
		expect(run('set endpoints proxy hf k')).toBe(
			'% endpoints: endpoints proxy hf: no mcp k -> a proxy names the KiSS server holding route hf, one of mcp '
		);
		expect(run('set mcp url k http://k/mcp\nset endpoints proxy hf k')).toBe(
			'+ set endpoints proxy hf k\n+ set mcp url k http://k/mcp'
		);
		expect(run('set mcp url z http://z/mcp\nset mcp proxy z z')).toBe(
			'% mcp: mcp proxy z names the server itself\n% nothing applied'
		);
		expect(run('set endpoints timeout x 5')).toBe('% endpoints: endpoints url x is not set');
	});

	it('waits for the sources of the page, and runs again with what they answered', () => {
		engine.boot('', '', 'test', nothing);
		const waiting = engine.attempt('set tools use echo always', 'admin', nothing);
		expect(waiting.wants.map((w) => w.module)).toEqual(['tools']);
		const groups = [{ group: 'page', names: ['echo'], error: '' }];
		const tools = (asked: { wants: { id: number }[] }) => [{ id: asked.wants[0].id, groups }];
		expect(
			engine.attempt('set tools use echo always', 'admin', nothing, {}, tools(waiting)).text
		).toBe('+ set tools use echo always');
		// the configuration changed: what the sources answered of the one before
		// is asked again
		const again = engine.attempt('set tools use nowhere always', 'admin', nothing);
		expect(again.wants).toHaveLength(1);
		expect(
			engine.attempt('set tools use nowhere always', 'admin', nothing, {}, tools(again)).text
		).toBe('% unknown tools "nowhere"');
	});

	it('asks the user what the server asks, and applies once they answered', () => {
		engine.boot('', '', 'test', nothing);
		const groups = [{ group: 'page', names: ['echo'], error: '' }];
		const waiting = engine.attempt('set tools use echo always', 'mcp', nothing);
		expect(waiting.wants).toHaveLength(1);
		const tools = [{ id: waiting.wants[0].id, groups }];
		const asked = engine.attempt(
			'set tools use echo always',
			'mcp',
			nothing,
			{},
			tools,
			'',
			[],
			[],
			false
		);
		expect(asked.asks).toEqual([
			{
				key: 'tools use echo',
				to: '',
				kind: 'change',
				along: [],
				question: 'set tools use echo always',
				absent: '',
				refused: '',
				shows: ['+ set tools use echo always']
			}
		]);
		const typed = { 'tools use echo': 'true' };
		expect(
			engine.attempt('set tools use echo always', 'mcp', nothing, typed, [], '', [], [], false).text
		).toBe('+ set tools use echo always');
	});

	it('tells the page what it would else read in the words of a batch', () => {
		// a value as a line writes it
		expect(engine.quote('bare')).toBe('bare');
		expect(engine.quote('two words')).toBe('"two words"');
		// a copy of the running configuration, which the page checks
		expect(engine.attempt('show version', 'admin', nothing).saved).toBe(false);
		expect(engine.attempt('copy running-config kept', 'admin', nothing).saved).toBe(true);
		// a batch that changed nothing, and one that fails, with its line
		engine.attempt('set chat system-prompt same', 'admin', nothing);
		expect(engine.attempt('set chat system-prompt same', 'admin', nothing).unchanged).toBe(true);
		const broken = engine.attempt('set chat system-prompt other\nbogus', 'admin', nothing);
		expect([broken.ok, broken.line, broken.why.length, broken.why[1]]).toEqual([
			false,
			2,
			2,
			'nothing applied'
		]);
		expect(engine.attempt('bogus', 'admin', nothing).line).toBe(0);
		// a command a model sends asks its own yes, a write as a copy
		const [write] = engine.attempt('write chat system-prompt', 'mcp', nothing).asks;
		expect(write.kind).toBe('command');
		expect(write.absent).toBe('nobody is here to confirm the write');
		expect(write.refused).toBe('the user wrote nothing');
		expect(write.shows).toEqual([]);
	});

	it('hands the page what a batch keeps, and reads it back from what the page gives', () => {
		engine.boot('', '', 'test', nothing);
		engine.attempt('set chat system-prompt blue', 'admin', nothing);
		const saved = engine.attempt('copy running-config lab', 'admin', nothing);
		expect(saved.text).toBe('! copied running-config to lab');
		expect(saved.written).toEqual({ lab: 'set chat system-prompt blue\n' });
		const given: Given = { kept: { lab: { text: saved.written.lab, date: 1 } } };
		engine.attempt('no chat system-prompt', 'admin', given);
		expect(engine.attempt('copy lab running-config', 'admin', given).text).toBe(
			'- set chat system-prompt ""\n+ set chat system-prompt blue'
		);
		expect(engine.attempt('erase lab', 'admin', given, { 'erase lab': 'true' }).erased).toEqual([
			'lab'
		]);
	});
});
