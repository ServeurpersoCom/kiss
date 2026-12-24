import type { Module } from '../../engine/engine.js';
import {
	BLOCKS,
	INFERENCE,
	FOLDS,
	MARKDOWN,
	RENDERS,
	display,
	type Fold,
	type Render
} from '../display.svelte.js';

// how the thread shows a turn: how its thinking and its tool calls fold, how
// its thinking and its reply render, and the argument a folded call shows by
// its name, description, the why every tool of KiSS and of its server takes
export default {
	name: 'display',
	help: 'how the thread shows a turn',
	more: 'inference opens it while the model writes, then folds it.',
	example: 'set display thinking closed\nset display rendering reply plain',
	keys: {
		thinking: {
			kind: 'enum',
			help: 'the thinking, folded or not',
			values: FOLDS,
			default: INFERENCE
		},
		'tool-calls': {
			kind: 'enum',
			help: 'the tool calls, folded or not',
			values: FOLDS,
			default: INFERENCE
		},
		rendering: {
			kind: 'enum',
			help: 'how thinking, or reply, is written',
			item: 'thinking|reply',
			values: RENDERS,
			default: MARKDOWN,
			named: true
		},
		'preview-argument': {
			kind: 'string',
			help: 'what a folded call shows',
			takes: 'argument',
			default: 'description'
		}
	},
	apply(config) {
		display.thinking = config.get('display thinking') as Fold;
		display.tools = config.get('display tool-calls') as Fold;
		for (const b of BLOCKS) display.rendering[b] = config.get('display rendering', b) as Render;
		display.argument = String(config.get('display preview-argument') ?? '');
	},
	// the blocks of text a turn renders
	async items() {
		return [{ group: '', names: [...BLOCKS] }];
	}
} satisfies Module;
