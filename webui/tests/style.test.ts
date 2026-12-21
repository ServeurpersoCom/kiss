import { describe, expect, it, vi } from 'vitest';
import { compile } from 'svelte/compiler';
import { scope } from '../src/lib/config.js';
import style from '../src/rendering/modules/style.js';
import { app, restore, send, stop } from '../src/lib/state.svelte.js';
import type { ConfigReader as Config } from '../src/engine/engine.js';

// the browser database stays out: the conversations live in the page alone
vi.mock('../src/lib/db.js', () => ({
	listConversations: async () => [],
	keepConversations: async () => [],
	takeConversations: async () => ({ files: [], gone: [] })
}));

// every component of the page, its source by its file
const sources = import.meta.glob<string>('../src/**/*.svelte', {
	query: '?raw',
	import: 'default',
	eager: true
});
const name = (file: string): string => file.replace(/^.*\/|\.svelte$/g, '');

describe('style', () => {
	it('scopes the rules of a component by its name, which a style sheet aims at', () => {
		const file = '../src/rendering/components/Composer.svelte';
		const { css } = compile(sources[file], { filename: file, cssHash: scope });
		expect(css!.code).toMatch(/form\.svelte-composer\s*\{/);
		expect(css!.code).not.toMatch(/svelte-(?!composer\b)[a-z0-9]+/);
	});

	it('names every component once, so no two share a class', () => {
		const names = Object.keys(sources).map((f) => name(f).toLowerCase());
		expect(names.length).toBeGreaterThan(1);
		expect(new Set(names).size).toBe(names.length);
	});

	it('holds every style sheet off while a question stands, whatever it sets meanwhile, the variables of the page staying', async () => {
		const media = () => [...document.head.querySelectorAll('style')].slice(-2).map((s) => s.media);
		const config = { names: () => ['cover'], get: () => '.svelte-ask { display: none }' };
		style.apply(config as unknown as Config);
		expect(media()).toEqual(['', '']);
		await restore();
		const sent = send('/import');
		await vi.waitFor(() => expect(app.asks[0]?.kind).toBe('pick'));
		expect(media()).toEqual(['', 'not all']);
		style.apply(config as unknown as Config);
		expect(media()).toEqual(['', 'not all']);
		stop(app.current!.id);
		await sent;
		expect(app.asks).toEqual([]);
		expect(media()).toEqual(['', '']);
	});

	it('writes the variables set as the text of their sheet', () => {
		const defaults = style.keys as Record<string, { default?: string }>;
		const set: Record<string, string> = { 'style bg': '#faf9f5', 'style fg': '#141413' };
		const get = (key: string) => set[key] ?? defaults[key.slice('style '.length)]?.default;
		style.apply({ names: () => [], get } as unknown as Config);
		const variables = [...document.head.querySelectorAll('style')].at(-2)!.textContent;
		expect(variables).toBe(':root { --bg: #faf9f5; --fg: #141413; }');
	});

	it('reads every size of text floored, so no size hides what the thread shows', () => {
		const read = Object.values(sources).filter((s) => /var\(--size-/.test(s));
		expect(read).toEqual([]);
	});
});
