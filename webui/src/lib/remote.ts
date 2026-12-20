import type { Image } from './types.js';
import type { ConfigReader } from '../engine/engine.js';
import { BEARER, TOKEN, credential } from '../engine/keychain.js';

// the KiSS server the page attaches to, as an item of mcp names it: its url,
// the header that carries its key and the headers sent besides it; with a
// proxy, it goes through the route of its name on another KiSS server, the key
// and the headers those of that server, as the core routes a request of a
// turn; sign reads the key through the keychain as a request leaves, so no
// remote holds its value, and refuses once the configuration names another url
// for the item, so a key never goes to the url of another configuration
export interface Remote {
	name: string;
	url: string;
	sign(): Record<string, string>;
	headers: Record<string, string>;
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

// an item as it names its server: its url, its key placed as its auth-header
// says, else as a bearer token, and its headers
function own(config: ConfigReader, module: string, name: string): Remote {
	const auth = String(config.get(`${module} auth-header`, name) ?? '') || BEARER;
	const url = String(config.get(`${module} url`, name));
	return {
		name,
		url,
		sign: () => {
			if (String(config.get(`${module} url`, name)) !== url)
				throw new Error(`${module} url ${name} changed while its request was going to ${url}`);
			return credential(config, auth, module, name);
		},
		headers: Object.fromEntries(pairs(String(config.get(`${module} headers`, name) ?? '')))
	};
}

// every item of the module that has a url or a proxy, sorted by name; an item
// with a proxy reaches its server through the route of its name on the KiSS
// server the proxy names, at proxy/<name> beside its MCP, with the key,
// auth-header and headers of that server
export function remotes(config: ConfigReader, module: string): Remote[] {
	return config
		.names(module)
		.filter((name) => config.get(`${module} url`, name) || config.get(`${module} proxy`, name))
		.map((name) => {
			const proxy = config.get(`${module} proxy`, name);
			if (proxy === undefined) return own(config, module, name);
			const server = own(config, SERVERS, String(proxy));
			return {
				...server,
				name,
				url: new URL(`${PROXY}/${name}`, new URL(server.url, location.href)).href
			};
		});
}

// an image as a URL that holds it
export const dataUrl = (image: Image): string => `data:${image.mime};base64,${image.data}`;
