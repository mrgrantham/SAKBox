// SAKBox web smoke test: loads the web demo in a headless browser (served over
// HTTP with COOP/COEP; never file://) and checks, through the demo's C exports:
// frames draw and a pixel lands; a file round-trips; audio mixes; the
// on-screen keyboard types "Jo"; ImGui draws a window, and a click on its
// button reaches it; a key held is pressed once; a keydown reaches the pad and
// the keyboard; a MIDI device plugged in after the start is found, and its
// message goes out on the bus; and the build has threads, or hasn't, as
// expected: SAKBOX_WEB_THREADS=1 for --config=proxy (.bazelrc sets it), unset
// or 0 for --config=web.
//
//   node smoke.js <page-url>
//
// Defaults to http://127.0.0.1:8000/launcher.html. Exits 0 when every check
// passed, 1 otherwise, 2 on a driver error.
const { chromium } = require('playwright');

const url = process.argv[2] || 'http://127.0.0.1:8000/launcher.html';
const wantThreads = process.env.SAKBOX_WEB_THREADS === '1' ? 1 : 0;

(async () => {
  const logs = [];
  // A software GL (SwiftShader), for a WebGL 2 context with no GPU. The
  // browser is SAKBOX_CHROME's, or Playwright's own.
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

  // A Web MIDI with no devices, which the test plugs one into later
  // (window.plugInMidi; its input is window.smokeMidiInput), before the
  // page's scripts ask for it
  await page.addInitScript(() => {
    const access = { inputs: new Map(), onstatechange: null };
    navigator.requestMIDIAccess = () => Promise.resolve(access);
    window.plugInMidi = () => {
      const input = { id: 'smoke', name: 'Smoke keyboard', state: 'connected', onmidimessage: null };
      access.inputs.set(input.id, input);
      window.smokeMidiInput = input;
      if (access.onstatechange) access.onstatechange({ port: input });
    };
  });

  await page.goto(url, { waitUntil: 'load' });

  // Wait for the module to be ready and the first frames to have drawn
  let result = null;
  for (let i = 0; i < 80; i++) {
    result = await page.evaluate(() => {
      // (The exports exist before the module is ready, and a debug build
      // stops on a call made then: launcher.html's runtimeReady)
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
        // (a byte at a time: the build exports neither UTF8ToString nor the heap)
        onscreenText: (typeof Module._web_onscreen_byte === 'function')
          ? (() => {
              let i = 0, bytes = [];
              while (Module._web_onscreen_byte(i) !== 0)
                bytes.push(Module._web_onscreen_byte(i++));
              return new TextDecoder('utf-8').decode(Uint8Array.of(...bytes));
            })()
          : '',
        ui: typeof Module._web_ui_frames === 'function'
          ? Module._web_ui_frames()
          : 0,
        uiVertices: typeof Module._web_ui_vertices === 'function'
          ? Module._web_ui_vertices()
          : 0,
      };
    });
    // ImGui's first frame draws nothing (its font atlas is built then), so
    // wait for a window to have laid out
    if (result && result.ready && result.frames > 0 && result.pixel === 1 && result.storage === 1
        && result.audio > 0 && result.ui > 0 && result.uiVertices > 0)
      break;
    await new Promise((r) => setTimeout(r, 200));
  }

  console.log('result:', JSON.stringify(result));
  for (const l of logs.slice(-10)) console.log('  ' + l);

  const framesOk = result && result.ready && result.frames > 0 && result.pixel === 1;

  // A keydown reaches the pad: W holds the D-pad's Up (launcher.html)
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

  // A keydown reaches the keyboard: Z, which isn't a pad button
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

  // The page's MIDI. With no device plugged in, a message is dropped (the
  // port is closed). A device plugged in after the start is found
  // (statechange: launcher.html tells MidiInputPadd, which opens its port a
  // few frames later), and a note-on from it goes out on the bus as a
  // MidiInput message, which the demo's listener counts.
  let midiBefore = -1, midiMessages = 0;
  if (framesOk) {
    const afterFrames = async (n) => {
      const until = (await page.evaluate(() => Module._web_frame_count())) + n;
      for (let i = 0; i < 100; i++) {
        if ((await page.evaluate(() => Module._web_frame_count())) >= until) return;
        await new Promise((r) => setTimeout(r, 50));
      }
    };
    await page.evaluate(() => Module._webMidiEvent(0x90, 0x40, 0x40));
    await afterFrames(10);
    midiBefore = await page.evaluate(() => Module._web_midi_messages());
    await page.evaluate(() => window.plugInMidi());
    await afterFrames(10);
    await page.evaluate(() =>
      window.smokeMidiInput.onmidimessage({ data: Uint8Array.of(0x90, 0x40, 0x40) }));
    for (let i = 0; i < 20 && midiMessages === 0; i++) {
      await new Promise((r) => setTimeout(r, 100));
      midiMessages = await page.evaluate(() => Module._web_midi_messages());
    }
  }

  // Whether the build has threads (Threads.hpp; the demo's static_assert
  // checks the same when it compiles)
  const threads = framesOk ? await page.evaluate(() => Module._web_has_threads()) : -1;

  const ok = framesOk && padActive === 1 && result.storage === 1 &&
             result.audio > 0 && midiBefore === 0 && midiMessages === 1 &&
             threads === wantThreads && keyboardActive === 1 &&
             result.onscreen === 1 && result.onscreenText === 'Jo' &&
             result.ui > 0 && result.uiVertices > 0 && xPresses === 1 && uiClicks === 1;
  console.log(`key presses seen: ${xPresses} (want 1); ImGui button clicks: ${uiClicks} (want 1)`);
  console.log(`MIDI before a device: ${midiBefore} (want 0); from the device plugged in: ${midiMessages} (want 1); threads: ${threads} (want ${wantThreads})`);
  console.log(ok
    ? `WEB SMOKE: OK (${result.frames} frames and a pixel; the pad, the keyboard, a key pressed once and an ImGui click; a file round-tripped; ${result.audio} audio frames mixed; a MIDI device found and its note on the bus; ${threads ? 'threads' : 'no threads'}; "Jo" typed on the on-screen keyboard; ImGui drew ${result.uiVertices} vertices)`
    : 'WEB SMOKE: FAIL');
  await browser.close();
  process.exit(ok ? 0 : 1);
})().catch((e) => {
  console.error('web smoke threw:', e.message);
  process.exit(2);
});
