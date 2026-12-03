// mesh.h : triangle mesh data, the shape generators (sphere, box, plane), and normal calculation.
#pragma once
#include <vector>
#include "vec3.h"

struct Vertex {
    Vec3 position;   // world space
    Vec3 normal;     // unit length
};

struct Triangle { int a, b, c; };   // indices into Mesh::vertices, counter-clockwise seen from outside

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<Triangle> triangles;
};

// Z-up UV sphere centred on the origin. Triangles are counter-clockwise seen from outside.
// Vertex normals are exact (position / radius). Higher stacks/slices = smoother sphere.
Mesh makeSphere(float radius, int stacks, int slices);

// Rectangular box centred on the origin (width along x, depth along y, height along z).
// Every face is a grid of segX/segY/segZ cells (2 triangles each), so a face can be as coarse as 2 triangles.
// Each face has its own vertices with the face's normal, so the edges stay sharp.
// Triangles are counter-clockwise seen from outside.
Mesh makeBox(float width, float depth, float height, int segX, int segY, int segZ);

// Flat rectangle centred on the origin in the x-y plane, facing +z (up), divided into segX x segY cells.
// Triangles are counter-clockwise seen from above (+z).
Mesh makePlane(float width, float depth, int segX, int segY);

// Gable (house) roof: a closed slab with real thickness, bent over a ridge. Centred on x and y, its eaves are at
// z = 0 and its ridge at z = height (the underside is `thickness` lower). It runs along x. Outer sides, underside,
// the thin edge at each eave and the end caps are separate faces with their own vertices (sharp edges), all
// counter-clockwise seen from outside, so the roof is watertight.
Mesh makeGableRoof(float length, float width, float height, float thickness, int segLength, int segSlope);

// A triangle standing in the y-z plane at x = 0, facing +x: base `width` on z = 0, apex at z = height.
// (Used for the wall under the roof at each end of the house. flippedCopy() makes the one that faces -x.)
Mesh makeGableWall(float width, float height);

// One point of the outline of a lathe-turned shape (a vase): distance from the axis, and height.
struct ProfilePoint { float radius, height; };

// Surface of revolution around the z axis, made by turning `profile` (listed from bottom to top, with the outside
// at larger radius) through `slices` steps. Normals come from the profile, so the curve shades smoothly.
// Listing a point twice makes a sharp edge there (each copy gets the normal of its own side).
Mesh makeLathe(const std::vector<ProfilePoint>& profile, int slices);

// A vase, turned from a fixed outline (foot, belly, neck, lip) with smooth normals on the body and sharp edges at
// the foot, the rim and the top. It stands on z = 0 and is `height` tall; `widthScale` 1 gives the proportions of the
// vase in the house (0.76 tall), larger is wider. `slices` is the number of steps around.
Mesh makeVase(float height, float widthScale, int slices);

// A copy of the mesh seen from the other side: triangle winding reversed and every normal negated.
Mesh flippedCopy(const Mesh& mesh);

// Moves every vertex of the mesh by offset (normals are unchanged).
void translateMesh(Mesh& mesh, Vec3 offset);

// Centre of the box that encloses the mesh.
Vec3 boundingBoxCentre(const Mesh& mesh);

// Largest distance of any vertex from the origin (used to size the arrows drawn on top of a shape).
float boundingRadius(const Mesh& mesh);

// Unit normal of one triangle (from its winding order).
Vec3 faceNormal(const Mesh& mesh, const Triangle& triangle);

// Overwrites every vertex normal with the area-weighted average of the faces touching it.
// Not needed for the sphere (its normals are exact), but it is what any other mesh needs,
// and it is a handy cross-check of the sphere's normals.
void computeSmoothNormals(Mesh& mesh);