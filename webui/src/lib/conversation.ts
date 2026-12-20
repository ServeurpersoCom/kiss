import type { Conversation, Entry, Image, Message } from './types.js';
import { PARAGRAPH } from './config.js';

// the conversations as the page reads them: the core of the server holds and
// changes them, the page shows what its events tell

// the text a message holds as written, for the clipboard: what the user
// typed, what the model answered without its thinking, calls and summaries,
// what a command printed
export function source(m: Message): string {
	switch (m.role) {
		case 'user':
			return m.text;
		case 'assistant':
			return m.rounds
				.filter((r) => r.kept === undefined)
				.map((r) => r.text)
				.filter((text) => text)
				.join(PARAGRAPH);
		case 'cli':
			return m.output;
	}
}

// the first characters of a text, whole ones, as the server cuts a title
export const cut = (text: string, characters: number): string =>
	[...text].slice(0, characters).join('');

// the conversation that changed last comes first
export const newest = (a: { updated: number }, b: { updated: number }): number =>
	b.updated - a.updated;

// the entries from the first one to the leaf: the thread, and the history the
// model reads
export function path(c: Conversation): Entry[] {
	const byId = new Map(c.entries.map((e) => [e.id, e]));
	const out: Entry[] = [];
	for (let id = c.leaf; id !== null;) {
		const entry = byId.get(id)!;
		out.push(entry);
		id = entry.parent;
	}
	return out.reverse();
}

// the versions of every entry, by the entry they follow, oldest first
export function forks(c: Conversation): Map<string | null, Entry[]> {
	const out = new Map<string | null, Entry[]>();
	for (const e of c.entries) out.set(e.parent, [...(out.get(e.parent) ?? []), e]);
	return out;
}

// an image as a URL that holds it
export const dataUrl = (image: Image): string => `data:${image.mime};base64,${image.data}`;
