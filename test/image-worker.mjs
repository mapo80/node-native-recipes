// Load the add-on in this thread's own Node environment. Transfer results back without a copy.
import { parentPort, workerData } from 'node:worker_threads';
import { load } from '../example/image/load.mjs';

const image = load(workerData);
parentPort.on('message', ({ id, pixels, width, height, targetWidth, targetHeight }) => {
  const result = image.downscale(image.premultiply(pixels), width, height, targetWidth, targetHeight);
  parentPort.postMessage({ id, result }, [result.buffer]);
});
