# Scene layer: design

The design of ScratchPadd's scene layer, reviewed before it was built and built in phases (see [Phases](#phases)). It replaces ScratchPadd's OpenGL-only `graphics` package with a small scene API that desktops and the Nintendo DS both implement, and adds an asset pipeline from Blender that checks every model against the DS's limits when it's built. The research behind it is in `reports/Scene layer for desktop and Nintendo.md`, outside the repo.

## Decisions

| Area | Decision |
| --- | --- |
| API | A small scene layer: meshes and their transforms, a camera, materials, lines, and a 2D overlay for text and panels |
| Backends | One per platform, chosen when building, with no virtual calls on the DS. OpenGL first, then the DS, then Metal (the default on Macs), then Vulkan (chosen with a build flag), then the 3DS, then WebGL 2 on the web (the OpenGL backend's renderer, not a new one). |
| Animation | Rigid parts only: each part is a mesh with its own transform (as the ragdoll's bones are). No skinning. |
| Surfaces on handhelds | Vertex colours and lighting; textures on the 3DS and the DS |
| DS screens | 3D on the top screen; text on the bottom |
| ImGui | A separate desktop-only library, never compiled for the DS |
| Desktop extras | Custom shaders, post effects and the like go behind a desktop-only header; an app that uses them builds only for desktops |
| Assets | `.blend` files, exported by Blender inside the build |
| Platform versions | One file can hold several versions of a model (`Ship`, `Ship_DS`), told apart by name or a custom property |
| Budgets | Checked per model, and per scene against everything the scene shows at once |
| Cleanup | Every model's triangles merged first where nothing would look different (flat, one colour), unless its rule says `cleanup = False` (a model heavy on purpose) |
| Over budget | `FAIL`, `SIMPLIFY` or `SIMPLIFY_AGGRESSIVE`, per platform, `FAIL` by default; a build flag can override every rule |
| Culling | Back faces by every GPU (counter-clockwise is the front), unless a mesh or material is double-sided; the cook makes a Blender model double-sided if it isn't closed, unless Backface Culling is ticked on its material. Meshes wholly out of view skipped on the CPU, by bounding sphere, and counted |
| Run-time detail switching | Not yet: one version of each model per platform, picked when building |

## The API

One header, `ScratchPadd/Scene/Scene.hpp`, the same on every platform:

```cpp
namespace ScratchPadd::Scene {

using Scalar = /* float on desktops; flexmath's FlexPoint16 (Q16.16) on the DS */;
struct Vector3 { Scalar x, y, z; };
struct Transform { Scalar rotation[3][3]; Vector3 position; };   // a rigid part's place

struct Colour { std::uint8_t r, g, b, a = 255; };
struct Material {
  enum class Shading { unlit, lit, toon } shading = Shading::Lit;
  Colour colour;            // multiplies the vertex colours (or is the colour, lit on the DS)
  std::uint8_t alpha = 31;  // 0-31, as the DS has it
  bool wireframe = false;   // only the triangles' edges (the DS: alpha 0)
  bool doubleSided = false; // back faces drawn too (otherwise culled)
  std::uint8_t toonBands = 0;  // toon's bands (0: the environment's)
  bool outline = false;        // a line around its shape
  std::optional<Colour> outlineColour;  // (else the environment's)
};
struct Light { Vector3 direction; Colour colour; };   // directional; up to 4
struct Camera { Vector3 eye, target, up; float fieldOfView, near, far; };

// A model the build cooked (see "Assets"): its data, already in the backend's
// own format, compiled into the program
struct CookedMesh;
class Mesh;  // a cooked mesh uploaded for drawing

class Renderer {
public:
  Mesh load(const CookedMesh &mesh);
  void beginFrame(const Camera &camera, std::span<const Light> lights, Colour background);
  void draw(const Mesh &mesh, const Transform &where, const Material &material);
  void drawLines(std::span<const Vector3> ends, Colour colour);  // pairs of ends
  Overlay &overlay();  // text, rectangles and lines in screen points, over the 3D
  bool toScreen(const Vector3 &point, float &x, float &y) const; // a 3D point in the overlay's
  void endFrame();     // waits for the screen's refresh
  Capabilities capabilities() const;  // e.g. how many polygons a frame, if limited
};

} // namespace ScratchPadd::Scene
```

- **Retained meshes, frames drawn fresh.** Meshes are uploaded once and drawn by handle, so the DS can keep each as a display list and a desktop as a vertex buffer. Everything else is drawn each frame, so the API keeps no scene graph to sync.
- **The materials are what the DS can do in hardware:** unlit or lit with up to 4 directional lights, a colour, alpha in 32 steps, and wireframe; the environment adds fog. Desktops draw them all with one built-in shader.
- **Toon shading and outlines, native on each platform** (roadmap: the toon round). `Shading::Toon` lets each light through only in steps, as many as the bands (`Environment::toonBands`, 3, or a material's own `toonBands`; `toonStep` in `Types.hpp`): on desktops in the fragment shader, on the 3DS at every pixel by the GPU's fragment lighting (`toon.v.pica` gives each normal as a quaternion; the light environment reflects the ambient light as is and each light through its specular term, stepped by a lookup table on the angle between the normal and the light, `GPU_LUTINPUT_LN`; the combiner multiplies that by the vertex colour), or at each vertex as at first (`scene.v.pica`, the debug panel's "Per-pixel toon" off, and for the debug views), and on the DS with its hardware toon table (`ds/src/ToonTable.hpp`). The DS's table is one for the frame (so it uses the environment's band count), indexed by the red part of the lit colour, and it shades a polygon's texture colour: an untextured polygon is drawn in the table's colours, not its own (seen in melonDS and on a DS Lite). So a toon mesh gets a texture of its own colours (the user's choice, roadmap): its distinct colours as a palette, up to 64, an 8 x 8 texture of them times the material's colour (128 bytes, made the first time it's drawn toon in that colour, in VRAM bank B as texture slot 0), each corner's texture coordinate its colour's texel, and the mesh lit as white so the light picks the band. `DsToonTable::Shades` (the default) is then the colour times the band's grey, as desktops shade; `Highlights` the colour lit smoothly with the band's light added. `Material::outline` draws a line around the shape: on desktops and the 3DS an inverted hull (the mesh again, `Environment::outline.width` larger along normals shared where vertices meet, `OutlineHull.hpp`, so a flat-shaded mesh's hull stays closed; its front faces culled, in the outline's colour), which draws the mesh twice (the 3DS makes the hull the first time a mesh is outlined, doubling its vertices in linear memory, so outlines are for key objects there); on the DS its edge marking, a pixel wide, in the environment's colour, where a solid outlined mesh (each takes its own polygon ID, 8 to 55) meets something else, switched on only in frames with outlines (it misbehaves with translucent polygons that set depth), with anti-aliasing off in those frames (it draws the outlines half see-through). On desktops, `Outline::Style::ScreenSpace` finds outlines on the screen instead: the frame is drawn into offscreen targets (colour, and each pixel's surface: its direction, its distance from the eye, and whether its mesh is outlined; OpenGL reads the depth buffer for the distance), then a full-screen pass draws the outline's colour, `pixels` thick, wherever a pixel that far away is more than 5% nearer or farther or faces more than about 30 degrees differently, and either is on an outlined mesh, fogged at the nearer distance; the overlay goes over it. So creases get lines too, at any thickness, for the cost of the second target and the pass (Metal and Vulkan resolve their 4x samples into the targets; OpenGL's targets aren't multisampled). The 3DS keeps the hull, the DS its edge marking.
- **Screenshots on the DS** (`Scene::saveScreenshot`, `DS/Screenshot.hpp`): the display's capture unit copies a frame of the top screen as shown (3D and the text layer) into VRAM bank D, borrowed for it, and it's written to the SD card as a 24-bit BMP (`ds/src/Bitmap.hpp`). Apps opt in (it needs libfat): `//projects/scratchpadd/scene/ds:screenshot_sources` staged beside the backend's sources, `scratchpadd/scene_ds/screenshot` in the Makefile's SOURCES and `-lfat` in its LIBS.
- **The DS can't take floats cheaply,** having no floating-point hardware. So `Scalar` is Q16.16 there, which is what Cyclone already runs in on the DS, and float on desktops. An app computes its transforms in `Scalar`. The ragdoll's bones go straight in, with no conversion. *For review:* an alternative is one fixed type everywhere, but desktop code would then pay for fixed point it doesn't need.
- **The backend is a build-time choice.** `Renderer`'s methods are defined in each backend's own `.cpp`, and its state is a `Renderer::Backend` each backend defines, behind a pointer. A program links one backend's library (the DS's Makefile build will get the DS's). Nothing is virtual, so the DS pays nothing to dispatch; the pointer costs one allocation, when the renderer is made.
- **Culling is the backend's.** Each GPU culls back faces (the DS and 3DS in hardware too), so seeing a mesh from behind is the exception, asked for with `doubleSided`; a closed mesh, as most are, needs nothing. Each backend checks a draw's bounding sphere against the camera's frustum (`Culling.hpp`, shared, in `Scalar`, so the DS does it in fixed point) and skips it if it's wholly outside: on the DS that saves the display list's polygons and vertices from its frame's budget, which the hardware counts even for what it clips.
- **Capabilities, not assumptions.** `capabilities()` says what a backend can't do, e.g. a polygon limit, so a shared app can check for it.
- **Lines** count against the DS's polygon budget: the DS draws each as a triangle with two corners in the same place.
- **The overlay** is bitmap text and filled rectangles, in screen points. On the DS its shapes are drawn as 3D triangles on the top screen and its text on a 2D text layer over them (phase 3); text on the bottom screen stays the DS console, as now.
- **Windows and input stay outside the API.** A desktop app opens a `Window` (GLFW) and gets a `Renderer` for it; a DS app gets one for the top screen. Frames are paced as `DisplayPadd` paces them now: each frame pushes the next, and `endFrame` waits for the screen.
- **Textures** (Cosmic Hex's tile icons, drawn from SVG by the texture recipes): `Renderer::load(TextureImage)` takes RGBA pixels, rows from the top, and gives a `Texture`; a `Material::texture` multiplies the mesh's colours (and alpha) by it, where each `Vertex::uv` puts it ((0, 0) the image's top left; `MeshBuilder`'s triangles and quads take them). Every backend filters it the same way: linear, with mipmaps (OpenGL makes them, Metal and Vulkan blit them on the GPU, the 3DS halves on the CPU), clamped at the edges. On the 3DS it's a `GPU_RGBA8` texture in the GPU's tiled order (8 x 8 tiles, Morton order inside, bytes A B G R; last row first, as the GPU counts rows from the bottom), 8 to 1024 a side in powers of two, multiplied in by the combiner's third stage after the lighting (plain or toon). Vulkan gives each texture its own descriptor set (set 1; a blank 1 x 1 white one stands in for materials without), in a pool of its own, so there's always one for another texture. On the DS (the DS game's prototype): direct-colour textures (15 bits, the top bit opaque) in VRAM bank B after toon shading's, 8 to 1024 a side; a display list made for an image sends each corner's uv as texels of its size (12.4), the vertex lit as white, the image giving the colours (no mipmaps: the DS has none). The DS hands bank B out in turn and never takes it back, so `unload` frees nothing there; a picture that comes and goes (a close-up) keeps one texture and changes its pixels with `Renderer::replace(texture, image)`, as wide as the texture, all its rows or a band of them (written in place on a DS). A picture that doesn't fit is refused and the texture left as it was: desktop backends share the checks (`Desktop/TextureChecks.hpp`), as OpenGL took any size and said it had.
- **Unloading and replacing in the middle of a frame** (between `beginFrame` and `endFrame`, as Cosmic Hex's desktop tile faces are drawn again while the board is drawn) works on every backend. A frame being recorded may already draw what's unloaded, so on Metal and Vulkan it's kept until that frame has been drawn (released at the next `beginFrame`), and only a frame already sent is waited for: Metal's `waitUntilCompleted` on the frame still being recorded never returned, as it's sent only at its end (the desktop app hung), and Vulkan destroyed what the recorded frame would draw (`Renderer_test`'s `TexturesAndMeshesCanGoMidFrame`). The 3DS keeps a frame's draws until its end, and the GPU draws them after that, so there nothing is freed, or waited for, as it's unloaded: it's freed once the GPU has finished the last frame that can draw it (`3ds/src/Unloaded.hpp`: `endFrame`, just before it draws the next), or sooner if a load finds no room, which then waits for the GPU itself (citro3d's `C3D_FrameSync` waits for the screen's refresh, not the GPU). A picture **replaced** mid-frame shows in what's drawn after; what's drawn before keeps the old one on every desktop backend, but for see-through meshes, which are drawn at their view's end. OpenGL's driver sees to that; on Metal and Vulkan a texture the frame has already drawn is let go as if unloaded, and another takes its place under the same handle. One it hasn't drawn is written in place: Vulkan keeps each texture's pixels, marks the rows changed, and as it's next drawn copies them from a staging buffer of the texture's own and makes its mipmaps again, in commands that run just before the frame's, so nothing waits for the GPU (`readyToDraw`). A DS and a 3DS draw the whole frame with the new picture.
- **Several windows at once** (a console's stage and the window showing it) works on every desktop backend. OpenGL's calls go to whichever window's context is current, so each of its renderer's calls asks for its own window's first (`GLBackend.hpp`'s `useContext`, which does nothing if it's current already); before, everything went to the window opened last. debug_ui's ImGui does the same (`ImGuiOpenGl.cpp`).
- **Desktop-only extras** go in `ScratchPadd/Scene/Desktop.hpp`: custom shaders, render to texture, the ImGui hook. Only desktop builds have it.

### Packages

| Package | What it holds |
| --- | --- |
| `//projects/scratchpadd/scene` | `Scene.hpp`, the overlay's font, the shared maths |
| `//projects/scratchpadd/scene/desktop` | What desktop apps depend on (the backend the build picks) and what desktop backends share: `Display` (GLFW), the extras' API (`Desktop.hpp`), what they ask of a picture before it's a texture (`TextureChecks.hpp`), the overlay's text (phase 4) |
| `//projects/scratchpadd/scene/gl` | The OpenGL 3.3 backend (`:gl`), and its renderer (`:renderer`), which the WebGL 2 backend shares: GL's calls are the same in both, so only GL's header, the shaders' version line and which context the calls go to differ (`src/GLBackend.hpp`) |
| `//projects/scratchpadd/scene/webgl` | The WebGL 2 backend, on the web (Emscripten): `gl:renderer` on a WebGL 2 context on the page's canvas, chosen by `scene/desktop` on `@platforms//os:emscripten`. What WebGL 2 lacks: a polygon mode, so wireframes draw filled; an indexed colour mask, so translucent meshes aren't see-through to the screen-space outlines' edges; and `GL_MULTISAMPLE`, so antialiasing is the canvas's (its context's `antialias`). No HiDPI or resizing yet |
| `//projects/scratchpadd/scene/metal` | The Metal backend, on Macs (phase 4) |
| `//projects/scratchpadd/scene/vulkan` | The Vulkan backend, anywhere (MoltenVK on Macs), chosen with the build flag (phase 5) |
| `//projects/scratchpadd/scene/spirv` | GLSL compiled to SPIR-V, for the Metal and Vulkan backends (phase 5) |
| `//projects/scratchpadd/scene/ds` | The DS backend (libnds GX): display lists, vertex colours, the overlay; sources handed to DS apps' Makefile builds, as Cyclone's are now |
| `//projects/scratchpadd/debug_ui` | ImGui, the theme and the control panels, moved out of `graphics`; desktop only |
| `//projects/scratchpadd/scene/3ds` | The 3DS backend (citro3d), on the top screen, in stereo with the 3D slider (phase 6) |
| `//projects/scratchpadd/scene/overlay_text` | The overlay's fonts (`Font.hpp`: Silkscreen's pixels on the DS, Orbitron's atlas on the 3DS, a desktop's own copy with bigger sizes) and its text as the backends draw it, shared by every backend |

`graphics` goes away once its users have moved: the ScratchPadd demo and `DisplayPadd`, the shader playground (through `Desktop.hpp`), the Cyclone padds window, and Precision Flight's display. Each of the last three sets up its own GLFW window, OpenGL and ImGui today. The Cyclone desktop demos (fixed-function OpenGL through their own framework) move later, and separately.

## Assets

### The rules

```python
load("//tools/assets:defs.bzl", "scene_model", "scene")

scene_model(
    name = "ship",
    src = "ship.blend",
    object = "Ship",                       # the desktop version; Ship_DS etc. found beside it
    budget = {"ds": 600},                  # polygons, per platform (default: the platform's frame limit)
    over_budget = {"ds": "SIMPLIFY_AGGRESSIVE"},   # default FAIL
)

scene(
    name = "hangar",
    models = {":ship": 2, ":crate": 10},   # each model, and how many at once at most
)
```

- **One file, several versions.** For each platform the cook uses the object for that platform: `Ship_DS`, or any object with the custom property `sak.platform = "ds"`. If there isn't one, it uses `Ship`. A version made for a platform is still checked against that platform's limits, so a hand-made `Ship_DS` can't quietly break them.
- **What a rule produces.** `scene_model` produces one library per platform: `:ship` for desktops (meshes as vertex and index arrays) and `:ship_ds_sources` for DS apps' Makefile builds (packed display lists). Each holds a `CookedMesh` named after the model. It also writes a report: triangles and vertices before and after, the error if simplified, and which step of simplification it took.
- **Scenes.** `scene` adds up its models' worst-case cost, each times its count, and fails if the total is over the platform's frame limit: on the DS, 2048 polygons and 6144 vertices. Its report lists the models by cost. It does this by reading each model's report (a Bazel provider), so it never re-cooks.

### Over budget

| Mode | What it does when a model is over a platform's budget | When it still fails |
| --- | --- | --- |
| `FAIL` (default) | Nothing is changed. The build stops and names the model, the platform, the count against the limit, and how far over it is. | Always, when over |
| `SIMPLIFY` | meshoptimizer reduces the triangles, keeping UV seams, outer edges, normals and vertex colours where they are, with the error capped | If it can't reach the budget within that |
| `SIMPLIFY_AGGRESSIVE` | `SIMPLIFY` first, then lets the simplification cross UV seams, then merges nearby vertices regardless of the mesh's structure | Only if nothing reaches it |

- `--//tools/assets:over_budget=FAIL` (or either other mode) overrides every rule for one build. A CI run with `FAIL` lists every model that only fits because it was simplified.
- **On the DS, budgets count what the hardware counts.** The cook joins triangle pairs into quads and builds strips, which the DS draws natively. It then counts the polygons and vertices actually sent, not the triangles in Blender.
- **Desktops have no budget,** so a desktop build never simplifies.

### Blender in the build

- **Downloaded by Bazel.** A module extension downloads Blender 5.2.3 LTS for the machine Bazel runs on, checked against blender.org's published SHA-256, the way melonDS is fetched. On macOS it's a `.dmg`, which the repository rule mounts and copies Blender out of; on Linux it's a `.tar.xz`. `BLENDER` set to a Blender program uses that instead, as `MELONDS` does.
- **Run headless, one per file.** Each `.blend` is exported by `blender --background --factory-startup model.blend --python export.py -- model.glb`. `export.py` sets every glTF exporter option itself (modifiers applied, custom properties as extras, the active vertex colours, Y up), so a Blender update can't change them silently. The cook tool, written in C++ with cgltf and meshoptimizer, reads the `.glb` and writes each platform's data.
- **What the check found** (Blender 5.2.3 on an Apple-silicon Mac):

  | Question | Finding |
  | --- | --- |
  | Repeatable exports | Yes: the same `.blend` exported twice gave byte-identical `.glb` files, so Bazel's cache holds. Linux x86-64 (in Docker) gave the same bytes as the Mac, so one shared cache could serve both. |
  | Downloads | macOS on Apple silicon (`.dmg`, 346 MB), Linux x86-64 (`.tar.xz`, 385 MB), Windows. None for Intel Macs or Linux on ARM. |
  | Size, unpacked | 907 MB |
  | Time | 8.5 s for the first start; about 1 s an export after that |
  | Linux needs | X11/Wayland client and GL libraries even headless (`libxkbcommon0`, `libxkbcommon-x11-0`, `libsm6`, `libice6`, `libxi6`, `libxrender1`, `libxfixes3`, `libxxf86vm1`, `libgl1`, `libegl1`, `libwayland-client0`, `libdecor-0-0`); the top-level README's Linux notes and the Linux check's Dockerfiles would gain them |
  | The test model | `Ship` with 15,744 triangles, and `Ship_DS`, a linked duplicate with a Decimate modifier at 0.1, exported with 1,573 (then Blender's monkey head; the example's ship is now a small spaceship, 13,400 and 1,340). Its `sak.platform` property and the vertex colours came through. |

- **Machines with no Blender build** (Intel Macs, Linux on ARM) can't export models, though the cook tool runs anywhere. On such a machine a model target fails with a plain message: Blender has no build for this machine, so build as x86-64 or point `BLENDER` at a Blender.
- **The Linux check skips models on ARM64.** Model targets, and every app and test that uses one, carry a `blender` tag. The Linux check's ARM64 runs (its default on Apple silicon) leave them out with `--build_tag_filters=-blender`, as they already leave out the 3DS apps (`-devkitpro`). Its `--x86-64` runs build and test them. So the ARM64 run no longer covers models, and a Linux-only problem in one shows up only in the slower x86-64 run. Nothing extra is committed, and nothing can go stale. (Considered and not chosen, for now: committing each model's `.glb` beside its `.blend` as a fallback for such machines, checked against a fresh export where Blender runs.)

## Phases

0. **This review.**
1. **The scene API and the OpenGL backend** *(done)*, with `debug_ui` split out of `graphics`, and `graphics` removed. The ScratchPadd demo, the shader playground, the Cyclone padds window and Precision Flight moved onto it, which removed their three copies of window and ImGui setup. Two things were added on the way: `Renderer::toScreen` and `Overlay::line`, for 3D lines drawn over everything (the padds window's joints through the bones), which the DS can't do with depth testing; and fog in the environment. Tests: each material, fog, wireframe, lines, the overlay, snapping and `toScreen` drawn into a hidden window and checked pixel by pixel (rather than against reference images, which would differ between GPUs), plus the transforms, meshes and overlay on their own.
2. **The asset pipeline** *(done)*: [`tools/blender`](../../../tools/blender/README.md) (Blender downloaded by Bazel) and [`tools/assets`](../../../tools/assets/README.md) (the export script, the cook tool, `scene_model` and `scene`, the three modes, the override flag and the reports), shown working by [`examples/blender_model`](../../examples/blender_model/README.md). What it settled on the way:
   - Each platform is cooked in an action of its own, so a model over the DS's budget stops only what's built for the DS.
   - The DS's version is a `Scene::MeshData` like the desktop's, which the DS backend makes display lists of (phase 3). Its indices are in quads and strips, which `MeshData::primitives` gives (see phase 3's "Quads and strips").
   - Flat-shaded meshes are welded to simplify (otherwise every edge is a seam) and made flat again after.
   - A `scene` is a validation output too, so anything depending on it checks it.
   - Tests: the cook on meshes made in code, and the cook tool on a model Blender exported in the build (each mode's outcome and message, scenes within and over the limit).

3. **The DS backend** *(done)*: [`scene/ds`](ds), on the top screen, with display lists, vertex colours, lights, translucency, lines, the overlay, `toScreen`, and a debug-build check of the DS's polygon and vertex memory. The DS ragdoll moved onto it, and the Blender example has a DS app ([`examples/blender_model/ds`](../../examples/blender_model/README.md)) drawing the models the build cooked for the DS. What it settled:
   - **`Scalar` is Q16.16 on the DS** (flexmath's `FlexPoint16`). Desktops build the shared code and the display lists that way too (`SCRATCHPADD_SCENE_FIXED_POINT`), so tests cover it. `Vector3::length` and `normalised` divide by the largest component first: in Q16.16 a vector 182 long squares past the range (a 16 m quad's normal came out wrong).
   - **Display lists are packed on the DS, when a mesh is first drawn each way** (lit or unlit, the material's colour, the ambient light), and a mesh keeps four. The packer is plain C++ ([`ds/src/DisplayList.cpp`](ds/src/DisplayList.cpp)), tested on desktops. A DS vertex is lit or coloured, not both, so a lit one sets the material's diffuse colour to its colour and its emission to that times the ambient light, then its normal: the desktop's colour x (ambient + lights), exactly. Colours and normals are sent only when they change.
   - **Quads and strips** (added after phase 3), as the DS draws natively: `buildPrimitives` (`Primitives.hpp`, shared, plain C++) joins two triangles into a quad when they share an edge, lie in one plane (within 0.8 degrees), make a convex quad and have the same alpha, and chains the rest into strips, the longest from each triangle left. The cook runs it on each model's DS version, counts the result (a polygon a triangle or quad; 3 vertices a triangle, 4 a quad, and a strip's vertices once), and writes the runs into the model (`MeshData::primitives`), so the DS draws exactly what was counted; the DS backend runs it itself on meshes made in code. Simplifying aims as high as quads and strips allow. In the example the ship's 1,340 triangles are 1,201 polygons and 3,572 vertices (from 1,340 and 4,020), and the frame's counters matched the build's counts to the vertex. Desktops draw the triangles back (`triangleList`) and count as the DS would. Quad strips aren't used: they'd save vertices only on flat surfaces, which quads already halve.
   - **The DS's 4.12 vertices reach only +-8**, so a bigger mesh is stored smaller by a power of two and scaled back up by the matrix. A transform's scale is applied to positions only (the DS's `MTX_SCALE`), so normals stay unit length, which the DS doesn't restore.
   - **The overlay's text is on a 2D bitmap layer** (background 3, 256 colours, 64 KB in VRAM bank E), costing no polygons, drawn in main RAM only when the text changes, each colour its own palette entry. Its letters are Silkscreen's, a pixel font, each of its pixels filled as a square of whole pixels (`Font::pixelRectangles`, `overlay_text`), placed in whole numbers; the 3DS and desktops draw Orbitron instead (stb_easy_font's letters, one font everywhere, came before). The changed rows are copied in just after the frame's swap, so the text appears at the same refresh as the 3D it goes with (round 96: the roll's numbers slid off ahead of their hexagon, copied in a refresh early). (At first it was a 16-colour console layer in 8-point cells, one size; the bitmap added the text's scale and its exact colours.) `Overlay` keeps text as given rather than as triangles. Its shapes are 3D triangles in front of the scene, later over earlier.
   - **Translucent meshes** are drawn farthest first, flushed with manual sorting, each with its own polygon ID (the DS blends a translucent polygon only over another ID's).
   - **Fog** (added after phase 3): the DS fogs by depth, through a 32-entry table, linear in its depth buffer's z / w. The backend places the table from where the fog starts to show to where it's whole, as finely as the hardware's shift allows, each entry the desktops' `1 - exp(-density x distance)` at its depth's distance along the view, worked out in float only when the fog or the camera's planes change. Two hardware rules shaped it (GBATEK): a translucent pixel keeps fog only if what's under it had it, so the background (the rear plane) is fogged, as if at the far plane, and desktops now fog theirs the same way (`Environment::backgroundSeen`); and fog goes by the depth in the buffer, so translucent polygons set their own depth (polygon attribute bit 11) rather than be fogged as the background behind them.
   - **Vertex alpha** (added after phase 3): a mesh with see-through vertices is translucent on every backend. The DS has one alpha a polygon, its corners' average, so quads and strips keep to one alpha, and a mesh's display lists are one for each alpha, its polygons' alpha times the material's.
   - Tests: the display lists read back command by command, with float and Q16.16; the rest checked by screenshots in melonDS (the ragdoll, and the Blender models: lit vertex colours, a translucent rock, lines, labels, and 1,763 polygons against the scene's 1,740 plus its lines and labels, less one wholly off screen), and the overflow message forced once.
4. **Metal** *(done)*: [`scene/metal`](metal), written with Apple's metal-cpp, the default desktop backend on a Mac. What it settled:
   - **What desktops share moved out of the OpenGL backend** into [`scene/desktop`](desktop): the window (`Display`, GLFW), whose backend part is behind `WindowBackend.hpp` (OpenGL: its context and swap; Metal: a `CAMetalLayer` in the window's view, the backend's only Objective-C; later Vulkan: its surface and swapchain); the extras' API, `Desktop.hpp`, which each backend defines; and `:desktop`, which apps depend on and which picks the backend: Metal on a Mac, OpenGL elsewhere, or as `--//projects/scratchpadd/scene/desktop:backend=opengl|metal` says. Includes moved from `ScratchPadd/Scene/GL/` to `ScratchPadd/Scene/Desktop/`.
   - **The Metal backend draws what the OpenGL one does**, with its shaders translated by hand into Metal's shading language: 4x multisampled into the window's own textures, then copied into the layer's drawable. Drawing into its own texture lets ImGui draw over the finished frame (debug_ui has a renderer part for each backend), and lets a hidden window keep its frame, which `Desktop::readPixel` reads. So one renderer test runs on both backends, checking the same pixels.
   - **Custom shaders stay GLSL.** `ShaderPanel` translates them when they're loaded: glslang compiles GLSL to SPIR-V under Vulkan's rules relaxed, which gathers an OpenGL shader's loose uniforms into one block, and SPIRV-Cross writes Metal from it, flipping the vertex stage's y so textures come out laid out as OpenGL's. The shaders are compiled from source when they load: Xcode's offline Metal compiler isn't needed. glslang and SPIRV-Cross aren't in Bazel's registry; their BUILD files are in `third_party/` (glslang compiled as C++17: C++26 rejects its arithmetic between enum types).
   - **It leaves nothing for its caller's autorelease pool.** Metal hands back much of what it makes already autoreleased, and a C++ app has no pool to release it, so each of the backend's calls that makes such things has one of its own (`Metal::Pool`, `Surface.hpp`); what's kept past the call is retained. Without them a frame's command buffer and passes were never released: about 2.7 MB per 1,000 frames for one box.
   - **Colours on screen:** macOS treats the Metal layer's colours as sRGB and converts them to the display; an OpenGL window's aren't converted that way, so on a wide-gamut display OpenGL's look a little more saturated. The frames' pixels are the same.
   - Tests: the renderer test on each backend; every shader of the shader playground translated and compiled by Metal. Checked on screen: the shader playground, Precision Flight, the Cyclone padds window and the Blender models, all on Metal.
5. **Vulkan** *(done)*: [`scene/vulkan`](vulkan), opt-in: `--//projects/scratchpadd/scene/desktop:backend=vulkan` builds every desktop app with it, on any desktop; OpenGL and Metal stay the defaults. What it settled:
   - **Vulkan is loaded when the program runs** ([volk](https://github.com/zeux/volk)), so nothing links against a Vulkan loader, and a program on a machine without Vulkan opens no window and says why (`Display::error()`), as with a missing OpenGL. On a Mac it loads [MoltenVK](https://github.com/KhronosGroup/MoltenVK) (Vulkan on Metal), a prebuilt library Bazel downloads into the program's runfiles, with no Vulkan loader; on Linux and Windows the system's loader and drivers. GLFW makes windows' surfaces with the functions volk loaded (a new window hook, `WindowBackend::beforeGlfwStarts`). volk is built as C++ with its function pointers in a namespace (`VOLK_NAMESPACE`): Linux test builds make each library a shared library, so volk's pointers must be seen outside its own, and named as Vulkan's functions are they took the place of the Vulkan loader's own (Debian's loader crashed calling one).
   - **It draws what the other desktop backends draw, the same way:** 4x multisampled into the window's own images, resolved, then copied (blitted) into the swapchain's next image, or in a hidden window into a buffer `Desktop::readPixel` reads. ImGui draws over the resolved frame (`Vulkan.hpp`'s `currentFrame`, as Metal's). Vulkan 1.1 or later with dynamic rendering (core in 1.3, an extension before): no render passes or framebuffers. One frame is drawn at a time, as on Metal. Each draw's transform and material are push constants (96 bytes, inside the 128 every device has), the frame's uniforms one buffer; the normal matrix is worked out in the vertex shader.
   - **Its shaders are the Metal backend's, in Vulkan's GLSL**, compiled to SPIR-V when the renderer's made. GLSL to SPIR-V moved out of the Metal backend into [`scene/spirv`](spirv), shared: Metal has SPIRV-Cross write the SPIR-V as Metal; Vulkan runs it. A `ShaderPanel`'s OpenGL shaders are compiled the same way, each stage's loose uniforms at a binding of its own.
   - **y is up in clip space, as in OpenGL:** the frame's viewport is flipped (negative height), so the projection and the shaders are the other backends'. A `ShaderPanel`'s isn't flipped: Vulkan's row 0 is then clip space's y = -1, which is the bottom row of an OpenGL texture, so its texture is laid out as OpenGL's and `gl_FragCoord` counts from the same row, with no change to the shaders.
   - **Colours on screen:** the swapchain is the frame's format (BGRA8) in plain sRGB, as the other backends show theirs. MoltenVK also offers it in linear and wide-gamut colour spaces, which lightened the frame until the backend asked for sRGB by name.
   - Tested on three drivers: MoltenVK on the Mac's GPU, Mesa's lavapipe (Vulkan on the CPU) in the Ubuntu VM and the Linux check's containers, and Mesa's Dozen (Vulkan on Direct3D 12, in Windows' compatibility pack) on WARP, Direct3D's software renderer, in the Windows VM. Dozen crashes making a device on Parallels' Direct3D 12 driver, so the Windows VM check gives tests WARP alone (`DZN_DEBUG=warp`).
   - Tests: the renderer test on Vulkan (the same pixels as the other backends); every shader of the shader playground made into a `ShaderPanel` and drawn; GLSL to SPIR-V on its own. Checked on screen: the shader playground, Precision Flight, the Cyclone padds window, the ScratchPadd demo and the Blender models on the Mac, and the shader playground on Ubuntu's and Windows' desktops.
6. **The 3DS** *(done)*: [`scene/3ds`](3ds), with citro3d, once its budgets were measured on hardware: [`3ds_benchmark`](3ds_benchmark/README.md) measured them on a New 3DS XL (2026-11-12). Its budgets are pixels and draws more than triangles: about 95k lit triangles a frame at 60 fps when small, but about 1.7 million lit pixels, and about 15 µs of CPU a draw at 268 MHz; stereo halves each. What it settled:
   - **Lighting per vertex,** in the vertex shader, as the DS lights: the GPU's fragment lighting, per pixel, halved the pixels a frame could fill. Flat-shaded models look as on desktops; smooth ones are Gouraud-shaded. One vertex shader draws lit and unlit (unlit sets the ambient light to 1 and the lights' colours to 0).
   - **Stereo, following the 3D slider:** draws are kept during the frame and drawn at its end, once for each eye (`Mtx_PerspStereoTilt`, the eyes a third of the slider apart, the camera's target at the screen's depth); the overlay at the screen's depth. Mono with the slider down, costing nothing more.
   - **Lines and wireframes as quads a vertex shader widens:** the GPU draws only triangles, so each line is two triangles whose six vertices each carry their own end, the other end and a side; `line.v.pica` places both ends for the eye being drawn and moves the vertex half a pixel across the line on the screen. A wireframe's lines are made once, the first time a mesh is drawn as one: its triangles' edges, each once, edges in the same place joined (a flat-shaded mesh's triangles each have their own vertices), unlit, in its vertex colours times the material's. At first a geometry shader made the quads: it ran in Azahar, but hung a New 3DS's GPU on the first frame (switching between a program with a geometry shader and one without, every frame, is the likely cause). Then they were made on the CPU each frame, for each eye: the ship's wireframe was slow, and in stereo the second eye's didn't fit the frame's memory.
   - **Fog per pixel,** the GPU's fog table built with `FogLut_Exp`: `exp(-density x depth)`, the desktops' formula along the view, as the DS fogs.
   - **The overlay's text is Orbitron's**, as on desktops ([`overlay_text`](overlay_text), shared): its letters' pictures from the font's alpha atlas (a GPU_A8 texture, 128 KB), the shapes from the atlas's solid corner, all in one draw; the combiner takes the vertex's colour and its alpha times the atlas's. The 3DS's texture coordinate t runs from the bottom, so every texture, the atlas too, is loaded last row first (`TextureTiles.hpp`): t is then v (from the top), as given. (At first the overlay's vertex shader turned the atlas's v into 1 - v, and the meshes' textures, loaded first row first with v as given, came out upside down.)
   - **Budgets:** the build's `scene` rule checks a scene's models against 45,000 triangles a frame on the 3DS (lit, stereo, 60 fps, small triangles); models have `_3ds` versions (`Ship_3DS` or `sak.platform = "3ds"`, else the desktop's). Pixels and draws only show when drawing, so `Renderer::lastFrame()` gained `draws` (every backend counts them) and `lastFrameTimes()` the GPU's and CPU's time (measured on the 3DS).
   - **A debug mode** ([`3ds/include/ScratchPadd/Scene/3DS/Debug.hpp`](3ds/include/ScratchPadd/Scene/3DS/Debug.hpp)), as a shader can't log and a hung GPU says nothing: a watchdog naming the draws sent before a hang (or, finding a hang, the draw itself: each frame sends one more of its draws every half second), parts of the frame left out, views of the shader's normals, lighting, vertex colours and overdraw, and a probe reading the screen's pixels back; a panel shows them on the bottom screen (see ScratchPadd's README).
   - **`Scalar` is `float` on the 3DS**, which has floating-point hardware, and Cyclone runs in `float` there.
   - The Cyclone ragdoll and the Blender example run on it: the ragdoll is one app for the DS and the 3DS ([`cyclone/handheld`](../../cyclone/handheld)).
   - Tests: the shared text's buffer for busy letters; the renderer test counts draws on every desktop backend. The backend itself runs only on a 3DS: checked in Azahar (its frames, not its timing) and on a New 3DS XL.
