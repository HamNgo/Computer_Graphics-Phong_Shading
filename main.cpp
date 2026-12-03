// Phong shading project.
// A shape (sphere, box or plane) drawn with our own software rasterizer (framebuffer + Z-buffer), shown with glDrawPixels,
// in three shading modes that share the same mesh, camera, light, material and lighting function.
// A Dear ImGui panel on the left edits everything live (gui.cpp). The keyboard shortcuts still work:
//
//   1 / 2 / 3     Flat / Gouraud / Phong shading        [ / ]   halve / double the shininess
//   M             cycle the mesh resolution              P       perspective / parallel
//   J / L         move the light along x      I / K  along y      U / O  along z
//   Arrow keys    turn the camera (phi / theta)      W / S  eye closer / farther
//   Mouse wheel   magnify / shrink the view (changes D)      ESC  quit
//   Build-up mode (tick it in the panel):  Page Down / N next step,  Page Up / B previous step
//
//   Tab (or the panel's button) switches to WALK MODE: first-person walk around and inside the house, panel hidden.
//     W A S D  move    mouse / arrow keys  look    Shift  run    1 / 2 / 3  shading
//     4 / 5 / 6  ambient / diffuse / specular on or off    - / =  render size    Tab or Esc  back to the panel

#include <GLFW/glfw3.h>
#include <cstdio>
#include <algorithm>
#include <string>
#include <vector>
#include "imgui/imgui.h"
#include "imgui/imgui_impl_glfw.h"
#include "imgui/imgui_impl_opengl2.h"
#include "vec3.h"
#include "mesh.h"
#include "camera.h"
#include "raster.h"
#include "lighting.h"
#include "shading.h"
#include "scene.h"
#include "house.h"
#include "clip.h"
#include "walk.h"
#include "gui.h"

Scene scene;
Framebuffer framebuffer;

// M cycles through these sphere resolutions (the GUI sliders can set any value). For a box or a plane it cycles
// the number of cells per face: 1, 2, 4, 8, 16. For the vase it cycles the number of slices: 6, 12, 24, 48, 96.
const int RESOLUTION_COUNT = 3;
const int STACKS[RESOLUTION_COUNT] = { 8, 16, 48 };
const int SLICES[RESOLUTION_COUNT] = { 16, 32, 96 };

const float TURN_SPEED_DEGREES_PER_SECOND = 60.0f;
const float MOVE_SPEED_UNITS_PER_SECOND = 5.0f;
const float LIGHT_SPEED_UNITS_PER_SECOND = 6.0f;
const float MIN_CAMERA_DISTANCE = 4.0f;
const float MAX_CAMERA_DISTANCE = 100.0f;
const float MAX_LIGHT_COORDINATE = 20.0f;
const float MIN_SHININESS = 1.0f;
const float MAX_SHININESS = 512.0f;
const float SCALE_FACTOR_PER_SCROLL_STEP = 1.1f;

// ---------------------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------------------
// Shows the framebuffer, as large as it fits (keeping its proportions), centred in the free part of the window:
// right of the control panel, or the whole window in walk mode.
void presentFramebuffer(GLFWwindow* window, ColorRGB background, bool fullWindow) {
    int windowWidth, windowHeight, pixelWidth, pixelHeight;
    glfwGetWindowSize(window, &windowWidth, &windowHeight);
    glfwGetFramebufferSize(window, &pixelWidth, &pixelHeight);

    glViewport(0, 0, pixelWidth, pixelHeight);
    glClearColor(background.r, background.g, background.b, 1.0f);   // same as the image's background, so no border shows
    glClear(GL_COLOR_BUFFER_BIT);

    float pixelsPerPoint = windowWidth > 0 ? float(pixelWidth) / windowWidth : 1.0f;   // > 1 on high-DPI screens
    int panelPixels = fullWindow ? 0 : int(PANEL_WIDTH * pixelsPerPoint);
    int areaWidth = pixelWidth - panelPixels;
    if (areaWidth < 1 || pixelHeight < 1) return;   // window too small to show the image

    float zoom = std::fmin(float(areaWidth) / framebuffer.width, float(pixelHeight) / framebuffer.height);
    int drawWidth = int(framebuffer.width * zoom), drawHeight = int(framebuffer.height * zoom);
    if (drawWidth < 1 || drawHeight < 1) return;

    glViewport(panelPixels + (areaWidth - drawWidth) / 2, (pixelHeight - drawHeight) / 2, drawWidth, drawHeight);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelZoom(zoom, zoom);
    glRasterPos2f(-1.0f, -1.0f);   // bottom-left corner of the viewport
    glDrawPixels(framebuffer.width, framebuffer.height, GL_RGB, GL_UNSIGNED_BYTE, framebuffer.pixels.data());
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------
bool mouseLookReady = false;   // false until the first mouse position of a walk session has been seen

// Switches between the panel/orbit view and the first-person walk-through.
void setWalkMode(GLFWwindow* window, bool on) {
    if (on == scene.walkMode) return;
    scene.walkMode = on;
    mouseLookReady = false;
    if (on) {
        chooseScene(scene, SCENE_HOUSE);          // the walk-through is in the house scene
        scene.buildUp = false;
        scene.player = Player();                  // start in the yard, facing the house
        scene.obstacles.clear();                  // collected again once the house is built
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);   // hide the pointer; the mouse now turns the view
        if (glfwRawMouseMotionSupported()) glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
    }
    else {
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        glfwSetWindowTitle(window, "Phong project");
    }
}

void cursorPositionCallback(GLFWwindow*, double x, double y) {
    static double lastX = 0.0, lastY = 0.0;
    if (scene.walkMode && mouseLookReady) {
        const float degreesPerPixel = 0.1f;
        scene.player.yawDegrees -= float(x - lastX) * degreesPerPixel;       // mouse right = turn right
        scene.player.pitchDegrees -= float(y - lastY) * degreesPerPixel;     // mouse down = look down
        scene.player.pitchDegrees = clampf(scene.player.pitchDegrees, -85.0f, 85.0f);
    }
    lastX = x;
    lastY = y;
    mouseLookReady = true;
}

void scrollCallback(GLFWwindow*, double, double scrollY) {
    if (scene.walkMode) return;
    if (ImGui::GetIO().WantCaptureMouse) return;   // the wheel is scrolling the panel
    float factor = std::pow(SCALE_FACTOR_PER_SCROLL_STEP, float(scrollY));
    scene.camera.projectionPlaneDistance = clampf(scene.camera.projectionPlaneDistance * factor,
        Camera::STARTING_PROJECTION_PLANE_DISTANCE * 0.1f,
        Camera::STARTING_PROJECTION_PLANE_DISTANCE * 10.0f);
}

void keyCallback(GLFWwindow* window, int key, int, int action, int) {
    if (!scene.walkMode && ImGui::GetIO().WantCaptureKeyboard) return;   // typing into a panel widget
    if (action != GLFW_PRESS) return;
    if (key == GLFW_KEY_TAB) { setWalkMode(window, !scene.walkMode); return; }
    if (scene.walkMode) {
        if (key == GLFW_KEY_ESCAPE) setWalkMode(window, false);          // Esc leaves walk mode (a second Esc quits)
        if (key == GLFW_KEY_1) scene.shadingMode = FLAT;
        if (key == GLFW_KEY_2) scene.shadingMode = GOURAUD;
        if (key == GLFW_KEY_3) scene.shadingMode = PHONG;
        if (key == GLFW_KEY_4) scene.walkTerms[0] = !scene.walkTerms[0];   // ambient
        if (key == GLFW_KEY_5) scene.walkTerms[1] = !scene.walkTerms[1];   // diffuse
        if (key == GLFW_KEY_6) scene.walkTerms[2] = !scene.walkTerms[2];   // specular
        if (key == GLFW_KEY_MINUS) scene.walkRenderHeight = scene.walkRenderHeight > 450 ? 450 : 300;
        if (key == GLFW_KEY_EQUAL) scene.walkRenderHeight = scene.walkRenderHeight < 450 ? 450 : 600;
        return;
    }
    if (key == GLFW_KEY_ESCAPE) glfwSetWindowShouldClose(window, GLFW_TRUE);
    if (key == GLFW_KEY_P) scene.camera.useParallelProjection = !scene.camera.useParallelProjection;
    if (key == GLFW_KEY_1) scene.shadingMode = FLAT;
    if (key == GLFW_KEY_2) scene.shadingMode = GOURAUD;
    if (key == GLFW_KEY_3) scene.shadingMode = PHONG;
    if (key == GLFW_KEY_M && scene.sceneKind == SCENE_SHAPE) {
        if (scene.shape == SHAPE_SPHERE) {
            int next = 0;   // the first preset above the current resolution, wrapping around
            for (int i = 0; i < RESOLUTION_COUNT; i++)
                if (STACKS[i] * SLICES[i] > scene.stacks * scene.slices) { next = i; break; }
            scene.stacks = STACKS[next];
            scene.slices = SLICES[next];
        }
        else {
            if (scene.shape == SHAPE_VASE) {
                scene.vaseSlices = scene.vaseSlices >= 64 ? 6 : scene.vaseSlices * 2;   // 6, 12, 24, 48, 96 ... then back to 6
                if (scene.vaseSlices < 6) scene.vaseSlices = 6;
            }
            else {
                int current = scene.shape == SHAPE_BOX ? scene.boxSegX : scene.planeSegX;
                int next = current >= 16 ? 1 : current * 2;
                if (scene.shape == SHAPE_BOX) scene.boxSegX = scene.boxSegY = scene.boxSegZ = next;
                else scene.planeSegX = scene.planeSegY = next;
            }
        }
        scene.meshDirty = true;
    }
    // Build-up steps: Page Down / N = next, Page Up / B = back (also what a presentation clicker sends).
    if (scene.buildUp && (key == GLFW_KEY_PAGE_DOWN || key == GLFW_KEY_N) && scene.buildStep < BUILD_STEP_COUNT - 1) scene.buildStep++;
    if (scene.buildUp && (key == GLFW_KEY_PAGE_UP || key == GLFW_KEY_B) && scene.buildStep > 0) scene.buildStep--;
    if (key == GLFW_KEY_LEFT_BRACKET)
        scene.material.shininess = clampf(scene.material.shininess * 0.5f, MIN_SHININESS, MAX_SHININESS);
    if (key == GLFW_KEY_RIGHT_BRACKET)
        scene.material.shininess = clampf(scene.material.shininess * 2.0f, MIN_SHININESS, MAX_SHININESS);
}

bool isKeyHeld(GLFWwindow* window, int key) {
    return glfwGetKey(window, key) == GLFW_PRESS;
}

// Arrow keys turn the camera, W / S move it.
void moveCamera(GLFWwindow* window, float secondsPassed) {
    Camera& camera = scene.camera;
    float turn = TURN_SPEED_DEGREES_PER_SECOND * secondsPassed;
    float move = MOVE_SPEED_UNITS_PER_SECOND * secondsPassed;

    if (isKeyHeld(window, GLFW_KEY_RIGHT)) camera.phiDegrees += turn;
    if (isKeyHeld(window, GLFW_KEY_LEFT))  camera.phiDegrees -= turn;
    if (isKeyHeld(window, GLFW_KEY_UP))    camera.thetaDegrees += turn;
    if (isKeyHeld(window, GLFW_KEY_DOWN))  camera.thetaDegrees -= turn;
    if (isKeyHeld(window, GLFW_KEY_W)) camera.distance -= move;
    if (isKeyHeld(window, GLFW_KEY_S)) camera.distance += move;
}

// J / L, I / K and U / O move the light.
void moveLight(GLFWwindow* window, float secondsPassed) {
    float move = LIGHT_SPEED_UNITS_PER_SECOND * secondsPassed;
    Vec3& p = scene.light.position;

    if (isKeyHeld(window, GLFW_KEY_L)) p.x += move;
    if (isKeyHeld(window, GLFW_KEY_J)) p.x -= move;
    if (isKeyHeld(window, GLFW_KEY_I)) p.y += move;
    if (isKeyHeld(window, GLFW_KEY_K)) p.y -= move;
    if (isKeyHeld(window, GLFW_KEY_U)) p.z += move;
    if (isKeyHeld(window, GLFW_KEY_O)) p.z -= move;
}

// Walk mode: WASD moves along the looking direction (Shift runs), the arrow keys turn the view like the mouse does.
void updateWalk(GLFWwindow* window, float secondsPassed) {
    Player& player = scene.player;
    if (secondsPassed > 0.05f) secondsPassed = 0.05f;   // after a stall, do not jump far in one step

    float turn = 90.0f * secondsPassed;
    if (isKeyHeld(window, GLFW_KEY_LEFT))  player.yawDegrees += turn;
    if (isKeyHeld(window, GLFW_KEY_RIGHT)) player.yawDegrees -= turn;
    if (isKeyHeld(window, GLFW_KEY_UP))    player.pitchDegrees += turn;
    if (isKeyHeld(window, GLFW_KEY_DOWN))  player.pitchDegrees -= turn;
    player.pitchDegrees = clampf(player.pitchDegrees, -85.0f, 85.0f);
    if (player.yawDegrees > 180.0f)  player.yawDegrees -= 360.0f;
    if (player.yawDegrees < -180.0f) player.yawDegrees += 360.0f;

    float yaw = player.yawDegrees * DEGREES_TO_RADIANS;
    float forwardX = std::cos(yaw), forwardY = std::sin(yaw);   // horizontal looking direction
    float leftX = -forwardY, leftY = forwardX;
    float moveX = 0.0f, moveY = 0.0f;
    if (isKeyHeld(window, GLFW_KEY_W)) { moveX += forwardX; moveY += forwardY; }
    if (isKeyHeld(window, GLFW_KEY_S)) { moveX -= forwardX; moveY -= forwardY; }
    if (isKeyHeld(window, GLFW_KEY_A)) { moveX += leftX;    moveY += leftY; }
    if (isKeyHeld(window, GLFW_KEY_D)) { moveX -= leftX;    moveY -= leftY; }
    float length = std::sqrt(moveX * moveX + moveY * moveY);
    if (length > 0.0f) {
        bool running = isKeyHeld(window, GLFW_KEY_LEFT_SHIFT) || isKeyHeld(window, GLFW_KEY_RIGHT_SHIFT);
        float speed = (running ? 6.0f : 3.0f) * secondsPassed;   // units (about metres) per second
        movePlayer(player, moveX / length * speed, moveY / length * speed, scene.obstacles);
    }
}

// Keeps values inside the ranges the renderer and the panel sliders assume (keys and the GUI both edit them).
void limitSceneValues() {
    Camera& camera = scene.camera;
    if (camera.phiDegrees > 180.0f)  camera.phiDegrees -= 360.0f;    // phi wraps around
    if (camera.phiDegrees < -180.0f) camera.phiDegrees += 360.0f;
    camera.thetaDegrees = clampf(camera.thetaDegrees, -Camera::MAX_THETA_DEGREES, Camera::MAX_THETA_DEGREES);
    camera.distance = clampf(camera.distance, MIN_CAMERA_DISTANCE, MAX_CAMERA_DISTANCE);
    Vec3& p = scene.light.position;
    p.x = clampf(p.x, -MAX_LIGHT_COORDINATE, MAX_LIGHT_COORDINATE);
    p.y = clampf(p.y, -MAX_LIGHT_COORDINATE, MAX_LIGHT_COORDINATE);
    p.z = clampf(p.z, -MAX_LIGHT_COORDINATE, MAX_LIGHT_COORDINATE);
}

// The material and light used for one part this frame: the part's own material, adjusted by the build-up step
// (each step keeps only what has been introduced so far) or by the "Show terms" switches in free mode.
static void materialForFrame(const Scene& scene, const Material& partMaterial, Material& material, Light& light) {
    material = partMaterial;
    light = scene.light;
    if (scene.walkMode) {
        // Walking: the terms are switched with keys 4 / 5 / 6. One light per frame: the lamp while inside, the sun outside.
        if (!scene.walkTerms[0]) material.ambient = 0.0f;
        if (!scene.walkTerms[1]) material.diffuse = 0.0f;
        if (!scene.walkTerms[2]) material.specular = 0.0f;
        bool inside = isInsideHouse(scene.player.x, scene.player.y);
        light.position = inside ? HOUSE_LAMP_POSITION : HOUSE_SUN_POSITION;
        light.color = inside ? HOUSE_LAMP_COLOUR : Vec3{ 1.0f, 1.0f, 1.0f };
    }
    else if (scene.buildUp) {
        if (scene.buildStep < BUILD_COLOUR) { material.baseColor = { 1.0f, 1.0f, 1.0f }; light.color = { 1.0f, 1.0f, 1.0f }; }   // no colour yet: grey
        if (scene.buildStep < BUILD_DIFFUSE) material.diffuse = 0.0f;
        if (scene.buildStep < BUILD_SPECULAR) material.specular = 0.0f;
    }
    else {
        if (!scene.showAmbient)  material.ambient = 0.0f;
        if (!scene.showDiffuse)  material.diffuse = 0.0f;
        if (!scene.showSpecular) material.specular = 0.0f;
    }
}

// The grey a colour turns into when colour is taken away (used by the first two build-up steps in the house scene,
// so the parts stay distinguishable).
static float greyOf(ColorRGB c) { return 0.3f * c.r + 0.59f * c.g + 0.11f * c.b; }

// ---------------------------------------------------------------------------
// Draws one part of the scene into `target` (the framebuffer, or the glass layer).
// Parts that reach behind the eye are cut at the near plane first (clip.cpp), so nothing vanishes when the camera is close.
static void drawPart(const Camera& camera, int i, Vec3 sunPosition, Framebuffer& target) {
    const SceneObject* part = scene.sceneKind == SCENE_HOUSE ? &scene.houseObjects[i] : nullptr;
    const Mesh& original = objectMesh(scene, i);
    const Material& partMaterial = objectMaterial(scene, i);
    bool house = part != nullptr;

    Mesh moved;                                   // a copy at the sun's position, for the fake sun
    const Mesh* source = &original;
    if (part && part->followsSun) { moved = original; translateMesh(moved, sunPosition); source = &moved; }

    Mesh clipped;
    const Mesh* mesh = source;
    if (meshNeedsClipping(*source, camera)) { clipped = clipToNearPlane(*source, camera); mesh = &clipped; }

    if (part && part->unlit) {
        // Decorations (the fake sun, the lamp bulb): a flat colour. They are not part of the lighting model.
        renderSolid(*mesh, camera, partMaterial.baseColor, target);
        return;
    }
    if (scene.buildUp && scene.buildStep == BUILD_BARE) {
        float grey = house ? greyOf(partMaterial.baseColor) : 0.75f;
        renderSolid(*mesh, camera, { grey, grey, grey }, target);
    }
    else if (scene.buildUp && scene.buildStep == BUILD_NORMALS) {
        float grey = house ? 0.45f * greyOf(partMaterial.baseColor) : 0.3f;   // dark: the arrows are drawn over it
        renderSolid(*mesh, camera, { grey, grey, grey }, target);
    }
    else {
        Material material;
        Light light;
        materialForFrame(scene, partMaterial, material, light);
        renderMesh(*mesh, camera, scene.shadingMode, light, material, target);
    }
}

// Draws every part of the scene into the framebuffer with the given camera.
static Framebuffer glassLayer;   // see-through parts are drawn here, then blended over the image

static void renderParts(const Camera& camera, bool house) {
    Vec3 sunPosition = scene.walkMode ? HOUSE_SUN_POSITION : scene.light.position;

    // Draw the parts nearest to the camera first (the ground last). The Z-buffer decides what is visible, so the
    // picture is identical in any order; but a pixel that is already covered by something nearer is rejected by the
    // depth test before it is shaded, which saves a lot of per-pixel lighting work.
    std::vector<std::pair<float, int>> order;
    for (int i = 0; i < objectCount(scene); i++) {
        float distanceSquared = 0.0f;
        if (house) {
            const SceneObject& part = scene.houseObjects[i];
            Vec3 centre = boundingBoxCentre(part.mesh);
            if (part.followsSun) centre = centre + sunPosition;
            Vec3 toCentre = centre - camera.eye;
            distanceSquared = part.drawLast ? 1e30f : dot(toCentre, toCentre);
        }
        order.push_back({ distanceSquared, i });
    }
    std::sort(order.begin(), order.end());

    std::vector<int> glass;   // see-through parts: drawn after all the solid ones
    for (const std::pair<float, int>& entry : order) {
        int i = entry.second;
        if (house && scene.buildUp && scene.houseObjects[i].unlit) continue;   // decorations are left out of the step-by-step views
        if (house && !scene.buildUp && scene.houseObjects[i].alpha < 1.0f) { glass.push_back(i); continue; }
        drawPart(camera, i, sunPosition, framebuffer);
    }

    if (!glass.empty()) {
        // The glass is rendered into its own layer that starts with a copy of the image's depth buffer, so solid
        // things in front of the glass still hide it. Then the layer is blended over the image.
        if (glassLayer.width != framebuffer.width || glassLayer.height != framebuffer.height)
            glassLayer = Framebuffer(framebuffer.width, framebuffer.height);
        glassLayer.depth = framebuffer.depth;
        for (int i : glass) drawPart(camera, i, sunPosition, glassLayer);
        compositeLayer(framebuffer, glassLayer, scene.houseObjects[glass[0]].alpha);
    }
}

// Rebuilds the mesh(es) when something that shapes them has changed.
static void rebuildSceneIfNeeded() {
    if (!scene.meshDirty) return;
    if (scene.sceneKind == SCENE_HOUSE) {
        scene.houseObjects = makeHouseScene();
        if (scene.selectedPart >= (int)scene.houseObjects.size()) scene.selectedPart = 0;
        scene.meshRadius = 4.0f;   // about the size of the house; only used to size the arrows
        scene.obstacles = collectObstacles(scene.houseObjects);
    }
    else if (scene.shape == SHAPE_BOX)
        scene.mesh = makeBox(scene.boxWidth, scene.boxDepth, scene.boxHeight, scene.boxSegX, scene.boxSegY, scene.boxSegZ);
    else if (scene.shape == SHAPE_PLANE)
        scene.mesh = makePlane(scene.planeWidth, scene.planeDepth, scene.planeSegX, scene.planeSegY);
    else if (scene.shape == SHAPE_VASE) {
        scene.mesh = makeVase(scene.vaseHeight, scene.vaseWidth, scene.vaseSlices);
        translateMesh(scene.mesh, { 0.0f, 0.0f, -scene.vaseHeight * 0.5f });   // centred on the origin, where the camera looks
    }
    else
        scene.mesh = makeSphere(scene.sphereRadius, scene.stacks, scene.slices);
    if (scene.sceneKind == SCENE_SHAPE) scene.meshRadius = boundingRadius(scene.mesh);
    scene.meshDirty = false;
    scene.focus = Pick();       // triangle numbers changed: choose new ones
    scene.probe = Pick();
}

static void setWalkTitle(GLFWwindow* window) {
    static std::string lastTitle;
    const char* modeNames[] = { "Flat", "Gouraud", "Phong" };
    char title[300];
    std::snprintf(title, sizeof title,
        "Walk mode | %s | light: %s | terms: %s%s%s | WASD move, mouse look, Shift run, 1/2/3 shading, 4/5/6 terms, Tab/Esc back",
        modeNames[scene.shadingMode], isInsideHouse(scene.player.x, scene.player.y) ? "lamp" : "sun",
        scene.walkTerms[0] ? "A" : "-", scene.walkTerms[1] ? "D" : "-", scene.walkTerms[2] ? "S" : "-");
    if (lastTitle != title) { glfwSetWindowTitle(window, title); lastTitle = title; }   // only when it changes
}

int main() {
    if (!glfwInit()) return -1;
    GLFWwindow* window = glfwCreateWindow(1100, 780, "Phong project", nullptr, nullptr);
    if (!window) { glfwTerminate(); return -1; }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    // Our callbacks first, then ImGui: ImGui installs its own and calls ours afterwards.
    glfwSetKeyCallback(window, keyCallback);
    glfwSetScrollCallback(window, scrollCallback);
    glfwSetCursorPosCallback(window, cursorPositionCallback);
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;   // don't write imgui.ini next to the program
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL2_Init();

    scene.walkCamera.firstPerson = true;
    scene.walkCamera.projectionPlaneDistance = 2.0f;   // with screenScale 0.6: about 80 degrees across a square view

    float renderMilliseconds = 0.0f;
    double previousTime = glfwGetTime();
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();

        double currentTime = glfwGetTime();
        float secondsPassed = float(currentTime - previousTime);
        previousTime = currentTime;

        if (scene.walkMode) {
            // ---------------- Walk mode: no panel, first-person view over the whole window ----------------
            rebuildSceneIfNeeded();
            updateWalk(window, secondsPassed);

            // The image is as wide as the window needs (keeping its height fixed for speed).
            int windowWidth, windowHeight;
            glfwGetWindowSize(window, &windowWidth, &windowHeight);
            float aspect = windowHeight > 0 ? clampf(float(windowWidth) / windowHeight, 1.0f, 2.4f) : 1.0f;
            int imageHeight = scene.walkRenderHeight, imageWidth = int(imageHeight * aspect + 0.5f);
            if (framebuffer.width != imageWidth || framebuffer.height != imageHeight) framebuffer = Framebuffer(imageWidth, imageHeight);

            Camera& camera = scene.walkCamera;
            camera.aspect = float(imageWidth) / imageHeight;
            camera.position = { scene.player.x, scene.player.y, PLAYER_EYE_HEIGHT };
            camera.yawDegrees = scene.player.yawDegrees;
            camera.pitchDegrees = scene.player.pitchDegrees;
            camera.update();

            ColorRGB sky = { 0.53f, 0.70f, 0.90f };
            framebuffer.clear(sky);
            renderParts(camera, true);
            presentFramebuffer(window, { 0.0f, 0.0f, 0.0f }, true);
            setWalkTitle(window);
            glfwSwapBuffers(window);
            continue;
        }

        // ---------------- Panel mode: the orbit camera, the control panel and the step-by-step views ----------------
        ImGui_ImplOpenGL2_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        if (!ImGui::GetIO().WantCaptureKeyboard) {
            moveCamera(window, secondsPassed);
            moveLight(window, secondsPassed);
        }
        drawControlPanel(scene, renderMilliseconds);
        if (scene.walkRequested) { scene.walkRequested = false; setWalkMode(window, true); }

        // Apply whatever the keys and the panel changed.
        limitSceneValues();
        scene.camera.update();
        rebuildSceneIfNeeded();
        scene.renderSizeChanged = false;
        if (framebuffer.width != scene.renderSize || framebuffer.height != scene.renderSize)
            framebuffer = Framebuffer(scene.renderSize, scene.renderSize);

        // Arrows for the normals step: drawn once the camera and mesh are up to date for this frame.
        if (scene.buildUp && scene.buildStep == BUILD_NORMALS) drawNormalsOverlay(scene);
        if (scene.buildUp && (scene.buildStep == BUILD_DIFFUSE || scene.buildStep == BUILD_SPECULAR)) drawLightingOverlay(scene);
        ImGui::Render();

        double renderStart = glfwGetTime();
        bool house = scene.sceneKind == SCENE_HOUSE;
        // Free mode: a dark background for a single shape, sky blue for the house scene. Build-up: black.
        ColorRGB background = scene.buildUp ? ColorRGB{ 0.0f, 0.0f, 0.0f }
        : house ? ColorRGB{ 0.53f, 0.70f, 0.90f } : ColorRGB{ 0.1f, 0.1f, 0.12f };
        framebuffer.clear(background);
        scene.camera.aspect = 1.0f;
        renderParts(scene.camera, house);
        float thisFrame = float((glfwGetTime() - renderStart) * 1000.0);
        renderMilliseconds = renderMilliseconds == 0.0f ? thisFrame : 0.9f * renderMilliseconds + 0.1f * thisFrame;

        presentFramebuffer(window, house && !scene.buildUp ? ColorRGB{ 0.1f, 0.1f, 0.12f } : background, false);
        ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    ImGui_ImplOpenGL2_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwTerminate();
    return 0;
}