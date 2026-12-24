import type { ConfigReader } from '../engine/engine.js';
import { display } from '../rendering/display.svelte.js';
import { NEWLINE } from './config.js';
import { ask } from './local.js';
import { host, type Doors, type Due, type Server } from './shared.js';

// the servers the configuration names as the modules of the page ask them
// outside any turn: the endpoints for their models, the MCP servers for their
// tools; the core writes each request and reads its answer, as it does for a
// turn, the page sending it; a server is asked of the configuration a batch
// drafts when the batch asks, else of the one that runs

// what lists the routes a KiSS server publishes, each a resource
const ROUTES = 'resources/list';

// the models an endpoint serves, or every one when none is named, as the
// source of the models module
// names them: the group of the endpoint, each model the item set model
// takes, an endpoint that fails telling why
export function models(
	config: ConfigReader,
	only = '',
	signal?: AbortSignal
): Promise<{ group: string; names: string[]; error?: string }[]> {
	return Promise.all(
		(only ? [only] : config.names('endpoints')).map(async (endpoint) => {
			const listed = await ask({ models: endpoint, of: config.asked }, signal);
			return {
				group: listed.group ?? '',
				names: listed.items ?? [],
				...(listed.error ? { error: listed.error } : {})
			};
		})
	);
}

// the servers asked in the background now, each as it is named
const asking = new Map<string, Promise<unknown>>();

// the servers of the running configuration never asked what they serve, and
// with failed those that failed, asked now, their answers remembered by the
// core, the thread reading the item of each tool by the name it is called by;
// done once none is asked any more
export async function refresh(failed = false): Promise<void> {
	for (const { module, server, signature } of host.due(failed)) {
		const key = [module, server, signature].join(NEWLINE);
		if (asking.has(key)) continue;
		const asked = ask(module === 'models' ? { models: server } : { tools: server });
		asking.set(
			key,
			asked.finally(() => asking.delete(key))
		);
	}
	await Promise.all(asking.values());
	display.items = offered().items;
}

// why the servers of a module fail, those that failed asked again first
export async function failing(module: Due['module']): Promise<string[]> {
	await refresh(true);
	return host
		.due(true)
		.filter((d) => d.module === module && d.why)
		.map((d) => `${module === 'models' ? 'endpoints' : 'mcp'} ${d.server}: ${d.why}`);
}

// an MCP server of a configuration, or every one when none is named, as it
// answers now: its tools, listed again or as its session holds them, or why it
// fails, with the tools it listed last
export function served(
	config: ConfigReader,
	only = '',
	again = false,
	signal?: AbortSignal
): Promise<(Server & { server: string })[]> {
	return Promise.all(
		(only ? [only] : config.names('mcp')).map(async (server) => ({
			server,
			...(await ask({ tools: server, again, of: config.asked }, signal))
		}))
	);
}

// how the MCP servers stand to their keys now, each asked its tools, and what
// a page that unlocks them does next, as the core tells it: given names the
// servers the user gave no key for, typed those a key was typed for
export async function doors(
	config: ConfigReader,
	given: string[] = [],
	typed: string[] = []
): Promise<Doors> {
	const answered = (await served(config)).map((s) => ({
		server: s.server,
		signature: s.signature ?? '',
		status: s.status ?? 0,
		failed: !!s.error
	}));
	return host.doors({ of: config.asked, given, typed, answered });
}

// the tools a model of the page sees, as the servers of a configuration last
// listed them: the item of every tool by the name the model calls it by, and
// each tool left out, as the core tells it, a problem the user reads
export function offered({ own, tools } = host.served()): {
	items: Record<string, string>;
	problems: string[];
} {
	return {
		items: Object.fromEntries([
			...own.map((name) => [name, name]),
			...tools.filter((t) => t.served).map((t) => [t.served, t.item])
		]),
		problems: tools.filter((t) => t.problem).map((t) => t.problem)
	};
}

// every item of the module the batch sends through a new proxy finds the
// route of its name on that server, a route with a key when the item holds
// one here, so the server it names keeps taking the requests the item sends;
// the core tells which items, and of each whether it goes
export async function routed(
	module: string,
	config: ConfigReader,
	source: ConfigReader
): Promise<string | null> {
	for (const item of host.rerouted({ module, of: config.asked, source: source.asked })) {
		const read = await ask({ read: item.proxy, method: ROUTES, of: source.asked });
		if (read.error) return read.error;
		const why = host.routed({ module, ...item, result: read.result ?? {} });
		if (why) return why;
	}
	return null;
}
