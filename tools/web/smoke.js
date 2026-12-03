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
// the web-hostile Network loop (a std::thread that blocks in poll() on the
// desktops) runs on the web through its cooperative pump -- no thread, no blocking
// poll -- so web_net_started is 1, the network padd, not a stub, on the web; and
// the web-hostile audio device (miniaudio's ma_device, a blocking sound-device
// call on the desktops) runs on the web through the header-only OfflineOutput the
// PlatformAudioOutput seam selects, driven off the page's main loop -- so the
// audio core the padd is built on mixes -- and web_audio_frames is > 0, the audio
// padd, not a stub, on the web.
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
      if (typeof Module === 'undefined' ||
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
        net: typeof Module._web_net_started === 'function'
          ? Module._web_net_started()
          : 0,
        audio: typeof Module._web_audio_frames === 'function'
          ? Module._web_audio_frames()
          : 0,
      };
    });
    if (result && result.ready && result.frames > 0 && result.pixel === 1 && result.storage === 1
        && result.net === 1 && result.audio > 0)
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

  const ok = framesOk && padActive === 1 && result.storage === 1 && result.net === 1 && result.audio > 0 && midiReceived === 1;
  console.log(ok
    ? `WEB SMOKE: OK (${result.frames} frames, a pixel landed, a keydown drove a button into the scene -- web_pad_active=1; storage round-tripped -- web_storage_roundtrip=1; a MIDI note-on reached the bridge -- web_midi_received=1; the network loop started and pumped -- web_net_started=1; the audio engine mixed ${result.audio} frames -- web_audio_frames>0)`
    : 'WEB SMOKE: FAIL');
  await browser.close();
  process.exit(ok ? 0 : 1);
})().catch((e) => {
  console.error('web smoke threw:', e.message);
  process.exit(2);
});
