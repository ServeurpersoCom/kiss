import type { Delta, Message, Protocol, Reader } from './types.js';
import wasm from '../../shared/shared.wasm?inline';

// the C++ the page shares with the server, the very sources of server/
// compiled to WebAssembly: the engine of the CLI, the protocols an endpoint
// speaks, the compaction of a history, the conversations as a file and the
// output of a tool within its budget; a call hands a text over and reads the
// text it answers, JSON unless said; none of them waits, so the page calls
// each as a function of its own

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
	names: Call;
	headers: Call;
	body: Call;
	reader_open: Call;
	reader_read(reader: number, at: number, size: number): number;
	bounded(budget: number, at: number, size: number): number;
	reader_close(reader: number): void;
	compacted: Call;
	folding: Call;
	engine_boot: Call;
	engine_attempt: Call;
	engine_values: Call;
	engine_complete: Call;
	engine_redact: Call;
	engine_lines: Call;
	engine_keys: Call;
	conversations: Call;
	engine_path: Call;
	engine_extend: Call;
	engine_forget: Call;
	engine_choose: Call;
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
const page = {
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

// a text handed to a call for as long as it runs, then what the call returns
function hand(text: string, run: Call): number {
	const given = encoder.encode(text);
	const at = core.malloc(given.length);
	new Uint8Array(core.memory.buffer).set(given, at);
	try {
		return run(at, given.length);
	} finally {
		core.free(at);
	}
}

// what a call answers a text, throwing why it failed
function call(run: Call, text: string): string {
	if (!hand(text, run)) throw new Error(answer());
	return answer();
}

// what the shared code names
const names: {
	protocols: Pick<Protocol, 'name' | 'path' | 'models' | 'described' | 'key' | 'last'>[];
	compaction: { trigger: string; preserve: string };
} = JSON.parse(call(core.names, ''));

// a reader of one stream, closed once the stream is read
function reader(protocol: string): Reader {
	const opened = hand(protocol, core.reader_open);
	const read = (data: string): Delta | undefined => {
		const delta = call((at, size) => core.reader_read(opened, at, size), data);
		return delta ? JSON.parse(delta) : undefined;
	};
	return Object.assign(read, { close: () => core.reader_close(opened) });
}

// the protocols of KiSS, the first the one an endpoint speaks unless set
export const protocols: readonly Protocol[] = names.protocols.map((p) => ({
	...p,
	headers: (headers) =>
		JSON.parse(call(core.headers, JSON.stringify({ protocol: p.name, headers }))),
	body: (request) => JSON.parse(call(core.body, JSON.stringify({ protocol: p.name, request }))),
	reader: () => reader(p.name)
}));

// the keys of a model that KiSS reads itself, never sent
export const TRIGGER = names.compaction.trigger;
export const PRESERVE = names.compaction.preserve;

// the history as the model reads it: once a request holds as many tokens as
// the trigger of its model, the steps the model reads but the preserved last
// ones fold into a summary, a round of the turn the next request reads
// instead of them
export function compacted(messages: readonly Message[]): Message[] {
	return JSON.parse(call(core.compacted, JSON.stringify(messages)));
}

// what a summary of the history asks the model, the steps it folds then the
// ask, and how many steps it keeps; none when the steps it reads fold none
// past the preserved ones
export function folding(
	messages: readonly Message[],
	preserve: number
): { messages: Message[]; kept: number } | null {
	return JSON.parse(call(core.folding, JSON.stringify({ messages, preserve })));
}

// a text as a tool returns it within a budget of bytes counted as UTF-8:
// whole when it fits, else its head, the line that counts the bytes hidden,
// and its tail, the three within the budget, so a text cut already comes back
// as it is
export function bounded(text: string, budget: number): string {
	return call((at, size) => core.bounded(budget, at, size), text);
}

// a file of conversations read as the server reads one, throwing where it
// goes wrong
export function refused(file: string): void {
	call(core.conversations, file);
}

// a configuration the page keeps for the engine: its lines and when it was
// written, in milliseconds
export interface Kept {
	text: string;
	date: number;
}

// what the page gives the engine with a call: the configurations it keeps, by
// name, and its conversations, newest first
export interface Given {
	kept: Record<string, Kept>;
	conversations: { id: string; title: string; updated: number; pinned: boolean }[];
}

// what the user is asked: a secret to type, or with yes a url to let or a
// line to agree to
export interface Ask {
	key: string;
	to: string;
	yes: boolean;
	along: string[];
	question: string;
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
	wants: Verify[];
	calls: string[][];
	verifies: Verify[];
	changed: string[];
	asks: Ask[];
	written: Record<string, string>;
	erased: string[];
	forgotten: string[];
}

// a key the page declares of its own, as a module of the page writes it: css
// a value the browser takes for the property
interface Declared {
	name: string;
	kind: 'string' | 'number' | 'enum' | 'secret' | 'url' | 'css';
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
// for one it has, and whether the page serves its items
export interface Declaration {
	name: string;
	keys: Declared[];
	sourced?: boolean;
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
}

// a command the page runs itself: its path, whether it runs alone, and who
// alone may send it, as the page names them, anyone when left out
export interface Hosted {
	path: string[];
	alone?: boolean;
	reserved?: string;
}

// what a command the page ran said of its words, or why it refused them; one
// that misses words says what may follow them, which the engine lists for a
// line alone and refuses among others, as it does its own
export interface Said {
	words: string[];
	ok: boolean;
	text: string;
	misses?: true;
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
		role: 'admin' | 'mcp',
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
		return JSON.parse(call(core.engine_values, ''));
	},
	// every key the engine reads, those the page declared among them
	keys(): Read[] {
		return JSON.parse(call(core.engine_keys, ''));
	},
	// the lines that set a configuration, its secrets as they are
	lines(config: string): string[] {
		const text = call(core.engine_lines, config);
		return text ? text.split('\n') : [];
	},
	// the lines of a model as the page keeps them, the value of every secret
	// they write removed
	redact(text: string): string {
		return call(core.engine_redact, text);
	},
	// the words that may complete a line being typed, from the items the page
	// knows its modules serve, by module, and what it offers after each command
	// of its own, by its path
	complete(text: string, known: Offers = {}, hosted: Offers = {}): string[] {
		return JSON.parse(call(core.engine_complete, JSON.stringify({ text, known, hosted }))).words;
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
