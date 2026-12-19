import type { Module } from '../engine/engine.js';
import { endpoints, listModels } from '../lib/api.js';
import { MODEL_SEPARATOR } from '../lib/config.js';

// every setting of a model, the model named as the item endpoint/model as chat
// model takes it: its parameters, then when its history compacts, the tokens
// a request holds once answered that fold it before the next, none never, and
// the last steps a summary keeps, none when unset
export default {
	name: 'models',
	// the models of every endpoint at once, by endpoint
	async items(ctx) {
		return Promise.all(
			endpoints(ctx.running).map((e) =>
				listModels(e, ctx.signal).then(
					(ids) => ({
						group: `endpoints ${e.name}`,
						names: ids.map((id) => e.name + MODEL_SEPARATOR + id)
					}),
					(err: Error) => ({ group: `endpoints ${e.name}`, names: [], error: err.message })
				)
			)
		);
	}
} satisfies Module;
