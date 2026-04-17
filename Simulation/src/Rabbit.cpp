#include "Rabbit.hpp"

#include <cmath>   // std::lround
#include <memory>  // std::make_shared

Rabbit::Rabbit(Grid& grid, Rng& rng, std::vector<std::shared_ptr<Animal>>& pending_births,
               const Genes& genes, coords pos, float energy, float thirst, float libido,
               int wait_time)
    : Animal(grid, rng, pending_births, genes, pos, energy, thirst, libido, wait_time) {}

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
    // Brief §2.4 seek: closest libidinous rabbit within sense radius,
    // excluding self and already-mated animals. The predicate queries
    // find_libidinous_animal_at at each candidate cell; the helper
    // encapsulates the five-filter chain (species, Libidinous state, not
    // self, not already mated, not expired).
    target_ = grid_.search(pos_, sense_radius(), [&](int x, int y) {
        return grid_.find_libidinous_animal_at(coords(x, y), Species::Rabbit, *this) != nullptr;
    });
}

void Rabbit::move_libidinous() {
    // Brief §2.4 move: stay still on target cell; step toward target if
    // seek found one; otherwise random step.
    if (target_.has_value() && pos_ == *target_) {
        return;
    }
    if (!target_.has_value()) {
        take_random_step();
        return;
    }
    pos_ = grid_.plotNextMove(pos_, *target_, blocked_tiles(),
                              /*moveTowards=*/true);
}

void Rabbit::interact_libidinous() {
    // Brief §2.4 interact: same-tile libidinous mate produces one newborn
    // at the same position. The race guard skips this animal if it already
    // mated earlier in this tick's iteration.
    if (mated_this_tick_) {
        return;
    }
    // find_libidinous_animal_at filters species, Libidinous state, self, and
    // mated_this_tick; nullptr means no eligible mate on this cell.
    auto mate = grid_.find_libidinous_animal_at(pos_, Species::Rabbit, *this);
    if (!mate) {
        return;
    }

    // Drain both parents and flag them (brief §2.4, -0.4 energy fixed).
    // apply_mating is protected on Animal, so calling it on `mate` (whose
    // static type is shared_ptr<Animal>) fails C++'s protected-access rule,
    // which requires the target to have Rabbit's own type. The cast is safe
    // because find_libidinous_animal_at filtered by Species::Rabbit.
    apply_mating();
    static_cast<Rabbit*>(mate.get())->apply_mating();

    // Offspring: genes drawn through Animal::inherit_from (brief §2.4.1). Transient
    // state is deterministic: energy fixed at 0.6 by brief; thirst and libido
    // start at 0 (a fresh baby is not libidinous); wait_time set to a full
    // action_delay countdown so the newborn cannot act before one delay
    // has elapsed. lround avoids the downward bias of truncation.
    const Genes child_genes = Animal::inherit_from(genes_, mate->genes(), rng_);
    const int child_wait = static_cast<int>(std::lround(child_genes.action_delay));
    pending_births_.push_back(std::make_shared<Rabbit>(grid_, rng_, pending_births_, child_genes,
                                                       pos_, /*energy=*/0.6F, /*thirst=*/0.0F,
                                                       /*libido=*/0.0F, child_wait));
}
