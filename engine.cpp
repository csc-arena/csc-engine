#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace scrabble {
constexpr int N = 15;
constexpr int center = 7;
constexpr uint32_t letters = (1u << 26) - 1;
constexpr std::array points{1, 3, 3, 2, 1, 4, 2, 4, 1, 8, 5, 1, 3,
                            1, 1, 3, 10, 1, 1, 1, 1, 4, 4, 8, 4, 10, 0};
constexpr std::array<std::string_view, N> premiums{
    "T..d...T...d..T", ".D...t...t...D.", "..D...d.d...D..", "d..D...d...D..d",
    "....D.....D....", ".t...t...t...t.", "..d...d.d...d..", "T..d...D...d..T",
    "..d...d.d...d..", ".t...t...t...t.", "....D.....D....", "d..D...d...D..d",
    "..D...d.d...D..", ".D...t...t...D.", "T..d...T...d..T"};

using Rack = std::array<int, 27>;
using Board = std::array<std::string, N>;
int letter(char c) { return c >= 'a' && c <= 'z' ? c - 'a' : c - 'A'; }
int tile(char c) { return c == '?' || (c >= 'a' && c <= 'z') ? 26 : letter(c); }
int value(char c) { return points[tile(c)]; }
bool inside(int p) { return p >= 0 && p < N; }

Rack rackOf(std::string_view tiles) {
    Rack rack{};
    for (char c : tiles) ++rack.at(tile(c));
    return rack;
}

struct Dictionary {
    struct Node {
        std::array<int, 26> next{};
        uint32_t mask = 0;
        bool word = false;
    };
    std::vector<Node> nodes{1};

    void add(std::string_view word) {
        if (word.size() < 2 || word.size() > N ||
            word.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ") != word.npos) return;
        int state = 0;
        for (char c : word) {
            int l = letter(c);
            int next = nodes[state].next[l];
            if (!next) {
                next = static_cast<int>(nodes.size());
                nodes[state].next[l] = next;
                nodes[state].mask |= 1u << l;
                nodes.emplace_back();
            }
            state = next;
        }
        nodes[state].word = true;
    }
};

struct Move {
    char action = 'P';
    int row = 0, col = 0;
    bool horizontal = true;
    std::string tiles;
    int score = 0;
    double equity = -1000;

    Board played(Board board) const {
        if (action != 'M') return board;
        for (int i = 0; i < static_cast<int>(tiles.size()); ++i)
            if (tiles[i] != '.') board[row + (!horizontal ? i : 0)][col + (horizontal ? i : 0)] = tiles[i];
        return board;
    }

    Rack leave(Rack rack) const {
        for (char c : tiles) if (c != '.') --rack[tile(c)];
        return rack;
    }
};

double leaveValue(const Rack &rack, int bag) {
    if (bag == 0) {
        double cost = 0;
        for (int i = 0; i < 27; ++i) cost += (1 + 1.5 * points[i]) * rack[i];
        return -cost;
    }
    constexpr std::array worth{0.5, -2., -0.7, -0.6, 1.8, -2.7, -2.3, -1.6, -1.2,
                               -3.3, -2.3, 0.8, -0.7, 1.4, -0.7, -1.2, -9., 2.6,
                               7.5, 1.8, -3.4, -5., -3.8, 2.4, -2., 1.3, 24.};
    double result = 0;
    int vowels = 0, consonants = 0;
    for (int i = 0; i < 27; ++i) {
        result += worth[i] * rack[i] - 2.4 * rack[i] * (rack[i] - 1) / 2;
        if (i == 26) continue;
        if (std::string_view("AEIOU").find('A' + i) != std::string_view::npos) vowels += rack[i];
        else consonants += rack[i];
    }
    if (rack['Q' - 'A'] && rack['U' - 'A']) result += 5;
    const double balance = std::max({0., vowels - 0.85 * consonants - 1.0, 0.54 * consonants - vowels - 1.0});
    return result - 2.5 * balance * balance;
}

class Generator {
    struct Square {
        uint32_t mask = letters;
        int lm = 1, wm = 1, cross = 0;
        bool anchor = false, perpendicular = false;
    };
    const Dictionary &dict;
    const Board &board;
    Rack rack;
    int bag;
    int opponentPoints;
    std::size_t limit;
    std::vector<Move> best;
    std::array<Square, N> squares;
    std::array<char, N> line{};
    std::array<char, N> pattern{};
    int fixed = 0, start = 0;
    bool horizontal = true;

    char at(int row, int col) const {
        return inside(row) && inside(col) ? board[row][col] : '.';
    }

    void offer(char action, int end, int score) {
        const double equity = score + leaveValue(rack, bag) +
            (bag == 0 && action == 'M' && std::all_of(rack.begin(), rack.end(), [](int n) { return n == 0; })
                 ? 2 * opponentPoints : 0);
        if (best.size() == limit && equity <= best.back().equity) return;
        Move move{action, horizontal ? fixed : start, horizontal ? start : fixed,
                  horizontal, std::string(pattern.data() + start, pattern.data() + end), score, equity};
        if (action == 'M') {
            int pos = start;
            while (pos < end && pattern[pos] == '.') ++pos;
            if (pos < end && std::all_of(pattern.begin() + pos + 1, pattern.begin() + end,
                                         [](char c) { return c == '.'; }) &&
                horizontal && squares[pos].perpendicular) return;
        }
        auto it = std::upper_bound(best.begin(), best.end(), equity,
                                   [](double e, const Move &m) { return e > m.equity; });
        best.insert(it, std::move(move));
        if (best.size() > limit) best.pop_back();
    }

    void prepare(int row, int col, int p, bool empty) {
        auto &sq = squares[p];
        sq = {};
        char premium = premiums[row][col];
        sq.wm = premium == 'D' ? 2 : premium == 'T' ? 3 : 1;
        sq.lm = premium == 'd' ? 2 : premium == 't' ? 3 : 1;
        if (line[p] != '.') {
            sq.anchor = true;
            return;
        }
        int dr = horizontal, dc = !horizontal;
        int r = row, c = col;
        while (at(r - dr, c - dc) != '.') {
            r -= dr;
            c -= dc;
        }
        int node = 0;
        bool valid = true;
        while (r != row || c != col) {
            char ch = at(r, c);
            sq.cross += value(ch);
            if (valid) {
                node = dict.nodes[node].next[letter(ch)];
                valid = node != 0;
            }
            r += dr;
            c += dc;
        }
        std::array<int, N> suffix{};
        int length = 0;
        for (r = row + dr, c = col + dc; at(r, c) != '.'; r += dr, c += dc) {
            char ch = at(r, c);
            suffix[length++] = letter(ch);
            sq.cross += value(ch);
        }
        sq.perpendicular = at(row - dr, col - dc) != '.' || length != 0;
        sq.anchor = sq.perpendicular || (empty && row == center && col == center);
        if (!sq.perpendicular) return;
        sq.mask = 0;
        if (!valid) return;
        for (uint32_t bits = dict.nodes[node].mask; bits; bits &= bits - 1) {
            int l = std::countr_zero(bits);
            int child = dict.nodes[node].next[l];
            for (int i = 0; i < length && child; ++i) child = dict.nodes[child].next[suffix[i]];
            if (child && dict.nodes[child].word) sq.mask |= 1u << l;
        }
    }

    void extend(int p, int node, int used, bool connected, int sum, int product, int crosses, uint32_t available) {
        if ((p == N || line[p] == '.') && used && connected && dict.nodes[node].word)
            offer('M', p, sum * product + crosses + (used == 7 ? 50 : 0));
        if (p == N) return;
        if (line[p] != '.') {
            int child = dict.nodes[node].next[letter(line[p])];
            if (!child) return;
            pattern[p] = '.';
            extend(p + 1, child, used, true, sum + value(line[p]), product, crosses, available);
            return;
        }
        const auto &sq = squares[p];
        const bool touches = connected || sq.anchor;
        uint32_t possible = dict.nodes[node].mask & sq.mask;
        for (uint32_t bits = possible & available; bits; bits &= bits - 1) {
            int l = std::countr_zero(bits);
            int scored = points[l] * sq.lm;
            pattern[p] = 'A' + l;
            --rack[l];
            extend(p + 1, dict.nodes[node].next[l], used + 1, touches, sum + scored, product * sq.wm,
                   crosses + (sq.perpendicular ? (sq.cross + scored) * sq.wm : 0), available & ~(rack[l] ? 0u : 1u << l));
            ++rack[l];
        }
        if (!rack[26]) return;
        --rack[26];
        for (uint32_t bits = possible; bits; bits &= bits - 1) {
            int l = std::countr_zero(bits);
            pattern[p] = 'a' + l;
            extend(p + 1, dict.nodes[node].next[l], used + 1, touches, sum, product * sq.wm,
                   crosses + (sq.perpendicular ? sq.cross * sq.wm : 0), available);
        }
        ++rack[26];
    }

    void exchanges(int first, int end) {
        if (end) offer('X', end, -5);
        for (int l = first; l <= 26; ++l) {
            if (!rack[l]) continue;
            pattern[end] = l == 26 ? '?' : 'A' + l;
            --rack[l];
            exchanges(l, end + 1);
            ++rack[l];
        }
    }

public:
    Generator(const Dictionary &dict, const Board &board, Rack rack, int bag, int opponentPoints, std::size_t limit)
        : dict(dict), board(board), rack(rack), bag(bag), opponentPoints(opponentPoints), limit(limit) {}

    std::vector<Move> generate() {
        bool empty = std::all_of(board.begin(), board.end(), [](const std::string &row) {
            return row.find_first_not_of('.') == row.npos;
        });
        int size = 0;
        uint32_t available = 0;
        for (int l = 0; l < 27; ++l) {
            size += rack[l];
            if (l < 26 && rack[l]) available |= 1u << l;
        }
        offer('P', 0, 0);
        if (bag >= 7) exchanges(0, 0);
        for (horizontal = true;; horizontal = false) {
            for (fixed = 0; fixed < N; ++fixed) {
                if (empty && fixed != center) continue;
                for (int p = 0; p < N; ++p) {
                    const int r = horizontal ? fixed : p, c = horizontal ? p : fixed;
                    line[p] = board[r][c];
                    prepare(r, c, p, empty);
                }
                for (start = 0; start < N; ++start) {
                    if (start && line[start - 1] != '.') continue;
                    int anchor = start;
                    while (anchor < N && !squares[anchor].anchor && anchor - start < size) ++anchor;
                    if (anchor == N || !squares[anchor].anchor) continue;
                    if (anchor - start >= size && line[anchor] == '.') continue;
                    extend(start, 0, 0, false, 0, 1, 0, available);
                }
            }
            if (!horizontal || empty) break;
        }
        for (Move &move : best) if (move.action == 'X') move.score = 0;
        return std::move(best);
    }
};

int tilePoints(const Rack &rack) {
    int total = 0;
    for (int l = 0; l < 27; ++l) total += rack[l] * points[l];
    return total;
}

int rackSize(const Rack &rack) {
    int size = 0;
    for (int n : rack) size += n;
    return size;
}

void drawTiles(Rack &rack, std::string &pool, int &draw, const Move &move, std::mt19937 &rng) {
    if (move.action == 'P') return;
    while (draw < static_cast<int>(pool.size()) && rackSize(rack) < 7)
        ++rack[tile(pool[draw++])];
    if (move.action == 'X') {
        pool += move.tiles;
        std::shuffle(pool.begin() + draw, pool.end(), rng);
    }
}

constexpr double MAX_SECONDS = 30;

Move choose(const Dictionary &dict, const Board &board, const Rack &rack, const std::string &unseen,
            int bag, int samples, std::mt19937 &rng, double seconds = MAX_SECONDS) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::duration<double>(std::min(seconds, MAX_SECONDS));
    auto candidates = Generator(dict, board, rack, bag, bag == 0 ? tilePoints(rackOf(unseen)) : 0,
                                samples ? 24 : 1).generate();
    if (!samples || candidates.size() == 1) return candidates.front();
    const int opponentSize = static_cast<int>(unseen.size()) - bag;
    std::vector<double> total(candidates.size());
    std::vector<Board> boards;
    for (const auto &candidate : candidates) boards.push_back(candidate.played(board));
    std::vector<std::size_t> active;
    for (std::size_t j = 0; j < candidates.size(); ++j) active.push_back(j);
    const auto rank = [&](std::size_t a, std::size_t b) { return total[a] > total[b]; };
    std::string sampled = unseen;
    for (int64_t i = 0; i < (bag ? 3LL * samples : 1); ++i) {
        if (bag) std::shuffle(sampled.begin(), sampled.end(), rng);
        const Rack opponent = rackOf(std::string_view(sampled).substr(0, opponentSize));
        const auto exchangeSeed = rng();
        for (std::size_t j : active) {
            const auto &candidate = candidates[j];
            Rack ours = candidate.leave(rack);
            int draw = opponentSize;
            int remaining = bag;
            if (candidate.action == 'M' && rackSize(ours) == 0 && !remaining) {
                total[j] += candidate.score + 2 * tilePoints(opponent);
                continue;
            }
            std::string pool = sampled;
            std::mt19937 exchangeRng(exchangeSeed);
            drawTiles(ours, pool, draw, candidate, exchangeRng);
            remaining = static_cast<int>(pool.size()) - draw;
            auto reply = Generator(dict, boards[j], opponent, remaining, tilePoints(ours), 1).generate().front();
            Rack theirLeave = reply.leave(opponent);
            if (reply.action == 'M' && rackSize(theirLeave) == 0 && !remaining) {
                total[j] += candidate.score - reply.score - 2 * tilePoints(ours);
                continue;
            }
            drawTiles(theirLeave, pool, draw, reply, exchangeRng);
            remaining = static_cast<int>(pool.size()) - draw;
            auto follow = Generator(dict, reply.played(boards[j]), ours, remaining, tilePoints(theirLeave), 1).generate().front();
            const bool goesOut = !remaining && follow.action == 'M' && rackSize(follow.leave(ours)) == 0;
            const double next = goesOut ? follow.equity :
                bag == 0 ? follow.equity - leaveValue(theirLeave, 0) :
                0.72 * follow.equity - 0.42 * leaveValue(theirLeave, bag);
            total[j] += candidate.score - reply.score + next + (bag ? 0.15 * (candidate.equity - candidate.score) : 0);
        }
        if (std::chrono::steady_clock::now() >= deadline) break;
        const std::size_t keep = i + 1 == samples ? 10 : i + 1 == 2LL * samples ? 4 : active.size();
        if (keep < active.size()) {
            std::stable_sort(active.begin(), active.end(), rank);
            active.resize(keep);
        }
    }
    return candidates[*std::min_element(active.begin(), active.end(), rank)];
}
} // namespace scrabble

#ifndef SCRABBLE_TEST
int main(int argc, char **argv) {
    using namespace scrabble;
    try {
        if (argc != 3 && argc != 4) throw std::runtime_error("usage: engine WORD_LIST SAMPLES [SECONDS]");
        std::ifstream input(argv[1]);
        Dictionary dict;
        for (std::string word; input >> word;) dict.add(word);
        if (dict.nodes.size() == 1) throw std::runtime_error("empty or unreadable word list");
        int samples = std::stoi(argv[2]);
        if (samples < 0) throw std::runtime_error("SAMPLES must be nonnegative");
        const double seconds = argc == 4 ? std::stod(argv[3]) : MAX_SECONDS;
        if (!(seconds >= 0)) throw std::runtime_error("SECONDS must be nonnegative");
        std::mt19937 rng(915763);
        for (int bag; std::cin >> bag;) {
            std::string rack, unseen;
            Board board;
            std::cin >> rack >> unseen;
            if (unseen == "-") unseen.clear();
            for (auto &row : board) std::cin >> row;
            if (!std::cin || !std::all_of(board.begin(), board.end(), [](const auto &row) { return row.size() == N; }) ||
                bag < 0 || unseen.size() < static_cast<std::size_t>(bag)) throw std::runtime_error("invalid board state");
            Move move = choose(dict, board, rackOf(rack), unseen, bag, samples, rng, seconds);
            std::cout << move.action << ' ' << move.row << ' ' << move.col << ' ' << (move.horizontal ? 'H' : 'V')
                      << ' ' << (move.tiles.empty() ? "-" : move.tiles) << ' ' << move.score << std::endl;
        }
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
#endif
