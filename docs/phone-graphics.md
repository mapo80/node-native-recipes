# Graphics on phones · what physical devices showed

[Overview](../README.md) · [Mobile](mobile.md) · [iOS runtime settings](ios-runtime.md) · [Metal shaders](metal.md) · [Field notes](case-study.md)

This page is for an app that embeds Node.js and draws a 3D scene itself, without a web view. The findings come from a separate application that uses the three.js `WebGPURenderer`, on physical devices. Its source is not in this repository, so the figures here cannot be recomputed from it. The raw values are in [evidence/phone-graphics](../evidence/phone-graphics).

| Device | Graphics | System |
|---|---|---|
| iPhone X (2017) | Apple A11, WebGPU through Dawn on Metal | iOS 16.7 |
| Phone (2017) | Snapdragon 835, Adreno 540 | Android 15 |
| Tablet | Mali-G51 | Android 10 |

| If you see this | Look here |
|---|---|
| iOS: the CPU and the GPU both have time to spare, and frames still take two refreshes | [Keep the window's layer framebufferOnly](#ios-keep-the-windows-layer-framebufferonly) |
| iOS: a hot phone falls to exactly 40 frames per second and stays there | [Break the drawable lock](#break-the-drawable-lock) |
| The interface over your 3D scene costs as much as the scene | [Do not blend empty layers](#do-not-blend-empty-layers) |
| Android: WebGPU over Vulkan is slow on older hardware | [Try the system's OpenGL ES](#android-try-the-systems-opengl-es) |
| Android: the GPU hangs, or a simple 2D pass takes hundreds of milliseconds | [Avoid storage buffers](#android-avoid-storage-buffers-in-a-2d-pass) |
| Android on a Mali: a part of a shader that hardly ever runs costs a lot | [Keep the program under 32 registers](#android-keep-a-mali-program-under-32-registers) |
| Android: single frames stand for about 20 ms when new text appears | [Upload through a small texture](#android-upload-through-a-small-texture) |
| Android: single frames of about 100 ms, and collections in the log | [Let V8's old space grow](#android-let-v8s-old-space-grow) |
| Android: the JavaScript thread spends its time inside GL calls | [Play the calls on a second thread](#android-play-gl-calls-on-a-second-thread) |
| A shader links on one phone and not on another | [Count one vertex attribute less](#android-count-one-vertex-attribute-less) |
| Android: two eyes in one pass draw nothing on an Adreno, with no GL error | [Keep both depth layers attached](#android-two-eyes-in-one-pass-keep-both-depth-layers-attached) |

## iOS: keep the window's layer framebufferOnly

A `CAMetalLayer` hands out the textures that go on the screen. Its [`framebufferOnly`](https://developer.apple.com/documentation/quartzcore/cametallayer/framebufferonly) property says that they are only drawn into. The default is on.

Dawn turns it off as soon as the surface asks for any other usage. [Its Metal swap chain](https://github.com/google/dawn/blob/main/src/dawn/native/metal/SwapChainMTL.mm) sets the property to `GetUsage() == wgpu::TextureUsage::RenderAttachment`. So one extra right, asked for in case of a screenshot, changes how the system handles every frame.

```js
// Slow on our iPhone X: Dawn sets framebufferOnly to false
context.configure({ device, format, usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC });

// Fast: draw only. This is also the default
context.configure({ device, format, usage: GPUTextureUsage.RENDER_ATTACHMENT });
```

We switched one setting at a time within one session. The last row is the fast setting measured a second time, as a control.

| Setting | Frames per second | Frames a refresh late | Start of frame to screen |
|---|---:|---:|---:|
| `framebufferOnly` on, 3 drawables | **60.0** | 0% | 33.0 ms |
| Drawable taken late in the frame | 59.0 | 0% | 48.8 ms |
| `framebufferOnly` off | 43.7 | 34% | 44.3 ms |
| 2 drawables instead of 3 | 23.3 | 100% | 42.6 ms |
| `framebufferOnly` on, 3 drawables | **60.0** | 0% | 33.0 ms |

[Raw values](../evidence/phone-graphics/ios-window-layer.csv)

With the property off, a late frame waited 22.5 ms for its drawable instead of 4.5. We infer that iOS returned the textures later. We have not looked inside the system.

* **Draw the last pass straight into the window.** Then nothing has to be copied from it.
* **For a screenshot,** draw that one frame into a texture of your own.
* **Keep three drawables.** With two, the CPU and the GPU could no longer overlap.

### Break the drawable lock

The layer has three drawables. If you take the next one before the work of a frame begins, you hold it through the CPU work, the GPU work and the display. That is the quickest way to the screen while every frame is in time. When one frame is late, all three can be in use at once. The app then falls into a rhythm of two frames in three refreshes, exactly 40 frames per second at 60 Hz, although the CPU and the GPU would each fit. It stays there until something breaks the rhythm.

We switched between the two ways every 5 seconds within one session, at 41 °C:

| Drawable taken | Frames per second | Frames a refresh late | Start of frame to screen, cool phone |
|---|---:|---:|---:|
| Before the work | 52.4 and 51.6 | 15 and 16% | 33 to 35 ms |
| Just before the window's pass | 58.0 | 3% | 46.9 ms |

[Raw values](../evidence/phone-graphics/ios-drawable-lock.csv). On a phone at 40 °C or less both ways held 59.5 to 59.9.

So use both. Take the drawable early while frames are in time. When the wait for it lasts most of a refresh for about a quarter of a second, take it late for a few seconds, then try early again. Frames that your app leaves out on purpose, for example during loading, must not count as late.

### Do not judge by GPU milliseconds alone

The phone raises its GPU clock when there is more to do. We added a constant pass that takes 1.9 ms by itself. The total rose by only 0.3 ms, and the scene's own pass became faster with the same content, from 7.8 to 6.9 ms. So a saving in GPU work may not show up in milliseconds per frame. Count the frames that miss their refresh. To compare the amount of work, add the same constant pass to both versions and divide by its time.

### Repeat the run while the phone is hot

The same build then played three whole sessions, three seconds apart.

| Session | Battery temperature | Frames per second | Interval p95 | Frames a refresh late |
|---|---:|---:|---:|---:|
| 1 | 37.1 to 38.9 °C | 59.3 | 16.9 ms | 1.4% |
| 2 | 39 to 40.2 °C | 44.8 | 50.0 ms | 26% |
| 3 | 40.3 to 41.0 °C | 35.3 | 50.0 ms | 65% |

[Raw values](../evidence/phone-graphics/ios-heat.csv). The app limits itself to 30 frames per second when it falls behind, which is part of the drop in sessions 2 and 3.

The main thread needed 8.1 ms for a median frame in the first session and 12.0 ms when hot, for the same content. These sessions came before the change described in [the drawable lock](#break-the-drawable-lock). **This application does not hold 60 on a hot iPhone X yet.** One cool run would have hidden that.

## Do not blend empty layers

An interface group with an opacity is usually drawn into a texture of its own and then blended over the scene. In this application such a group holds a few items at the edges, but its texture is as large as the window. Blending all of it means reading and writing every pixel a second time, nearly all of them for nothing. Items with zero opacity were drawn as well.

Two changes, with the same pixels as before:

* **Blend a layer only where something is on it.** Divide the window into squares of 64 pixels, mark those that an item can reach, join them into a few rectangles, and draw the layer once per rectangle with a scissor or clipped quads. Here they cover 12 to 15% of the window.
* **Give invisible items no size** in the vertex shader. Keep the ones that are fading in.

| Device | What was measured | Before | After | Interface off |
|---|---|---:|---:|---:|
| Phone, Adreno 540 | GPU time per frame | 16.5 to 18.5 ms | 12.2 ms | 11.9 ms |
| Tablet, Mali-G51 | Median frame interval | 47.3 ms | 42.3 ms | 39.5 ms |
| iPhone X | GPU work, relative | 100% | 57% | not measured |

Each row was measured by turns within one session. For the iPhone we divided the GPU time by that of a constant pass, because its clock changes with the load. The same setting measured twice differed by 0.5%.

[Raw values](../evidence/phone-graphics/empty-layers.csv)

A browser does this for you when it composites a page. A renderer of your own has to do it itself.

## Android: try the system's OpenGL ES

Dawn over Vulkan is one way to run WebGPU in an app. The three.js renderer also has a WebGL 2 backend, and Android has OpenGL ES 3.0 on every device this app targets. A small Node-API add-on can create the EGL context and offer the WebGL 2 calls that the renderer uses. Then the APK does not need Dawn.

We compared the two packages by turns, in whole sessions with the same content.

| Device | WebGPU over Vulkan | OpenGL ES 3.0 | Sessions |
|---|---:|---:|---:|
| Tablet, Mali-G51 | 7.9 to 8.0 fps | 17.3 to 17.6 fps | 4 and 4 |
| Phone, Adreno 540 | 24.7 and 25.0 fps | 37.6 and 37.7 fps | 2 and 2 |

[Raw values](../evidence/phone-graphics/android-backend.csv). On the tablet the simulation ran at half speed with Vulkan and in real time with OpenGL ES. The APK went from 124.4 to 112.6 MB.

The two packages also differ in how the final image reaches the window: the new one draws everything in one pass. So this compares two complete ways of drawing and does not isolate the driver. Newer hardware may give another answer. On iOS the application stays on Metal.

Two things a browser does for you and an add-on must do itself:

* **Losing the context.** After `webglcontextlost`, a browser ignores further calls on the old context. If your calls go to whichever context is current, late cleanup from the old renderer reaches the new one. Give each context a flag and drop its calls once it is lost.
* **Leaving during startup.** The user can leave before the first frame. Test that the surface may vanish and come back at every stage.

## Android: avoid storage buffers in a 2D pass

The application drew its menus in one instanced pass and read each shape from a storage buffer. On the Adreno 540 the kernel log reported GPU hangs (`adreno_hang_int_callback`), and a frame took 340 ms. With the draws of that pass left out, none of 4 launches had a hang.

The same shapes now arrive as **instanced vertex attributes**, and clips, gradients and movements come from **textures**.

| Device | Storage buffers | Attributes and textures |
|---|---:|---:|
| Phone, Adreno 540 | 340 ms per frame, hangs in 18 of 20 launches | 36 ms per frame, no hang in 28 launches |
| Tablet, Mali-G51 | 266 ms per frame | 157 ms per frame |

These measurements used Dawn over Vulkan, before the change of backend above. We do not know which part of the driver is at fault. With Dawn's bounds checks for these buffers off, none of 3 launches had a hang and the pass stayed slow.

## Android: count one vertex attribute less

OpenGL ES 3.0 promises at least 16 vertex attributes. An emulator with exactly 16 refused to link a program that used all of them together with `gl_VertexID`. With 15 it linked. If you read `gl_VertexID` or `gl_InstanceID`, leave one free and test on a device that offers the minimum.

## Android: keep a Mali program under 32 registers

A Mali-G51 has two modes for a shader program. If the program holds 32 registers or fewer at once, the GPU runs twice as many pixels side by side. The compiler picks the mode for the whole program, and it counts branches that are never taken.

The scenery shader here read a soft shadow with five samples while it was already holding the normal, the view direction and the color. That pushed it into the slow mode. The sign to look for: leaving out a part that hardly ever runs saves far more than it can cost. The shadow covered one pixel in a hundred, and leaving it out saved 8.9 of 40 ms.

What helped, with as much arithmetic as before:

* Compute first what depends only on the pixel's position, such as shadow and distance fog. Keep one number of each. Only then load normals and colors.
* Put work that only some surfaces need behind the choice for that surface, together with its inputs.

Whole sessions on the tablet, in the order with, without, without, with:

| | With | Without | Without | With |
|---|---:|---:|---:|---:|
| Frames per second | 27.0 | 22.0 | 22.1 | 25.9 |
| Frames over 50 ms, of some 2,000 | 242 | 647 | 657 | 325 |

[Raw values](../evidence/phone-graphics/android-registers.csv). Five of six fixed moments gave the same bytes on the tablet. In the sixth, 173 of 2.3 million pixels differed, because the compiler rounded the position of a vertex differently. The Adreno phone ran at 59 to 60 with and without the change, and had fewer late frames with it.

You can count without a device. Mesa's free [Panfrost](https://docs.mesa3d.org/drivers/panfrost.html) driver contains a Bifrost compiler that prints the number of threads for a GLSL program. It is not the driver on the device, so use it for the mode and for a ranking, not for milliseconds. Half-precision colors, flat varyings and half-precision samplers brought nothing worth their price here.

## Android: upload through a small texture

New glyphs were written with `texSubImage2D` straight into a large texture, 3072 x 4096, that earlier frames were still reading. On the Adreno phone the driver then held the graphics thread for a median of 23 ms.

We switched between three ways every three seconds within one session:

| Way | Uploads that stood |
|---|---:|
| Straight into the large texture | 42 in 1,419 frames |
| Through a pixel buffer | 46 in 1,456 frames |
| Into a small texture, then copied into place by the GPU | **0 in 1,467 frames** |

[Raw values](../evidence/phone-graphics/android-uploads.csv). Attach the small texture to a framebuffer and copy with [`copyTexSubImage2D`](https://registry.khronos.org/OpenGL-Refpages/es3.0/html/glCopyTexSubImage2D.xhtml).

**Do not write into a small texture again.** Our first version used six of them in turn. It was right on the Adreno and drew garbled text on the Mali-G51: the driver wrote the new content while the GPU still had to copy the old. We compared several ways on the tablet, one session each, and read the large texture back only seconds later:

| Way of writing | Wrong pixels of about 7 million |
|---|---:|
| Six small textures in turn | 1,344,564 |
| The same, with `flush` after each | 964,255 |
| The same, with `finish` after each | 0 |
| New storage each time with `texImage2D` | 0 |
| A new texture for each upload | 0 |
| Straight into the large texture | 0 |

[Raw values](../evidence/phone-graphics/mali-upload-ways.csv)

We now make one texture for everything that a page brings, write it once, copy from it, and let it go when the next page comes. On the phone none of 1,045 uploads then held the thread, and no pixel was wrong on either device.

Our first check had missed the fault. It read every upload back at once and found no wrong byte, because reading back forces the driver to finish its work in order. **Read back late, and look at the real screen** on every GPU family you support.

## Android: let V8's old space grow

By default V8 let the old space of this program grow by about a tenth before it collected all of it. The program filled it with 0.4 MB per second. Each of two sessions on the Adreno phone had two full collections, of 97, 99, 103 and 23 ms, on the JavaScript thread.

```sh
node --heap-growing-percent=100 main.mjs
```

With this flag the three sessions we then ran back to back on the tablet had no full collection while the user was playing. They happened during loading instead. The heap on the phone grew from 59 to 90 MB, and the peak of the whole program from 553 to 586 MB. This is an internal V8 flag: check it again with every Node.js upgrade.

## Android: play GL calls on a second thread

A driver can spend long inside each GL call. If those calls run on the JavaScript thread, your program waits. The alternative is to write the calls into a ring buffer and let a native thread, which owns the EGL context, play them.

| Device | JavaScript thread | Second thread | Runs |
|---|---:|---:|---:|
| Phone, Adreno 540 | 37.4 and 40.7 fps | 47.0 and 44.6 fps | 2 and 2 |
| Tablet, Mali-G51 | 19.4 and 19.2 fps | 19.4 and 19.0 fps | 2 and 2 |

[Raw values](../evidence/phone-graphics/android-gl-thread.csv). Runs of about 46 s, in the order second, JavaScript, JavaScript, second.

In this first version it helped the phone and **not the tablet**. There the slowest frames became slower: the 95th percentile rose from about 70 to 96 ms. After changes to how the thread starts, whole sessions on the tablet gave 22.4 and 21.4 fps with the thread, against 20.3 and 20.4 without it. The tablet is limited by its GPU, and a thread does not make a GPU faster. This part is recent and has had less testing than the rest of this page.

* Calls that return a value must wait for the ring to empty. Cache limits, uniform locations and similar answers at startup, and avoid `getError` in a frame.
* Copy typed arrays into the ring. JavaScript may change them before they are played.
* Limit how many frames may be queued. A long queue looks smooth and reacts late.

## Android: two eyes in one pass, keep both depth layers attached

A headset wants the scene twice. With `GL_OVR_multiview2` one draw reaches both layers of a texture array. three.js 0.187 supports this in the WebGL 2 backend of its `WebGPURenderer`: a render target with `multiview: true` and an `ArrayCamera` whose `isMultiViewCamera` is set. We drew the application's own scene that way into a target of two layers of 1680 x 1760, outside WebXR.

| Device | What was seen |
|---|---|
| Tablet, Mali-G51 | Both eyes right |
| Phone, Adreno 540 | An empty picture. `glGetError` stayed at 0 after every draw. **The app reported 52 frames per second** |

The recorded calls showed the reason. At the start of a pass the backend attaches both layers of the depth with `framebufferTextureMultisampleMultiviewOVR`. Then it calls `framebufferTextureLayer` on the depth attachment with layer 0, because `_isRenderCameraDepthArray` is true for any array camera. That path is meant for cameras drawn one after the other. Color then has two views and depth one, and the [extension](https://registry.khronos.org/OpenGL/extensions/OVR/OVR_multiview.txt) calls such a framebuffer incomplete. The Mali driver drew all the same.

```js
// After renderer.init(), on the WebGL 2 backend
const { backend } = renderer, own = backend._isRenderCameraDepthArray;
backend._isRenderCameraDepthArray = (context) => (context.camera?.isMultiViewCamera ? false : own.call(backend, context));
```

With this the Adreno drew both eyes. The development branch, 0.188, had the same condition on 28 December 2026. `_isRenderCameraDepthArray` is a private name, so look for it again after an update.

* **Check the picture, not the counter.** We measured an empty frame for a while and liked the result. The size of the PNG gave it away: 19 KB instead of more than 200.
* **Ask `glCheckFramebufferStatus`** once after the first pass. `glGetError` did not help here. We did not make this check at the time, so the incomplete status is our reading of the calls and the specification.
* **Look for a second shadow map.** three.js updates it once per frame and camera object. If you draw it before the scene with one camera and the scene with another, it is drawn again in the middle of the scene's pass.
* **Not tried on a headset.** Headsets of today have GPUs of the Adreno family, but newer ones.

## Compare two versions fairly

1. **Go by turns:** new, old, old, new. Better still, switch within one session. A phone that gets warmer favors whatever ran first.
2. **Run the same version twice** and compare it with itself. A difference smaller than that one means nothing.
3. **Play whole sessions**, with sound and with your own frame limiter on. Without the limiter you measure the device, not what a user gets.
4. **Report the 95th and 99th percentile** beside the average, and the temperature beside both.
5. **Look at the real screen.** An app can report good frames while its window is hidden.
