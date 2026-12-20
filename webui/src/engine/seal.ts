import { REMOVED } from './text.js';

// the seal of the keychain: a text with every secret it is given read
// <removed>, as it is written
export function sealText(text: string, all: readonly string[]): string {
	return all.reduce((t, s) => t.split(s).join(REMOVED), text);
}
