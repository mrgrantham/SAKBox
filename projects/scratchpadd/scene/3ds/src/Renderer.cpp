// The scene layer's 3DS backend, with citro3d: see ../../DESIGN.md. Draws
// are kept during the frame and drawn at its end, once for each eye (the
// right too while the 3D slider is up): the solid meshes, lines and
// wireframes, the translucent meshes farthest first, then the overlay at
// the screen's depth. Lighting is per vertex (scene.v.pica), fog per pixel
// (the GPU's fog table). The GPU draws only triangles, so lines (and a
// wireframe's edges) are quads, two triangles each, that line.v.pica
// widens to a pixel on the screen for each eye. (A geometry shader making
// them hung a 3DS's GPU, though not Azahar's.)
#include "Backend.hpp"

#include <ScratchPadd/Scene/3DS/TextureTiles.hpp>
#include <ScratchPadd/Scene/OverlayText.hpp>
#include <ScratchPadd/Scene/Primitives.hpp>

#include <3ds.h>

#include "line_shbin.h"
#include "overlay_shbin.h"
#include "scene_shbin.h"
#include "toon_shbin.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <utility>

namespace ScratchPadd::Scene {

namespace {

static_assert(sizeof(Vertex) == 36,
              "the GPU reads Scene::Vertex as 3 + 3 floats, 4 bytes and 2 floats");
static_assert(sizeof(Renderer::Backend::LineVertex) == 32,
              "line.v.pica reads a LineVertex as 3 + 3 floats, 4 bytes and a float");
static_assert(sizeof(TexturedVertex) == 20,
              "the GPU reads TexturedVertex as 2 floats, 4 bytes and 2 floats");

// A frame's lines and overlay at most, in linear memory
constexpr std::size_t kArenaBytes = 1 << 20;

// The vertex shader's inputs from a Scene::Vertex: position, normal, colour,
// texture coordinates
void describeSceneVertices(C3D_AttrInfo &attributes) {
  AttrInfo_Init(&attributes);
  AttrInfo_AddLoader(&attributes, 0, GPU_FLOAT, 3);
  AttrInfo_AddLoader(&attributes, 1, GPU_FLOAT, 3);
  AttrInfo_AddLoader(&attributes, 2, GPU_UNSIGNED_BYTE, 4);
  AttrInfo_AddLoader(&attributes, 3, GPU_FLOAT, 2);
}

// An image's pixels in the GPU's order (TextureTiles.hpp: last row first)
// for a GPU_RGBA8 texture, each pixel as bytes A, B, G, R
void tilePixels(const Colour *pixels, int width, int height, std::uint8_t *out) {
  for (int y = 0; y < height; ++y)
    for (int x = 0; x < width; ++x) {
      std::uint8_t *at = out + tiledIndex(x, y, width, height) * 4;
      const Colour &c = pixels[static_cast<std::size_t>(y) * width + x];
      at[0] = c.a;
      at[1] = c.b;
      at[2] = c.g;
      at[3] = c.r;
    }
}

// The overlay font's atlas as a GPU_A8 texture (its alpha alone: 1 byte a
// pixel), read smoothly
std::optional<C3D_Tex> makeFontAtlas() {
  const FontAtlas atlas = Font::platform().atlas();
  C3D_Tex texture;
  if (!C3D_TexInit(&texture, static_cast<u16>(atlas.width), static_cast<u16>(atlas.height), GPU_A8))
    return std::nullopt;
  std::vector<std::uint8_t> tiled(atlas.alpha.size());
  for (int y = 0; y < atlas.height; ++y)
    for (int x = 0; x < atlas.width; ++x)
      tiled[tiledIndex(x, y, atlas.width, atlas.height)] =
          atlas.alpha[static_cast<std::size_t>(y) * static_cast<std::size_t>(atlas.width) +
                      static_cast<std::size_t>(x)];
  C3D_TexLoadImage(&texture, tiled.data(), GPU_TEXFACE_2D, 0);
  C3D_TexSetFilter(&texture, GPU_LINEAR, GPU_LINEAR);
  C3D_TexSetWrap(&texture, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
  return texture;
}

// The next mipmap level of an image: each pixel the average of four
std::vector<Colour> halved(const std::vector<Colour> &image, int width, int height) {
  const int w = std::max(width / 2, 1), h = std::max(height / 2, 1);
  std::vector<Colour> out(static_cast<std::size_t>(w) * h);
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      int sum[4] = {0, 0, 0, 0};
      for (int dy = 0; dy < 2; ++dy)
        for (int dx = 0; dx < 2; ++dx) {
          const Colour &c =
              image[static_cast<std::size_t>(std::min(y * 2 + dy, height - 1)) * width +
                    std::min(x * 2 + dx, width - 1)];
          sum[0] += c.r;
          sum[1] += c.g;
          sum[2] += c.b;
          sum[3] += c.a;
        }
      out[static_cast<std::size_t>(y) * w + x] = {
          static_cast<std::uint8_t>(sum[0] / 4), static_cast<std::uint8_t>(sum[1] / 4),
          static_cast<std::uint8_t>(sum[2] / 4), static_cast<std::uint8_t>(sum[3] / 4)};
    }
  return out;
}

// A transform as citro3d's 4 x 4 matrix
C3D_Mtx toMatrix(const Transform &t) {
  C3D_Mtx m;
  Mtx_Identity(&m);
  for (int row = 0; row < 3; ++row) {
    m.r[row].x = t.m[row][0];
    m.r[row].y = t.m[row][1];
    m.r[row].z = t.m[row][2];
    m.r[row].w = t.m[row][3];
  }
  return m;
}

// How a transform turns normals: the inverse transpose of its rotation and
// scale (a scaled box's normals stay at right angles to its faces)
C3D_Mtx normalMatrix(const Transform &t) {
  const auto &a = t.m;
  const float c00 = a[1][1] * a[2][2] - a[1][2] * a[2][1];
  const float c01 = a[1][2] * a[2][0] - a[1][0] * a[2][2];
  const float c02 = a[1][0] * a[2][1] - a[1][1] * a[2][0];
  const float determinant = a[0][0] * c00 + a[0][1] * c01 + a[0][2] * c02;
  const float d = determinant != 0 ? 1 / determinant : 0;
  C3D_Mtx n;
  Mtx_Identity(&n);
  // (the cofactors over the determinant: the inverse's transpose)
  n.r[0].x = c00 * d;
  n.r[0].y = c01 * d;
  n.r[0].z = c02 * d;
  n.r[1].x = (a[0][2] * a[2][1] - a[0][1] * a[2][2]) * d;
  n.r[1].y = (a[0][0] * a[2][2] - a[0][2] * a[2][0]) * d;
  n.r[1].z = (a[0][1] * a[2][0] - a[0][0] * a[2][1]) * d;
  n.r[2].x = (a[0][1] * a[1][2] - a[0][2] * a[1][1]) * d;
  n.r[2].y = (a[0][2] * a[1][0] - a[0][0] * a[1][2]) * d;
  n.r[2].z = (a[0][0] * a[1][1] - a[0][1] * a[1][0]) * d;
  return n;
}

float channel(std::uint8_t c) { return c / 255.0f; }

// A colour as citro3d clears with it (0xRRGGBBAA) and fogs with it (0xBBGGRR)
u32 clearColour(Colour c) {
  return static_cast<u32>(c.r) << 24 | static_cast<u32>(c.g) << 16 | static_cast<u32>(c.b) << 8 |
         0xFF;
}
u32 fogColour(Colour c) {
  return static_cast<u32>(c.b) << 16 | static_cast<u32>(c.g) << 8 | static_cast<u32>(c.r);
}

// The eye's projection, turned to the top screen: in stereo, each eye
// `separation` apart, objects as far as the target at the screen's depth;
// `aspect` the view's (the whole top screen's, 400 / 240, unless a view's)
C3D_Mtx projectionFor(const Camera &camera, float separation, float aspect) {
  C3D_Mtx p;
  const float fov = C3D_AngleFromDegrees(camera.fieldOfView);
  if (separation == 0) {
    Mtx_PerspTilt(&p, fov, aspect, camera.nearPlane, camera.farPlane, false);
  } else {
    const float focus = std::max<float>((camera.target - camera.eye).length(), camera.nearPlane);
    Mtx_PerspStereoTilt(&p, fov, aspect, camera.nearPlane, camera.farPlane, separation, focus,
                        false);
  }
  return p;
}

float aspectOf(const PixelRect &rect) {
  return static_cast<float>(rect.width) / static_cast<float>(rect.height > 0 ? rect.height : 1);
}

// Toon shading's band table for the GPU's fragment lighting: how much of a
// light shows by the cosine of its angle to the normal (-1 to 1), as
// Types.hpp's toonStep, none facing away
float toonTableAt(float cosine, float bands) {
  return cosine <= 0 ? 0.0f : toonStep(cosine, static_cast<int>(bands));
}

} // namespace

void *Renderer::Backend::Arena::take(std::size_t bytes) {
  const std::size_t start = (used + 15) & ~std::size_t{15};
  if (start + bytes > size)
    return nullptr;
  used = start + bytes;
  return memory + start;
}

Renderer::Backend::Backend(Display &display) : display(display) {
  sceneShaders = DVLB_ParseFile(const_cast<u32 *>(reinterpret_cast<const u32 *>(scene_shbin)),
                                scene_shbin_size);
  overlayShaders = DVLB_ParseFile(const_cast<u32 *>(reinterpret_cast<const u32 *>(overlay_shbin)),
                                  overlay_shbin_size);
  shaderProgramInit(&sceneProgram);
  shaderProgramSetVsh(&sceneProgram, &sceneShaders->DVLE[0]);
  lineShaders =
      DVLB_ParseFile(const_cast<u32 *>(reinterpret_cast<const u32 *>(line_shbin)), line_shbin_size);
  shaderProgramInit(&lineProgram);
  shaderProgramSetVsh(&lineProgram, &lineShaders->DVLE[0]);
  lineMvp = static_cast<int>(shaderInstanceGetUniformLocation(lineProgram.vertexShader, "mvp"));
  lineViewport =
      static_cast<int>(shaderInstanceGetUniformLocation(lineProgram.vertexShader, "viewport"));
  lineMaterial =
      static_cast<int>(shaderInstanceGetUniformLocation(lineProgram.vertexShader, "material"));
  shaderProgramInit(&overlayProgram);
  shaderProgramSetVsh(&overlayProgram, &overlayShaders->DVLE[0]);
  toonShaders =
      DVLB_ParseFile(const_cast<u32 *>(reinterpret_cast<const u32 *>(toon_shbin)), toon_shbin_size);
  shaderProgramInit(&toonProgram);
  shaderProgramSetVsh(&toonProgram, &toonShaders->DVLE[0]);
  const auto toonAt = [&](const char *name) {
    return static_cast<int>(shaderInstanceGetUniformLocation(toonProgram.vertexShader, name));
  };
  toonUniforms = {toonAt("mvp"), toonAt("normalMatrix"), toonAt("material")};
  // The light environment: materials reflect the ambient light as is and
  // each light through its specular term (stepped by the band table), with
  // no smooth diffuse term
  C3D_LightEnvInit(&toonLights);
  const C3D_Material reflects{.ambient = {1, 1, 1},
                              .diffuse = {0, 0, 0},
                              .specular0 = {1, 1, 1},
                              .specular1 = {},
                              .emission = {}};
  C3D_LightEnvMaterial(&toonLights, &reflects);
  for (C3D_Light &light : toonLight) {
    C3D_LightInit(&light, &toonLights);
    C3D_LightDiffuse(&light, 0, 0, 0);
    C3D_LightEnable(&light, false);
  }

  const auto locate = [](const shaderProgram_s &program) {
    const auto at = [&](const char *name) {
      return static_cast<int>(shaderInstanceGetUniformLocation(program.vertexShader, name));
    };
    return SceneUniforms{at("mvp"),      at("normalMatrix"),    at("material"),
                         at("ambient"),  at("lightDirections"), at("lightColours"),
                         at("debugMix"), at("debugAdd"),        at("toon"),
                         at("extrude")};
  };
  sceneUniforms = locate(sceneProgram);
  overlayProjection =
      static_cast<int>(shaderInstanceGetUniformLocation(overlayProgram.vertexShader, "projection"));

  describeSceneVertices(sceneAttributes);
  AttrInfo_Init(&lineAttributes);
  AttrInfo_AddLoader(&lineAttributes, 0, GPU_FLOAT, 3);         // this end
  AttrInfo_AddLoader(&lineAttributes, 1, GPU_FLOAT, 3);         // the other
  AttrInfo_AddLoader(&lineAttributes, 2, GPU_UNSIGNED_BYTE, 4); // colour
  AttrInfo_AddLoader(&lineAttributes, 3, GPU_FLOAT, 1);         // side
  AttrInfo_Init(&overlayAttributes);
  AttrInfo_AddLoader(&overlayAttributes, 0, GPU_FLOAT, 2);         // point
  AttrInfo_AddLoader(&overlayAttributes, 1, GPU_UNSIGNED_BYTE, 4); // colour
  AttrInfo_AddLoader(&overlayAttributes, 2, GPU_FLOAT, 2);         // in the font's atlas
  fontAtlas = makeFontAtlas();

  arena.memory = static_cast<std::uint8_t *>(linearAlloc(kArenaBytes));
  arena.size = arena.memory ? kArenaBytes : 0;
}

Renderer::Backend::~Backend() {
  waitForTheGpu();
  unloaded.frameSent(); // (one that was never ended won't be)
  unloaded.freeDrawn();
  for (std::optional<C3D_Tex> &texture : textures)
    if (texture)
      C3D_TexDelete(&*texture);
  if (fontAtlas)
    C3D_TexDelete(&*fontAtlas);
  for (LoadedMesh &mesh : meshes)
    destroy(mesh);
  linearFree(arena.memory);
  shaderProgramFree(&sceneProgram);
  shaderProgramFree(&lineProgram);
  shaderProgramFree(&overlayProgram);
  shaderProgramFree(&toonProgram);
  DVLB_Free(sceneShaders);
  DVLB_Free(lineShaders);
  DVLB_Free(overlayShaders);
  DVLB_Free(toonShaders);
}

void Renderer::Backend::destroy(LoadedMesh &mesh) {
  linearFree(mesh.vertices);
  linearFree(mesh.indices);
  linearFree(mesh.wireframe);
  linearFree(mesh.hull);
  mesh = {};
}

// An empty frame, which begins once the GPU has finished the last one
// (C3D_FrameSync waits for the screens' refresh, which a slow frame
// outlasts). While a frame's being drawn it can't begin, but the last one
// was waited for as that began
void Renderer::Backend::waitForTheGpu() {
  if (C3D_FrameBegin(0))
    C3D_FrameEnd(GX_CMDLIST_FLUSH); // (nothing in it to flush)
}

void *Renderer::Backend::linear(std::size_t bytes) {
  void *memory = nullptr;
  allocated([&] { return (memory = linearAlloc(bytes)) != nullptr; });
  return memory;
}

// The scene's program, its vertices, the combiner passing the vertex
// colour through, and the frame's lights (unlit draws set their own: see
// setMaterial)
void Renderer::Backend::useScene() {
  if (bound != &sceneProgram) {
    C3D_BindProgram(&sceneProgram);
    bound = &sceneProgram;
  }
  C3D_SetAttrInfo(&sceneAttributes);
  plainColours();
  for (unsigned i = 0; i < Environment::kMostLights; ++i) {
    const bool on = i < environment.lightCount;
    const Vector3 towards = on ? (-environment.lights[i].direction).normalised() : Vector3{};
    C3D_FVUnifSet(GPU_VERTEX_SHADER, sceneUniforms.lightDirections + static_cast<int>(i), towards.x,
                  towards.y, towards.z, 0);
  }
  setDebugView();
}

// The debug view: what the output is made of (usual, normal, light, vertex
// colour), and overdraw's step added
void Renderer::Backend::setDebugView() {
  {
    float mix[4] = {1, 0, 0, 0};
    float add = 0;
    switch (debug.settings.view) {
    case Debug::View::Normal:
      break;
    case Debug::View::Normals:
      mix[0] = 0, mix[1] = 1;
      break;
    case Debug::View::Lighting:
      mix[0] = 0, mix[2] = 1;
      break;
    case Debug::View::VertexColours:
      mix[0] = 0, mix[3] = 1;
      break;
    case Debug::View::Overdraw:
      mix[0] = 0, add = 1.0f / Debug::kOverdrawSteps;
      break;
    }
    C3D_FVUnifSet(GPU_VERTEX_SHADER, sceneUniforms.debugMix, mix[0], mix[1], mix[2], mix[3]);
    C3D_FVUnifSet(GPU_VERTEX_SHADER, sceneUniforms.debugAdd, add, add, add, add > 0 ? 1 : 0);
  }
}

// The draw's transform and material, lit or unlit
void Renderer::Backend::setMaterial(const Material &material, const Transform &where,
                                    const C3D_Mtx &mvp) {
  const SceneUniforms &u = sceneUniforms;
  C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, u.mvp, &mvp);
  const C3D_Mtx normals = normalMatrix(where);
  C3D_FVUnifMtx3x4(GPU_VERTEX_SHADER, u.normalMatrix, &normals);
  const float alpha = static_cast<float>(std::min<int>(material.alpha, 31)) / 31.0f;
  C3D_FVUnifSet(GPU_VERTEX_SHADER, u.material, channel(material.colour.r),
                channel(material.colour.g), channel(material.colour.b), alpha);
  const bool lit = material.shading != Material::Shading::Unlit;
  // Toon shading: each light let through in steps (scene.v.pica's toonStep)
  if (material.shading == Material::Shading::Toon) {
    const int bands = toonBandsFor(material, environment);
    C3D_FVUnifSet(GPU_VERTEX_SHADER, u.toon, static_cast<float>(bands), 1.0f / (bands - 1), 1, 0);
  } else {
    C3D_FVUnifSet(GPU_VERTEX_SHADER, u.toon, 1, 1, 0, 1);
  }
  C3D_FVUnifSet(GPU_VERTEX_SHADER, u.extrude, 0, 0, 0, 0);
  if (lit) {
    C3D_FVUnifSet(GPU_VERTEX_SHADER, u.ambient, channel(environment.ambient.r),
                  channel(environment.ambient.g), channel(environment.ambient.b), 1);
  } else {
    C3D_FVUnifSet(GPU_VERTEX_SHADER, u.ambient, 1, 1, 1, 1);
  }
  for (unsigned i = 0; i < Environment::kMostLights; ++i) {
    const Colour c = i < environment.lightCount ? environment.lights[i].colour : Colour{0, 0, 0};
    C3D_FVUnifSet(GPU_VERTEX_SHADER, u.lightColours + static_cast<int>(i), lit ? channel(c.r) : 0,
                  lit ? channel(c.g) : 0, lit ? channel(c.b) : 0, 0);
  }
}

void Renderer::Backend::drawMesh(const Draw &draw, const C3D_Mtx &viewProjection) {
  LoadedMesh &mesh = meshes[draw.mesh.id - 1];
  C3D_Mtx model = toMatrix(draw.where), mvp;
  Mtx_Multiply(&mvp, &viewProjection, &model);
  if (!mayDraw())
    return;
  if (draw.material.wireframe) {
    if (debug.settings.wireframes) {
      drawWireframe(mesh, mvp, draw.material);
      sent("wireframe of mesh", draw.mesh.id);
    }
    return;
  }
  // Toon per pixel, unless the debug panel says otherwise (or shows a debug
  // view, which the vertex shader draws)
  if (draw.material.shading == Material::Shading::Toon && debug.settings.perPixelToon &&
      debug.settings.view == Debug::View::Normal) {
    useToon(draw.material, draw.where, mvp);
  } else {
    useScene();
    setMaterial(draw.material, draw.where, mvp);
    useTexture(&draw.material);
  }
  // Back faces culled (counter-clockwise is the front), unless either side
  // shows: a double-sided mesh or material
  const bool cull = !mesh.doubleSided && !draw.material.doubleSided && debug.settings.culling;
  C3D_CullFace(cull ? GPU_CULL_BACK_CCW : GPU_CULL_NONE);
  C3D_SetBufInfo(&mesh.buffers);
  if (mesh.indices)
    C3D_DrawElements(GPU_TRIANGLES, mesh.count, C3D_UNSIGNED_SHORT, mesh.indices);
  else
    C3D_DrawArrays(GPU_TRIANGLES, 0, mesh.count);
  sent("mesh", draw.mesh.id);
  if (draw.material.outline)
    drawOutline(mesh, draw, mvp);
}

void Renderer::Backend::plainColours() {
  C3D_LightEnvBind(nullptr);
  C3D_TexEnv *combiner = C3D_GetTexEnv(0);
  C3D_TexEnvInit(combiner);
  C3D_TexEnvSrc(combiner, C3D_Both, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
  C3D_TexEnvFunc(combiner, C3D_Both, GPU_REPLACE);
  C3D_TexEnvInit(C3D_GetTexEnv(1)); // (passes the first stage's on)
  useTexture(nullptr);
}

// The combiner's third stage: what came before times the material's
// texture (colour and alpha), or passed on as it is without one
void Renderer::Backend::useTexture(const Material *material) {
  C3D_TexEnv *stage = C3D_GetTexEnv(2);
  C3D_TexEnvInit(stage);
  if (!material || !material->texture || material->texture.id > textures.size() ||
      !textures[material->texture.id - 1])
    return;
  C3D_TexBind(0, &*textures[material->texture.id - 1]);
  C3D_TexEnvSrc(stage, C3D_Both, GPU_PREVIOUS, GPU_TEXTURE0, GPU_PRIMARY_COLOR);
  C3D_TexEnvFunc(stage, C3D_Both, GPU_MODULATE);
}

void Renderer::Backend::useToon(const Material &material, const Transform &where,
                                const C3D_Mtx &mvp) {
  if (bound != &toonProgram) {
    C3D_BindProgram(&toonProgram);
    bound = &toonProgram;
  }
  C3D_SetAttrInfo(&sceneAttributes);
  // The frame's lights: the ambient, and each light's colour, towards it
  // (w 0: a direction), in the world as the normals are
  C3D_LightEnvAmbient(&toonLights, channel(environment.ambient.r), channel(environment.ambient.g),
                      channel(environment.ambient.b));
  for (unsigned i = 0; i < toonLight.size(); ++i) {
    C3D_Light &light = toonLight[i];
    const bool on = i < environment.lightCount;
    C3D_LightEnable(&light, on);
    if (!on)
      continue;
    const Light &l = environment.lights[i];
    C3D_LightSpecular0(&light, channel(l.colour.r), channel(l.colour.g), channel(l.colour.b));
    const Vector3 towards = (-l.direction).normalised();
    C3D_FVec position = FVec4_New(towards.x, towards.y, towards.z, 0);
    C3D_LightPosition(&light, &position);
  }
  // The band table, made again when the bands change
  const int bands = toonBandsFor(material, environment);
  if (bands != toonTableBands) {
    LightLut_FromFunc(&toonTable, toonTableAt, static_cast<float>(bands), true);
    C3D_LightEnvLut(&toonLights, GPU_LUT_D0, GPU_LUTINPUT_LN, true, &toonTable);
    toonTableBands = bands;
  }
  C3D_LightEnvBind(&toonLights);
  // The combiner: the lighting (ambient and the stepped lights) times the
  // vertex's colour; its alpha the vertex's
  C3D_TexEnv *lighting = C3D_GetTexEnv(0);
  C3D_TexEnvInit(lighting);
  C3D_TexEnvSrc(lighting, C3D_RGB, GPU_FRAGMENT_PRIMARY_COLOR, GPU_FRAGMENT_SECONDARY_COLOR,
                GPU_PRIMARY_COLOR);
  C3D_TexEnvFunc(lighting, C3D_RGB, GPU_ADD);
  C3D_TexEnvSrc(lighting, C3D_Alpha, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
  C3D_TexEnvFunc(lighting, C3D_Alpha, GPU_REPLACE);
  C3D_TexEnv *colour = C3D_GetTexEnv(1);
  C3D_TexEnvInit(colour);
  C3D_TexEnvSrc(colour, C3D_RGB, GPU_PREVIOUS, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
  C3D_TexEnvFunc(colour, C3D_RGB, GPU_MODULATE);
  useTexture(&material);
  // The uniforms: where, the normals' turn, the material's colour and alpha
  C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, toonUniforms.mvp, &mvp);
  const C3D_Mtx normals = normalMatrix(where);
  C3D_FVUnifMtx3x4(GPU_VERTEX_SHADER, toonUniforms.normalMatrix, &normals);
  const float alpha = static_cast<float>(std::min<int>(material.alpha, 31)) / 31.0f;
  C3D_FVUnifSet(GPU_VERTEX_SHADER, toonUniforms.material, channel(material.colour.r),
                channel(material.colour.g), channel(material.colour.b), alpha);
}

// The inverted hull: the mesh again, pushed out along its shared normals,
// its front faces culled so only the rim around it shows, in one colour
// (the shader's debug inputs give it: none of the usual colour, the
// outline's added). Made the first time it's needed: it doubles the mesh's
// vertices in linear memory.
void Renderer::Backend::drawOutline(LoadedMesh &mesh, const Draw &draw, const C3D_Mtx &mvp) {
  // (with the scene's program: the mesh may have been drawn with toon's)
  useScene();
  setMaterial(draw.material, draw.where, mvp);
  if (!mesh.hull) {
    const std::vector<Vertex> hull =
        outlineHullVertices({mesh.vertices, static_cast<std::size_t>(mesh.vertexCount)});
    mesh.hull = static_cast<Vertex *>(linear(hull.size() * sizeof(Vertex)));
    if (!mesh.hull)
      return;
    std::memcpy(mesh.hull, hull.data(), hull.size() * sizeof(Vertex));
    GSPGPU_FlushDataCache(mesh.hull, hull.size() * sizeof(Vertex));
    BufInfo_Init(&mesh.hullBuffers);
    BufInfo_Add(&mesh.hullBuffers, mesh.hull, sizeof(Vertex), 4, 0x3210);
  }
  // Its width in the mesh's own units: the world's, over the transform's
  // average scale
  Scalar scale = 0;
  for (int column = 0; column < 3; ++column)
    scale =
        scale +
        Vector3{draw.where.m[0][column], draw.where.m[1][column], draw.where.m[2][column]}.length();
  scale = scale / 3;
  const float width = scale > 0 ? environment.outline.width / scale : 0;
  const Colour colour = draw.material.outlineColour.value_or(environment.outline.colour);
  const float alpha = static_cast<float>(std::min<int>(draw.material.alpha, 31)) / 31.0f;
  C3D_FVUnifSet(GPU_VERTEX_SHADER, sceneUniforms.extrude, width, 0, 0, 0);
  C3D_FVUnifSet(GPU_VERTEX_SHADER, sceneUniforms.debugMix, 0, 0, 0, 0);
  C3D_FVUnifSet(GPU_VERTEX_SHADER, sceneUniforms.debugAdd, channel(colour.r), channel(colour.g),
                channel(colour.b), alpha);
  C3D_CullFace(GPU_CULL_FRONT_CCW);
  C3D_SetBufInfo(&mesh.hullBuffers);
  if (mesh.indices)
    C3D_DrawElements(GPU_TRIANGLES, mesh.count, C3D_UNSIGNED_SHORT, mesh.indices);
  else
    C3D_DrawArrays(GPU_TRIANGLES, 0, mesh.count);
  sent("outline of mesh", draw.mesh.id);
  C3D_FVUnifSet(GPU_VERTEX_SHADER, sceneUniforms.extrude, 0, 0, 0, 0);
  setDebugView();
}

void Renderer::Backend::sent(const char *what, std::size_t index) {
  const unsigned n = debug.stepCount.load(std::memory_order_relaxed);
  debug.steps[n % kSteps] = {what, eye, static_cast<std::uint16_t>(index)};
  debug.stepCount.store(n + 1, std::memory_order_release);
  ++debug.drawsThisFrame;
}

// Lines in turn (six vertices each), placed by `mvp`, unlit in their
// colours times the material's, widened to a pixel by line.v.pica
void Renderer::Backend::drawLineVertices(const LineVertex *vertices, int count, const C3D_Mtx &mvp,
                                         const Material &material) {
  if (!vertices || count == 0)
    return;
  if (bound != &lineProgram) {
    C3D_BindProgram(&lineProgram);
    bound = &lineProgram;
  }
  C3D_SetAttrInfo(&lineAttributes);
  C3D_CullFace(GPU_CULL_NONE); // (a line's quad faces either way)
  plainColours();
  C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, lineMvp, &mvp);
  const float alpha = static_cast<float>(std::min<int>(material.alpha, 31)) / 31.0f;
  C3D_FVUnifSet(GPU_VERTEX_SHADER, lineMaterial, channel(material.colour.r),
                channel(material.colour.g), channel(material.colour.b), alpha);
  C3D_FVUnifSet(GPU_VERTEX_SHADER, lineViewport, lineViewportSize[0], lineViewportSize[1],
                lineViewportSize[2], lineViewportSize[3]);
  C3D_BufInfo buffers;
  BufInfo_Init(&buffers);
  BufInfo_Add(&buffers, vertices, sizeof(LineVertex), 4, 0x3210);
  C3D_SetBufInfo(&buffers);
  C3D_DrawArrays(GPU_TRIANGLES, 0, count);
}

// Writes the line from `a` to `b` as six LineVertex at `out` (two
// triangles: one side's corners, a and b, then the other's)
void writeLine(Renderer::Backend::LineVertex *out, const Vector3 &a, const Vector3 &b,
               Colour colourA, Colour colourB) {
  using LineVertex = Renderer::Backend::LineVertex;
  const LineVertex aPlus{a, b, colourA, 1}, aMinus{a, b, colourA, -1};
  // (seen from b, the line points the other way: its sides swap)
  const LineVertex bPlus{b, a, colourB, -1}, bMinus{b, a, colourB, 1};
  out[0] = aPlus;
  out[1] = bPlus;
  out[2] = bMinus;
  out[3] = aPlus;
  out[4] = bMinus;
  out[5] = aMinus;
}

// A mesh's triangles' edges as lines, each once, in its vertex colours
// times the material's (unlit); made the first time
void Renderer::Backend::drawWireframe(LoadedMesh &mesh, const C3D_Mtx &mvp,
                                      const Material &material) {
  if (!mesh.wireframe) {
    // Each triangle's corners (its indices, or the vertices in turn), and
    // each place an id, so edges in the same place are one
    const auto corner = [&](std::size_t i) {
      return mesh.triangles.empty() ? static_cast<std::uint32_t>(i) : mesh.triangles[i];
    };
    const std::size_t corners =
        mesh.triangles.empty() ? static_cast<std::size_t>(mesh.count) : mesh.triangles.size();
    std::map<std::array<float, 3>, std::uint32_t> places;
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::pair<std::uint32_t, std::uint32_t>>
        edges; // (by places: the vertices)
    const auto placeOf = [&](std::uint32_t v) {
      const Vector3 &p = mesh.vertices[v].position;
      return places.try_emplace({p.x, p.y, p.z}, static_cast<std::uint32_t>(places.size()))
          .first->second;
    };
    for (std::size_t t = 0; t + 2 < corners; t += 3) {
      for (std::size_t side = 0; side < 3; ++side) {
        const std::uint32_t a = corner(t + side), b = corner(t + (side + 1) % 3);
        const std::uint32_t pa = placeOf(a), pb = placeOf(b);
        edges.try_emplace({std::min(pa, pb), std::max(pa, pb)}, std::make_pair(a, b));
      }
    }
    mesh.wireframeVertices = static_cast<int>(edges.size() * 6);
    mesh.wireframe = static_cast<LineVertex *>(linear(edges.size() * 6 * sizeof(LineVertex)));
    if (!mesh.wireframe)
      return;
    LineVertex *out = mesh.wireframe;
    for (const auto &[where, ends] : edges) {
      const Vertex &a = mesh.vertices[ends.first], &b = mesh.vertices[ends.second];
      writeLine(out, a.position, b.position, a.colour, b.colour);
      out += 6;
    }
    GSPGPU_FlushDataCache(mesh.wireframe, edges.size() * 6 * sizeof(LineVertex));
    mesh.triangles = {}; // (no longer needed)
  }
  drawLineVertices(mesh.wireframe, mesh.wireframeVertices, mvp, material);
}

void Renderer::Backend::drawLineBatches(const C3D_Mtx &viewProjection, std::uint8_t view) {
  if (!lineVertices)
    return;
  for (const Lines &batch : lines) {
    if (batch.view != view)
      continue;
    if (!mayDraw())
      return;
    Material material;
    material.colour = batch.colour;
    drawLineVertices(lineVertices + batch.first / 2 * 6, static_cast<int>(batch.count / 2 * 6),
                     viewProjection, material);
    sent("lines", static_cast<std::size_t>(&batch - lines.data()));
  }
}

// The combiner for the overlay: each vertex's colour, its alpha times the
// font atlas's (the letters' edges; 255 in its solid corner, the shapes')
void Renderer::Backend::overlayColours() {
  C3D_TexBind(0, &*fontAtlas);
  C3D_TexEnv *stage = C3D_GetTexEnv(0);
  C3D_TexEnvInit(stage);
  C3D_TexEnvSrc(stage, C3D_RGB, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
  C3D_TexEnvFunc(stage, C3D_RGB, GPU_REPLACE);
  C3D_TexEnvSrc(stage, C3D_Alpha, GPU_PRIMARY_COLOR, GPU_TEXTURE0, GPU_PRIMARY_COLOR);
  C3D_TexEnvFunc(stage, C3D_Alpha, GPU_MODULATE);
  C3D_TexEnvInit(C3D_GetTexEnv(1)); // (passed on)
  C3D_TexEnvInit(C3D_GetTexEnv(2));
}

void Renderer::Backend::drawOverlay() {
  if (!overlayVertices || !fontAtlas || !mayDraw())
    return;
  C3D_BindProgram(&overlayProgram);
  bound = &overlayProgram;
  C3D_SetAttrInfo(&overlayAttributes);
  plainColours(); // (no fragment lighting)
  overlayColours();
  C3D_CullFace(GPU_CULL_NONE);
  C3D_BufInfo buffers;
  BufInfo_Init(&buffers);
  BufInfo_Add(&buffers, overlayVertices, sizeof(TexturedVertex), 3, 0x210);
  C3D_SetBufInfo(&buffers);
  // Points, from the top-left, across the turned screen
  C3D_Mtx projection;
  Mtx_OrthoTilt(&projection, 0, static_cast<float>(display.width()),
                static_cast<float>(display.height()), 0, 0, 1, false);
  C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, overlayProjection, &projection);
  C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
  C3D_FogGasMode(GPU_NO_FOG, GPU_PLAIN_DENSITY, false);
  C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA,
                 GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
  C3D_DrawArrays(GPU_TRIANGLES, 0, static_cast<int>(overlayTriangles.size()));
  sent("overlay", 0);
}

// The frame's lines and overlay triangles written into linear memory, once
// for both eyes (nothing if they don't fit)
void Renderer::Backend::copyFrameVertices() {
  arena.used = 0; // (the last frame's drawing is done)
  overlayVertices = nullptr;
  lineVertices = nullptr;
  if (lineEnds.size() >= 2) {
    const std::size_t count = lineEnds.size() / 2;
    lineVertices = static_cast<LineVertex *>(arena.take(count * 6 * sizeof(LineVertex)));
    if (lineVertices) {
      for (std::size_t l = 0; l < count; ++l)
        writeLine(lineVertices + l * 6, lineEnds[l * 2], lineEnds[l * 2 + 1], Colour{}, Colour{});
      GSPGPU_FlushDataCache(lineVertices, count * 6 * sizeof(LineVertex));
    }
  }
  if (!overlayTriangles.empty()) {
    const std::size_t bytes = overlayTriangles.size() * sizeof(TexturedVertex);
    overlayVertices = static_cast<TexturedVertex *>(arena.take(bytes));
    if (overlayVertices) {
      std::memcpy(overlayVertices, overlayTriangles.data(), bytes);
      GSPGPU_FlushDataCache(overlayVertices, bytes);
    }
  }
}

void Renderer::Backend::useViewport(const PixelRect &rect) {
  // The top screen's render target is turned: 240 x 400, its x up the
  // screen from the bottom, its y across from the right
  const int width = display.width(), height = display.height();
  C3D_SetViewport(static_cast<u32>(height - (rect.y + rect.height)),
                  static_cast<u32>(width - (rect.x + rect.width)), static_cast<u32>(rect.height),
                  static_cast<u32>(rect.width));
  // (the line shader's: half the view's size in the target, and one over it)
  lineViewportSize[0] = static_cast<float>(rect.height) / 2;
  lineViewportSize[1] = static_cast<float>(rect.width) / 2;
  lineViewportSize[2] = 1.0f / static_cast<float>(std::max(rect.height, 1));
  lineViewportSize[3] = 1.0f / static_cast<float>(std::max(rect.width, 1));
}

void Renderer::Backend::drawEye(C3D_RenderTarget *target, float separation) {
  // (the frame's first view sets the background and fog: they're the frame's)
  const Camera &frameCamera = views.front().camera;
  C3D_RenderTargetClear(target, C3D_CLEAR_ALL,
                        clearColour(environment.backgroundSeen(frameCamera.farPlane)), 0);
  C3D_FrameDrawOn(target);

  // Fog, by each pixel's depth (exp(-density x distance), as on desktops)
  const Debug::Settings &s = debug.settings;
  if (environment.fog.density > Scalar(0) && s.fog && s.view == Debug::View::Normal) {
    FogLut_Exp(&fog, environment.fog.density, 1, frameCamera.nearPlane, frameCamera.farPlane);
    C3D_FogGasMode(GPU_FOG, GPU_PLAIN_DENSITY, false);
    C3D_FogColor(fogColour(environment.fog.colour));
    C3D_FogLutBind(&fog);
  } else {
    C3D_FogGasMode(GPU_NO_FOG, GPU_PLAIN_DENSITY, false);
  }
  C3D_CullFace(GPU_CULL_NONE);

  // Overdraw (a debug view): every mesh's every pixel adds a step, with no
  // depth test, so the brighter, the more often it was drawn
  const bool overdraw = s.view == Debug::View::Overdraw;
  const auto additive = [] {
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ONE, GPU_ONE, GPU_ONE);
  };

  // Each view in its part of the screen, with its camera
  for (std::size_t v = 0; v < views.size(); ++v) {
    const View &seen = views[v];
    const auto index = static_cast<std::uint8_t>(v);
    useViewport(seen.rect);
    const C3D_Mtx projection = projectionFor(seen.camera, separation, aspectOf(seen.rect));
    C3D_Mtx viewProjection;
    Mtx_Multiply(&viewProjection, &projection, &seen.look);

    // Solid meshes and lines
    if (overdraw) {
      additive();
    } else {
      C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL);
      C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
      // (a texel more than half see-through isn't drawn, as the DS's images
      // have it, their alpha one bit: a card's rounded corners, an icon's
      // ground; solid meshes' own alpha is whole, so it's the texel's)
      C3D_AlphaTest(true, GPU_GEQUAL, 128);
    }
    if (s.meshes)
      for (const Draw &draw : solid)
        if (draw.view == index)
          drawMesh(draw, viewProjection);
    if (s.lines && !overdraw)
      drawLineBatches(viewProjection, index);

    // Translucent ones, farthest first, blending over what's behind them
    // without hiding what's drawn after
    C3D_AlphaTest(false, GPU_ALWAYS, 0);
    if (!overdraw) {
      C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_COLOR);
      C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA,
                     GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
    }
    if (s.translucent)
      for (const Draw &draw : later)
        if (draw.view == index)
          drawMesh(draw, viewProjection);
  }

  // The overlay over the whole screen
  useViewport({0, 0, display.width(), display.height()});
  if (s.overlay)
    drawOverlay();
}

Renderer::Renderer(Display &display) : backend_(std::make_unique<Backend>(display)) {}

Renderer::~Renderer() = default;

Mesh Renderer::load(const MeshData &mesh) {
  Backend &b = *backend_;
  Backend::LoadedMesh loaded;
  std::vector<std::uint32_t> indices = triangleList(mesh);
  const std::size_t vertexCount = mesh.vertices.size();
  if (mesh.vertices.empty() || indices.empty()) {
    // Nothing to draw: no memory taken (libctru gives 0 bytes the address
    // of what's allocated next, and one is then freed for the other)
    b.meshes.push_back(std::move(loaded));
    return Mesh{static_cast<std::uint32_t>(b.meshes.size())};
  }
  if (vertexCount <= 65536) {
    loaded.vertices = static_cast<Vertex *>(b.linear(mesh.vertices.size_bytes()));
    loaded.indices = static_cast<std::uint16_t *>(b.linear(indices.size() * sizeof(std::uint16_t)));
    if (!loaded.vertices || !loaded.indices) { // (no room for both: no mesh)
      Backend::destroy(loaded);
      return {};
    }
    std::memcpy(loaded.vertices, mesh.vertices.data(), mesh.vertices.size_bytes());
    GSPGPU_FlushDataCache(loaded.vertices, mesh.vertices.size_bytes());
    for (std::size_t i = 0; i < indices.size(); ++i)
      loaded.indices[i] = static_cast<std::uint16_t>(indices[i]);
    GSPGPU_FlushDataCache(loaded.indices, indices.size() * sizeof(std::uint16_t));
    loaded.triangles = std::move(indices);
    loaded.count = static_cast<int>(loaded.triangles.size());
    loaded.vertexCount = static_cast<int>(vertexCount);
  } else {
    // Too many for 16-bit indices: each triangle's vertices in turn
    loaded.vertices = static_cast<Vertex *>(b.linear(indices.size() * sizeof(Vertex)));
    if (!loaded.vertices)
      return {};
    for (std::size_t i = 0; i < indices.size(); ++i)
      loaded.vertices[i] = mesh.vertices[indices[i]];
    GSPGPU_FlushDataCache(loaded.vertices, indices.size() * sizeof(Vertex));
    loaded.count = static_cast<int>(indices.size());
    loaded.vertexCount = loaded.count;
  }
  BufInfo_Init(&loaded.buffers);
  BufInfo_Add(&loaded.buffers, loaded.vertices, sizeof(Vertex), 4, 0x3210);
  loaded.translucent = hasTranslucentVertices(mesh);
  loaded.bounds = boundsOf(mesh);
  loaded.doubleSided = mesh.doubleSided;
  const unsigned triangles = static_cast<unsigned>(loaded.count / 3);
  loaded.cost = {triangles, triangles * 3, 0};
  b.meshes.push_back(std::move(loaded));
  return Mesh{static_cast<std::uint32_t>(b.meshes.size())};
}

Texture Renderer::load(const TextureImage &image) {
  // The GPU's textures are 8 to 1024 a side, in powers of two
  const auto fits = [](int side) { return side >= 8 && side <= 1024 && (side & (side - 1)) == 0; };
  const std::size_t count =
      static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height);
  if (!fits(image.width) || !fits(image.height) ||
      (!image.pixels.empty() && image.pixels.size() < count))
    return {};
  // Its mipmap levels down to 8 a side (the smallest tile), each tiled and
  // loaded in turn
  int levels = 1;
  while ((image.width >> levels) >= 8 && (image.height >> levels) >= 8)
    ++levels;
  C3D_Tex texture;
  const auto make = [&] {
    return levels > 1 ? C3D_TexInitMipmap(&texture, static_cast<u16>(image.width),
                                          static_cast<u16>(image.height), GPU_RGBA8)
                      : C3D_TexInit(&texture, static_cast<u16>(image.width),
                                    static_cast<u16>(image.height), GPU_RGBA8);
  };
  if (!backend_->allocated(make))
    return {};
  texture.maxLevel = static_cast<u8>(levels - 1);
  // (a blank one: see-through, filled later by replace)
  std::vector<Colour> level =
      image.pixels.empty()
          ? std::vector<Colour>(count, Colour{0, 0, 0, 0})
          : std::vector<Colour>(image.pixels.begin(),
                                image.pixels.begin() + static_cast<std::ptrdiff_t>(count));
  backend_->keptPending = {image.width, image.height, level};
  int width = image.width, height = image.height;
  std::vector<std::uint8_t> tiled;
  for (int i = 0; i < levels; ++i) {
    tiled.assign(static_cast<std::size_t>(width) * height * 4, 0);
    tilePixels(level.data(), width, height, tiled.data());
    C3D_TexLoadImage(&texture, tiled.data(), GPU_TEXFACE_2D, i);
    if (i + 1 < levels) {
      level = halved(level, width, height);
      width /= 2;
      height /= 2;
    }
  }
  C3D_TexSetFilter(&texture, GPU_LINEAR, GPU_LINEAR);
  C3D_TexSetFilterMipmap(&texture, GPU_LINEAR);
  C3D_TexSetWrap(&texture, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
  backend_->textures.push_back(texture);
  backend_->kept.push_back(std::move(backend_->keptPending));
  return {static_cast<std::uint32_t>(backend_->textures.size())};
}

bool Renderer::replace(Texture texture, const TextureImage &image, int firstRow) {
  if (!texture || texture.id > backend_->textures.size() || !backend_->textures[texture.id - 1] ||
      firstRow < 0 ||
      image.pixels.size() <
          static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height))
    return false;
  // The band into the kept pixels; then made as a new texture from them,
  // moved into this one's place
  const Backend::KeptPixels &kept = backend_->kept[texture.id - 1];
  if (image.width != kept.width || firstRow + image.height > kept.height)
    return false;
  std::vector<Colour> whole = kept.pixels;
  std::copy(image.pixels.begin(),
            image.pixels.begin() + static_cast<std::ptrdiff_t>(image.width) * image.height,
            whole.begin() + static_cast<std::ptrdiff_t>(firstRow) * kept.width);
  const Texture made = load({kept.width, kept.height, whole});
  if (!made)
    return false;
  // (the frame being drawn may use the old one)
  backend_->unloaded.add(
      [old = *backend_->textures[texture.id - 1]]() mutable { C3D_TexDelete(&old); });
  backend_->textures[texture.id - 1] = backend_->textures[made.id - 1];
  backend_->kept[texture.id - 1] = std::move(backend_->kept[made.id - 1]);
  backend_->textures.pop_back(); // (made was the last)
  backend_->kept.pop_back();
  return true;
}

void Renderer::unload(Texture texture) {
  Backend &b = *backend_;
  if (!texture || texture.id > b.textures.size() || b.kept[texture.id - 1].width == 0)
    return;
  b.kept[texture.id - 1] = {}; // (the CPU's copy: no frame draws it)
  b.unloaded.add([&b, id = texture.id] {
    C3D_TexDelete(&*b.textures[id - 1]);
    b.textures[id - 1].reset();
  });
}

void Renderer::unload(Mesh mesh) {
  if (!mesh || mesh.id > backend_->meshes.size())
    return;
  Backend &b = *backend_;
  if (std::exchange(b.meshes[mesh.id - 1].unloaded, true))
    return;
  b.unloaded.add([&b, id = mesh.id] { Backend::destroy(b.meshes[id - 1]); });
}

void Renderer::beginFrame(const Camera &camera, const Environment &environment) {
  Backend &b = *backend_;
  b.unloaded.frameBegins();
  b.environment = environment;
  b.views.clear();
  beginView(camera, {});
  b.solid.clear();
  b.later.clear();
  b.lineEnds.clear();
  b.lines.clear();
  b.counting = {};
  overlay_.clear();
}

void Renderer::beginView(const Camera &camera, const Viewport &viewport) {
  Backend &b = *backend_;
  if (b.views.size() >= 255)
    return; // (a frame's views are counted in a byte)
  b.camera = camera;
  Mtx_LookAt(&b.view, FVec3_New(camera.eye.x, camera.eye.y, camera.eye.z),
             FVec3_New(camera.target.x, camera.target.y, camera.target.z),
             FVec3_New(camera.up.x, camera.up.y, camera.up.z), false);
  const PixelRect rect = pixelsOf(viewport, b.display.width(), b.display.height());
  b.views.push_back({camera, b.view, rect});
  // What the camera sees, its sides moved out a little: in stereo each eye
  // sees a little further to its side
  b.frustum.emplace(camera, aspectOf(rect), 1.15f);
}

void Renderer::draw(Mesh mesh, const Transform &where, const Material &material) {
  Backend &b = *backend_;
  if (!mesh || mesh.id > b.meshes.size())
    return;
  const Backend::LoadedMesh &loaded = b.meshes[mesh.id - 1];
  if (!loaded.vertices || loaded.unloaded)
    return;
  // Wholly out of view: not drawn (Culling.hpp)
  if (b.debug.settings.culling && b.frustum->outside(loaded.bounds, where)) {
    ++b.counting.culled;
    return;
  }
  const float distance = (where.position() - b.camera.eye).length();
  const auto view = static_cast<std::uint8_t>(b.views.size() - 1);
  if (material.alpha < 31 || loaded.translucent)
    b.later.push_back({mesh, where, material, distance, view});
  else
    b.solid.push_back({mesh, where, material, distance, view});
  b.counting += loaded.cost;
  ++b.counting.draws;
}

void Renderer::drawLines(std::span<const Vector3> ends, Colour colour) {
  if (ends.size() < 2)
    return;
  Backend &b = *backend_;
  const std::size_t count = ends.size() / 2 * 2;
  b.lines.push_back(
      {b.lineEnds.size(), count, colour, static_cast<std::uint8_t>(b.views.size() - 1)});
  b.lineEnds.insert(b.lineEnds.end(), ends.begin(),
                    ends.begin() + static_cast<std::ptrdiff_t>(count));
  // (each line: two triangles)
  b.counting.polygons += static_cast<unsigned>(count);
  b.counting.vertices += static_cast<unsigned>(count * 3);
  ++b.counting.draws;
}

bool Renderer::toScreen(const Vector3 &point, float &x, float &y) const {
  const Backend &b = *backend_;
  // The mono projection, not turned to the screen: x across, y up, in the
  // current view
  const PixelRect rect = b.views.empty() ? PixelRect{0, 0, b.display.width(), b.display.height()}
                                         : b.views.back().rect;
  C3D_Mtx projection, viewProjection;
  Mtx_Persp(&projection, C3D_AngleFromDegrees(b.camera.fieldOfView), aspectOf(rect),
            b.camera.nearPlane, b.camera.farPlane, false);
  Mtx_Multiply(&viewProjection, &projection, &b.view);
  const C3D_FVec clip = Mtx_MultiplyFVec4(&viewProjection, FVec4_New(point.x, point.y, point.z, 1));
  if (clip.w <= 0)
    return false;
  x = static_cast<float>(rect.x) + (clip.x / clip.w * 0.5f + 0.5f) * static_cast<float>(rect.width);
  y = static_cast<float>(rect.y) +
      (0.5f - clip.y / clip.w * 0.5f) * static_cast<float>(rect.height);
  return true;
}

void Renderer::endFrame() {
  Backend &b = *backend_;
  std::ranges::stable_sort(b.later, [](const Backend::Draw &x, const Backend::Draw &y) {
    return x.distance > y.distance;
  });
  const Debug::Settings &debug = b.debug.settings;
  b.debug.drawingSince.store(osGetTime(), std::memory_order_relaxed);
  b.debug.drawing.store(true, std::memory_order_release);
  // Finding a hang: one more draw a frame every half second (30 frames),
  // back to one when it's turned on
  if (debug.findHang) {
    if (++b.debug.framesAtLimit >= 30 && b.debug.drawLimit <= b.debug.drawsLastFrame) {
      ++b.debug.drawLimit;
      b.debug.framesAtLimit = 0;
    }
  } else {
    b.debug.drawLimit = 1;
    b.debug.framesAtLimit = 0;
  }
  b.debug.drawsThisFrame = 0;
  // The probe's cross (a debug setting), over everything
  if (debug.probe) {
    const auto x = static_cast<float>(debug.probeX), y = static_cast<float>(debug.probeY);
    overlay_.rectangle(x - 6, y, 4, 1, {255, 0, 255});
    overlay_.rectangle(x + 3, y, 4, 1, {255, 0, 255});
    overlay_.rectangle(x, y - 6, 1, 4, {255, 0, 255});
    overlay_.rectangle(x, y + 3, 1, 4, {255, 0, 255});
  }
  // The overlay's shapes, then its text over them, as triangles
  overlayVertices(overlay_, b.overlayTriangles);

  // Each eye apart by the slider (a third of it, as devkitPro's examples
  // have it), or one with it down
  const float separation = debug.stereo ? osGet3DSliderState() / 3 : 0;
  C3D_FrameBegin(C3D_FRAME_SYNCDRAW); // (the GPU's done with the last frame)
  b.unloaded.freeDrawn();
  b.copyFrameVertices();
  b.bound = nullptr;
  b.eye = 1;
  b.drawEye(b.display.left(), -separation);
  if (separation > 0) {
    b.eye = 2;
    b.drawEye(b.display.right(), separation);
  }
  C3D_FrameEnd(0);
  b.unloaded.frameSent();

  // The probe: the pixel under the cross, from the frame the screen shows
  // now or the one before (the top screen's framebuffer is turned: 240
  // pixels a column, from the bottom, 3 bytes a pixel, blue first)
  if (debug.probe) {
    u16 height = 0, width = 0; // (as the framebuffer is laid out: 240 x 400)
    const u8 *pixels = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, &height, &width);
    const int x = std::clamp(debug.probeX, 0, 399), y = std::clamp(debug.probeY, 0, 239);
    const u8 *pixel = pixels + (static_cast<std::size_t>(x) * 240 + (239 - y)) * 3;
    b.debug.probed = {pixel[2], pixel[1], pixel[0]};
  }

  b.times = {C3D_GetDrawingTime(), C3D_GetProcessingTime()};
  b.last = std::exchange(b.counting, {});
  b.debug.drawsLastFrame = b.debug.drawsThisFrame;
  overlay_.clear();
  b.debug.drawing.store(false, std::memory_order_release);
}

Capabilities Renderer::capabilities() const { return {}; }

// (the 3DS's textures are in its 128 MB of main memory: not counted)
std::optional<TextureMemory> Renderer::textureMemory() const { return std::nullopt; }

void Renderer::setTextureBudget(const TextureMemory &) {}

FrameCounts Renderer::lastFrame() const { return backend_->last; }

FrameTimes Renderer::lastFrameTimes() const { return backend_->times; }

} // namespace ScratchPadd::Scene
