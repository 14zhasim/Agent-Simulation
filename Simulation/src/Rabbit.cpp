#include "Rabbit.hpp"

Rabbit::Rabbit(Grid& grid, Rng& rng, const Genes& genes, coords pos, float energy, float thirst,
               float libido, int wait_time)
    : Animal(grid, rng, genes, pos, energy, thirst, libido, wait_time) {}

const std::vector<LandType>& Rabbit::blocked_tiles() const {
    // Function-local static; one allocation per program, returned by const
    // reference. Zero per-call cost and no per-instance storage cost.
    static const std::vector<LandType> kBlocked = {LandType::Water};
    return kBlocked;
}

void Rabbit::seek_hungry() {
    // Brief §2.2.3 seek step: closest grass within sense radius. Grid::search
    // returns nullopt if nothing matches, then takes a random step in search of food.
    target_ = grid_.search(pos_, sense_radius(), [&](int x, int y) {
        return grid_.getLandTypeAt({x, y}) == LandType::Grass;
    });
}

void Rabbit::move_hungry() {
    // Brief §2.2.3 move step: stay if on food; step toward target if seek
    // found one; otherwise random step in search of food.
    if (grid_.getLandTypeAt(pos_) == LandType::Grass) {
        return;
    }
    if (!target_.has_value()) {
        take_random_step();
        return;
    }
    // plotNextMove returns `start` when no legal move exists in the chosen
    // direction (e.g. blocked by water on every neighbour). The
    // 'pos_ != before' then skips the energy penalty.
    pos_ = grid_.plotNextMove(pos_, *target_, blocked_tiles(),
                              /*moveTowards=*/true);
}

void Rabbit::interact_hungry() {
    // Brief §2.2.3 interact step: if on grass, convert the tile to Ground type
    // and eat (energy reset to full). Re-verify the tile is still Grass first;
    // another rabbit on the same tile may have eaten it earlier in this
    // tick's interact iteration (only one rabbit per grass tile per tick).
    if (grid_.getLandTypeAt(pos_) != LandType::Grass) {
        return;
    }
    grid_.mark_grass_eaten(pos_);
    energy_ = 1.0F;
}

void Rabbit::seek_libidinous() {
    // TODO: implement next commit; brief §2.4.
}

void Rabbit::move_libidinous() {
    // TODO: implement next commit; brief §2.4.
}

void Rabbit::interact_libidinous() {
    // TODO: implement next commit; brief §2.4.
}
