// scene.h : everything the user can change while the program runs, in one place.
// main.cpp renders it; gui.cpp edits it.
#pragma once
#include <vector>
#include "mesh.h"
#include "object.h"
#include "house.h"
#include "walk.h"
#include "camera.h"
#include "lighting.h"
#include "shading.h"

// Which terms of the lighting equation are shown at startup (and after a reset).
// Specular starts switched off, so no highlight is visible until "Specular" is ticked in the panel.
const bool START_SHOW_AMBIENT = true;
const bool START_SHOW_DIFFUSE = true;
const bool START_SHOW_SPECULAR = false;

// The material the program starts with (and what "Reset material" returns to).
inline Material defaultMaterial() {
    return { 0.15f, 0.7f, 0.6f, 32.0f, { 0.95f, 0.55f, 0.15f }, { 1.0f, 1.0f, 1.0f } };
}

// Steps of the step-by-step build-up (see gui.cpp for the text shown for each one).
enum BuildStep {
    BUILD_BARE,       // plain fill: no lighting, no colour
    BUILD_NORMALS,    // the normal at every pixel, shown as colour
    BUILD_AMBIENT,    // ka
    BUILD_DIFFUSE,    // ka + kd * max(0, N.L)
    BUILD_COLOUR,     // colour * (ka + kd * max(0, N.L))
    BUILD_SPECULAR,   // ... + ks * max(0, R.V)^n
    BUILD_STEP_COUNT
};

enum ShapeType { SHAPE_SPHERE, SHAPE_BOX, SHAPE_PLANE, SHAPE_VASE };

// What is on screen: one shape that the panel edits, or the house-and-yard scene made of several parts.
enum SceneKind { SCENE_SHAPE, SCENE_HOUSE };

// A point of the scene that the user clicked: which part, which triangle of it, and the barycentric weights.
struct Pick {
    int object = 0;     // index of the part (always 0 for the single shape)
    int triangle = -1;  // -1 = nothing chosen
    float weights[3] = { 1.0f / 3.0f, 1.0f / 3.0f, 1.0f / 3.0f };
};

struct Scene {
    Camera camera;
    Light light = { { 8.0f, 4.0f, 8.0f }, { 1.0f, 1.0f, 1.0f } };   // fixed in world space
    Material material = defaultMaterial();
    // Switch a term of the lighting equation off to see what the others contribute on their own.
    bool showAmbient = START_SHOW_AMBIENT;
    bool showDiffuse = START_SHOW_DIFFUSE;
    bool showSpecular = START_SHOW_SPECULAR;
    ShadingMode shadingMode = PHONG;

    bool buildUp = false;             // true: show the picture one step at a time instead of the free controls
    int buildStep = BUILD_BARE;
    Pick focus;                       // the triangle whose normals are drawn as arrows in the normals step
    Pick probe;                       // the point the diffuse and specular steps look at (both set by clicking)

    // The shape on screen and its settings. Changing any of them sets meshDirty, and the mesh is rebuilt.
    int shape = SHAPE_SPHERE;
    float sphereRadius = 3.0f;
    int stacks = 16;
    int slices = 32;
    float boxWidth = 4.0f, boxDepth = 4.0f, boxHeight = 4.0f;   // along x, y, z
    int boxSegX = 2, boxSegY = 2, boxSegZ = 2;                  // cells per face along each axis
    float planeWidth = 8.0f, planeDepth = 8.0f;                 // along x, y
    int planeSegX = 1, planeSegY = 1;
    float vaseHeight = 6.0f, vaseWidth = 1.0f;                  // height, and width relative to the house's vase
    int vaseSlices = 32;                                        // steps around the vase
    bool meshDirty = true;
    Mesh mesh;                        // the current shape (single-shape scene)
    float meshRadius = 3.0f;          // largest distance of a vertex from the origin (sizes the arrows)

    // The house-and-yard scene: several parts, each with its own mesh and material (built by makeHouseScene()).
    int sceneKind = SCENE_SHAPE;
    std::vector<SceneObject> houseObjects;
    int selectedPart = 0;             // the part whose material the panel edits

    // ---- Walk mode: walk around the house-and-yard scene in first person, with the panel hidden ----
    bool walkMode = false;
    bool walkRequested = false;       // set by the panel's button; main.cpp switches modes
    Player player;
    Camera walkCamera;                // first-person camera (set up in main.cpp)
    std::vector<Aabb> obstacles;      // what the player cannot walk through (collected when the house is built)
    bool walkTerms[3] = { true, true, true };   // ambient, diffuse, specular: all on while walking
    int walkRenderHeight = 450;       // the walk-mode image is this many pixels high (and as wide as the window needs)

    int renderSize = 600;             // framebuffer is renderSize x renderSize pixels
    bool renderSizeChanged = false;
};

// ---- Access to the parts of whichever scene is shown (the single shape counts as one part) ----
inline int objectCount(const Scene& scene) {
    return scene.sceneKind == SCENE_HOUSE ? (int)scene.houseObjects.size() : 1;
}
inline const Mesh& objectMesh(const Scene& scene, int index) {
    return scene.sceneKind == SCENE_HOUSE ? scene.houseObjects[index].mesh : scene.mesh;
}
inline const Material& objectMaterial(const Scene& scene, int index) {
    return scene.sceneKind == SCENE_HOUSE ? scene.houseObjects[index].material : scene.material;
}
// The material the panel's sliders edit.
inline Material& activeMaterial(Scene& scene) {
    bool housePart = scene.sceneKind == SCENE_HOUSE && scene.selectedPart >= 0 && scene.selectedPart < (int)scene.houseObjects.size();
    return housePart ? scene.houseObjects[scene.selectedPart].material : scene.material;
}

// Camera and light that suit each scene. Switching scenes moves the camera and light to these.
inline void chooseScene(Scene& scene, int kind) {
    if (kind == scene.sceneKind) return;
    scene.sceneKind = kind;
    scene.meshDirty = true;
    scene.focus = Pick();
    scene.probe = Pick();
    scene.camera.projectionPlaneDistance = Camera::STARTING_PROJECTION_PLANE_DISTANCE;
    if (kind == SCENE_HOUSE) {
        scene.camera.phiDegrees = -60.0f;      // looking at the front of the house (the door side, -y)
        scene.camera.thetaDegrees = 25.0f;
        scene.camera.distance = 26.0f;
        scene.light.position = HOUSE_SUN_POSITION;   // a "sun" in front of the house, to the right
        scene.selectedPart = 0;
    }
    else {
        scene.camera.phiDegrees = 50.0f;
        scene.camera.thetaDegrees = 30.0f;
        scene.camera.distance = 12.0f;
        scene.light.position = { 8.0f, 4.0f, 8.0f };
    }
}