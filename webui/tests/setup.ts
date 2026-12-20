// setup.ts: what every test file runs in before its imports

// the page runs in standards mode, which happy-dom does not report and KaTeX
// checks as it loads
Object.defineProperty(document, 'compatMode', { value: 'CSS1Compat' });

// no law reaches the network: a server the configuration names connects at
// once, and one its law gives no answer finds none, whatever stub of fetch a
// law set and took back since
globalThis.fetch = async () => {
	throw new Error('no network in a law');
};
