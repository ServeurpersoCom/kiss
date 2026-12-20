import type { Outcome } from '../lib/types.js';
import type {
	ConfigReader,
	Context,
	Group,
	Known,
	Module,
	Role,
	Schema,
	Scope,
	Value
} from './engine.js';
import { REFUSE } from './engine.js';
import {
	COME_PREFIX,
	ERROR_PREFIX,
	GONE_PREFIX,
	Incomplete,
	REMOVED,
	RUNNING_CONFIG,
	STARTUP_CONFIG,
	beyond,
	comment
} from './text.js';
import { FACTORY_FILE, NEWLINE, SITE_CONFIG_URL, SPACE, storeName } from '../lib/config.js';
import factoryText from '../../client.conf?raw';
import { commands, modules } from './registry.js';
import { hold } from './keychain.js';
import {
	engine,
	type Ask,
	type Attempt,
	type Declaration,
	type Group as Served,
	type Given,
	type Hosted,
	type Kept,
	type Said,
	type Snapshot,
	type Verify
} from '../lib/shared.js';

// the engine of the server as the page hosts it: the page declares what it
// alone has, its modules and the commands it runs itself, keeps the
// configurations in the browser, and drives a batch one attempt at a time,
// answering between two of them what the batch waits for: the items its
// modules serve, what its own commands say, what the user answers

// how the engine names who sends a batch: the user as its administrator, the
// model as an MCP client, whose lines a model may write
const SENDER = { user: 'admin', llm: 'mcp' } as const;
// where the browser keeps the configurations, the startup-config and the saves
const FOLDER_STORAGE_KEY = 'configs';
// how the engine opens what it says of a line of a batch that fails, and what
// names the file it came from
const LINE = 'line ';
const FILE = 'file ';
// the questions a command asks before it writes or erases, by how their key
// opens, the others being a change the model asks the user to let
const CONFIRMED = ['copy ', 'erase '];

// a value that reads back as one word without quotes, a pipe opening a filter
const BARE_VALUE = /^[^\s"'|][^\s|]*$/;

// how a value writes on a line that reads back
const schema: Schema = {
	quote: (value) => (BARE_VALUE.test(value) ? value : JSON.stringify(value))
};

// the keys that hold a secret, as the engine reads them once it starts
let secret = new Set<string>();

// what the page declares of its own: the keys of the modules only it has, and
// for every module whether the page serves its items and verifies it
const declared: Declaration[] = modules.map((m) => ({
	name: m.name,
	sourced: Boolean(m.items),
	verified: Boolean(m.verify),
	keys: Object.entries(m.keys ?? {}).map(([name, k]) => ({
		name,
		kind: k.kind,
		values: k.values,
		default: k.default,
		named: k.named,
		guard: k.guard,
		integer: k.integer,
		of: k.of,
		min: k.min,
		max: k.max,
		property: k.property
	}))
}));
const hosted: Hosted[] = commands.map((c) => ({
	path: [...c.path],
	alone: c.alone,
	reserved: c.roles.includes('llm') ? undefined : c.roles.join(' and ')
}));

// the configurations the browser keeps, by name
function folder(): Record<string, Kept> {
	try {
		return JSON.parse(localStorage.getItem(storeName(FOLDER_STORAGE_KEY)) ?? '{}');
	} catch {
		return {};
	}
}

// the saves the browser keeps, by name, the startup-config aside
const saves = (): string[] => Object.keys(folder()).filter((name) => name !== STARTUP_CONFIG);

// a line of what a batch that failed says, without what opens it
const bare = (line: string): string =>
	line.startsWith(ERROR_PREFIX) ? line.slice(ERROR_PREFIX.length) : line;

// the conversations of the page as the engine reads them
const listed = (scope: Scope): Given['conversations'] =>
	(scope.conversations?.list() ?? []).map((c) => ({
		id: c.id,
		title: c.title,
		updated: c.updated,
		pinned: Boolean(c.pinned)
	}));

// the running configuration as the engine holds it now
let now: Snapshot = { values: {}, names: {}, resets: {} };

const stored = (key: string, name?: string) => (name === undefined ? key : `${key} ${name}`);

// a configuration read from what the engine gives of it; an item no layer
// names yet reads the reset value of the key
function reading(of: () => Snapshot): ConfigReader {
	return {
		get(key: string, name?: string): Value | undefined {
			const value = this.reveal(key, name);
			return value !== undefined && secret.has(key) ? REMOVED : value;
		},
		reveal: (key: string, name?: string): Value | undefined =>
			of().values[stored(key, name)] ?? of().resets[key],
		names: (module: string): string[] => of().names[module] ?? []
	};
}

// the running configuration, read only, for the rest of the page
export const settings: ConfigReader = reading(() => now);

// the values of every secret the running configuration holds, the ones the
// keychain filters from every answer of the network
hold(() =>
	Object.entries(now.values)
		.filter(([k]) => secret.has(k.split(SPACE).slice(0, 2).join(SPACE)))
		.map(([, value]) => value)
);

// the modules of the page mirror the running configuration, those named, into
// the page
function apply(names: readonly string[]): void {
	now = engine.values();
	for (const m of modules) if (names.includes(m.name)) m.apply?.(settings);
}

// how the engine opens what it says of a line or a block that stays out of
// the configuration of the site, and of the startup-config
const SITE_SKIPS = `${SITE_CONFIG_URL} skips `;
const STARTUP_SKIPS = `${STARTUP_CONFIG} skips `;

// the configuration of the site, as the page read it
let site = '';

// the engine starts on what the page declares, its factory configuration,
// the configuration of its site and the startup-config the browser keeps; a
// line the factory configuration refuses stops the page at once; returns each
// line and block that stays out and why, those the engine tells with opens
function boot(opens: string, kept = folder()): string[] {
	let skipped: string[];
	try {
		const held = { kept, conversations: [] };
		skipped = engine.boot(factoryText, site, __KISS_VERSION__, held, declared, hosted);
	} catch (e) {
		throw new Error([FACTORY_FILE, (e as Error).message].join(NEWLINE));
	}
	secret = new Set(
		engine
			.keys()
			.filter((k) => k.kind === 'secret')
			.map((k) => `${k.module} ${k.name}`)
	);
	apply(modules.map((m) => m.name));
	return skipped.filter((l) => l.startsWith(opens)).map((l) => l.slice(opens.length));
}

// the page loads on its factory configuration alone, a line it refuses
// stopping it at once, until it reads its site and its startup-config
boot(STARTUP_SKIPS, {});

// the site configuration: set lines whose values sit between the factory
// configuration and every save; returns each line and block of it that stays
// out and why
export function defaults(text: string): string[] {
	site = text;
	return boot(SITE_SKIPS);
}

// the startup-config enters the running configuration over client.conf;
// returns each line and block of it that stays out and why
export function start(): string[] {
	return boot(STARTUP_SKIPS);
}

// what a batch reaches of the page beyond the engine, for the modules and the
// commands of the page
function context(role: Role, scope: Scope, title: { value?: string }): Context {
	const conversation = scope.conversation && {
		id: scope.conversation.id,
		get title() {
			return title.value ?? scope.conversation!.title;
		},
		set title(value: string) {
			title.value = value;
		}
	};
	return {
		...scope,
		conversation,
		running: settings,
		schema,
		configs: () => [RUNNING_CONFIG, STARTUP_CONFIG, ...saves()],
		written: (config) => engine.lines(config),
		// the lines of a file run as a batch of their own, whole or not at all
		lines: async (text) => {
			const ran = await run(text, role, scope);
			if (!ran.ok) {
				// a line that fails names its place in the file
				const why = ran.text.split(NEWLINE).map(bare);
				throw new Error(why.map((l) => (l.startsWith(LINE) ? FILE + l : l)).join(NEWLINE));
			}
			return ran.text === comment('no change') ? '' : ran.text;
		}
	};
}

// the items a module of the page serves now, a source that fails saying why
async function items(module: Module, ctx: Context): Promise<Served[]> {
	const groups = await module.items!(ctx).catch((e: Error): Group[] => [
		{ group: module.name, names: [], error: e.message }
	]);
	return groups.map((g) => ({ group: g.group, names: g.names, error: g.error ?? '' }));
}

// what a command of the page says of its words, or why it refuses them
async function said(words: string[], ctx: Context): Promise<Said> {
	const command = commands
		.filter((c) => c.path.every((w, i) => words[i] === w))
		.sort((a, b) => b.path.length - a.path.length)[0];
	try {
		const args = words.slice(command.path.length);
		if (!command.parse && args.length) throw beyond(command.path, args);
		const text = await command.run(ctx, command.parse?.(args));
		return { words, ok: true, text };
	} catch (e) {
		// a command that misses words lists what may follow, as the engine does
		if (e instanceof Incomplete)
			return { words, ok: true, text: comment((command.complete?.(ctx) ?? []).join(SPACE)) };
		return { words, ok: false, text: (e as Error).message };
	}
}

// what the checks of the modules find in the running configuration
async function checks(): Promise<string[]> {
	const found = await Promise.all(
		modules.map((m) => (m.check ? m.check(settings).catch((e: Error) => e.message) : null))
	);
	return found.filter((f) => f !== null);
}

// why a module of the page refuses the configuration a batch writes, once it
// asked the servers that configuration names: those of the draft for the
// user, who chose every url in it, those of the running configuration for the
// model; empty when it takes it
async function verified(asked: Verify, role: Role): Promise<{ id: number; text: string }> {
	const draft = reading(() => asked);
	const module = modules.find((m) => m.name === asked.module)!;
	const source = role === 'user' ? draft : settings;
	const why = await module.verify!(draft, settings, source).catch((e: Error) => e.message);
	return { id: asked.id, text: why ?? '' };
}

const failed = (why: string): Outcome => ({ ok: false, text: ERROR_PREFIX + why });

// what the user answers the questions of a batch, typed by their key: every
// change the model asks goes on one card, once or refuse, a command that
// writes or erases asks its own yes, a secret is typed in its masked field;
// returns why the batch stops, when it does
async function asked(
	asks: Ask[],
	typed: Record<string, string>,
	scope: Scope
): Promise<Outcome | null> {
	const confirmed = (a: Ask) => CONFIRMED.some((head) => a.key.startsWith(head));
	const change = asks.filter((a) => a.yes && !confirmed(a));
	if (change.length) {
		if (!scope.grant) return failed('nobody is here to agree to the change');
		// each register as it changes, what goes then what comes, then the
		// secrets that go with a url
		const lines = [
			...change.flatMap((a) => {
				const before = now.values[a.key];
				const gone =
					before === undefined ? [] : [`${GONE_PREFIX}set ${a.key} ${schema.quote(before)}`];
				return [...gone, COME_PREFIX + (a.question || `set ${a.key} ${schema.quote(a.to)}`)];
			}),
			...change.flatMap((a) => a.along.map((k) => comment(`${k} goes with it`)))
		];
		if ((await scope.grant({ kind: 'change', lines })) === REFUSE)
			return failed('the user refused the change');
		for (const a of change) typed[a.key] = 'true';
	}
	for (const a of asks.filter((x) => x.yes && confirmed(x))) {
		if (!scope.confirm) return failed(`nobody is here to confirm the ${a.key.split(SPACE)[0]}`);
		const question = a.question[0].toUpperCase() + a.question.slice(1) + '?';
		if (!(await scope.confirm(question)))
			return failed(`the user ${a.key.startsWith('copy') ? 'copied' : 'erased'} nothing`);
		typed[a.key] = 'true';
	}
	for (const a of asks.filter((x) => !x.yes)) {
		if (!scope.secret) return failed(`nobody is here to give ${a.key}`);
		const value = await scope.secret(a.key);
		if (value === null) return failed(`${a.key} misses its value`);
		typed[a.key] = value;
	}
	return null;
}

// the browser keeps what a batch wrote and drops what it erased, and the
// conversations it forgot go
async function kept(attempt: Attempt, scope: Scope): Promise<void> {
	const all = folder();
	for (const [name, text] of Object.entries(attempt.written))
		all[name] = { text, date: Date.now() };
	for (const name of attempt.erased) delete all[name];
	if (Object.keys(attempt.written).length || attempt.erased.length) {
		try {
			localStorage.setItem(storeName(FOLDER_STORAGE_KEY), JSON.stringify(all));
		} catch {
			throw new Error('the browser refuses to store the configurations');
		}
	}
	if (attempt.forgotten.length) await scope.conversations?.remove(attempt.forgotten);
}

// one batch: every attempt runs whole inside the engine, and between two of
// them the page answers what the batch waits for, the items of a module, a
// command of the page, the user; once nothing is left to answer, the batch
// held or failed, and the page stores and applies what it left
export async function run(text: string, role: Role, scope: Scope = {}): Promise<Outcome> {
	const typed: Record<string, string> = {};
	const says: Said[] = [];
	const title: { value?: string } = {};
	const ctx = context(role, scope, title);
	let answers: { id: number; groups: Served[] }[] = [];
	let found: { id: number; text: string }[] = [];
	let first = true;
	// what the engine asked the page and still waits for, by number: a batch
	// that stops before it answers lets the engine forget it
	let owed: number[] = [];
	// the conversations as the batch found them: what a question named is what
	// its yes acts on, whatever came since
	const conversations = listed(scope);
	try {
		for (;;) {
			scope.signal?.throwIfAborted();
			const given = new Set([...answers, ...found].map((a) => a.id));
			const dropped = owed.filter((id) => !given.has(id));
			if (dropped.length) engine.forget(dropped);
			owed = [];
			const attempt = engine.attempt(
				text,
				SENDER[role],
				{ kept: folder(), conversations },
				typed,
				answers,
				scope.conversation?.id ?? '',
				says,
				found,
				first
			);
			first = false;
			answers = [];
			found = [];
			owed = [...attempt.verifies, ...attempt.wants].map((a) => a.id);
			if (attempt.verifies.length) {
				found = await Promise.all(attempt.verifies.map((asked) => verified(asked, role)));
				continue;
			}
			if (attempt.wants.length || attempt.calls.length) {
				// the sources of a module answer for the configuration they are
				// asked of, the draft of the user or the one that runs
				answers = await Promise.all(
					attempt.wants.map(async (asked) => ({
						id: asked.id,
						groups: await items(
							modules.find((m) => m.name === asked.module)!,
							{
								...ctx,
								running: reading(() => asked)
							}
						)
					}))
				);
				for (const words of attempt.calls) says.push(await said(words, ctx));
				continue;
			}
			if (attempt.asks.length) {
				const stopped = await asked(attempt.asks, typed, scope);
				if (stopped) return stopped;
				continue;
			}
			const lines = attempt.text ? [attempt.text] : [];
			const titled =
				scope.conversation && title.value !== undefined && title.value !== scope.conversation.title;
			// a batch that changed a title alone changed something
			if (attempt.ok && titled && attempt.text === comment('no change')) lines.pop();
			if (attempt.ok) {
				// a copy of the running configuration tells what the checks of the
				// modules find in it, as a copy of a save keeps what was checked when
				// it was made; a batch stopped meanwhile keeps nothing
				if (attempt.text.startsWith(comment(`copied ${RUNNING_CONFIG} `))) {
					lines.push(...(await checks()).map(comment));
					scope.signal?.throwIfAborted();
				}
				try {
					await kept(attempt, scope);
				} catch (e) {
					return failed((e as Error).message);
				}
				apply(attempt.changed);
				const before = scope.conversation?.title;
				if (scope.conversation && title.value !== undefined && title.value !== before) {
					if (before) lines.push(`${GONE_PREFIX}title ${schema.quote(before)}`);
					lines.push(`${COME_PREFIX}title ${schema.quote(title.value)}`);
					scope.conversation.title = title.value;
				}
			}
			return {
				ok: attempt.ok,
				text: lines.join(NEWLINE),
				...(attempt.compact ? { compact: true } : {})
			};
		}
	} finally {
		if (owed.length) engine.forget(owed);
	}
}

// the lines of a model as the page keeps them, the value of every secret they
// write removed
export const redact = (text: string): string => engine.redact(text);

// the words that may complete the line, for tab completion, from the items the
// modules are known to serve and what each command of the page offers
export function suggest(text: string, role: Role, known: Known = {}, scope: Scope = {}): string[] {
	const ctx = context(role, scope, {});
	return engine.complete(
		text,
		Object.fromEntries(Object.entries(known).map(([module, names]) => [module, [...names]])),
		Object.fromEntries(commands.map((c) => [c.path.join(SPACE), c.complete?.(ctx) ?? []]))
	);
}

// the items every module knows beyond those set, as their sources list them
// now, a source that fails listing none
export async function known(role: Role): Promise<Known> {
	const ctx = context(role, {}, {});
	const out: Record<string, string[]> = {};
	await Promise.all(
		modules.map(async (m) => {
			if (!m.items) return;
			const groups = await m.items(ctx).catch(() => []);
			out[m.name] = groups.flatMap((g) => g.names);
		})
	);
	return out;
}
