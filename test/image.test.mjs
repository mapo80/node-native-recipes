// node test/image.test.mjs [library]. Without a library only the JavaScript implementation is checked.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { resolve } from 'node:path';
import test from 'node:test';
import { Worker } from 'node:worker_threads';
import * as reference from '../example/image/reference.mjs';
import { numbers, picture, star } from '../example/image/fixture.mjs';
import { load } from '../example/image/load.mjs';

const library = process.argv[2] && resolve(process.argv[2]);
const implementations = { JavaScript: reference };
if (library) implementations.native = load(library);
const digest = bytes => createHash('sha256').update(bytes).digest('hex').slice(0, 16);
const native = { skip: library ? false : 'Pass the path of a built library' };

for (const [name, image] of Object.entries(implementations)) {
  test(name + ': premultiply rounds to the nearest integer and keeps alpha', () => {
    const pixels = Uint8Array.of(255, 128, 1, 255, 255, 128, 1, 0, 255, 128, 1, 128, 200, 100, 3, 51);
    assert.equal(image.premultiply(pixels), pixels, 'The same array is returned');
    assert.deepEqual([...pixels], [255, 128, 1, 255, 0, 0, 0, 0, 128, 64, 1, 128, 40, 20, 1, 51]);
    // Every colour and alpha pair against exact integer arithmetic.
    for (let alpha = 0; alpha < 256; alpha++) {
      const row = new Uint8Array(1024);
      for (let c = 0; c < 256; c++) row.set([c, 255 - c, 0, alpha], c * 4);
      image.premultiply(row);
      for (let c = 0; c < 256; c++) assert.equal(row[c * 4], Number((2n * BigInt(c * alpha) + 255n) / 510n));
    }
  });

  test(name + ': downscale matches an independent exact average', () => {
    const next = numbers(7);
    for (let round = 0; round < 40; round++) {
      const width = 1 + Math.floor(next() * 23), height = 1 + Math.floor(next() * 17);
      const tw = 1 + Math.floor(next() * width), th = 1 + Math.floor(next() * height);
      const source = Uint8Array.from({ length: width * height * 4 }, () => next() * 256), before = source.slice();
      const result = image.downscale(source, width, height, tw, th);
      assert.deepEqual(source, before, 'The source is not modified');
      const overlap = (t, s, size, target) => Math.max(0, Math.min((t + 1) * size, (s + 1) * target) - Math.max(t * size, s * target));
      const expected = [];
      for (let y = 0; y < th; y++) for (let x = 0; x < tw; x++) for (let c = 0; c < 4; c++) {
        let sum = 0n;
        for (let sy = 0; sy < height; sy++) for (let sx = 0; sx < width; sx++) {
          sum += BigInt(source[(sy * width + sx) * 4 + c] * overlap(x, sx, width, tw) * overlap(y, sy, height, th));
        }
        const area = BigInt(width * height);
        expected.push(Number((sum + area / 2n) / area));
      }
      assert.deepEqual([...result], expected, `${width}x${height} to ${tw}x${th}`);
    }
  });

  test(name + ': coverage gives known areas and clips at every border', () => {
    const box = (l, t, r, b) => Float64Array.of(l, t, r, t, r, b, l, b);
    assert.deepEqual([...image.coverage(box(0.5, 0.5, 2, 2), 3, 3)], [64, 128, 0, 128, 255, 0, 0, 0, 0]);
    assert.deepEqual([...image.coverage(box(0.5, 0.5, 2, 2).reverse(), 3, 3)], [64, 128, 0, 128, 255, 0, 0, 0, 0]);
    assert.deepEqual([...image.coverage(Float64Array.of(0, 0, 2, 0, 0, 2), 2, 2)], [255, 128, 128, 0]);
    assert.deepEqual([...image.coverage(box(-5, -5, 9, 9), 2, 2)], [255, 255, 255, 255]);
    for (const outside of [box(-5, 0, -1, 2), box(2, 0, 5, 2), box(0, -5, 2, 0), box(0, 2, 2, 9)]) {
      assert.deepEqual([...image.coverage(outside, 2, 2)], [0, 0, 0, 0]);
    }
    assert.deepEqual([...image.coverage(new Float64Array(), 2, 1)], [0, 0]);
    // An almost horizontal edge must not overflow.
    assert.deepEqual([...image.coverage(Float64Array.of(0, 0, 2, Number.MIN_VALUE, 2, 1, 0, 1), 2, 1)], [255, 255]);
    // Compare a slanted shape crossing three borders with 64 x 64 samples per pixel.
    const shape = Float64Array.of(-2.3, 1.1, 6.7, -1.9, 9.4, 5.2, 3.1, 7.8), width = 8, height = 7, n = 64;
    const mask = image.coverage(shape, width, height);
    for (let y = 0; y < height; y++) for (let x = 0; x < width; x++) {
      let hits = 0;
      for (let j = 0; j < n; j++) for (let i = 0; i < n; i++) {
        const px = x + (i + 0.5) / n, py = y + (j + 0.5) / n;
        let inside = true;
        for (let k = 0; k < 4; k++) {
          const [ax, ay, bx, by] = [0, 1, 2, 3].map(o => shape[(k * 2 + o) % 8]);
          inside &&= (bx - ax) * (py - ay) - (by - ay) * (px - ax) >= 0;
        }
        hits += inside;
      }
      assert.ok(Math.abs(mask[y * width + x] - hits / n / n * 255) < 4, `Pixel ${x}, ${y}`);
    }
  });

  test(name + ': fixed inputs give the same digest on every platform', () => {
    const pixels = image.premultiply(picture(320, 200));
    assert.equal(digest(pixels), '339c278edf643fd3');
    assert.equal(digest(image.downscale(pixels, 320, 200, 131, 77)), '4cbdb88baa76f76b');
    assert.equal(digest(image.coverage(star(256, 300, 180), 300, 180)), '7c485407533d5e61');
  });

  test(name + ': invalid arguments are rejected before any pixel is touched', () => {
    const pixels = new Uint8Array(16).fill(200), points = new Float64Array(6);
    for (const wrong of [undefined, null, 4, [1, 2, 3, 4], new ArrayBuffer(4), new DataView(new ArrayBuffer(4)), new Uint16Array(4), new Float32Array(4)]) {
      assert.throws(() => image.premultiply(wrong), TypeError);
      assert.throws(() => image.downscale(wrong, 1, 1, 1, 1), TypeError);
      assert.throws(() => image.coverage(wrong, 1, 1), TypeError);
    }
    assert.throws(() => image.premultiply(), TypeError);
    assert.throws(() => image.premultiply(pixels.subarray(1)), RangeError);
    for (const size of [0, -1, 1.5, NaN, Infinity, 2 ** 32 + 2, 16385, '2', undefined]) {
      for (let place = 0; place < 4; place++) {
        assert.throws(() => image.downscale(pixels, ...[2, 2, 1, 1].with(place, size)), RangeError);
      }
      assert.throws(() => image.coverage(points, size, 1), RangeError);
      assert.throws(() => image.coverage(points, 1, size), RangeError);
    }
    assert.throws(() => image.downscale(pixels, 2, 1, 1, 1), RangeError);
    assert.throws(() => image.downscale(pixels, 2, 2, 3, 1), RangeError);
    assert.throws(() => image.downscale(pixels, 2, 2, 1, 3), RangeError);
    assert.throws(() => image.coverage(points, 16384, 16384), RangeError);
    assert.throws(() => image.coverage(new Float64Array(5), 2, 2), RangeError);
    for (const bad of [NaN, Infinity, -Infinity, 2 ** 20 + 1]) assert.throws(() => image.coverage(points.with(3, bad), 2, 2), RangeError);
    // A transferred buffer leaves an empty view behind.
    const moved = new Uint8Array(16);
    structuredClone(moved.buffer, { transfer: [moved.buffer] });
    assert.throws(() => image.downscale(moved, 2, 2, 1, 1), RangeError);
    assert.deepEqual([...pixels], Array(16).fill(200));
  });
}

test('native and JavaScript agree on every byte for generated inputs', native, () => {
  const image = implementations.native, next = numbers(2026), pick = n => 1 + Math.floor(next() * n);
  for (let round = 0; round < 300; round++) {
    const width = pick(90), height = pick(70), offset = pick(9);
    // A view inside a larger buffer. The bytes around it must survive.
    const make = () => { const all = new Uint8Array(width * height * 4 + 32).fill(173); all.set(picture(width, height), offset); return all; };
    const a = make(), b = make(), length = width * height * 4;
    reference.premultiply(a.subarray(offset, offset + length));
    image.premultiply(b.subarray(offset, offset + length));
    assert.deepEqual(a, b);
    const size = [width, height, pick(width), pick(height)];
    assert.deepEqual(image.downscale(b.subarray(offset, offset + length), ...size), reference.downscale(a.subarray(offset, offset + length), ...size), size.join());
    // Self-crossing shapes reaching beyond the mask. Some coordinates are whole or half pixels.
    const points = Float64Array.from({ length: 2 * pick(40) + 2 }, (_, i) => {
      const value = (next() * 3 - 1) * (i % 2 ? height : width);
      return round % 3 ? value : Math.round(value * 2) / 2;
    });
    assert.deepEqual(image.coverage(points.subarray(2), width, height), reference.coverage(points.subarray(2), width, height));
  }
});

test('two workers and the main thread use separate environments of one library', native, async () => {
  const image = implementations.native, width = 200, height = 120;
  const expected = reference.downscale(reference.premultiply(picture(width, height)), width, height, 77, 41);
  const threads = [0, 1].map(() => new Worker(new URL('./image-worker.mjs', import.meta.url), { workerData: library }));
  try {
    await Promise.all(threads.map((thread, index) => new Promise((done, fail) => {
      let left = 20;
      thread.once('error', fail);
      thread.once('exit', () => fail(new Error('The worker stopped early')));
      thread.on('message', ({ id, result }) => {
        try {
          assert.equal(id, index);
          assert.deepEqual(result, expected);
          if (--left === 0) done(); else send();
        } catch (error) { fail(error); }
      });
      const send = () => {
        const pixels = picture(width, height);
        thread.postMessage({ id: index, pixels, width, height, targetWidth: 77, targetHeight: 41 }, [pixels.buffer]);
        assert.equal(pixels.length, 0, 'The sender gives up the buffer');
        // Work on the main thread at the same time.
        assert.deepEqual(image.downscale(image.premultiply(picture(width, height)), width, height, 77, 41), expected);
      };
      send();
    })));
  } finally {
    await Promise.all(threads.map(thread => thread.terminate()));
  }
  // The library still works here after both worker environments are gone.
  assert.equal(image.coverage(Float64Array.of(0, 0, 1, 0, 1, 1, 0, 1), 1, 1)[0], 255);
});

test('a missing library and a relative path stop with a clear message', () => {
  assert.throws(() => load(resolve('missing/image.node')), /Cannot load the image library: .*missing/);
  assert.throws(() => load('image.node'), /absolute library path/);
});
