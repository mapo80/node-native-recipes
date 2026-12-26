/** The same operations as core/image.cpp in plain JavaScript. Runs in Node.js and in a browser without a build. */
export const maxSide = 16384, maxPixels = 2 ** 24, maxPoints = 2 ** 20, maxCoordinate = 2 ** 20;

const side = n => Number.isInteger(n) && n >= 1 && n <= maxSide;

/** Multiply colour by alpha in place, rounded to the nearest integer. Returns the same array. */
export function premultiply(rgba) {
  if (!(rgba instanceof Uint8Array)) throw new TypeError('Expected a Uint8Array');
  if (rgba.length % 4 !== 0) throw new RangeError('Expected four bytes per pixel');
  for (let i = 0; i < rgba.length; i += 4) {
    const alpha = rgba[i + 3];
    rgba[i] = (rgba[i] * alpha + 127) / 255;
    rgba[i + 1] = (rgba[i + 1] * alpha + 127) / 255;
    rgba[i + 2] = (rgba[i + 2] * alpha + 127) / 255;
  }
  return rgba;
}

/** Average each target pixel over its exact source area. Returns a new Uint8Array. */
export function downscale(source, width, height, targetWidth, targetHeight) {
  if (!(source instanceof Uint8Array)) throw new TypeError('Expected a Uint8Array and four sizes');
  if (![width, height, targetWidth, targetHeight].every(side) || width * height > maxPixels) throw new RangeError('Invalid image size');
  if (source.length !== width * height * 4) throw new RangeError('Pixel data does not match the size');
  if (targetWidth > width || targetHeight > height) throw new RangeError('The target must not be larger than the source');
  const target = new Uint8Array(targetWidth * targetHeight * 4);
  const cells = targetWidth * 4;
  // Sums stay below 2 ** 36, so a double holds them exactly. Two arrays of one type also run faster than a mix.
  const row = new Float64Array(cells), sums = new Float64Array(cells), area = width * height, half = Math.floor(area / 2);
  let y = 0, bottom = targetHeight, out = 0;
  for (let ty = 0; ty < targetHeight; ty++) {
    sums.fill(0);
    const end = (ty + 1) * height;
    let from = ty * height;
    while (from < end) {
      const to = Math.min(bottom, end), weight = to - from;
      if (from === bottom - targetHeight) {
        let pixel = y * width * 4, left = 0, right = targetWidth;
        for (let tx = 0; tx < targetWidth; tx++) {
          const stop = (tx + 1) * width;
          let r = 0, g = 0, b = 0, a = 0;
          while (left < stop) {
            const next = right < stop ? right : stop, part = next - left;
            r += source[pixel] * part;
            g += source[pixel + 1] * part;
            b += source[pixel + 2] * part;
            a += source[pixel + 3] * part;
            left = next;
            if (next === right) { pixel += 4; right += targetWidth; }
          }
          const cell = tx * 4;
          row[cell] = r; row[cell + 1] = g; row[cell + 2] = b; row[cell + 3] = a;
        }
      }
      for (let i = 0; i < cells; i++) sums[i] += row[i] * weight;
      from = to;
      if (to === bottom) { y++; bottom += targetHeight; }
    }
    // Storing into a Uint8Array drops the fraction.
    for (let i = 0; i < cells; i++) target[out++] = (sums[i] + half) / area;
  }
  return target;
}

function addSpan(cells, start, left, right, rise, width) {
  if (left >= width) return;
  const span = right - left;
  if (right > width) {
    rise = rise * ((width - left) / span);
    right = width;
  }
  if (left < 0) {
    if (right <= 0) { cells[start] += rise; return; }
    const outside = rise * (-left / (right - left));
    cells[start] += outside;
    rise -= outside;
    left = 0;
  }
  const first = Math.floor(left);
  if (right <= first + 1) {
    const part = rise * (first + 1 - (left + right) / 2);
    cells[start + first] += part;
    cells[start + first + 1] += rise - part;
    return;
  }
  const slope = rise / (right - left);
  let before = 0, x = first;
  for (; x < right; x++) {
    const a = Math.max(left, x), b = Math.min(right, x + 1);
    const part = slope * ((a - left) + (b - a) * (x + 1 - (a + b) / 2));
    cells[start + x] += part - before;
    before = part;
  }
  cells[start + x] += rise - before;
}

/** Rasterize one closed polygon given as x, y pairs. Returns one coverage byte per pixel. */
export function coverage(points, width, height) {
  if (!(points instanceof Float64Array)) throw new TypeError('Expected a Float64Array and two sizes');
  if (!side(width) || !side(height) || width * height > maxPixels) throw new RangeError('Invalid mask size');
  if (points.length % 2 !== 0 || points.length / 2 > maxPoints) throw new RangeError('Invalid number of coordinates');
  for (let i = 0; i < points.length; i++) if (!(Math.abs(points[i]) <= maxCoordinate)) throw new RangeError('Invalid coordinate');
  const mask = new Uint8Array(width * height), stride = width + 1, cells = new Float64Array(stride * height);
  const count = points.length / 2;
  for (let i = 0; i < count; i++) {
    const j = i + 1 === count ? 0 : i + 1;
    let x0 = points[i * 2], y0 = points[i * 2 + 1], x1 = points[j * 2], y1 = points[j * 2 + 1], sign = 1;
    if (y0 === y1) continue;
    if (y0 > y1) { [x0, x1] = [x1, x0]; [y0, y1] = [y1, y0]; sign = -1; }
    const dx = x1 - x0, dy = y1 - y0;
    const top = Math.max(y0, 0), stop = Math.min(y1, height);
    for (let y = Math.floor(top); y < stop; y++) {
      const a = Math.max(top, y), b = Math.min(stop, y + 1);
      const xa = x0 + dx * ((a - y0) / dy), xb = x0 + dx * ((b - y0) / dy);
      addSpan(cells, y * stride, Math.min(xa, xb), Math.max(xa, xb), (b - a) * sign, width);
    }
  }
  for (let y = 0, out = 0; y < height; y++) {
    let sum = 0;
    for (let x = 0; x < width; x++) {
      sum += cells[y * stride + x];
      mask[out++] = Math.floor(Math.min(Math.abs(sum), 1) * 255 + 0.5);
    }
  }
  return mask;
}
