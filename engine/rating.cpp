#include "rating.h"

#include <algorithm>
#include <cmath>

namespace chess {

double expected_score(int rating, int opponent) {
    return 1.0 / (1.0 + std::pow(10.0, (opponent - rating) / 400.0));
}

int k_factor(int gamesPlayed) { return gamesPlayed < 10 ? 64 : gamesPlayed < 30 ? 32 : 20; }

int updated_rating(int rating, int opponent, double score, int gamesPlayed) {
    double delta = k_factor(gamesPlayed) * (score - expected_score(rating, opponent));
    return std::max(100, rating + int(std::lround(delta)));
}

}  // namespace chess
