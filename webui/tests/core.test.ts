import { describe, expect, it } from 'vitest';
import { engine, type Given } from '../src/lib/shared.js';

const nothing: Given = { kept: {}, conversations: [] };

describe('the engine of the server, hosted by the page', () => {
	it('starts on a factory configuration and runs a batch as the server does', () => {
		engine.boot('set chat system-prompt factory', 'test', nothing);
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
		expect(() => engine.boot('set chat nothing x', 'test', nothing)).toThrow('unknown key');
	});

	it('waits for the sources of the page, and runs again with what they answered', () => {
		engine.boot('', 'test', nothing);
		const waiting = engine.attempt('set tools use echo on', 'admin', nothing);
		expect(waiting.wants).toEqual(['tools']);
		const tools = [{ group: 'page', names: ['echo'], error: '' }];
		expect(engine.attempt('set tools use echo on', 'admin', nothing, {}, { tools }).text).toBe(
			'+ set tools use echo on'
		);
		// the configuration changed: what the sources answered of the one before
		// is asked again
		expect(engine.attempt('set tools use nowhere on', 'admin', nothing).wants).toEqual(['tools']);
		expect(engine.attempt('set tools use nowhere on', 'admin', nothing, {}, { tools }).text).toBe(
			'% unknown tools "nowhere"'
		);
	});

	it('asks the user what the server asks, and applies once they answered', () => {
		engine.boot('', 'test', nothing);
		const tools = { tools: [{ group: 'page', names: ['echo'], error: '' }] };
		const asked = engine.attempt('set tools use echo on', 'mcp', nothing, {}, tools);
		expect(asked.asks).toEqual([
			{ key: 'tools use echo', to: '', yes: true, along: [], question: 'set tools use echo on' }
		]);
		const typed = { 'tools use echo': 'true' };
		expect(engine.attempt('set tools use echo on', 'mcp', nothing, typed).text).toBe(
			'+ set tools use echo on'
		);
	});

	it('hands the page what a batch keeps, and reads it back from what the page gives', () => {
		engine.boot('', 'test', nothing);
		engine.attempt('set chat system-prompt blue', 'admin', nothing);
		const saved = engine.attempt('copy running-config lab', 'admin', nothing);
		expect(saved.text).toBe('! copied running-config to lab');
		expect(saved.written).toEqual({ lab: 'set chat system-prompt blue\n' });
		const given: Given = { kept: { lab: { text: saved.written.lab, date: 1 } }, conversations: [] };
		engine.attempt('no chat system-prompt', 'admin', given);
		expect(engine.attempt('copy lab running-config', 'admin', given).text).toBe(
			'- set chat system-prompt ""\n+ set chat system-prompt blue'
		);
		expect(engine.attempt('erase lab', 'admin', given).erased).toEqual(['lab']);
	});
});
