/** Which functions of Math give the same bits in two engines: prints a digest of each over 200,000 inputs. */
const digest = (f: (x: number) => number, from: number, to: number): string => {
  const value = new Float64Array(1), words = new Uint32Array(value.buffer);
  let hash = 0x811c9dc5;
  for (let i = 0; i <= 200000; i++) {
    value[0] = f(from + ((to - from) * i) / 200000);
    hash = Math.imul(hash ^ (words[0] as number), 0x01000193);
    hash = Math.imul(hash ^ (words[1] as number), 0x01000193) >>> 0;
  }
  return hash.toString(16).padStart(8, '0');
};
console.log('sqrt', digest((x) => Math.sqrt(x), 0, 1000));
console.log('sin', digest((x) => Math.sin(x), -50, 50));
console.log('cos', digest((x) => Math.cos(x), -50, 50));
console.log('tan', digest((x) => Math.tan(x), -1.5, 1.5));
console.log('exp', digest((x) => Math.exp(x), -20, 20));
console.log('log', digest((x) => Math.log(x), 0.001, 1000));
console.log('log2', digest((x) => Math.log2(x), 0.001, 1000));
console.log('log10', digest((x) => Math.log10(x), 0.001, 1000));
console.log('pow', digest((x) => Math.pow(2, x), -20, 20));
console.log('hypot', digest((x) => Math.hypot(x, 1.5), -20, 20));
