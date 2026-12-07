#pragma once

namespace chess {

// Elo rating helpers for the player's rating against bots.

// Expected score (0..1) of a player rated `rating` against `opponent`
double expected_score(int rating, int opponent);

// K-factor: provisional players (few games) move faster
int k_factor(int gamesPlayed);

// New rating after a game; score is 1 (win), 0.5 (draw) or 0 (loss).
// Ratings never drop below 100.
int updated_rating(int rating, int opponent, double score, int gamesPlayed);

}  // namespace chess
