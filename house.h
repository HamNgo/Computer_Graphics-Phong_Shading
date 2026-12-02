// house.h : the "house and yard" scene, built from the shape generators.
#pragma once
#include <vector>
#include "object.h"

// A yard with a path, and a hollow house you can walk into: walls with a doorway and two windows, a floor, a ceiling,
// a gable roof, a chimney, and some furniture. Z is up; the front of the house (doorway and windows) faces -y.
// Every part has its own material. The house is 8 x 6 and its walls are 0.2 thick.
std::vector<SceneObject> makeHouseScene();

// The two lights of the scene. We only have one light per frame, so the walk-through uses the lamp while the player
// is inside the house and the sun while outside (there are no shadows to keep the sun out of the rooms).
const Vec3 HOUSE_SUN_POSITION = { 14.0f, -16.0f, 20.0f };
const Vec3 HOUSE_LAMP_POSITION = { 0.0f, 0.0f, 2.7f };
const Vec3 HOUSE_LAMP_COLOUR = { 1.0f, 0.95f, 0.85f };