// Shared by the sources stage and the analysis stage: write a source signal (the stage input) and return its file name.
import { signalName } from './synth.mjs';
export function writeSignal(ctx, name, sr) {
  const s = ctx.source(name, sr);
  return ctx.writeF32(signalName(name, sr), s.x);
}
