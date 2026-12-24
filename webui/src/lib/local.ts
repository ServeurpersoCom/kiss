import type { Role } from '../engine/engine.js';
import type { Outcome } from './types.js';
import { DB_NAME, SECOND_MS, storeName } from './config.js';
import { keepConversations, listConversations, takeConversations } from './db.js';
import {
	host,
	type Asked,
	type Awaited,
	type Named,
	type Outgoing,
	type Sent,
	type Server
} from './shared.js';

// a request that carries a key follows no redirect, as those of the server do
// not: the key would go to an address the configuration does not name
export const REDIRECT: RequestRedirect = 'error';

// the page as the KiSS server of its own conversations: the core of the
// server, in the wasm, holds them, applies the actions of the user and runs
// the turns that answer in them, as it does on a server; the page gives it the
// moment and the chance, and does for each turn the one thing it awaits: a
// request sent, a pause, the conversations stored in the browser, its config
// tool run, handing back what came of it. What follows the conversations
// reads the very events a KiSS server sends

// what the rest of the page does for its turns: runs the lines of the config
// tool for the turn of a conversation, with the rights of the model that
// called it or of the user who typed them, spent taking the time the user
// took on what they asked; mirrors into the page the modules whose keys a
// call turned on for good changed; and is told once the turns moved, one
// having listed the tools of a server, or left
interface Page {
	run(
		id: string,
		lines: string,
		role: Role,
		signal: AbortSignal,
		spent: (ms: number) => void
	): Promise<Outcome>;
	changed(modules: string[]): void;
	moved(): void;
}
let page: Page = {
	run: async () => ({ ok: false, text: 'the page is still loading' }),
	changed: () => undefined,
	moved: () => undefined
};

export function serve(p: Page): void {
	page = p;
}

// why a request got no answer the page may read
const UNREACHED = 'a network or CORS failure, or a redirect';

// the moment, in milliseconds since the epoch, on a clock that never goes
// back
const now = (): number => performance.timeOrigin + performance.now();

// the chance a turn derives its ids from, from getRandomValues, which a page
// served over plain HTTP has too, unlike randomUUID
const seed = (): bigint => crypto.getRandomValues(new BigUint64Array(1))[0];

// who takes the events of the conversations, none while the page follows a
// KiSS server
let follower: ((events: string) => void) | null = null;

// what the page does for each turn now, by conversation: its number, and
// what stops it
const doing = new Map<string, { number: number; stop: AbortController }>();

// the conversations the browser kept enter the core, once, as the page opens
export async function load(): Promise<void> {
	for (const why of host.open(await listConversations())) console.error(`conversation: ${why}`);
}

// the events of the conversations go to whoever follows them from now on,
// every conversation first, or to nobody
export function follow(to: ((events: string) => void) | null): void {
	follower = to;
	to?.(host.follow(true, now()));
}

// what changed since the follower last read
export function told(): void {
	const events = follower ? host.follow(false, now()) : '';
	if (events) follower?.(events);
}

// the files the core owes stored in the browser, one writer at a time, so a
// conversation always ends on the last state taken, the core told how each
// went, a write as an erase, which it owes again while the browser refuses
// it: the page tries it again every KEEP_RETRY_MS, as nothing else would
// before the conversation came back at the next start
export const KEEP_RETRY_MS = 2000;
let writing: Promise<void> = Promise.resolve();
// the next try of an erase refused, one at a time however many are refused,
// and the conversations whose erase waits for it: the core owes them at
// every turn tended, the browser is asked again at the try alone, so no
// write waits behind an erase it refuses
let again: ReturnType<typeof setTimeout> | undefined;
const refused = new Set<string>();

// the tabs of a browser store the same conversations: each tells the others
// which ones it stored, and takes those the others stored as they stand, so
// every tab holds what the browser keeps; no tab but this one hears nothing
const tabs =
	typeof BroadcastChannel === 'undefined' ? null : new BroadcastChannel(storeName(DB_NAME));
if (tabs) tabs.onmessage = (e: MessageEvent<string[]>) => void take(e.data);

// what a conversation says once it is taken from another tab over what this
// one did since, which is not kept, until this tab stores it again
export const OVERTAKEN =
	'another tab stored this conversation since: what this one did is not in it';

// the conversations another tab stored, taken as the browser holds them, the
// core keeping what this tab holds that the other could not know: what
// entered here since, and the reply its turn writes. One taken over what
// this tab did since, with nothing of it kept, says so until this tab stores
// it again; returns those that hold more than the other tab stored, owed
// again
async function taking(ids: readonly string[], over: boolean): Promise<string[]> {
	const { files, gone } = await takeConversations(ids).catch((e: Error) => {
		console.error(`the conversations another tab stored are not read: ${e?.message}`);
		return { files: [], gone: [] };
	});
	if (!files.length && !gone.length) return [];
	const { skipped, going, owed } = host.taken(files, gone, now());
	for (const why of skipped) console.error(`conversation: ${why}`);
	const kept = new Set([...going, ...owed]);
	if (over) for (const id of ids) if (!kept.has(id)) host.written(id, OVERTAKEN);
	tend();
	return owed;
}

// what another tab says it stored is taken in its turn among the writes, so
// none of them crosses one
function take(ids: readonly string[]): Promise<void> {
	writing = writing.then(async () => void (await taking(ids, false)));
	return writing;
}

// the files the core owes handed to the browser once, the core told how each
// went; returns the conversations another tab stored since this one read
// them, which stay as that tab left them: such a conversation is not written,
// and says so from here until this tab stores it, whatever comes of reading
// it back, so no call of its turn runs meanwhile; one this tab erased is
// erased no more, the other tab having it
async function store(retry: boolean): Promise<string[]> {
	const owed = host
		.owed()
		.filter((f) => retry || f.text !== null || !refused.has(f.id))
		.filter((f) => !spent.delete(f.id));
	if (!owed.length) return [];
	let left: string[] = [];
	const why = await keepConversations(owed).then(
		(stale) => {
			left = stale;
			return '';
		},
		(e: Error) => e?.message ?? 'the browser refuses to store the conversations'
	);
	const mine = owed.filter((f) => !left.includes(f.id)).map((f) => f.id);
	if (!why && mine.length) tabs?.postMessage(mine);
	for (const f of owed) {
		const over = left.includes(f.id) && f.text !== null;
		host.written(f.id, over ? OVERTAKEN : why);
		if (why && f.text === null) refused.add(f.id);
		else refused.delete(f.id);
	}
	if (refused.size) {
		if (why) console.error(`the browser erased no conversation: ${why}`);
		again ??= setTimeout(() => {
			again = undefined;
			void keep(true);
		}, KEEP_RETRY_MS);
	}
	return left;
}

// how many times a conversation is taken from another tab and stored again
// with what this tab holds more, and those that spent them: another tab
// stored them each time, so the file they owe is let go once, and they stay
// not written until something changes in them here
const KEEP_TRIES = 3;
const spent = new Set<string>();

// a conversation another tab stored since this one read it is taken as that
// tab left it, and stored again with what this tab holds more, before
// anything that waits for this write goes on: the core runs no call of a
// conversation that is not written, which one never stored stays
function keep(retry = false): Promise<void> {
	writing = writing.then(async () => {
		for (let tries = 1; ; tries++) {
			const left = await store(retry && tries === 1);
			const more = left.length ? await taking(left, true) : [];
			if (tries === KEEP_TRIES) for (const id of more) spent.add(id);
			if (!more.length || tries === KEEP_TRIES) break;
		}
		told();
	});
	return writing;
}

// a request of the core sent, resolved against the page, following no
// redirect, as a request with a key goes to no address the configuration does
// not name; its answer is handed back as it comes, its head, the pieces of
// its body, then its end, telling why when no head came; its server has the
// seconds of the request to answer, and as many between two pieces
async function send(number: number, sent: Sent, signal: AbortSignal): Promise<Server | undefined> {
	const late = new AbortController();
	const wait = () =>
		setTimeout(
			() => late.abort(new Error(`nothing within ${sent.timeout} s`)),
			sent.timeout * SECOND_MS
		);
	let timer = wait();
	let unanswered = '';
	try {
		const res = await fetch(new URL(sent.url, location.href).href, {
			method: sent.method,
			headers: sent.headers,
			...(sent.body ? { body: sent.body } : {}),
			redirect: REDIRECT,
			signal: AbortSignal.any([signal, late.signal])
		});
		let more = host.head(
			number,
			now(),
			res.status,
			res.statusText,
			Object.fromEntries(res.headers)
		);
		told();
		const reader = res.body?.getReader();
		try {
			while (more && reader) {
				clearTimeout(timer);
				timer = wait();
				const { value, done } = await reader.read();
				if (done) break;
				more = host.piece(number, now(), value);
				told();
			}
		} finally {
			void reader?.cancel().catch(() => undefined);
		}
	} catch (e) {
		unanswered = e instanceof TypeError ? UNREACHED : (e as Error).message;
	} finally {
		clearTimeout(timer);
	}
	return host.ended(number, now(), unanswered);
}

// the one thing a turn awaits, done, and what came of it handed back
async function does(t: Awaited, signal: AbortSignal): Promise<void> {
	switch (t.does) {
		case 'send':
			await send(t.doing, t.request, signal);
			break;
		case 'pause':
			await new Promise((resolve) => setTimeout(resolve, t.seconds * SECOND_MS));
			host.woken(t.doing, now());
			break;
		case 'keep':
			await keep();
			host.kept(t.doing, now());
			break;
		case 'run': {
			const { lines } = JSON.parse(t.args) as { lines: string };
			const out = await page
				.run(t.id, lines, t.line ? 'user' : 'llm', signal, (ms) => host.held(t.doing, ms))
				.catch((e: Error): Outcome => ({ ok: false, text: e.message }));
			host.ran(t.doing, now(), out);
			break;
		}
	}
	tend();
}

// the turns as they stand once a call moved them: the follower is told, each
// turn that awaits something new of the page gets it done, what was done for
// one that moved on stops, a turn done is let go, and what the library owes
// is stored
export function tend(): void {
	told();
	const turns = host.turns(now());
	for (const [id, d] of doing) {
		const t = turns.find((x) => x.id === id);
		if (t && 'doing' in t && t.doing === d.number) continue;
		d.stop.abort();
		doing.delete(id);
	}
	for (const t of turns) {
		if (t.does === 'leave') host.leave(t.id);
		else if (t.does !== 'wait' && !doing.has(t.id)) {
			const stop = new AbortController();
			doing.set(t.id, { number: t.doing, stop });
			void does(t, stop.signal);
		}
	}
	void keep();
	page.moved();
}

// an action of the user, as a KiSS server applies it, the turns it starts
// running, those it stops stopping; the conversation a line opened or went
// in, throwing what keeps the action from being applied
export function act(name: string, body: object): { id?: string } {
	const done = host.act(name, body, now(), seed());
	if (done.changed.length) page.changed(done.changed);
	tend();
	if (done.status) throw new Error(done.why);
	return done.created ? { id: done.created } : {};
}

// the conversations a batch erased go, as the core lets them go, the turns
// tended once they all went, the browser asked once
export function erase(ids: readonly string[]): void {
	host.erased(ids, now());
	tend();
}

// a message a batch sends enters its conversation, the turn that answers it
// tended; whether it did, and the line that tells it
export function deliver(message: Outgoing): { ok: boolean; text: string } {
	const told = host.sent(message, now(), seed());
	tend();
	return told;
}

// whether a turn runs on the page, in a conversation other than the one given
export const busy = (but?: string): boolean => host.turns(now()).some((t) => t.id !== but);

// the conversations of the page as a batch reaches them: listed, packed into
// a file, and unpacked from one, which adds those whose id is new
export const library = {
	list: (): Named[] => host.conversations(),
	pack: (ids: readonly string[]): string => host.pack(ids),
	unpack(file: string): { added: Named[]; skipped: Named[] } {
		const found = host.unpack(file);
		tend();
		return found;
	}
};

// a server asked outside any turn, each exchange it awaits sent until it is
// done; what came of it, or why it fails
export async function ask(asked: Asked, signal?: AbortSignal): Promise<Server> {
	const never = new AbortController().signal;
	let server = host.ask(asked);
	while (server.doing !== undefined && server.request)
		server = (await send(server.doing, server.request, signal ?? never))!;
	return server;
}
