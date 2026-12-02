#include "walk.h"
#include "vec3.h"

std::vector<Aabb> collectObstacles(const std::vector<SceneObject>& parts) {
    std::vector<Aabb> result;
    for (const SceneObject& part : parts) {
        if (part.mesh.vertices.empty() || part.unlit) continue;
        Aabb box = { 1e9f, 1e9f, 1e9f, -1e9f, -1e9f, -1e9f };
        for (const Vertex& v : part.mesh.vertices) {
            box.minX = std::fmin(box.minX, v.position.x); box.maxX = std::fmax(box.maxX, v.position.x);
            box.minY = std::fmin(box.minY, v.position.y); box.maxY = std::fmax(box.maxY, v.position.y);
            box.minZ = std::fmin(box.minZ, v.position.z); box.maxZ = std::fmax(box.maxZ, v.position.z);
        }
        // Blocks the player if it reaches above knee height and starts below head height.
        if (box.maxZ > 0.35f && box.minZ < PLAYER_EYE_HEIGHT + 0.1f) result.push_back(box);
    }
    return result;
}

// If the player's circle overlaps the box (seen from above), push the player out of it.
static void pushOut(float& x, float& y, const Aabb& box) {
    float closestX = clampf(x, box.minX, box.maxX);
    float closestY = clampf(y, box.minY, box.maxY);
    float dx = x - closestX, dy = y - closestY;
    float distanceSquared = dx * dx + dy * dy;
    if (distanceSquared >= PLAYER_RADIUS * PLAYER_RADIUS) return;

    if (distanceSquared > 1e-10f) {
        // The centre is outside the box: move away from the closest point of the box.
        float distance = std::sqrt(distanceSquared);
        x = closestX + dx / distance * PLAYER_RADIUS;
        y = closestY + dy / distance * PLAYER_RADIUS;
    }
    else {
        // The centre is inside the box: leave through the nearest side.
        float toLeft = x - box.minX, toRight = box.maxX - x, toBottom = y - box.minY, toTop = box.maxY - y;
        float smallest = std::fmin(std::fmin(toLeft, toRight), std::fmin(toBottom, toTop));
        if (smallest == toLeft) x = box.minX - PLAYER_RADIUS;
        else if (smallest == toRight) x = box.maxX + PLAYER_RADIUS;
        else if (smallest == toBottom) y = box.minY - PLAYER_RADIUS;
        else y = box.maxY + PLAYER_RADIUS;
    }
}

void movePlayer(Player& player, float dx, float dy, const std::vector<Aabb>& obstacles) {
    // Small steps, so a fast player cannot jump over a thin wall.
    const float maxStep = 0.1f;
    float distance = std::sqrt(dx * dx + dy * dy);
    int steps = distance > maxStep ? int(distance / maxStep) + 1 : 1;
    for (int s = 0; s < steps; s++) {
        player.x += dx / steps;
        player.y += dy / steps;
        for (int pass = 0; pass < 3; pass++)            // a few passes: corners can involve two boxes at once
            for (const Aabb& box : obstacles) pushOut(player.x, player.y, box);
        player.x = clampf(player.x, -WORLD_LIMIT, WORLD_LIMIT);
        player.y = clampf(player.y, -WORLD_LIMIT, WORLD_LIMIT);
    }
}

bool isInsideHouse(float x, float y) {
    return x > -3.8f && x < 3.8f && y > -2.8f && y < 2.8f;
}