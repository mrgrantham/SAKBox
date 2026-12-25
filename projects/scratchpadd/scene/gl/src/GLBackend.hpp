// GLBackend.hpp - the GL declarations the renderer needs, from the right
// header for the platform: the desktop's full GL (via GLEW) or WebGL 2
// (Emscripten's GLES3 + its HTML5 context calls). The renderer's code is the
// same on both: only the header, the shaders' version line and which context
// its calls go to differ.
#pragma once

#if defined(__EMSCRIPTEN__)

// WebGL 2: the same GL calls, from Emscripten's header, plus its context and
// frame functions (emscripten_webgl_create_context, ..._commit_frame)
#include <GLES3/gl3.h>
#include <emscripten/html5_webgl.h>

// The shaders, written for the desktop's GLSL 3.30 core, read as GLSL ES 3.00
// (a "300 es" version line and its required precision qualifiers); the rest of
// each shader is common to both
#define SCRATCHPADD_GLSL_VERSION "#version 300 es\nprecision highp float;\nprecision highp int;\n"

// WebGL 2 has no fixed-function rasteriser: no polygon-mode wireframes, no
// indexed colour masks, no line smoothing. The renderer draws its wireframes
// and the ShaderPanel's outlines as filled geometry instead, on the web.
#define SCRATCHPADD_WEB_GL 1

namespace ScratchPadd::Scene {
// (the page has one context, current since it was made)
inline void *currentContext() { return nullptr; }
inline void useContext(void *) {}
} // namespace ScratchPadd::Scene

#else

// The desktop's full GL, through GLEW (which the renderer's linkProgram and
// the window's attach use)
#include <GL/glew.h>

#define SCRATCHPADD_GLSL_VERSION "#version 330 core\n"

namespace ScratchPadd::Scene {
// OpenGL's calls go to whichever window's context is current, and each window
// has its own, with the things made in it. So each of the backend's calls asks
// for its window's first: another may have opened, or been drawn in, since. A
// context is its GLFW window (Window.cpp); nothing's done if it's current.
void *currentContext();
void useContext(void *context);
} // namespace ScratchPadd::Scene

#endif
