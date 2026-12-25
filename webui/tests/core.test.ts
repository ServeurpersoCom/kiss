import { describe, expect, it, vi } from 'vitest';
import type { Role } from '../src/engine/engine.js';
import { engine, type Given, type Said } from '../src/lib/shared.js';

const nothing: Given = { kept: {} };

describe('the engine of the server, hosted by the page', () => {
	it('starts on a factory configuration and runs a batch', () => {
		engine.boot('set system-prompt factory', '', 'test', nothing);
		expect(engine.attempt('show system-prompt', 'user', nothing).text).toBe(
			'set system-prompt factory'
		);
		expect(engine.attempt('set system-prompt blue', 'user', nothing).text).toBe(
			'- set system-prompt factory\n+ set system-prompt blue'
		);
		expect(engine.attempt('set tools nothing x', 'user', nothing)).toMatchObject({
			ok: false,
			text: '% unknown key "tools nothing"'
		});
		expect(() => engine.boot('set tools nothing x', '', 'test', nothing)).toThrow('unknown key');
	});

	it('takes a url relative to its site, which the engine of a server refuses', () => {
		expect(engine.boot('', 'set mcp url backend mcp', 'test', nothing)).toEqual([]);
		expect(engine.values().values['mcp url backend']).toBe('mcp');
		engine.boot('', '', 'test', nothing);
		const run = (lines: string) => engine.attempt(lines, 'user', nothing).text;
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
		const run = (lines: string) => engine.attempt(lines, 'user', nothing);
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
		const run = (lines: string, role: Role, said: Said[] = []) =>
			engine.attempt(lines, role, nothing, {}, [], '', said);
		const lines = 'set system-prompt blue\nshow title | include one';
		const waiting = run(lines, 'user');
		expect(waiting).toMatchObject({ calls: [['show', 'title']], changed: [] });
		expect(
			run(lines, 'user', [{ words: ['show', 'title'], ok: true, text: 'title one\n! two' }]).text
		).toBe('title one\n- set system-prompt ""\n+ set system-prompt blue');
		engine.attempt('no system-prompt', 'user', nothing);
		expect(
			run(lines, 'user', [{ words: ['show', 'title'], ok: false, text: 'no conversation here' }])
				.text
		).toBe('% line 2: no conversation here\n% nothing applied');
		expect(run('attach', 'llm').text).toBe('% attach is reserved to the user');
		expect(run('set system-prompt x\nattach', 'user').text).toBe(
			'% line 2: attach runs alone: send it as the only line\n% nothing applied'
		);
		expect(run('attach now', 'user').calls).toEqual([['attach', 'now']]);
	});

	it('gives the page the configuration that runs, and completes a line', () => {
		engine.boot('set system-prompt factory', '', 'test', nothing);
		const run = (lines: string) => engine.attempt(lines, 'user', nothing).text;
		run('set mcp url a http://a/mcp\nset mcp key a sk-a');
		const now = engine.values();
		expect(now.names.mcp).toEqual(['a']);
		expect(now.values).toMatchObject({
			'system-prompt': 'factory',
			'mcp url a': 'http://a/mcp',
			'mcp key a': 'sk-a',
			'mcp timeout a': '310'
		});
		expect(now.values['model']).toBe('');
		expect(engine.complete('set sy')).toEqual(['system-prompt']);
		expect(engine.complete('set tools use ')).toContain('config');
		expect(engine.complete('sh')).toEqual(['show']);
	});

	it('lets an item go through a proxy, a key the page declares, in place of a url', () => {
		const proxy = { name: 'proxy', kind: 'string' as const, named: true, guard: true };
		const modules = [
			{ name: 'mcp', keys: [proxy] },
			{ name: 'endpoints', keys: [proxy] }
		];
		engine.boot('', '', 'test', nothing, modules);
		const run = (lines: string) => engine.attempt(lines, 'user', nothing).text;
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
		engine.attempt('set mcp url s http://s/mcp', 'user', nothing);
		const waiting = engine.attempt('set tools use s/echo always', 'user', nothing);
		expect(waiting.wants).toMatchObject([{ module: 'tools', server: 's' }]);
		const groups = [{ group: 'mcp s', names: ['s/echo'], error: '' }];
		const tools = (asked: { wants: { id: number }[] }) => [{ id: asked.wants[0].id, groups }];
		expect(
			engine.attempt('set tools use s/echo always', 'user', nothing, {}, tools(waiting)).text
		).toBe('+ set tools use s/echo always');
		// the configuration changed: what the sources answered of the one before
		// is asked again
		const again = engine.attempt('set tools use s/nowhere always', 'user', nothing);
		expect(again.wants).toHaveLength(1);
		expect(
			engine.attempt('set tools use s/nowhere always', 'user', nothing, {}, tools(again)).text
		).toBe('% unknown tools "s/nowhere"');
	});

	it('tells the page what it would else read in the words of a batch', () => {
		// a value as a line writes it
		expect(engine.quote('bare')).toBe('bare');
		expect(engine.quote('two words')).toBe('"two words"');
		// a copy of the running configuration, which the page checks
		expect(engine.attempt('show version', 'user', nothing).saved).toBe(false);
		expect(engine.attempt('copy running-config kept', 'user', nothing).saved).toBe(true);
		// a batch that changed nothing, and one that fails, with its line
		engine.attempt('set system-prompt same', 'user', nothing);
		expect(engine.attempt('set system-prompt same', 'user', nothing).unchanged).toBe(true);
		const broken = engine.attempt('set system-prompt other\nbogus', 'user', nothing);
		expect([broken.ok, broken.line, broken.why.length, broken.why[1]]).toEqual([
			false,
			2,
			2,
			'nothing applied'
		]);
		expect(engine.attempt('bogus', 'user', nothing).line).toBe(0);
		// a command a model sends asks its own yes, a write as a copy
		const [write] = engine.attempt('write system-prompt', 'llm', nothing).asks;
		expect(write.kind).toBe('command');
		expect(write.absent).toBe('nobody is here to confirm the write');
		expect(write.refused).toBe('the user wrote nothing');
		expect(write.shows).toEqual([]);
	});

	it('hands the page what a batch keeps, and reads it back from what the page gives', () => {
		engine.boot('', '', 'test', nothing);
		engine.attempt('set system-prompt blue', 'user', nothing);
		const saved = engine.attempt('copy running-config lab', 'user', nothing);
		expect(saved.text).toBe('! copied running-config to lab');
		expect(saved.written).toEqual({ lab: 'set system-prompt blue\n' });
		const given: Given = { kept: { lab: { text: saved.written.lab, date: 1 } } };
		engine.attempt('no system-prompt', 'user', given);
		expect(engine.attempt('copy lab running-config', 'user', given).text).toBe(
			'- set system-prompt ""\n+ set system-prompt blue'
		);
		expect(engine.attempt('erase lab', 'user', given, { 'erase lab': 'true' }).erased).toEqual([
			'lab'
		]);
	});
});
