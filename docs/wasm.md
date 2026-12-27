# Turn a WebAssembly module into a native library · faster cold starts

[Overview](../README.md) · [Compile TypeScript](compile.md) · [Node.js boundaries](node.md) · [Mobile](mobile.md)

An npm package often brings a WebAssembly module built from Rust or C++. In a browser that is a good choice. In an app with an embedded Node.js it has two costs:

* **With a JIT**, V8 compiles the module again at every start. It begins with quick, slow code and improves it on helper threads. On a phone that can keep several cores busy while the user waits.
* **Without a JIT**, as in an iOS app, our Node.js build has no WebAssembly at all.

[`wasm2c`](https://github.com/WebAssembly/wabt/tree/main/wasm2c), a part of WABT, translates a module into C. You compile that C once for each target and load it as a Node-API add-on. The module stays the same, so its results should too.

The findings below come from a separate application, which lays out its interface with a 6 MB module written in Rust. Its source is not in this repository.

## When it fits

| Your situation | Choice |
|---|---|
| The module runs for a long time after startup | Measure first. Warm, both were about equal here |
| The first calls decide how long the user waits | Try it |
| The target forbids a JIT | You need this, an interpreter, or another native build of the library |
| The browser version | Keep the WebAssembly. It stays the reference for your tests |

## Watch the calls that cross

The first native version was slow. The module built its result by about 19,000 small calls into JavaScript for one page of 40 lines, and each call through Node-API costs more than the same call inside V8.

The second version answers those calls in C. The finished result crosses once, as bytes in the format that [`v8.deserialize`](https://nodejs.org/api/v8.html#serialization-api) reads.

| Mac, a page of 200 lines | First time | Warm |
|---|---:|---:|
| WebAssembly in V8 | 28 to 123 ms | 11 to 14 ms |
| Native, one call per value | 42 to 74 ms | 26 to 28 ms |
| Native, result crosses once | **18 to 21 ms** | 12 to 14 ms |

These ranges come from a busy machine. Let your build check that the Node.js you ship can read every kind of value you write, and stop if it cannot.

## What we measured on two phones

Three cold starts of each version by turns, from the title screen to an interactive scene:

| | WebAssembly | Native |
|---|---:|---:|
| Tablet, title visible | 2.00 s | **1.50 s** |
| Tablet, title to scene | 14.93 s | **13.29 s** |
| Tablet, V8 helper threads up to the scene, processor time | 22.5 s | **12.5 s** |
| Phone, title visible | 2.13 s | **1.55 s** |
| Phone, title to scene | 10.88 s | 10.49 s |
| Phone, V8 helper threads up to the scene, processor time | 18.2 s | **9.5 s** |

[Raw values](../evidence/wasm/cold-starts.csv). The tablet has a Mali-G51 and Android 10, the phone a Snapdragon 835 and Android 15. The phone's time to the scene varied from 8.5 to 11.7 s as it warmed up, so that small difference proves nothing. The APK grew by 6.8 MB.

## Prove that nothing changed

1. **Record real questions.** We kept every request that the application sent to the module while it went through 50 screens. All 1,122 gave the same results from both versions, compared as numbers and not as rounded text.
2. **Fill fresh memory** with `0x00` and then with `0xFF`, and run the requests in the opposite order. A read of memory that nobody wrote then shows.
3. **Use Address Sanitizer** on your C code and on the generated code.
4. **Make the test fail once.** Change one number by its last bit and check that it turns red.
5. **Look at the screens** on each device.

## Traps

* **Memory checks.** On systems with plenty of address space, `wasm2c` can reserve a large range and let the processor catch a read out of bounds. An iPhone gives an app fewer addresses. Keep an explicit check at each access there, so that a bad read ends in an error you can report.
* **Signal handlers.** V8 has its own. Do not install a second one for memory faults beside it.
* **Failures.** Decide what happens when the module traps. Here the page is lost, the log names it, and a new instance takes over with the same fonts.
* **Size.** The generated C was 75 MB. Create it during the build and delete it afterwards.
* **Licenses.** The module keeps its own license. WABT is under Apache 2.0. Ship the notices of both.
