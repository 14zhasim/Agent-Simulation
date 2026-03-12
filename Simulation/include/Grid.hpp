#pragma once

#include <iostream>
#include <algorithm>
#include <iomanip>
#include <stdexcept>
#include <random>

typedef std::pair<int, int> coords;

enum struct LandType
{
  Ground,
  Water,
  Bush,
  Food
}; // end enum struct LandType

class Grid
{

public:
  Grid(size_t x, size_t y);

  // Utility methods
  /**
   * @brief Return the land type at a given coordinate
   *
   * @param location The location to check
   * @returns LandType of the given tile
   */
  LandType getLandTypeAt(coords location);

  /**
   * @brief Set the land type of a given location
   *
   * @param location Location to place land tile
   * @param landType LandType of tile to place
   */
  void setLandTypeAt(coords location, LandType landType);

  /**
   * Print the current state of the grid
   */
  void printGrid();

  /**
   * @brief Get the number of rabbits occupying a given tile
   *
   * @param location
   * @return int
   */
  int getTotalRabbitsAt(coords location);

  /**
   * @brief Get the number of foxes occupying a given tile
   *
   * @param location
   * @return int
   */
  int getTotalFoxesAt(coords location);

  /**
   * @brief Place a number of a desired tile randomly on the board
   *
   * @param nTiles The number of tiles to be placed
   * @param tileType The type of the tile to place
   * @param rand_gen Random number generator
   *
   * @throws out_of_range error if asking for more tiles than remaining Ground
   */
  void placeNTiles(size_t nTiles, LandType landType, std::mt19937 &rand_gen);

  /**
   * @brief Return a random Ground tile from LandTiles
   *
   * @param rand_gen Random number generator object
   *
   * @throws runtime_error if there are no Ground tiles
   */
  coords getRandomGroundTile(std::mt19937 &rand_gen);

  // Movement methods

  /**
   * Return the next viable point to move to
   *
   * @param start Location of the animal before the movement
   * @param end Target location for the animal - does not need to be adjacent.
   * @param forbiddenTypes A vector of LandTypes that the animal cannot traverse
   * @param moveTowards True if the animal should move towards the target location,
   *                    false if it should move away. True by defaul
   * @returns A coords of the best next move.
   */
  coords plotNextMove(coords start, coords end, std::vector<LandType> forbiddenTypes, bool moveTowards = true);

  /**
   * Get the legal moves from a current position, given a set of forbidden land types
   *
   * @param location Location of the adjacent tiles checks
   * @param forbiddenTypes A vector of the LandTypes that should not be included in the output
   * @returns A vector of the allowed moves from the location
   */
  std::vector<coords> getLegalMoves(coords location, std::vector<LandType> forbiddenTypes);

private:
  // Grid parameters
  size_t size_x, size_y;

  // Defines the grid as a vector of tiles
  std::vector<LandType> landTiles;

  // Defines cardinal directions of movement
  std::vector<coords> moveVector;

  /**
   * @brief Determines whether a tile on the grid can be walked on given a
   * location and a list of forbidden tile types.
   *
   * @param location: location of the proposed tile
   * @param forbiddenTypes: list of tile types not allowed to be accessed
   * @return true if the tile's land type is not in the forbidden types,
   * @return false otherwise
   */
  bool isLegalLocation(coords location, std::vector<LandType> forbiddenTypes);

  /**
   * Check that a given location is in bounds
   *
   * @param location Location to check
   * @returns True if in bounds, false if out of bounds
   */
  bool isInBounds(coords location);

  /**
   * @brief Convert a coords into an index for dereferencing locations
   *
   * @param location Location of type coords
   * @returns int index that the location corresponds to
   *
   * @throws out_of_range if location is out of bounds
   */
  int coordToIndex(coords location);

}; // end class Grid
