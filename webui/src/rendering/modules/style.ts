import type { Key, Module } from '../../engine/engine.js';
import page from '../variables.css?raw';
import { NEWLINE, SPACE } from '../../lib/config.js';

// the properties a variable takes the values of, the first its default fits
const PROPERTIES = ['color', 'width', 'font-family'];
// how help names each
const TAKES: Record<string, string> = { color: 'color', width: 'length', 'font-family': 'font' };

// the variables of the page under :root, each a key by its name past the two
// dashes, typed by its default; a variable derived from others, its value
// reading var(), follows them and is no key
function variables(): Record<string, Key> {
	const sheet = new CSSStyleSheet();
	sheet.replaceSync(page);
	const root = [...sheet.cssRules].find(
		(r): r is CSSStyleRule => r instanceof CSSStyleRule && r.selectorText === ':root'
	)!;
	const keys: Record<string, Key> = {};
	for (const name of Array.from(root.style)) {
		const value = root.style.getPropertyValue(name).trim();
		if (value.includes('var(')) continue;
		const property = PROPERTIES.find((p) => CSS.supports(p, value));
		keys[name.slice(2)] = {
			kind: 'css',
			help: '',
			takes: TAKES[property ?? ''],
			property,
			default: value
		};
	}
	return keys;
}

const keys = variables();

// the variables the user or the model sets, then the sheets, the last style
// sheets of the document, outside the layer of the page style, so they win
// over every rule of it, a sheet over a variable
const set = document.head.appendChild(document.createElement('style'));
const sheet = document.head.appendChild(document.createElement('style'));

// the named sheets hold off while a question stands, through a media no
// screen matches, which outlasts any change of their text: no sheet rewrites
// the card the user answers; the variables stay, the page keeping its look
export function hold(held: boolean): void {
	sheet.media = held ? 'not all' : '';
}

export default {
	name: 'style',
	help: 'the look of the page',
	more: 'bg, fg and accent are enough for a whole theme: the other colors follow them.',
	example:
		'! change the main color\nset style accent purple\n! a bigger input field\nset style sheet big ".svelte-composer { font-size: 2rem }"',
	keys: {
		...keys,
		// style sheets over the style of the page, applied by name
		sheet: {
			kind: 'string',
			help: 'extra CSS for the page, under a name of your choice',
			takes: 'css',
			named: true
		}
	},
	apply(config) {
		const variables = Object.entries(keys).flatMap(([key, def]) => {
			const value = config.get(`style ${key}`)!;
			return value === def.default ? [] : [`--${key}: ${value};`];
		});
		set.textContent = `:root { ${variables.join(SPACE)} }`;
		sheet.textContent = config
			.names('style')
			.map((name) => String(config.get('style sheet', name)))
			.join(NEWLINE);
	}
} satisfies Module;
