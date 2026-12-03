load("@rules_cc//cc:defs.bzl", "cc_binary", "cc_library")
load("@build_bazel_rules_apple//apple:macos.bzl", "macos_application")
load("@emsdk//emscripten_toolchain:wasm_rules.bzl", "wasm_cc_binary")

# The web build: the full Scene::Renderer on a WebGL 2 context (see
# web/main.cpp), driven by Emscripten's main loop off requestAnimationFrame. It
# compiles for wasm through the emsdk toolchain (off BCR; see MODULE.bazel) and
# builds with --config=web. The native demo above is untouched.
# Visible to //tools/web: the web smoke test and the serve launcher stage and
# load this build (their `data` dependency on :web-wasm).
cc_binary(
    name = "web",
    srcs = ["web/main.cpp"],
    # The scene layer's WebGL 2 backend (its renderer, window and web Display),
    # shared with the desktop's OpenGL backend and compiled for the web by the
    # emsdk toolchain transition on :web-wasm. Emscripten's runtime supplies the
    # GL symbols (a GL call links its JS library), so no -lGL is needed, unlike
    # the native demo.
    #
    # The input layer's web reader (input/src/PlatformWeb.cpp): the DOM-driven
    # snapshot the page's handlers write, that readPlatformPad() reads back each
    # frame (main.cpp reflects it, the smoke asserts it).
    deps = [
        "//projects/scratchpadd/scene/webgl:webgl",
        "//projects/scratchpadd/input:input",
        # The debug UI's web backend (ImGuiWeb.cpp): proves a full DisplayPadd can
        # render on the web -- Dear ImGui's GL renderer, without GLFW.
        "//projects/scratchpadd/debug_ui",
        # The app's storage (Folders / saveFile / loadFile): its file API is plain
        # C stdio that Emscripten's FS backs, so the padd runs on the web; this is
        # the cheapest un-stub (see the web plan in the doc). Its root is MEMFS.
        "//projects/scratchpadd/storage:storage",
        # The web-hostile MidiInputPadd (RtMidi on the desktops): its web arm
        # (midi_input's SCRATCHPADD_WEB_MIDI bridge, src/MidiInputWeb.cpp) feeds a
        # synthetic port from the page's onmidimessage -- the un-stub this target
        # proves runs on the web. Its @rtmidi dep is dropped on the web.
        "//projects/scratchpadd/midi_input",
        # The web-hostile Network (a std::thread I/O loop that blocks in poll()):
        # its web arm (network's SCRATCHPADD_WEB_NETWORK, src/LoopWeb.cpp's
        # cooperative pumpOnce + src/SocketsWeb.cpp's proxy surface) runs the loop
        # on the page's main thread -- no thread, no blocking poll -- so the un-stub
        # this target proves runs on the web. The loop starts and pumps a no-peer
        # pass; with the proxy up, the same pass drains real connections.
        "//projects/scratchpadd/network:network",
        # The web-hostile audio padd (DeviceOutput = miniaudio's ma_device, a
        # blocking sound-device call): its web arm (the OfflineOutput the
        # PlatformAudioOutput seam selects on __EMSCRIPTEN__) reuses the
        # web-safe audio_core (miniaudio decodes there, no device) driven off the
        # main loop -- the un-stub this target proves runs on the web.
        "//projects/scratchpadd/audio:audio",
        # The web's OWN input -- the on-screen keyboard, a touch screen's QWERTY
        # the desktops never had (OnScreenKeyboard, on the CPU-side Canvas/Buttons
        # the scene layer already builds for the web). It is not web-hostile; it
        # is fed by the page's touch (item 8b), the proof that the web's own input
        # -- not just the desktop's -- runs un-stubbed.
        "//projects/scratchpadd/on_screen_keyboard",
    ],
    visibility = ["//tools/web:__pkg__"],
)

wasm_cc_binary(
    name = "web-wasm",
    cc_target = ":web",
    visibility = ["//tools/web:__pkg__"],
)

# generic extra padd
cc_library(
    name = "demo_padds",
    hdrs = ["include/DemoMessages.hpp", "include/ShapeLoggerPadd.hpp", "include/StoryPadd.hpp"],
    visibility = ["//visibility:public"],
    strip_include_prefix = "include/",
    deps = [
        "//projects/data_dep_retriever",
        "//projects/scratchpadd/audio:audio_made_sounds",
        "//projects/scratchpadd/audio:audio_messages",
        "//projects/scratchpadd/basis",
    ],
)

cc_binary(
    name = "demo",
    srcs = ["src/main.cpp"],
    # The General MIDI SoundFont StoryPadd's tune plays on (MIT; see MODULE.bazel)
    data = [
        "@fluidr3_mono_soundfont//file",
        "@fluidr3_mono_soundfont_license//file",
    ],
    deps = [
        "//projects/scratchpadd/debug_log",
        "//projects/scratchpadd/network:network_padd",  # (serves a debug build's log)
        "//projects/scratchpadd/storage:storage_padd",
        "//projects/scratchpadd/basis:basis",
        "@backward",
        "//projects/scratchpadd/debug_ui",
        "//projects/scratchpadd/audio:audio",
        "//projects/scratchpadd/midi_input",
        "//projects/scratchpadd/messages:messages",
        ":demo_padds",
    ],
)

# macos_application(
#     name = "macos_demo",
#     bundle_id = "com.scratchpadd.macos_demo",
#     bundle_name = "ScratchPadd",
#     minimum_os_version = "13.3.1",
#     sources = ["src/main.cpp"],
#     resources = [":shaders"],
#     deps = [
#         "//MyFramework",
#         "@swift//:stdlib",
#     ],
# )

# load(
#     "//apple:versioning.bzl",
#     "apple_bundle_version",
# )

# licenses(["notice"])

# objc_library(
#     name = "Sources",
#     srcs = [
#         "Sources/AppDelegate.h",
#         "Sources/AppDelegate.m",
#         "Sources/main.m",
#     ],
# )

# apple_bundle_version(
#     name = "HelloWorldVersion",
#     build_version = "1.0",
# )

# macos_application(
#     name = "HelloWorld",
#     app_icons = ["//examples/resources:MacAppIcon.xcassets"],
#     bundle_id = "com.example.hello-world",
#     infoplists = [":Info.plist"],
#     minimum_os_version = "10.11",
#     version = ":HelloWorldVersion",
#     deps = [":Sources"],
# )