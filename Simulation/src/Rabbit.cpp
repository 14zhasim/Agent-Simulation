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
    // TODO: implement next commit; brief §2.2.3.
}

void Rabbit::move_hungry() {
    // TODO: implement next commit; brief §2.2.3.
}

void Rabbit::interact_hungry() {
    // TODO: implement next commit; brief §2.2.3.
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
