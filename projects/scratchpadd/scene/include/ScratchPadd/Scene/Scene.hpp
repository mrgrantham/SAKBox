// Scene.hpp - ScratchPadd's scene layer: meshes, their transforms, a
// camera, materials, lines, and an overlay, drawn the same way on every
// platform. Each platform has a backend (OpenGL on desktops, so far) that
// defines Renderer's methods and its Display; a program links one, chosen
// when it's built. See DESIGN.md.
//
//   Display &display = ...;          // the backend's: a window, a screen
//   Renderer renderer(display);
//   Mesh box = renderer.load(MeshBuilder().box({}, {1, 1, 1}).data());
//   // each frame:
//   renderer.beginFrame(camera, environment);
//   renderer.draw(box, Transform::rotation({0, 1, 0}, angle), {});
//   renderer.overlay().text(10, 10, "Hello", {});
//   renderer.endFrame();             // shows it, at the display's refresh
#pragma once

#include <ScratchPadd/Scene/MeshData.hpp>
#include <ScratchPadd/Scene/Overlay.hpp>
#include <ScratchPadd/Scene/TextureMemory.hpp>
#include <ScratchPadd/Scene/Types.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <span>

namespace ScratchPadd::Scene {

// Where frames go: a window on desktops, a screen on the DS. Each backend
// defines it (on desktops, ScratchPadd/Scene/Desktop/Display.hpp).
class Display;

// A loaded mesh, drawn by handle. 0 is no mesh.
struct Mesh {
  std::uint32_t id = 0;
  explicit operator bool() const { return id != 0; }
};

// How long a frame took to draw, in milliseconds: the GPU's time; the
// CPU's in drawing it, from beginFrame to endFrame without its wait for
// the refresh; and of that, the overlay's (its shapes and text: drawn by
// the CPU on the DS). See Renderer::lastFrameTimes
struct FrameTimes {
  float gpu = 0, cpu = 0, overlay = 0;
};

// What a backend can and can't do, for code shared between platforms
struct Capabilities {
  unsigned lights = Environment::kMostLights;
  // The most polygons a frame can draw, or 0 for no limit (the DS: 2048)
  unsigned polygonsPerFrame = 0;
  // Whether Environment::fog is drawn
  bool fog = true;
};

class Renderer {
public:
  explicit Renderer(Display &display);
  ~Renderer();
  Renderer(const Renderer &) = delete;
  Renderer &operator=(const Renderer &) = delete;

  // Uploads a mesh to draw by handle; `mesh`'s data can go afterwards. No
  // mesh if there's no memory for it (a 3DS's)
  Mesh load(const MeshData &mesh);
  void unload(Mesh mesh);
  // Uploads an image for materials to show (Material::texture); its pixels
  // can go afterwards. No texture if the backend can't take its size. An
  // image with no pixels makes a blank texture that size (see-through), to
  // be filled with replace: no picture-sized buffer needed to make it
  Texture load(const TextureImage &image);
  void unload(Texture texture);
  // `texture`'s picture changed to `image` in its place: a texture reused
  // for pictures that come and go (a close-up), as a DS can't give texture
  // memory back. `image` is the texture's width, and its rows go from row
  // `firstRow`: all of them (the default), or a band, so a big picture can
  // be drawn and sent a band at a time on a device short of memory. In the
  // middle of a frame, what's drawn with it after shows the new picture, and
  // on a desktop what's drawn before keeps the old one, but for a see-through
  // mesh, drawn at its view's end; a DS and 3DS draw the whole frame at its
  // end, with the new one. False if it couldn't be (another width, rows past
  // the bottom, no such texture)
  bool replace(Texture texture, const TextureImage &image, int firstRow = 0);

  // Starts a frame: clears it to the environment's background, the camera
  // seeing all of it
  void beginFrame(const Camera &camera, const Environment &environment);
  // What's drawn next is seen by `camera` in `viewport`, a part of the
  // screen (its aspect the view's), until the next view or the frame's end:
  // two players' views side by side, or the same scene from two angles.
  // The translucent meshes drawn so far are drawn first, in their own view.
  // Views side by side: each starts as the frame's start cleared it (a view
  // drawn over another one shares its depth, for now). The overlay is
  // always the whole screen; toScreen is the current view's.
  void beginView(const Camera &camera, const Viewport &viewport);
  void draw(Mesh mesh, const Transform &where, const Material &material);
  // Lines, unlit, from ends[0] to ends[1], ends[2] to ends[3], and so on
  void drawLines(std::span<const Vector3> ends, Colour colour);
  // Text and rectangles over this frame's 3D (cleared each frame)
  Overlay &overlay() { return overlay_; }
  // Where `point` is on screen this frame, in the overlay's points; false
  // if it's behind the camera
  bool toScreen(const Vector3 &point, float &x, float &y) const;
  // Draws what's left (translucent meshes, farthest first, then the
  // overlay) and shows the frame, waiting for the display's refresh
  void endFrame();

  Capabilities capabilities() const;
  // Texture memory, where it's counted: the DS's own (two 128 KB banks),
  // or a budget a desktop renderer was given; none elsewhere
  std::optional<TextureMemory> textureMemory() const;
  // Holds a desktop renderer to a console's texture memory (TextureMemory,
  // e.g. TextureMemory::ds()): a picture past it loads as no texture, as it
  // would there, so a test can check a console's pictures fit. On a
  // console, which has its own, it does nothing
  void setTextureBudget(const TextureMemory &budget);
  // What the last frame drew
  FrameCounts lastFrame() const;
  // How long it took, where the backend can measure it (the 3DS: its GPU's
  // and its CPU's time, from citro3d; the DS: its CPU's and the overlay's);
  // zero elsewhere
  FrameTimes lastFrameTimes() const;

  // The backend's own state, for its extras (on desktops, Desktop.hpp)
  struct Backend;
  Backend &backend() { return *backend_; }
  const Backend &backend() const { return *backend_; }

private:
  std::unique_ptr<Backend> backend_;
  Overlay overlay_;
};

} // namespace ScratchPadd::Scene
