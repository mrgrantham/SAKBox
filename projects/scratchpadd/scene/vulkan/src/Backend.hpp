// Backend.hpp - the Vulkan backend's state behind Scene::Renderer (private
// to the backend; Desktop.hpp's extras reach it through Renderer::backend())
#pragma once

#include "Surface.hpp"

#include <ScratchPadd/Scene/Culling.hpp>
#include <ScratchPadd/Scene/Desktop/Display.hpp>
#include <ScratchPadd/Scene/OutlineHull.hpp>
#include <ScratchPadd/Scene/OverlayText.hpp>
#include <ScratchPadd/Scene/Primitives.hpp>
#include <ScratchPadd/Scene/Scene.hpp>

#include <glm/glm.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <vector>

namespace ScratchPadd::Scene {

struct Renderer::Backend {
  explicit Backend(Display &display);
  ~Backend();

  struct LoadedMesh {
    Vulkan::Buffer vertices, indices;
    Vulkan::Buffer hullVertices; // its outline's hull (OutlineHull.hpp)
    std::uint32_t indexCount = 0;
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
  // Room in a buffer for this frame's vertices (drawLines', the overlay's)
  struct Slice {
    VkBuffer buffer;
    VkDeviceSize offset;
  };

  void drawNow(Mesh mesh, const Transform &where, const Material &material);
  // The translucent meshes kept so far, farthest first, in the current view
  void drawLater();
  // What's drawn next seen by `camera` in `view` (pixels, from the top
  // left): its uniforms in the next of the frame's slices, that slice's set
  // bound
  void useCamera(const Camera &camera, PixelRect view);
  void drawOverlay(const Overlay &overlay);
  // `bytes` copied into this frame's buffers, kept until the frame's drawn
  Slice frameBytes(const void *bytes, std::size_t length);

  Display &display;
  Vulkan::Surface &surface;
  VkShaderModule sceneVertex = VK_NULL_HANDLE, sceneFragment = VK_NULL_HANDLE,
                 overlayVertex = VK_NULL_HANDLE, overlayFragment = VK_NULL_HANDLE;
  VkDescriptorSetLayout frameLayout = VK_NULL_HANDLE;
  VkPipelineLayout sceneLayout = VK_NULL_HANDLE, overlayLayout = VK_NULL_HANDLE;
  // The scene's pipelines (makeScenePipelines): solid and translucent, each
  // filled (both sides, or the back culled), an outline's hull (fronts
  // culled) or a wireframe; lines
  struct ScenePipelines {
    VkPipeline solid = VK_NULL_HANDLE, translucent = VK_NULL_HANDLE, solidCulled = VK_NULL_HANDLE,
               translucentCulled = VK_NULL_HANDLE, solidHull = VK_NULL_HANDLE,
               translucentHull = VK_NULL_HANDLE, solidWire = VK_NULL_HANDLE,
               translucentWire = VK_NULL_HANDLE, lines = VK_NULL_HANDLE;
    std::array<VkPipeline, 9> all() const {
      return {solid,     translucent,     solidCulled, translucentCulled,
              solidHull, translucentHull, solidWire,   translucentWire,
              lines};
    }
  };
  // Drawing to the frame, or with screen-space outlines' surfaces too
  ScenePipelines plain, withSurface;
  const ScenePipelines &scene() const { return screenEdges ? withSurface : plain; }
  VkPipeline overlayPipeline = VK_NULL_HANDLE;
  // Screen-space outlines: the shaders, the edge pass's pipeline (its layout
  // and the images' descriptor set), and its images at the frame's size:
  // the frame's colour and the surfaces (resolved), the surfaces' samples
  VkShaderModule sceneFragmentWithSurface = VK_NULL_HANDLE, edgeVertex = VK_NULL_HANDLE,
                 edgeFragment = VK_NULL_HANDLE;
  VkDescriptorSetLayout edgeSetLayout = VK_NULL_HANDLE;
  VkPipelineLayout edgeLayout = VK_NULL_HANDLE;
  VkPipeline edgePipeline = VK_NULL_HANDLE;
  VkDescriptorPool edgeDescriptors = VK_NULL_HANDLE;
  VkDescriptorSet edgeSet = VK_NULL_HANDLE;
  VkSampler edgeSampler = VK_NULL_HANDLE;
  Vulkan::Image edgeColour, surfaces, surfaceSamples;
  int edgeWidth = 0, edgeHeight = 0;
  bool screenEdges = false; // this frame
  void makeEdgePipeline();
  void makeEdgeImages(int width, int height);
  void drawEdges();
  VkDescriptorPool descriptors = VK_NULL_HANDLE;
  // Each view's FrameUniforms in a slice of frameUniformBuffer (the GPU
  // reads them when the frame runs, so each view keeps its own), each with
  // its set: at most kMostViews a frame (more draw with the last one's)
  static constexpr int kMostViews = 8;
  static constexpr VkDeviceSize kViewStride = 256; // (the most any GPU aligns to)
  std::array<VkDescriptorSet, kMostViews> frameSets{};
  int views = 0; // this frame's so far
  // Materials' textures (set 1 of the scene's layout): each one's image and
  // set, by Texture::id - 1 (unloaded ones have no set), and a 1 x 1 white
  // one for materials without
  struct LoadedTexture {
    Vulkan::Image image;
    // Its set, in a pool of its own: there's always one for another texture
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;
    // What the GPU copies its changed rows from, made the first time they
    // are; a frame drawn copies from it once at most
    Vulkan::Buffer staging;
    bool drawn = false; // by the frame being recorded, or the last one
  };
  // `image` as a texture, sampled by `sampler` (textureSampler, or
  // nearestSampler); no set, and the image destroyed, if there's no memory
  LoadedTexture makeLoadedTexture(Vulkan::Image image, VkSampler sampler);
  VkDescriptorSetLayout textureLayout = VK_NULL_HANDLE;
  VkSampler textureSampler = VK_NULL_HANDLE;
  // Desktop::sampleNearest's: its textures' ids, and their sampler
  std::set<std::uint32_t> sampledNearest;
  VkSampler nearestSampler = VK_NULL_HANDLE;
  VkSampler samplerFor(std::uint32_t textureId) const {
    return sampledNearest.contains(textureId) ? nearestSampler : textureSampler;
  }
  std::vector<LoadedTexture> textures;
  // Each texture's pixels, kept (by Texture::id - 1) until it's unloaded:
  // replace changes rows of them, which are sent when it's next drawn
  struct KeptPixels {
    int width = 0, height = 0;
    std::vector<Colour> pixels;
    int changedFrom = 0, changedTo = 0; // rows not sent yet (none: 0 and 0)
  };
  std::vector<KeptPixels> kept;
  // `texture`'s set for a draw now, its changed rows sent first; null if
  // there's no such texture
  VkDescriptorSet readyToDraw(Texture texture);
  // Another texture in `id`'s place, its kept pixels sent when it's next
  // drawn: what the frame being recorded has drawn keeps the old one
  void remake(std::uint32_t id);
  // This frame's changed pictures sent, in commands the GPU runs before the
  // frame's own; begun by the first
  VkCommandBuffer uploads = VK_NULL_HANDLE;
  bool uploading = false;
  LoadedTexture blank;
  LoadedTexture fontAtlas;           // the overlay font's letters (Font::atlas)
  Vulkan::Buffer frameUniformBuffer; // each view's FrameUniforms, written each frame
  std::vector<LoadedMesh> meshes;    // by Mesh::id - 1; unloaded ones have no vertices
  std::vector<Later> later;
  FrameCounts counting, last;                   // this frame's so far; the last one's
  std::optional<TextureMemory> textureBudget;   // (Renderer::setTextureBudget)
  std::vector<TexturedVertex> overlayTriangles; // reused each frame
  // frameBytes' buffers, reused each frame (the last ones filled so far)
  std::vector<Vulkan::Buffer> frameBuffers;
  std::size_t frameBufferAt = 0;
  VkDeviceSize frameBufferUsed = 0;

  // This frame's
  bool recording = false;
  // Textures and meshes unloaded while the frame was recorded (it may draw
  // them), destroyed once it's drawn (the next beginFrame)
  std::vector<LoadedTexture> texturesUnloaded;
  std::vector<LoadedMesh> meshesUnloaded;
  void destroy(LoadedTexture &texture);
  void destroy(LoadedMesh &mesh);
  // Destroys a texture once nothing draws it: the frame being recorded, if
  // there's one, may
  void letGo(LoadedTexture &texture);
  Environment environment; // (toon bands, outlines)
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
  } frameUniforms{}; // (this frame's; each view's camera written into it)
  float worldSnap = 0, screenSnap = 0;
};

} // namespace ScratchPadd::Scene
