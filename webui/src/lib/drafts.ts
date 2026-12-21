import { DRAFTS_STORAGE_KEY, storeName } from './config.js';

// the text being typed in each conversation, by conversation id, as the
// browser keeps it across a reload; the conversation not created yet keys as
// NEW_DRAFT
export const NEW_DRAFT = '';

type Drafts = Record<string, string>;

function read(): Drafts {
	const kept = localStorage.getItem(storeName(DRAFTS_STORAGE_KEY));
	return kept ? JSON.parse(kept) : {};
}

// a draft the browser refuses to keep is told and lost, nothing else: what
// writes one, a conversation that leaves among them, goes on
function write(drafts: Drafts): void {
	try {
		localStorage.setItem(storeName(DRAFTS_STORAGE_KEY), JSON.stringify(drafts));
	} catch (e) {
		console.error(`the drafts are not kept: ${(e as Error).message}`);
	}
}

export const draftOf = (id: string): string => read()[id] ?? '';

// an empty text keeps no draft
export function keep(id: string, text: string): void {
	const drafts = read();
	if (text) drafts[id] = text;
	else delete drafts[id];
	write(drafts);
}
