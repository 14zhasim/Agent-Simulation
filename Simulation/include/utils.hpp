#pragma once

#include <cmath>
#include <cstddef>
#include <iostream>
#include <random>
#include <vector>

#include "Grid.hpp"

/**
 * @brief Project-wide alias for the random number generator type. Keeping
 * this centralised means downstream code (Grid, Animal, Simulation) can spell
 * `Rng&` consistently without committing to a concrete type at every call
 * site. brief p.20.
 */
using Rng = std::mt19937;

/**
 * @brief Per-thread pool of independent std::mt19937 engines for use
 * inside OpenMP parallel regions.
 *
 * Holds one engine per thread (sized at construction). Each engine is
 * seeded deterministically from the master engine, so the same master
 * seed reproduces the same per-thread sequences. Outside a parallel
 * region, `get()` returns engines[0], which lets the same type serve
 * both serial and parallel call sites without branching.
 *
 * Usage: hold a reference and call `dist(pool.get())` at every draw
 * site; the thread number lookup is internal.
 */
class ThreadLocalRng {
   public:
    /**
     * @param master  Master engine whose current state seeds all per-thread
     *                engines. Not stored, not retained after construction.
     * @param num_engines Number of per-thread engines to build. Typically
     *                omp_get_max_threads() at Simulation construction time.
     */
    ThreadLocalRng(Rng& master, std::size_t num_engines);

    /// Returns the engine for the calling thread (engines[omp_get_thread_num()]
    /// inside a parallel region, engines[0] outside).
    Rng& get();

    /// Deterministic accessor by index; used for tests and non-OpenMP callers.
    Rng& engine_at(std::size_t i);

    /// Number of engines in the pool.
    [[nodiscard]] std::size_t num_engines() const noexcept;

   private:
    std::vector<Rng> engines_;
};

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
