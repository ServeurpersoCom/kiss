import type { Image } from './types.js';
import type { ConfigReader } from '../engine/engine.js';
import { BEARER, TOKEN, credential, placement } from '../engine/keychain.js';
import { SPACE } from './config.js';

// an item of a collection module that names a remote server by a url, the
// header that carries its key, the headers sent besides it and the seconds it
// has to answer: endpoints and mcp; proxied, it goes through the route of its
// name on a KiSS server, the key and the headers those of that server, its own
// url and key waiting until it goes direct again; sign reads the key through
// the keychain as a request leaves, so no remote holds its value, and refuses
// once the configuration names another url for the item, so a key never goes
// to the url of another configuration
export interface Remote {
	name: string;
	url: string;
	sign(): Record<string, string>;
	headers: Record<string, string>;
	timeout: number;
	proxied: boolean;
}

// the path of the KiSS server where it proxies a server, beside its MCP
const PROXY = 'proxy';

// the module whose items name the KiSS servers a proxy takes, by their MCP
const SERVERS = 'mcp';

// a request that carries a key follows no redirect, as those of the server do
// not: the key would go to an address the configuration does not name
export const REDIRECT: RequestRedirect = 'error';

// the headers of an item, Name: value pairs split by ;
const SEPARATOR = ';';

// the pairs of a headers value, each a name and its value, either empty when
// the pair is not Name: value
function pairs(text: string): [string, string][] {
	return text
		.split(SEPARATOR)
		.map((p) => p.trim())
		.filter((p) => p)
		.map((p) => {
			const colon = p.indexOf(':');
			const name = colon < 0 ? '' : p.slice(0, colon).trim();
			return TOKEN.test(name) ? [name, p.slice(colon + 1).trim()] : ['', p];
		});
}

// an item as it names its server: its url, key placed by its auth-header or else as
// fallback says, headers and seconds
function own(config: ConfigReader, module: string, name: string, fallback: string): Remote {
	const auth = String(config.get(`${module} auth-header`, name) ?? '') || fallback;
	const url = String(config.get(`${module} url`, name));
	return {
		name,
		url,
		sign: () => {
			if (String(config.get(`${module} url`, name)) !== url)
				throw new Error(`${module} url ${name} changed while its request was going to ${url}`);
			return credential(config, auth, module, name);
		},
		headers: Object.fromEntries(pairs(String(config.get(`${module} headers`, name) ?? ''))),
		timeout: Number(config.get(`${module} timeout`, name)),
		proxied: false
	};
}

// every item of the module that has a url or a proxy, sorted by name; an item
// with a proxy, an MCP server or an endpoint alike, reaches its server through
// the route of its name on the KiSS server the proxy names, at proxy/<name>
// beside its MCP, with the key, auth-header and headers of that server, in its
// own seconds; fallback gives where the key of an item goes when its
// auth-header does not say
export function remotes(
	config: ConfigReader,
	module: string,
	fallback: (name: string) => string = () => BEARER
): Remote[] {
	return config
		.names(module)
		.filter((name) => config.get(`${module} url`, name) || config.get(`${module} proxy`, name))
		.map((name) => {
			const proxy = config.get(`${module} proxy`, name);
			const item = own(config, module, name, fallback(name));
			if (proxy === undefined) return item;
			const server = own(config, SERVERS, String(proxy), BEARER);
			return {
				...server,
				name,
				url: new URL(`${PROXY}/${name}`, new URL(server.url, location.href)).href,
				timeout: item.timeout,
				proxied: true
			};
		});
}

// what a request to an MCP server carries: its key placed by its auth-header, then
// its headers
export function headers(remote: Remote): Record<string, string> {
	return { ...remote.sign(), ...remote.headers };
}

// an image as a URL that holds it, for a protocol that takes images so
export const dataUrl = (image: Image): string => `data:${image.mime};base64,${image.data}`;
