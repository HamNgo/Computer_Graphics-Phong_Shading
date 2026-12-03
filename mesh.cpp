#include "mesh.h"

Mesh makeSphere(float radius, int stacks, int slices) {
    Mesh mesh;

    // Rows 0..stacks from the top pole (z = +radius) to the bottom pole.
    // Each row has `slices` vertices; the last one connects back to the first, so there is no seam.
    // The two pole rows collapse to a point (all their vertices share one position).
    for (int row = 0; row <= stacks; row++) {
        float polar = 3.14159265f * row / stacks;
        for (int column = 0; column < slices; column++) {
            float azimuth = 2.0f * 3.14159265f * column / slices;
            Vec3 unit = { std::sin(polar) * std::cos(azimuth),
                          std::sin(polar) * std::sin(azimuth),
                          std::cos(polar) };
            mesh.vertices.push_back({ unit * radius, unit });
        }
    }

    auto index = [&](int row, int column) { return row * slices + (column % slices); };

    for (int row = 0; row < stacks; row++) {
        for (int column = 0; column < slices; column++) {
            int a = index(row, column), d = index(row, column + 1);
            int b = index(row + 1, column), c = index(row + 1, column + 1);
            // Skip the triangle that would be degenerate at a pole.
            if (row != 0)          mesh.triangles.push_back({ a, b, d });
            if (row != stacks - 1) mesh.triangles.push_back({ d, b, c });
        }
    }
    return mesh;
}

Vec3 faceNormal(const Mesh& mesh, const Triangle& t) {
    Vec3 p0 = mesh.vertices[t.a].position;
    Vec3 p1 = mesh.vertices[t.b].position;
    Vec3 p2 = mesh.vertices[t.c].position;
    return normalize(cross(p1 - p0, p2 - p0));
}

void computeSmoothNormals(Mesh& mesh) {
    std::vector<Vec3> sums(mesh.vertices.size(), Vec3{ 0, 0, 0 });
    for (const Triangle& t : mesh.triangles) {
        Vec3 p0 = mesh.vertices[t.a].position;
        Vec3 p1 = mesh.vertices[t.b].position;
        Vec3 p2 = mesh.vertices[t.c].position;
        // The cross product's length is proportional to the triangle's area,
        // so adding it unnormalised gives area-weighted averaging for free.
        Vec3 weighted = cross(p1 - p0, p2 - p0);
        sums[t.a] = sums[t.a] + weighted;
        sums[t.b] = sums[t.b] + weighted;
        sums[t.c] = sums[t.c] + weighted;
    }
    for (size_t i = 0; i < mesh.vertices.size(); i++)
        mesh.vertices[i].normal = normalize(sums[i]);
}

// Adds one rectangular face as a grid of segU x segV cells.
// The face spans origin + s*u + t*v for s, t in 0..1. u x v must point along `normal` (outward), which
// makes (a, b, d) and (b, c, d) counter-clockwise seen from outside.
static void addGridFace(Mesh& mesh, Vec3 origin, Vec3 u, Vec3 v, Vec3 normal, int segU, int segV) {
    int firstVertex = int(mesh.vertices.size());
    for (int j = 0; j <= segV; j++)
        for (int i = 0; i <= segU; i++) {
            Vec3 position = origin + u * (float(i) / segU) + v * (float(j) / segV);
            mesh.vertices.push_back({ position, normal });
        }
    auto index = [&](int i, int j) { return firstVertex + j * (segU + 1) + i; };
    for (int j = 0; j < segV; j++)
        for (int i = 0; i < segU; i++) {
            int a = index(i, j), b = index(i + 1, j), c = index(i + 1, j + 1), d = index(i, j + 1);
            mesh.triangles.push_back({ a, b, d });
            mesh.triangles.push_back({ b, c, d });
        }
}

Mesh makeBox(float width, float depth, float height, int segX, int segY, int segZ) {
    Mesh mesh;
    float hx = width * 0.5f, hy = depth * 0.5f, hz = height * 0.5f;
    //                origin               u (along i)            v (along j)           outward normal       cells
    addGridFace(mesh, { -hx, -hy,  hz }, { 2 * hx, 0, 0 }, { 0, 2 * hy, 0 }, { 0, 0, 1 }, segX, segY);   // top    (+z)
    addGridFace(mesh, { -hx,  hy, -hz }, { 2 * hx, 0, 0 }, { 0, -2 * hy, 0 }, { 0, 0, -1 }, segX, segY);   // bottom (-z)
    addGridFace(mesh, { hx, -hy, -hz }, { 0, 2 * hy, 0 }, { 0, 0, 2 * hz }, { 1, 0, 0 }, segY, segZ);   // right  (+x)
    addGridFace(mesh, { -hx,  hy, -hz }, { 0, -2 * hy, 0 }, { 0, 0, 2 * hz }, { -1, 0, 0 }, segY, segZ);   // left   (-x)
    addGridFace(mesh, { hx,  hy, -hz }, { -2 * hx, 0, 0 }, { 0, 0, 2 * hz }, { 0, 1, 0 }, segX, segZ);   // back   (+y)
    addGridFace(mesh, { -hx, -hy, -hz }, { 2 * hx, 0, 0 }, { 0, 0, 2 * hz }, { 0, -1, 0 }, segX, segZ);   // front  (-y)
    return mesh;
}

Mesh makePlane(float width, float depth, int segX, int segY) {
    Mesh mesh;
    addGridFace(mesh, { -width * 0.5f, -depth * 0.5f, 0.0f }, { width, 0, 0 }, { 0, depth, 0 }, { 0, 0, 1 }, segX, segY);
    return mesh;
}

float boundingRadius(const Mesh& mesh) {
    float largest = 0.0f;
    for (const Vertex& v : mesh.vertices) largest = std::fmax(largest, length(v.position));
    return largest;
}

// Adds one triangle with its own three vertices, all given the same normal.
static void addTriangle(Mesh& mesh, Vec3 p0, Vec3 p1, Vec3 p2, Vec3 normal) {
    int first = int(mesh.vertices.size());
    mesh.vertices.push_back({ p0, normal });
    mesh.vertices.push_back({ p1, normal });
    mesh.vertices.push_back({ p2, normal });
    mesh.triangles.push_back({ first, first + 1, first + 2 });
}

Mesh makeGableRoof(float length, float width, float height, float thickness, int segLength, int segSlope) {
    Mesh mesh;
    float hl = length * 0.5f, hw = width * 0.5f, H = height, t = thickness;
    // Outer sides (normals pointing up and out).
    addGridFace(mesh, { -hl, -hw, 0 }, { length, 0, 0 }, { 0, hw, H }, normalize({ 0.0f, -H, hw }), segLength, segSlope);
    addGridFace(mesh, { hl,  hw, 0 }, { -length, 0, 0 }, { 0, -hw, H }, normalize({ 0.0f, H, hw }), segLength, segSlope);
    // Underside (normals pointing down and in): the two directions are swapped so that u x v points the other way.
    addGridFace(mesh, { -hl, -hw, -t }, { 0, hw, H }, { length, 0, 0 }, normalize({ 0.0f, H, -hw }), segSlope, segLength);
    addGridFace(mesh, { hl,  hw, -t }, { 0, -hw, H }, { -length, 0, 0 }, normalize({ 0.0f, -H, -hw }), segSlope, segLength);
    // The thin edge along each eave.
    addGridFace(mesh, { -hl, -hw, -t }, { length, 0, 0 }, { 0, 0, t }, { 0, -1, 0 }, segLength, 1);
    addGridFace(mesh, { hl,  hw, -t }, { -length, 0, 0 }, { 0, 0, t }, { 0, 1, 0 }, segLength, 1);
    // The end caps: the thickness of each slope seen from the end of the house.
    addGridFace(mesh, { hl, -hw, -t }, { 0, hw, H }, { 0, 0, t }, { 1, 0, 0 }, segSlope, 1);
    addGridFace(mesh, { hl,  0,  H - t }, { 0, hw, -H }, { 0, 0, t }, { 1, 0, 0 }, segSlope, 1);
    addGridFace(mesh, { -hl, -hw, -t }, { 0, 0, t }, { 0, hw, H }, { -1, 0, 0 }, 1, segSlope);
    addGridFace(mesh, { -hl,  0,  H - t }, { 0, 0, t }, { 0, hw, -H }, { -1, 0, 0 }, 1, segSlope);
    return mesh;
}

Mesh makeGableWall(float width, float height) {
    Mesh mesh;
    addTriangle(mesh, { 0, -width * 0.5f, 0 }, { 0, width * 0.5f, 0 }, { 0, 0, height }, { 1, 0, 0 });
    return mesh;
}

Mesh makeLathe(const std::vector<ProfilePoint>& profile, int slices) {
    Mesh mesh;
    int count = int(profile.size());
    if (count < 2 || slices < 3) return mesh;

    // The outward normal of each segment of the outline (in the radius-height plane): (dHeight, -dRadius).
    std::vector<float> segmentNormalRadius(count - 1, 0.0f), segmentNormalHeight(count - 1, 0.0f);
    std::vector<bool> segmentValid(count - 1, false);
    for (int i = 0; i + 1 < count; i++) {
        float dr = profile[i + 1].radius - profile[i].radius, dh = profile[i + 1].height - profile[i].height;
        float len = std::sqrt(dr * dr + dh * dh);
        if (len > 1e-9f) { segmentNormalRadius[i] = dh / len; segmentNormalHeight[i] = -dr / len; segmentValid[i] = true; }
    }

    // One ring of vertices per outline point. A point shared by two segments gets the average of their normals;
    // a point repeated twice (zero-length segment between the copies) is a sharp edge: each copy keeps its own side.
    for (int i = 0; i < count; i++) {
        bool hasBefore = i > 0 && segmentValid[i - 1], hasAfter = i + 1 < count && segmentValid[i];
        float nr = 1.0f, nh = 0.0f;
        if (hasBefore && hasAfter) { nr = segmentNormalRadius[i - 1] + segmentNormalRadius[i]; nh = segmentNormalHeight[i - 1] + segmentNormalHeight[i]; }
        else if (hasBefore) { nr = segmentNormalRadius[i - 1]; nh = segmentNormalHeight[i - 1]; }
        else if (hasAfter) { nr = segmentNormalRadius[i];     nh = segmentNormalHeight[i]; }
        float nlen = std::sqrt(nr * nr + nh * nh);
        if (nlen > 1e-9f) { nr /= nlen; nh /= nlen; }
        for (int j = 0; j < slices; j++) {
            float angle = 2.0f * 3.14159265f * j / slices;
            float c = std::cos(angle), s = std::sin(angle);
            mesh.vertices.push_back({ { profile[i].radius * c, profile[i].radius * s, profile[i].height }, { nr * c, nr * s, nh } });
        }
    }

    // Quads between neighbouring rings, counter-clockwise seen from outside; empty triangles (on the axis) are skipped.
    auto index = [&](int ring, int slice) { return ring * slices + (slice % slices); };
    auto addIfNotEmpty = [&](int a, int b, int c) {
        Vec3 p0 = mesh.vertices[a].position, p1 = mesh.vertices[b].position, p2 = mesh.vertices[c].position;
        if (length(cross(p1 - p0, p2 - p0)) > 1e-9f) mesh.triangles.push_back({ a, b, c });
        };
    for (int i = 0; i + 1 < count; i++)
        for (int j = 0; j < slices; j++) {
            int a = index(i, j), d = index(i, j + 1), b = index(i + 1, j), c = index(i + 1, j + 1);
            addIfNotEmpty(a, d, b);
            addIfNotEmpty(d, c, b);
        }
    return mesh;
}

void translateMesh(Mesh& mesh, Vec3 offset) {
    for (Vertex& v : mesh.vertices) v.position = v.position + offset;
}

Mesh flippedCopy(const Mesh& mesh) {
    Mesh result = mesh;
    for (Vertex& v : result.vertices) v.normal = v.normal * -1.0f;
    for (Triangle& t : result.triangles) { int swap = t.b; t.b = t.c; t.c = swap; }
    return result;
}

Vec3 boundingBoxCentre(const Mesh& mesh) {
    if (mesh.vertices.empty()) return { 0, 0, 0 };
    Vec3 low = mesh.vertices[0].position, high = low;
    for (const Vertex& v : mesh.vertices) {
        low = { std::fmin(low.x, v.position.x), std::fmin(low.y, v.position.y), std::fmin(low.z, v.position.z) };
        high = { std::fmax(high.x, v.position.x), std::fmax(high.y, v.position.y), std::fmax(high.z, v.position.z) };
    }
    return (low + high) * 0.5f;
}

Mesh makeVase(float height, float widthScale, int slices) {
    // The outline of the vase (radius, height) for a vase 0.76 tall, listed from the bottom to the top. A point that is
    // listed twice makes a sharp edge: the bottom disc, the rim and the top disc.
    static const ProfilePoint outline[] = {
        { 0.00f, 0.00f }, { 0.09f, 0.00f },                                                         // the bottom
        { 0.09f, 0.00f }, { 0.105f, 0.02f }, { 0.15f, 0.12f }, { 0.185f, 0.26f }, { 0.19f, 0.31f }, // foot and belly
        { 0.17f, 0.40f }, { 0.11f, 0.50f }, { 0.06f, 0.58f }, { 0.05f, 0.64f }, { 0.055f, 0.70f },  // shoulder and neck
        { 0.08f, 0.74f }, { 0.08f, 0.74f }, { 0.075f, 0.76f }, { 0.075f, 0.76f }, { 0.00f, 0.76f }  // lip and top
    };
    const float outlineHeight = 0.76f;
    float scale = height / outlineHeight;
    std::vector<ProfilePoint> profile;
    for (const ProfilePoint& p : outline) profile.push_back({ p.radius * scale * widthScale, p.height * scale });
    return makeLathe(profile, slices);
}