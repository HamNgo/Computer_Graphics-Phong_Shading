#include "shading.h"

void renderMesh(const Mesh& mesh, const Camera& camera, ShadingMode mode,
    const Light& light, const Material& material, Framebuffer& fb) {

    // Project every vertex once.
    std::vector<ScreenPoint> projected(mesh.vertices.size());
    for (size_t i = 0; i < mesh.vertices.size(); i++)
        projected[i] = camera.project(mesh.vertices[i].position);

    // Gouraud lights the vertices up front (once per vertex, not once per triangle corner).
    std::vector<ColorRGB> vertexColors;
    if (mode == GOURAUD) {
        vertexColors.resize(mesh.vertices.size());
        for (size_t i = 0; i < mesh.vertices.size(); i++)
            vertexColors[i] = calculatePhongLighting(mesh.vertices[i].position, mesh.vertices[i].normal,
                camera.eye, light, material);
    }

    for (const Triangle& t : mesh.triangles) {
        const ScreenPoint& s0 = projected[t.a];
        const ScreenPoint& s1 = projected[t.b];
        const ScreenPoint& s2 = projected[t.c];
        if (!s0.visible || !s1.visible || !s2.visible) continue;   // (no clipping yet)

        RasterPoint r0 = toPixels(fb, s0.x, s0.y, s0.z);
        RasterPoint r1 = toPixels(fb, s1.x, s1.y, s1.z);
        RasterPoint r2 = toPixels(fb, s2.x, s2.y, s2.z);

        const Vertex& v0 = mesh.vertices[t.a];
        const Vertex& v1 = mesh.vertices[t.b];
        const Vertex& v2 = mesh.vertices[t.c];

        if (mode == FLAT) {
            // One lighting evaluation for the whole triangle: face normal, at the centroid.
            Vec3 centroid = (v0.position + v1.position + v2.position) * (1.0f / 3.0f);
            ColorRGB flatColor = calculatePhongLighting(centroid, faceNormal(mesh, t), camera.eye, light, material);
            drawTriangle(fb, r0, r1, r2, [&](float, float, float) { return flatColor; });
        }
        else if (mode == GOURAUD) {
            // Lighting was done at the vertices; blend the three resulting colours.
            ColorRGB c0 = vertexColors[t.a], c1 = vertexColors[t.b], c2 = vertexColors[t.c];
            drawTriangle(fb, r0, r1, r2, [&](float a, float b, float c) {
                return ColorRGB{ a * c0.r + b * c1.r + c * c2.r,
                              a * c0.g + b * c1.g + c * c2.g,
                              a * c0.b + b * c1.b + c * c2.b };
                });
        }
        else {
            // PHONG: blend the normals (and the position), then light every pixel.
            drawTriangle(fb, r0, r1, r2, [&](float a, float b, float c) {
                Vec3 normal = normalize(v0.normal * a + v1.normal * b + v2.normal * c);   // interpolate, then normalize
                Vec3 position = v0.position * a + v1.position * b + v2.position * c;
                return calculatePhongLighting(position, normal, camera.eye, light, material);
                });
        }
    }
}

// ---------------------------------------------------------------------------
// Build-up views
// ---------------------------------------------------------------------------
// Projects the mesh and calls action(triangle, r0, r1, r2) for every triangle that is in front of the eye.
template <typename Action>
static void forEachVisibleTriangle(const Mesh& mesh, const Camera& camera, Framebuffer& fb, Action action) {
    std::vector<ScreenPoint> projected(mesh.vertices.size());
    for (size_t i = 0; i < mesh.vertices.size(); i++)
        projected[i] = camera.project(mesh.vertices[i].position);

    for (const Triangle& t : mesh.triangles) {
        const ScreenPoint& s0 = projected[t.a];
        const ScreenPoint& s1 = projected[t.b];
        const ScreenPoint& s2 = projected[t.c];
        if (!s0.visible || !s1.visible || !s2.visible) continue;
        action(t, toPixels(fb, s0.x, s0.y, s0.z), toPixels(fb, s1.x, s1.y, s1.z), toPixels(fb, s2.x, s2.y, s2.z));
    }
}

void renderSolid(const Mesh& mesh, const Camera& camera, ColorRGB fill, Framebuffer& fb) {
    forEachVisibleTriangle(mesh, camera, fb, [&](const Triangle&, RasterPoint r0, RasterPoint r1, RasterPoint r2) {
        drawTriangle(fb, r0, r1, r2, [&](float, float, float) { return fill; });
        });
}

int findTriangleAt(const Mesh& mesh, const Camera& camera, int width, int height, float px, float py,
    float* weightsOut, float* depthOut) {
    std::vector<ScreenPoint> projected(mesh.vertices.size());
    for (size_t i = 0; i < mesh.vertices.size(); i++)
        projected[i] = camera.project(mesh.vertices[i].position);

    int best = -1;
    float bestDepth = 0.0f;
    float bestWeights[3] = { 0.0f, 0.0f, 0.0f };
    for (size_t i = 0; i < mesh.triangles.size(); i++) {
        const Triangle& t = mesh.triangles[i];
        const ScreenPoint& s0 = projected[t.a];
        const ScreenPoint& s1 = projected[t.b];
        const ScreenPoint& s2 = projected[t.c];
        if (!s0.visible || !s1.visible || !s2.visible) continue;

        RasterPoint p0 = { (s0.x * 0.5f + 0.5f) * width, (s0.y * 0.5f + 0.5f) * height, s0.z };
        RasterPoint p1 = { (s1.x * 0.5f + 0.5f) * width, (s1.y * 0.5f + 0.5f) * height, s1.z };
        RasterPoint p2 = { (s2.x * 0.5f + 0.5f) * width, (s2.y * 0.5f + 0.5f) * height, s2.z };
        float area = edgeFunction(p0.x, p0.y, p1.x, p1.y, p2.x, p2.y);
        if (area == 0.0f) continue;

        // The same barycentric test drawTriangle uses.
        float alpha = edgeFunction(p1.x, p1.y, p2.x, p2.y, px, py) / area;
        float beta = edgeFunction(p2.x, p2.y, p0.x, p0.y, px, py) / area;
        float gamma = edgeFunction(p0.x, p0.y, p1.x, p1.y, px, py) / area;
        if (alpha < 0.0f || beta < 0.0f || gamma < 0.0f) continue;

        float depth = alpha * p0.z + beta * p1.z + gamma * p2.z;
        if (best < 0 || depth < bestDepth) {
            best = int(i);
            bestDepth = depth;
            bestWeights[0] = alpha; bestWeights[1] = beta; bestWeights[2] = gamma;
        }
    }
    if (best >= 0 && weightsOut) { weightsOut[0] = bestWeights[0]; weightsOut[1] = bestWeights[1]; weightsOut[2] = bestWeights[2]; }
    if (best >= 0 && depthOut) *depthOut = bestDepth;
    return best;
}