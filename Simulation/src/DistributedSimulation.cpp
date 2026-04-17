#include "DistributedSimulation.hpp"

#include <mpi.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

#include "Animal.hpp"
#include "CsvWriter.hpp"
#include "Statistics.hpp"

DistributedSimulation::DistributedSimulation(Grid grid, Rng& rng, CsvWriter& writer,
                                             int print_interval, int rank, int num_procs)
    : Simulation(std::move(grid), rng, writer, print_interval), rank_(rank), num_procs_(num_procs) {
    if (num_procs_ != 4) {
        throw std::invalid_argument("DistributedSimulation requires exactly 4 MPI processes");
    }

    // 2x2 decomposition: col = rank % 2, row = rank / 2.
    const int W = static_cast<int>(grid_.width());
    const int H = static_cast<int>(grid_.height());
    const int col = rank_ % 2;
    const int row = rank_ / 2;
    x_start_ = col * (W / 2);
    x_end_ = (col == 0) ? (W / 2) : W;
    y_start_ = row * (H / 2);
    y_end_ = (row == 0) ? (H / 2) : H;
}

void DistributedSimulation::tick() {
    grid_.step();
    passive_phase();
    seek_phase();
    move_phase();
    transfer_boundary_animals();
    interact_phase();
    end_of_tick();
}

void DistributedSimulation::emit(int tick_num) {
    // Each rank computes its local partial sums.
    const SpeciesRawStats raw_r = Statistics::aggregate_raw(animals_, Species::Rabbit);
    const SpeciesRawStats raw_f = Statistics::aggregate_raw(animals_, Species::Fox);
    const auto local_grass = static_cast<double>(grid_.count_available_grass());

    // Pack 27 doubles: [rabbit_count, r_sum[6], r_sq[6], fox_count, f_sum[6], f_sq[6], grass].
    std::array<double, 27> local_buf{};
    local_buf[0] = static_cast<double>(raw_r.count);
    for (int i = 0; i < 6; ++i) {
        local_buf[1 + i] = static_cast<double>(raw_r.sum[i]);
        local_buf[7 + i] = static_cast<double>(raw_r.sum_sq[i]);
    }
    local_buf[13] = static_cast<double>(raw_f.count);
    for (int i = 0; i < 6; ++i) {
        local_buf[14 + i] = static_cast<double>(raw_f.sum[i]);
        local_buf[20 + i] = static_cast<double>(raw_f.sum_sq[i]);
    }
    local_buf[26] = local_grass;

    std::array<double, 27> global_buf{};
    MPI_Reduce(local_buf.data(), global_buf.data(), 27, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);

    if (rank_ != 0) {
        return;
    }

    // Reconstruct SpeciesStats from global sums on rank 0.
    auto make_stats = [](double count, const double* sum, const double* sq) {
        SpeciesStats s;
        s.population = static_cast<std::size_t>(count);
        if (s.population == 0) {
            return s;
        }
        const float n = static_cast<float>(count);
        auto finalise = [n](double s_d, double sq_d) {
            const float mean = static_cast<float>(s_d) / n;
            const float var = static_cast<float>(sq_d) / n - mean * mean;
            return TraitStats{mean, std::sqrt(var > 0.0F ? var : 0.0F)};
        };
        // Trait order matches aggregate_raw: action_delay[0], libido_change_per_tick[1],
        // thirst_threshold[2], energy_threshold[3], libido_threshold[4], restlessness[5].
        s.action_delay = finalise(sum[0], sq[0]);
        s.libido_change_per_tick = finalise(sum[1], sq[1]);
        s.thirst_threshold = finalise(sum[2], sq[2]);
        s.energy_threshold = finalise(sum[3], sq[3]);
        s.libido_threshold = finalise(sum[4], sq[4]);
        s.restlessness = finalise(sum[5], sq[5]);
        return s;
    };

    const SpeciesStats rabbit_stats = make_stats(global_buf[0], &global_buf[1], &global_buf[7]);
    const SpeciesStats fox_stats = make_stats(global_buf[13], &global_buf[14], &global_buf[20]);
    const std::size_t grass = static_cast<std::size_t>(global_buf[26]);

    std::cout << "Rabbits: " << rabbit_stats.population << "  Foxes: " << fox_stats.population
              << "  Grass: " << grass << std::endl;

    if (writer_ != nullptr) {
        writer_->write_row(tick_num, grass, rabbit_stats, fox_stats);
    }
}

int DistributedSimulation::neighbour_rank(int dx, int dy) const {
    const int col = rank_ % 2 + dx;
    const int row = rank_ / 2 + dy;
    if (col < 0 || col >= 2 || row < 0 || row >= 2) {
        return -1;
    }
    return row * 2 + col;
}

void DistributedSimulation::exchange_animals(int neighbour, const std::vector<AnimalData>& outgoing,
                                             int base_tag) {
    const int send_count = static_cast<int>(outgoing.size());
    int recv_count = 0;
    MPI_Sendrecv(&send_count, 1, MPI_INT, neighbour, base_tag, &recv_count, 1, MPI_INT, neighbour,
                 base_tag, MPI_COMM_WORLD, MPI_STATUS_IGNORE);

    std::vector<AnimalData> incoming(static_cast<std::size_t>(recv_count));
    const int send_bytes = send_count * static_cast<int>(sizeof(AnimalData));
    const int recv_bytes = recv_count * static_cast<int>(sizeof(AnimalData));
    MPI_Sendrecv(outgoing.data(), send_bytes, MPI_BYTE, neighbour, base_tag + 1, incoming.data(),
                 recv_bytes, MPI_BYTE, neighbour, base_tag + 1, MPI_COMM_WORLD, MPI_STATUS_IGNORE);

    for (const auto& d : incoming) {
        auto animal = Animal::from_data(d, grid_, thread_rngs_, pending_births_);
        animals_.push_back(animal);
        grid_.register_animal(animal->position(), std::weak_ptr<Animal>(animal));
    }
}

void DistributedSimulation::transfer_boundary_animals() {
    // Classify emigrants by the direction they crossed.
    // dir 0 = right (+x), 1 = left (-x), 2 = down (+y), 3 = up (-y).
    constexpr int kDirs = 4;
    const int dxs[kDirs] = {+1, -1, 0, 0};
    const int dys[kDirs] = {0, 0, +1, -1};
    std::array<std::vector<AnimalData>, kDirs> outgoing;

    {
        auto it = animals_.begin();
        while (it != animals_.end()) {
            const coords pos = (*it)->position();
            const int x = pos.first;
            const int y = pos.second;
            int dir = -1;
            if (x >= x_end_) {
                dir = 0;
            } else if (x < x_start_) {
                dir = 1;
            } else if (y >= y_end_) {
                dir = 2;
            } else if (y < y_start_) {
                dir = 3;
            }

            if (dir >= 0 && neighbour_rank(dxs[dir], dys[dir]) >= 0) {
                outgoing[static_cast<std::size_t>(dir)].push_back((*it)->to_data());
                it = animals_.erase(it);
            } else {
                ++it;
            }
        }
    }

    // Round 1: horizontal exchange. Left ranks (0,2) pair with right ranks (1,3).
    {
        const int dir_send = (rank_ % 2 == 0) ? 0 : 1;
        const int nb = neighbour_rank(dxs[dir_send], dys[dir_send]);
        if (nb >= 0) {
            exchange_animals(nb, outgoing[static_cast<std::size_t>(dir_send)], 300);
        }
    }

    // Round 2: vertical exchange. Top ranks (0,1) pair with bottom ranks (2,3).
    {
        const int dir_send = (rank_ < 2) ? 2 : 3;
        const int nb = neighbour_rank(dxs[dir_send], dys[dir_send]);
        if (nb >= 0) {
            exchange_animals(nb, outgoing[static_cast<std::size_t>(dir_send)], 310);
        }
    }
}
