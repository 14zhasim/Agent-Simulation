#pragma once

#include <cmath>
#include <iostream>
#include <random>

#include "Grid.hpp"

/**
 * @brief Project-wide alias for the random number generator type. Keeping
 * this centralised means downstream code (Grid, Animal, Simulation) can spell
 * `Rng&` consistently without committing to a concrete type at every call
 * site. brief p.20.
 */
using Rng = std::mt19937;

/**
 * @brief Identifies an animal's species. Used for same-species mate search
 * and cross-species predator detection. brief p.8.
 */
enum struct Species { Rabbit, Fox };

namespace utils {
/**
 * @brief Calculate the dot product between two 2D vectors
 *
 * @param x: 2D vector as a pair of ints
 * @param y: 2D vector as a pair of ints
 * @return float
 */
float dotProduct(std::pair<int, int> x, std::pair<int, int> y);

/**
 * @brief Calculate the angle between two 2D vectors
 *
 * @param x: 2D vector as a pair of ints
 * @param y: 2D vector as a pair of ints
 * @return float
 */
float angleCalc(std::pair<int, int> x, std::pair<int, int> y);

/**
 * @brief Calculate the magnitude of a 2D vector
 *
 * @param x: 2D vector as a pair of ints
 * @return float
 */
float magnitude(std::pair<int, int> x);

/**
 * @brief Helper function to print a colour and symbol coded output
 * to cout based on the land type.
 *
 * @param landType
 */
void printLandTile(LandType landType);
};  // namespace utils
