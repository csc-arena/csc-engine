#define SCRABBLE_REFEREE_TEST
#include "referee.cpp"

#include <cassert>
#include <sstream>

int main() {
    DataManager data;
    data.setBoardParameters(new ScrabbleBoard);
    const Letter t = QUACKLE_FIRST_LETTER + ('T' - 'A');
    const Letter a = QUACKLE_FIRST_LETTER;
    const LetterString stuck(1, t);
    const LetterString played(1, a);
    const std::array<int, 2> turnScores{439, 409};
    PlayerList players;
    players.push_back(Player("Engine", Player::HumanPlayerType, 0));
    players.push_back(Player("Quackle", Player::HumanPlayerType, 1));
    players[0].setRack(stuck);
    players[0].setScore(turnScores[0]);
    players[1].setRack(played);
    players[1].setScore(turnScores[1] - 1);

    GamePosition position(players);
    position.setCurrentPlayer(1);
    position.setBag(Bag(LetterString{}));
    auto move = Move::createPlaceMove(7, 7, true, played);
    move.score = 1;
    position.setMoveMade(move);
    position.incrementTurn();
    assert(position.gameOver());
    std::ostringstream log;
    assert((finishGame(position, turnScores, log) == std::array{438, 411}));
    assert(log.str() == ">Quackle: (T) +2 411\n>Engine: T (T) -1 438\n");

    players[1].setScore(turnScores[1]);
    GamePosition passedOut(players);
    passedOut.setCurrentPlayer(1);
    passedOut.setBag(Bag(LetterString{}));
    passedOut.makeMove(move, false);
    for (int n = 0; n < 6; ++n) {
        passedOut.setMoveMade(Move::createPassMove());
        passedOut.incrementTurn();
    }
    assert(passedOut.gameOver());
    log.str("");
    assert((finishGame(passedOut, turnScores, log) == std::array{438, 408}));
    assert(log.str() == ">Engine: T (T) -1 438\n>Quackle: A (A) -1 408\n");
    std::cout << "Referee rack adjustment tests passed\n";
}
