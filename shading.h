// shading.h : the three shading modes. Same mesh, camera, light, material and lighting
// function for all of them; only the place where the lighting is evaluated changes.
#pragma once
#include "mesh.h"
#include "camera.h"
#include "lighting.h"
#include "raster.h"

enum ShadingMode { FLAT, GOURAUD, PHONG };

// Draws the mesh into the framebuffer (the caller clears it first).
void renderMesh(const Mesh& mesh, const Camera& camera, ShadingMode mode,
    const Light& light, const Material& material, Framebuffer& framebuffer);

// ---- Views for the step-by-step build-up. They do not use the lighting function. ----

// Every covered pixel gets the same colour (no lighting, no colour information).
void renderSolid(const Mesh& mesh, const Camera& camera, ColorRGB fill, Framebuffer& framebuffer);

// Returns the index of the front-most triangle covering the pixel (px, py) of a width x height image
// (pixel coordinates, y up, same as the framebuffer), or -1 if no triangle covers it.
// If weightsOut is given, it receives the barycentric weights (alpha, beta, gamma) of the pixel in that triangle.
// If depthOut is given, it receives the Z-buffer depth there (smaller = closer), to compare hits in several meshes.
int findTriangleAt(const Mesh& mesh, const Camera& camera, int width, int height, float px, float py,
    float* weightsOut = nullptr, float* depthOut = nullptr);