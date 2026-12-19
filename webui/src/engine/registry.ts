import type { Command, Module } from './engine.js';
import { NEWLINE, SPACE } from '../lib/config.js';

const PATH_WORD = /^[a-z][a-z0-9]*(-[a-z0-9]+)*$/;

// a file in commands/ or modules/ registers itself by existing, as one in
// rendering/commands/ or rendering/modules/ does for how the page shows what
// it holds
const commandFiles = import.meta.glob<{ default: Command<unknown> }>(
	['../commands/*.ts', '../rendering/commands/*.ts'],
	{ eager: true }
);
const moduleFiles = import.meta.glob<{ default: Module }>(
	['../modules/*.ts', '../rendering/modules/*.ts'],
	{ eager: true }
);

export const commands: readonly Command<unknown>[] = Object.values(commandFiles)
	.map((f) => f.default)
	.sort((a, b) => a.path.join(SPACE).localeCompare(b.path.join(SPACE)));

export const modules: readonly Module[] = Object.values(moduleFiles).map((f) => f.default);
const moduleNames = modules.map((m) => m.name);

// a plugin declared wrong or twice stops the page at once, never later
function audit(): string[] {
	const problems: string[] = [];
	const paths = commands.map((c) => c.path.join(SPACE));
	for (const [i, c] of commands.entries()) {
		const path = paths[i];
		if (!c.path.length || !c.path.every((w) => PATH_WORD.test(w)))
			problems.push(`"${path}": bad path`);
		if (!c.roles.length) problems.push(`${path}: no role`);
		if (paths.indexOf(path) !== i) problems.push(`${path}: declared twice`);
	}
	// a module named as a word of a longer command could never be told from it,
	// not even typed whole
	const inner = new Set(commands.flatMap((c) => c.path.slice(1)));
	for (const [i, name] of moduleNames.entries()) {
		if (!PATH_WORD.test(name)) problems.push(`module "${name}": bad name`);
		if (moduleNames.indexOf(name) !== i) problems.push(`module ${name}: declared twice`);
		if (inner.has(name)) problems.push(`module ${name}: is the command word ${name}`);
	}
	return problems;
}

const problems = audit();
if (problems.length) throw new Error(['bad plugins', ...problems].join(NEWLINE));
