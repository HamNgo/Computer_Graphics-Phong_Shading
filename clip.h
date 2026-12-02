// clip.h : cuts triangles against the near plane of the camera.
//
// The projection divides by depth, so a point at or behind the eye cannot be projected. Without clipping, any
// triangle with one vertex behind the eye is dropped, which leaves holes as soon as the camera is close to a
// surface (walking around). Here such triangles are cut at the near plane instead: the part in front of the eye is
// kept, as one or two triangles whose new corners get a position and a normal interpolated along the cut edge.
// This works on the mesh BEFORE shading, so renderMesh and the lighting code are not affected at all.
#pragma once
#include "mesh.h"
#include "camera.h"

// Depth of the cutting plane in front of the eye (just beyond Camera::NEAR_PLANE so the cut corners count as visible).
const float CLIP_DEPTH = Camera::NEAR_PLANE + 0.001f;

// True if at least one vertex used by a triangle is closer than the cutting plane.
bool meshNeedsClipping(const Mesh& mesh, const Camera& camera);

// Returns a copy of the mesh in which every triangle lies entirely in front of the cutting plane.
Mesh clipToNearPlane(const Mesh& mesh, const Camera& camera);
