// gui.h : the control panel (Dear ImGui). It only edits the Scene; it never draws the 3D view.
#pragma once
#include "scene.h"

const float PANEL_WIDTH = 360.0f;   // logical pixels, left side of the window

// Call once per frame between ImGui::NewFrame() and ImGui::Render().
// renderMilliseconds: how long the last software render took (shown as a readout).
void drawControlPanel(Scene& scene, float renderMilliseconds);

// Draws the normals step: the focus triangle's vertex normals and blended normals as arrows on top of the 3D view.
// Also lets the user click the sphere to choose another triangle. Call after the camera and mesh are up to date
// for this frame, and before ImGui::Render().
void drawNormalsOverlay(Scene& scene);

// Draws the diffuse and specular steps' vectors (N and L; also R and V for the specular step) as arrows at one
// point of the surface, which the user moves by clicking the sphere. Same call rules as drawNormalsOverlay.
void drawLightingOverlay(Scene& scene);