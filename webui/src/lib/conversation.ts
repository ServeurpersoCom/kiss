import type { Conversation, Entry, Message, Round } from './types.js';
import { secrets } from '../engine/keychain.js';
import { seal } from '../engine/seal.js';
import { NEWLINE, PARAGRAPH, SPACE } from './config.js';
import { refused } from './shared.js';

// conversations as a file: a marker naming what it holds, then the
// conversations as the browser stores them, ids included
const MARK = 'kiss';
const KIND = 'conversations';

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

// what a turn the user stopped says
export const TURN_STOPPED = 'Stopped';

// the conversation that changed last comes first
export const newest = (a: { updated: number }, b: { updated: number }): number =>
	b.updated - a.updated;

// the outcome of a call stopped once sent: its tool may have acted
export const STOPPED = 'Stopped before it answered: the tool may have acted';

// what a call stopped once sent holds: the output it gave while it ran, then
// the line that says it stopped
export const stopped = (output = ''): string =>
	output === '' ? STOPPED : output + (output.endsWith(NEWLINE) ? '' : NEWLINE) + STOPPED;

// what of a turn holds once it stops or leaves the page: the calls that ran,
// those sent as stopped, with the arguments they went with, the rounds that
// streamed something, and a summary once it finished; a call never sent never
// ran
export function settled(rounds: readonly Round[]): Round[] {
	return rounds
		.map((r) => ({
			...r,
			calls: r.calls.flatMap(({ sent, ...c }) => {
				if (c.ok !== undefined) return [c];
				return sent ? [{ ...c, result: stopped(c.result), ok: false }] : [];
			})
		}))
		.filter((r) =>
			r.kept === undefined ? r.reasoning || r.text || r.calls.length : !r.folding && r.text
		);
}

// the entries as they settled, even while the model answers
export function stored(entries: readonly Entry[]): Entry[] {
	return entries.map((e) => (e.role === 'assistant' ? { ...e, rounds: settled(e.rounds) } : e));
}

// the entries by their id
function index(c: Conversation): Map<string, Entry> {
	return new Map(c.entries.map((e) => [e.id, e]));
}

// the bits of a UUID that say it is random, version 4 of RFC 9562
const UUID_VERSION = 0x40;
const UUID_VARIANT = 0x80;

// a random UUID from getRandomValues, which a page served over plain HTTP has
// too, unlike randomUUID
export function uuid(): string {
	const b = crypto.getRandomValues(new Uint8Array(16));
	b[6] = (b[6] & 0x0f) | UUID_VERSION;
	b[8] = (b[8] & 0x3f) | UUID_VARIANT;
	const h = Array.from(b, (x) => x.toString(16).padStart(2, '0')).join('');
	return `${h.slice(0, 8)}-${h.slice(8, 12)}-${h.slice(12, 16)}-${h.slice(16, 20)}-${h.slice(20)}`;
}

// a message entering the conversation after an entry, none for a first one; the
// leaf moves to it; returns the entry as the conversation holds it
export function append(c: Conversation, parent: string | null, message: Message): Entry {
	c.entries.push({ ...message, id: uuid(), parent, time: Date.now() });
	const entry = c.entries[c.entries.length - 1];
	c.leaf = entry.id;
	return entry;
}

// an entry leaves the conversation, the entries following it following its
// parent in their order, the leaf moving to its parent when it is the leaf
export function drop(c: Conversation, id: string): void {
	const entry = index(c).get(id)!;
	c.entries = c.entries.filter((e) => e !== entry);
	for (const e of c.entries) if (e.parent === id) e.parent = entry.parent;
	if (c.leaf === id) c.leaf = entry.parent;
}

// the entries from the first one to the leaf: the thread, and the history the
// model reads
export function path(c: Conversation): Entry[] {
	const byId = index(c);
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

// the last entry written under an entry, itself included: a branch comes back
// as it was last written in
export function latest(c: Conversation, id: string): string {
	const byId = index(c);
	const under = (e: Entry | undefined): boolean => {
		for (; e; e = e.parent === null ? undefined : byId.get(e.parent)) if (e.id === id) return true;
		return false;
	};
	return [...c.entries].reverse().find(under)!.id;
}

// one conversation or many, as they settled, sealed by the keychain
export function serialize(conversations: readonly Conversation[]): string {
	const file = {
		[MARK]: KIND,
		conversations: conversations.map((c) => ({
			id: c.id,
			title: c.title,
			updated: c.updated,
			...(c.pinned ? { pinned: c.pinned } : {}),
			leaf: c.leaf,
			entries: stored(c.entries)
		}))
	};
	return seal(file, secrets()) + NEWLINE;
}

// the one conversation a prefix of its id names
export function named(conversations: readonly Conversation[], prefix: string): Conversation {
	const hits = conversations.filter((c) => c.id.startsWith(prefix));
	if (hits.length > 1) {
		throw new Error(`ambiguous conversation "${prefix}": ${hits.map((c) => c.id).join(SPACE)}`);
	}
	if (!hits.length) throw new Error(`unknown conversation "${prefix}"`);
	return hits[0];
}

// the conversations of a file whose id is new, and those already here
export function fresh(
	file: readonly Conversation[],
	present: readonly Conversation[]
): { added: Conversation[]; skipped: Conversation[] } {
	const ids = new Set(present.map((c) => c.id));
	return { added: file.filter((c) => !ids.has(c.id)), skipped: file.filter((c) => ids.has(c.id)) };
}

// a file as written by serialize, whole or refused with where it goes wrong,
// as the server reads one: every conversation once, each a tree
export function parse(text: string): Conversation[] {
	refused(text);
	return (JSON.parse(text) as { conversations: Conversation[] }).conversations;
}
