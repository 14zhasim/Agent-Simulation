#include <omp.h>

#include <catch2/catch_test_macros.hpp>
#include <random>
#include <utility>

#include "Grid.hpp"
#include "Simulation.hpp"
#include "utils.hpp"

TEST_CASE("ThreadLocalRng constructed with a master seed builds N engines", "[parallelism][rng]") {
    Rng master(42);
    ThreadLocalRng pool(master, 4);
    REQUIRE(pool.num_engines() == 4);
}

TEST_CASE("ThreadLocalRng::get() outside a parallel region returns engines[0]",
          "[parallelism][rng]") {
    Rng master(42);
    ThreadLocalRng pool(master, 4);
    Rng& r = pool.get();
    std::uniform_int_distribution<int> dist(0, 1'000'000);
    const int first = dist(r);

    Rng master2(42);
    ThreadLocalRng pool2(master2, 4);
    std::uniform_int_distribution<int> dist2(0, 1'000'000);
    const int first2 = dist2(pool2.get());

    REQUIRE(first == first2);
}

TEST_CASE("ThreadLocalRng engines are seeded distinctly", "[parallelism][rng]") {
    Rng master(42);
    ThreadLocalRng pool(master, 4);
    std::uniform_int_distribution<int> dist(0, 1'000'000);
    const int a = dist(pool.engine_at(0));
    const int b = dist(pool.engine_at(1));
    REQUIRE(a != b);
}

TEST_CASE("Simulation ctor pre-warms sense_offsets_for_radius for r=3 and r=15",
          "[parallelism][cache]") {
    // After Simulation construction, both in-use radii must already live in
    // the process-wide static cache so the seek phase's first concurrent
    // call does not race on emplace. Identity equality across two calls
    // asserts the reference is stable, that is, the same cached vector.
    Rng master(42);
    Grid g(10, 10, /*regrow_delay=*/5);
    Simulation sim(std::move(g), master);

    const auto& r3_a = Grid::sense_offsets_for_radius(3);
    const auto& r3_b = Grid::sense_offsets_for_radius(3);
    REQUIRE(&r3_a == &r3_b);

    const auto& r15_a = Grid::sense_offsets_for_radius(15);
    const auto& r15_b = Grid::sense_offsets_for_radius(15);
    REQUIRE(&r15_a == &r15_b);

    REQUIRE_FALSE(r3_a.empty());
    REQUIRE_FALSE(r15_a.empty());
    REQUIRE(r15_a.size() > r3_a.size());
}

TEST_CASE("Grid::step parallel produces same regrown count as serial", "[parallelism][grid]") {
    // Two grids with identical starting state: some cells have active
    // regrowth timers after having their grass eaten. step() decrements
    // timers and flips tiles back to Grass when a timer hits zero. The
    // count of regrown cells must match regardless of thread count.
    Rng ms(7);
    Grid g_serial(20, 20, /*regrow_delay=*/3);
    g_serial.placeNTiles(50, LandType::Grass, ms);

    Rng mp(7);
    Grid g_parallel(20, 20, /*regrow_delay=*/3);
    g_parallel.placeNTiles(50, LandType::Grass, mp);

    // Eat a deterministic subset by coordinate so both grids see the same
    // regrowth timers, independent of RNG state.
    for (int y = 0; y < 20; ++y) {
        for (int x = 0; x < 20; ++x) {
            if (g_serial.getLandTypeAt({x, y}) == LandType::Grass && (x + y) % 2 == 0) {
                g_serial.mark_grass_eaten({x, y});
                g_parallel.mark_grass_eaten({x, y});
            }
        }
    }
    const int before = g_serial.count_available_grass();

    // Step both three times; timers expire on the third step (regrow_delay=3).
    omp_set_num_threads(1);
    for (int i = 0; i < 3; ++i) g_serial.step();
    omp_set_num_threads(4);
    for (int i = 0; i < 3; ++i) g_parallel.step();

    REQUIRE(g_serial.count_available_grass() == g_parallel.count_available_grass());
    REQUIRE(g_serial.count_available_grass() > before);
}

TEST_CASE("passive_phase parallel matches serial for animal transient state",
          "[parallelism][passive]") {
    // Two Simulations with identical seeds and populations. Run one's
    // passive_phase with OMP_NUM_THREADS=1 and the other's with 4. Each
    // animal's post-state must be identical across the two runs because
    // Animal::update is pure per-self and draws no RNG.
    const Genes g{/*action_delay=*/15.0F,
                  /*energy_threshold=*/0.3F,
                  /*thirst_threshold=*/0.8F,
                  /*libido_threshold=*/0.5F,
                  /*libido_change_per_tick=*/0.05F,
                  /*restlessness=*/0.4F};
    auto populate = [&](Simulation& sim) {
        for (int i = 0; i < 50; ++i) {
            coords p{i % 20, (i * 3) % 20};
            if (sim.grid().getLandTypeAt(p) != LandType::Water) {
                sim.add_rabbit(p, g);
            }
        }
    };
    Rng ms(123);
    Grid gs(20, 20, 5);
    gs.placeNTiles(100, LandType::Grass, ms);
    Simulation sim_serial(std::move(gs), ms);
    populate(sim_serial);

    Rng mp(123);
    Grid gp(20, 20, 5);
    gp.placeNTiles(100, LandType::Grass, mp);
    Simulation sim_parallel(std::move(gp), mp);
    populate(sim_parallel);

    omp_set_num_threads(1);
    sim_serial.passive_phase_for_testing();
    omp_set_num_threads(4);
    sim_parallel.passive_phase_for_testing();

    const auto& a_serial = sim_serial.animals_snapshot_for_testing();
    const auto& a_parallel = sim_parallel.animals_snapshot_for_testing();
    REQUIRE(a_serial.size() == a_parallel.size());
    for (std::size_t i = 0; i < a_serial.size(); ++i) {
        REQUIRE(a_serial[i]->energy() == a_parallel[i]->energy());
        REQUIRE(a_serial[i]->thirst() == a_parallel[i]->thirst());
        REQUIRE(a_serial[i]->libido() == a_parallel[i]->libido());
        REQUIRE(a_serial[i]->state() == a_parallel[i]->state());
    }
}

TEST_CASE("seek_phase parallel matches serial target and state per animal", "[parallelism][seek]") {
    // Seek is read-only on grid state and writes only this->target_ and
    // this->state_, so parallel must produce identical values for every
    // animal at fixed seed and thread count. Cross-animal state_ reads
    // through the search predicates are safe because state_ is atomic.
    const Genes g{/*action_delay=*/15.0F,
                  /*energy_threshold=*/0.3F,
                  /*thirst_threshold=*/0.8F,
                  /*libido_threshold=*/0.5F,
                  /*libido_change_per_tick=*/0.05F,
                  /*restlessness=*/0.4F};
    auto populate = [&](Simulation& sim, int n_rabbits, int n_foxes) {
        for (int i = 0; i < n_rabbits; ++i) {
            coords p{(i * 7) % 40, (i * 11) % 40};
            if (sim.grid().getLandTypeAt(p) != LandType::Water) {
                sim.add_rabbit(p, g);
            }
        }
        for (int i = 0; i < n_foxes; ++i) {
            coords p{(i * 13) % 40, (i * 17) % 40};
            const auto t = sim.grid().getLandTypeAt(p);
            if (t != LandType::Water && t != LandType::Bush) {
                sim.add_fox(p, g);
            }
        }
    };
    Rng ms(777);
    Grid gs(40, 40, 5);
    gs.placeNTiles(200, LandType::Grass, ms);
    gs.placeNTiles(100, LandType::Bush, ms);
    gs.placeWater(20, ms);
    Simulation ssim(std::move(gs), ms);
    populate(ssim, 60, 10);

    Rng mp(777);
    Grid gp(40, 40, 5);
    gp.placeNTiles(200, LandType::Grass, mp);
    gp.placeNTiles(100, LandType::Bush, mp);
    gp.placeWater(20, mp);
    Simulation psim(std::move(gp), mp);
    populate(psim, 60, 10);

    // passive must run first so transition_state sees the right levels.
    ssim.passive_phase_for_testing();
    psim.passive_phase_for_testing();

    omp_set_num_threads(1);
    ssim.seek_phase_for_testing();
    omp_set_num_threads(4);
    psim.seek_phase_for_testing();

    const auto& a = ssim.animals_snapshot_for_testing();
    const auto& b = psim.animals_snapshot_for_testing();
    REQUIRE(a.size() == b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        REQUIRE(a[i]->state() == b[i]->state());
        REQUIRE(a[i]->target() == b[i]->target());
    }
}

TEST_CASE("move_phase parallel relocations leave every animal in its new cell",
          "[parallelism][move]") {
    // After parallel move_phase, each living animal's weak_ptr must live
    // in exactly the cell at its current position. The invariant is what
    // the batched-relocation merge exists to preserve: the parallel-for
    // body writes nothing to grid occupants, and the serial post-loop
    // pass applies each relocation in order to a single-threaded grid.
    const Genes g{/*action_delay=*/5.0F,
                  /*energy_threshold=*/0.9F,
                  /*thirst_threshold=*/0.9F,
                  /*libido_threshold=*/0.5F,
                  /*libido_change_per_tick=*/0.05F,
                  /*restlessness=*/0.9F};
    Rng master(2024);
    Grid grid(20, 20, 5);
    grid.placeNTiles(200, LandType::Grass, master);
    Simulation sim(std::move(grid), master);
    for (int i = 0; i < 30; ++i) {
        coords p{(i * 3) % 20, (i * 5) % 20};
        if (sim.grid().getLandTypeAt(p) != LandType::Water) {
            sim.add_rabbit(p, g);
        }
    }
    // Force every animal ready so move fires for all of them.
    for (const auto& a : sim.animals_snapshot_for_testing()) {
        while (!a->is_ready()) {
            a->update();
        }
    }
    sim.seek_phase_for_testing();
    omp_set_num_threads(4);
    sim.move_phase_for_testing();

    for (const auto& a : sim.animals_snapshot_for_testing()) {
        if (a->state() == Animal::State::Dead) {
            continue;
        }
        const int count_at_pos = sim.grid().count_animals_at(a->position(), a.get());
        REQUIRE(count_at_pos == 1);
    }
}
