import { DB_NAME, DB_STORE, DB_VERSION, storeName } from './config.js';

// the conversations of the page in the browser, one record each, held as the
// file of a KiSS server holds one: the core hands the page that file, sealed,
// and reads it back as the page opens

// what a file of conversations opens on, naming what it holds
const MARK = { kiss: 'conversations' };

// a record is a conversation and how many times the browser stored it, which
// is no part of its file: the tabs of a browser share the records, and the
// count tells one of them that another stored a conversation since it read it
type Stored = { id: string; stored?: number };

// the count of each conversation as this tab last read or stored it, one it
// never saw having none
const seen = new Map<string, number>();

// the count of a record, none when the browser holds no such conversation,
// zero for one stored before the counts were
const count = (record: Stored | undefined): number | undefined =>
	record ? (record.stored ?? 0) : undefined;

// the file of the conversation a record holds
function file(record: Stored): string {
	const { stored: _, ...conversation } = record;
	return JSON.stringify({ ...MARK, conversations: [conversation] });
}

// one IndexedDB connection for the whole page, opened on first use and
// opened again after a failure
let dbPromise: Promise<IDBDatabase> | null = null;

function open(): Promise<IDBDatabase> {
	if (dbPromise) return dbPromise;
	dbPromise = new Promise((resolve, reject) => {
		const req = indexedDB.open(storeName(DB_NAME), DB_VERSION);
		req.onupgradeneeded = () => {
			if (!req.result.objectStoreNames.contains(DB_STORE)) {
				req.result.createObjectStore(DB_STORE, { keyPath: 'id' });
			}
		};
		req.onsuccess = () => resolve(req.result);
		req.onerror = () => {
			dbPromise = null;
			reject(req.error);
		};
	});
	return dbPromise;
}

// one transaction, settled once it commits: all of it or none
function tx<T>(mode: IDBTransactionMode, run: (store: IDBObjectStore) => T): Promise<T> {
	return open().then(
		(db) =>
			new Promise((resolve, reject) => {
				const t = db.transaction(DB_STORE, mode);
				const made = run(t.objectStore(DB_STORE));
				t.oncomplete = () => resolve(made);
				t.onerror = t.onabort = () => reject(t.error);
			})
	);
}

// every conversation the browser keeps, each as the file of one
export async function listConversations(): Promise<string[]> {
	const all = await tx('readonly', (s) => s.getAll() as IDBRequest<Stored[]>);
	for (const record of all.result) seen.set(record.id, count(record)!);
	return all.result.map(file);
}

// the files the core owes stored in one transaction: the conversation of each
// written, one whose file is none removed, unless another tab stored that
// conversation since this one read it, whose file would undo what the other
// tab did: it stays as the other tab left it; returns those left so
export async function keepConversations(
	owed: readonly { id: string; text: string | null }[]
): Promise<string[]> {
	const kept = new Map<string, number | undefined>();
	const left: string[] = [];
	await tx('readwrite', (s) => {
		for (const f of owed) {
			const held = s.get(f.id) as IDBRequest<Stored | undefined>;
			held.onsuccess = () => {
				const at = count(held.result);
				if (at !== seen.get(f.id)) {
					left.push(f.id);
				} else if (f.text === null) {
					s.delete(f.id);
					kept.set(f.id, undefined);
				} else {
					s.put({ ...JSON.parse(f.text).conversations[0], stored: (at ?? 0) + 1 });
					kept.set(f.id, (at ?? 0) + 1);
				}
			};
		}
	});
	for (const [id, at] of kept) {
		if (at === undefined) seen.delete(id);
		else seen.set(id, at);
	}
	return left;
}

// the conversations named as the browser holds them now, those another tab
// stored since this one read them: each as the file of one, and those gone
export async function takeConversations(
	ids: readonly string[]
): Promise<{ files: string[]; gone: string[] }> {
	const held = await tx('readonly', (s) =>
		ids.map((id) => ({ id, read: s.get(id) as IDBRequest<Stored | undefined> }))
	);
	const files: string[] = [];
	const gone: string[] = [];
	for (const { id, read } of held) {
		const at = count(read.result);
		if (at === seen.get(id)) continue;
		if (read.result) {
			seen.set(id, at!);
			files.push(file(read.result));
		} else {
			seen.delete(id);
			gone.push(id);
		}
	}
	return { files, gone };
}
