import type { Assistant, Conversation, Outcome, Run, Turn } from './types.js';
import { ATTACHED_STORAGE_KEY, JSON_TYPE, NEWLINE, storeName } from './config.js';
import type { Verdict } from '../engine/engine.js';
import { app, last, pose, withdraw, type Asking } from './app.svelte.js';
import { keep } from './drafts.js';
import { fill } from './form.js';
import { pulse, type Pulse } from './pulse.js';
import { secrets } from '../engine/keychain.js';
import { sealText } from '../engine/seal.js';
import { newest } from './conversation.js';
import * as local from './local.js';
import { host } from './shared.js';

// the page follows the conversations of a KiSS server: it shows them as the
// events of the server tell them and never writes one, the server changing
// them as the actions of the user ask. Attached, that server is the mcp item
// backend, followed by one stream over the network; detached, it is the page
// itself, whose core answers the same events and the same actions, on the
// conversations the browser keeps. The browser keeps which of the two attach
// or detach left; until either runs, a page with a backend, the one a KiSS
// server serves, is attached

// the mcp item the page attaches to
export const BACKEND = 'backend';
const ON = 'on';
const OFF = 'off';
// the commands an attached page runs itself, every other line running on the
// server: those that attach and detach the page
export const ATTACH = 'attach';
export const DETACH = 'detach';
export const PAGE_COMMANDS = [ATTACH, DETACH];

// the actions a page sends, as the server names them
type Action =
	| 'send'
	| 'command'
	| 'complete'
	| 'edit'
	| 'retry'
	| 'stop'
	| 'answer'
	| 'pin'
	| 'browse'
	| 'drop'
	| 'erase';
// the conversations API of the server: the stream, and the path of an action
const EVENTS = 'conversations/events';
const ACTIONS = 'conversations/';
// the protocol of the events this page reads
const SYNC_PROTOCOL = 1;
// the time before a stream that ended opens again
export const SYNC_RETRY_MS = 2000;
// the silence after which a stream counts as cut: the server writes at least
// every SYNC_IDLE_MS, so three times that without a message is a connection
// gone; a server that refuses closes the stream as a policy violation
const SYNC_IDLE_MS = 15000;
export const SYNC_SILENCE_MS = 3 * SYNC_IDLE_MS;
const POLICY_VIOLATION = 1008;
// the status of an action applied that answers nothing
const NO_CONTENT = 204;

// what each conversation of a server asks for its turn, while the turn asks
// it: the number of the question of the server, the number of the question
// the page shows now, and what stops the lines it asks this page to run
const questions = new Map<string, { question: number; shown: number; stop?: AbortController }>();
// what the lines of a question answered on this page, by conversation, kept
// while its server shows that question: inside one message a server shows a
// question again, with a conversation it sends whole or as a stream opens
// anew, and its lines run once; a message that ends without the question
// ends what is kept
const ran = new Map<string, { server: string; question: number; lines: string; out: Outcome }>();
// the clock of each turn of a server, by conversation, on the clock of the
// page, read at every frame of the screen
const turns = new Map<string, Pulse>();
// what a moment of the server adds to read on performance.now(), as the
// first event of the stream sets it
let shift = 0;
// the server followed now, by where it goes, what a request to it carried as
// the page began to follow it, and what ends its stream
let followed: { url: string; key: string; stop: AbortController } | null = null;

// what the page does for the server it is attached to: it runs the lines the
// model of the server calls its config tool with in a conversation
interface Page {
	run(id: string, lines: string, signal: AbortSignal): Promise<Outcome>;
}
let page: Page = {
	run: async () => ({ ok: false, text: 'the page is still loading' })
};

// the clock of the turn a conversation answers now, if any
export const turnOf = (id: string): Pulse | undefined => turns.get(id);

// whether the page is attached to a KiSS server, not following itself
export const attached = (): boolean => followed !== null;

// how the page stands to its server, as every view reads it: none without a
// server, else attached or not, with what keeps its stream from coming
function stand(backend: boolean, problem = ''): void {
	app.link = backend ? { attached: attached(), problem } : null;
}

export function serve(p: Page): void {
	page = p;
}

// what an event writes: set replaces what its path names, null removing it;
// add appends text to a string, one not there yet starting empty, or a value
// to a list
type Event =
	| { set: (string | number)[]; value: unknown }
	| { add: (string | number)[]; text?: string; value?: unknown };

// the conversation that left takes its draft with it, no other: the drafts
// of the conversations of the page, which a server does not show, stay; and
// the URL names none that left
function left(id: string): void {
	keep(id, '');
	const named = location.hash.slice(1);
	if (named && !app.conversations.some((c) => c.id === named))
		history.pushState(null, '', location.pathname + location.search);
}

// every conversation leaves the page, with its turn and its question
function forget(): void {
	app.conversations = [];
	app.current = null;
	app.replies = {};
	turns.clear();
	for (const n of questions.values()) (withdraw(n.shown), n.stop?.abort());
	questions.clear();
}

// lines the model of the server asks the attached pages to run, as the
// config tool of the page runs them for a model, what they answer going to
// the server with every secret of the page sealed, as the server knows none
// of them, the first answer of a page settling the call; the run stops once
// the turn withdraws it; an answer that does not reach the server is sent
// again while the question stands, the lines never run twice, even for a
// question withdrawn and shown again
function run(id: string, request: Run & { question: number }): void {
	const stop = new AbortController();
	questions.set(id, { question: request.question, shown: 0, stop });
	const server = followed?.url ?? '';
	const { question, lines } = request;
	const kept = ran.get(id);
	const same = kept?.server === server && kept.question === question && kept.lines === lines;
	const answered = same
		? Promise.resolve(kept.out)
		: page.run(id, lines, stop.signal).then((out) => {
				// lines the turn stopped on their way answered nothing to keep
				if (!stop.signal.aborted) ran.set(id, { server, question, lines, out });
				return out;
			});
	void answered
		.then(async (out) => {
			const body = {
				id,
				question: request.question,
				output: sealText(out.text, secrets()),
				ok: out.ok
			};
			while (!stop.signal.aborted) {
				try {
					await act('answer', body);
					return;
				} catch (e) {
					console.error((e as Error).message);
					await new Promise((resolve) => setTimeout(resolve, SYNC_RETRY_MS));
				}
			}
		})
		.catch((e: Error) => console.error(e.message));
}

// what a turn of a server asks the user, a call to grant or a form to fill
// field by field, the answer going to the server; once the turn withdraws
// it, the field it shows leaves and no other comes
function ask(id: string, request: NonNullable<Conversation['asking']>): void {
	if (request.kind === 'run') return run(id, request);
	const { question } = request;
	const asked = { question, shown: 0 };
	questions.set(id, asked);
	const posing = <T>(question: (settle: (answer: T) => void) => Asking): Promise<T> => {
		if (questions.get(id) !== asked) return new Promise<T>(() => undefined);
		const answer = pose<T>(id, question);
		asked.shown = last();
		return answer;
	};
	const answered: Promise<object> =
		request.kind === 'form'
			? fill(
					{
						secret: (key, note) => posing((settle) => ({ kind: 'secret', key, note, settle })),
						confirm: (question) => posing((settle) => ({ kind: 'confirm', question, settle }))
					},
					request.server,
					request.input
				).then((response) => ({ id, question, response }))
			: posing<Verdict>((settle) => ({ kind: 'grant', request, settle })).then((verdict) => ({
					id,
					question,
					verdict
				}));
	// an answer that does not reach the server leaves its turn waiting: the
	// question is asked again while it stands
	void answered.then(
		(body) =>
			act('answer', body).catch((e: Error) => {
				console.error(e.message);
				if (questions.get(id) === asked) ask(id, request);
			}),
		(e: Error) => console.error(e.message)
	);
}

// the conversation the page shows, the one the URL names, the answer each
// conversation of a server writes now, as the objects the page holds now, and
// the question its turn asks, which the server takes the answer of
function settle(id: string): void {
	const c = app.conversations.find((x) => x.id === id);
	const request = c?.asking;
	const n = questions.get(id);
	if (n && n.question !== request?.question) {
		withdraw(n.shown);
		n.stop?.abort();
		questions.delete(id);
	}
	if (request && !questions.has(id)) ask(id, request);
	if (location.hash.slice(1) === id) app.current = c ?? null;
	const leaf = c?.entries.find((e) => e.id === c.leaf);
	if (c?.turn && leaf?.role === 'assistant') app.replies[id] = leaf as Assistant;
	else delete app.replies[id];
}

// the clock of a turn as the server sets its pulse, one object for the whole
// turn, gone with it
function turned(id: string, t: Turn | null): void {
	if (!t) return void turns.delete(id);
	const at = (moment: number | null): number => (moment === null ? NaN : moment + shift);
	const p = turns.get(id) ?? pulse(0);
	p.round = t.round;
	p.phase = t.phase;
	p.name = t.name;
	p.status = t.status;
	p.attempt = t.attempt;
	p.attempts = t.attempts;
	p.since = at(t.since);
	p.first = at(t.first);
	p.last = at(t.last);
	p.tokens = t.tokens ?? NaN;
	turns.set(id, p);
}

function sorted(): void {
	app.conversations.sort(newest);
}

// one event applied to the conversations of the server
function apply(e: Event): void {
	if ('set' in e && !e.set.length) {
		const first = e.value as { protocol: number; now: number; conversations: Conversation[] };
		if (first.protocol !== SYNC_PROTOCOL)
			throw new ProtocolError(`speaks protocol ${first.protocol}, this page ${SYNC_PROTOCOL}`);
		shift = performance.now() - first.now;
		if (followed) stand(true);
		forget();
		const all = first.conversations;
		app.conversations.push(...all);
		sorted();
		for (const c of all) settle(c.id);
		return;
	}
	const path = 'set' in e ? e.set : e.add;
	const id = String(path[0]);
	if ('set' in e && path.length === 1) {
		const at = app.conversations.findIndex((c) => c.id === id);
		if (e.value === null) {
			if (at >= 0) app.conversations.splice(at, 1);
			turns.delete(id);
			settle(id);
			return left(id);
		}
		if (at >= 0) app.conversations[at] = e.value as Conversation;
		else app.conversations.push(e.value as Conversation);
		sorted();
		settle(id);
		return;
	}
	let node: Record<string | number, unknown> | undefined = app.conversations.find(
		(c) => c.id === id
	) as Record<string, unknown> | undefined;
	for (const p of path.slice(1, -1))
		node = node?.[p] as Record<string | number, unknown> | undefined;
	if (!node) return;
	const last = path[path.length - 1];
	if ('set' in e) {
		if (e.value === null) delete node[last];
		else node[last] = e.value;
		if (path.length === 2 && last === 'turn') turned(id, e.value as Turn | null);
	} else if (e.text !== undefined) node[last] = String(node[last] ?? '') + e.text;
	else (node[last] as unknown[]).push(e.value);
	settle(id);
}

// a server that answers the stream with a refusal, a key wrong or missing,
// and one that speaks a protocol this page does not read, which the page
// stops following
class RefusedError extends Error {}
class ProtocolError extends Error {}

// what a request to the server followed carries, its headers then its key, as
// the core reads them when the request leaves, so the page holds no key; the
// page follows the server anew as soon as the configuration names it
// otherwise, so they are those of the url the request goes to, and every
// secret the page knows by then stays sealed in what it answers
function headers(): Record<string, string> {
	secrets();
	return host.reach(BACKEND)?.headers ?? {};
}

// the events a message holds, one per line, applied as they come; what the
// lines of a question answered is kept no longer than the message that
// shows the question no more
function read(events: string): void {
	for (const line of events.split(NEWLINE)) if (line) apply(JSON.parse(line) as Event);
	for (const [id, kept] of ran) {
		const asking = app.conversations.find((c) => c.id === id)?.asking;
		if (asking?.kind !== 'run' || asking.question !== kept.question || asking.lines !== kept.lines)
			ran.delete(id);
	}
}

// the stream of a server, a WebSocket: the headers a request carries go as
// its first message, the key among them, then every message holds events,
// applied as they come; it ends once the server closes it, a
// policy violation being a refusal, or once it stays silent for
// SYNC_SILENCE_MS, the server writing at least every SYNC_IDLE_MS
function stream(server: string, signal: AbortSignal): Promise<void> {
	const url = new URL(EVENTS, server);
	url.protocol = url.protocol === 'https:' ? 'wss:' : 'ws:';
	const ws = new WebSocket(url);
	const cut = () => ws.close();
	let timer = setTimeout(cut, SYNC_SILENCE_MS);
	signal.addEventListener('abort', cut);
	return new Promise((resolve, reject) => {
		// a stream the page left meanwhile sends nothing
		ws.onopen = () => {
			if (!signal.aborted) ws.send(JSON.stringify(headers()));
		};
		ws.onmessage = (m: MessageEvent<string>) => {
			clearTimeout(timer);
			timer = setTimeout(cut, SYNC_SILENCE_MS);
			try {
				read(m.data);
			} catch (e) {
				reject(e);
				cut();
			}
		};
		ws.onclose = (e: CloseEvent) => {
			clearTimeout(timer);
			signal.removeEventListener('abort', cut);
			if (e.code === POLICY_VIOLATION) reject(new RefusedError(`${server} refuses: ${e.reason}`));
			else resolve();
		};
	});
}

// the page attached to its server or detached from it, as the browser keeps
// it; a page where a turn runs does not attach, but for the turn of the
// conversation the line that attaches it runs in
export function attach(on: boolean, from?: string): void {
	if (on && !attached() && local.busy(from))
		throw new Error('a turn answers on the page -> stop it first');
	localStorage.setItem(storeName(ATTACHED_STORAGE_KEY), on ? ON : OFF);
	follow();
}

// the page follows its own conversations, as its core holds them, unless it
// follows a server
export function home(): void {
	if (!followed) local.follow(read);
}

// the server the page attaches to followed, the item of mcp named backend as
// the configuration that runs names it, its stream opened again whenever it
// ends, until the page detaches or the server moves, its url, headers or key
// changing; every conversation leaves the page as it attaches or detaches,
// those of the page coming back once it detaches; a page where a turn of its
// own runs attaches once its turns end, so nothing they write goes unseen
export function follow(): void {
	const backend = host.reach(BACKEND);
	const kept = localStorage.getItem(storeName(ATTACHED_STORAGE_KEY));
	const server = kept === null || kept === ON ? backend : null;
	const key = server ? JSON.stringify(server) : '';
	if ((followed?.key ?? '') === key || (server && !followed && local.busy())) {
		if (!followed) stand(!!backend);
		return;
	}
	followed?.stop.abort();
	followed = null;
	forget();
	stand(!!backend);
	if (!server) return home();
	local.follow(null);
	const stop = new AbortController();
	// the whole address a url relative to the page names, as the user reads it
	// in what keeps the stream from coming
	const url = new URL(server.url, location.href).href;
	followed = { url, key, stop };
	stand(true);
	void (async () => {
		while (!stop.signal.aborted) {
			// a server that refuses is told; one that speaks another protocol is
			// told and followed no more; a stream cut or silent opens again
			const failed = await stream(url, stop.signal).then(
				() => null,
				(e: Error) => e
			);
			if (failed instanceof RefusedError || failed instanceof ProtocolError)
				console.error(`${EVENTS} of ${BACKEND}: ${failed.message}`);
			if (stop.signal.aborted) return;
			stand(true, failed?.message ?? `${url} does not answer`);
			if (failed instanceof ProtocolError) return;
			await new Promise((resolve) => setTimeout(resolve, SYNC_RETRY_MS));
		}
	})();
}

// an action of the user, which the server applies and every page following it
// sees, the page itself when it is attached to none; what the server answers:
// the id of the conversation a line went in, the words that may follow a line
export async function act(
	action: Action,
	body: object
): Promise<{ id?: string; words?: string[] }> {
	const server = followed?.url;
	if (!server) return local.act(action, body);
	const res = await fetch(new URL(ACTIONS + action, server), {
		method: 'POST',
		headers: { ...headers(), 'Content-Type': JSON_TYPE },
		body: JSON.stringify(body),
		redirect: local.REDIRECT
	});
	if (!res.ok) throw new Error((await res.text()).trim() || `${server} answers ${res.status}`);
	if (res.status === NO_CONTENT) return {};
	return (await res.json()) as { id?: string; words?: string[] };
}
