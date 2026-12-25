#define SCRABBLE_TEST
#include "engine.cpp"

#include <cassert>

using namespace scrabble;

int main() {
    Board board;
    board.fill(std::string(N, '.'));
    Dictionary dict;
    for (const auto word : {"AT", "ATS", "BAT", "CAB", "CAT", "CATS", "TA", "SCANNER"}) dict.add(word);

    const auto bingo = Generator(dict, board, rackOf("SCANNER"), 86, 0, 1).generate().front();
    assert(bingo.action == 'M' && bingo.tiles == "SCANNER");
    assert(bingo.row == 7 && bingo.col <= 7 && bingo.col + 7 > 7 && bingo.score == 74);

    board[7][6] = 'A';
    board[7][7] = 'T';
    const auto candidates = Generator(dict, board, rackOf("ABC?"), 0, 0, 256).generate();
    auto contains = [&candidates](int row, int col, bool horizontal, std::string_view tiles, int score) {
        return std::any_of(candidates.begin(), candidates.end(), [&](const Move &move) {
            return move.action == 'M' && move.row == row && move.col == col &&
                   move.horizontal == horizontal && move.tiles == tiles && move.score == score;
        });
    };
    assert(contains(7, 5, true, "B..", 5));
    assert(contains(7, 6, true, "..s", 2));
    assert(contains(6, 4, true, "CAt", 5));
    assert(!contains(6, 4, true, "CAB", 11));

    board[7][6] = 'a';
    const auto zero = Generator(dict, board, rackOf("B"), 0, 0, 1).generate().front();
    assert(zero.action == 'M' && zero.score == 4);
    assert(zero.played(board)[7][6] == 'a');
    assert(rackSize(zero.leave(rackOf("B"))) == 0);

    const Rack bad = rackOf("QQQVVVV");
    const auto exchange = Generator(dict, board, bad, 7, 0, 1).generate().front();
    assert(exchange.action == 'X' && exchange.tiles == "QQQVVVV" && exchange.score == 0);
    assert(Generator(dict, board, bad, 6, 0, 1).generate().front().action == 'P');

    std::mt19937 rng(1);
    const auto sampled = choose(dict, board, rackOf("QQQVVVV"), "AABCSTUVV", 7, 4, rng);
    assert(sampled.action == 'X' || sampled.action == 'P');

    const auto started = std::chrono::steady_clock::now();
    const auto hurried = choose(dict, board, rackOf("ABCSTA?"), "AABCSTUVV", 2, 1000000, rng, 0.05);
    assert(hurried.action == 'M');
    assert(std::chrono::steady_clock::now() - started < std::chrono::seconds(5));

    std::string pool = "CDEFGHI";
    int draw = 0;
    auto leave = rackOf("AABBBB");
    Move oneTileExchange;
    oneTileExchange.action = 'X';
    oneTileExchange.tiles = "A";
    drawTiles(leave, pool, draw, oneTileExchange, rng);
    assert(leave == rackOf("AABBBBC") && draw == 1);
    auto remaining = pool.substr(draw);
    std::sort(remaining.begin(), remaining.end());
    assert(remaining == "ADEFGHI");
    drawTiles(leave, pool, draw, Move{}, rng);
    assert(leave == rackOf("AABBBBC") && draw == 1);
    std::cout << "Independent engine tests passed\n";
}
