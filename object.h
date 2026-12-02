// object.h : one part of a scene (a mesh with its own material).
#pragma once
#include "mesh.h"
#include "lighting.h"

struct SceneObject {
    const char* name;
    Mesh mesh;
    Material material;          // what the panel edits
    Material defaultMaterial;   // what "Reset material" returns to
    bool unlit = false;         // drawn as a flat colour (its base colour), not lit: the fake sun and the lamp bulb
    bool followsSun = false;    // moved to the position of the sun light every frame
    float alpha = 1.0f;         // below 1: see-through (drawn after the solid parts and blended over them)
    bool drawLast = false;      // drawn after the other parts (the ground): a speed-up only, see renderParts in main.cpp
};