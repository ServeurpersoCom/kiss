import type { Module } from '../engine/engine.js';
import { models } from '../lib/servers.js';

// every setting of a model, the model named as the item endpoint/model as chat
// model takes it: its parameters, then when its history compacts, the tokens
// a request holds once answered that fold it before the next, none never, and
// the last steps a summary keeps, none when unset
export default {
	name: 'models',
	// the models of the endpoints, by endpoint, as the core names them
	sources: (ctx, server) => models(ctx.running, server, ctx.signal)
} satisfies Module;
