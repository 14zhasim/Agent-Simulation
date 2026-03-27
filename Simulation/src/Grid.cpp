#include "Grid.hpp"
#include "utils.hpp"

/**
 * Grid constructor
 *
 * @param size_x,size_y x and y dimenstions of the Gris
 */
Grid::Grid(size_t size_x, size_t size_y) : size_x(size_x), size_y(size_y)
{

  // Initialise land tiles
  for (unsigned int i = 0; i < size_x * size_y; i++)
  {
    landTiles.push_back(LandType::Ground);
  }

  // Define other member variables
  moveVector = {coords(-1, 0), coords(1, 0), coords(0, -1), coords(0, 1)};
};

void Grid::placeNTiles(size_t nTiles, LandType tileType, std::mt19937 &rand_gen)
{
  // Check there are enough Ground tiles to overwrite
  if (std::count(landTiles.begin(), landTiles.end(), LandType::Ground) < nTiles)
    throw std::out_of_range("Requesting more tiles than are available on the map");

  for (size_t i = 0; i < nTiles; i++)
  {
    setLandTypeAt(getRandomGroundTile(rand_gen), tileType);
  }
};

coords Grid::getRandomGroundTile(std::mt19937 &rand_gen)
{
  if (std::count(landTiles.begin(), landTiles.end(), LandType::Ground) == 0)
    throw std::runtime_error("No ground tiles to return!");
  std::uniform_int_distribution<int> x_coord(0, size_x-1);
  std::uniform_int_distribution<int> y_coord(0, size_y-1);

  coords tile;
  do
  {
    tile.first = x_coord(rand_gen);
    tile.second = y_coord(rand_gen);
  } while (getLandTypeAt(tile) != LandType::Ground);

  return tile;
};

int Grid::getTotalRabbitsAt(coords location)
{
  // To be filled in
  return 0;
}

int Grid::getTotalFoxesAt(coords location)
{
  // To be filled in
  return 0;
}

int Grid::coordToIndex(coords location)
{
  if (!isInBounds(location))
    throw std::out_of_range("Location outside of bounds cannot be converted to index");
  return location.first + size_x * location.second;
};

LandType Grid::getLandTypeAt(coords location)
{
  return landTiles[coordToIndex(location)];
};

/**
 * @brief Set the land type of a given location
 *
 * @param location Location to place land tile
 * @param landType LandType of tile to place
 */
void Grid::setLandTypeAt(coords location, LandType landType)
{
  landTiles[coordToIndex(location)] = landType;
};

coords Grid::plotNextMove(coords start, coords end, std::vector<LandType> forbiddenTypes, bool moveTowards)
{
  // Return the next viable point to move to, given a starting and ending co-ordrinate and any forbidden tile types.
  if (start == end)
    return start;
  std::vector<coords> legalMoves = getLegalMoves(start, forbiddenTypes);
  // If there are no legal moves, don't move
  if (legalMoves.size() == 0)
    return start;

  // Calculate the vector of ideal movement to the target
  coords idealVector = coords(end.first - start.first, end.second - start.second);

  // Set up return value and value criterion
  coords bestDirection;
  float minimumAngle = 100.;
  if (!moveTowards)
    minimumAngle = 0.;

  // Iterate over our legal moves and find the closest to the ideal
  for (auto &move : legalMoves)
  {
    // Calculate the movement vector, and check the angle against the ideal
    coords candidateDirection(move.first - start.first, move.second - start.second);
    float angle = utils::angleCalc(idealVector, candidateDirection);
    if (angle < minimumAngle == moveTowards)
    {
      minimumAngle = angle;
      bestDirection = move;
    }
  }

  return bestDirection;

}; // end plotNextMove

std::vector<coords> Grid::getLegalMoves(coords location, std::vector<LandType> forbiddenTypes)
{
  // Return a vector of legal moves from a given position, given a set of forbidden land types
  std::vector<coords> legalMoves;
  for (auto &move : moveVector)
  {
    coords locationCandidate = coords(location.first + move.first, location.second + move.second);
    if (isLegalLocation(locationCandidate, forbiddenTypes))
      legalMoves.push_back(locationCandidate);
  }
  return legalMoves;
}; // end getLegalMoves

bool Grid::isLegalLocation(coords location, std::vector<LandType> forbiddenTypes)
{
  return (isInBounds(location) && std::find(forbiddenTypes.begin(), forbiddenTypes.end(), getLandTypeAt(location)) == forbiddenTypes.end());

}; // end isLegalLocation

bool Grid::isInBounds(coords location)
{
  return (location.first >= 0 && location.first < size_x && location.second >= 0 && location.second < size_y);
}; // end isInBounds

void Grid::printGrid()
{
  for (int j = 0; j < size_y; j++)
  {
    // print the number of animals in each cell
    std::cout << std::setfill(' ');
    for (int i = 0; i < size_x; i++)
    {
      int nRabbits = getTotalRabbitsAt(coords(i, j));
      if (nRabbits)
        std::cout << "\033[97m" << std::setw(2) << nRabbits;
      else
        std::cout << "  ";
      int nFoxes = getTotalFoxesAt(coords(i, j));
      if (nFoxes)
        std::cout << "\033[91m" << std::setw(2) << nFoxes;
      else
        std::cout << "  ";
    }
    std::cout << std::setfill(' ') << "\033[0m" << "\n";
    // Now print the corresponding land tiles in the next row
    for (int i = 0; i < size_x; i++)
    {
      utils::printLandTile(getLandTypeAt(coords(i, j)));
    }
    std::cout << "\n";
  }
  std::cout << std::endl; // Flush output at end

}; // end printGrid
