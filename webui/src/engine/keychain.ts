// the keychain of the page: the one list of every secret the page has known,
// which the seal reads <removed> in what the page answers the KiSS server it
// attaches to; the page places no key in a request itself, the core does,
// and seals what it stores and sends to a model with its own

// the secrets the running configuration holds, as the engine lists them
let held: () => string[] = () => [];

// every secret the page has known this session: it only grows, so a key
// replaced while a request runs is still sealed in its answer
const known = new Set<string>();

// the engine names where the secrets of the configuration are read
export function hold(list: () => string[]): void {
	held = list;
}

// a secret the page knows from now on: one the user typed for a server, or
// one a request carries
export function learn(value: string): void {
	if (value) known.add(value);
}

// every secret the page knows, the longest first, so a secret that holds
// another goes whole
export function secrets(): string[] {
	held().forEach(learn);
	return [...known].sort((a, b) => b.length - a.length);
}
