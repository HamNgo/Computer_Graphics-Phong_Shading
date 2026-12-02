// walk.h : the player in the walk-through mode: movement and collision.
#pragma once
#include <vector>
#include "object.h"

struct Player {
    float x = 0.0f, y = -12.0f;      // position on the ground (metres, roughly)
    float yawDegrees = 90.0f;        // looking along +y, towards the house
    float pitchDegrees = 0.0f;
};

const float PLAYER_EYE_HEIGHT = 1.7f;
const float PLAYER_RADIUS = 0.3f;
const float WORLD_LIMIT = 27.0f;     // the player cannot walk beyond |x| or |y| = WORLD_LIMIT

// Axis-aligned box (the bounding box of one part of the scene).
struct Aabb { float minX, minY, minZ, maxX, maxY, maxZ; };

// The boxes the player cannot walk through: parts that reach into the height range of the body
// (walls, furniture), but not the ground, the floor, rugs, the ceiling or the roof.
std::vector<Aabb> collectObstacles(const std::vector<SceneObject>& parts);

// Moves the player by (dx, dy) and pushes the player out of anything it overlaps, so it slides along walls.
void movePlayer(Player& player, float dx, float dy, const std::vector<Aabb>& obstacles);

// True if the point is inside the house (its inner floor area).
bool isInsideHouse(float x, float y);