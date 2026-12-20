import { describe, expect, it } from 'vitest';
import type { Conversation, Entry, Message } from '../src/lib/types.js';
import { TITLE_LENGTH, ago, dayName, stamp } from '../src/lib/config.js';
import { cut, forks, path, source } from '../src/lib/conversation.js';

// a conversation as the events of a server tell it, each message entering
// after the entry named, the leaf moving to it
function told(): Conversation & { say(parent: string | null, message: Message): Entry } {
	const c: Conversation = { id: 'c', title: 't', updated: 0, entries: [], leaf: null };
	return Object.assign(c, {
		say(parent: string | null, message: Message): Entry {
			const entry = { ...message, id: `e${c.entries.length}`, parent, time: 0 };
			c.entries.push(entry);
			c.leaf = entry.id;
			return entry;
		}
	});
}

const texts = (entries: Entry[]) => entries.map((e) => (e.role === 'user' ? e.text : e.role));

describe('a message copied', () => {
	it('gives its source: the text typed, the answer without thinking or calls, the output', () => {
		const answer: Message = {
			role: 'assistant',
			rounds: [
				{ reasoning: 'think', text: 'first', calls: [{ id: 'a', name: 'bash', args: '{}' }] },
				{ reasoning: 'again', text: '', calls: [] },
				{ reasoning: '', text: 'a summary', calls: [], kept: 1 },
				{ reasoning: '', text: 'salut', calls: [] }
			]
		};
		expect(source({ role: 'user', text: 'translate hi' })).toBe('translate hi');
		expect(source(answer)).toBe('first\n\nsalut');
		expect(source({ role: 'cli', input: 'show title', output: 'title Demo', ok: true })).toBe(
			'title Demo'
		);
	});
});

describe('a thread', () => {
	it('reads from the first entry to the leaf, the versions of an entry beside it, oldest first', () => {
		const c = told();
		const one = c.say(null, { role: 'user', text: 'one' });
		c.say(one.id, { role: 'assistant', rounds: [] });
		const uno = c.say(null, { role: 'user', text: 'uno' });
		c.say(uno.id, { role: 'assistant', rounds: [] });
		expect(texts(path(c))).toEqual(['uno', 'assistant']);
		expect(forks(c).get(null)).toEqual([one, uno]);
		c.leaf = one.id;
		expect(texts(path(c))).toEqual(['one']);
	});
});

describe('a message', () => {
	it('reads how long ago it entered in the language of the browser, its moment in full', () => {
		const now = new Date(2026, 9, 9, 14, 37).getTime();
		const back = (seconds: number) => ago(now - seconds * 1000, now, 'en');
		expect(back(20)).toBe('now');
		expect(back(60)).toBe('1 minute ago');
		expect(back(5 * 60 + 59)).toBe('5 minutes ago');
		expect(back(6 * 3600)).toBe('6 hours ago');
		expect(back(30 * 3600)).toBe('yesterday');
		expect(back(3 * 86400)).toBe('3 days ago');
		expect(back(8 * 86400)).toBe('last week');
		expect(back(65 * 86400)).toBe('2 months ago');
		expect(back(400 * 86400)).toBe('last year');
		expect(ago(now - 6 * 3600 * 1000, now, 'fr')).toBe('il y a 6 heures');
		expect(stamp(now, 'fr')).toBe('9 oct. 2026, 14:37');
		const early = new Date(2026, 9, 9, 1, 0).getTime();
		expect(ago(early - 23 * 3600 * 1000, early, 'en')).toBe('23 hours ago');
		expect(ago(early - 26 * 3600 * 1000, early, 'en')).toBe('2 days ago');
	});

	it('names its conversation by its first characters, whole ones, as the server cuts them', () => {
		const wide = '🙂'.repeat(TITLE_LENGTH);
		expect(cut(wide + '🙂', TITLE_LENGTH)).toBe(wide);
		expect(cut('short', TITLE_LENGTH)).toBe('short');
	});

	it('falls under the name of its day: today, yesterday, else its date', () => {
		const now = new Date(2026, 9, 9, 1, 0).getTime();
		const at = (...date: [number, number, number, number]) => new Date(...date).getTime();
		expect(dayName(at(2026, 9, 9, 0), now, 'fr')).toBe('aujourd’hui');
		expect(dayName(at(2026, 9, 8, 23), now, 'fr')).toBe('hier');
		expect(dayName(at(2026, 9, 7, 12), now, 'fr')).toBe('7 oct.');
		expect(dayName(at(2025, 11, 31, 12), now, 'fr')).toBe('31 déc. 2025');
		expect(dayName(at(2026, 9, 8, 2), now, 'en')).toBe('yesterday');
	});
});
