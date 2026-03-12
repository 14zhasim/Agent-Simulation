#include <iostream>
#include <cmath>

#include "Grid.hpp"

namespace utils
{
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
};
