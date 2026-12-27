// A desktop backend (built once for each: Renderer_opengl_test,
// Renderer_metal_test, Renderer_vulkan_test), drawing into a hidden window: each test draws a
// frame and reads its pixels back (Desktop::readPixel). Without a display,
// or if the backend can't draw in it, the tests are skipped.
#include <ExpectedCapabilities/ExpectedCapabilities.hpp>
#include <ScratchPadd/Scene/Desktop/Desktop.hpp>
#include <ScratchPadd/Scene/Desktop/Display.hpp>
#include <ScratchPadd/Scene/Primitives.hpp>
#include <ScratchPadd/Scene/Scene.hpp>

#include <GLFW/glfw3.h>
#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <limits>
#include <span>
#include <thread>

using namespace ScratchPadd::Scene;

namespace {

using Pixel = std::array<int, 3>;

// A window and renderer, and the camera looking at the origin from +z
class RendererTest : public testing::Test {
protected:
  void SetUp() override {
    if (!display.isOpen())
      SKIP_OR_FAIL_WITHOUT("display", "no window to draw in: " + display.error());
    renderer = std::make_unique<Renderer>(display);
    camera.eye = {0, 0, 5};
    camera.target = {0, 0, 0};
    environment.background = {0, 0, 40};
    box = renderer->load(MeshBuilder().box({}, {1, 1, 1}).data());
  }

  // Draws a frame with `draw`, and reads the pixels at `points` (in points
  // from the top-left)
  std::vector<Pixel> frame(const std::function<void()> &draw,
                           std::initializer_list<std::array<float, 2>> points) {
    renderer->beginFrame(camera, environment);
    draw();
    renderer->endFrame();
    std::vector<Pixel> pixels;
    for (const auto &[x, y] : points) {
      const Colour c = Desktop::readPixel(*renderer, x, y);
      pixels.push_back({c.r, c.g, c.b});
    }
    return pixels;
  }

  float centreX() const { return display.width() / 2.0f; }
  float centreY() const { return display.height() / 2.0f; }

  Display display{320, 240, "Renderer_test", false};
  std::unique_ptr<Renderer> renderer;
  Camera camera;
  Environment environment;
  Mesh box;
};

void expectNear(const Pixel &actual, const Pixel &expected, int tolerance = 3) {
  for (int i = 0; i < 3; ++i)
    EXPECT_NEAR(actual[i], expected[i], tolerance) << "channel " << i;
}

// On a white line: 1 pixel wide, so multisampling blends it part way into the
// background
void expectWhiteLine(const Pixel &actual) {
  for (int i = 0; i < 3; ++i)
    EXPECT_GT(actual[i], 100) << "channel " << i;
}

} // namespace

// The background fills what nothing covers; an unlit mesh is its vertex
// colours times its material's colour, exactly.
TEST_F(RendererTest, UnlitMeshesAreTheirColours) {
  const Material red{.shading = Material::Shading::Unlit, .colour = {255, 0, 0}};
  const auto pixels = frame([&] { renderer->draw(box, Transform::identity(), red); },
                            {{centreX(), centreY()}, {5, 5}});
  expectNear(pixels[0], {255, 0, 0});
  expectNear(pixels[1], {0, 0, 40});

  // The vertex colours are multiplied by the material's
  const Mesh grey = renderer->load(MeshBuilder().box({}, {1, 1, 1}, {128, 128, 128}).data());
  const auto tinted =
      frame([&] { renderer->draw(grey, Transform::identity(), red); }, {{centreX(), centreY()}});
  expectNear(tinted[0], {128, 0, 0});
}

// A lit face is the ambient light plus each light shining on it, times its
// colour; a face the light doesn't reach gets only the ambient.
TEST_F(RendererTest, LitMeshesAreLitByAmbientAndLights) {
  environment.ambient = {50, 50, 50};
  environment.addLight({.direction = {0, 0, -1}, .colour = {100, 100, 100}}); // towards -z
  const auto facing =
      frame([&] { renderer->draw(box, Transform::identity(), {}); }, {{centreX(), centreY()}});
  expectNear(facing[0], {150, 150, 150});

  environment.lights[0].direction = {0, 0, 1}; // from behind: the front face is unlit
  const auto away =
      frame([&] { renderer->draw(box, Transform::identity(), {}); }, {{centreX(), centreY()}});
  expectNear(away[0], {50, 50, 50});
}

// A translucent mesh blends over what's behind it by its alpha, even when
// drawn before it; the solid one behind still shows.
TEST_F(RendererTest, TranslucentMeshesBlendOverSolidOnes) {
  const Material green{.shading = Material::Shading::Unlit, .colour = {0, 255, 0}, .alpha = 15};
  const Material red{.shading = Material::Shading::Unlit, .colour = {255, 0, 0}};
  const auto pixels = frame(
      [&] {
        renderer->draw(box, Transform::translation({0, 0, 1.5f}), green); // in front, first
        renderer->draw(box, Transform::identity(), red);
      },
      {{centreX(), centreY()}});
  const float a = 15 / 31.0f;
  expectNear(pixels[0], {static_cast<int>(255 * (1 - a)), static_cast<int>(255 * a), 0}, 4);
}

// A mesh whose vertices are see-through is drawn translucent with a solid
// material too: blended over what's behind by its vertices' alpha. A
// mesh cooked for the DS (quads and strips) draws the same triangles.
TEST_F(RendererTest, SeeThroughVerticesMakeAMeshTranslucent) {
  const Mesh glass = renderer->load(MeshBuilder().box({}, {1, 1, 1}, {0, 255, 0, 128}).data());
  const Material unlit{.shading = Material::Shading::Unlit};
  const Material red{.shading = Material::Shading::Unlit, .colour = {255, 0, 0}};
  const auto pixels = frame(
      [&] {
        renderer->draw(glass, Transform::translation({0, 0, 1.5f}), unlit); // in front, first
        renderer->draw(box, Transform::identity(), red);
      },
      {{centreX(), centreY()}});
  const float a = 128 / 255.0f;
  expectNear(pixels[0], {static_cast<int>(255 * (1 - a)), static_cast<int>(255 * a), 0}, 4);

  MeshBuilder builder;
  builder.box({}, {1, 1, 1}, {0, 0, 255});
  const Primitives quads = buildPrimitives(builder.data());
  const Mesh cooked = renderer->load({builder.data().vertices, quads.indices, quads.runs});
  const auto blue = frame([&] { renderer->draw(cooked, Transform::identity(), unlit); },
                          {{centreX(), centreY()}});
  expectNear(blue[0], {0, 0, 255});
  EXPECT_EQ(renderer->lastFrame(), (FrameCounts{6, 24, 1})); // counted as the DS draws it, one draw
}

// Fog fades a far mesh almost to the fog's colour, and leaves a near one
// nearly as it is; the background is fogged as if at the far plane.
TEST_F(RendererTest, FogFadesFarMeshes) {
  environment.fog = {.colour = {200, 200, 200}, .density = 0.05f};
  camera.farPlane = 500;
  const Material black{.shading = Material::Shading::Unlit, .colour = {0, 0, 0}};
  const auto far = frame([&] { renderer->draw(box, Transform::translation({0, 0, -200}), black); },
                         {{centreX(), centreY()}});
  EXPECT_GT(far[0][0], 190);
  const auto near =
      frame([&] { renderer->draw(box, Transform::identity(), black); }, {{centreX(), centreY()}});
  EXPECT_LT(near[0][0], 40); // 1 - exp(-0.05 x 4) is about 0.18

  // The background is fogged as at the far plane (as the DS fogs it): here
  // 500 away, wholly
  const auto background = frame([] {}, {{5, 5}});
  expectNear(background[0], {200, 200, 200});
}

// A wireframe mesh draws only its edges: the middle of its face is
// background. Lines are drawn in their colour.
TEST_F(RendererTest, WireframeAndLinesDrawEdgesOnly) {
  const Material wire{
      .shading = Material::Shading::Unlit, .colour = {255, 255, 0}, .wireframe = true};
  const Vector3 ends[] = {{-10, 0, 0}, {10, 0, 0}};
  const auto pixels = frame(
      [&] {
        renderer->draw(box, Transform::translation({0, 0, 0}), wire);
        renderer->drawLines(ends, {0, 255, 255});
      },
      {{centreX() + 25, centreY() + 10}, {10, centreY()}});
  // Inside the face, clear of every edge: 10 pixels from the faces'
  // diagonals (which cross at the centre) and the line (lavapipe draws
  // edges a little wider than OpenGL does)
  expectNear(pixels[0], {0, 0, 40});
  // The line, across the window: 1 pixel wide, so multisampling blends it
  // part way into the background
  EXPECT_LT(pixels[1][0], 20);
  EXPECT_GT(pixels[1][1], 100);
  EXPECT_GT(pixels[1][2], 100);
}

// A line is its own colour whatever was drawn before it: not a mesh's picture's
// (OpenGL's shader keeps what it was last told), in that frame or the next
TEST_F(RendererTest, LinesAreTheirColourAfterATexturedMesh) {
  const std::vector<Colour> red(64, Colour{255, 0, 0});
  const Material picture{.shading = Material::Shading::Unlit,
                         .texture = renderer->load(TextureImage{8, 8, red})};
  ASSERT_TRUE(picture.texture);
  const Vector3 ends[] = {{-10, 0, 0}, {10, 0, 0}};
  const auto line = [&] { renderer->drawLines(ends, {255, 255, 255}); };
  const auto after = frame(
      [&] {
        renderer->draw(box, Transform::identity(), picture);
        line();
      },
      {{centreX(), centreY() + 10}, {10, centreY()}});
  expectNear(after[0], {255, 0, 0});
  expectWhiteLine(after[1]);
  expectWhiteLine(frame(line, {{10, centreY()}})[0]);
}

// Nor has it the outline of an outlined mesh before it, where outlines are
// found on the screen
TEST_F(RendererTest, LinesHaveNoOutlineAfterAnOutlinedMesh) {
  environment.outline = {
      .colour = {255, 255, 0}, .style = Outline::Style::ScreenSpace, .pixels = 2};
  const Material outlined{
      .shading = Material::Shading::Unlit, .colour = {255, 0, 0}, .outline = true};
  const Vector3 ends[] = {{-10, 0, 0}, {10, 0, 0}};
  const auto line = [&] { renderer->drawLines(ends, {255, 255, 255}); };
  const auto after = frame(
      [&] {
        renderer->draw(box, Transform::identity(), outlined);
        line();
      },
      {{centreX() + 52, centreY() + 10}, {10, centreY()}});
  expectNear(after[0], {255, 255, 0}); // (the box's own outline)
  expectWhiteLine(after[1]);
  expectWhiteLine(frame(line, {{10, centreY()}})[0]);
}

// The overlay is drawn over the 3D, in points from the top-left.
TEST_F(RendererTest, OverlayDrawsOverTheScene) {
  const Material red{.shading = Material::Shading::Unlit, .colour = {255, 0, 0}};
  const auto pixels = frame(
      [&] {
        renderer->draw(box, Transform::identity(), red);
        renderer->overlay().rectangle(centreX() - 5, centreY() - 5, 10, 10, {255, 255, 255});
        renderer->overlay().rectangle(0, 0, 20, 10, {0, 255, 0, 128});
      },
      {{centreX(), centreY()}, {10, 5}});
  expectNear(pixels[0], {255, 255, 255});
  expectNear(pixels[1], {0, 128, 20}, 4); // half green over the background
}

// The overlay's text is drawn from its font's atlas: a bar's middle in the
// text's colour, the background beside it
TEST_F(RendererTest, TextIsDrawnFromTheFontsAtlas) {
  const auto pixels =
      frame([&] { renderer->overlay().textCentred(centreX(), centreY(), "|", {255, 255, 255}, 6); },
            {{centreX(), centreY()}, {centreX() + 20, centreY()}});
  expectNear(pixels[0], {255, 255, 255}, 40);
  expectNear(pixels[1], {0, 0, 40});
}

// Vertex snapping (Desktop.hpp) moves vertices to the grid: a box 0.4 wide
// snapped to a 1-unit world grid collapses to nothing.
TEST_F(RendererTest, VertexSnappingMovesVerticesToTheGrid) {
  const Mesh small = renderer->load(MeshBuilder().box({}, {0.2f, 0.2f, 0.2f}).data());
  const Material red{.shading = Material::Shading::Unlit, .colour = {255, 0, 0}};
  const auto pixels = frame(
      [&] {
        Desktop::setVertexSnap(*renderer, 1.0f, 0.0f);
        renderer->draw(small, Transform::translation({0.1f, 0.1f, 0}), red);
      },
      {{centreX(), centreY()}});
  expectNear(pixels[0], {0, 0, 40});
}

// toScreen gives where a point is drawn, in the overlay's points: the
// point looked at is the window's centre, and one behind the camera isn't
// on screen.
TEST_F(RendererTest, ToScreenMatchesWhereThingsAreDrawn) {
  renderer->beginFrame(camera, environment);
  float x = 0, y = 0;
  ASSERT_TRUE(renderer->toScreen({0, 0, 0}, x, y));
  EXPECT_NEAR(x, centreX(), 0.5f);
  EXPECT_NEAR(y, centreY(), 0.5f);
  ASSERT_TRUE(renderer->toScreen({0, 1, 0}, x, y));
  EXPECT_LT(y, centreY()); // up is up the screen
  EXPECT_FALSE(renderer->toScreen({0, 0, 10}, x, y));
  renderer->endFrame();
}

// A mesh's triangles are drawn from the front (counter-clockwise) only,
// unless the mesh or the material is double-sided: a square turned to face
// away isn't drawn.
TEST_F(RendererTest, BackFacesAreCulledUnlessDoubleSided) {
  MeshBuilder builder;
  builder.quad({-1, -1, 0}, {1, -1, 0}, {1, 1, 0}, {-1, 1, 0}); // facing +z, the camera
  const Mesh square = renderer->load(builder.data());
  MeshData both = builder.data();
  both.doubleSided = true;
  const Mesh doubleSidedSquare = renderer->load(both);
  const Material red{.shading = Material::Shading::Unlit, .colour = {255, 0, 0}};
  const Transform away = Transform::rotation({0, 1, 0}, 3.14159265f);
  const auto at = [&](Mesh mesh, const Transform &where, const Material &material) {
    return frame([&] { renderer->draw(mesh, where, material); }, {{centreX(), centreY()}})[0];
  };
  expectNear(at(square, Transform::identity(), red), {255, 0, 0});
  expectNear(at(square, away, red), {0, 0, 40}); // its back: culled
  Material doubleSidedRed = red;
  doubleSidedRed.doubleSided = true;
  expectNear(at(square, away, doubleSidedRed), {255, 0, 0});
  expectNear(at(doubleSidedSquare, away, red), {255, 0, 0});
}

// A mesh wholly out of view isn't drawn, and is counted; one partly in
// view is drawn
TEST_F(RendererTest, MeshesOutOfViewAreCulled) {
  const Material red{.shading = Material::Shading::Unlit, .colour = {255, 0, 0}};
  frame(
      [&] {
        renderer->draw(box, Transform::translation({100, 0, 0}), red);   // far to the right
        renderer->draw(box, Transform::translation({0, 0, 20}), red);    // behind the eye
        renderer->draw(box, Transform::translation({-3.3f, 0, 0}), red); // over the left edge
      },
      {});
  const FrameCounts drawn = renderer->lastFrame();
  EXPECT_EQ(drawn.culled, 2u);
  EXPECT_EQ(drawn.draws, 1u);
  EXPECT_EQ(drawn.polygons, 6u); // the one box: 6 quads, as the DS counts them
}

// Toon shading: a light lets through only steps of itself. With 3 bands, a
// face the light falls on at cosine 0.6 (smoothly 0.6 of it) gets half.
TEST_F(RendererTest, ToonShadingLightsInBands) {
  environment.ambient = {40, 40, 40};
  environment.addLight({.direction = {0.8f, 0, -0.6f}, .colour = {200, 200, 200}});
  const auto smooth =
      frame([&] { renderer->draw(box, Transform::identity(), {}); }, {{centreX(), centreY()}});
  expectNear(smooth[0], {160, 160, 160}); // 40 + 200 x 0.6
  const Material toon{.shading = Material::Shading::Toon};
  const auto banded =
      frame([&] { renderer->draw(box, Transform::identity(), toon); }, {{centreX(), centreY()}});
  expectNear(banded[0], {140, 140, 140}); // 40 + 200 x 0.5
  // With 2 bands, 0.6 is the lit one: all of it
  const auto two = frame(
      [&] {
        renderer->draw(box, Transform::identity(),
                       {.shading = Material::Shading::Toon, .toonBands = 2});
      },
      {{centreX(), centreY()}});
  expectNear(two[0], {240, 240, 240});
}

// An outline: a rim in the outline's colour just outside the mesh, none
// without it; the mesh itself unchanged
TEST_F(RendererTest, OutlinesRingTheShape) {
  environment.outline = {.colour = {255, 255, 0}, .width = 0.2f};
  const Material plain{.shading = Material::Shading::Unlit, .colour = {255, 0, 0}};
  Material outlined = plain;
  outlined.outline = true;
  // The box's front face reaches about 52 points right of the centre; its
  // outline about 8 more
  const std::initializer_list<std::array<float, 2>> points = {{centreX(), centreY()},
                                                              {centreX() + 56, centreY()}};
  const auto without = frame([&] { renderer->draw(box, Transform::identity(), plain); }, points);
  expectNear(without[0], {255, 0, 0});
  expectNear(without[1], {0, 0, 40});
  const auto with = frame([&] { renderer->draw(box, Transform::identity(), outlined); }, points);
  expectNear(with[0], {255, 0, 0});
  expectNear(with[1], {255, 255, 0});
  // A material's own colour
  outlined.outlineColour = Colour{0, 255, 0};
  const auto own = frame([&] { renderer->draw(box, Transform::identity(), outlined); }, points);
  expectNear(own[1], {0, 255, 0});
}

// Screen-space outlines: lines where the depth steps (around the shape) and
// where the surface turns (a crease between two faces), only on outlined
// meshes; the faces themselves unchanged
TEST_F(RendererTest, ScreenSpaceOutlinesFindEdgesAndCreases) {
  environment.outline = {
      .colour = {255, 255, 0}, .style = Outline::Style::ScreenSpace, .pixels = 2};
  const Material plain{.shading = Material::Shading::Unlit, .colour = {255, 0, 0}};
  Material outlined = plain;
  outlined.outline = true;
  // The box's front face reaches about 52 points right of the centre
  const std::initializer_list<std::array<float, 2>> silhouette = {
      {centreX(), centreY()}, {centreX() + 52, centreY()}, {centreX() + 70, centreY()}};
  const auto without =
      frame([&] { renderer->draw(box, Transform::identity(), plain); }, silhouette);
  expectNear(without[0], {255, 0, 0});
  EXPECT_LT(without[1][1], 100); // (at the box's edge: no yellow line without an outline)
  expectNear(without[2], {0, 0, 40});
  const auto with =
      frame([&] { renderer->draw(box, Transform::identity(), outlined); }, silhouette);
  expectNear(with[0], {255, 0, 0});
  expectNear(with[1], {255, 255, 0});
  expectNear(with[2], {0, 0, 40});

  // Turned an eighth about y: two faces meet at a crease down the middle
  const Transform turned = Transform::rotation({0, 1, 0}, 0.785398f);
  const auto crease = frame([&] { renderer->draw(box, turned, outlined); },
                            {{centreX(), centreY()}, {centreX() - 25, centreY()}});
  expectNear(crease[0], {255, 255, 0});
  expectNear(crease[1], {255, 0, 0});
}

// A textured material shows its image where its vertices' texture
// coordinates put it ((0, 0) the image's top left), times its colours
TEST_F(RendererTest, TexturesShowTheirImage) {
  // 8 x 8: red top left, green top right, blue bottom left, white bottom right
  std::vector<Colour> pixels(64);
  for (std::size_t y = 0; y < 8; ++y)
    for (std::size_t x = 0; x < 8; ++x)
      pixels[y * 8 + x] = x < 4   ? (y < 4 ? Colour{255, 0, 0} : Colour{0, 0, 255})
                          : y < 4 ? Colour{0, 255, 0}
                                  : Colour{255, 255, 255};
  const Texture texture = renderer->load(TextureImage{8, 8, pixels});
  ASSERT_TRUE(texture);
  // A square facing the camera, its top left corner the image's top left
  const Mesh square =
      renderer->load(MeshBuilder()
                         .quad({-2, -2, 0}, {2, -2, 0}, {2, 2, 0}, {-2, 2, 0}, {},
                               {TexCoord{0, 1}, TexCoord{1, 1}, TexCoord{1, 0}, TexCoord{0, 0}})
                         .data());
  std::array<std::array<float, 2>, 4> at{};
  const std::array<Vector3, 4> quarters = {Vector3{-1, 1, 0}, Vector3{1, 1, 0}, Vector3{-1, -1, 0},
                                           Vector3{1, -1, 0}};
  renderer->beginFrame(camera, environment); // (toScreen needs a frame's camera)
  for (std::size_t i = 0; i < quarters.size(); ++i)
    ASSERT_TRUE(renderer->toScreen(quarters[i], at[i][0], at[i][1]));
  renderer->endFrame();
  const Material material{.shading = Material::Shading::Unlit, .texture = texture};
  const auto shown = frame([&] { renderer->draw(square, Transform::identity(), material); },
                           {at[0], at[1], at[2], at[3]});
  expectNear(shown[0], {255, 0, 0});
  expectNear(shown[1], {0, 255, 0});
  expectNear(shown[2], {0, 0, 255});
  expectNear(shown[3], {255, 255, 255});
  // Times the material's colour
  const Material dim{
      .shading = Material::Shading::Unlit, .colour = {128, 128, 128}, .texture = texture};
  const auto dimmed = frame([&] { renderer->draw(square, Transform::identity(), dim); }, {at[3]});
  expectNear(dimmed[0], {128, 128, 128});
  renderer->unload(texture);
}

// A texel more than half see-through isn't drawn, on a solid mesh as on a
// DS (its images' alpha one bit): what's behind shows (a card's icon's
// ground showed black, its layers' rounded corners square)
TEST_F(RendererTest, SeeThroughTexelsShowWhatsBehind) {
  // 8 x 8: its left half see-through red, its right half green
  std::vector<Colour> pixels(64);
  for (std::size_t i = 0; i < pixels.size(); ++i)
    pixels[i] = i % 8 < 4 ? Colour{255, 0, 0, 0} : Colour{0, 255, 0, 255};
  const Texture texture = renderer->load(TextureImage{8, 8, pixels});
  ASSERT_TRUE(texture);
  const Mesh square =
      renderer->load(MeshBuilder()
                         .quad({-2, -2, 0}, {2, -2, 0}, {2, 2, 0}, {-2, 2, 0}, {},
                               {TexCoord{0, 1}, TexCoord{1, 1}, TexCoord{1, 0}, TexCoord{0, 0}})
                         .data());
  std::array<std::array<float, 2>, 2> at{};
  renderer->beginFrame(camera, environment); // (toScreen needs a frame's camera)
  ASSERT_TRUE(renderer->toScreen({-1, 0, 0}, at[0][0], at[0][1]));
  ASSERT_TRUE(renderer->toScreen({1, 0, 0}, at[1][0], at[1][1]));
  renderer->endFrame();
  const Material material{.shading = Material::Shading::Unlit, .texture = texture};
  const auto shown =
      frame([&] { renderer->draw(square, Transform::identity(), material); }, {at[0], at[1]});
  expectNear(shown[0], {0, 0, 40}); // (the background)
  expectNear(shown[1], {0, 255, 0});
  renderer->unload(texture);
}

// A texture's picture replaced (a close-up reused): draws show the new
// one, under the same handle
TEST_F(RendererTest, AReplacedTextureShowsItsNewPicture) {
  const Texture texture =
      renderer->load(TextureImage{8, 8, std::vector<Colour>(64, Colour{255, 0, 0})});
  ASSERT_TRUE(texture);
  const Mesh square =
      renderer->load(MeshBuilder()
                         .quad({-2, -2, 0}, {2, -2, 0}, {2, 2, 0}, {-2, 2, 0}, {},
                               {TexCoord{0, 1}, TexCoord{1, 1}, TexCoord{1, 0}, TexCoord{0, 0}})
                         .data());
  std::array<float, 2> middle{};
  renderer->beginFrame(camera, environment);
  ASSERT_TRUE(renderer->toScreen({0, 0, 0}, middle[0], middle[1]));
  renderer->endFrame();
  const Material material{.shading = Material::Shading::Unlit, .texture = texture};
  const auto draw = [&] { renderer->draw(square, Transform::identity(), material); };
  expectNear(frame(draw, {middle})[0], {255, 0, 0});
  ASSERT_TRUE(
      renderer->replace(texture, TextureImage{8, 8, std::vector<Colour>(64, Colour{0, 0, 255})}));
  expectNear(frame(draw, {middle})[0], {0, 0, 255});
  EXPECT_FALSE(renderer->replace(Texture{}, TextureImage{8, 8, std::vector<Colour>(64)}));
}

// A picture that doesn't fit isn't put in a texture, which stays as it was:
// another width, rows above or past the bottom, colours missing (OpenGL took
// any, saying it had)
TEST_F(RendererTest, OnlyAPictureThatFitsReplacesATextures) {
  const std::vector<Colour> green(256, Colour{0, 255, 0}), blue(256, Colour{0, 0, 255});
  const Texture texture = renderer->load(TextureImage{8, 8, green});
  ASSERT_TRUE(texture);
  const auto replaced = [&](int width, int height, int firstRow = 0) {
    return renderer->replace(texture, TextureImage{width, height, blue}, firstRow);
  };
  EXPECT_FALSE(replaced(4, 8));
  EXPECT_FALSE(replaced(16, 8));
  EXPECT_FALSE(replaced(8, 9));
  EXPECT_FALSE(replaced(8, 4, 5));
  EXPECT_FALSE(replaced(8, 4, -1));
  EXPECT_FALSE(replaced(8, 4, std::numeric_limits<int>::max()));
  EXPECT_FALSE(replaced(8, 0));
  EXPECT_FALSE(replaced(0, 8));
  EXPECT_FALSE(replaced(-8, -8));
  EXPECT_FALSE(renderer->replace(texture, TextureImage{8, 8, std::span(blue).first(63)}));
  const Material material{.shading = Material::Shading::Unlit, .texture = texture};
  const auto draw = [&] { renderer->draw(box, Transform::identity(), material); };
  expectNear(frame(draw, {{centreX(), centreY()}})[0], {0, 255, 0});

  // Bands that fit are: its top half, then its bottom one
  EXPECT_TRUE(replaced(8, 4));
  EXPECT_TRUE(replaced(8, 4, 4));
  expectNear(frame(draw, {{centreX(), centreY()}})[0], {0, 0, 255});
}

// Only a picture with a size and all its colours is loaded, and one that
// isn't takes none of a console's texture memory the renderer is held to
TEST_F(RendererTest, OnlyAWholePictureIsLoaded) {
  const std::vector<Colour> red(64 * 64, Colour{255, 0, 0});
  renderer->setTextureBudget(TextureMemory{.slotBytes = 64 * 64 * 2, .slots = 1});
  EXPECT_FALSE(renderer->load(TextureImage{0, 64, red}));
  EXPECT_FALSE(renderer->load(TextureImage{64, -64, red}));
  EXPECT_FALSE(renderer->load(TextureImage{64, 64, std::span(red).first(64 * 64 - 1)}));
  EXPECT_TRUE(renderer->load(TextureImage{64, 64, red}));
  EXPECT_FALSE(renderer->load(TextureImage{8, 8, red})); // (no room left)
}

// Textures and meshes given back, and a texture's picture replaced, in the
// middle of a frame (a desktop's tile faces drawn again as the board is
// drawn, the camera close up): the frame still ends, and shows what it drew
// with them (on Metal, unloading waited for the frame being recorded, which
// is only sent at its end, and the app hung)
TEST_F(RendererTest, TexturesAndMeshesCanGoMidFrame) {
  const Texture red =
      renderer->load(TextureImage{8, 8, std::vector<Colour>(64, Colour{255, 0, 0})});
  const Texture blue =
      renderer->load(TextureImage{8, 8, std::vector<Colour>(64, Colour{0, 0, 255})});
  ASSERT_TRUE(red);
  ASSERT_TRUE(blue);
  const auto square = [&] {
    return renderer->load(
        MeshBuilder()
            .quad({-2, -2, 0}, {2, -2, 0}, {2, 2, 0}, {-2, 2, 0}, {},
                  {TexCoord{0, 1}, TexCoord{1, 1}, TexCoord{1, 0}, TexCoord{0, 0}})
            .data());
  };
  const Mesh kept = square(), given = square();
  std::array<float, 2> middle{};
  renderer->beginFrame(camera, environment);
  ASSERT_TRUE(renderer->toScreen({0, 0, 0}, middle[0], middle[1]));
  renderer->endFrame();
  const auto drawn = frame(
      [&] {
        renderer->draw(given, Transform::identity(),
                       {.shading = Material::Shading::Unlit, .texture = red});
        renderer->unload(red);
        renderer->unload(given);
      },
      {middle});
  expectNear(drawn[0], {255, 0, 0});
  const auto replaced = frame(
      [&] {
        ASSERT_TRUE(renderer->replace(
            blue, TextureImage{8, 8, std::vector<Colour>(64, Colour{0, 255, 0})}));
        renderer->draw(kept, Transform::identity(),
                       {.shading = Material::Shading::Unlit, .texture = blue});
      },
      {middle});
  expectNear(replaced[0], {0, 255, 0});
  renderer->unload(blue);
}

// A picture replaced after it's been drawn in the same frame: what drew it
// still shows it as it was, and what's drawn after shows the new one (on
// Metal, both showed the last of them), a band's too, over the rest of what
// it had. Three squares side by side, the picture changed between them
TEST_F(RendererTest, APictureReplacedMidFrameStaysWhereItWasDrawn) {
  const auto rows = [](int count, Colour colour) {
    return std::vector<Colour>(static_cast<std::size_t>(8 * count), colour);
  };
  const Colour red{255, 0, 0}, green{0, 255, 0}, blue{0, 0, 255};
  const Mesh square = renderer->load(
      MeshBuilder()
          .quad({-0.5f, -0.5f, 0}, {0.5f, -0.5f, 0}, {0.5f, 0.5f, 0}, {-0.5f, 0.5f, 0}, {},
                {TexCoord{0, 1}, TexCoord{1, 1}, TexCoord{1, 0}, TexCoord{0, 0}})
          .data());
  const Texture texture = renderer->load(TextureImage{8, 8, rows(8, red)});
  ASSERT_TRUE(texture);
  const auto drawnAt = [&](float x) {
    renderer->draw(square, Transform::translation({x, 0, 0}),
                   {.shading = Material::Shading::Unlit, .texture = texture});
  };
  // (each square's top and bottom, from the left)
  std::array<std::array<float, 2>, 6> at{};
  renderer->beginFrame(camera, environment);
  std::size_t next = 0;
  for (const float x : {-1.5f, 0.0f, 1.5f})
    for (const float y : {0.3f, -0.3f}) {
      ASSERT_TRUE(renderer->toScreen({x, y, 0}, at[next][0], at[next][1]));
      ++next;
    }
  renderer->endFrame();
  const auto shown = frame(
      [&] {
        drawnAt(-1.5f);
        EXPECT_TRUE(renderer->replace(texture, TextureImage{8, 4, rows(4, blue)}));
        drawnAt(0);
        EXPECT_TRUE(renderer->replace(texture, TextureImage{8, 8, rows(8, blue)}));
        EXPECT_TRUE(renderer->replace(texture, TextureImage{8, 4, rows(4, green)}, 4));
        drawnAt(1.5f);
      },
      {at[0], at[1], at[2], at[3], at[4], at[5]});
  expectNear(shown[0], {255, 0, 0});
  expectNear(shown[1], {255, 0, 0});
  expectNear(shown[2], {0, 0, 255});
  expectNear(shown[3], {255, 0, 0});
  expectNear(shown[4], {0, 0, 255});
  expectNear(shown[5], {0, 255, 0});
  // (and in the next frame it's the last)
  const auto after = frame([&] { drawnAt(0); }, {at[2], at[3]});
  expectNear(after[0], {0, 0, 255});
  expectNear(after[1], {0, 255, 0});
}

// Bands put in one at a time, between frames and in one, all show, and the
// smaller copies a picture drawn small is taken from are made from them
TEST_F(RendererTest, ReplacedBandsShowDrawnSmallToo) {
  constexpr int kSize = 256;
  const auto rows = [](int count, Colour colour) {
    return std::vector<Colour>(static_cast<std::size_t>(kSize * count), colour);
  };
  const Colour red{255, 0, 0}, blue{0, 0, 255};
  const Texture texture = renderer->load(TextureImage{kSize, kSize, rows(kSize, red)});
  ASSERT_TRUE(texture);
  // (a few pixels wide)
  const Mesh small = renderer->load(
      MeshBuilder()
          .quad({-0.04f, -0.04f, 0}, {0.04f, -0.04f, 0}, {0.04f, 0.04f, 0}, {-0.04f, 0.04f, 0}, {},
                {TexCoord{0, 1}, TexCoord{1, 1}, TexCoord{1, 0}, TexCoord{0, 0}})
          .data());
  const auto drawn = [&] {
    renderer->draw(small, Transform::identity(),
                   {.shading = Material::Shading::Unlit, .texture = texture});
  };
  expectNear(frame(drawn, {{centreX(), centreY()}})[0], {255, 0, 0});
  EXPECT_TRUE(renderer->replace(texture, TextureImage{kSize, 64, rows(64, blue)}));
  frame(drawn, {});
  const auto shown = frame(
      [&] {
        EXPECT_TRUE(renderer->replace(texture, TextureImage{kSize, 192, rows(192, blue)}, 64));
        drawn();
      },
      {{centreX(), centreY()}});
  expectNear(shown[0], {0, 0, 255});
}

// Every one of many pictures can be replaced in the middle of a frame,
// before and after it's drawn there (Vulkan had sets for 256, and with that
// many loaded a picture replaced was gone)
TEST_F(RendererTest, ManyPicturesAreReplacedInOneFrame) {
  const std::vector<Colour> red(64, Colour{255, 0, 0}), green(64, Colour{0, 255, 0}),
      blue(64, Colour{0, 0, 255});
  std::vector<Texture> textures;
  for (int i = 0; i < 256; ++i) {
    textures.push_back(renderer->load(TextureImage{8, 8, red}));
    ASSERT_TRUE(textures.back()) << "texture " << i;
  }
  const auto drawn = [&](Texture texture) {
    renderer->draw(box, Transform::identity(),
                   {.shading = Material::Shading::Unlit, .texture = texture});
  };
  frame(
      [&] {
        for (const Texture texture : textures) {
          EXPECT_TRUE(renderer->replace(texture, TextureImage{8, 8, green}));
          drawn(texture);
          EXPECT_TRUE(renderer->replace(texture, TextureImage{8, 8, blue}));
          drawn(texture);
        }
      },
      {});
  for (const Texture texture : {textures.front(), textures[100], textures.back()})
    expectNear(frame([&] { drawn(texture); }, {{centreX(), centreY()}})[0], {0, 0, 255});
}

// Pictures that come and go one after another never run out of textures,
// between frames or in the middle of one (Vulkan gave none from the 257th),
// and the handle of one unloaded is none of theirs: it draws as no texture
TEST_F(RendererTest, TexturesCanComeAndGoForEver) {
  const std::vector<Colour> red(64, Colour{255, 0, 0}), green(64, Colour{0, 255, 0});
  const Texture gone = renderer->load(TextureImage{8, 8, red});
  ASSERT_TRUE(gone);
  renderer->unload(gone);
  const auto drawn = [&](Texture texture) {
    renderer->draw(box, Transform::identity(),
                   {.shading = Material::Shading::Unlit, .texture = texture});
  };
  for (int i = 0; i < 300; ++i) {
    const Texture texture = renderer->load(TextureImage{8, 8, green});
    ASSERT_TRUE(texture) << "between frames, texture " << i;
    ASSERT_NE(texture.id, gone.id);
    renderer->unload(texture);
  }
  for (int i = 0; i < 300; ++i) {
    const auto shown = frame(
        [&] {
          const Texture texture = renderer->load(TextureImage{8, 8, green});
          ASSERT_TRUE(texture) << "in a frame, texture " << i;
          drawn(texture);
          renderer->unload(texture);
        },
        {{centreX(), centreY()}});
    ASSERT_EQ(shown[0], (Pixel{0, 255, 0})) << "frame " << i;
  }
  const Texture last = renderer->load(TextureImage{8, 8, green});
  ASSERT_TRUE(last);
  EXPECT_FALSE(renderer->replace(gone, TextureImage{8, 8, red}));
  expectNear(frame([&] { drawn(gone); }, {{centreX(), centreY()}})[0], {255, 255, 255});
  expectNear(frame([&] { drawn(last); }, {{centreX(), centreY()}})[0], {0, 255, 0});
}

// A texture sampled nearest-neighbour (pixel art scaled up): two texels,
// black then white, across a square; two fifths of the way across is all
// black and three fifths all white, where smooth sampling blends them
TEST_F(RendererTest, NearestSampledTexelsStaySharp) {
  const std::vector<Colour> pixels = {Colour{0, 0, 0}, Colour{255, 255, 255}};
  const Texture smooth = renderer->load(TextureImage{2, 1, pixels});
  const Texture sharp = renderer->load(TextureImage{2, 1, pixels});
  ASSERT_TRUE(smooth);
  ASSERT_TRUE(sharp);
  Desktop::sampleNearest(*renderer, sharp);
  const Mesh square =
      renderer->load(MeshBuilder()
                         .quad({-2, -2, 0}, {2, -2, 0}, {2, 2, 0}, {-2, 2, 0}, {},
                               {TexCoord{0, 1}, TexCoord{1, 1}, TexCoord{1, 0}, TexCoord{0, 0}})
                         .data());
  std::array<std::array<float, 2>, 2> at{};
  renderer->beginFrame(camera, environment); // (toScreen needs a frame's camera)
  ASSERT_TRUE(renderer->toScreen({-0.4f, 0, 0}, at[0][0], at[0][1]));
  ASSERT_TRUE(renderer->toScreen({0.4f, 0, 0}, at[1][0], at[1][1]));
  renderer->endFrame();
  const auto drawn = [&](Texture texture) {
    return frame(
        [&] {
          renderer->draw(square, Transform::identity(),
                         {.shading = Material::Shading::Unlit, .texture = texture});
        },
        {at[0], at[1]});
  };
  const auto blended = drawn(smooth);
  EXPECT_GT(blended[0][0], 30);
  EXPECT_LT(blended[1][0], 225);
  const auto shown = drawn(sharp);
  expectNear(shown[0], {0, 0, 0});
  expectNear(shown[1], {255, 255, 255});
  // (still sharp once its picture's replaced)
  ASSERT_TRUE(renderer->replace(sharp, TextureImage{2, 1, pixels}));
  expectNear(drawn(sharp)[0], {0, 0, 0});
}

// A whole frame read at once is the frame readPixel reads, every pixel of
// it (a Retina screen's too)
TEST_F(RendererTest, AWholeFrameReadsAsItsPixelsDo) {
  const Material red{.shading = Material::Shading::Unlit, .colour = {255, 0, 0}};
  frame([&] { renderer->draw(box, Transform::identity(), red); }, {});
  Desktop::FramePixels whole;
  Desktop::readFrame(*renderer, whole);
  ASSERT_EQ(whole.width, display.pixelWidth());
  ASSERT_EQ(whole.height, display.pixelHeight());
  ASSERT_EQ(whole.pixels.size(), static_cast<std::size_t>(whole.width) * whole.height);
  const float perPoint = static_cast<float>(whole.width) / static_cast<float>(display.width());
  for (const auto &[x, y] : {std::array<float, 2>{centreX(), centreY()},
                             {2.0f, 3.0f},
                             {display.width() - 3.0f, display.height() - 2.0f}}) {
    const Colour one = Desktop::readPixel(*renderer, x, y);
    const Colour &same = whole.pixels[static_cast<std::size_t>(y * perPoint) * whole.width +
                                      static_cast<std::size_t>(x * perPoint)];
    EXPECT_EQ(same.r, one.r);
    EXPECT_EQ(same.g, one.g);
    EXPECT_EQ(same.b, one.b);
  }
}

// The display runs what's added to run after each frame, once a frame, until
// it's stopped
TEST_F(RendererTest, DisplaysRunWhatFollowsEachFrame) {
  int ran = 0;
  const int id = display.afterEachFrame([&] { ++ran; });
  frame([] {}, {});
  frame([] {}, {});
  EXPECT_EQ(ran, 2);
  display.stopAfterEachFrame(id);
  frame([] {}, {});
  EXPECT_EQ(ran, 2);
}

// Two views side by side, each its own camera in its half of the screen:
// what's drawn in one stays in it (a box filling the left view leaves the
// right as the background), each is centred in its own half, a translucent
// mesh is drawn in the view it was given in, and toScreen is the view's
TEST_F(RendererTest, ViewsDrawIntoTheirPartOfTheScreen) {
  const Material red{.shading = Material::Shading::Unlit, .colour = {255, 0, 0}};
  const Material green{.shading = Material::Shading::Unlit, .colour = {0, 255, 0}};
  const Material seeThrough{
      .shading = Material::Shading::Unlit, .colour = {255, 255, 255}, .alpha = 15};
  const float w = static_cast<float>(display.width()), h = static_cast<float>(display.height());
  Camera close = camera;
  close.eye = {0, 0, 1.2f}; // (inside the box's reach: it fills the view)
  float leftX = 0, leftY = 0, rightX = 0, rightY = 0;
  renderer->beginFrame(camera, environment);
  renderer->beginView(close, {0, 0, 0.5f, 1});
  renderer->draw(box, Transform::scaling({3, 3, 0.1f}), red);
  renderer->draw(box,
                 Transform::translation({0, 0, 0.5f}) * Transform::scaling({0.2f, 0.2f, 0.05f}),
                 seeThrough);
  ASSERT_TRUE(renderer->toScreen({0, 0, 0}, leftX, leftY));
  renderer->beginView(camera, {0.5f, 0, 0.5f, 1});
  renderer->draw(box, Transform::scaling({0.2f, 0.2f, 0.2f}), green);
  ASSERT_TRUE(renderer->toScreen({0, 0, 0}, rightX, rightY));
  renderer->endFrame();
  EXPECT_NEAR(leftX, w / 4, 0.5f);
  EXPECT_NEAR(rightX, w * 3 / 4, 0.5f);
  EXPECT_NEAR(rightY, h / 2, 0.5f);
  const auto at = [&](float x, float y) {
    const Colour c = Desktop::readPixel(*renderer, x, y);
    return Pixel{c.r, c.g, c.b};
  };
  // The left: red, under the see-through box (blended towards white)
  const float a = 15 / 31.0f;
  expectNear(at(w / 4, h / 2), {255, static_cast<int>(255 * a), static_cast<int>(255 * a)}, 4);
  expectNear(at(w / 2 - 3, 5), {255, 0, 0});
  // The right: the small green box in its middle, the background round it
  expectNear(at(w * 3 / 4, h / 2), {0, 255, 0});
  expectNear(at(w / 2 + 3, 5), {0, 0, 40});
  expectNear(at(w * 3 / 4 + 40, h / 2), {0, 0, 40});
}

// A window stays where it is as it shows its frames (OpenGL's moved a point
// right with its first, and an app that remembers its window's place opened
// it one further along each run)
TEST_F(RendererTest, ShowingAFrameLeavesTheWindowWhereItIs) {
  const auto place = [&] {
    std::array<int, 2> at{};
    glfwGetWindowPos(display.glfw(), &at[0], &at[1]);
    return at;
  };
  constexpr std::array<int, 2> kAsked{120, 90};
  glfwSetWindowPos(display.glfw(), kAsked[0], kAsked[1]);
  // (on Linux the window manager moves it, a moment after it's asked; one that
  // puts it somewhere else has had its time to by then)
  for (int tries = 0; tries < 100 && place() != kAsked; ++tries) {
    display.pollEvents();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  const std::array<int, 2> before = place();
  for (int i = 0; i < 3; ++i) {
    frame([] {}, {});
    display.pollEvents();
    EXPECT_EQ(place(), before) << "after frame " << i;
  }
}

// Two windows open at once, as a console's two screens are on a desktop:
// each draws its own things, whichever window opened last or was drawn in
// last, and goes on when the other closes.
TEST_F(RendererTest, TwoDisplaysEachDrawTheirOwn) {
  const auto picture = [](Colour colour) { return std::vector<Colour>(16, colour); };
  const Texture red = renderer->load(TextureImage{4, 4, picture({255, 0, 0})});
  const Material inRed{.shading = Material::Shading::Unlit, .texture = red};
  const std::initializer_list<std::array<float, 2>> centreAndCorner{{centreX(), centreY()}, {5, 5}};
  const auto expectARedBox = [&] {
    const auto pixels =
        frame([&] { renderer->draw(box, Transform::identity(), inRed); }, centreAndCorner);
    expectNear(pixels[0], {255, 0, 0});
    expectNear(pixels[1], {0, 0, 40});
  };
  expectARedBox();
  {
    Display other(200, 200, "Renderer_test, the other", false);
    ASSERT_TRUE(other.isOpen()) << other.error();
    Renderer another(other);
    // (as many things as the first window's renderer has, so that each one's
    // ids are the other's too)
    const Mesh plate = another.load(MeshBuilder().box({}, {2, 2, 1}).data());
    const Texture green = another.load(TextureImage{4, 4, picture({0, 255, 0})});
    const Material inGreen{.shading = Material::Shading::Unlit, .texture = green};
    const auto expectAGreenPlate = [&] {
      another.beginFrame(camera, Environment{.background = {40, 0, 0}});
      another.draw(plate, Transform::identity(), inGreen);
      another.endFrame();
      const Colour c = Desktop::readPixel(another, 100, 100);
      expectNear({c.r, c.g, c.b}, {0, 255, 0});
      const Colour corner = Desktop::readPixel(another, 2, 2);
      expectNear({corner.r, corner.g, corner.b}, {40, 0, 0});
    };
    for (int i = 0; i < 2; ++i) {
      expectARedBox();
      expectAGreenPlate();
    }
    // A thing of one's loaded, replaced and unloaded in the middle of the
    // other's frame
    const auto pixels = frame(
        [&] {
          another.unload(another.load(TextureImage{4, 4, picture({9, 9, 9})}));
          another.unload(another.load(MeshBuilder().box({}, {1, 1, 1}).data()));
          EXPECT_TRUE(another.replace(green, TextureImage{4, 4, picture({0, 255, 0})}));
          renderer->draw(box, Transform::identity(), inRed);
        },
        centreAndCorner);
    expectNear(pixels[0], {255, 0, 0});
    expectAGreenPlate();
  }
  expectARedBox();
}
