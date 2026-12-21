import type { ConfigReader } from '../engine/engine.js';
import { MODEL_SEPARATOR, SERVED_SEPARATOR, SLASH } from './config.js';
import { ask } from './local.js';
import { host, type Server } from './shared.js';

// the servers the configuration names as the modules of the page ask them
// outside any turn: the endpoints for their models, the MCP servers for their
// tools; the core writes each request and reads its answer, as it does for a
// turn, the page sending it; a server is asked of the configuration a batch
// drafts when the batch asks, else of the one that runs

// the HTTP status of a server that takes no request without the right key
const UNAUTHORIZED = 401;

// a route a KiSS server publishes as a resource: kiss:proxy/<name>, its _meta
// telling whether the route holds a key
const ROUTES = 'resources/list';
const ROUTE_URI = 'kiss:proxy/';
const ROUTE_KEYED_META = 'kiss/keyed';

// the endpoints of a configuration, by name
const endpoints = (config: ConfigReader): string[] => config.names('endpoints');

// the models every endpoint serves, by endpoint, each named endpoint/model, an
// endpoint that fails telling why
export function models(
	config: ConfigReader,
	signal?: AbortSignal
): Promise<{ endpoint: string; names: string[]; error?: string }[]> {
	return Promise.all(
		endpoints(config).map(async (endpoint) => {
			const listed = await ask({ models: endpoint, of: config.asked }, signal);
			return {
				endpoint,
				names: (listed.models ?? []).map((id) => endpoint + MODEL_SEPARATOR + id),
				...(listed.error ? { error: listed.error } : {})
			};
		})
	);
}

// what the save of a configuration warns of its chat model: one a turn would
// not find, or one its endpoint does not serve; a page without an endpoint has
// no chat to check, and an endpoint that fails is the warning of endpoints
export async function chat(config: ConfigReader): Promise<string | null> {
	if (!endpoints(config).length) return null;
	const picked = await ask({ chat: true, of: config.asked });
	if (picked.error) return null;
	if (picked.unset) return picked.unset;
	return picked.models!.includes(picked.model!)
		? null
		: `${picked.endpoint} does not serve ${picked.model} -> ${SLASH}show models`;
}

// every MCP server of a configuration as it answers now, by name: its tools,
// what it says of itself, or why it fails, with the tools it listed last
export function served(
	config: ConfigReader,
	signal?: AbortSignal
): Promise<(Server & { server: string })[]> {
	return Promise.all(
		config.names('mcp').map(async (server) => ({
			server,
			...(await ask({ tools: server, of: config.asked }, signal))
		}))
	);
}

// how the servers stand to their keys, by name: those that take no request
// without the right one, and those that serve their tools, which alone took
// the key they were sent; one that fails otherwise, down or refusing for
// another reason, is neither; and whether a server was named anew while it
// answered, its url, its key or a header of it changed: what it answered then
// tells nothing of the server named now
export async function doors(
	config: ConfigReader
): Promise<{ locked: string[]; open: string[]; moved: boolean }> {
	const named = (): string =>
		JSON.stringify(config.names('mcp').map((name) => [name, host.reach(name)]));
	const asked = named();
	const all = await served(config);
	return {
		locked: all.filter((s) => s.status === UNAUTHORIZED).map((s) => s.server),
		open: all.filter((s) => !s.error).map((s) => s.server),
		moved: named() !== asked
	};
}

// the tools a model of the page sees, as the servers of a configuration last
// listed them: the item of every tool by the name the model calls it by, and
// each tool left out, its name taken or no name a model API takes, telling so
// as a problem the user reads
export function offered(config: ConfigReader): {
	items: Record<string, string>;
	problems: string[];
} {
	const { own, tools } = host.served(config.asked);
	return {
		items: Object.fromEntries([
			...own.map((name) => [name, name]),
			...tools.filter((t) => t.served).map((t) => [t.served, t.item])
		]),
		problems: tools
			.filter((t) => !t.served)
			.map(
				(t) =>
					`mcp ${t.server}: tool ${t.name} left out, ${t.server}${SERVED_SEPARATOR}${t.name} is taken or no tool name`
			)
	};
}

// every item of the module the batch sends through a new proxy finds the
// route of its name on that server, a route with a key when the item holds
// one here, so the server it names keeps taking the requests the item sends
export async function routed(
	module: string,
	config: ConfigReader,
	before: ConfigReader,
	source: ConfigReader
): Promise<string | null> {
	for (const name of config.names(module)) {
		const proxy = config.get(`${module} proxy`, name);
		if (proxy === undefined || proxy === before.get(`${module} proxy`, name)) continue;
		if (!source.names('mcp').includes(proxy)) continue;
		const read = await ask({ read: proxy, method: ROUTES, of: source.asked });
		if (read.error) return read.error;
		const listed = (read.result as { resources?: { uri: string; _meta?: object }[] }).resources;
		const route = listed?.find((r) => r.uri === ROUTE_URI + name);
		if (!route)
			return `mcp ${proxy} has no route ${name} -> set proxies url ${name} <url> on mcp ${proxy}`;
		const keyed = (route._meta as Record<string, unknown> | undefined)?.[ROUTE_KEYED_META] === true;
		if (!keyed && config.get(`${module} key`, name) !== undefined)
			return `${module} ${name} holds a key, route ${name} of mcp ${proxy} holds none -> set proxies key ${name} on mcp ${proxy}`;
	}
	return null;
}
