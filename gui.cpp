#include "gui.h"
#include "imgui/imgui.h"
#include <cmath>

// Text shown for each step of the build-up (same order as the BuildStep enum in scene.h).
// ASCII only: the default ImGui font has no maths symbols.
struct StepText {
    const char* name;
    const char* equation;
    const char* note;
};
static const StepText STEP_TEXT[BUILD_STEP_COUNT] = {
    { "Bare shape",
      "no lighting, no colour",
      "Just a silhouette. Nothing tells us the surface is round yet." },
    { "Interpolated normals",
      "N  (a direction: 3 numbers x, y, z)",
      "Each vertex stores a normal (yellow arrows). Phong blends the 3 vertex normals with the barycentric weights "
      "at every pixel and normalizes the result (cyan arrows). Click the shape to look at another triangle." },
    { "Ambient",
      "I = ka",
      "A constant: the same everywhere, so there is no shape. Raise ka if it is too dim to see." },
    { "Diffuse",
      "I = ka + kd * max(0, N.L)",
      "The smaller the angle between N and L, the brighter the point: that gives the 3D shape. Click the shape to move the "
      "probe, and switch Flat / Gouraud / Phong: this is where the modes differ." },
    { "Surface colour",
      "I = colour * (ka + kd * max(0, N.L))",
      "The grey result of ambient + diffuse is multiplied by the surface colour." },
    { "Specular",
      "I = colour * (ka + kd * max(0, N.L)) + ks * max(0, R.V)^n",
      "R is L mirrored about N. The closer R points to V, the brighter the highlight. Move the light or rotate the camera "
      "and watch R and V. The highlight is added on top in the highlight colour, not multiplied by the surface colour." },
};


// ---------------------------------------------------------------------------
// Arrows drawn over the 3D view (normals, diffuse and specular steps)
// ---------------------------------------------------------------------------
static const ImU32 COLOUR_VERTEX_NORMAL = IM_COL32(255, 217, 51, 255);    // yellow: a vertex normal
static const ImU32 COLOUR_N = IM_COL32(51, 230, 255, 255);    // cyan:   the normal N at a point
static const ImU32 COLOUR_L = IM_COL32(255, 255, 255, 255);   // white:  direction to the light L
static const ImU32 COLOUR_R = IM_COL32(255, 102, 230, 255);   // pink:   reflection direction R
static const ImU32 COLOUR_V = IM_COL32(102, 255, 102, 255);   // green:  direction to the camera V
static const ImU32 COLOUR_OUTLINE = IM_COL32(255, 255, 255, 230);

static const ImVec4 TEXT_YELLOW(1.0f, 0.85f, 0.2f, 1.0f);
static const ImVec4 TEXT_N(0.2f, 0.9f, 1.0f, 1.0f);
static const ImVec4 TEXT_L(1.0f, 1.0f, 1.0f, 1.0f);
static const ImVec4 TEXT_R(1.0f, 0.4f, 0.9f, 1.0f);
static const ImVec4 TEXT_V(0.4f, 1.0f, 0.4f, 1.0f);

// Where the square 3D image sits in the window (logical pixels): the largest square right of the panel.
struct ViewRect { float left, top, side; };

static ViewRect computeViewRect() {
    ImVec2 display = ImGui::GetIO().DisplaySize;
    float areaWidth = display.x - PANEL_WIDTH;
    float side = areaWidth < display.y ? areaWidth : display.y;
    return { PANEL_WIDTH + (areaWidth - side) * 0.5f, (display.y - side) * 0.5f, side };
}

// Camera screen coordinates (-1..1, y up) to window coordinates (y down).
static bool projectToWindow(const Camera& camera, const ViewRect& view, Vec3 worldPoint, ImVec2& out) {
    ScreenPoint s = camera.project(worldPoint);
    if (!s.visible) return false;
    out = ImVec2(view.left + (s.x * 0.5f + 0.5f) * view.side,
        view.top + (1.0f - (s.y * 0.5f + 0.5f)) * view.side);
    return true;
}

// An arrow with a dark outline (so it shows on both dark and bright surfaces) and an optional letter at its tip.
static void drawArrow(ImDrawList* list, ImVec2 from, ImVec2 to, ImU32 colour, float thickness, const char* label = nullptr) {
    const ImU32 shadow = IM_COL32(0, 0, 0, 0);
    list->AddLine(from, to, shadow, thickness + 3.0f);
    list->AddLine(from, to, colour, thickness);
    list->AddCircleFilled(from, thickness + 1.5f, shadow);
    list->AddCircleFilled(from, thickness + 0.5f, colour);   // dot on the surface point the arrow starts at

    float dx = to.x - from.x, dy = to.y - from.y;
    float length = std::sqrt(dx * dx + dy * dy);
    if (length >= 8.0f) {                                    // long enough for an arrow head
        dx /= length;
        dy /= length;
        const float headLength = 11.0f, headHalfWidth = 5.5f;
        ImVec2 base(to.x - dx * headLength, to.y - dy * headLength);
        ImVec2 left(base.x - dy * headHalfWidth, base.y + dx * headHalfWidth);
        ImVec2 right(base.x + dy * headHalfWidth, base.y - dx * headHalfWidth);
        list->AddTriangle(to, left, right, shadow, 2.5f);
        list->AddTriangleFilled(to, left, right, colour);
    }
    if (label) {
        ImVec2 at(to.x + 7.0f, to.y - 9.0f);
        list->AddText(ImVec2(at.x + 1.0f, at.y + 1.0f), shadow, label);
        list->AddText(at, colour, label);
    }
}

static bool pickIsValid(const Scene& scene, const Pick& pick) {
    return pick.object >= 0 && pick.object < objectCount(scene) &&
        pick.triangle >= 0 && pick.triangle < (int)objectMesh(scene, pick.object).triangles.size();
}

static bool pickFacesCamera(const Scene& scene, const Pick& pick) {
    const Mesh& mesh = objectMesh(scene, pick.object);
    const Triangle& t = mesh.triangles[pick.triangle];
    Vec3 centre = (mesh.vertices[t.a].position + mesh.vertices[t.b].position + mesh.vertices[t.c].position) * (1.0f / 3.0f);
    return dot(faceNormal(mesh, t), scene.camera.eye - centre) > 0.0f;
}

// Finds the front-most triangle of any part under a point of the image (-1..1 on both axes).
static bool pickAt(const Scene& scene, float ndcX, float ndcY, Pick& result) {
    int size = scene.renderSize;
    float px = (ndcX * 0.5f + 0.5f) * size, py = (ndcY * 0.5f + 0.5f) * size;
    bool found = false;
    float bestDepth = 0.0f;
    for (int i = 0; i < objectCount(scene); i++) {
        if (scene.sceneKind == SCENE_HOUSE && scene.houseObjects[i].unlit) continue;   // the sun and the bulb are not lit parts
        float weights[3], depth = 0.0f;
        int hit = findTriangleAt(objectMesh(scene, i), scene.camera, size, size, px, py, weights, &depth);
        if (hit < 0 || (found && depth >= bestDepth)) continue;
        found = true;
        bestDepth = depth;
        result.object = i;
        result.triangle = hit;
        result.weights[0] = weights[0]; result.weights[1] = weights[1]; result.weights[2] = weights[2];
    }
    return found;
}

// If nothing is chosen yet, picks whatever is under the given point of the image.
static void chooseDefaultPick(const Scene& scene, Pick& pick, float ndcX, float ndcY) {
    if (pickIsValid(scene, pick)) return;
    Pick found;
    if (pickAt(scene, ndcX, ndcY, found)) pick = found;
}

// A click on the scene chooses the triangle (and the point inside it) under the mouse.
static void choosePickWithMouse(const Scene& scene, const ViewRect& view, Pick& pick) {
    ImGuiIO& io = ImGui::GetIO();
    if (!ImGui::IsMouseClicked(0) || io.WantCaptureMouse) return;   // not a click, or the panel has the mouse
    float nx = (io.MousePos.x - view.left) / view.side * 2.0f - 1.0f;
    float ny = 1.0f - (io.MousePos.y - view.top) / view.side * 2.0f;
    if (nx < -1.0f || nx > 1.0f || ny < -1.0f || ny > 1.0f) return;
    Pick found;
    if (pickAt(scene, nx, ny, found)) pick = found;
}

// ---- Normals step ----
void drawNormalsOverlay(Scene& scene) {
    if (objectCount(scene) == 0) return;
    ViewRect view = computeViewRect();

    bool house = scene.sceneKind == SCENE_HOUSE;
    chooseDefaultPick(scene, scene.focus, house ? 0.10f : 0.30f, house ? 0.02f : 0.15f);
    choosePickWithMouse(scene, view, scene.focus);
    if (!pickIsValid(scene, scene.focus) || !pickFacesCamera(scene, scene.focus)) return;

    const Mesh& mesh = objectMesh(scene, scene.focus.object);
    const Triangle& t = mesh.triangles[scene.focus.triangle];
    const Vertex& v0 = mesh.vertices[t.a];
    const Vertex& v1 = mesh.vertices[t.b];
    const Vertex& v2 = mesh.vertices[t.c];
    ImDrawList* list = ImGui::GetBackgroundDrawList();
    const float arrowLength = clampf(scene.meshRadius * 0.33f, 0.4f, 1.2f);   // world units

    auto arrow = [&](Vec3 position, Vec3 normal, ImU32 colour, float thickness) {
        ImVec2 from, to;
        if (projectToWindow(scene.camera, view, position, from) &&
            projectToWindow(scene.camera, view, position + normal * arrowLength, to))
            drawArrow(list, from, to, colour, thickness);
        };

    // The focus triangle.
    ImVec2 q0, q1, q2;
    if (projectToWindow(scene.camera, view, v0.position, q0) && projectToWindow(scene.camera, view, v1.position, q1) &&
        projectToWindow(scene.camera, view, v2.position, q2)) {
        list->AddTriangleFilled(q0, q1, q2, IM_COL32(255, 255, 255, 45));
        list->AddTriangle(q0, q1, q2, COLOUR_OUTLINE, 1.5f);
    }

    if (scene.shadingMode == FLAT) {
        // Flat shading uses one normal for the whole triangle.
        Vec3 centre = (v0.position + v1.position + v2.position) * (1.0f / 3.0f);
        arrow(centre, faceNormal(mesh, t), COLOUR_N, 3.0f);
    }
    else {
        if (scene.shadingMode == PHONG) {
            // Phong: blended + normalized normals at points inside the triangle (weights in steps of 1/4).
            const int steps = 4;
            for (int i = 0; i <= steps; i++) {
                for (int j = 0; j <= steps - i; j++) {
                    int k = steps - i - j;
                    if (i == steps || j == steps || k == steps) continue;   // the corners: drawn below
                    float a = float(i) / steps, b = float(j) / steps, c = float(k) / steps;
                    Vec3 position = v0.position * a + v1.position * b + v2.position * c;
                    Vec3 normal = normalize(v0.normal * a + v1.normal * b + v2.normal * c);
                    arrow(position, normal, COLOUR_N, 2.0f);
                }
            }
        }
        // Gouraud and Phong both start from the three vertex normals.
        arrow(v0.position, v0.normal, COLOUR_VERTEX_NORMAL, 3.0f);
        arrow(v1.position, v1.normal, COLOUR_VERTEX_NORMAL, 3.0f);
        arrow(v2.position, v2.normal, COLOUR_VERTEX_NORMAL, 3.0f);
    }
}

// Legend and numbers for the focus triangle, shown in the panel during the normals step.
static void drawNormalsPanelInfo(const Scene& scene) {
    if (!pickIsValid(scene, scene.focus)) return;
    if (!pickFacesCamera(scene, scene.focus)) {
        ImGui::TextWrapped("The chosen triangle faces away from the camera. Click the shape to choose another.");
        return;
    }
    const Mesh& mesh = objectMesh(scene, scene.focus.object);
    const Triangle& t = mesh.triangles[scene.focus.triangle];
    Vec3 n0 = mesh.vertices[t.a].normal, n1 = mesh.vertices[t.b].normal, n2 = mesh.vertices[t.c].normal;
    if (scene.sceneKind == SCENE_HOUSE) ImGui::TextDisabled("Part: %s", scene.houseObjects[scene.focus.object].name);

    ImGui::TextColored(TEXT_YELLOW, "Yellow");
    ImGui::SameLine(); ImGui::TextUnformatted("= vertex normal (stored data)");
    ImGui::TextColored(TEXT_N, "Cyan");
    ImGui::SameLine();
    ImGui::TextUnformatted(scene.shadingMode == FLAT ? "= the face normal (one per triangle)"
        : scene.shadingMode == PHONG ? "= blended + normalized normal"
        : "(not used: Gouraud blends colours)");
    ImGui::Text("n0 = (%.2f, %.2f, %.2f)", n0.x, n0.y, n0.z);
    ImGui::Text("n1 = (%.2f, %.2f, %.2f)", n1.x, n1.y, n1.z);
    ImGui::Text("n2 = (%.2f, %.2f, %.2f)", n2.x, n2.y, n2.z);
    if (scene.shadingMode == PHONG) {
        Vec3 blended = (n0 + n1 + n2) * (1.0f / 3.0f);   // weights 1/3, 1/3, 1/3: the middle of the triangle
        Vec3 unit = normalize(blended);
        ImGui::Text("Middle of triangle (weights 1/3 each):");
        ImGui::Text("  blended   = (%.2f, %.2f, %.2f)", blended.x, blended.y, blended.z);
        ImGui::Text("  length    = %.4f  (before normalizing)", length(blended));
        ImGui::Text("  normalized= (%.2f, %.2f, %.2f), length 1", unit.x, unit.y, unit.z);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        if (scene.sceneKind == SCENE_SHAPE && scene.shape == SHAPE_SPHERE)
            ImGui::TextWrapped("On a coarse sphere (open Shape settings: Stacks 6, Slices 12) the length drops clearly below 1.");
        else if (scene.sceneKind == SCENE_SHAPE && scene.shape == SHAPE_VASE)
            ImGui::TextWrapped("On the curved body of a coarse vase (open Shape settings: Slices 6) the length drops clearly below 1.");
        else
            ImGui::TextWrapped("Every vertex of a flat face has the same normal, so the blended normals are all identical (length 1).");
        ImGui::PopStyleColor();
    }
    else if (scene.shadingMode == FLAT) {
        Vec3 fn = faceNormal(mesh, t);
        ImGui::Text("face normal = (%.2f, %.2f, %.2f)", fn.x, fn.y, fn.z);
    }
}

// ---- Diffuse and specular steps: the vectors of the lighting equation at one point ----
struct ProbePoint {
    Vec3 position;   // the point on the surface, blended from the triangle's corners with the screen weights
    Vec3 normal;     // the blended, normalized normal there (what Phong shading uses at this pixel)
};

static bool getProbePoint(const Scene& scene, ProbePoint& out) {
    if (!pickIsValid(scene, scene.probe)) return false;
    const Mesh& mesh = objectMesh(scene, scene.probe.object);
    const Triangle& t = mesh.triangles[scene.probe.triangle];
    const Vertex& v0 = mesh.vertices[t.a];
    const Vertex& v1 = mesh.vertices[t.b];
    const Vertex& v2 = mesh.vertices[t.c];
    float a = scene.probe.weights[0], b = scene.probe.weights[1], c = scene.probe.weights[2];
    out.position = v0.position * a + v1.position * b + v2.position * c;
    out.normal = normalize(v0.normal * a + v1.normal * b + v2.normal * c);
    return true;
}

void drawLightingOverlay(Scene& scene) {
    if (objectCount(scene) == 0) return;
    ViewRect view = computeViewRect();
    bool house = scene.sceneKind == SCENE_HOUSE;
    chooseDefaultPick(scene, scene.probe, house ? 0.10f : -0.12f, house ? 0.02f : 0.11f);   // single shape: near the default highlight
    choosePickWithMouse(scene, view, scene.probe);

    ProbePoint probe;
    if (!getProbePoint(scene, probe) || !pickFacesCamera(scene, scene.probe)) return;

    // The vectors of the lighting equation, exactly as lighting.cpp builds them (all unit length).
    Vec3 N = probe.normal;
    Vec3 L = normalize(scene.light.position - probe.position);
    Vec3 V = normalize(scene.camera.eye - probe.position);
    Vec3 R = N * (2.0f * dot(N, L)) - L;

    ImDrawList* list = ImGui::GetBackgroundDrawList();
    const float arrowLength = clampf(scene.meshRadius * 0.45f, 0.6f, 1.6f);   // world units
    auto arrow = [&](Vec3 direction, ImU32 colour, const char* label) {
        ImVec2 from, to;
        if (projectToWindow(scene.camera, view, probe.position, from) &&
            projectToWindow(scene.camera, view, probe.position + direction * arrowLength, to))
            drawArrow(list, from, to, colour, 3.0f, label);
        };
    if (scene.buildStep == BUILD_SPECULAR) {
        arrow(V, COLOUR_V, "V");
        arrow(R, COLOUR_R, "R");
    }
    arrow(L, COLOUR_L, "L");
    arrow(N, COLOUR_N, "N");
}

// What one term of the lighting equation comes to at the probe point in each shading mode.
// The numbers come from the real calculatePhongLighting, with every other term switched off.
struct TermByMode { float flat, gouraud, phong; };

static TermByMode termAtProbe(const Scene& scene, bool specularTerm) {
    Material m = objectMaterial(scene, scene.probe.object);
    m.ambient = 0.0f;
    m.baseColor = { 1.0f, 1.0f, 1.0f };
    m.specularColor = { 1.0f, 1.0f, 1.0f };
    if (specularTerm) m.diffuse = 0.0f; else m.specular = 0.0f;
    Light l = scene.light;
    l.color = { 1.0f, 1.0f, 1.0f };
    auto term = [&](Vec3 position, Vec3 normal) {
        return calculatePhongLighting(position, normal, scene.camera.eye, l, m).r;
        };

    const Mesh& mesh = objectMesh(scene, scene.probe.object);
    const Triangle& t = mesh.triangles[scene.probe.triangle];
    const Vertex& v0 = mesh.vertices[t.a];
    const Vertex& v1 = mesh.vertices[t.b];
    const Vertex& v2 = mesh.vertices[t.c];
    float a = scene.probe.weights[0], b = scene.probe.weights[1], c = scene.probe.weights[2];
    ProbePoint probe;
    getProbePoint(scene, probe);

    TermByMode result;
    Vec3 centroid = (v0.position + v1.position + v2.position) * (1.0f / 3.0f);
    result.flat = term(centroid, faceNormal(mesh, t));                       // once, for the whole triangle
    result.gouraud = a * term(v0.position, v0.normal) + b * term(v1.position, v1.normal)
        + c * term(v2.position, v2.normal);                               // lit at the corners, then blended
    result.phong = term(probe.position, probe.normal);                               // lit at this very pixel
    return result;
}

static void drawLightingPanelInfo(const Scene& scene, bool specularStep) {
    ProbePoint probe;
    if (!getProbePoint(scene, probe)) return;
    if (!pickFacesCamera(scene, scene.probe)) {
        ImGui::TextWrapped("The chosen point faces away from the camera. Click the shape to choose another.");
        return;
    }
    if (scene.sceneKind == SCENE_HOUSE) ImGui::TextDisabled("Part: %s", scene.houseObjects[scene.probe.object].name);
    Vec3 N = probe.normal;
    Vec3 L = normalize(scene.light.position - probe.position);
    Vec3 V = normalize(scene.camera.eye - probe.position);
    Vec3 R = N * (2.0f * dot(N, L)) - L;
    float nDotL = dot(N, L), rDotV = dot(R, V);
    auto angleDegrees = [](float cosine) { return std::acos(clampf(cosine, -1.0f, 1.0f)) / DEGREES_TO_RADIANS; };

    ImGui::TextDisabled("Probe point (click the shape to move it)");
    ImGui::TextColored(TEXT_N, "N");  ImGui::SameLine(); ImGui::Text("= (%.2f, %.2f, %.2f)  normal at this pixel", N.x, N.y, N.z);
    ImGui::TextColored(TEXT_L, "L");  ImGui::SameLine(); ImGui::Text("= (%.2f, %.2f, %.2f)  towards the light", L.x, L.y, L.z);
    if (specularStep) {
        ImGui::TextColored(TEXT_R, "R"); ImGui::SameLine(); ImGui::Text("= (%.2f, %.2f, %.2f)  L mirrored about N", R.x, R.y, R.z);
        ImGui::TextColored(TEXT_V, "V"); ImGui::SameLine(); ImGui::Text("= (%.2f, %.2f, %.2f)  towards the camera", V.x, V.y, V.z);
    }
    ImGui::Text("N.L = %.3f   (angle %.0f deg)", nDotL, angleDegrees(nDotL));
    if (specularStep) {
        if (nDotL <= 0.0f) {
            ImGui::TextWrapped("N.L <= 0: the light is behind the surface, so the specular term is skipped here.");
        }
        else {
            ImGui::Text("R.V = %.3f   (angle %.0f deg)", rDotV, angleDegrees(rDotV));
            float n = objectMaterial(scene, scene.probe.object).shininess;
            ImGui::Text("(R.V)^n = %.3f   with n = %.0f", std::pow(std::fmax(0.0f, rDotV), n), n);
        }
    }

    TermByMode term = termAtProbe(scene, specularStep);
    ImGui::Text(specularStep ? "Specular term ks*(R.V)^n at this pixel:" : "Diffuse term kd*N.L at this pixel:");
    ImGui::Text("%s Flat     %.3f", scene.shadingMode == FLAT ? ">" : " ", term.flat);
    ImGui::Text("%s Gouraud  %.3f", scene.shadingMode == GOURAUD ? ">" : " ", term.gouraud);
    ImGui::Text("%s Phong    %.3f", scene.shadingMode == PHONG ? ">" : " ", term.phong);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("Arrows show the vectors Phong uses at this pixel. Flat lights the triangle's centre once; "
        "Gouraud lights the 3 corners and blends the results.%s",
        specularStep ? " V points at the camera, so it can look very short." : "");
    ImGui::PopStyleColor();
}

void drawControlPanel(Scene& scene, float renderMilliseconds) {
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(PANEL_WIDTH, ImGui::GetIO().DisplaySize.y));
    ImGui::Begin("Controls", nullptr,
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar);
    ImGui::PushItemWidth(PANEL_WIDTH * 0.52f);   // leaves room for the labels on the right

    // --- Shading --------------------------------------------------------------------------
    ImGui::SeparatorText("Shading");
    int mode = scene.shadingMode;
    ImGui::RadioButton("Flat", &mode, FLAT);       ImGui::SameLine();
    ImGui::RadioButton("Gouraud", &mode, GOURAUD); ImGui::SameLine();
    ImGui::RadioButton("Phong", &mode, PHONG);
    scene.shadingMode = (ShadingMode)mode;
    ImGui::Checkbox("Parallel projection", &scene.camera.useParallelProjection);
    int kind = scene.sceneKind;
    ImGui::TextUnformatted("Scene:");
    ImGui::SameLine(); ImGui::RadioButton("Single shape", &kind, SCENE_SHAPE);
    ImGui::SameLine(); ImGui::RadioButton("House & yard", &kind, SCENE_HOUSE);
    ImGui::SetItemTooltip("Switching scenes moves the camera and the light to positions that suit the scene.");
    if (kind != scene.sceneKind) chooseScene(scene, kind);
    if (ImGui::Button("Walk around the house (Tab)")) scene.walkRequested = true;
    ImGui::SetItemTooltip("First-person walk-through with the panel hidden: WASD to move, mouse to look.\nTab or Esc brings the panel back.");

    if (scene.sceneKind == SCENE_SHAPE) {
        int shape = scene.shape;
        ImGui::TextUnformatted("Shape:");
        ImGui::SameLine(); ImGui::RadioButton("Sphere", &shape, SHAPE_SPHERE);
        ImGui::SameLine(); ImGui::RadioButton("Box", &shape, SHAPE_BOX);
        ImGui::SameLine(); ImGui::RadioButton("Plane", &shape, SHAPE_PLANE);
        ImGui::SameLine(); ImGui::RadioButton("Vase", &shape, SHAPE_VASE);
        if (shape != scene.shape) { scene.shape = shape; scene.meshDirty = true; }
    }

    // --- Step-by-step build-up --------------------------------------------------------------
    ImGui::SeparatorText("Step-by-step build-up");
    ImGui::Checkbox("Build-up mode", &scene.buildUp);
    ImGui::SetItemTooltip("Shows the picture one step at a time: bare shape, normals, ambient, diffuse, colour, specular.\n"
        "Page Down / N = next step, Page Up / B = previous step.");
    if (scene.buildUp) {
        const StepText& text = STEP_TEXT[scene.buildStep];
        ImGui::Text("Step %d of %d: %s", scene.buildStep, BUILD_STEP_COUNT - 1, text.name);

        ImGui::BeginDisabled(scene.buildStep <= 0);
        if (ImGui::Button("< Back")) scene.buildStep--;
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(scene.buildStep >= BUILD_STEP_COUNT - 1);
        if (ImGui::Button("Next >")) scene.buildStep++;
        ImGui::EndDisabled();

        ImGui::TextWrapped("%s", text.equation);
        ImGui::TextDisabled("%s", "What to notice:");
        ImGui::TextWrapped("%s", text.note);
        if (scene.buildStep == BUILD_NORMALS) drawNormalsPanelInfo(scene);
        if (scene.buildStep == BUILD_DIFFUSE) drawLightingPanelInfo(scene, false);
        if (scene.buildStep == BUILD_SPECULAR) drawLightingPanelInfo(scene, true);
    }

    // --- Material properties --------------------------------------------------------------
    // Each control is one property of the lighting equation. Hover a label for what it does.
    ImGui::SeparatorText("Material properties");
    Material& material = activeMaterial(scene);
    if (scene.sceneKind == SCENE_HOUSE && !scene.houseObjects.empty()) {
        // Each part of the house has its own material; pick the one the sliders below should edit.
        if (ImGui::BeginCombo("Part", scene.houseObjects[scene.selectedPart].name)) {
            for (int i = 0; i < (int)scene.houseObjects.size(); i++)
                if (ImGui::Selectable(scene.houseObjects[i].name, i == scene.selectedPart)) scene.selectedPart = i;
            ImGui::EndCombo();
        }
    }
    if (!scene.buildUp) ImGui::TextDisabled("I = ka.La + kd.Ld.(N.L) + ks.Ls.(R.V)^n");

    ImGui::SliderFloat("Ambient (ka)", &material.ambient, 0.0f, 1.0f);
    ImGui::SetItemTooltip("Constant light that reaches every point, even those facing away from the light.\n"
        "Raises the dark side; no shape or highlight.");
    ImGui::SliderFloat("Diffuse (kd)", &material.diffuse, 0.0f, 1.0f);
    ImGui::SetItemTooltip("Scatters light in all directions. Brightest where the surface faces the light (N.L = 1),\n"
        "fading to nothing at 90 degrees. Gives the shape its 3D form.");
    ImGui::SliderFloat("Specular (ks)", &material.specular, 0.0f, 1.0f);
    ImGui::SetItemTooltip("Strength of the mirror-like highlight. 0 = no highlight (chalk), high = shiny.");
    ImGui::SliderFloat("Shininess (n)", &material.shininess, 1.0f, 512.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
    ImGui::SetItemTooltip("Exponent on (R.V). Low = wide, soft highlight (rough surface).\n"
        "High = small, sharp highlight (polished surface). Does not change its brightness.");
    ImGui::ColorEdit3("Surface colour", &material.baseColor.r);
    ImGui::SetItemTooltip("Colour of the object itself. Multiplies the ambient and diffuse terms.");
    ImGui::ColorEdit3("Highlight colour", &material.specularColor.r);
    ImGui::SetItemTooltip("Colour of the specular highlight. White for plastic; the same as the surface colour for metals.");

    if (ImGui::Button("Highlight = surface colour")) material.specularColor = material.baseColor;
    ImGui::SameLine();
    if (ImGui::Button("Reset material")) {
        if (scene.sceneKind == SCENE_HOUSE && !scene.houseObjects.empty())
            material = scene.houseObjects[scene.selectedPart].defaultMaterial;
        else
            material = defaultMaterial();
        scene.showAmbient = START_SHOW_AMBIENT;
        scene.showDiffuse = START_SHOW_DIFFUSE;
        scene.showSpecular = START_SHOW_SPECULAR;
    }
    if (!scene.buildUp && material.ambient + material.diffuse + material.specular > 1.0f)
        ImGui::TextDisabled("ka + kd + ks > 1: bright areas clip to white");

    // The step-by-step build-up decides which terms are shown, so these switches only apply in free mode.
    ImGui::BeginDisabled(scene.buildUp);
    ImGui::TextUnformatted("Show terms:");
    ImGui::SameLine(); ImGui::Checkbox("Ambient", &scene.showAmbient);
    ImGui::SameLine(); ImGui::Checkbox("Diffuse", &scene.showDiffuse);
    ImGui::SameLine(); ImGui::Checkbox("Specular", &scene.showSpecular);
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Untick terms to see what each one contributes on its own (free mode only).");

    // --- Light ----------------------------------------------------------------------------
    ImGui::SeparatorText("Light");
    ImGui::SliderFloat("Light x", &scene.light.position.x, -20.0f, 20.0f);
    ImGui::SliderFloat("Light y", &scene.light.position.y, -20.0f, 20.0f);
    ImGui::SliderFloat("Light z", &scene.light.position.z, -20.0f, 20.0f);
    ImGui::ColorEdit3("Light colour", &scene.light.color.x);

    // --- Sphere / camera / performance (collapsed to save space) ------------------------------
    if (scene.sceneKind == SCENE_SHAPE && ImGui::CollapsingHeader("Shape settings")) {
        if (scene.shape == SHAPE_SPHERE) {
            if (ImGui::SliderFloat("Radius", &scene.sphereRadius, 0.5f, 3.5f)) scene.meshDirty = true;
            if (ImGui::SliderInt("Stacks", &scene.stacks, 2, 64)) scene.meshDirty = true;
            if (ImGui::SliderInt("Slices", &scene.slices, 3, 128)) scene.meshDirty = true;
        }
        else if (scene.shape == SHAPE_BOX) {
            if (ImGui::SliderFloat("Width (x)", &scene.boxWidth, 0.5f, 4.0f)) scene.meshDirty = true;
            if (ImGui::SliderFloat("Depth (y)", &scene.boxDepth, 0.5f, 4.0f)) scene.meshDirty = true;
            if (ImGui::SliderFloat("Height (z)", &scene.boxHeight, 0.5f, 4.0f)) scene.meshDirty = true;
            if (ImGui::SliderInt("Cells x", &scene.boxSegX, 1, 32)) scene.meshDirty = true;
            if (ImGui::SliderInt("Cells y", &scene.boxSegY, 1, 32)) scene.meshDirty = true;
            if (ImGui::SliderInt("Cells z", &scene.boxSegZ, 1, 32)) scene.meshDirty = true;
            ImGui::SetItemTooltip("Cells per face along each axis. Each cell is 2 triangles; 1 = the coarsest possible box.");
        }
        else if (scene.shape == SHAPE_PLANE) {
            if (ImGui::SliderFloat("Width (x)", &scene.planeWidth, 1.0f, 8.0f)) scene.meshDirty = true;
            if (ImGui::SliderFloat("Depth (y)", &scene.planeDepth, 1.0f, 8.0f)) scene.meshDirty = true;
            if (ImGui::SliderInt("Cells x", &scene.planeSegX, 1, 64)) scene.meshDirty = true;
            if (ImGui::SliderInt("Cells y", &scene.planeSegY, 1, 64)) scene.meshDirty = true;
            ImGui::SetItemTooltip("Cells along each side. Each cell is 2 triangles; 1 = the whole plane is just 2 triangles.");
        }
        else {
            if (ImGui::SliderFloat("Height", &scene.vaseHeight, 1.0f, 7.0f)) scene.meshDirty = true;
            if (ImGui::SliderFloat("Width", &scene.vaseWidth, 0.5f, 1.6f)) scene.meshDirty = true;
            ImGui::SetItemTooltip("1 = the proportions of the vase in the house.");
            if (ImGui::SliderInt("Slices", &scene.vaseSlices, 3, 128)) scene.meshDirty = true;
            ImGui::SetItemTooltip("Steps around the vase. Few slices make flat facets, which Gouraud and Phong smooth in different ways.");
        }
        ImGui::Text("%d vertices, %d triangles", (int)scene.mesh.vertices.size(), (int)scene.mesh.triangles.size());
    }
    if (ImGui::CollapsingHeader("Camera")) {
        ImGui::SliderFloat("Phi", &scene.camera.phiDegrees, -180.0f, 180.0f, "%.0f deg");
        ImGui::SliderFloat("Theta", &scene.camera.thetaDegrees, -Camera::MAX_THETA_DEGREES, Camera::MAX_THETA_DEGREES, "%.0f deg");
        ImGui::SliderFloat("Distance", &scene.camera.distance, 4.0f, 40.0f);
        ImGui::SliderFloat("Zoom (D)", &scene.camera.projectionPlaneDistance, 0.4f, 40.0f, "%.2f", ImGuiSliderFlags_Logarithmic);
    }
    if (ImGui::CollapsingHeader("Render resolution")) {
        int size = scene.renderSize;
        if (ImGui::RadioButton("300", size == 300)) size = 300;
        ImGui::SameLine();
        if (ImGui::RadioButton("450", size == 450)) size = 450;
        ImGui::SameLine();
        if (ImGui::RadioButton("600", size == 600)) size = 600;
        ImGui::SameLine();
        ImGui::TextUnformatted("pixels");
        if (size != scene.renderSize) { scene.renderSize = size; scene.renderSizeChanged = true; }
    }

    // --- Render time / reset / help -------------------------------------------------------
    ImGui::Separator();
    ImGui::Text("Software render: %.2f ms", renderMilliseconds);
    if (ImGui::Button("Reset everything")) {
        Scene fresh;
        scene = fresh;
        scene.meshDirty = true;
        scene.renderSizeChanged = true;
    }
    if (ImGui::CollapsingHeader("Keyboard shortcuts")) {
        ImGui::TextWrapped("1/2/3 shading mode   [ ] shininess\nJ L / I K / U O move light x / y / z\n"
            "Arrows turn camera   W/S move camera\nMouse wheel zoom   P projection   Esc quit\n"
            "Build-up: Page Down / N next, Page Up / B back");
    }
    ImGui::PopItemWidth();
    ImGui::End();
}