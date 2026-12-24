import type { Grant, Library, Role, Verdict } from '../engine/engine.js';
import { app, pose as posing, type Asking, type Posed } from './app.svelte.js';
import { REFUSE } from '../engine/engine.js';
import {
	CONFIG_EXTENSION,
	FILE_EXTENSION,
	JSON_TYPE,
	NEWLINE,
	SLASH,
	SPACE,
	TEXT_TYPE
} from './config.js';
import { NEW_DRAFT, draftOf, keep } from './drafts.js';
import { mirror, run, settings } from '../engine/host.js';
import { engine } from './shared.js';
import * as local from './local.js';
import { doors, offered } from './servers.js';
import { display } from '../rendering/display.svelte.js';
import type { Pulse } from './pulse.js';
import {
	ATTACH,
	DETACH,
	PAGE_COMMANDS,
	act,
	attached,
	follow as attaching,
	home,
	serve,
	turnOf
} from './sync.js';

export { app };

// the clock of the turn a conversation answers now, if any, read at every
// frame of the screen and never through the state of the page
export const pulseOf = (id: string): Pulse | undefined => turnOf(id);

// whether the model answers in the open conversation now
export const answering = (): boolean => !!app.current && app.current.id in app.replies;

// what asks the user from the page itself, in no conversation: the key of a
// server the page reaches, a command the page runs while attached
const PAGE = '';

// the question a conversation shows, the first it or the page asks, if any
export const askOf = (id: string | undefined): Posed | undefined =>
	app.asks.find((q) => q.from === id || q.from === PAGE);

// the conversation named by the URL hash, or none
function follow(): void {
	const id = location.hash.slice(1);
	app.current = app.conversations.find((c) => c.id === id) ?? null;
}

// the lines the model of the server runs on the page, with the rights of a
// model, its questions asked in the conversation of its turn and answered no
// once the run stops
function serving(id: string, lines: string, signal: AbortSignal) {
	return stopping(id, signal, ran(lines, 'llm', { ...reach(id), signal, grant: granting(id) }));
}

// the questions of a conversation answered no once the run that asks them
// stops; a run over listens no more, as what stops it then stops the turn
// that moved on, whose next call asks its own questions in that conversation
function stopping<T>(id: string, signal: AbortSignal, running: Promise<T>): Promise<T> {
	const stopped = () => refuse(id);
	signal.addEventListener('abort', stopped, { once: true });
	return running.finally(() => signal.removeEventListener('abort', stopped));
}

// the lines the config tool of the page runs for a turn of its own, with the
// rights of the model that called it or of the user who typed them, in the
// conversation of the turn; their questions are asked there and answered no
// once the turn stops, the time the user takes on them leaving its clock
function lining(
	id: string,
	lines: string,
	role: Role,
	signal: AbortSignal,
	spent: (ms: number) => void
) {
	return stopping(
		id,
		signal,
		run(lines, role, {
			...reach(id, spent),
			signal,
			conversation: { id },
			grant: granting(id, spent)
		})
	);
}

// once the turns of the page moved: the thread reads the item of each tool by
// the name its round served it under, and a page a turn kept from attaching
// attaches once that turn left
function moved(): void {
	display.items = offered(settings).items;
	attaching();
}

// the page follows the conversations the browser keeps, once they entered its
// core, unless it is attached to a server, whose lines it runs
export async function restore(): Promise<void> {
	serve({ run: serving });
	local.serve({ run: lining, changed: mirror, moved });
	await local.load();
	home();
	follow();
	addEventListener('hashchange', follow);
}

export function open(id: string): void {
	app.sidebar = false;
	location.hash = id;
}

export function newChat(): void {
	app.sidebar = false;
	history.pushState(null, '', location.pathname + location.search);
	app.current = null;
}

// what an action of the user tells when it does not go through
const failed = (e: Error): void => console.error(e.message);

// pinned atop the sidebar, or back under its day
export async function pin(id: string): Promise<void> {
	const conversation = app.conversations.find((c) => c.id === id);
	if (conversation) await act('pin', { id, pinned: !conversation.pinned }).catch(failed);
}

// the conversations go, their turns stopping
export async function remove(ids: readonly string[]): Promise<void> {
	await act('erase', { ids }).catch(failed);
}

// the browser saves a file, conversations as JSON, a configuration as text; it
// does so on a gesture of the user only
export function deliver(name: string, text: string): void {
	const type = name.endsWith(FILE_EXTENSION) ? JSON_TYPE : TEXT_TYPE;
	const url = URL.createObjectURL(new Blob([text], { type }));
	const a = document.createElement('a');
	a.href = url;
	a.download = name;
	a.click();
	URL.revokeObjectURL(url);
}

// the text of a file the user picks, conversations or a configuration, none
// when they pick none; the browser opens its picker on a gesture of the user
// only
export function choose(): Promise<string | null> {
	return new Promise((resolve) => {
		const input = document.createElement('input');
		input.type = 'file';
		input.accept = `${FILE_EXTENSION},${CONFIG_EXTENSION}`;
		input.onchange = () => {
			const file = input.files?.[0];
			if (file) file.text().then(resolve, () => resolve(null));
			else resolve(null);
		};
		input.oncancel = () => resolve(null);
		input.click();
	});
}

// the conversations the browser keeps, as a batch of the page reaches them
const library: Library = local.library;

// whether a CLI line is one an attached page runs itself
function own(input: string): boolean {
	return PAGE_COMMANDS.includes(engine.path(input).join(SPACE));
}

// a batch the page runs itself, the conversations it changed told to whoever
// follows them
async function ran(...batch: Parameters<typeof run>) {
	const result = await run(...batch);
	local.tend();
	return result;
}

// a line the page runs itself, in no conversation, what it says going to the
// console, and why the page runs it told with what it asks the user; whether
// it went through
async function page(input: string, why?: string): Promise<boolean> {
	const result = await ran(input, 'user', reach(PAGE, undefined, why));
	if (!result.ok) console.error(result.text);
	return result.ok;
}

// the page attached to its server or detached from it, as the line of either
// does it; while its server does not come for a key it refuses, the page asks
// that key again instead, so a question the user left is one click away
export async function toggle(): Promise<boolean> {
	if (app.link?.problem && (await doors(settings)).locked) {
		await unlock();
		return true;
	}
	return page(attached() ? DETACH : ATTACH);
}

// A steering message belongs to the turn alone, even when its HTTP
// answer is lost. A failed ordinary line stays in its own empty draft
// while the conversation still exists.
export async function send(text: string): Promise<boolean> {
	const id = app.current?.id;
	const turn = app.current?.turn?.id;
	const sent = await sending(id, text, turn);
	const draft = id ?? NEW_DRAFT;
	if (!sent && !turn && (!id || app.conversations.some((c) => c.id === id)) && !draftOf(draft))
		keep(draft, text);
	return sent;
}

// a message goes to the agent of the server the page follows, a command runs
// on it, except one an attached page runs itself
async function sending(id: string | undefined, text: string, turn?: string): Promise<boolean> {
	const cli = text.startsWith(SLASH);
	const input = text.slice(SLASH.length);
	if (cli && attached() && own(input)) return page(input);
	try {
		const body = cli ? { input } : { text, turn };
		const sent = await act(cli ? 'command' : 'send', id ? { id, ...body } : body);
		if (!id && sent.id) open(sent.id);
		return true;
	} catch (e) {
		failed(e as Error);
		return false;
	}
}

// the MCP servers of the page unlocked, as the core tells each step: the key
// of a server that takes no request without it is asked, as the line set mcp
// key <name> does, on the page, in no conversation, the card telling why,
// again while the key is wrong, until the user gives none; then the browser
// keeps each server that serves its tools with the key typed, the item
// written whole to the startup-config, whatever else the running
// configuration leaves unsaved, so a key is typed once
export async function unlock(): Promise<void> {
	const given: string[] = [];
	const typed: string[] = [];
	for (;;) {
		const step = await doors(settings, given, typed);
		if (step.again) continue;
		if (!step.ask) {
			for (const taken of step.keep) await page(`write mcp ${taken}`);
			return;
		}
		const taken = await page(`set mcp key ${step.ask}`, step.why);
		(taken ? typed : given).push(step.ask);
	}
}

// an entry of the user edited: the line enters as a new version beside it, so
// the model starts over from the very prefix it had, the branch edited kept; a
// text left as it was enters nothing; a message that waits for the turn
// takes the text as it waits
export async function edit(id: string, text: string): Promise<void> {
	const c = app.current;
	if (!c) return;
	const waiting = c.waiting?.find((w) => w.id === id);
	if (waiting) {
		if (!c.turn || waiting.text === text) return;
		await act('edit', { id: c.id, entry: id, text, turn: c.turn.id }).catch(failed);
		return;
	}
	const entry = c.entries.find((e) => e.id === id);
	if (entry?.role !== 'user' || entry.text === text || answering()) return;
	await act('edit', { id: c.id, entry: id, text }).catch(failed);
}

// the model answers a message of the user again, the answer entering as a
// version beside those it had: from the message itself or from an answer to
// it; a summary writes itself again from the entry it follows
export async function retry(id: string): Promise<void> {
	if (!app.current || answering()) return;
	await act('retry', { id: app.current.id, entry: id }).catch(failed);
}

// a slash command leaves the open conversation: the model never reads one, so
// its history stays as it was; a conversation left with no entry goes with
// it; a message that waits for the turn leaves it the same way
export async function dismiss(id: string): Promise<void> {
	const c = app.current;
	if (!c) return;
	const waiting = c.waiting?.some((w) => w.id === id);
	if (waiting && !c.turn) return;
	await act('drop', { id: c.id, entry: id, turn: waiting ? c.turn?.id : undefined }).catch(failed);
}

// another version shows, as it was last written in
export async function browse(id: string): Promise<void> {
	if (!app.current || answering()) return;
	await act('browse', { id: app.current.id, entry: id }).catch(failed);
}

// a message of the user leaves with all that follows it
export async function prune(id: string): Promise<void> {
	if (!app.current || answering()) return;
	await act('prune', { id: app.current.id, entry: id }).catch(failed);
}

// asks the user of a conversation to let the model make a change
const granting =
	(id: string, spent?: (ms: number) => void) =>
	(request: Grant): Promise<Verdict> =>
		posing(id, (settle) => ({ kind: 'grant', request, settle }), spent);

// what a batch of the page reaches from a conversation: the conversations, and
// the questions it may ask the user: the value of a secret key, whether the
// file offered is saved, the text of a file picked, whether a command goes on;
// spent takes the time each stood
function reach(from: string, spent?: (ms: number) => void, why?: string) {
	const pose = <T>(ask: (settle: (answer: T) => void) => Asking): Promise<T> =>
		posing(from, ask, spent);
	// why the page asks, then what the batch tells of the secret, a line each
	const told = (note?: string) => [why, note].filter((line) => line).join(NEWLINE) || undefined;
	return {
		conversations: library,
		secret: (key: string, note?: string): Promise<string | null> =>
			pose((settle) => ({ kind: 'secret', key, note: told(note), settle })),
		offer: (name: string, text: string): Promise<boolean> =>
			pose((settle) => ({ kind: 'offer', name, text, settle })),
		pick: (): Promise<string | null> => pose((settle) => ({ kind: 'pick', settle })),
		confirm: (question: string): Promise<boolean> =>
			pose((settle) => ({ kind: 'confirm', question, settle }))
	};
}

// the turn of a conversation stops
export function stop(id: string): void {
	const turn = app.conversations.find((c) => c.id === id)?.turn;
	if (turn) void act('stop', { id, turn: turn.id }).catch(failed);
}

// every question a conversation asks the page answered no
function refuse(id: string): void {
	for (const ask of app.asks.filter((q) => q.from === id)) {
		if (ask.kind === 'grant') ask.settle(REFUSE);
		else if (ask.kind === 'offer' || ask.kind === 'confirm') ask.settle(false);
		else ask.settle(null);
	}
}
