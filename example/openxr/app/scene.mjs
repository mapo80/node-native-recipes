// A table with 200 boxes that go round it, and one box for each hand. In metres, y up; the eyes start at the origin and look along -z.
import { BOX, HAND, HANDS_AT, TIME_AT } from './shared.mjs';

const MOVING = 200;
const TABLE = { x: 0, y: -0.45, z: -0.9, width: 1.2, depth: 0.8, thick: 0.03 };
export const CAPACITY = MOVING + 3;

/** Three rows of a matrix: turned by a unit quaternion, sized, placed. */
function box(out, at, x, y, z, qx, qy, qz, qw, sx, sy, sz, r, g, b) {
  out[at] = (1 - 2 * (qy * qy + qz * qz)) * sx;
  out[at + 1] = 2 * (qx * qy - qz * qw) * sy;
  out[at + 2] = 2 * (qx * qz + qy * qw) * sz;
  out[at + 3] = x;
  out[at + 4] = 2 * (qx * qy + qz * qw) * sx;
  out[at + 5] = (1 - 2 * (qx * qx + qz * qz)) * sy;
  out[at + 6] = 2 * (qy * qz - qx * qw) * sz;
  out[at + 7] = y;
  out[at + 8] = 2 * (qx * qz - qy * qw) * sx;
  out[at + 9] = 2 * (qy * qz + qx * qw) * sy;
  out[at + 10] = (1 - 2 * (qx * qx + qy * qy)) * sz;
  out[at + 11] = z;
  out[at + 12] = r;
  out[at + 13] = g;
  out[at + 14] = b;
  out[at + 15] = 1;
  return at + BOX;
}

/** Writes the boxes for a question's moment and says how many. Nothing is allocated. */
export function scene(question, out) {
  const time = question[TIME_AT], { width, depth, thick } = TABLE, top = TABLE.y + thick / 2;
  let at = box(out, 0, TABLE.x, TABLE.y, TABLE.z, 0, 0, 0, 1, width, thick, depth, 0.32, 0.2, 0.12);
  for (let i = 0; i < MOVING; i++) {
    // Five lanes of an oval, each box at a place and with a speed of its own
    const lane = i % 5, turn = (i / MOVING) * Math.PI * 2 + time * (0.35 + 0.05 * lane), rx = width * (0.2 + 0.055 * lane), rz = depth * (0.2 + 0.055 * lane);
    const heading = Math.atan2(rx * Math.sin(turn), rz * Math.cos(turn)), size = 0.014 + 0.004 * ((i * 7) % 3), hue = i * 2.4;
    at = box(out, at, TABLE.x + rx * Math.cos(turn), top + size / 2, TABLE.z + rz * Math.sin(turn), 0, Math.sin(heading / 2), 0, Math.cos(heading / 2),
      size, size, size * 1.8, 0.5 + 0.45 * Math.sin(hue), 0.5 + 0.45 * Math.sin(hue + 2.1), 0.5 + 0.45 * Math.sin(hue + 4.2));
  }
  let count = MOVING + 1;
  for (let i = 0; i < 2; i++) {
    const h = HANDS_AT + i * HAND;
    if (question[h] === 0) continue;
    const pulled = question[h + 8];
    at = box(out, at, question[h + 1], question[h + 2], question[h + 3], question[h + 4], question[h + 5], question[h + 6], question[h + 7], 0.03, 0.03, 0.1, 0.9, 0.9 - 0.7 * pulled, 0.9 - 0.7 * pulled);
    count++;
  }
  return count;
}
