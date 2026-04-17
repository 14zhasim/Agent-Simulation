#pragma once

#include <algorithm>
#include <array>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <random>
#include <stdexcept>
#include <type_traits>
#include <vector>

// Forward declaration: Grid stores std::weak_ptr<Animal> per cell but never
// calls Animal methods, so the full type is not needed at the header level.
// Avoids a circular include with Animal.hpp, which already includes Grid.hpp.
class Animal;

// Forward declaration: find_libidinous_animal_at takes a Species parameter.
// The .cpp file includes Animal.hpp (which brings utils.hpp) when it needs the enum values.
enum struct Species;

using coords = std::pair<int, int>;

enum struct LandType { Ground, Water, Bush, Grass };  // end enum struct LandType

class Grid {
   public:
    Grid(size_t x, size_t y, int regrow_delay = 1000);

    /// Grid dimensions; used by DistributedSimulation to compute sub-domain bounds.
    [[nodiscard]] std::size_t width() const { return size_x; }
    [[nodiscard]] std::size_t height() const { return size_y; }

    // Utility methods
    /**
     * @brief Return the land type at a given coordinate
     *
     * @param location The location to check
     * @returns LandType of the given tile
     */
    LandType getLandTypeAt(coords location) const;

    /**
     * @brief Set the land type of a given location
     *
     * @param location Location to place land tile
     * @param landType LandType of tile to place
     */
    void setLandTypeAt(coords location, LandType landType);

    /**
     * @brief Return the number of grass tiles currently available (not eaten).
     * O(1); maintained as a running counter by setLandTypeAt and step().
     *
     * [[nodiscard]] tells the compiler to warn if the caller ignores the return
     * value, since calling a getter without using the result is almost certainly
     * a mistake.
     */
    [[nodiscard]] inline std::size_t count_available_grass() const { return available_grass_; }

    /**
     * @brief Mark a grass tile as eaten. Sets type to Ground and starts regrowth timer.
     *
     * @param location The tile to eat
     * @throws std::invalid_argument if the tile at location is not Grass
     */
    void mark_grass_eaten(coords location);

    /**
     * @brief Advance grid state by one tick. Decrements regrowth timers and
     * regrows grass when timers reach zero. Called once per tick by Simulation::run().
     */
    void step();

    /**
     * Print the current state of the grid
     */
    void printGrid() const;

    /**
     * @brief Per-cell rabbit count for printGrid.
     *
     * Iterates the cell's occupants view, locks each weak_ptr, and counts
     * those whose species() reports Rabbit. Expired weak_ptrs (dead
     * animals already erased from Simulation::animals_) are filtered out.
     *
     * @param location Cell whose rabbit count is requested.
     * @return Number of live rabbits currently registered at `location`.
     */
    int getTotalRabbitsAt(coords location) const;

    /**
     * @brief Get the number of foxes occupying a given tile
     *
     * @param location
     * @return int
     */
    int getTotalFoxesAt(coords location) const;

    /// Test-only: count occupants at `pos` whose locked pointer equals
    /// `target`. Used by parallel-move tests to assert that the batched
    /// relocation merge leaves each animal in exactly its expected cell;
    /// not part of the brief's public API.
    [[nodiscard]] int count_animals_at(coords pos, const Animal* target) const;

    /**
     * @brief Total number of live rabbits across the grid.
     *
     * Sums `getTotalRabbitsAt` over every cell. Called at print
     * by Simulation::run.
     */
    [[nodiscard]] int getNumRabbits() const;

    /**
     * @brief Total number of live foxes across the grid (brief p.18).
     *
     * Sums `getTotalFoxesAt` over every cell.
     */
    [[nodiscard]] int getNumFoxes() const;

    /**
     * @brief Place a number of a desired tile randomly on the board
     *
     * @param nTiles The number of tiles to be placed
     * @param tileType The type of the tile to place
     * @param rand_gen Random number generator
     *
     * @throws out_of_range error if asking for more tiles than remaining Ground
     */
    void placeNTiles(size_t nTiles, LandType landType, std::mt19937& rand_gen);

    /**
     * @brief Place a contiguous body of water on the grid, uses BFS! :)
     *
     * Picks a random Ground tile as the seed and grows outward by randomly
     * selecting from adjacent Ground tiles. It only overwrites Ground tiles and
     * returns early if the frontier is exhausted before all tiles are placed;
     *
     * @param num_tiles Desired number of water tiles to place
     * @param rand_gen Random number generator
     */
    void placeWater(size_t num_tiles, std::mt19937& rand_gen);

    /**
     * @brief Return a random Ground tile from LandTiles
     *
     * @param rand_gen Random number generator object
     *
     * @throws runtime_error if there are no Ground tiles
     */
    coords getRandomGroundTile(std::mt19937& rand_gen);

    /**
     * @brief Uniform random pick from cells whose LandType is NOT in `blocked`.
     *
     * Species-agnostic: callers pass their species' blocked-tile list
     * (`Rabbit::kBlockedTiles` = {Water}; `Fox::kBlockedTiles` =
     * {Water, Bush}). Used at initial animal placement per brief p.20
     * ("randomly placed on valid tiles").
     *
     * @param blocked  LandTypes forbidden to this species.
     * @param rand_gen Master RNG.
     * @return A valid-tile coord.
     * @throws std::runtime_error if the grid contains no non-blocked cells.
     */
    coords getRandomValidTile(const std::vector<LandType>& blocked, std::mt19937& rand_gen);

    /**
     * @brief Search for the closest tile within a radius that satisfies a predicate.
     *
     * Scans all tiles within Euclidean distance r of centre, testing each against
     * the predicate. Returns the closest matching tile, or std::nullopt if none match.
     *
     * Implemented as a template rather than std::function to avoid heap allocation
     * and allow the compiler to inline the predicate. Implementation lives in the
     * header since templates require visibility at each call site.
     *
     * @tparam Pred callable with signature bool(int, int)
     * @param centre The origin tile of the search
     * @param radius Maximum Euclidean distance to search
     * @param pred Predicate taking (x, y) coordinates, returns true if tile matches
     * @return The closest matching tile, or std::nullopt if none found
     */
    template <class Pred>
    std::optional<coords> search(coords centre, int radius, Pred pred) const;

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
    coords plotNextMove(coords start, coords end, const std::vector<LandType>& forbiddenTypes,
                        bool moveTowards = true) const;

    /**
     * Get the legal moves from a current position, given a set of forbidden land types
     *
     * @param location Location of the adjacent tiles checks
     * @param forbiddenTypes A vector of the LandTypes that should not be included in the output
     * @returns A vector of the allowed moves from the location
     */
    std::vector<coords> getLegalMoves(coords location,
                                      const std::vector<LandType>& forbiddenTypes) const;

    /**
     * @brief Return true if any of the four cardinal neighbours of `location` is a Water tile.
     *
     * Diagonals are NOT treated as adjacent (brief §2.2.4: "Adjacency should
     * not include diagonals"). Used by the shared Thirsty move and interact
     * hooks on Animal. Out-of-bounds neighbours are
     * skipped silently rather than throwing.
     *
     * @param location Cell whose neighbours are inspected (typically the
     *                 animal's current position).
     * @return true if at least one cardinal neighbour is Water; false otherwise.
     */
    [[nodiscard]] bool is_adjacent_to_water(coords location) const;

    /**
     * @brief Add `self` to the per-cell occupants view at `pos`.
     *
     * Called by `Simulation::add_rabbit` to make a freshly spawned animal
     * visible to per-cell queries like `getTotalRabbitsAt` and to future
     * radius searches that filter on Species. Grid does not own the
     * animal: ownership stays on `Simulation::animals_` through a
     * `shared_ptr`, and Grid only ever holds non-owning views.
     *
     * @param pos  Cell to register at; must be in bounds (throws via
     *             coordToIndex otherwise).
     * @param self Non-owning view of the animal being registered.
     */
    void register_animal(coords pos, std::weak_ptr<Animal> self);

    /**
     * @brief Move `self` from the occupants view at `old_pos` to the one
     * at `new_pos`. Single atomic helper.
     *
     * Called by `Simulation::move_phase` after each animal's `move()`
     * returns, when before- and after-positions differ. As a side effect,
     * also prunes any expired weak_ptrs found in the old cell's vector,
     * which bounds the per-cell view's growth over time without a
     * separate cleanup pass. No-ops when `old_pos == new_pos`.
     *
     * @param old_pos Position the animal occupied prior to its move.
     * @param new_pos Position the animal occupies after its move.
     * @param self    Non-owning view of the animal being relocated.
     */
    void relocate_animal(coords old_pos, coords new_pos, std::weak_ptr<Animal> self);

    /**
     * @brief Find a same-species libidinous animal at `pos` that is eligible
     * to mate this tick.
     *
     * Iterates the cell's occupants view, locks each weak_ptr, and applies
     * five filters in order: expired view entry, identity match with
     * `exclude_self`, species mismatch, not in the Libidinous state, or
     * `mated_this_tick()` already true. Returns the first surviving match.
     * Iteration follows `occupants_` insertion order, which is stable, so
     * tests are reproducible.
     *
     * Returning `shared_ptr<Animal>` keeps the mate alive for the duration
     * of the caller's interact body.
     *
     * @param pos            Cell to inspect.
     * @param target_species Species the caller is looking for (own species).
     * @param exclude_self   Reference to the caller so it does not match
     *                       itself.
     * @return First eligible mate, or nullptr if no candidate passes every
     *         filter.
     */
    [[nodiscard]] std::shared_ptr<Animal> find_libidinous_animal_at(
        coords pos, Species target_species, const Animal& exclude_self) const;

    /**
     * @brief Find the first alive animal of `target_species` at `pos`.
     *
     * Walks the cell's occupants view, locks each weak_ptr, and skips
     * expired entries, wrong-species animals, and those whose state()
     * is Dead. Used by Fox::interact_hungry to obtain the prey
     * shared_ptr, by Fox::seek_hungry's predicate as an existence
     * check, and by Rabbit::transition_state for predator detection.
     * Iteration follows `occupants_` insertion order so tests are
     * reproducible because order is fixed.
     *
     * @param pos            Cell to inspect.
     * @param target_species Species filter (Rabbit or Fox).
     * @return Shared pointer to the first match, or nullptr.
     */
    [[nodiscard]] std::shared_ptr<Animal> find_alive_animal_at(coords pos,
                                                               Species target_species) const;

    /**
     * @brief Return (dx, dy) offsets covering all cells within Euclidean
     * radius `r`, sorted by distance ascending. Cached per radius; the first
     * call for a given `r` pays the O(r^2 log r) sort cost, subsequent calls
     * return the existing vector.
     *
     * Used by the search() template so iteration visits cells nearest-first
     * and can return on the first predicate match. Also called from
     * Simulation's constructor to pre-warm the static cache before any
     * parallel region could race on the first-write emplace.
     */
    static const std::vector<coords>& sense_offsets_for_radius(int r);

   private:
    // Grid parameters
    size_t size_x, size_y;

    /// Bundles terrain type with per-cell dynamic state (e.g. grass regrowth timer).
    /// Using a struct rather than parallel arrays keeps all per-cell data in one place,
    /// which is simpler to maintain and extend.
    struct Cell {
        LandType type = LandType::Ground;
        int regrowth_timer = -1;
        /// Non-owning views of every Animal currently standing on this cell.
        /// Owned shared_ptrs live on Simulation::animals_; expired entries are
        /// pruned opportunistically by relocate_animal, and readers like
        /// getTotalRabbitsAt skip them through w.lock().
        std::vector<std::weak_ptr<Animal>> occupants_;
    };

    std::vector<Cell> cells;

    int regrow_delay_;

    /// Running counter of available grass tiles. Maintained by setLandTypeAt()
    /// (increments/decrements on type changes) and step() (increments on regrow).
    /// Not recomputed on each call; always reflects the current state.
    std::size_t available_grass_ = 0;

    // Defines cardinal directions of movement. std::array instead of std::vector
    // because the size is fixed at compile time (4 cardinal directions); avoids
    // heap allocation and prevents accidental resizing.
    std::array<coords, 4> moveVector;

    /**
     * @brief Determines whether a tile on the grid can be walked on given a
     * location and a list of forbidden tile types.
     *
     * @param location: location of the proposed tile
     * @param forbiddenTypes: list of tile types not allowed to be accessed
     * @return true if the tile's land type is not in the forbidden types,
     * @return false otherwise
     */
    bool isLegalLocation(coords location, const std::vector<LandType>& forbiddenTypes) const;

    /**
     * Check that a given location is in bounds
     *
     * @param location Location to check
     * @returns True if in bounds, false if out of bounds
     */
    [[nodiscard]] bool isInBounds(coords location) const;

    /**
     * @brief Convert a coords into an index for dereferencing locations
     *
     * @param location Location of type coords
     * @returns int index that the location corresponds to
     *
     * @throws out_of_range if location is out of bounds
     */
    size_t coordToIndex(coords location) const;

};  // end class Grid

// Template implementation; must be in the header for the compiler to instantiate
// it at each call site. See the declaration above for the design decision.
template <class Pred>
std::optional<coords> Grid::search(coords centre, int radius, Pred pred) const {
    // Zero-cost compile-time check that callers pass a bool(int, int)
    // predicate (as per the brief's specification); mismatched signatures
    // produce a readable error here rather at compile time, which is preferable
    static_assert(std::is_invocable_r_v<bool, Pred, int, int>,
                  "search predicate must be callable as bool(int, int)");

    const int cx = centre.first;
    const int cy = centre.second;

    // Offsets are pre-sorted by Euclidean distance, so the first in-bounds
    // cell whose predicate returns true is the closest match. Tie order
    // between equidistant offsets is unspecified by the brief, so it
    // depends on the stable sort's input order.
    for (const auto& offset : sense_offsets_for_radius(radius)) {
        const coords candidate(cx + offset.first, cy + offset.second);
        if (!isInBounds(candidate)) {
            continue;
        }
        if (pred(candidate.first, candidate.second)) {
            return candidate;
        }
    }
    return std::nullopt;
}
