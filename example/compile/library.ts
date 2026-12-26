/**
 * The synthesizer behind five calls for a C host. The host writes commands into `inbox` and reads samples from `block`:
 * both are fixed memory that belongs to this library, so a call passes no buffer and copies nothing.
 */
import { BLOCK, STRIDE, Synth, VOICES } from './synth.ts';

const commands = new Float32Array(VOICES * STRIDE);
const samples = new Float32Array(2 * BLOCK);
const commandBytes = new Uint8Array(commands.buffer);
const sampleBytes = new Uint8Array(samples.buffer);
const left = samples.subarray(0, BLOCK);
const right = samples.subarray(BLOCK, 2 * BLOCK);
let synth = new Synth(48000, 1);

/** Allocates: call it before the audio starts. */
export function make(rate: number, seed: number): void {
  synth = new Synth(rate, seed);
}
export function inbox(): Uint8Array {
  return commandBytes;
}
export function block(): Uint8Array {
  return sampleBytes;
}
export function command(count: number): void {
  synth.command(commands, count);
}
export function render(): void {
  synth.render(left, right);
}
