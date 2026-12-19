import { SPACE } from '../lib/config.js';
import { PIPE, hinted } from './text.js';

// the word a line ends on, after its last blank or pipe, as the console of
// the server reads it
export function partialWord(text: string): string {
	return text.slice(Math.max(text.lastIndexOf(SPACE), text.lastIndexOf(PIPE)) + 1);
}

// the line completed as far as the candidates agree: the whole word and a
// blank for one candidate, their common start for several
export function extend(text: string, found: readonly string[]): string {
	const words = found.filter((f) => !hinted(f));
	if (!words.length) return text;
	const partial = partialWord(text);
	const head = text.slice(0, text.length - partial.length);
	if (words.length === 1) return head + words[0] + SPACE;
	let common = words[0];
	for (const w of words) while (!w.startsWith(common)) common = common.slice(0, -1);
	return common.length > partial.length ? head + common : text;
}
