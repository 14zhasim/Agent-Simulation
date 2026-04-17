#include "Grid.hpp"

#include <algorithm>
#include <unordered_map>

#include "Animal.hpp"  // a->species() in getTotalRabbitsAt needs the full Animal type;
#include "utils.hpp"

/**
 * Grid constructor
 *
 * @param size_x,size_y x and y dimenstions of the Gris
 */
Grid::Grid(size_t size_x, size_t size_y, int regrow_delay)
    : size_x(size_x), size_y(size_y), regrow_delay_(regrow_delay) {
    cells.resize(size_x * size_y, {LandType::Ground, -1});
    moveVector = {{coords(-1, 0), coords(1, 0), coords(0, -1), coords(0, 1)}};
};

void Grid::placeNTiles(size_t nTiles, LandType landType, std::mt19937& rand_gen) {
    // Check there are enough Ground tiles to overwrite
    if (static_cast<size_t>(std::count_if(cells.begin(), cells.end(), [](const Cell& c) {
            return c.type == LandType::Ground;
        })) < nTiles) {
        throw std::out_of_range("Requesting more tiles than are available on the map");
    }

    for (size_t i = 0; i < nTiles; i++) {
        setLandTypeAt(getRandomGroundTile(rand_gen), landType);
    }
};

coords Grid::getRandomValidTile(const std::vector<LandType>& blocked, std::mt19937& rand_gen) {
    // Collect every non-blocked cell index and pick one uniformly. A
    // single linear scan each call avoids keeping a per-species
    // running list in sync with setLandTypeAt.
    std::vector<coords> valid;
    valid.reserve(cells.size());
    for (std::size_t i = 0; i < cells.size(); ++i) {
        if (std::find(blocked.begin(), blocked.end(), cells[i].type) == blocked.end()) {
            valid.emplace_back(static_cast<int>(i % size_x), static_cast<int>(i / size_x));
        }
    }
    if (valid.empty()) {
        throw std::runtime_error("No valid tiles for this species' blocked list");
    }
    std::uniform_int_distribution<std::size_t> pick(0, valid.size() - 1);
    return valid[pick(rand_gen)];
}

coords Grid::getRandomGroundTile(std::mt19937& rand_gen) {
    if (std::none_of(cells.begin(), cells.end(),
                     [](const Cell& c) { return c.type == LandType::Ground; })) {
        throw std::runtime_error("No ground tiles to return!");
    }
    // size_x/size_y are size_t (unsigned) but uniform_int_distribution needs int
    // (signed). static_cast makes the narrowing conversion explicit; otherwise,
    // the compiler silently converts and clang-tidy flags undefined behaviour if
    // the value ever exceeds INT_MAX.
    std::uniform_int_distribution<int> x_coord(0, static_cast<int>(size_x - 1));
    std::uniform_int_distribution<int> y_coord(0, static_cast<int>(size_y - 1));

    coords tile;
    do {
        tile.first = x_coord(rand_gen);
        tile.second = y_coord(rand_gen);
    } while (getLandTypeAt(tile) != LandType::Ground);

    return tile;
};

void Grid::placeWater(size_t num_tiles, std::mt19937& rand_gen) {
    if (num_tiles == 0) {
        return;
    }

    coords seed = getRandomGroundTile(rand_gen);
    setLandTypeAt(seed, LandType::Water);
    size_t placed = 1;

    // Track which cells have been added to the frontier to avoid duplicates
    std::vector<bool> in_frontier(size_x * size_y, false);

    // Frontier of Ground neighbours adjacent to the pond
    std::vector<coords> frontier;
    auto add_ground_neighbours = [&](coords tile) {
        std::array<coords, 4> neighbours = {
            coords(tile.first - 1, tile.second), coords(tile.first + 1, tile.second),
            coords(tile.first, tile.second - 1), coords(tile.first, tile.second + 1)};
        for (const auto& n : neighbours) {
            if (!isInBounds(n)) {
                continue;
            }
            size_t idx = coordToIndex(n);
            if (cells[idx].type == LandType::Ground && !in_frontier[idx]) {
                frontier.push_back(n);
                in_frontier[idx] = true;
            }
        }
    };

    add_ground_neighbours(seed);

    while (placed < num_tiles && !frontier.empty()) {
        // Pick a random frontier tile (unbiased selection)
        std::uniform_int_distribution<size_t> dist(0, frontier.size() - 1);
        size_t pick = dist(rand_gen);

        coords chosen = frontier[pick];
        // Swap-and-pop for O(1) removal
        frontier[pick] = frontier.back();
        frontier.pop_back();

        setLandTypeAt(chosen, LandType::Water);
        ++placed;
        add_ground_neighbours(chosen);
    }
}

int Grid::getTotalRabbitsAt(coords location) const {
    // Brief p.16: per-cell rabbit count for printGrid. Walk the cell's
    // weak_ptr<Animal> view, lock each entry (skipping expired ones,
    // which are dead animals whose shared_ptr Simulation has already
    // erased), and count Rabbits.
    int count = 0;
    for (const auto& w : cells[coordToIndex(location)].occupants_) {
        if (auto a = w.lock(); a && a->species() == Species::Rabbit) {
            ++count;
        }
    }
    return count;
}

int Grid::count_animals_at(coords pos, const Animal* target) const {
    int count = 0;
    for (const auto& w : cells[coordToIndex(pos)].occupants_) {
        if (auto a = w.lock(); a && a.get() == target) {
            ++count;
        }
    }
    return count;
}

int Grid::getTotalFoxesAt(coords location) const {
    // Mirrors getTotalRabbitsAt. Per brief p.16 these counters are the
    // print-step accessors. Dead-filtering is intentionally absent because
    // Dead animals are already removed from Simulation::animals_ by
    // the end-of-tick sweep, so their weak_ptrs are expired by the
    // time printGrid next fires.
    int count = 0;
    for (const auto& w : cells[coordToIndex(location)].occupants_) {
        if (auto a = w.lock(); a && a->species() == Species::Fox) {
            ++count;
        }
    }
    return count;
}

int Grid::getNumRabbits() const {
    int total = 0;
    for (std::size_t i = 0; i < cells.size(); ++i) {
        total +=
            getTotalRabbitsAt(coords(static_cast<int>(i % size_x), static_cast<int>(i / size_x)));
    }
    return total;
}

int Grid::getNumFoxes() const {
    int total = 0;
    for (std::size_t i = 0; i < cells.size(); ++i) {
        total +=
            getTotalFoxesAt(coords(static_cast<int>(i % size_x), static_cast<int>(i / size_x)));
    }
    return total;
}

size_t Grid::coordToIndex(coords location) const {
    if (!isInBounds(location)) {
        throw std::out_of_range("Location outside of bounds cannot be converted to index");
    }
    return static_cast<size_t>(location.first) + size_x * static_cast<size_t>(location.second);
};

LandType Grid::getLandTypeAt(coords location) const { return cells[coordToIndex(location)].type; };

/**
 * @brief Set the land type of a given location
 *
 * @param location Location to place land tile
 * @param landType LandType of tile to place
 */
void Grid::setLandTypeAt(coords location, LandType landType) {
    size_t idx = coordToIndex(location);
    LandType old_type = cells[idx].type;

    // Maintain grass counter; ensures  counter is always correct when landTypes of each
    // cell change without needing separate tracking of grass count.
    if (old_type == LandType::Grass && landType != LandType::Grass) {
        available_grass_--;
    }
    if (landType == LandType::Grass && old_type != LandType::Grass) {
        available_grass_++;
    }

    cells[idx].type = landType;
    cells[idx].regrowth_timer = -1;  // reset timer on any type change
};

void Grid::mark_grass_eaten(coords location) {
    if (getLandTypeAt(location) != LandType::Grass) {
        throw std::invalid_argument("Cannot eat non-grass tile");
    }
    // setLandTypeAt handles counter decrement and resets timer to -1.
    setLandTypeAt(location, LandType::Ground);
    // Set timer after setLandTypeAt because setLandTypeAt resets timer to -1.
    cells[coordToIndex(location)].regrowth_timer = regrow_delay_;
}

void Grid::step() {
    // Bypasses setLandTypeAt intentionally; setLandTypeAt would reset the
    // regrowth timer we're decrementing. This is the one justified exception
    // to the setLandTypeAt choke-point rule. Counter managed manually here.
    //
    // Parallel-for with reduction on a local counter so each thread accumulates
    // its own regrown count and a single post-loop update folds the partial
    // sums into available_grass_. Schedule is static because per-cell work is
    // balanced. Index-based loop replaces the range-for so OpenMP has a
    // canonical loop form.
    const std::size_t n = cells.size();
    int regrown = 0;
#pragma omp parallel for schedule(static) reduction(+ : regrown)
    for (std::size_t i = 0; i < n; ++i) {
        Cell& cell = cells[i];
        if (cell.regrowth_timer > 0) {
            cell.regrowth_timer--;
            if (cell.regrowth_timer == 0) {
                cell.type = LandType::Grass;
                cell.regrowth_timer = -1;
                ++regrown;
            }
        }
    }
    available_grass_ += regrown;
}

coords Grid::plotNextMove(coords start, coords end, const std::vector<LandType>& forbiddenTypes,
                          bool moveTowards) const {
    // Return the next viable point to move to, given a starting and ending co-ordrinate and any
    // forbidden tile types.
    if (start == end) {
        return start;
    }
    std::vector<coords> legalMoves = getLegalMoves(start, forbiddenTypes);
    // If there are no legal moves, don't move
    if (legalMoves.empty()) {
        return start;
    }

    // Calculate the vector of ideal movement to the target
    coords idealVector = coords(end.first - start.first, end.second - start.second);

    // Set up return value and value criterion
    coords bestDirection;
    float minimumAngle = 100.;
    if (!moveTowards) {
        minimumAngle = 0.;
    }

    // Iterate over our legal moves and find the closest to the ideal
    for (auto& move : legalMoves) {
        // Calculate the movement vector, and check the angle against the ideal
        coords candidateDirection(move.first - start.first, move.second - start.second);
        float angle = utils::angleCalc(idealVector, candidateDirection);
        if (angle < minimumAngle == moveTowards) {
            minimumAngle = angle;
            bestDirection = move;
        }
    }

    return bestDirection;

};  // end plotNextMove

std::vector<coords> Grid::getLegalMoves(coords location,
                                        const std::vector<LandType>& forbiddenTypes) const {
    // Return a vector of legal moves from a given position, given a set of forbidden land types
    std::vector<coords> legalMoves;
    for (auto& move : moveVector) {
        coords locationCandidate =
            coords(location.first + move.first, location.second + move.second);
        if (isLegalLocation(locationCandidate, forbiddenTypes)) {
            legalMoves.push_back(locationCandidate);
        }
    }
    return legalMoves;
};  // end getLegalMoves

bool Grid::isLegalLocation(coords location, const std::vector<LandType>& forbiddenTypes) const {
    return (isInBounds(location) && std::find(forbiddenTypes.begin(), forbiddenTypes.end(),
                                              getLandTypeAt(location)) == forbiddenTypes.end());

};  // end isLegalLocation

bool Grid::is_adjacent_to_water(coords location) const {
    for (const auto& offset : moveVector) {
        coords neighbour(location.first + offset.first, location.second + offset.second);
        if (isInBounds(neighbour) && getLandTypeAt(neighbour) == LandType::Water) {
            return true;
        }
    }
    return false;
}

void Grid::register_animal(coords pos, std::weak_ptr<Animal> self) {
    cells[coordToIndex(pos)].occupants_.push_back(std::move(self));
}

void Grid::relocate_animal(coords old_pos, coords new_pos, std::weak_ptr<Animal> self) {
    // Caller (Simulation::move_phase) only fires this when the animal
    // actually changed cell, but this is a defensive guardrail
    if (old_pos == new_pos) {
        return;
    }

    auto& old_occ = cells[coordToIndex(old_pos)].occupants_;

    // Drop the entry pointing at `self` from the old cell's occupants,
    // plus any expired weak_ptrs we run into along the way (extra benefit:
    // bounds the per-cell view's without a separate cleanup pass).
    //
    // Identity check: weak_ptr has no operator==, so ensure each animal
    // is only pointed to by one cell by checking it has only 1 weak pointer:
    // to do so, check that the weak pointer created and the weak pointer in
    // the animal's previous cell's vector container have the same control block i.e.
    // the 'same managed object' check with `!a.owner_before(b) &&
    // !b.owner_before(a)`. owner_before() is a strict ordering on the
    // weak_ptrs' control-block addresses; both calls returning false
    // means the addresses are equal, i.e. the weak_ptrs share a control
    // block and therefore refer to the same animal. Cheaper than
    // `w.lock() == self.lock()`, which would inc/decrease
    // the ref count on every comparison.

    // then, the weak pointer to the animal from the animal's previous
    // cell coordinate is remove
    old_occ.erase(std::remove_if(old_occ.begin(), old_occ.end(),
                                 [&](const std::weak_ptr<Animal>& w) {
                                     return w.expired() ||
                                            (!w.owner_before(self) && !self.owner_before(w));
                                 }),
                  old_occ.end());

    // add new weak pointer of that animal to its new grid cell's vector container of weak pointers
    cells[coordToIndex(new_pos)].occupants_.push_back(std::move(self));
}

bool Grid::isInBounds(coords location) const {
    return (location.first >= 0 && location.first < size_x && location.second >= 0 &&
            location.second < size_y);
};  // end isInBounds

void Grid::printGrid() const {
    for (int j = 0; j < static_cast<int>(size_y); j++) {
        // print the number of animals in each cell
        std::cout << std::setfill(' ');
        for (int i = 0; i < static_cast<int>(size_x); i++) {
            int nRabbits = getTotalRabbitsAt(coords(i, j));
            // changed starter code to != 0 rather than if(nRabbits), to avoid clang-tidy warning
            if (nRabbits != 0) {
                std::cout << "\033[97m" << std::setw(2) << nRabbits;
            } else {
                std::cout << "  ";
            }
            int nFoxes = getTotalFoxesAt(coords(i, j));
            if (nFoxes != 0) {
                std::cout << "\033[91m" << std::setw(2) << nFoxes;
            } else {
                std::cout << "  ";
            }
        }
        std::cout << std::setfill(' ') << "\033[0m"
                  << "\n";
        // Now print the corresponding land tiles in the next row
        for (int i = 0; i < static_cast<int>(size_x); i++) {
            utils::printLandTile(getLandTypeAt(coords(i, j)));
        }
        std::cout << "\n";
    }
    std::cout << std::endl;  // Flush output at end

};  // end printGrid

const std::vector<coords>& Grid::sense_offsets_for_radius(int r) {
    // Process-wide cache keyed by radius. Populated lazily; once a radius is
    // computed the vector is reused for every subsequent call. This will
    // 'pre-warm' the cache for rabbit (r=3) and fox (r=15) at
    // Simulation construction before any worker touches it
    // in future, both animals can look up cells in radius in O(1)!
    static std::unordered_map<int, std::vector<coords>> cache;

    auto it = cache.find(r);
    if (it != cache.end()) {
        return it->second;
    }

    std::vector<coords> offsets;
    const int r_sq = r * r;
    for (int dx = -r; dx <= r; ++dx) {
        for (int dy = -r; dy <= r; ++dy) {
            if (dx * dx + dy * dy <= r_sq) {
                offsets.emplace_back(dx, dy);
            }
        }
    }
    std::sort(offsets.begin(), offsets.end(), [](const coords& a, const coords& b) {
        return a.first * a.first + a.second * a.second < b.first * b.first + b.second * b.second;
    });
    // adds sorted cells in search radius to cache and returns the cells ('offsets') itself
    auto [inserted, _] = cache.emplace(r, std::move(offsets));
    return inserted->second;
}

std::shared_ptr<Animal> Grid::find_alive_animal_at(coords pos, Species target_species) const {
    for (const auto& w : cells[coordToIndex(pos)].occupants_) {
        auto a = w.lock();
        if (!a) {
            continue;  // expired weak_ptr
        }
        if (a->species() != target_species) {
            continue;  // wrong species
        }
        if (a->state() == Animal::State::Dead) {
            continue;  // Dead-filter
        }
        return a;
    }
    return nullptr;
}

std::shared_ptr<Animal> Grid::find_libidinous_animal_at(coords pos, Species target_species,
                                                        const Animal& exclude_self) const {
    for (const auto& w : cells[coordToIndex(pos)].occupants_) {
        auto a = w.lock();
        if (!a) {
            continue;  // expired weak_ptr
        }
        if (a.get() == &exclude_self) {
            continue;  // self
        }
        if (a->species() != target_species) {
            continue;  // wrong species
        }
        if (a->state() != Animal::State::Libidinous) {
            continue;  // wrong state
        }
        if (a->mated_this_tick()) {
            continue;  // already mated this tick
        }
        return a;
    }
    return nullptr;
}
