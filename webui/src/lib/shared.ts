import type { Role } from '../engine/engine.js';
import type { Outcome } from './types.js';
import wasm from '../../shared/shared.wasm?inline';

// the C++ the page shares with the server, the very sources of core/
// compiled to WebAssembly: the engine of the CLI, the conversations and the
// turns of the agent that answers in them; a call hands a text over and reads
// the text it answers, JSON unless said; none of them waits, reaches a
// network or reads a clock, so the page calls each as a function of its own,
// gives it the moment, and does itself what a turn awaits

// a call of a text: where it sits and its bytes, 1 once answered, 0 once it
// failed, the answer then saying why
type Call = (at: number, size: number) => number;

// what the module exports: its memory, its start, and the calls of shared.cpp
interface Core extends WebAssembly.Exports {
	memory: WebAssembly.Memory;
	_initialize(): void;
	malloc(size: number): number;
	free(at: number): void;
	answer(): number;
	answered(): number;
	engine_boot: Call;
	engine_attempt: Call;
	engine_values: Call;
	engine_complete: Call;
	engine_lines: Call;
	engine_keys: Call;
	engine_path: Call;
	engine_extend: Call;
	engine_forget: Call;
	engine_choose: Call;
	library_open: Call;
	follow(over: number, now: number): number;
	act(now: number, seed: bigint, at: number, size: number): number;
	turns(now: number, at: number, size: number): number;
	erased(now: number, at: number, size: number): number;
	sent(now: number, seed: bigint, at: number, size: number): number;
	taken(now: number, at: number, size: number): number;
	leave: Call;
	ask: Call;
	doors: Call;
	quote: Call;
	routed: Call;
	due: Call;
	warns: Call;
	rerouted: Call;
	head(doing: number, now: number, at: number, size: number): number;
	piece(doing: number, now: number, at: number, size: number): number;
	ended(doing: number, now: number, at: number, size: number): number;
	woken(doing: number, now: number): number;
	kept(doing: number, now: number): number;
	held(doing: number, ms: number): number;
	ran(doing: number, now: number, at: number, size: number): number;
	owed: Call;
	written: Call;
	conversations: Call;
	pack: Call;
	unpack: Call;
	served: Call;
	reach: Call;
}

// the system the module is built for, which the page gives it none of: no
// file, no variable, no clock; its start asks for the variables, and gets
// none
const SYSTEM = 'wasi_snapshot_preview1';
const SUCCESS = 0;
const BAD_DESCRIPTOR = 8;
// where a data URL starts the base64 of what it holds
const BASE64 = 'base64,';

const bytes = Uint8Array.from(atob(wasm.slice(wasm.indexOf(BASE64) + BASE64.length)), (c) =>
	c.charCodeAt(0)
);
const module = await WebAssembly.compile(bytes);
const system: Record<string, (...args: number[]) => number> = Object.fromEntries(
	WebAssembly.Module.imports(module).map(({ name }) => [name, () => BAD_DESCRIPTOR])
);
system.environ_get = () => SUCCESS;
system.environ_sizes_get = (count, size) => {
	const view = new DataView(core.memory.buffer);
	view.setUint32(count, 0, true);
	view.setUint32(size, 0, true);
	return SUCCESS;
};
// what the module asks of the page as a call runs: whether the browser takes
// a value for a CSS property, each a text of its memory, and its time zone
const text = (at: number, size: number) =>
	new TextDecoder().decode(new Uint8Array(core.memory.buffer, at, size));
// the console of the browser by level of the log, in the order of the core
const WRITERS = ['error', 'info', 'debug'] as const;
const page = {
	// a line the core formatted, the page adding the time as every host does
	log(level: number, module: number, length: number, at: number, size: number) {
		const time = new Date().toISOString();
		console[WRITERS[level]](`[${text(module, length)}] ${time} ${text(at, size)}`);
	},
	css_supports: (property: number, propertySize: number, value: number, valueSize: number) =>
		Number(CSS.supports(text(property, propertySize), text(value, valueSize))),
	// the minutes local time is ahead of UTC at a moment
	zone: (ms: number) => -new Date(ms).getTimezoneOffset()
};
const core = (await WebAssembly.instantiate(module, { [SYSTEM]: system, page })).exports as Core;
core._initialize();

const encoder = new TextEncoder();
const decoder = new TextDecoder();

// the answer of the last call
function answer(): string {
	return decoder.decode(new Uint8Array(core.memory.buffer, core.answer(), core.answered()));
}

// bytes handed to a call for as long as it runs, then what the call returns
function hand(given: Uint8Array, run: Call): number {
	const at = core.malloc(given.length);
	new Uint8Array(core.memory.buffer).set(given, at);
	try {
		return run(at, given.length);
	} finally {
		core.free(at);
	}
}

// what a call answers a text, or bytes, throwing why it failed
function call(run: Call, text: string | Uint8Array = ''): string {
	const given = typeof text === 'string' ? encoder.encode(text) : text;
	if (!hand(given, run)) throw new Error(answer());
	return answer();
}

// a configuration the page keeps for the engine: its lines and when it was
// written, in milliseconds
export interface Kept {
	text: string;
	date: number;
}

// what the page gives the engine with a call: the configurations it keeps, by
// name
export interface Given {
	kept: Record<string, Kept>;
}

// what the user is asked: a secret to type, or with yes a url to let or a
// line to agree to
export interface Ask {
	key: string;
	to: string;
	// a secret to type, a change to let, or what a command does to confirm
	kind: 'secret' | 'change' | 'command';
	along: string[];
	question: string;
	// of a command: why the batch stops when nobody is here to say yes, and
	// when the user says no
	absent: string;
	refused: string;
	// of a change: the lines its card shows
	shows: string[];
}

// one attempt of a batch: what it says, what it asks the user, what it waits
// for of the page, the sources of a module with the configuration they are
// asked of, the commands of the page, each by its words, the modules to verify
// with the configuration the batch writes, then the modules whose keys it
// changed, and what the page is to store of it
export interface Attempt {
	ok: boolean;
	text: string;
	compact: boolean;
	// the batch copied the running configuration: the page tells what the
	// checks of its modules find in it
	saved: boolean;
	// the batch holds and changed nothing
	unchanged: boolean;
	// of a batch that fails: the line that failed, from 1, none for a batch of
	// one line, and why, line by line
	line: number;
	why: string[];
	wants: Verify[];
	calls: string[][];
	verifies: Verify[];
	changed: string[];
	asks: Ask[];
	written: Record<string, string>;
	erased: string[];
	// the conversations the batch erased, which the page lets go
	forgot: string[];
	// the messages the batch sends, which the page has enter their conversations
	sends: Outgoing[];
}

// a message a batch sends, as the core reads it back: the conversation it goes
// to, none for one that opens, and what the core alone reads of it
export interface Outgoing {
	to: string;
}

// a key the page declares of its own, as a module of the page writes it: css
// a value the browser takes for the property
interface Declared {
	name: string;
	kind: 'string' | 'number' | 'enum' | 'secret' | 'url' | 'css';
	help?: string;
	takes?: string;
	item?: string;
	values?: readonly string[];
	default?: string;
	named?: boolean;
	guard?: boolean;
	integer?: boolean;
	of?: string;
	min?: number;
	max?: number;
	property?: string;
}

// words the page offers a line being typed, by what they follow
type Offers = Record<string, string[]>;

// a key as the engine reads it: its module, its name, its kind, a css key of
// the page reading as a string, and what bounds its value
interface Read {
	module: string;
	name: string;
	kind: 'string' | 'number' | 'enum' | 'secret' | 'url';
	named: boolean;
	values: string[];
	default?: string;
	min?: number;
	max?: number;
}

// what the page declares of its own: a module the engine has not, or more keys
// for one it has, and the items it holds
export interface Declaration {
	name: string;
	keys: Declared[];
	// what help tells of a module the page alone has
	help?: string;
	more?: string;
	example?: string;
	// the items it holds, the same whatever the configuration
	items?: readonly string[];
	// the page checks it against the network before a batch that changes it
	// applies
	verified?: boolean;
}

// a configuration as the page reads it: the value in force of every key, by
// stored key, a secret as it is, the items of each module, and the reset
// value of each key that has one
export interface Snapshot {
	values: Record<string, string>;
	names: Record<string, string[]>;
	resets: Record<string, string>;
}

// a module the engine asks the page about, with the configuration it asks it
// of: its sources, or what the page finds of it before a batch that changes
// it applies
export interface Verify extends Snapshot {
	// the number the page answers it by
	id: number;
	module: string;
	// the one server whose items it wants, all when empty
	server: string;
	// a module to verify asks the servers this configuration names, else those
	// the running one names
	drafted?: boolean;
}

// a command the page runs itself: its path, whether it runs alone, and who
// alone may send it, as the page names them, anyone when left out
export interface Hosted {
	path: string[];
	alone?: boolean;
	reserved?: string;
	usage?: string;
	help?: string;
	more?: string;
	example?: string;
}

// what a command the page ran said of its words, or why it refused them
export interface Said {
	words: string[];
	ok: boolean;
	text: string;
}

// the items a source of a module serves, or why it serves none
export interface Group {
	group: string;
	names: string[];
	error: string;
}

// the engine of the server, hosted by the page: it starts on what the page
// declares of its own, a factory configuration, then the configuration of the site, then the startup-config
// the page keeps, throwing what the factory configuration refuses and
// answering each line and block of the two others that stays out; then it
// takes a batch one attempt at a time, the page asking its sources between
// two of them
export const engine = {
	// a value as a line writes it, bare when it reads back so
	quote(value: string): string {
		return call(core.quote, value);
	},
	boot(
		factory: string,
		site: string,
		version: string,
		given: Given,
		modules: Declaration[] = [],
		commands: Hosted[] = []
	): string[] {
		const input = { factory, site, version, modules, commands, ...given };
		return JSON.parse(call(core.engine_boot, JSON.stringify(input))).skipped;
	},
	attempt(
		lines: string,
		role: Role,
		given: Given,
		typed: Record<string, string> = {},
		answers: { id: number; groups: Group[] }[] = [],
		conversation = '',
		hosted: Said[] = [],
		verified: { id: number; text: string }[] = [],
		first = true
	): Attempt {
		const input = {
			lines,
			role,
			typed,
			answers,
			conversation,
			hosted,
			verified,
			first,
			...given
		};
		return JSON.parse(call(core.engine_attempt, JSON.stringify(input)));
	},
	// the running configuration as it is now: the value in force of every key,
	// by stored key, a secret as it is, and the items of each module
	// and the reset value of each key that has one
	values(): Snapshot {
		return JSON.parse(call(core.engine_values));
	},
	// every key the engine reads, those the page declared among them
	keys(): Read[] {
		return JSON.parse(call(core.engine_keys));
	},
	// the lines that set a configuration, its secrets as they are
	lines(config: string): string[] {
		const text = call(core.engine_lines, config);
		return text ? text.split('\n') : [];
	},
	// the words that may complete a line being typed, and what the page offers
	// after each command of its own, by its path
	complete(text: string, hosted: Offers = {}, conversation = ''): string[] {
		return JSON.parse(call(core.engine_complete, JSON.stringify({ text, hosted, conversation })))
			.words;
	},
	// what a batch asked the page and will never be answered, by the numbers
	// it was asked under, let go by the engine
	forget(ids: readonly number[]): void {
		call(core.engine_forget, JSON.stringify(ids));
	},
	// the line completed as far as the words that may follow it agree: the
	// whole word and a blank for one, their common start for several, a word in
	// <> naming what to type and never typed
	extend(text: string, found: readonly string[]): string {
		return call(core.engine_extend, JSON.stringify({ text, found }));
	},
	// the word a typed word names among those given, a start of it being
	// enough, throwing why it names none
	choose(word: string, words: readonly string[], what: string): string {
		return call(core.engine_choose, JSON.stringify({ word, words, what }));
	},
	// the path of the command a line spells, none when it spells none
	path(text: string): string[] {
		return JSON.parse(call(core.engine_path, text));
	}
};

// a request of the core as the page sends it: its method, its url, relative
// to the page when the configuration writes it so, its headers, its body, and
// the seconds its server is given to answer
export interface Sent {
	method: string;
	url: string;
	headers: Record<string, string>;
	body: string;
	timeout: number;
}

// what a turn awaits of the page, by its conversation: send, the request it
// awaits the answer of; pause, the seconds it waits; keep, the conversations
// stored; run, the config tool of the page with its arguments, the line of
// the user when it runs alone; each under the number the page hands back what
// came of it by; wait, the answer of the user, which an action brings; leave,
// nothing more, the turn done
export type Awaited = { id: string } & (
	| { does: 'send'; doing: number; request: Sent }
	| { does: 'pause'; doing: number; seconds: number }
	| { does: 'keep'; doing: number }
	| { does: 'run'; doing: number; args: string; line: boolean }
	| { does: 'wait' }
	| { does: 'leave' }
);

// a server the page asks outside any turn, as it stands: the exchange it
// awaits, under the number the page hands back what comes of it by, with its
// request; or what came of it: the models an endpoint lists, with the
// endpoint and the model set model names when asked so, unset telling why a
// turn would have none; the tools an MCP server serves, what it says of
// itself and the result of the request read; or why it fails, with the status
// it answered and the tools it listed last
export interface Server {
	doing?: number;
	request?: Sent;
	models?: string[];
	endpoint?: string;
	model?: string;
	// what a save warns of the model, nothing when a turn would find it
	warns?: string;
	tools?: string[];
	// the server as the source of a module names it: its group and its items
	group?: string;
	items?: string[];
	says?: { title?: string; description?: string };
	result?: unknown;
	error?: string;
	status?: number;
	// what an MCP server was asked under
	signature?: string;
}

// what a page that unlocks its MCP servers does next: ask them all again, ask
// the key of one, with why, or keep those named; and whether one is locked
export interface Doors {
	again: boolean;
	locked: boolean;
	ask: string;
	why: string;
	keep: string[];
}

// what the page asks a server outside any turn: the models of an endpoint,
// the tools of an MCP server, listed again or as its session holds them, or a
// request of one read as it is; of the configuration a batch asked the page of when of
// numbers it, else of the one that runs
export type Asked = (
	{ models: string } | { tools: string; again?: boolean } | { read: string; method: string }
) & {
	of?: number;
};

// a server that has not listed what it serves: the module its items are of, its
// name, what a request to it goes with, and why it failed, empty when it was
// never asked
export interface Due {
	module: 'models' | 'tools';
	server: string;
	signature: string;
	why: string;
}

// a conversation as a line names it
export interface Named {
	id: string;
	title: string;
}

// a tool of an MCP server as a model of the page sees it: its server, its
// name, the name it is served under, empty once left out, and the item of
// tools that sets it
interface Offered {
	server: string;
	name: string;
	served: string;
	item: string;
	// why it is left out, as the user reads it, nothing when it is served
	problem: string;
}

// the core of the server as the page hosts it: its library holds the
// conversations of the browser, its actions change them as those of a KiSS
// server do, and its turns answer in them, each awaiting one thing of the
// page at a time; now is the moment a call is made at, in milliseconds since
// the epoch
// where a request to a server goes, and the headers it carries
interface Reached {
	url: string;
	headers: Record<string, string>;
}

export const host = {
	// the conversations the browser kept, each as the file of one; those that
	// do not read, and why
	open(files: readonly string[]): string[] {
		return JSON.parse(call(core.library_open, JSON.stringify(files))).skipped;
	},
	// the events a page that follows the conversations applies, one JSON object
	// per line: every conversation when it starts over, then what changed since
	// it last asked
	follow(over: boolean, now: number): string {
		return call(() => core.follow(Number(over), now));
	},
	// an action of the user, as a KiSS server takes it; the status that keeps
	// it from being applied, none once applied, and why, the conversation a
	// line opened or went in, and the modules whose keys it changed
	act(
		name: string,
		body: object,
		now: number,
		seed: bigint
	): { status: number; why: string; created: string; changed: string[] } {
		return JSON.parse(
			call((at, size) => core.act(now, seed, at, size), JSON.stringify({ name, body }))
		);
	},
	turns(now: number): Awaited[] {
		return JSON.parse(call((at, size) => core.turns(now, at, size)));
	},
	// a message a batch sends enters its conversation, the model answering it:
	// whether it did, and the line that tells it
	sent(message: Outgoing, now: number, seed: bigint): { ok: boolean; text: string } {
		return JSON.parse(
			call((at, size) => core.sent(now, seed, at, size), JSON.stringify(message))
		) as { ok: boolean; text: string };
	},
	// the conversations a batch erased go, as the core lets them go
	erased(ids: readonly string[], now: number): void {
		call((at, size) => core.erased(now, at, size), JSON.stringify(ids));
	},
	// what another tab stored since the page read it, taken as it stands: the
	// conversations it changed, each as the file of one, and those it erased;
	// those that do not read, and why, those whose turn goes on, and those
	// that hold more than the other tab stored, which the page stores again
	taken(
		files: readonly string[],
		gone: readonly string[],
		now: number
	): { skipped: string[]; going: string[]; owed: string[] } {
		return JSON.parse(
			call((at, size) => core.taken(now, at, size), JSON.stringify({ files, gone }))
		);
	},
	// the page does nothing more for the turn of a conversation, which is done
	leave(id: string): void {
		call(core.leave, id);
	},
	ask(asked: Asked): Server {
		return JSON.parse(call(core.ask, JSON.stringify(asked)));
	},
	// the servers of the running configuration never asked what they serve,
	// and with failed those that failed too, with why
	due(failed: boolean): Due[] {
		return JSON.parse(call(core.due, JSON.stringify({ failed })));
	},
	// what a save warns of the model set, empty when nothing
	warns(): string {
		return call(core.warns);
	},
	// the items of a module a batch sends through a proxy they did not go
	// through before, each to find its route on the server its proxy names
	rerouted(of: {
		module: string;
		of?: number;
		source?: number;
	}): { name: string; proxy: string; keyed: boolean }[] {
		return JSON.parse(call(core.rerouted, JSON.stringify(of)));
	},
	// why an item does not go through the proxy it names, given what the server
	// of the proxy lists; empty when it goes
	routed(item: {
		module: string;
		name: string;
		proxy: string;
		keyed: boolean;
		result: unknown;
	}): string {
		return call(core.routed, JSON.stringify(item));
	},
	doors(stand: {
		of?: number;
		given: string[];
		typed: string[];
		answered: { server: string; signature: string; status: number; failed: boolean }[];
	}): Doors {
		return JSON.parse(call(core.doors, JSON.stringify(stand)));
	},
	// the head of the answer to what the page sent; whether its body is worth
	// reading
	head(
		doing: number,
		now: number,
		status: number,
		said: string,
		headers: Record<string, string>
	): boolean {
		const head = JSON.stringify({ status, said, headers });
		return JSON.parse(call((at, size) => core.head(doing, now, at, size), head));
	},
	// a piece of its body; whether the rest is worth reading
	piece(doing: number, now: number, piece: Uint8Array): boolean {
		return JSON.parse(call((at, size) => core.piece(doing, now, at, size), piece));
	},
	// the answer ended, unanswered telling why when no head came; a server
	// asked outside any turn as it stands then
	ended(doing: number, now: number, unanswered: string): Server | undefined {
		const stands = call((at, size) => core.ended(doing, now, at, size), unanswered);
		return stands ? JSON.parse(stands) : undefined;
	},
	woken(doing: number, now: number): void {
		call(() => core.woken(doing, now));
	},
	kept(doing: number, now: number): void {
		call(() => core.kept(doing, now));
	},
	// the time the user took on what the page asked them itself while it ran
	// its tool for a turn
	held(doing: number, ms: number): void {
		call(() => core.held(doing, ms));
	},
	ran(doing: number, now: number, outcome: Outcome): void {
		call((at, size) => core.ran(doing, now, at, size), JSON.stringify(outcome));
	},
	// the files the library owes, each the file of one conversation, its text
	// null once the conversation is gone, taken
	owed(): { id: string; text: string | null }[] {
		return JSON.parse(call(core.owed));
	},
	// how the page stored the file of a conversation, why empty once it holds
	// it
	written(id: string, why: string): void {
		call(core.written, JSON.stringify({ id, why }));
	},
	// the conversations of the page, newest first
	conversations(): Named[] {
		return JSON.parse(call(core.conversations));
	},
	// the conversations the ids name as one file, as they settled
	pack(ids: readonly string[]): string {
		return call(core.pack, JSON.stringify(ids));
	},
	// a file of conversations read whole, throwing where it goes wrong: those
	// whose id is new added, those already here skipped
	unpack(file: string): { added: Named[]; skipped: Named[] } {
		return JSON.parse(call(core.unpack, file));
	},
	// the tools a model of the page sees under a configuration, from what
	// each of its MCP servers listed last: those of the page, then those of
	// the servers; and the line each KiSS server gave of itself
	served(of?: number): { own: string[]; says: string[]; tools: Offered[] } {
		return JSON.parse(call(core.served, of === undefined ? '' : String(of)));
	},
	// an MCP server as a request reaches it now: its url, through the route
	// of its proxy when it has one, and the headers the request carries, its
	// key among them, read as the request leaves and held nowhere; none when
	// no item has that name
	reach(name: string): Reached | null {
		return JSON.parse(call(core.reach, JSON.stringify({ name })));
	}
};
