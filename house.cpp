#include "house.h"

// The material values below are hand-picked approximations, not measured data.
static SceneObject makePart(const char* name, Mesh mesh, Vec3 position, ColorRGB colour,
    float ambient, float diffuse, float specular, float shininess) {
    translateMesh(mesh, position);
    Material material = { ambient, diffuse, specular, shininess, colour, { 1.0f, 1.0f, 1.0f } };
    return { name, mesh, material, material };
}

static int cellsFor(float length) {   // about one cell per metre, at least one
    int cells = int(std::ceil(length));
    return cells < 1 ? 1 : cells;
}

// A box given by its two opposite corners (x0..x1, y0..y1, z0..z1).
static SceneObject boxPart(const char* name, float x0, float x1, float y0, float y1, float z0, float z1,
    ColorRGB colour, float ambient, float diffuse, float specular, float shininess) {
    Mesh mesh = makeBox(x1 - x0, y1 - y0, z1 - z0, cellsFor(x1 - x0), cellsFor(y1 - y0), cellsFor(z1 - z0));
    return makePart(name, mesh, { (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, (z0 + z1) * 0.5f }, colour, ambient, diffuse, specular, shininess);
}

std::vector<SceneObject> makeHouseScene() {
    std::vector<SceneObject> parts;

    const ColorRGB wallColour = { 0.86f, 0.80f, 0.65f };
    const ColorRGB glass = { 0.60f, 0.80f, 0.95f };
    const ColorRGB roofColour = { 0.55f, 0.20f, 0.15f };

    // ---- Outside ----
    parts.push_back(makePart("Yard (grass)", makePlane(60.0f, 60.0f, 20, 20), { 0, 0, 0 }, { 0.25f, 0.55f, 0.20f }, 0.15f, 0.80f, 0.05f, 4.0f));
    parts.back().drawLast = true;   // everything else is above or in front of the ground
    // The path is as wide as the doorway and as high as the floor (0.05), and runs up to the threshold.
    parts.push_back(boxPart("Path", -0.7f, 0.7f, -11.0f, -3.0f, 0.0f, 0.05f, { 0.62f, 0.60f, 0.56f }, 0.15f, 0.80f, 0.10f, 8.0f));

    // ---- Floor, threshold and ceiling ----
    // The floor and the ceiling reach 0.1 into the walls (so their edges are hidden inside the wall instead of lying in
    // the same plane as the wall's inner face). The threshold fills the doorway between the path and the floor.
    parts.push_back(boxPart("Threshold", -0.7f, 0.7f, -3.0f, -2.9f, 0.0f, 0.05f, { 0.60f, 0.42f, 0.25f }, 0.15f, 0.80f, 0.20f, 16.0f));
    parts.push_back(boxPart("Floor", -3.9f, 3.9f, -2.9f, 2.9f, 0.0f, 0.05f, { 0.60f, 0.42f, 0.25f }, 0.15f, 0.80f, 0.20f, 16.0f));
    parts.push_back(boxPart("Ceiling", -3.9f, 3.9f, -2.9f, 2.9f, 3.0f, 3.19f, { 0.92f, 0.92f, 0.90f }, 0.15f, 0.80f, 0.05f, 4.0f));

    // ---- Walls (0.2 thick, 3.2 high). The front wall has a doorway (x -0.7..0.7, up to z 2.2) and two window openings
    //      (x 1.7..3.1 and -3.1..-1.7, z 1.1..2.5); it is built from the pieces between the openings. ----
    const float wm = 0.15f, wd = 0.80f, ws = 0.10f, wn = 8.0f;   // wall material: ka, kd, ks, n
    const float fy0 = -3.0f, fy1 = -2.8f;                         // the front wall's y range
    parts.push_back(boxPart("Wall front (left end)", -4.0f, -3.1f, fy0, fy1, 0.0f, 3.2f, wallColour, wm, wd, ws, wn));
    parts.push_back(boxPart("Wall front (below left window)", -3.1f, -1.7f, fy0, fy1, 0.0f, 1.1f, wallColour, wm, wd, ws, wn));
    parts.push_back(boxPart("Wall front (above left window)", -3.1f, -1.7f, fy0, fy1, 2.5f, 3.2f, wallColour, wm, wd, ws, wn));
    parts.push_back(boxPart("Wall front (left of door)", -1.7f, -0.7f, fy0, fy1, 0.0f, 3.2f, wallColour, wm, wd, ws, wn));
    parts.push_back(boxPart("Wall front (above door)", -0.7f, 0.7f, fy0, fy1, 2.2f, 3.2f, wallColour, wm, wd, ws, wn));
    parts.push_back(boxPart("Wall front (right of door)", 0.7f, 1.7f, fy0, fy1, 0.0f, 3.2f, wallColour, wm, wd, ws, wn));
    parts.push_back(boxPart("Wall front (below right window)", 1.7f, 3.1f, fy0, fy1, 0.0f, 1.1f, wallColour, wm, wd, ws, wn));
    parts.push_back(boxPart("Wall front (above right window)", 1.7f, 3.1f, fy0, fy1, 2.5f, 3.2f, wallColour, wm, wd, ws, wn));
    parts.push_back(boxPart("Wall front (right end)", 3.1f, 4.0f, fy0, fy1, 0.0f, 3.2f, wallColour, wm, wd, ws, wn));
    parts.push_back(boxPart("Wall back", -4.0f, 4.0f, 2.8f, 3.0f, 0.0f, 3.2f, wallColour, wm, wd, ws, wn));
    parts.push_back(boxPart("Wall left", -4.0f, -3.8f, -2.8f, 2.8f, 0.0f, 3.2f, wallColour, wm, wd, ws, wn));
    parts.push_back(boxPart("Wall right", 3.8f, 4.0f, -2.8f, 2.8f, 0.0f, 3.2f, wallColour, wm, wd, ws, wn));

    // ---- Windows: panes of glass in the openings ----
    parts.push_back(boxPart("Window (left)", -3.1f, -1.7f, -2.94f, -2.86f, 1.1f, 2.5f, glass, 0.15f, 0.50f, 0.80f, 128.0f));
    parts.push_back(boxPart("Window (right)", 1.7f, 3.1f, -2.94f, -2.86f, 1.1f, 2.5f, glass, 0.15f, 0.50f, 0.80f, 128.0f));
    parts[parts.size() - 2].alpha = 0.3f;   // see-through: 30% glass, 70% of what is behind it
    parts[parts.size() - 1].alpha = 0.3f;

    // ---- Roof: a closed slab 0.08 thick (outer sides, underside, eave edges and end caps all connect) ----
    parts.push_back(makePart("Roof", makeGableRoof(8.0f, 6.8f, 2.0f, 0.08f, 4, 2), { 0, 0, 3.2f }, roofColour, 0.15f, 0.75f, 0.25f, 16.0f));
    // The triangular wall under the roof at each end of the house. It starts at the roof's underside (z 3.12), and
    // stands 0.01 inside the roof's end caps so it does not lie in their plane.
    Mesh gable = makeGableWall(6.8f, 2.0f);
    parts.push_back(makePart("Gable wall (right)", gable, { 3.99f, 0, 3.12f }, wallColour, wm, wd, ws, wn));
    parts.push_back(makePart("Gable wall (left)", flippedCopy(gable), { -3.99f, 0, 3.12f }, wallColour, wm, wd, ws, wn));
    // Wall plates: close the gap between the top of the front and back walls and the sloping roof above them.
    // They stop 0.02 short of the gable ends so they do not lie in the same plane as the end triangles.
    parts.push_back(boxPart("Wall plate (front)", -3.98f, 3.98f, -3.0f, -2.8f, 3.2f, 3.36f, wallColour, wm, wd, ws, wn));
    parts.push_back(boxPart("Wall plate (back)", -3.98f, 3.98f, 2.8f, 3.0f, 3.2f, 3.36f, wallColour, wm, wd, ws, wn));
    parts.push_back(boxPart("Chimney", 1.95f, 2.85f, 0.55f, 1.45f, 3.8f, 6.0f, { 0.60f, 0.30f, 0.25f }, 0.15f, 0.80f, 0.05f, 4.0f));

    // ---- Furniture ----
    parts.push_back(boxPart("Rug", -1.2f, 1.2f, -0.8f, 0.8f, 0.05f, 0.07f, { 0.25f, 0.30f, 0.55f }, 0.15f, 0.80f, 0.0f, 1.0f));
    const ColorRGB wood = { 0.50f, 0.33f, 0.18f };
    parts.push_back(boxPart("Table top", -3.0f, -1.4f, 0.8f, 1.7f, 0.72f, 0.78f, wood, 0.15f, 0.75f, 0.30f, 32.0f));
    parts.push_back(boxPart("Table leg 1", -2.95f, -2.87f, 0.85f, 0.93f, 0.05f, 0.72f, wood, 0.15f, 0.75f, 0.30f, 32.0f));
    parts.push_back(boxPart("Table leg 2", -1.53f, -1.45f, 0.85f, 0.93f, 0.05f, 0.72f, wood, 0.15f, 0.75f, 0.30f, 32.0f));
    parts.push_back(boxPart("Table leg 3", -2.95f, -2.87f, 1.57f, 1.65f, 0.05f, 0.72f, wood, 0.15f, 0.75f, 0.30f, 32.0f));
    parts.push_back(boxPart("Table leg 4", -1.53f, -1.45f, 1.57f, 1.65f, 0.05f, 0.72f, wood, 0.15f, 0.75f, 0.30f, 32.0f));
    parts.push_back(boxPart("Sofa seat", 1.4f, 3.4f, 1.6f, 2.5f, 0.05f, 0.5f, { 0.35f, 0.45f, 0.35f }, 0.15f, 0.80f, 0.05f, 4.0f));
    parts.push_back(boxPart("Sofa back", 1.4f, 3.4f, 2.5f, 2.75f, 0.05f, 1.0f, { 0.35f, 0.45f, 0.35f }, 0.15f, 0.80f, 0.05f, 4.0f));
    parts.push_back(boxPart("Cabinet", -3.7f, -3.2f, -1.2f, 0.0f, 0.05f, 1.6f, { 0.45f, 0.30f, 0.20f }, 0.15f, 0.75f, 0.25f, 24.0f));

    // ---- The lamp's bulb. The model has no emitted light, so it is shown with ambient light only (flat white). ----
    parts.push_back(makePart("Lamp bulb", makeSphere(0.15f, 8, 16), HOUSE_LAMP_POSITION, { 1.0f, 1.0f, 0.9f }, 1.0f, 0.0f, 0.0f, 1.0f));
    parts.back().unlit = true;

    // ---- A glazed vase on the table, for the specular highlight: a smooth curved surface with a high specular
    //      coefficient and a high shininess. It is turned from an outline (radius, height); a repeated point makes a
    //      sharp edge, so the foot, the rim and the top are crisp while the body is smooth. ----
    std::vector<ProfilePoint> vaseOutline = {
        { 0.00f, 0.00f }, { 0.09f, 0.00f },                                  // the bottom
        { 0.09f, 0.00f }, { 0.105f, 0.02f }, { 0.15f, 0.12f }, { 0.185f, 0.26f }, { 0.19f, 0.31f },   // foot and belly
        { 0.17f, 0.40f }, { 0.11f, 0.50f }, { 0.06f, 0.58f }, { 0.05f, 0.64f }, { 0.055f, 0.70f },   // shoulder and neck
        { 0.08f, 0.74f }, { 0.08f, 0.74f }, { 0.075f, 0.76f }, { 0.075f, 0.76f }, { 0.00f, 0.76f }   // lip and top
    };
    parts.push_back(makePart("Vase", makeLathe(vaseOutline, 28), { -2.2f, 1.25f, 0.78f }, { 0.15f, 0.25f, 0.65f }, 0.15f, 0.60f, 0.90f, 60.0f));

    // ---- The fake sun: a flat bright disc at the position of the sun light (it follows the light when the light is
    //      moved in the panel). It is not lit: it only marks where the light comes from. ----
    parts.push_back(makePart("Sun (fake)", makeSphere(1.6f, 8, 16), { 0, 0, 0 }, { 1.0f, 0.95f, 0.60f }, 1.0f, 0.0f, 0.0f, 1.0f));
    parts.back().unlit = true;
    parts.back().followsSun = true;
    return parts;
}