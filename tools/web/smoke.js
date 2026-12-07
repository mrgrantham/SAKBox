// SAKBox web smoke test: load a built web target in a real (headless) browser
// over HTTP + COOP/COEP and assert a frame actually drew -- the main loop
// advanced and a non-zero pixel landed on the WebGL 2 canvas. Then two driven
// ends: a keydown on the page drives a button into the scene and web_pad_active
// (read back each frame) goes to 1; a file the app saved to its own folder
// (Emscripten's MEMFS) reads back unchanged and web_storage_roundtrip is 1 --
// the cheapest un-stub, the storage padd running on the web; and a synthetic
// MIDI message the bridge (midi_input's webMidiEvent) decodes and counts, so
// web_midi_received is 1 -- the web-hostile MidiInputPadd (RtMidi on the
// desktops) running on the web through its onmidimessage bridge, not a stub; and
// the web-hostile audio device (miniaudio's ma_device, a blocking sound-device
// call on the desktops) runs on the web through the header-only OfflineOutput the
// PlatformAudioOutput seam selects, driven off the page's main loop -- so the
// audio core the padd is built on mixes -- and web_audio_frames is > 0, the audio
// padd, not a stub, on the web. Then the web's keyboard: a keydown on the page
// drives a key the web's Display reads back -- web_keyboard, the input the
// desktops read from GLFW, here from the DOM; and the web's OWN input, the
// on-screen keyboard (a touch screen's QWERTY the desktops never had): main()
// types "Jo" on it and finishes -- web_onscreen=1 and web_onscreen_text="Jo",
// the padd, not a stub, on the web.
//
// Playwright + the bundled headless Chromium (the same stack the deliverable's
// smoke test uses). Run it against a folder holding the target's web.js +
// web.wasm + launcher.html, served over HTTP (never file://): COOP/COEP are
// mandatory for the full build's proxy path (its SharedArrayBuffer); this
// main-thread proof doesn't need them, but the server sets them anyway so one
// harness covers both.
//
//   node smoke.js <page-url>
//
// Defaults to http://127.0.0.1:8000/launcher.html. Exits 0 when a frame drew,
// 1 otherwise, 2 on a driver error.
const { chromium } = require('playwright');

const url = process.argv[2] || 'http://127.0.0.1:8000/launcher.html';

(async () => {
  const logs = [];
  // Headless Chromium needs a software GL (SwiftShader) to get a WebGL 2
  // context with no GPU; these are the flags that make it work. The binary
  // comes from SAKBOX_CHROME (the Bazel action pins the machine's headless
  // shell); with it unset, Playwright launches its bundled Chromium.
  const launchOpts = {
    headless: true,
    args: [
      '--use-gl=angle',
      '--use-angle=swiftshader',
      '--enable-unsafe-swiftshader',
      '--enable-webgl',
      '--ignore-gpu-blocklist',
    ],
  };
  if (process.env.SAKBOX_CHROME) {
    launchOpts.executablePath = process.env.SAKBOX_CHROME;
  }
  const browser = await chromium.launch(launchOpts);
  const page = await browser.newPage();
  page.on('console', (m) => logs.push(`[console] ${m.text()}`));
  page.on('pageerror', (e) => logs.push(`[pageerror] ${e.message}`));

  await page.goto(url, { waitUntil: 'load' });

  // Poll: the module inits asynchronously (WebAssembly.instantiate), and the
  // main loop then runs off requestAnimationFrame. Wait for both the C exports
  // to exist and for a frame to have advanced with a pixel that landed.
  let result = null;
  for (let i = 0; i < 80; i++) {
    result = await page.evaluate(() => {
      // The C exports are C-linkage, so they arrive as Module._web_frame_count
      // / Module._web_pixel_nonzero (a C++ name would be mangled, __Z15...).
      // They exist before the WebAssembly is ready (launcher.html's
      // runtimeReady), and a debug build stops on a call made then.
      if (typeof Module === 'undefined' || !Module.runtimeReady ||
          typeof Module._web_frame_count !== 'function' ||
          typeof Module._web_pixel_nonzero !== 'function') {
        return { ready: false };
      }
      return {
        ready: true,
        frames: Module._web_frame_count(),
        pixel: Module._web_pixel_nonzero(),
        storage: typeof Module._web_storage_roundtrip === 'function'
          ? Module._web_storage_roundtrip()
          : 0,
        audio: typeof Module._web_audio_frames === 'function'
          ? Module._web_audio_frames()
          : 0,
        onscreen: typeof Module._web_onscreen === 'function'
          ? Module._web_onscreen()
          : 0,
        // The on-screen keyboard's text, read byte by byte. Emscripten's build
        // restricts its exported runtime methods (UTF8ToString / HEAPU8 are not
        // attached to Module), but its integer-returning C exports are not, so
        // this polls web_onscreen_byte (0 at the end) and decodes the bytes
        // itself -- the test owns its own decoding, the build stays minimal.
        onscreenText: (typeof Module._web_onscreen_byte === 'function')
          ? (() => {
              let i = 0, bytes = [];
              while (Module._web_onscreen_byte(i) !== 0)
                bytes.push(Module._web_onscreen_byte(i++));
              return new TextDecoder('utf-8').decode(Uint8Array.of(...bytes));
            })()
          : '',
        // The web's UI (item 9): a window rendered over the scene through the
        // ImGui-without-GLFW backend (:ui_web). web_ui_frames counts the frames
        // it drew; web_ui_vertices is the last frame's vertex count -- a window
        // that laid out produced > 0.
        ui: typeof Module._web_ui_frames === 'function'
          ? Module._web_ui_frames()
          : 0,
        uiVertices: typeof Module._web_ui_vertices === 'function'
          ? Module._web_ui_vertices()
          : 0,
      };
    });
    // The UI (item 9) renders a window from frame 2: the font atlas is built on
    // the first Render(), so frame 1 draws 0 vertices. Wait until a window has
    // actually laid out, so the proof is deterministic rather than frame-flaky.
    if (result && result.ready && result.frames > 0 && result.pixel === 1 && result.storage === 1
        && result.audio > 0 && result.ui > 0 && result.uiVertices > 0)
      break;
    await new Promise((r) => setTimeout(r, 200));
  }

  console.log('result:', JSON.stringify(result));
  for (const l of logs.slice(-10)) console.log('  ' + l);

  const framesOk = result && result.ready && result.frames > 0 && result.pixel === 1;

  // The driven end: a DOM input reaches the scene. Dispatch a keydown on the page
  // (a D-pad button, 'w' -> Up), and assert the renderer read it back --
  // web_pad_active goes from 0 to 1 on a later frame. This proves the chain
  //   page keydown -> Module._webSetButton -> snapshot -> readPlatformPad() -> overlay
  // that the input the page drove is observable, not just that frames draw.
  let padActive = 0;
  if (framesOk) {
    await page.keyboard.down('w');
    for (let i = 0; i < 40; i++) {
      padActive = await page.evaluate(() =>
        (typeof Module !== 'undefined' && typeof Module._web_pad_active === 'function')
          ? Module._web_pad_active()
          : 0);
      if (padActive === 1) break;
      await new Promise((r) => setTimeout(r, 200));
    }
    await page.keyboard.up('w');
  }

  // The web's keyboard (item 8a): a keydown on the page drives a key into the
  // scene. The page's keydown handler writes the held state into the input's
  // snapshot (Module._webSetKey, the un-stub), and each frame the web's Display
  // reads it back (the input's WebSnapshot) -- so web_keyboard goes from 0 to 1.
  // This is the keyboard the desktops read from GLFW, here read from the DOM.
  // A 'z' is used: a letter that drives only the keyboard (no pad button), so
  // this proves the keyboard, not the pad, reached the scene.
  let keyboardActive = 0;
  if (framesOk) {
    await page.keyboard.down('z');
    for (let i = 0; i < 40; i++) {
      keyboardActive = await page.evaluate(() =>
        (typeof Module !== 'undefined' && typeof Module._web_keyboard === 'function')
          ? Module._web_keyboard()
          : 0);
      if (keyboardActive === 1) break;
      await new Promise((r) => setTimeout(r, 200));
    }
    await page.keyboard.up('z');
  }

  // A key held for many frames is one press: the display's keyPressed() sees
  // X once (web_x_presses), as on the desktop.
  let xPresses = -1;
  if (framesOk) {
    await page.keyboard.down('x');
    await new Promise((r) => setTimeout(r, 500));
    await page.keyboard.up('x');
    await new Promise((r) => setTimeout(r, 300));
    xPresses = await page.evaluate(() => Module._web_x_presses());
  }

  // A click reaches ImGui: press and release the mouse on the window's button
  // (where the demo reports it is), a few frames apart, and its count goes up.
  let uiClicks = 0;
  if (framesOk) {
    const button = await page.evaluate(() => {
      const canvas = Module.canvas, r = canvas.getBoundingClientRect();
      return { x: r.left + canvas.clientLeft + Module._web_ui_button_x(),
               y: r.top + canvas.clientTop + Module._web_ui_button_y() };
    });
    await page.mouse.move(button.x, button.y);
    await new Promise((r) => setTimeout(r, 300));
    await page.mouse.down();
    await new Promise((r) => setTimeout(r, 300));
    await page.mouse.up();
    for (let i = 0; i < 20 && uiClicks === 0; i++) {
      await new Promise((r) => setTimeout(r, 100));
      uiClicks = await page.evaluate(() => Module._web_ui_clicks());
    }
  }

  // The web's MIDI in: a synthetic channel message the bridge (midi_input/src/
  // MidiInputWeb.cpp's webMidiEvent, reached by name like the input's
  // webSetButton) decodes to a MidiEvent and counts. Feed a 3-byte note-on
  // (middle C: 0x90 status + 0x40 key + 0x40 velocity) and read it back -- the
  // count is a synchronous static the bridge increments in the same call, so one
  // read shows it. This proves the web-hostile MidiInputPadd (RtMidi on the
  // desktops) runs on the web through its onmidimessage bridge, not a stub.
  const midiReceived = await page.evaluate(() => {
    if (typeof Module === 'undefined' || typeof Module._webMidiEvent !== 'function' ||
        typeof Module._web_midi_received !== 'function') {
      return 0;
    }
    Module._webMidiEvent(0x90, 0x40, 0x40);
    return Module._web_midi_received();
  });

  const ok = framesOk && padActive === 1 && result.storage === 1 &&
             result.audio > 0 && midiReceived === 1 && keyboardActive === 1 &&
             result.onscreen === 1 && result.onscreenText === 'Jo' &&
             result.ui > 0 && result.uiVertices > 0 && xPresses === 1 && uiClicks === 1;
  console.log(`key presses seen: ${xPresses} (want 1); ImGui button clicks: ${uiClicks} (want 1)`);
  console.log(ok
    ? `WEB SMOKE: OK (${result.frames} frames, a pixel landed, a keydown drove a button into the scene -- web_pad_active=1; storage round-tripped -- web_storage_roundtrip=1; a MIDI note-on reached the bridge -- web_midi_received=1; the audio engine mixed ${result.audio} frames -- web_audio_frames>0; a keydown drove a key the web read back -- web_keyboard=1; the web's own on-screen keyboard typed "Jo" and finished -- web_onscreen=1, web_onscreen_text="Jo"; the web's UI rendered a window over the scene -- web_ui_frames>0, web_ui_vertices>0)`
    : 'WEB SMOKE: FAIL');
  await browser.close();
  process.exit(ok ? 0 : 1);
})().catch((e) => {
  console.error('web smoke threw:', e.message);
  process.exit(2);
});
