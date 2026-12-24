// the contracts between the page and its plugins: a command, a module or a
// tool is where the CLI meets the page, it imports what it drives in lib/ and
// reaches the batch it runs in through Context

import type { Named } from '../lib/shared.js';

// the user types slash commands in the composer; the model calls its config
// tool
export type Role = 'user' | 'llm';

export type Value = string;

type Kind = 'string' | 'number' | 'enum' | 'url' | 'secret' | 'css';

// what the user answers when the model asks for a change or a call: this time,
// from now on, or not
const VERDICTS = ['once', 'always', 'refuse'] as const;
export type Verdict = (typeof VERDICTS)[number];
export const [ONCE, ALWAYS, REFUSE] = VERDICTS;

// what an answer of always does to a request, as the sentence the button
// Always opens, none for a change, which asks every time, and the answers the
// request takes
export function always(request: Grant): string | null {
	return request.kind === 'call'
		? `lets the model call ${request.tool} without asking again`
		: null;
}

export function answers(request: Grant): readonly Verdict[] {
	return always(request) ? VERDICTS : VERDICTS.filter((v) => v !== ALWAYS);
}

// what the model asks the user to let it do: the lines of a change, or a call
// of a tool with its arguments
export type Grant =
	{ kind: 'change'; lines: string[] } | { kind: 'call'; tool: string; args: string };

export interface Key {
	kind: Kind;
	// what help tells of it, in a few words, and how it names the value and the
	// item it takes, text and name unless said
	help: string;
	takes?: string;
	item?: string;
	default?: Value;
	// enum choices
	values?: readonly string[];
	// the property whose values a css value takes: color, width, font-family
	property?: string;
	// number bounds, both included, and whether it is whole
	min?: number;
	max?: number;
	integer?: boolean;
	// one value per item of a collection, the item named right before the value:
	// set endpoints url hugging-face https://router.huggingface.co/v1
	named?: boolean;
	// the module whose items the value names, offered when it completes: chat
	// model takes an item of models
	of?: string;
	// a way out of the page, which the model opens only once the user agrees,
	// every time: a url or a string naming where the page goes given a value,
	// an enum moved toward its more open values, which go from the most closed
	// to the most open
	guard?: true;
}

// a module owns the keys spelled after its name, "tools" owns "tools use", or is
// a key itself, "model"; data only ever follows these fixed words
export interface Module {
	name: string;
	// what help tells of a module the page alone has, in a few words, then what
	// its keys leave to say, and lines that use it
	help?: string;
	more?: string;
	example?: string;
	// the keys only the page has, a module the engine has too keeping its own
	keys?: Record<string, Key>;
	// rule that asks the servers the configuration names, checked when a batch
	// changes the module, before it applies: before is the configuration it
	// replaces, source the one whose servers are asked; returns a reason when
	// broken
	verify?(config: ConfigReader, before: ConfigReader, source: ConfigReader): Promise<string | null>;
	// live verification run on every save, resolves to what to warn of, never
	// stopping the save
	check?(config: ConfigReader): Promise<string | null>;
	// mirrors the running configuration into the page after each change
	apply?(config: ConfigReader): void;
	// the items of a collection the module knows beyond those set, read from
	// the running configuration as anything that reaches the network is, by
	// group: who knows them, none for the one source of the module, and why it
	// knows none when it failed
	items?(ctx: Context): Promise<Group[]>;
}

// the items each module knows beyond those set, by module, as last listed
export type Known = Readonly<Record<string, readonly string[]>>;

export interface Group {
	group: string;
	names: string[];
	error?: string;
}

// a command takes its arguments in two steps: parse checks them against the
// schema alone, for every line of a batch before the first one runs; run acts
// on the draft, where everything that depends on state is checked in order
export interface Command<P = void> {
	path: readonly string[];
	roles: readonly Role[];
	// what help tells of it: what follows its path, what it does in a few
	// words, what that leaves to say, and lines that use it
	usage?: string;
	help: string;
	more: string;
	example?: string;
	// writes the archive at once, so it runs on a line of its own
	alone?: true;
	// the plan the arguments spell; a command without it takes no argument
	parse?(args: string[]): P;
	run(ctx: Context, plan: P): Promise<string> | string;
	// candidates for its first argument; a candidate in <> names what to type
	complete?(ctx: Context): string[];
}

// keys are written as typed: "model", "endpoints url" with an item name
export interface ConfigReader {
	// the number the engine asked the page of this configuration by, the draft
	// of a batch, none for the configuration that runs: what the core reads a
	// server of it by
	asked?: number;
	// the value in force: the session layer, else the site, else the factory
	// configuration, else the reset value of the key; a secret set reads
	// <removed>
	get(key: string, name?: string): Value | undefined;
	// the value in force, a secret as it is: what the keychain reads as a
	// request leaves, and the engine as it saves, copies or compares
	reveal(key: string, name?: string): Value | undefined;
	// the items of a collection module some layer names
	names(module: string): string[];
}

// how a value writes on a line that reads back: as it is when it is one word
// without quotes, else quoted as JSON
export interface Schema {
	quote(value: Value): string;
}

// what a batch acts on beyond the configuration: the conversation it was sent
// in, the conversations of the page, the signal of the turn, and the questions
// it may ask the user
export interface Scope {
	// aborts the batch of a stopped model turn, and the requests it makes
	signal?: AbortSignal;
	// the conversation the batch was sent in
	conversation?: { readonly id: string };
	conversations?: Library;
	// asks the user to let the model make a change
	grant?(request: Grant): Promise<Verdict>;
	// asks the user for the value of a secret key, with what tells why when
	// someone else asks, none when they give none
	secret?(key: string, note?: string): Promise<string | null>;
	// asks the user to confirm what a command is about to do
	confirm?(question: string): Promise<boolean>;
	// offers the user a file to save, resolving to whether they saved it
	offer?(name: string, text: string): Promise<boolean>;
	// asks the user for a file, resolving to its text, none when they pick none
	pick?(): Promise<string | null>;
}

// the conversations the browser keeps as a batch reaches them: listed, packed
// into a file, and unpacked from one, which adds them; none is ever changed
export interface Library {
	// newest first
	list(): Named[];
	// the conversations the ids name as one file, as they settled
	pack(ids: readonly string[]): string;
	// the file read whole, throwing where it goes wrong, then those of its
	// conversations whose id is new added, those already here skipped
	unpack(text: string): { added: Named[]; skipped: Named[] };
}

// what a command or a module of the page reaches of a batch, beyond what the
// page gives it
export interface Context extends Scope {
	// the configuration that runs, or the one a source is asked of
	running: ConfigReader;
	schema: Schema;
	// the configurations a word may name, the running-config, the
	// startup-config and every save, and the lines that set one, its secrets
	// as they are: what export offers as a file
	configs(): string[];
	written(config: string): string[];
	// the lines of a file run as a batch of their own, whole or not at all;
	// their output
	lines(text: string): Promise<string>;
}
