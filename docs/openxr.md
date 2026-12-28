# OpenXR on Android · Node.js draws for two eyes

[Overview](../README.md) · [Mobile](mobile.md) · [Graphics on phones](phone-graphics.md) · [Licenses](../NOTICE.md)

This example runs an OpenXR session in an Android app whose program is JavaScript in an embedded Node.js. **No headset was available.** It ran on a phone against a small stand-in runtime of ours, and in an emulator against [Monado](https://monado.freedesktop.org/), a real open source runtime. Nothing here was measured on a Meta Quest.

| If you want to know | Look here |
|---|---|
| Which thread may call what | [One thread owns everything](#one-thread-owns-everything) |
| Should JavaScript run in step with the frame, or one ahead? | [One frame ahead, with the pose taken late](#one-frame-ahead-with-the-pose-taken-late) |
| How to run it without a headset | [Three packages for a phone](#three-packages-for-a-phone) and [Monado in an emulator](#monado-in-an-emulator) |
| What a headset needs and does differently | [On a headset](#on-a-headset) |
| What went wrong | [What did not work](#what-did-not-work) |

![The example on the phone: a table with 200 boxes, once for each eye, over gray squares that stand for the room](../evidence/openxr/phone.png)

## One thread owns everything

An OpenXR session on OpenGL ES is tied to an EGL context, and a context to a thread. So [one C++ thread](../example/openxr/app/xr.cpp) owns both. It handles the session's events, waits for the frame, draws and submits. Node.js runs on a thread of its own and calls neither OpenXR nor OpenGL ES.

```mermaid
sequenceDiagram
    participant R as OpenXR runtime
    participant X as XR thread (EGL context and session)
    participant M as Shared memory
    participant J as Node.js thread
    X->>R: xrWaitFrame, xrBeginFrame
    R-->>X: When this frame will be seen
    X->>M: Take the boxes JavaScript made for this frame
    X->>M: Question for the next frame: its moment, both views, controllers, hands
    M->>J: next() returns
    X->>R: xrLocateViews, once more and as late as possible
    X->>X: Draw both eyes in one pass
    J->>M: Instance matrices, give()
    X->>R: xrEndFrame with the pose that was drawn
```

The memory is a few typed arrays that [JavaScript makes](../example/openxr/app/main.mjs) and the library keeps a pointer to. There are three slots, so that one side never writes what the other reads. The two calls `next()` and `give()` only pass a number and wake the other thread.

* **Both eyes in one pass.** The swapchain image has two layers. `GL_OVR_multiview2` draws each box once for both, and `GL_OVR_multiview_multisampled_render_to_texture` keeps four samples per pixel in the GPU's tile memory. The depth is an array too, and is dropped at the end of the pass.
* **Two fallbacks.** Without multiview everything is drawn twice. Without an image of two layers there is one image for each eye. The emulator needs both.
* **Extensions only if the runtime names them:** refresh rate, foveation, passthrough, hand tracking, performance level and thread roles.
* **See-through:** the `ALPHA_BLEND` mode if the runtime lists it, else `XR_FB_passthrough`, else opaque.

## One frame ahead, with the pose taken late

We compared three ways to hand over the scene, and gave JavaScript extra work of 0 to 20 ms per frame.

| Way | What happens in a frame |
|---|---|
| **Lockstep** | Locate the views, ask JavaScript, wait for its answer, draw |
| **Ahead** | Draw the answer that was asked for a frame ago, with views located just now. JavaScript works on the next frame meanwhile |
| **Ahead, early pose** | The same, with the views JavaScript was given. This is the control: what happens without a second `xrLocateViews` |

On the phone, 60 Hz, 1680 x 1760 for each eye, about 975 beats of the screen in each row:

| JavaScript | Way | Beats with a new picture | Pictures seen a beat late | Pose age at submission, p50 / p95 | Pose to light, p50 | Pose wrong by, p50 / p95 |
|---|---|---:|---:|---:|---:|---:|
| 0 ms | Lockstep | 974 of 974 | 0 | 2.2 / 3.1 ms | 47.2 ms | 0.51 / 0.73° |
| 0 ms | Ahead | 974 of 974 | 0 | 0.9 / 1.6 ms | 47.2 ms | 0.51 / 0.72° |
| 0 ms | Ahead, early pose | 974 of 974 | 0 | 17.4 / 18.2 ms | 63.6 ms | 0.91 / 1.28° |
| 8 ms | Lockstep | 951 of 974 | 21 | 8.9 / 9.2 ms | 47.2 ms | 0.51 / 0.73° |
| 8 ms | Ahead | 975 of 975 | 0 | 0.9 / 1.3 ms | 47.2 ms | 0.51 / 0.72° |
| 12 ms | Lockstep | 973 of 973 | **973** | 13.5 / 14.0 ms | 47.3 ms | 0.52 / 0.73° |
| 12 ms | Ahead | 975 of 975 | 0 | 0.5 / 1.9 ms | 47.4 ms | 0.52 / 0.73° |
| 15 ms | Lockstep | 969 of 973 | **969** | 15.6 / 16.9 ms | 47.0 ms | 0.48 / 0.72° |
| 15 ms | Ahead | 975 of 975 | 0 | 0.5 / 1.2 ms | 47.3 ms | 0.52 / 0.73° |
| 20 ms | Lockstep | **776 of 972** | **776** | 20.5 / 20.7 ms | 39.1 ms | 0.33 / 0.63° |
| 20 ms | Ahead | 894 of 975 | 1 | 1.3 / 2.0 ms | 42.8 ms | 0.41 / 0.69° |

Raw values: [frames](../evidence/openxr/phone-2.csv) and [what the screen showed](../evidence/openxr/phone-2-shown.csv). `node example/openxr/report.mjs evidence/openxr/phone-2.csv evidence/openxr/phone-2-shown.csv --join` prints all columns, and [a test](../test/openxr.test.mjs) compares this table with them.

**Use the second way.**

* **It leaves JavaScript the whole frame.** In lockstep, JavaScript, the drawing and the GPU must fit into one frame together. From 12 ms on, every picture reached the glass a beat late.
* **It survives a slow frame.** At 20 ms JavaScript cannot keep up. The XR thread then draws the last scene again with a new head pose: 245 of 975 frames. The boxes move less often, and the table still stays where it is when the head turns.
* **The second `xrLocateViews` is not optional.** Without it the pose is a frame older, and its error grew from 0.51 to 0.91° at the median.
* **It does not beat lockstep's pose.** Both locate the head just after `xrWaitFrame`, so both predict equally far. Working ahead costs one frame of delay in what JavaScript decides, for example its answer to a controller, and nothing in the view.

How to read the columns:

* "Pose to light" runs from locating the head to the moment promised for the light. It is long here because a phone's window has a queue. The promise comes from the stand-in runtime.
* "Pose wrong by" compares the pose that was drawn with where the head was at the promised moment, which the runtime knows afterwards. The head follows a script, 15° each way once a second, and is predicted at constant speed. A late picture is wrong by more than this column says. That is also why lockstep looks good at 20 ms.
* The extra work is a loop that ends after so many milliseconds. The scene itself took 0.2 to 0.6 ms.

The other values of the same run: the XR thread needed 0.5 to 1.8 ms of processor time per frame at the median, and the GPU 2.2 to 2.3 ms at the median and up to 5.9 at the 95th percentile. The GPU lowers its clock when it has little to do, so do not compare those between rows.

[The same series in the opposite order](../evidence/openxr/phone-1.csv) agreed: lockstep was late with every picture from 12 ms on, and the second way lost no beat up to 15 ms. In both runs lockstep lost about 20 of 974 beats at 8 ms, where it had time to spare. We do not know why. A [short third run](../evidence/openxr/phone-3.csv) agreed too.

**Look at the screen during a run, not only at its start.** An earlier series had to be thrown away. Another app had come to the front, and our window was gone when it left. The session went on drawing at 60 frames per second for nobody, and only a screenshot in the middle, all black, gave it away. The report now counts the pictures that never reached the screen. It must say 0.

## Three packages for a phone

You need [the Android tools](mobile.md#prepare-the-tools) with build tools 36.1.0 and platform 36, and `out/android` from `./build.sh android`.

```sh
./example/openxr.sh
adb -s SERIAL install .build/openxr/Broker.apk
adb -s SERIAL install .build/openxr/StandIn.apk
adb -s SERIAL install .build/openxr/Example.apk
adb -s SERIAL shell "am start -n org.example.xr/.Xr -e plan 'lockstep:8:10,ahead:8:10'"
adb -s SERIAL exec-out run-as org.example.xr cat files/frames.csv > frames.csv
adb -s SERIAL exec-out run-as org.example.xr cat files/shown.csv > shown.csv
node example/openxr/report.mjs frames.csv shown.csv
```

A plan is `way:extra milliseconds:seconds`, separated by commas, with an optional `@72` at the end for the refresh rate to ask for. The steps follow each other in one session.

* **[The example](../example/openxr/app)** uses the Khronos loader 1.1.65 from [its official release](https://github.com/KhronosGroup/OpenXR-SDK-Source/releases/tag/release-1.1.65). The script checks its SHA-256.
* **[The broker](../example/openxr/broker/Broker.java)** answers the loader's question which runtime is active. A headset has that built in. Khronos publishes the source of [its own broker](https://github.com/KhronosGroup/OpenXR-Android-Broker) without a package, so this one is ours: it names the first installed package that offers the runtime service. Install one runtime at a time.
* **[The stand-in runtime](../example/openxr/standin/runtime.cpp)** has the functions that this example and Khronos' `hello_xr` call. It is **not conformant** and checks next to nothing. Its frame loop is real: the screen's beat wakes the app, a picture is taken at the next beat if the GPU has finished it, and the system says when it was seen. It does not correct the lenses, and it does not turn a late picture to the newest head pose, which headsets do.

Remove all three afterwards. An app that looks for a runtime must name the broker under `<queries>` [in its manifest](../example/openxr/app/AndroidManifest.xml), or Android hides it.

**The control:** Khronos' unmodified `hello_xr-OpenGLES-release-1.1.65.apk` ran on the phone with the broker and the stand-in, and drew its cubes for both eyes.

## Monado in an emulator

A runtime that we wrote ourselves would accept our own mistakes. So the same example also ran on Monado 25.1.0 with its simulated head and controllers, in an API 35 emulator on a Mac.

![The example on Monado in the emulator, with the two simulated controllers](../evidence/openxr/emulator.png)

The session went through all its states and ended cleanly, and the pictures we looked at were right, with both controllers in them. This run found the fault with `shouldRender` described below. [Its times](../evidence/openxr/emulator.csv) say nothing about a device: the Mac was busy, and frames were lost in every way.

The emulator needs some help, for it has two OpenGL ES drivers and neither is enough:

| Driver | What is missing |
|---|---|
| The default one | OpenGL ES 3.1, which Monado's client library asks for |
| ANGLE, with `-feature GuestAngle` | Multiview, and `EGL_PROTECTED_CONTENT_EXT`, which Monado's client library mentions for every image |

With either driver there is no `AHardwareBuffer` of two layers. We used ANGLE and changed one place in Monado's client library, `libopenxr_monado.so`. [The patch](../example/openxr/emulator/monado-25.1.0.patch) also adds an include that the newer NDK needs. `hello_xr` wants OpenGL ES 3.2, and [its patch](../example/openxr/emulator/hello_xr-1.1.65.patch) lets it do with 3.0. With both patches it drew its cubes on Monado, before our example ran there.

The rest of the package is [Monado's official one](https://gitlab.freedesktop.org/monado/monado/-/releases/v25.1.0), signed again. These settings are gone after a restart of the emulator:

```sh
adb -s emulator-5590 shell setprop debug.xrt.SIMULATED_ENABLE true
adb -s emulator-5590 shell setprop debug.xrt.SIMULATED_LEFT wmr
adb -s emulator-5590 shell setprop debug.xrt.SIMULATED_RIGHT wmr
adb -s emulator-5590 shell setprop debug.xrt.IPC_IGNORE_VERSION true   # the library was built apart from the service
```

## On a headset

`.build/openxr/Headset.apk` is the same app with [a manifest for a Meta Quest 3 or 3S](../example/openxr/headset/AndroidManifest.xml): the immersive category, head tracking, the supported devices, optional passthrough and hand tracking, and target SDK 34. It follows [Meta's page on manifests](https://developers.meta.com/horizon/documentation/native/android/mobile-native-manifest/). It was packed and signed. **It has never run on a headset.** Do not install the broker or the stand-in there.

What will be different:

* **Less time.** A frame lasts 13.9 ms at 72 Hz and 11.1 ms at 90 Hz, against 16.4 on this phone. In lockstep, JavaScript, drawing and GPU share that.
* **The runtime turns late pictures** to the newest head pose. This hides much of what the last column shows for a distant scene, and less for a table within reach, because the head also moves sideways.
* **The runtime decides when `xrWaitFrame` returns.** The time from pose to light will be another one.
* **Paths that no run here has reached:** foveation, `XR_FB_passthrough`, performance levels, hand joints and the bindings of the Touch Plus controllers. They compile. On Monado the refresh rate and the thread roles were asked for, and we did not check their effect.

When you have a headset, first run `hello_xr`, then the plan above with `@72` and `@90`, and compare `skipped` and `held` with Meta's own count of stale frames.

## What did not work

* **Monado on the phone.** Google Play Protect blocked the official package on Android 15, because it was made for an older Android version. We did not switch the protection off. The same package with target SDK 33 was blocked as well, and we stopped there.
* **Waiting for the first frame to draw.** A runtime may answer `shouldRender = false` at first, and Monado does. Our first version then believed that JavaScript had been asked, and submitted a pose that nobody had filled in. Monado refused it with `XR_ERROR_POSE_INVALID`. The stand-in had accepted everything.
* **Ending the XR thread.** With Monado the app crashed when that thread ended, in `__cxa_thread_finalize`. Leaving the instance alive did not help, nor did releasing the EGL context. We did not find the cause. The thread now waits for the end of the process, and three runs of three were clean.
