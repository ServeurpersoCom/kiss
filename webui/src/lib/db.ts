import { DB_NAME, DB_STORE, DB_VERSION, storeName } from './config.js';

// the conversations of the page in the browser, one record each, held as the
// file of a KiSS server holds one: the core hands the page that file, sealed,
// and reads it back as the page opens

// what a file of conversations opens on, naming what it holds
const MARK = { kiss: 'conversations' };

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
	const all = await tx('readonly', (s) => s.getAll() as IDBRequest<object[]>);
	return all.result.map((c) => JSON.stringify({ ...MARK, conversations: [c] }));
}

// the files the core owes stored in one transaction: the conversation of each
// written, one whose file is none removed
export function keepConversations(
	owed: readonly { id: string; text: string | null }[]
): Promise<void> {
	return tx('readwrite', (s) => {
		for (const f of owed) {
			if (f.text === null) s.delete(f.id);
			else s.put(JSON.parse(f.text).conversations[0]);
		}
	});
}
