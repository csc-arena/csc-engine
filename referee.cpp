#include "datamanager.h"
#include "game.h"
#include "gameparameters.h"
#include "lexiconparameters.h"
#include "preendgame.h"
#include "resolvent.h"
#include "searchaudit.h"
#include "strategyparameters.h"
#include "test/trademarkedboards.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
using namespace Quackle;

void exportWords(const LexiconParameters &lexicon, unsigned index, const std::string &prefix) {
    for (;; ++index) {
        unsigned child;
        Letter code;
        bool terminal, last, british;
        int playability;
        lexicon.dawgAt(index, child, code, terminal, last, british, playability);
        const auto word = prefix + char('A' + code - QUACKLE_FIRST_LETTER);
        if (terminal) std::cout << word << '\n';
        if (child) exportWords(lexicon, child, word);
        if (last) return;
    }
}

template <typename Tiles>
std::string visible(const Tiles &tiles) {
    return QUACKLE_ALPHABET_PARAMETERS->userVisible(tiles);
}

void writeBoard(std::ostream &out, const Board &board) {
    for (int row = 0; row < 15; ++row) {
        for (int col = 0; col < 15; ++col) {
            const auto code = board.letter(row, col);
            if (!QUACKLE_ALPHABET_PARAMETERS->isSomeLetter(code)) out << '.';
            else {
                const char letter = 'A' + QUACKLE_ALPHABET_PARAMETERS->clearBlankness(code) - QUACKLE_FIRST_LETTER;
                out << (board.isBlank(row, col) ? char(std::tolower(letter)) : letter);
            }
        }
        out << '\n';
    }
}

Move askEngine(const GamePosition &position) {
    std::cout << position.bag().size() << ' ' << visible(position.currentPlayer().rack().tiles()) << ' ';
    auto unseen = visible(position.unseenBag().tiles());
    std::sort(unseen.begin(), unseen.end());
    std::cout << (unseen.empty() ? "-" : unseen) << '\n';
    writeBoard(std::cout, position.board());
    std::cout.flush();
    char action, direction;
    int row, col, score;
    std::string raw;
    if (!(std::cin >> action >> row >> col >> direction >> raw >> score))
        throw std::runtime_error("engine did not return a move");
    LetterString tiles;
    Move move = Move::createPassMove();
    if (action == 'M' || action == 'X') {
        for (const char c : raw) {
            if (c == '.' && action == 'M') tiles += QUACKLE_PLAYED_THRU_MARK;
            else if (c == '?' && action == 'X') tiles += QUACKLE_BLANK_MARK;
            else if (c >= 'A' && c <= 'Z') tiles += c - 'A' + QUACKLE_FIRST_LETTER;
            else if (c >= 'a' && c <= 'z' && action == 'M')
                tiles += QUACKLE_ALPHABET_PARAMETERS->setBlankness(c - 'a' + QUACKLE_FIRST_LETTER);
            else throw std::runtime_error("invalid engine tile");
        }
        if (action == 'X') move = Move::createExchangeMove(tiles, false);
        else {
            const bool horizontal = direction == 'H';
            if ((!horizontal && direction != 'V') || row < 0 || col < 0 || row >= 15 || col >= 15 ||
                tiles.size() > static_cast<std::size_t>(15 - (horizontal ? col : row)))
                throw std::runtime_error("placement is outside the board");
            move = Move::createPlaceMove(row, col, horizontal, tiles);
        }
    } else if (action != 'P') throw std::runtime_error("unknown engine action");
    move.score = score;
    return move;
}

class NullOutput : public std::streambuf {
    int overflow(int ch) override { return traits_type::not_eof(ch); }
};

Move opponentMove(TorontoPlayer &champion, const GamePosition &position, int turn, std::ostream &log) {
    NullOutput sink;
    struct RestoreOutput {
        std::streambuf *previous;
        ~RestoreOutput() { std::cout.rdbuf(previous); }
    } restore{std::cout.rdbuf(&sink)};
    searchAudit = {};
    const auto start = std::chrono::steady_clock::now();
    champion.setPosition(position);
    auto move = champion.move();
    const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start).count();
    const int bag = position.bag().size();
    const char *phase = bag == 0 ? "endgame" :
        bag <= Preendgame::maximumTilesInBagToEngage() ? "preendgame" : "midgame";
    log << "#note Quackle search turn=" << turn << " phase=" << phase << " bag=" << bag
        << " wall_ms=" << milliseconds << " simulations=" << searchAudit.simulations
        << " midgame_candidates=" << searchAudit.midgameCandidates
        << " simulated_candidates=" << searchAudit.simulatedCandidates
        << " max_simulation_plies=" << searchAudit.maxPlies
        << " preendgame_cases=" << searchAudit.preendgameCases
        << " endgame_candidates=" << searchAudit.endgameCandidates
        << " endgame_plies=" << searchAudit.endgamePlies << std::endl;
    return move;
}

const char *nickname(int id, int engineId) {
    return id == engineId ? "Engine" : "Quackle";
}

std::array<int, 2> finishGame(const GamePosition &position, const std::array<int, 2> &turnScores,
                              int engineId, std::ostream &log) {
    const int lastPlayer = position.currentPlayer().id();
    const auto &lastMove = position.moveMade();
    const bool playedOut = position.bag().empty() && position.currentPlayer().rack().empty();
    std::array<int, 2> finalScores{};
    for (const auto &player : position.endgameAdjustedScores())
        finalScores[player.id()] = player.score();

    if (playedOut && !lastMove.tiles().empty()) {
        log << '>' << nickname(lastPlayer, engineId) << ": (" << visible(lastMove.tiles()) << ") +"
            << finalScores[lastPlayer] - turnScores[lastPlayer] << ' ' << finalScores[lastPlayer] << '\n';
    }
    for (const auto &player : position.players()) {
        const int id = player.id();
        const int delta = finalScores[id] - turnScores[id];
        if (delta < 0) {
            const auto rack = visible(player.rack().alphaTiles());
            log << '>' << nickname(id, engineId) << ": " << rack << " (" << rack << ") "
                << delta << ' ' << finalScores[id] << '\n';
        }
    }
    return finalScores;
}

void publish(const std::string &path, const GamePosition &position, int engineId, int turns,
             const std::array<int, 2> &scores) {
    if (path.empty()) return;
    const auto temporary = path + ".tmp";
    std::ofstream frame(temporary);
    frame << turns << ' ' << position.bag().size() << ' '
          << (position.gameOver() ? "Final" : nickname(position.currentPlayer().id(), engineId)) << '\n';
    for (const int id : {engineId, 1 - engineId})
        frame << scores[id] << ' ' << visible(position.players()[id].rack().alphaTiles()) << '\n';
    writeBoard(frame, position.board());
    frame.close();
    if (!frame) throw std::runtime_error("cannot write spectator state");
    std::filesystem::rename(temporary, path);
}

void run(DataManager &data, const std::string &lexicon, unsigned seed, bool engineStarts, const char *path,
         const std::string &spectator, int pauseMs) {
    data.setBackupLexicon("default_english");
    data.strategyParameters()->initialize(lexicon);
    data.seedRandomNumbers(seed);
    TorontoPlayer champion;
    champion.setThreadCount(Simulator::recommendedThreadCount(ThreadQoS::Performance), ThreadQoS::Performance);
    const Player engine("Independent Engine", Player::HumanPlayerType, 0);
    const Player quackle(champion.name(), Player::HumanPlayerType, 1);
    PlayerList players;
    players.push_back(engineStarts ? engine : quackle);
    players.push_back(engineStarts ? quackle : engine);
    Game game;
    game.setPlayers(players);
    game.addPosition();
    const int engineId = engineStarts ? 0 : 1;

    std::ofstream log(path);
    if (!log) throw std::runtime_error("cannot open game log");
    const char *rules = data.parameters()->transferUnplayedTilePoints() ? "WESPA" : "NASPA";
    log << "#character-encoding UTF-8\n"
        << "#player1 " << (engineStarts ? "Engine Independent Engine" : "Quackle " + champion.name()) << '\n'
        << "#player2 " << (engineStarts ? "Quackle " + champion.name() : "Engine Independent Engine") << '\n'
        << "#description " << lexicon << "; seed " << seed << "; " << rules
        << " rules; starter " << nickname(0, engineId) << '\n'
        << "#note Opening racks seat1=" << visible(game.currentPosition().players()[0].rack().alphaTiles())
        << " seat2=" << visible(game.currentPosition().players()[1].rack().alphaTiles()) << '\n'
        << "#note Quackle player=TorontoPlayer id=" << champion.id()
        << " budget_s=" << champion.parameters().secondsPerTurn << " threads=" << champion.threadCount()
        << " qos=performance gaddag=loaded gaddag_nodes=" << data.lexiconParameters()->gaddagNodeCount()
        << " lexicon_hash=" << data.lexiconParameters()->hashString(false) << std::endl;
    std::array<int, 2> finalTurnScores{};
    int turns = 0;
    while (!game.currentPosition().gameOver()) {
        publish(spectator, game.currentPosition(), engineId, turns, finalTurnScores);
        if (pauseMs) std::this_thread::sleep_for(std::chrono::milliseconds(pauseMs));
        if (++turns > 200) throw std::runtime_error("game failed to finish within 200 turns");
        auto &position = game.currentPosition();
        const Player player = position.currentPlayer();
        // Keep Quackle's thread-local search RNG separate from the paired tile-draw RNG.
        Move move = player.id() == engineId ? askEngine(position) : std::async(std::launch::async, [&] {
            return opponentMove(champion, position, turns, log);
        }).get();
        const int validity = position.validateMove(move);
        const int refereeScore = position.calculateScore(move);
        if (validity || move.score != refereeScore)
            throw std::runtime_error("invalid move by " + player.name() + ": " + move.toString() +
                " flags=" + std::to_string(validity) + " move score=" + std::to_string(move.score) +
                " referee score=" + std::to_string(refereeScore));
        finalTurnScores[player.id()] = player.score() + move.effectiveScore();
        log << '>' << nickname(player.id(), engineId) << ": " << visible(player.rack().alphaTiles())
            << ' ' << move.toString() << " +" << move.effectiveScore() << ' ' << finalTurnScores[player.id()] << std::endl;
        game.commitMove(move);
    }
    const auto finalScores = finishGame(game.currentPosition(), finalTurnScores, engineId, log);
    log.flush();
    if (!log) throw std::runtime_error("cannot write game log");
    publish(spectator, game.currentPosition(), engineId, turns, finalScores);
    std::cout << "RESULT " << finalScores[engineId] << ' ' << finalScores[1 - engineId] << ' ' << turns << std::endl;
}
} // namespace

#ifndef SCRABBLE_REFEREE_TEST
int main(int argc, char **argv) {
    try {
        if (argc != 4 && argc != 7 && argc != 9)
            throw std::runtime_error("usage: referee DATA LEXICON --words | referee DATA LEXICON SEED ENGINE_STARTS LOG RULES [FRAME PAUSE_MS]");
        DataManager data;
        data.setBoardParameters(new ScrabbleBoard);
        data.setAppDataDirectory(argv[1]);
        const std::string lexicon = argv[2];
        auto &dictionary = *data.lexiconParameters();
        dictionary.loadDawg(std::string(argv[1]) + "/lexica/" + lexicon + ".dawg");
        if (!dictionary.hasDawg()) throw std::runtime_error("lexicon failed to load");
        if (argc == 4) {
            if (std::string(argv[3]) != "--words") throw std::runtime_error("expected --words");
            exportWords(dictionary, 1, "");
        } else {
            const auto gaddag = std::string(argv[1]) + "/lexica/" + lexicon + ".gaddag";
            dictionary.loadGaddag(gaddag);
            if (!dictionary.hasGaddag()) throw std::runtime_error("matching GADDAG required for benchmark");
            const std::string rules = argv[6];
            if (rules != "wespa" && rules != "naspa") throw std::runtime_error("rules must be wespa or naspa");
            data.parameters()->setTransferUnplayedTilePoints(rules == "wespa");
            const int pauseMs = argc == 9 ? std::stoi(argv[8]) : 0;
            if (pauseMs < 0) throw std::runtime_error("PAUSE_MS must be nonnegative");
            run(data, lexicon, std::stoul(argv[3]), std::string(argv[4]) == "1", argv[5],
                argc == 9 ? argv[7] : "", pauseMs);
        }
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
#endif
