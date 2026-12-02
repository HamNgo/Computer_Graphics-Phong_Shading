#include "clip.h"

static float depthOf(const Camera& camera, Vec3 p) { return dot(camera.forward, p - camera.eye); }

bool meshNeedsClipping(const Mesh& mesh, const Camera& camera) {
    for (const Triangle& t : mesh.triangles) {
        if (depthOf(camera, mesh.vertices[t.a].position) < CLIP_DEPTH ||
            depthOf(camera, mesh.vertices[t.b].position) < CLIP_DEPTH ||
            depthOf(camera, mesh.vertices[t.c].position) < CLIP_DEPTH) return true;
    }
    return false;
}

Mesh clipToNearPlane(const Mesh& mesh, const Camera& camera) {
    Mesh result;
    result.vertices = mesh.vertices;   // keep every original vertex so the original indices stay valid

    for (const Triangle& t : mesh.triangles) {
        int corner[3] = { t.a, t.b, t.c };
        float depth[3];
        int inFront = 0;
        for (int i = 0; i < 3; i++) {
            depth[i] = depthOf(camera, mesh.vertices[corner[i]].position);
            if (depth[i] >= CLIP_DEPTH) inFront++;
        }
        if (inFront == 3) { result.triangles.push_back(t); continue; }   // entirely in front: unchanged
        if (inFront == 0) continue;                                      // entirely behind: dropped

        // The triangle crosses the plane. Walk around its edges and keep what is in front (one plane of the
        // Sutherland-Hodgman polygon clip). The polygon that comes out has 3 or 4 corners and the same winding.
        int polygon[4];
        int count = 0;
        for (int i = 0; i < 3; i++) {
            int j = (i + 1) % 3;
            bool iIn = depth[i] >= CLIP_DEPTH, jIn = depth[j] >= CLIP_DEPTH;
            if (iIn) polygon[count++] = corner[i];
            if (iIn != jIn) {
                // The edge crosses the plane: add a new vertex there (position and normal interpolated).
                const Vertex& a = mesh.vertices[corner[i]];
                const Vertex& b = mesh.vertices[corner[j]];
                float s = (CLIP_DEPTH - depth[i]) / (depth[j] - depth[i]);
                Vertex cut;
                cut.position = a.position + (b.position - a.position) * s;
                cut.normal = normalize(a.normal + (b.normal - a.normal) * s);
                result.vertices.push_back(cut);
                polygon[count++] = int(result.vertices.size()) - 1;
            }
        }
        result.triangles.push_back({ polygon[0], polygon[1], polygon[2] });
        if (count == 4) result.triangles.push_back({ polygon[0], polygon[2], polygon[3] });
    }
    return result;
}