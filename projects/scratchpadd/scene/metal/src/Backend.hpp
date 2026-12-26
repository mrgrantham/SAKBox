// Backend.hpp - the Metal backend's state behind Scene::Renderer (private
// to the backend; Desktop.hpp's extras reach it through Renderer::backend())
#pragma once

#include "Surface.hpp"

#include <ScratchPadd/Scene/Culling.hpp>
#include <ScratchPadd/Scene/Desktop/Display.hpp>
#include <ScratchPadd/Scene/OutlineHull.hpp>
#include <ScratchPadd/Scene/OverlayText.hpp>
#include <ScratchPadd/Scene/Primitives.hpp>
#include <ScratchPadd/Scene/Scene.hpp>

#include <Metal/Metal.hpp>

#include <glm/glm.hpp>

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace ScratchPadd::Scene {

namespace Metal {
// A library from Metal shading language source, compiled when it's loaded
// (the Mac needs no Metal compiler installed); null with `error` set if it
// doesn't compile
MTL::Library *compileLibrary(const std::string &source, std::string &error);
// The vertex layout of Scene::Vertex: attribute 0 position, 1 normal (float3),
// 2 colour (four bytes, 0-1), 3 texture coordinates (float2), in `buffer`
MTL::VertexDescriptor *vertexLayout(NS::UInteger buffer);
} // namespace Metal

struct Renderer::Backend {
  explicit Backend(Display &display);
  ~Backend();

  struct LoadedMesh {
    MTL::Buffer *vertices = nullptr, *indices = nullptr;
    MTL::Buffer *hullVertices = nullptr; // its outline's hull (OutlineHull.hpp)
    NS::UInteger indexCount = 0;
    // Drawn translucent whatever its material (see hasTranslucentVertices)
    bool translucent = false;
    FrameCounts cost; // what it costs the DS (Primitives.hpp), counted a draw
    Bounds bounds;    // for frustum culling (Culling.hpp)
    bool doubleSided = false;
  };
  // A translucent draw, kept until the end of the frame
  struct Later {
    Mesh mesh;
    Transform where;
    Material material;
    float distance; // from the eye, to draw the farthest first
  };

  void drawNow(Mesh mesh, const Transform &where, const Material &material);
  // The translucent meshes kept so far, farthest first, in the current view
  void drawLater();
  // What's drawn next seen by `camera` in `view` (pixels, from the top left)
  void useCamera(const Camera &camera, PixelRect view);
  void drawOverlay(const Overlay &overlay);
  // A buffer holding `bytes`, kept until the frame's drawn
  MTL::Buffer *frameBuffer(const void *bytes, std::size_t length);

  Display &display;
  Metal::Surface &surface;
  MTL::RenderPipelineState *solid = nullptr, *translucent = nullptr, *overlayPipeline = nullptr;
  // Screen-space outlines: the scene's pipelines with the surfaces' second
  // target, the edge pass's, and its textures (made at the frame's size)
  MTL::RenderPipelineState *solidWithSurface = nullptr, *translucentWithSurface = nullptr,
                           *edgePipeline = nullptr;
  MTL::Texture *edgeColour = nullptr, *surfaces = nullptr, *surfaceSamples = nullptr;
  bool screenEdges = false; // this frame
  void makeEdgeTextures(int width, int height);
  void drawEdges();
  MTL::DepthStencilState *depthWrite = nullptr, *depthTest = nullptr, *noDepth = nullptr;
  std::vector<LoadedMesh> meshes;         // by Mesh::id - 1; unloaded ones have no vertices
  std::vector<MTL::Texture *> textures;   // by Texture::id - 1; unloaded ones are null
  std::vector<bool> texturesDrawn;        // which of them the frame being recorded has drawn
  std::set<std::uint32_t> sampledNearest; // Texture::ids (Desktop::sampleNearest)
  MTL::Texture *blank = nullptr;          // 1 x 1 white, for materials without one
  MTL::Texture *fontAtlas = nullptr;      // the overlay font's letters (Font::atlas)
  std::vector<Later> later;
  FrameCounts counting, last;                   // this frame's so far; the last one's
  std::optional<TextureMemory> textureBudget;   // (Renderer::setTextureBudget)
  std::vector<TexturedVertex> overlayTriangles; // reused each frame

  // This frame's
  MTL::CommandBuffer *commands = nullptr; // the last one's, until this one begins
  // Whether this frame's commands are still being recorded (from beginFrame
  // to endFrame's commit): until they're sent, waiting for them never ends
  bool recording = false;
  MTL::RenderCommandEncoder *encoder = nullptr;
  std::vector<MTL::Buffer *> buffers; // frameBuffer's, released when it's drawn
  // Textures unloaded while the frame was recorded (it may draw them),
  // released when it's drawn
  std::vector<MTL::Texture *> texturesUnloaded;
  // Waits until the GPU is done with what it may still use: the last
  // frame sent, or, while one is recorded, nothing (it isn't sent yet, so
  // what it uses waits for it instead: buffers, texturesUnloaded)
  void waitForTheGpu();
  Environment environment; // this frame's (toon bands, outlines)
  glm::vec3 eye{0.0f};
  glm::mat4 viewProj{1.0f};
  std::optional<Frustum> frustum; // this view's
  PixelRect view;                 // this view's, in pixels
  // The uniforms each draw shares (the shaders' Frame), and Desktop.hpp's
  // vertex snapping, for the rest of the frame
  struct FrameUniforms {
    float viewProj[16];
    float viewport[2];
    float pad0[2];
    float ambient[4];
    float lightDirections[4][4];
    float lightColours[4][4];
    float fogColour[4];
    float fogDensity;
    int lightCount;
    float pad1[2];
  } frameUniforms{};
  float worldSnap = 0, screenSnap = 0;
};

} // namespace ScratchPadd::Scene
