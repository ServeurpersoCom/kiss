// the conversations as the events of a KiSS server tell them, and what a
// batch of the page answers

import type { Grant } from '../engine/engine.js';
import type { Phase } from './pulse.js';

// an image a tool hands back, base64 data, shown to the user only
export interface Image {
	mime: string;
	data: string;
}

// one tool call of a round, with its result once it ran, the output it gave
// so far while it runs
export interface Call {
	id: string;
	name: string;
	args: string;
	result?: string;
	ok?: boolean;
	images?: Image[];
}

// one request of an assistant turn: what the model streamed back, then the
// calls it made; the turn ends with the first round that calls nothing; and
// what the protocol it streamed in needs back that the rest cannot rebuild,
// sent back to that protocol only; a summary holds kept, its text the summary
// of the steps before it but the kept last ones, which the model reads after
// it in their place
export interface Round {
	reasoning: string;
	text: string;
	calls: Call[];
	opaque?: { protocol: string; items: object[] };
	kept?: number;
}

// what a turn spent, the time the user took on a question left out: its
// tokens, and in milliseconds of the system, generating them and in all; and
// the tokens its last request held once answered, when the endpoint told them
export interface Stats {
	tokens: number;
	generation: number;
	system: number;
	context?: number;
}

// user: what the user typed, or a message scheduled, the moment it was set for
// with it, one of an automation, its number with it, or one sent from another
// conversation, its id in from; assistant: one whole turn, round by round,
// what stopped it when it failed, and what it spent once it streamed; cli: a
// slash command and its output, never sent to the model
export type Message =
	| { role: 'user'; text: string; scheduled?: string; automation?: number; from?: string }
	| { role: 'assistant'; rounds: Round[]; error?: string; stats?: Stats; compaction?: true }
	| { role: 'cli'; input: string; output: string; ok: boolean };

export type Assistant = Extract<Message, { role: 'assistant' }>;

// where a message sits in the tree of its conversation: its own id, the
// entry it follows, none for a first one, and when it entered, in milliseconds
interface Link {
	id: string;
	parent: string | null;
	time: number;
}

export type Entry = Message & Link;

// the pulse of a turn of a KiSS server as it writes it, its moments on the
// clock of the server, first and last null before the first chunk of the
// round
export interface Turn {
	// the first entry of the turn, and the reply it writes now
	id: string;
	entry: string;
	round: number;
	phase: Phase;
	name: string;
	status: number;
	attempt: number;
	attempts: number;
	since: number;
	first: number | null;
	last: number | null;
	tokens: number | null;
}

// what an MCP server asks the user for: its method, and its parameters
export interface InputRequest {
	method: string;
	params?: object;
}

// a form a tool of a KiSS server asks the user to fill in a turn of the
// server, an MCP input request, under the name of the server that asks
interface Form {
	kind: 'form';
	server: string;
	input: InputRequest;
}

// the lines a call of the model of a KiSS server runs on the config tool of
// the attached pages, every one of them running them
export interface Run {
	kind: 'run';
	lines: string;
}

// a message that waits for the turn of its conversation: the id it enters
// under, what it says, and the conversation it was sent from
export interface Waiting {
	id: string;
	text: string;
	from?: string;
}

// a tree of entries, an edit opening a branch beside the entry it edits; the
// path up from the leaf is the thread, and the history the model reads
export interface Conversation {
	id: string;
	title: string;
	// the moment its last answer entered, its making while it has none
	updated: number;
	// kept atop the sidebar, set only when pinned
	pinned?: true;
	// the model it answers with, endpoint/model, none for the default one
	model?: string;
	// the messages it scheduled, by the moment each enters at
	scheduled?: { at: string; text: string }[];
	entries: Entry[];
	// the entry the thread ends on, none while the conversation is empty
	leaf: string | null;
	// in the page only, while a turn of the server answers in it, its pulse,
	// what that turn asks under its number:
	// a call to grant, a form of one of its tools to fill, or lines an
	// attached page runs, the messages that wait for that turn, and why the
	// server does not write its file, while it does not
	turn?: Turn;
	asking?: (Grant | Form | Run) & { question: number };
	waiting?: Waiting[];
	unwritten?: string;
}

// what a batch of the page answers
export interface Outcome {
	ok: boolean;
	text: string;
	// the batch asks the conversation it ran in to compact its history
	compact?: true;
	// the batch holds and changed nothing
	unchanged?: true;
	// of a batch that fails: why, line by line, and the line of it that
	// failed, from 1, when one of several did
	why?: string[];
	line?: number;
}
