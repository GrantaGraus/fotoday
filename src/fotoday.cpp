#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <limits>
#include <mutex>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace fotoday {

constexpr int EMPTY = 0;
constexpr int PAWN = 1;
constexpr int KNIGHT = 2;
constexpr int BISHOP = 3;
constexpr int ROOK = 4;
constexpr int QUEEN = 5;
constexpr int KING = 6;
constexpr int INF = 32000;
constexpr int MATE = 30000;
constexpr int MAX_PLY = 96;
constexpr int TT_BITS = 20;
constexpr int TT_SIZE = 1 << TT_BITS;
constexpr const char* ENGINE_VERSION = "2.0.0-dev";

constexpr int WK = 1, WQ = 2, BK = 4, BQ = 8;
constexpr int FLAG_EP = 1;
constexpr int FLAG_CASTLE = 2;

inline int colorOf(int p) { return (p > 0) - (p < 0); }
inline int typeOf(int p) { return std::abs(p); }
inline int fileOf(int sq) { return sq & 7; }
inline int rankOf(int sq) { return sq >> 3; }
inline bool onBoard(int sq) { return sq >= 0 && sq < 64; }
inline int makePiece(int color, int type) { return color * type; }

std::string squareName(int sq) {
    if (!onBoard(sq)) return "??";
    std::string s;
    s += char('a' + fileOf(sq));
    s += char('1' + rankOf(sq));
    return s;
}

int parseSquare(const std::string& s) {
    if (s.size() != 2 || s[0] < 'a' || s[0] > 'h' || s[1] < '1' || s[1] > '8') return -1;
    return (s[1] - '1') * 8 + (s[0] - 'a');
}

struct Move {
    int from = -1;
    int to = -1;
    int promo = 0;
    int flags = 0;

    bool operator==(const Move& other) const {
        return from == other.from && to == other.to && promo == other.promo && flags == other.flags;
    }
};

std::string moveToUci(const Move& m) {
    if (m.from < 0 || m.to < 0) return "0000";
    std::string s = squareName(m.from) + squareName(m.to);
    if (m.promo) {
        const char chars[] = " pnbrqk";
        s += chars[m.promo];
    }
    return s;
}

struct Position {
    // Piece codes are limited to -6..+6, so 8-bit storage is sufficient.
    // This halves or better the footprint of every copied search position.
    std::array<int8_t, 64> board{};
    int side = 1;                 // White = +1, Black = -1
    int castling = WK | WQ | BK | BQ;
    int ep = -1;
    int halfmove = 0;
    int fullmove = 1;
    std::array<uint64_t, 2> occupancy{}; // White and black occupancy bitboards.
    // Piece-type masks use indices PAWN..KING; index zero is unused.
    std::array<std::array<uint64_t, 7>, 2> pieceBoards{};
    std::array<int8_t, 2> kingSquares{{-1, -1}};
    uint64_t hashKey = 0;         // Incrementally maintained raw Zobrist key.
};

static_assert(sizeof(Position) <= 256, "Position should remain cache-conscious");

struct UndoState {
    int8_t movingPiece = EMPTY;
    int8_t capturedPiece = EMPTY;
    int captureSquare = -1;
    int previousSide = 1, previousCastling = 0, previousEp = -1;
    int previousHalfmove = 0, previousFullmove = 1;
    uint64_t previousHashKey = 0;
};
static_assert(sizeof(UndoState) <= 64, "Undo record should remain compact");

void initializePositionCaches(Position& p);
uint64_t recomputePositionHash(const Position& p);
uint64_t updatePositionHash(uint64_t beforeHash, int beforeSide, int beforeCastling, int beforeEp,
                            const Position& after, const Move& move, int moving, int captured);
void makeMoveInPlace(Position& p, const Move& m, UndoState& undo);
void unmakeMoveInPlace(Position& p, const Move& m, const UndoState& undo);

int kingSquare(const Position& p, int color) {
    return static_cast<int>(p.kingSquares[color == 1 ? 0 : 1]);
}

bool isSquareAttackedReference(const Position& p, int target, int byColor) {
    if (!onBoard(target)) return false;
    const int tf = fileOf(target), tr = rankOf(target);

    // Pawn attackers.
    const int pawnRank = tr - byColor;
    if (pawnRank >= 0 && pawnRank < 8) {
        for (int df : {-1, 1}) {
            const int f = tf + df;
            if (f < 0 || f >= 8) continue;
            const int from = pawnRank * 8 + f;
            if (p.board[from] == makePiece(byColor, PAWN)) return true;
        }
    }

    // Knights.
    static constexpr int knightDf[8] = {1, 2, 2, 1, -1, -2, -2, -1};
    static constexpr int knightDr[8] = {2, 1, -1, -2, -2, -1, 1, 2};
    for (int i = 0; i < 8; ++i) {
        const int f = tf + knightDf[i], r = tr + knightDr[i];
        if (f >= 0 && f < 8 && r >= 0 && r < 8 && p.board[r * 8 + f] == makePiece(byColor, KNIGHT)) return true;
    }

    // Kings.
    for (int df = -1; df <= 1; ++df) for (int dr = -1; dr <= 1; ++dr) {
        if (!df && !dr) continue;
        const int f = tf + df, r = tr + dr;
        if (f >= 0 && f < 8 && r >= 0 && r < 8 && p.board[r * 8 + f] == makePiece(byColor, KING)) return true;
    }

    // Sliding pieces, looking outward from the target.
    static constexpr int dirs[8][2] = {
        {1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1}
    };
    for (int d = 0; d < 8; ++d) {
        const bool diagonal = d >= 4;
        int f = tf + dirs[d][0], r = tr + dirs[d][1];
        while (f >= 0 && f < 8 && r >= 0 && r < 8) {
            const int piece = p.board[r * 8 + f];
            if (piece != EMPTY) {
                if (colorOf(piece) == byColor) {
                    const int type = typeOf(piece);
                    if (type == QUEEN || (diagonal && type == BISHOP) || (!diagonal && type == ROOK)) return true;
                }
                break;
            }
            f += dirs[d][0]; r += dirs[d][1];
        }
    }
    return false;
}

int pieceValue(int type);

int countAttackersReference(const Position& p, int target, int byColor, int* leastValue = nullptr) {
    if (leastValue) *leastValue = INF;
    if (!onBoard(target)) return 0;
    const int tf = fileOf(target), tr = rankOf(target);
    int count = 0;

    // Pawn attackers.
    const int pawnRank = tr - byColor;
    if (pawnRank >= 0 && pawnRank < 8) {
        for (int df : {-1, 1}) {
            const int f = tf + df;
            if (f >= 0 && f < 8 && p.board[pawnRank * 8 + f] == makePiece(byColor, PAWN)) {
                ++count;
                if (leastValue) *leastValue = std::min(*leastValue, pieceValue(PAWN));
            }
        }
    }

    // Knights and king.
    static constexpr int knightDf[8] = {1, 2, 2, 1, -1, -2, -2, -1};
    static constexpr int knightDr[8] = {2, 1, -1, -2, -2, -1, 1, 2};
    for (int i = 0; i < 8; ++i) {
        const int f = tf + knightDf[i], r = tr + knightDr[i];
        if (f >= 0 && f < 8 && r >= 0 && r < 8 && p.board[r * 8 + f] == makePiece(byColor, KNIGHT)) {
            ++count;
            if (leastValue) *leastValue = std::min(*leastValue, pieceValue(KNIGHT));
        }
    }
    for (int df = -1; df <= 1; ++df) for (int dr = -1; dr <= 1; ++dr) {
        if (!df && !dr) continue;
        const int f = tf + df, r = tr + dr;
        if (f >= 0 && f < 8 && r >= 0 && r < 8 && p.board[r * 8 + f] == makePiece(byColor, KING)) {
            ++count;
            if (leastValue) *leastValue = std::min(*leastValue, 20000);
        }
    }

    // The first occupied square on each ray is the only possible sliding attacker.
    static constexpr int dirs[8][2] = {
        {1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1}
    };
    for (int d = 0; d < 8; ++d) {
        const bool diagonal = d >= 4;
        int f = tf + dirs[d][0], r = tr + dirs[d][1];
        while (f >= 0 && f < 8 && r >= 0 && r < 8) {
            const int pc = p.board[r * 8 + f];
            if (pc != EMPTY) {
                if (colorOf(pc) == byColor) {
                    const int type = typeOf(pc);
                    if (type == QUEEN || (diagonal && type == BISHOP) || (!diagonal && type == ROOK)) {
                        ++count;
                        if (leastValue) *leastValue = std::min(*leastValue, pieceValue(type));
                    }
                }
                break;
            }
            f += dirs[d][0];
            r += dirs[d][1];
        }
    }
    return count;
}

// Precomputed source-square masks for leaper attacks. The original mailbox
// routines above remain available as a deliberately simple differential oracle.
struct AttackMasks {
    std::array<std::array<uint64_t, 64>, 2> pawnAttackers{};
    std::array<uint64_t, 64> knightAttackers{};
    std::array<uint64_t, 64> kingAttackers{};

    AttackMasks() {
        static constexpr int knightDf[8] = {1, 2, 2, 1, -1, -2, -2, -1};
        static constexpr int knightDr[8] = {2, 1, -1, -2, -2, -1, 1, 2};
        for (int target = 0; target < 64; ++target) {
            const int tf = fileOf(target), tr = rankOf(target);
            for (int colorIndex = 0; colorIndex < 2; ++colorIndex) {
                const int color = colorIndex == 0 ? 1 : -1;
                const int sourceRank = tr - color;
                if (sourceRank >= 0 && sourceRank < 8) {
                    for (int df : {-1, 1}) {
                        const int sourceFile = tf + df;
                        if (sourceFile >= 0 && sourceFile < 8)
                            pawnAttackers[colorIndex][target] |= 1ULL << (sourceRank * 8 + sourceFile);
                    }
                }
            }
            for (int i = 0; i < 8; ++i) {
                const int f = tf + knightDf[i], r = tr + knightDr[i];
                if (f >= 0 && f < 8 && r >= 0 && r < 8)
                    knightAttackers[target] |= 1ULL << (r * 8 + f);
            }
            for (int df = -1; df <= 1; ++df) for (int dr = -1; dr <= 1; ++dr) {
                if (!df && !dr) continue;
                const int f = tf + df, r = tr + dr;
                if (f >= 0 && f < 8 && r >= 0 && r < 8)
                    kingAttackers[target] |= 1ULL << (r * 8 + f);
            }
        }
    }
};

const AttackMasks& attackMaskTable() {
    static const AttackMasks masks;
    return masks;
}

bool isSquareAttacked(const Position& p, int target, int byColor) {
    if (!onBoard(target)) return false;
    const int colorIndex = byColor == 1 ? 0 : 1;
    const AttackMasks& masks = attackMaskTable();
    if (p.pieceBoards[colorIndex][PAWN] & masks.pawnAttackers[colorIndex][target]) return true;
    if (p.pieceBoards[colorIndex][KNIGHT] & masks.knightAttackers[target]) return true;
    if (p.pieceBoards[colorIndex][KING] & masks.kingAttackers[target]) return true;

    const uint64_t occupied = p.occupancy[0] | p.occupancy[1];
    const uint64_t own = p.occupancy[colorIndex];
    static constexpr int dirs[8][2] = {
        {1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1}
    };
    for (int d = 0; d < 8; ++d) {
        const bool diagonal = d >= 4;
        int f = fileOf(target) + dirs[d][0];
        int r = rankOf(target) + dirs[d][1];
        while (f >= 0 && f < 8 && r >= 0 && r < 8) {
            const uint64_t bit = 1ULL << (r * 8 + f);
            if (occupied & bit) {
                if (own & bit) {
                    const uint64_t sliders = p.pieceBoards[colorIndex][QUEEN] |
                        (diagonal ? p.pieceBoards[colorIndex][BISHOP] : p.pieceBoards[colorIndex][ROOK]);
                    if (sliders & bit) return true;
                }
                break;
            }
            f += dirs[d][0];
            r += dirs[d][1];
        }
    }
    return false;
}

int countAttackers(const Position& p, int target, int byColor, int* leastValue = nullptr) {
    if (leastValue) *leastValue = INF;
    if (!onBoard(target)) return 0;
    const int colorIndex = byColor == 1 ? 0 : 1;
    const AttackMasks& masks = attackMaskTable();

    const uint64_t pawns = p.pieceBoards[colorIndex][PAWN] & masks.pawnAttackers[colorIndex][target];
    const uint64_t knights = p.pieceBoards[colorIndex][KNIGHT] & masks.knightAttackers[target];
    const uint64_t kings = p.pieceBoards[colorIndex][KING] & masks.kingAttackers[target];
    int count = __builtin_popcountll(pawns) + __builtin_popcountll(knights) + __builtin_popcountll(kings);
    if (leastValue) {
        if (pawns) *leastValue = std::min(*leastValue, pieceValue(PAWN));
        if (knights) *leastValue = std::min(*leastValue, pieceValue(KNIGHT));
        if (kings) *leastValue = std::min(*leastValue, 20000);
    }

    const uint64_t occupied = p.occupancy[0] | p.occupancy[1];
    const uint64_t own = p.occupancy[colorIndex];
    static constexpr int dirs[8][2] = {
        {1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1}
    };
    for (int d = 0; d < 8; ++d) {
        const bool diagonal = d >= 4;
        int f = fileOf(target) + dirs[d][0];
        int r = rankOf(target) + dirs[d][1];
        while (f >= 0 && f < 8 && r >= 0 && r < 8) {
            const uint64_t bit = 1ULL << (r * 8 + f);
            if (occupied & bit) {
                if (own & bit) {
                    int type = 0;
                    if (p.pieceBoards[colorIndex][QUEEN] & bit) type = QUEEN;
                    else if (diagonal && (p.pieceBoards[colorIndex][BISHOP] & bit)) type = BISHOP;
                    else if (!diagonal && (p.pieceBoards[colorIndex][ROOK] & bit)) type = ROOK;
                    if (type != 0) {
                        ++count;
                        if (leastValue) *leastValue = std::min(*leastValue, pieceValue(type));
                    }
                }
                break;
            }
            f += dirs[d][0];
            r += dirs[d][1];
        }
    }
    return count;
}

bool inCheck(const Position& p, int color) {
    const int k = kingSquare(p, color);
    return k < 0 || isSquareAttacked(p, k, -color);
}

void makeMoveInPlace(Position& p, const Move& m, UndoState& undo) {
    const int moving = p.board[m.from];
    const int captured = (m.flags & FLAG_EP) ? makePiece(-p.side, PAWN) : p.board[m.to];
    const int captureSquare = (m.flags & FLAG_EP) ? m.to - 8 * p.side : m.to;

    undo.movingPiece = static_cast<int8_t>(moving);
    undo.capturedPiece = static_cast<int8_t>(captured);
    undo.captureSquare = captured == EMPTY ? -1 : captureSquare;
    undo.previousSide = p.side;
    undo.previousCastling = p.castling;
    undo.previousEp = p.ep;
    undo.previousHalfmove = p.halfmove;
    undo.previousFullmove = p.fullmove;
    undo.previousHashKey = p.hashKey;

    p.board[m.from] = EMPTY;
    if (m.flags & FLAG_EP) p.board[captureSquare] = EMPTY;
    const int placedPiece = m.promo ? makePiece(p.side, m.promo) : moving;
    p.board[m.to] = static_cast<int8_t>(placedPiece);

    const int movingColorIndex = p.side == 1 ? 0 : 1;
    const int capturedColorIndex = 1 - movingColorIndex;
    const uint64_t fromBit = 1ULL << m.from;
    const uint64_t toBit = 1ULL << m.to;
    const int movingType = typeOf(moving);
    p.occupancy[movingColorIndex] &= ~fromBit;
    p.occupancy[movingColorIndex] |= toBit;
    p.pieceBoards[movingColorIndex][movingType] &= ~fromBit;
    p.pieceBoards[movingColorIndex][typeOf(placedPiece)] |= toBit;
    if (captured != EMPTY) {
        const uint64_t captureBit = 1ULL << captureSquare;
        p.occupancy[capturedColorIndex] &= ~captureBit;
        p.pieceBoards[capturedColorIndex][typeOf(captured)] &= ~captureBit;
    }
    if (movingType == KING) p.kingSquares[movingColorIndex] = static_cast<int8_t>(m.to);

    if (m.flags & FLAG_CASTLE) {
        const int rookFrom = m.to > m.from ? m.from + 3 : m.from - 4;
        const int rookTo = m.to > m.from ? m.from + 1 : m.from - 1;
        p.board[rookTo] = p.board[rookFrom];
        p.board[rookFrom] = EMPTY;
        const uint64_t rookFromBit = 1ULL << rookFrom;
        const uint64_t rookToBit = 1ULL << rookTo;
        p.occupancy[movingColorIndex] &= ~rookFromBit;
        p.occupancy[movingColorIndex] |= rookToBit;
        p.pieceBoards[movingColorIndex][ROOK] &= ~rookFromBit;
        p.pieceBoards[movingColorIndex][ROOK] |= rookToBit;
    }

    if (movingType == KING) p.castling &= (p.side == 1 ? ~(WK | WQ) : ~(BK | BQ));
    if (movingType == ROOK) {
        if (m.from == 0) p.castling &= ~WQ;
        if (m.from == 7) p.castling &= ~WK;
        if (m.from == 56) p.castling &= ~BQ;
        if (m.from == 63) p.castling &= ~BK;
    }
    if (typeOf(captured) == ROOK) {
        if (captureSquare == 0) p.castling &= ~WQ;
        if (captureSquare == 7) p.castling &= ~WK;
        if (captureSquare == 56) p.castling &= ~BQ;
        if (captureSquare == 63) p.castling &= ~BK;
    }

    p.ep = -1;
    if (movingType == PAWN && std::abs(m.to - m.from) == 16) p.ep = (m.to + m.from) / 2;
    if (movingType == PAWN || captured != EMPTY) p.halfmove = 0;
    else ++p.halfmove;
    if (undo.previousSide == -1) ++p.fullmove;
    p.side = -undo.previousSide;
    p.hashKey = updatePositionHash(undo.previousHashKey, undo.previousSide,
                                  undo.previousCastling, undo.previousEp,
                                  p, m, moving, captured);
}

void unmakeMoveInPlace(Position& p, const Move& m, const UndoState& undo) {
    if (m.flags & FLAG_CASTLE) {
        const int rookFrom = m.to > m.from ? m.from + 3 : m.from - 4;
        const int rookTo = m.to > m.from ? m.from + 1 : m.from - 1;
        p.board[rookFrom] = p.board[rookTo];
        p.board[rookTo] = EMPTY;
    }
    p.board[m.from] = undo.movingPiece;
    p.board[m.to] = EMPTY;
    if (undo.capturedPiece != EMPTY) p.board[undo.captureSquare] = undo.capturedPiece;
    p.side = undo.previousSide;
    p.castling = undo.previousCastling;
    p.ep = undo.previousEp;
    p.halfmove = undo.previousHalfmove;
    p.fullmove = undo.previousFullmove;
    const int movingColorIndex = undo.previousSide == 1 ? 0 : 1;
    const int capturedColorIndex = 1 - movingColorIndex;
    const int movingType = typeOf(undo.movingPiece);
    const int placedType = m.promo ? m.promo : movingType;
    const uint64_t fromBit = 1ULL << m.from;
    const uint64_t toBit = 1ULL << m.to;

    // Reverse the moving piece's destination/source masks.
    p.occupancy[movingColorIndex] &= ~toBit;
    p.occupancy[movingColorIndex] |= fromBit;
    p.pieceBoards[movingColorIndex][placedType] &= ~toBit;
    p.pieceBoards[movingColorIndex][movingType] |= fromBit;

    // Reverse the rook relocation for castling.
    if (m.flags & FLAG_CASTLE) {
        const int rookFrom = m.to > m.from ? m.from + 3 : m.from - 4;
        const int rookTo = m.to > m.from ? m.from + 1 : m.from - 1;
        const uint64_t rookFromBit = 1ULL << rookFrom;
        const uint64_t rookToBit = 1ULL << rookTo;
        p.occupancy[movingColorIndex] &= ~rookToBit;
        p.occupancy[movingColorIndex] |= rookFromBit;
        p.pieceBoards[movingColorIndex][ROOK] &= ~rookToBit;
        p.pieceBoards[movingColorIndex][ROOK] |= rookFromBit;
    }

    // Restore a captured unit, including the off-destination en-passant square.
    if (undo.capturedPiece != EMPTY) {
        const uint64_t captureBit = 1ULL << undo.captureSquare;
        const int capturedType = typeOf(undo.capturedPiece);
        p.occupancy[capturedColorIndex] |= captureBit;
        p.pieceBoards[capturedColorIndex][capturedType] |= captureBit;
    }
    if (movingType == KING) p.kingSquares[movingColorIndex] = static_cast<int8_t>(m.from);

    p.hashKey = undo.previousHashKey;
}

Position makeMove(const Position& p, const Move& m) {
    Position child = p;
    UndoState undo;
    makeMoveInPlace(child, m, undo);
    return child;
}

void addPawnMove(std::vector<Move>& moves, int from, int to, int flags, int color) {
    const int lastRank = color == 1 ? 7 : 0;
    if (rankOf(to) == lastRank) {
        for (int promo : {QUEEN, ROOK, BISHOP, KNIGHT}) moves.push_back({from, to, promo, flags});
    } else {
        moves.push_back({from, to, 0, flags});
    }
}

std::vector<Move> pseudoMoves(const Position& p) {
    std::vector<Move> moves;
    moves.reserve(64);
    const int color = p.side;
    auto add = [&](int from, int to, int flags = 0) {
        if (!onBoard(to)) return;
        const int target = p.board[to];
        if (colorOf(target) == color) return;
        if (typeOf(target) == KING) return; // Kings are never captured; checkmate ends the game.
        moves.push_back({from, to, 0, flags});
    };

    static constexpr int knightDf[8] = {1, 2, 2, 1, -1, -2, -2, -1};
    static constexpr int knightDr[8] = {2, 1, -1, -2, -2, -1, 1, 2};
    static constexpr int kingDirs[8][2] = {{1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1}};

    uint64_t ownPieces = p.occupancy[color == 1 ? 0 : 1];
    while (ownPieces) {
        const int from = __builtin_ctzll(ownPieces);
        ownPieces &= ownPieces - 1;
        const int piece = p.board[from];
        const int type = typeOf(piece), f = fileOf(from), r = rankOf(from);

        if (type == PAWN) {
            const int step = 8 * color;
            const int one = from + step;
            if (onBoard(one) && p.board[one] == EMPTY) {
                addPawnMove(moves, from, one, 0, color);
                const int startRank = color == 1 ? 1 : 6;
                const int two = from + 2 * step;
                if (r == startRank && p.board[two] == EMPTY) moves.push_back({from, two, 0, 0});
            }
            for (int df : {-1, 1}) {
                const int nf = f + df;
                if (nf < 0 || nf >= 8) continue;
                const int to = from + step + df;
                if (onBoard(to) && colorOf(p.board[to]) == -color && typeOf(p.board[to]) != KING) addPawnMove(moves, from, to, 0, color);
                else if (to == p.ep) moves.push_back({from, to, 0, FLAG_EP});
            }
        } else if (type == KNIGHT) {
            for (int i = 0; i < 8; ++i) {
                const int nf = f + knightDf[i], nr = r + knightDr[i];
                if (nf >= 0 && nf < 8 && nr >= 0 && nr < 8) add(from, nr * 8 + nf);
            }
        } else if (type == KING) {
            for (auto& d : kingDirs) {
                const int nf = f + d[0], nr = r + d[1];
                if (nf >= 0 && nf < 8 && nr >= 0 && nr < 8) add(from, nr * 8 + nf);
            }
            if (!inCheck(p, color)) {
                if (color == 1 && from == 4) {
                    if ((p.castling & WK) && p.board[5] == EMPTY && p.board[6] == EMPTY && p.board[7] == makePiece(1, ROOK) &&
                        !isSquareAttacked(p, 5, -1) && !isSquareAttacked(p, 6, -1)) moves.push_back({4, 6, 0, FLAG_CASTLE});
                    if ((p.castling & WQ) && p.board[1] == EMPTY && p.board[2] == EMPTY && p.board[3] == EMPTY && p.board[0] == makePiece(1, ROOK) &&
                        !isSquareAttacked(p, 3, -1) && !isSquareAttacked(p, 2, -1)) moves.push_back({4, 2, 0, FLAG_CASTLE});
                } else if (color == -1 && from == 60) {
                    if ((p.castling & BK) && p.board[61] == EMPTY && p.board[62] == EMPTY && p.board[63] == makePiece(-1, ROOK) &&
                        !isSquareAttacked(p, 61, 1) && !isSquareAttacked(p, 62, 1)) moves.push_back({60, 62, 0, FLAG_CASTLE});
                    if ((p.castling & BQ) && p.board[57] == EMPTY && p.board[58] == EMPTY && p.board[59] == EMPTY && p.board[56] == makePiece(-1, ROOK) &&
                        !isSquareAttacked(p, 59, 1) && !isSquareAttacked(p, 58, 1)) moves.push_back({60, 58, 0, FLAG_CASTLE});
                }
            }
        } else {
            const bool bishopLike = type == BISHOP || type == QUEEN;
            const bool rookLike = type == ROOK || type == QUEEN;
            if (bishopLike) {
                for (int df : {-1, 1}) for (int dr : {-1, 1}) {
                    int nf = f + df, nr = r + dr;
                    while (nf >= 0 && nf < 8 && nr >= 0 && nr < 8) {
                        const int to = nr * 8 + nf;
                        if (colorOf(p.board[to]) == color) break;
                        if (typeOf(p.board[to]) == KING && colorOf(p.board[to]) == -color) break;
                        moves.push_back({from, to, 0, 0});
                        if (p.board[to] != EMPTY) break;
                        nf += df; nr += dr;
                    }
                }
            }
            if (rookLike) {
                for (int df : {-1, 1}) {
                    int nf = f + df, nr = r;
                    while (nf >= 0 && nf < 8) {
                        const int to = nr * 8 + nf;
                        if (colorOf(p.board[to]) == color) break;
                        if (typeOf(p.board[to]) == KING && colorOf(p.board[to]) == -color) break;
                        moves.push_back({from, to, 0, 0});
                        if (p.board[to] != EMPTY) break;
                        nf += df;
                    }
                }
                for (int dr : {-1, 1}) {
                    int nf = f, nr = r + dr;
                    while (nr >= 0 && nr < 8) {
                        const int to = nr * 8 + nf;
                        if (colorOf(p.board[to]) == color) break;
                        if (typeOf(p.board[to]) == KING && colorOf(p.board[to]) == -color) break;
                        moves.push_back({from, to, 0, 0});
                        if (p.board[to] != EMPTY) break;
                        nr += dr;
                    }
                }
            }
        }
    }
    return moves;
}

std::vector<Move> legalMoves(const Position& p) {
    std::vector<Move> legal;
    const auto pseudo = pseudoMoves(p);
    legal.reserve(pseudo.size());
    Position child = p;
    for (const Move& m : pseudo) {
        UndoState undo;
        makeMoveInPlace(child, m, undo);
        const bool leavesKingSafe = !inCheck(child, p.side);
        unmakeMoveInPlace(child, m, undo);
        if (leavesKingSafe) legal.push_back(m);
    }
    return legal;
}

bool parseFen(const std::string& fen, Position& p, std::string& error) {
    std::istringstream in(fen);
    std::string placement, side, castling, ep, extra;
    int halfmove = 0, fullmove = 1;
    if (!(in >> placement >> side >> castling >> ep >> halfmove >> fullmove)) {
        error = "FEN must contain six fields";
        return false;
    }
    if (in >> extra) {
        error = "FEN must contain exactly six fields";
        return false;
    }

    p = Position{};
    p.halfmove = halfmove;
    p.fullmove = fullmove;
    p.castling = 0;
    int rank = 7, file = 0;
    bool previousWasDigit = false;
    int kingCounts[2] = {0, 0};

    for (char c : placement) {
        if (c == '/') {
            if (file != 8 || rank == 0) {
                error = "Invalid FEN board placement";
                return false;
            }
            --rank;
            file = 0;
            previousWasDigit = false;
            continue;
        }
        if (c >= '1' && c <= '8') {
            if (previousWasDigit) {
                error = "Adjacent empty-square counts are invalid in FEN";
                return false;
            }
            file += c - '0';
            if (file > 8) {
                error = "Invalid FEN rank";
                return false;
            }
            previousWasDigit = true;
            continue;
        }

        previousWasDigit = false;
        int type = 0;
        switch (std::tolower(static_cast<unsigned char>(c))) {
            case 'p': type = PAWN; break;
            case 'n': type = KNIGHT; break;
            case 'b': type = BISHOP; break;
            case 'r': type = ROOK; break;
            case 'q': type = QUEEN; break;
            case 'k': type = KING; break;
            default:
                error = "Unknown piece in FEN";
                return false;
        }
        if (file >= 8 || rank < 0) {
            error = "Invalid FEN square";
            return false;
        }
        const int color = std::isupper(static_cast<unsigned char>(c)) ? 1 : -1;
        if (type == PAWN && (rank == 0 || rank == 7)) {
            error = "FEN pawns cannot occupy the first or eighth rank";
            return false;
        }
        p.board[rank * 8 + file] = static_cast<int8_t>(makePiece(color, type));
        if (type == KING) ++kingCounts[color == 1 ? 0 : 1];
        ++file;
    }

    if (rank != 0 || file != 8) {
        error = "FEN board must contain eight complete ranks";
        return false;
    }
    if (kingCounts[0] != 1 || kingCounts[1] != 1) {
        error = "FEN must contain exactly one king of each color";
        return false;
    }

    if (side == "w") p.side = 1;
    else if (side == "b") p.side = -1;
    else {
        error = "Invalid FEN side to move";
        return false;
    }

    if (castling != "-") {
        for (char c : castling) {
            int right = 0;
            if (c == 'K') right = WK;
            else if (c == 'Q') right = WQ;
            else if (c == 'k') right = BK;
            else if (c == 'q') right = BQ;
            else {
                error = "Invalid FEN castling rights";
                return false;
            }
            if (p.castling & right) {
                error = "Duplicate FEN castling right";
                return false;
            }
            p.castling |= right;
        }
    }

    if (p.castling & WK) {
        if (p.board[4] != makePiece(1, KING) || p.board[7] != makePiece(1, ROOK)) {
            error = "White king-side castling right is inconsistent with the board";
            return false;
        }
    }
    if (p.castling & WQ) {
        if (p.board[4] != makePiece(1, KING) || p.board[0] != makePiece(1, ROOK)) {
            error = "White queen-side castling right is inconsistent with the board";
            return false;
        }
    }
    if (p.castling & BK) {
        if (p.board[60] != makePiece(-1, KING) || p.board[63] != makePiece(-1, ROOK)) {
            error = "Black king-side castling right is inconsistent with the board";
            return false;
        }
    }
    if (p.castling & BQ) {
        if (p.board[60] != makePiece(-1, KING) || p.board[56] != makePiece(-1, ROOK)) {
            error = "Black queen-side castling right is inconsistent with the board";
            return false;
        }
    }

    if (ep != "-") {
        p.ep = parseSquare(ep);
        const int expectedRank = p.side == 1 ? 5 : 2;
        if (p.ep < 0 || rankOf(p.ep) != expectedRank || p.board[p.ep] != EMPTY) {
            error = "Invalid FEN en-passant square";
            return false;
        }
        const int movedPawnSquare = p.ep - 8 * p.side;
        const int originSquare = p.ep + 8 * p.side;
        if (!onBoard(movedPawnSquare) || !onBoard(originSquare) ||
            p.board[movedPawnSquare] != makePiece(-p.side, PAWN) ||
            p.board[originSquare] != EMPTY) {
            error = "FEN en-passant square is inconsistent with the preceding double pawn move";
            return false;
        }
    } else {
        p.ep = -1;
    }

    if (p.halfmove < 0 || p.fullmove < 1) {
        error = "Invalid FEN move counters";
        return false;
    }

    // Build occupancy and king caches before validation uses kingSquare().
    initializePositionCaches(p);
    const int whiteKing = kingSquare(p, 1);
    const int blackKing = kingSquare(p, -1);
    if (std::abs(fileOf(whiteKing) - fileOf(blackKing)) <= 1 &&
        std::abs(rankOf(whiteKing) - rankOf(blackKing)) <= 1) {
        error = "FEN kings cannot occupy adjacent squares";
        return false;
    }
    return true;
}
const std::string START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

struct GameInput {
    Position start;
    Position current;
    std::vector<Move> moves;
    std::vector<Position> history;
};

bool parsePositionCommand(const std::string& command, GameInput& game, std::string& error) {
    // Parse into a temporary game so malformed FEN or move history cannot
    // leave the live engine position partially updated.
    GameInput parsed;
    std::istringstream in(command);
    std::string token;
    in >> token; // position
    if (!(in >> token)) { error = "Missing position argument"; return false; }
    if (token == "startpos") {
        if (!parseFen(START_FEN, parsed.start, error)) return false;
    } else if (token == "fen") {
        std::string fen, part;
        for (int i = 0; i < 6; ++i) {
            if (!(in >> part)) { error = "Incomplete FEN in position command"; return false; }
            if (i) fen += ' ';
            fen += part;
        }
        if (!parseFen(fen, parsed.start, error)) return false;
    } else {
        error = "Expected 'startpos' or 'fen'";
        return false;
    }
    parsed.current = parsed.start;
    parsed.history.push_back(parsed.start);
    if (!(in >> token)) {
        game = parsed;
        return true;
    }
    if (token != "moves") { error = "Unexpected token after position"; return false; }
    while (in >> token) {
        const auto legal = legalMoves(parsed.current);
        auto it = std::find_if(legal.begin(), legal.end(), [&](const Move& m) { return moveToUci(m) == token; });
        if (it == legal.end()) { error = "Illegal move in position history: " + token; return false; }
        parsed.moves.push_back(*it);
        parsed.current = makeMove(parsed.current, *it);
        parsed.history.push_back(parsed.current);
    }
    game = parsed;
    return true;
}

uint64_t splitmix64(uint64_t& x) {
    uint64_t z = (x += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

struct Zobrist {
    uint64_t piece[13][64]{};
    uint64_t side = 0;
    uint64_t castle[16]{};
    uint64_t ep[8]{};
    Zobrist() {
        uint64_t seed = 0xF070DA9ULL;
        for (int p = 0; p < 13; ++p) for (int s = 0; s < 64; ++s) piece[p][s] = splitmix64(seed);
        side = splitmix64(seed);
        for (auto& v : castle) v = splitmix64(seed);
        for (auto& v : ep) v = splitmix64(seed);
    }
};

const Zobrist& zobristTable() {
    static const Zobrist table;
    return table;
}

int zobristPieceIndex(int piece) {
    return piece > 0 ? piece : 6 + (-piece);
}

uint64_t recomputePositionHash(const Position& p) {
    const Zobrist& z = zobristTable();
    uint64_t h = 0;
    for (int square = 0; square < 64; ++square) {
        const int piece = p.board[square];
        if (piece != EMPTY) h ^= z.piece[zobristPieceIndex(piece)][square];
    }
    if (p.side == -1) h ^= z.side;
    h ^= z.castle[p.castling & 15];
    if (p.ep >= 0) h ^= z.ep[fileOf(p.ep)];
    return h;
}

void initializePositionCaches(Position& p) {
    p.occupancy = {};
    p.pieceBoards = {};
    p.kingSquares = {{-1, -1}};
    for (int square = 0; square < 64; ++square) {
        const int piece = p.board[square];
        if (piece == EMPTY) continue;
        const int colorIndex = piece > 0 ? 0 : 1;
        const int type = typeOf(piece);
        const uint64_t bit = 1ULL << square;
        p.occupancy[colorIndex] |= bit;
        p.pieceBoards[colorIndex][type] |= bit;
        if (type == KING) p.kingSquares[colorIndex] = static_cast<int8_t>(square);
    }
    p.hashKey = recomputePositionHash(p);
}

uint64_t updatePositionHash(uint64_t beforeHash, int beforeSide, int beforeCastling, int beforeEp,
                            const Position& after, const Move& move, int moving, int captured) {
    const Zobrist& z = zobristTable();
    uint64_t h = beforeHash;
    h ^= z.piece[zobristPieceIndex(moving)][move.from];
    if (captured != EMPTY) {
        const int captureSquare = (move.flags & FLAG_EP) ? move.to - 8 * beforeSide : move.to;
        h ^= z.piece[zobristPieceIndex(captured)][captureSquare];
    }
    const int placed = move.promo ? makePiece(beforeSide, move.promo) : moving;
    h ^= z.piece[zobristPieceIndex(placed)][move.to];
    if (move.flags & FLAG_CASTLE) {
        const int rookFrom = move.to > move.from ? move.from + 3 : move.from - 4;
        const int rookTo = move.to > move.from ? move.from + 1 : move.from - 1;
        const int rook = makePiece(beforeSide, ROOK);
        h ^= z.piece[zobristPieceIndex(rook)][rookFrom];
        h ^= z.piece[zobristPieceIndex(rook)][rookTo];
    }
    h ^= z.side;
    h ^= z.castle[beforeCastling & 15];
    h ^= z.castle[after.castling & 15];
    if (beforeEp >= 0) h ^= z.ep[fileOf(beforeEp)];
    if (after.ep >= 0) h ^= z.ep[fileOf(after.ep)];
    return h;
}
uint64_t hashPosition(const Position& p) {
    return p.hashKey;
}

// FIDE position identity includes an en-passant right only when an en-passant
// capture is actually legal. A pinned pawn does not make the right actionable.
bool hasLegalEnPassantCapture(const Position& p) {
    if (p.ep < 0) return false;
    const int sourceRank = rankOf(p.ep) - p.side;
    for (int df : {-1, 1}) {
        const int sourceFile = fileOf(p.ep) + df;
        if (sourceFile < 0 || sourceFile >= 8 || sourceRank < 0 || sourceRank >= 8) continue;
        const int from = sourceRank * 8 + sourceFile;
        if (p.board[from] != makePiece(p.side, PAWN)) continue;
        const Position after = makeMove(p, Move{from, p.ep, 0, FLAG_EP});
        if (!inCheck(after, p.side)) return true;
    }
    return false;
}

uint64_t repetitionHash(const Position& p) {
    if (p.ep < 0 || hasLegalEnPassantCapture(p)) return hashPosition(p);
    // hashPosition includes the raw FEN en-passant file. FIDE repetition identity
    // ignores it when no legal en-passant capture exists, so remove that key.
    return hashPosition(p) ^ zobristTable().ep[fileOf(p.ep)];
}

enum class Mode { HUNT, ATTACK, FORTRESS };
const char* modeName(Mode m) {
    switch (m) { case Mode::HUNT: return "GAMBIT_HUNT"; case Mode::ATTACK: return "ROYAL_ATTACK"; case Mode::FORTRESS: return "ROYAL_FORTRESS"; }
    return "UNKNOWN";
}

struct GameModeState {
    Mode mode = Mode::HUNT;
    int ownMoves = 0;
    bool pendingOffer = false;
    int pendingSquare = -1;
};

bool queenCanBeCaptured(const Position& p, int ownerColor, int* queenSqOut = nullptr) {
    int qsq = -1;
    for (int s = 0; s < 64; ++s) if (p.board[s] == makePiece(ownerColor, QUEEN)) { qsq = s; break; }
    if (qsq < 0) return false;
    if (queenSqOut) *queenSqOut = qsq;
    for (const Move& m : legalMoves(p)) if (m.to == qsq) return true;
    return false;
}

GameModeState inferMode(const GameInput& game, int ownerColor, int maxMoves) {
    GameModeState state;
    // A FEN may be used as an opening position without its earlier moves.
    state.ownMoves = std::max(0, game.start.fullmove - 1);
    if (ownerColor == 1 && game.start.side == -1) ++state.ownMoves;
    if (state.ownMoves >= maxMoves) state.mode = Mode::FORTRESS;

    Position p = game.start;
    for (const Move& m : game.moves) {
        const int mover = p.side;
        if (state.mode == Mode::HUNT && mover == ownerColor) {
            ++state.ownMoves;
        }

        if (state.mode == Mode::HUNT && state.pendingOffer && mover == -ownerColor) {
            const bool accepted = (m.to == state.pendingSquare && p.board[state.pendingSquare] == makePiece(ownerColor, QUEEN));
            state.mode = accepted ? Mode::ATTACK : Mode::FORTRESS;
            state.pendingOffer = false;
            state.pendingSquare = -1;
        } else if (state.mode == Mode::HUNT && mover == -ownerColor && p.board[m.to] == makePiece(ownerColor, QUEEN)) {
            state.mode = Mode::ATTACK;
        }

        const int movingPiece = p.board[m.from];
        const Position next = makeMove(p, m);
        if (state.mode == Mode::HUNT && mover == ownerColor && typeOf(movingPiece) == QUEEN) {
            int qsq = -1;
            if (queenCanBeCaptured(next, ownerColor, &qsq)) {
                state.pendingOffer = true;
                state.pendingSquare = qsq;
            }
        }
        p = next;
        if (state.mode == Mode::HUNT && state.ownMoves >= maxMoves && !state.pendingOffer) state.mode = Mode::FORTRESS;
    }
    return state;
}

// Preserve the phase when a GUI supplies only a current FEN instead of the
// complete move history. Once an offered queen's opponent has moved, the
// queen's presence distinguishes a declined offer from an accepted one.
void advanceModeFromPosition(GameModeState& state, const Position& position, int ownerColor) {
    if (state.mode != Mode::HUNT || !state.pendingOffer || ownerColor == 0) return;
    if (position.side != ownerColor) return; // The opponent has not replied yet.
    const bool queenSurvived = state.pendingSquare >= 0 && state.pendingSquare < 64 &&
        position.board[state.pendingSquare] == makePiece(ownerColor, QUEEN);
    state.mode = queenSurvived ? Mode::FORTRESS : Mode::ATTACK;
    state.pendingOffer = false;
    state.pendingSquare = -1;
}

int pieceValue(int type) {
    switch (type) { case PAWN: return 100; case KNIGHT: return 320; case BISHOP: return 335; case ROOK: return 500; case QUEEN: return 950; default: return 0; }
}

int centerScore(int sq) {
    const int f = fileOf(sq), r = rankOf(sq);
    const int df = std::min(f, 7 - f), dr = std::min(r, 7 - r);
    return (df + dr) * 5;
}

int evaluateWhite(const Position& p, Mode mode, int ownerColor) {
    int score = 0;
    int phase = 0;
    int bishopCount[2] = {0, 0};

    // Material phase controls how strongly opening-specific terms are applied.
    for (int pc : p.board) {
        const int type = typeOf(pc);
        if (type == KNIGHT || type == BISHOP) ++phase;
        else if (type == ROOK) phase += 2;
        else if (type == QUEEN) phase += 4;
        if (type == BISHOP) ++bishopCount[pc > 0 ? 0 : 1];
    }

    for (int s = 0; s < 64; ++s) {
        const int pc = p.board[s];
        if (!pc) continue;
        const int color = colorOf(pc), type = typeOf(pc);
        const int sign = color;
        const int value = pieceValue(type);
        const int relativeRank = color == 1 ? rankOf(s) : 7 - rankOf(s);
        score += sign * value;

        if (type == PAWN) {
            score += sign * (relativeRank * 7 + centerScore(s) / 3);
            if (phase >= 14) {
                if ((fileOf(s) == 3 || fileOf(s) == 4) && relativeRank >= 3) score += sign * 9;
                if ((fileOf(s) == 0 || fileOf(s) == 7) && relativeRank >= 2)
                    score -= sign * (relativeRank - 1) * 9;
            }

            bool passed = true;
            bool friendlyPawnAdjacent = false;
            int friendlyPawnsOnFile = 0;
            for (int f = std::max(0, fileOf(s) - 1); f <= std::min(7, fileOf(s) + 1); ++f) {
                for (int r = 0; r < 8; ++r) {
                    if (p.board[r * 8 + f] == makePiece(color, PAWN)) {
                        if (f != fileOf(s)) friendlyPawnAdjacent = true;
                        if (f == fileOf(s)) ++friendlyPawnsOnFile;
                    }
                    if (f >= fileOf(s) - 1 && f <= fileOf(s) + 1 &&
                        ((color == 1 && r > rankOf(s)) || (color == -1 && r < rankOf(s))) &&
                        p.board[r * 8 + f] == makePiece(-color, PAWN)) passed = false;
                }
            }
            if (!friendlyPawnAdjacent) score -= sign * 10;             // isolated pawn
            if (friendlyPawnsOnFile > 1) score -= sign * 12;            // doubled pawn
            if (passed) score += sign * (relativeRank * relativeRank * 4);
        } else if (type == KNIGHT || type == BISHOP) {
            score += sign * centerScore(s);
            if (relativeRank >= 3 && relativeRank <= 5) score += sign * 8;
            if (phase >= 14) {
                const bool homeMinor = (type == KNIGHT &&
                    ((color == 1 && (s == 1 || s == 6)) || (color == -1 && (s == 57 || s == 62)))) ||
                    (type == BISHOP &&
                    ((color == 1 && (s == 2 || s == 5)) || (color == -1 && (s == 58 || s == 61))));
                if (!homeMinor) score += sign * 14;
            }
        } else if (type == ROOK) {
            if (relativeRank == 6) score += sign * 20;
            bool ownPawn = false, enemyPawn = false;
            for (int r = 0; r < 8; ++r) {
                const int onFile = p.board[r * 8 + fileOf(s)];
                if (onFile == makePiece(color, PAWN)) ownPawn = true;
                if (onFile == makePiece(-color, PAWN)) enemyPawn = true;
            }
            if (!ownPawn && !enemyPawn) score += sign * 18;
            else if (!ownPawn) score += sign * 9;
        } else if (type == QUEEN) {
            score += sign * (centerScore(s) / 2);
        }
    }

    // Bishop pair.
    if (bishopCount[0] >= 2) score += 28;
    if (bishopCount[1] >= 2) score -= 28;

    // King shelter and basic positional safety.
    for (int color : {1, -1}) {
        const int ks = kingSquare(p, color);
        if (ks < 0) continue;
        const int sign = color;
        const int homeRank = color == 1 ? 0 : 7;
        if (rankOf(ks) == homeRank && (fileOf(ks) == 2 || fileOf(ks) == 6)) score += sign * 26;
        const int forward = color == 1 ? 1 : -1;
        for (int df = -1; df <= 1; ++df) {
            const int f = fileOf(ks) + df, r = rankOf(ks) + forward;
            if (f >= 0 && f < 8 && r >= 0 && r < 8 && p.board[r * 8 + f] == makePiece(color, PAWN)) score += sign * 10;
        }
        if (phase >= 12 && rankOf(ks) == homeRank && fileOf(ks) >= 2 && fileOf(ks) <= 5)
            score -= sign * 12; // a king left in the centre while heavy pieces remain
    }

    // Threat accounting is deliberately conservative.  It does not replace
    // tactical search, but discourages leaving valuable pieces en prise.
    int fortressRisk[2] = {0, 0};
    int defendedMaterial[2] = {0, 0};
    int looseMaterial[2] = {0, 0};
    for (int sq = 0; sq < 64; ++sq) {
        const int pc = p.board[sq];
        if (!pc || typeOf(pc) == KING) continue;
        const int color = colorOf(pc);
        const int idx = color == 1 ? 0 : 1;
        const int value = pieceValue(typeOf(pc));
        int cheapestAttacker = INF;
        const int attackers = countAttackers(p, sq, -color, &cheapestAttacker);
        const int defenders = countAttackers(p, sq, color);
        if (defenders > 0) {
            defendedMaterial[idx] += value;
        } else {
            looseMaterial[idx] += value;
        }
        if (attackers > 0) {
            int penalty = defenders == 0 ? value * 35 / 100 : (attackers >= defenders ? value * 10 / 100 : value * 4 / 100);
            // An attack by a cheaper unit is more credible than raw attacker
            // counts alone suggest. An expensive attacker is less convincing
            // when the target is supported and can potentially be exchanged.
            if (cheapestAttacker < value) {
                penalty += std::min(value * 20 / 100, (value - cheapestAttacker) / 7);
            } else if (defenders > 0 && cheapestAttacker > value) {
                penalty = std::max(0, penalty - std::min(penalty, (cheapestAttacker - value) / 12));
            }
            if (typeOf(pc) == QUEEN) penalty += defenders == 0 ? 260 : 65;
            fortressRisk[idx] += penalty;
            score -= color * penalty / 2;
        }
    }

    if (mode != Mode::HUNT && ownerColor != 0) {
        const int enemy = -ownerColor;
        if (mode == Mode::ATTACK) {
            int pressure = 0, kingZone = 0, active = 0, attackedTargets = 0;
            int favorableTargets = 0, majorTargets = 0;
            for (int sq = 0; sq < 64; ++sq) {
                const int pc = p.board[sq];
                if (colorOf(pc) == enemy && typeOf(pc) != KING) {
                    int cheapestAttacker = INF;
                    const int attackers = countAttackers(p, sq, ownerColor, &cheapestAttacker);
                    if (attackers > 0) {
                        ++attackedTargets;
                        const int defenders = countAttackers(p, sq, enemy);
                        const int val = pieceValue(typeOf(pc));
                        const int exchangeMargin = val - cheapestAttacker;
                        // Reward pressure on every enemy piece, but strongly prefer
                        // threats that cannot be comfortably met by an equal number
                        // of defenders. High-value targets deserve extra attention.
                        pressure += 14 + std::min(30, val / 32);
                        if (attackers > defenders && exchangeMargin > 0) {
                            ++favorableTargets;
                            pressure += 28 + std::min(44, exchangeMargin / 18);
                        } else if (attackers > defenders) {
                            pressure += 14;
                        } else if (attackers == defenders) {
                            pressure += 9;
                        }
                        if (exchangeMargin > 0) pressure += std::min(16, exchangeMargin / 30);
                        if (attackers >= 2) pressure += 10;
                        if (typeOf(pc) == QUEEN || typeOf(pc) == ROOK) {
                            ++majorTargets;
                            pressure += 12;
                        }
                    }
                }
                if (colorOf(pc) == ownerColor && typeOf(pc) != PAWN &&
                    ((ownerColor == 1 && rankOf(sq) >= 4) || (ownerColor == -1 && rankOf(sq) <= 3))) ++active;
            }
            const int enemyKing = kingSquare(p, enemy);
            if (enemyKing >= 0) {
                for (int df = -2; df <= 2; ++df) for (int dr = -2; dr <= 2; ++dr) {
                    const int f = fileOf(enemyKing) + df, r = rankOf(enemyKing) + dr;
                    if (f >= 0 && f < 8 && r >= 0 && r < 8 && countAttackers(p, r * 8 + f, ownerColor) > 0) ++kingZone;
                }
            }
            if (inCheck(p, enemy)) pressure += 90;
            score += ownerColor * (pressure + attackedTargets * 10 + favorableTargets * 14 +
                                   majorTargets * 8 + std::min(active, 5) * 14 +
                                   std::min(kingZone, 10) * 8);
        } else if (mode == Mode::FORTRESS) {
            // Fortress values defended structure and penalizes loose material,
            // with an extra premium on keeping the queen out of immediate danger.
            const int ownerIdx = ownerColor == 1 ? 0 : 1;
            int queenThreat = 0;
            for (int sq = 0; sq < 64; ++sq) {
                if (p.board[sq] == makePiece(ownerColor, QUEEN)) {
                    int cheapestAttacker = INF;
                    const int attackers = countAttackers(p, sq, enemy, &cheapestAttacker);
                    if (attackers > 0) {
                        queenThreat = cheapestAttacker < pieceValue(QUEEN)
                            ? (countAttackers(p, sq, ownerColor) > 0 ? 100 : 300)
                            : 60;
                    }
                }
            }
            // Reward material that is actively defended, penalize unsupported
            // pieces even before an attack lands, and heavily discourage
            // attacked pieces whose support cannot match the pressure.
            score += ownerColor * (defendedMaterial[ownerIdx] / 18
                                   - looseMaterial[ownerIdx] / 28
                                   - fortressRisk[ownerIdx] / 2
                                   - queenThreat);
            const int ks = kingSquare(p, ownerColor);
            if (ks >= 0) {
                for (int df = -2; df <= 2; ++df) {
                    const int f = fileOf(ks) + df;
                    const int r = rankOf(ks) + (ownerColor == 1 ? 1 : -1);
                    if (f >= 0 && f < 8 && r >= 0 && r < 8 && p.board[r * 8 + f] == makePiece(ownerColor, PAWN)) score += ownerColor * 8;
                }
            }
        }
    }

    // A small tempo bonus prevents aimless shuffling.
    score += p.side * 8;
    return score;
}

int evaluate(const Position& p, Mode mode, int ownerColor) {
    return evaluateWhite(p, mode, ownerColor) * p.side;
}

uint64_t searchHash(const Position& p, Mode mode, int ownerColor) {
    uint64_t key = hashPosition(p);
    key ^= 0x9e3779b97f4a7c15ULL * (static_cast<uint64_t>(mode) + 1ULL);
    key ^= 0xbf58476d1ce4e5b9ULL * static_cast<uint64_t>(ownerColor + 2);
    key ^= 0x94d049bb133111ebULL * static_cast<uint64_t>(std::min(100, p.halfmove) + 1);
    return key;
}

struct TTEntry {
    uint64_t key = 0;
    Move best{};
    int score = 0;
    int depth = -1;
    int bound = 0; // 0 exact, 1 lower, 2 upper
};

struct SearchLimits {
    int depth = 64;
    bool depthSpecified = false;
    int movetimeMs = 0;
    uint64_t nodes = 0;
    int wtime = -1, btime = -1, winc = 0, binc = 0, movesToGo = 0;
    bool infinite = false;
};

struct EngineOptions {
    int gambitMaxMove = 20;
    int gambitMinScore = -200;
    int gambitOpportunityCost = 250;
    int sacrificeSearchDepth = 5;
};

class Searcher;
Move findReasonableQueenSacrifice(const Position& root, const std::vector<Move>& rootMoves,
                                  int ownerColor, int normalBestScore,
                                  Searcher& searcher, const EngineOptions& options);

struct SearchResult {
    Move best{};
    Move queenOffer{};
    bool drawClaimAvailable = false;
    int score = 0;
    int depth = 0;
    uint64_t nodes = 0;
    long long elapsedMs = 0;
};

class Searcher {
public:
    std::atomic<bool>& stop;
    std::vector<TTEntry>& tt;
    Mode mode;
    int ownerColor;
    std::chrono::steady_clock::time_point deadline;
    bool hasDeadline = false;
    uint64_t nodes = 0;
    uint64_t nodeLimit = 0;
    bool budgetExhausted = false;
    int selDepth = 0;
    Move killers[MAX_PLY][2]{};
    int history[2][64][64]{};
    std::vector<uint64_t> repetitionStack;
    std::unordered_map<uint64_t, int> repetitionCounts;
    int repeatedPositionKeys = 0;
    bool repetitionDetected = false;
    bool repetitionContextSensitive = false;

    Searcher(std::atomic<bool>& stopFlag, std::vector<TTEntry>& table, Mode m, int owner,
             const std::vector<Position>& gameHistory = {})
        : stop(stopFlag), tt(table), mode(m), ownerColor(owner) {
        repetitionStack.reserve(gameHistory.size() + MAX_PLY);
        repetitionCounts.reserve(gameHistory.size() + MAX_PLY);
        for (const Position& position : gameHistory) pushRepetitionKey(repetitionHash(position));
        repetitionContextSensitive = repeatedPositionKeys > 0;
    }

    void pushRepetitionKey(uint64_t key) {
        repetitionStack.push_back(key);
        int& count = repetitionCounts[key];
        if (count == 1) {
            ++repeatedPositionKeys;
            repetitionContextSensitive = true;
        }
        ++count;
    }

    void popRepetitionKey() {
        if (repetitionStack.empty()) return;
        const uint64_t key = repetitionStack.back();
        repetitionStack.pop_back();
        auto it = repetitionCounts.find(key);
        if (it == repetitionCounts.end()) return;
        if (it->second == 2) --repeatedPositionKeys;
        if (--it->second == 0) repetitionCounts.erase(it);
    }

    bool shouldStop() {
        if (stop.load(std::memory_order_relaxed)) return true;
        if (nodeLimit > 0 && nodes >= nodeLimit) {
            budgetExhausted = true;
            return true;
        }
        if ((nodes & 255ULL) == 0 && hasDeadline && std::chrono::steady_clock::now() >= deadline) {
            budgetExhausted = true;
            return true;
        }
        return false;
    }

    int scoreMove(const Position& p, const Move& m, const Move& ttMove, int ply) {
        if (m == ttMove && ttMove.from >= 0) return 2'000'000;
        const int victim = (m.flags & FLAG_EP) ? PAWN : typeOf(p.board[m.to]);
        const int attacker = typeOf(p.board[m.from]);
        int score = 0;
        if (victim) score += 1'000'000 + pieceValue(victim) * 10 - pieceValue(attacker);
        if (m.promo) score += 900'000 + pieceValue(m.promo);
        if (ply < MAX_PLY) {
            if (m == killers[ply][0]) score += 800'000;
            else if (m == killers[ply][1]) score += 700'000;
        }
        score += history[p.side == 1 ? 0 : 1][m.from][m.to];
        return score;
    }

    void orderMoves(const Position& p, std::vector<Move>& moves, const Move& ttMove, int ply) {
        std::stable_sort(moves.begin(), moves.end(), [&](const Move& a, const Move& b) {
            return scoreMove(p, a, ttMove, ply) > scoreMove(p, b, ttMove, ply);
        });
    }

    bool insufficientMaterial(const Position& p) const {
        int minorCount = 0;
        int knights = 0;
        int bishops = 0;
        int bishopColor = -1;
        bool bishopsShareColor = true;
        for (int square = 0; square < 64; ++square) {
            const int piece = p.board[square];
            if (piece == EMPTY || typeOf(piece) == KING) continue;
            const int type = typeOf(piece);
            if (type == PAWN || type == ROOK || type == QUEEN) return false;
            if (type == KNIGHT) {
                ++knights;
                ++minorCount;
            } else if (type == BISHOP) {
                ++bishops;
                ++minorCount;
                const int color = (fileOf(square) + rankOf(square)) & 1;
                if (bishopColor < 0) bishopColor = color;
                else if (bishopColor != color) bishopsShareColor = false;
            }
        }
        if (minorCount <= 1) return true;
        // With bishops alone, if every bishop is confined to one square color,
        // neither side can construct a legal mating position.
        return knights == 0 && bishops > 0 && bishopsShareColor;
    }

    // Draw checks precede search; checkmate takes priority over the 50-move
    // threshold because the game ends immediately when mate is delivered.
    bool drawTerminal(const Position& p, int ply, int& score) const {
        if (insufficientMaterial(p)) {
            score = 0;
            return true;
        }
        if (p.halfmove < 100) return false;
        if (inCheck(p, p.side) && legalMoves(p).empty()) {
            score = -MATE + ply;
        } else {
            score = 0;
        }
        return true;
    }

    bool repetitionDraw(const Position& p, int ply, int& score) {
        const uint64_t key = repetitionHash(p);
        const auto found = repetitionCounts.find(key);
        if (found == repetitionCounts.end() || found->second < 3) return false;

        repetitionDetected = true;
        if (inCheck(p, p.side) && legalMoves(p).empty()) score = -MATE + ply;
        else score = 0;
        return true;
    }

    int searchChild(Position& child, int depth, int alpha, int beta, int ply) {
        pushRepetitionKey(repetitionHash(child));
        const int score = negamax(child, depth, alpha, beta, ply);
        popRepetitionKey();
        return score;
    }

    int searchQuiescenceChild(Position& child, int alpha, int beta, int ply,
                              int quietChecksRemaining) {
        pushRepetitionKey(repetitionHash(child));
        const int score = quiescence(child, alpha, beta, ply, quietChecksRemaining);
        popRepetitionKey();
        return score;
    }

    int quiescence(Position& p, int alpha, int beta, int ply, int quietChecksRemaining = 2) {
        selDepth = std::max(selDepth, ply);
        ++nodes;
        if (shouldStop()) return evaluate(p, mode, ownerColor);
        int terminalScore = 0;
        if (drawTerminal(p, ply, terminalScore)) return terminalScore;
        if (repetitionDraw(p, ply, terminalScore)) return terminalScore;
        if (ply >= MAX_PLY - 1) return evaluate(p, mode, ownerColor);

        const bool check = inCheck(p, p.side);
        int stand = -INF;
        if (!check) {
            stand = evaluate(p, mode, ownerColor);
            if (stand >= beta) return beta;
            if (stand > alpha) alpha = stand;
        }

        auto moves = legalMoves(p);
        if (moves.empty()) return check ? -MATE + ply : 0;
        if (!check) {
            moves.erase(std::remove_if(moves.begin(), moves.end(), [&](const Move& m) {
                const bool quiet = p.board[m.to] == EMPTY && !(m.flags & FLAG_EP) && !m.promo;
                if (!quiet) return false;
                if (quietChecksRemaining <= 0) return true;
                UndoState undo;
                makeMoveInPlace(p, m, undo);
                const bool givesCheck = inCheck(p, p.side);
                unmakeMoveInPlace(p, m, undo);
                return !givesCheck;
            }), moves.end());
        }

        orderMoves(p, moves, Move{}, ply);
        for (const Move& m : moves) {
            if (shouldStop()) break;
            const bool quiet = p.board[m.to] == EMPTY && !(m.flags & FLAG_EP) && !m.promo;
            UndoState undo;
            makeMoveInPlace(p, m, undo);
            const bool quietCheck = quiet && inCheck(p, p.side);
            const int nextQuietChecks = std::max(0, quietChecksRemaining - (quietCheck ? 1 : 0));
            const int score = -searchQuiescenceChild(p, -beta, -alpha, ply + 1, nextQuietChecks);
            unmakeMoveInPlace(p, m, undo);
            if (score >= beta) return beta;
            if (score > alpha) alpha = score;
        }
        return alpha;
    }
    int negamax(Position& p, int depth, int alpha, int beta, int ply) {
        selDepth = std::max(selDepth, ply);
        if (shouldStop()) return evaluate(p, mode, ownerColor);
        int terminalScore = 0;
        if (drawTerminal(p, ply, terminalScore)) return terminalScore;
        if (repetitionDraw(p, ply, terminalScore)) return terminalScore;
        if (ply >= MAX_PLY - 1) return evaluate(p, mode, ownerColor);
        if (depth <= 0) return quiescence(p, alpha, beta, ply);
        ++nodes;
        const int originalAlpha = alpha;
        const uint64_t key = searchHash(p, mode, ownerColor);
        TTEntry& entry = tt[key & (TT_SIZE - 1)];
        Move ttMove{};
        if (!repetitionContextSensitive && !repetitionDetected && entry.key == key) {
            ttMove = entry.best;
            if (entry.depth >= depth) {
                const int ttScore = entry.score > MATE - 1000 ? entry.score - ply : entry.score < -MATE + 1000 ? entry.score + ply : entry.score;
                if (entry.bound == 0) return ttScore;
                if (entry.bound == 1 && ttScore >= beta) return ttScore;
                if (entry.bound == 2 && ttScore <= alpha) return ttScore;
            }
        }

        auto moves = legalMoves(p);
        if (moves.empty()) return inCheck(p, p.side) ? -MATE + ply : 0;
        orderMoves(p, moves, ttMove, ply);

        int bestScore = -INF;
        Move bestMove = moves.front();
        int moveCount = 0;
        const bool check = inCheck(p, p.side);
        for (const Move& m : moves) {
            if (shouldStop()) break;
            const bool quietMove = p.board[m.to] == EMPTY && !m.promo && !(m.flags & FLAG_EP);
            UndoState undo;
            makeMoveInPlace(p, m, undo);
            int score;
            ++moveCount;
            const bool givesCheck = inCheck(p, p.side);
            const bool reducible = depth >= 3 && moveCount > 4 && !check && !givesCheck && quietMove;

            // Principal Variation Search: search the first move with the full
            // window, then test later moves with a null window. Re-search at
            // full depth when a move improves alpha; use the full window only
            // when the null-window result is inside (alpha, beta).
            if (reducible) {
                score = -searchChild(p, depth - 2, -alpha - 1, -alpha, ply + 1);
                if (score > alpha) {
                    score = -searchChild(p, depth - 1, -alpha - 1, -alpha, ply + 1);
                    if (score > alpha && score < beta) {
                        score = -searchChild(p, depth - 1, -beta, -alpha, ply + 1);
                    }
                }
            } else if (moveCount == 1) {
                score = -searchChild(p, depth - 1, -beta, -alpha, ply + 1);
            } else {
                score = -searchChild(p, depth - 1, -alpha - 1, -alpha, ply + 1);
                if (score > alpha && score < beta) {
                    score = -searchChild(p, depth - 1, -beta, -alpha, ply + 1);
                }
            }
            unmakeMoveInPlace(p, m, undo);
            if (score > bestScore) { bestScore = score; bestMove = m; }
            if (score > alpha) alpha = score;
            if (alpha >= beta) {
                if (quietMove && ply < MAX_PLY) {
                    if (!(m == killers[ply][0])) { killers[ply][1] = killers[ply][0]; killers[ply][0] = m; }
                    int& historyScore = history[p.side == 1 ? 0 : 1][m.from][m.to];
                    historyScore = std::min(500'000, historyScore + depth * depth);
                }
                break;
            }
        }
        if (!repetitionContextSensitive && !repetitionDetected &&
            !stop.load(std::memory_order_relaxed) && !budgetExhausted &&
            depth >= entry.depth) {
            entry.key = key;
            entry.best = bestMove;
            entry.score = bestScore > MATE - 1000 ? bestScore + ply : bestScore < -MATE + 1000 ? bestScore - ply : bestScore;
            entry.depth = depth;
            entry.bound = bestScore <= originalAlpha ? 2 : bestScore >= beta ? 1 : 0;
        }
        return bestScore;
    }

    SearchResult iterative(const Position& root, const SearchLimits& limits,
                            const EngineOptions* gambitOptions = nullptr,
                            bool allowGambit = false) {
        SearchResult result;
        budgetExhausted = false;
        nodeLimit = limits.nodes;
        Position searchPosition = root;
        auto legal = legalMoves(searchPosition);
        if (legal.empty()) return result;
        if (repetitionStack.empty() || repetitionStack.back() != repetitionHash(root)) {
            pushRepetitionKey(repetitionHash(root));
        }
        Move previous = legal.front();
        int rootDrawScore = 0;
        if (repetitionDraw(root, 0, rootDrawScore)) {
            result.best = previous;
            result.drawClaimAvailable = true;
            result.score = rootDrawScore;
            result.depth = 0;
            result.nodes = nodes;
            std::cout << "info string draw by threefold repetition" << std::endl;
            std::cout << "info depth 0 seldepth 0 score cp " << rootDrawScore
                      << " nodes 0 time 0 pv " << moveToUci(previous) << std::endl;
            return result;
        }
        result.best = previous; // UCI must still return a legal move if stop arrives before depth 1 completes.
        const auto start = std::chrono::steady_clock::now();
        if (limits.movetimeMs > 0) {
            const int reserve = std::max(1, std::min(50, limits.movetimeMs / 20));
            deadline = start + std::chrono::milliseconds(std::max(1, limits.movetimeMs - reserve));
            hasDeadline = true;
        } else if (!limits.infinite) {
            const int remaining = root.side == 1 ? limits.wtime : limits.btime;
            const int inc = root.side == 1 ? limits.winc : limits.binc;
            if (remaining >= 0) {
                const int mtg = limits.movesToGo > 0 ? limits.movesToGo : 25;
                int budget = remaining / std::max(8, mtg) + inc * 3 / 4;
                budget = std::clamp(budget, 1, std::max(1, remaining / 3));
                const int reserve = std::max(1, std::min(50, budget / 10));
                deadline = start + std::chrono::milliseconds(std::max(1, budget - reserve));
                hasDeadline = true;
            }
        }

        // Gambit Hunt must retain enough of the UCI budget to examine actual
        // queen offers after the normal search has found its baseline move.
        const auto finalDeadline = deadline;
        const bool finalHasDeadline = hasDeadline;
        if (mode == Mode::HUNT) {
            if (limits.nodes > 0) {
                nodeLimit = std::max<uint64_t>(1, limits.nodes - limits.nodes / 4);
            }
            if (hasDeadline) {
                const auto available = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - start).count();
                if (available >= 8) {
                    const auto reserve = std::max<long long>(2, available / 4);
                    deadline -= std::chrono::milliseconds(reserve);
                }
            }
        }

        const int depthLimit = std::max(1, std::min(64, limits.depth));
        for (int depth = 1; depth <= depthLimit; ++depth) {
            if (stop.load(std::memory_order_relaxed)) break;
            repetitionDetected = false;
            repetitionContextSensitive = repeatedPositionKeys > 0;
            auto moves = legalMoves(searchPosition);
            orderMoves(searchPosition, moves, previous, 0);

            // Aspiration windows reuse the previous completed iteration's score.
            // A fail-low/high widens only the failed side and repeats the root
            // iteration; incomplete iterations never replace the last result.
            int aspirationWindow = 128;
            const bool useAspiration = depth >= 4 && std::abs(result.score) < MATE - 1000;
            int alpha = useAspiration ? std::max(-INF, result.score - aspirationWindow) : -INF;
            int beta = useAspiration ? std::min(INF, result.score + aspirationWindow) : INF;
            int bestScore = -INF;
            Move bestMove = previous;
            bool iterationComplete = false;

            while (!iterationComplete) {
                const int windowAlpha = alpha;
                const int windowBeta = beta;
                bestScore = -INF;
                bestMove = previous;
                int rootMoveCount = 0;

                for (const Move& m : moves) {
                    if (shouldStop()) break;
                    UndoState undo;
                    makeMoveInPlace(searchPosition, m, undo);
                    ++rootMoveCount;

                    // Apply root PVS inside the current aspiration window.
                    int score;
                    if (rootMoveCount == 1) {
                        score = -searchChild(searchPosition, depth - 1, -beta, -alpha, 1);
                    } else {
                        score = -searchChild(searchPosition, depth - 1, -alpha - 1, -alpha, 1);
                        if (score > alpha && score < beta) {
                            score = -searchChild(searchPosition, depth - 1, -beta, -alpha, 1);
                        }
                    }
                    unmakeMoveInPlace(searchPosition, m, undo);
                    if (score > bestScore) { bestScore = score; bestMove = m; }
                    if (score > alpha) alpha = score;
                }

                if (stop.load(std::memory_order_relaxed) || budgetExhausted) break;
                if (bestScore <= windowAlpha && alpha > -INF) {
                    aspirationWindow = std::min(INF, aspirationWindow * 2);
                    alpha = std::max(-INF, windowAlpha - aspirationWindow);
                } else if (bestScore >= windowBeta && beta < INF) {
                    aspirationWindow = std::min(INF, aspirationWindow * 2);
                    beta = std::min(INF, windowBeta + aspirationWindow);
                } else {
                    iterationComplete = true;
                }
            }
            if (!iterationComplete || stop.load(std::memory_order_relaxed) || budgetExhausted) break;
            previous = bestMove;
            result.best = bestMove;
            result.score = bestScore;
            result.depth = depth;
            result.nodes = nodes;
            result.elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
            std::cout << "info depth " << depth << " seldepth " << selDepth
                      << " score cp " << bestScore
                      << " nodes " << nodes
                      << " time " << result.elapsedMs
                      << " pv " << moveToUci(bestMove) << std::endl;

            const bool unboundedSearch = limits.infinite ||
                (!limits.depthSpecified && limits.movetimeMs <= 0 && limits.nodes == 0 &&
                 limits.wtime < 0 && limits.btime < 0);
            if (mode == Mode::HUNT && allowGambit && gambitOptions && unboundedSearch &&
                result.queenOffer.from < 0 && depth >= 2 && depth % 4 == 0) {
                // An unbounded UCI search may not return until stop. Periodically
                // inspect queen offers so Gambit Hunt is not bypassed forever.
                // Once a qualifying offer is found, preserve it for the eventual
                // bestmove instead of risking its loss to an interrupted later scan.
                result.queenOffer = findReasonableQueenSacrifice(
                    root, moves, ownerColor, bestScore, *this, *gambitOptions);
                result.nodes = nodes;
            }
            if (std::abs(bestScore) > MATE - 1000) break;
        }
        if (mode == Mode::HUNT) {
            // Restore the full remaining budget for the queen-offer evaluation.
            nodeLimit = limits.nodes;
            deadline = finalDeadline;
            hasDeadline = finalHasDeadline;
            budgetExhausted = false;
        }
        return result;
    }

    int scoreAfterAcceptedSacrifice(Position& afterCapture, int depth) {
        // After the opponent takes the offered queen it is our turn, so the score
        // is already from Fotoday's point of view at this node.
        return searchChild(afterCapture, depth, -INF, INF, 0);
    }
};

Move findReasonableQueenSacrifice(const Position& root, const std::vector<Move>& rootMoves,
                                  int ownerColor, int normalBestScore,
                                  Searcher& searcher, const EngineOptions& options) {
    Move best{};
    int bestScore = options.gambitMinScore - 1;
    int checkedCandidates = 0;
    Searcher attackSearch(searcher.stop, searcher.tt, Mode::ATTACK, ownerColor);
    attackSearch.repetitionStack = searcher.repetitionStack;
    attackSearch.repetitionCounts = searcher.repetitionCounts;
    attackSearch.repeatedPositionKeys = searcher.repeatedPositionKeys;
    attackSearch.repetitionContextSensitive = searcher.repetitionContextSensitive;
    attackSearch.deadline = searcher.deadline;
    attackSearch.hasDeadline = searcher.hasDeadline;
    if (searcher.nodeLimit > searcher.nodes) attackSearch.nodeLimit = searcher.nodeLimit - searcher.nodes;
    for (const Move& m : rootMoves) {
        if (searcher.shouldStop()) break;
        if (root.board[m.from] != makePiece(ownerColor, QUEEN)) continue;
        const Position offered = makeMove(root, m);
        std::vector<Move> opponentMoves = legalMoves(offered);
        std::vector<Move> captures;
        for (const Move& reply : opponentMoves) if (reply.to == m.to && offered.board[m.to] == makePiece(ownerColor, QUEEN)) captures.push_back(reply);
        if (captures.empty()) continue;
        ++checkedCandidates;
        int worstForFotoday = INF;
        const int depth = std::max(1, std::min(6, options.sacrificeSearchDepth));
        const uint64_t attackNodesBefore = attackSearch.nodes;
        bool allCapturesEvaluated = true;
        for (const Move& capture : captures) {
            if (searcher.shouldStop() || attackSearch.shouldStop()) {
                allCapturesEvaluated = false;
                break;
            }
            Position afterCapture = makeMove(offered, capture);
            attackSearch.pushRepetitionKey(repetitionHash(offered));
            const int score = attackSearch.scoreAfterAcceptedSacrifice(afterCapture, depth);
            attackSearch.popRepetitionKey();
            if (attackSearch.budgetExhausted || searcher.stop.load(std::memory_order_relaxed)) {
                allCapturesEvaluated = false;
                break;
            }
            worstForFotoday = std::min(worstForFotoday, score);
        }
        searcher.nodes += attackSearch.nodes - attackNodesBefore;
        if (!allCapturesEvaluated) break; // Never approve a sacrifice on a partial tactical result.
        const bool acceptablePosition = worstForFotoday >= options.gambitMinScore;
        const bool reasonableOpportunityCost = worstForFotoday + options.gambitOpportunityCost >= normalBestScore;
        if (!searcher.stop.load(std::memory_order_relaxed) && acceptablePosition && reasonableOpportunityCost && worstForFotoday > bestScore) {
            bestScore = worstForFotoday;
            best = m;
        }
    }
    if (best.from >= 0) {
        std::cout << "info string Fotoday found a queen offer; worst evaluated acceptance score " << bestScore
                  << " cp across " << checkedCandidates << " candidate offer(s)" << std::endl;
    }
    return best;
}

uint64_t perft(Position& p, int depth) {
    if (depth <= 0) return 1;
    const auto moves = legalMoves(p);
    if (depth == 1) return moves.size();
    uint64_t nodes = 0;
    for (const Move& m : moves) {
        UndoState undo;
        makeMoveInPlace(p, m, undo);
        nodes += perft(p, depth - 1);
        unmakeMoveInPlace(p, m, undo);
    }
    return nodes;
}

bool parseUciMove(const Position& p, const std::string& text, Move& move) {
    const auto legal = legalMoves(p);
    for (const Move& m : legal) if (moveToUci(m) == text) { move = m; return true; }
    return false;
}

SearchLimits parseGo(const std::string& command) {
    SearchLimits limits;
    limits.depth = 64;
    std::istringstream in(command);
    std::string token;
    in >> token;
    while (in >> token) {
        auto readInt = [&](int& value) { std::string v; if (in >> v) { try { value = std::stoi(v); } catch (...) {} } };
        if (token == "depth") { readInt(limits.depth); limits.depthSpecified = true; }
        else if (token == "movetime") readInt(limits.movetimeMs);
        else if (token == "nodes") {
            int value = 0;
            readInt(value);
            if (value > 0) limits.nodes = static_cast<uint64_t>(value);
        }
        else if (token == "wtime") readInt(limits.wtime);
        else if (token == "btime") readInt(limits.btime);
        else if (token == "winc") readInt(limits.winc);
        else if (token == "binc") readInt(limits.binc);
        else if (token == "movestogo") readInt(limits.movesToGo);
        else if (token == "infinite") limits.infinite = true;
        else if (token == "ponder") limits.infinite = true;
    }
    if (!limits.depthSpecified && limits.movetimeMs <= 0 && limits.nodes == 0 && limits.wtime < 0 && limits.btime < 0 && !limits.infinite)
        limits.infinite = true;
    return limits;
}

void printUci() {
    std::cout << "id name Fotoday " << ENGINE_VERSION << std::endl;
    std::cout << "id author The Royal Gambiteer project" << std::endl;
    std::cout << "option name GambitMaxMove type spin default 20 min 1 max 30" << std::endl;
    std::cout << "option name GambitMinScore type spin default -200 min -1200 max -50" << std::endl;
    std::cout << "option name GambitOpportunityCost type spin default 250 min 50 max 900" << std::endl;
    std::cout << "option name SacrificeSearchDepth type spin default 5 min 1 max 6" << std::endl;
    std::cout << "uciok" << std::endl;
}

} // namespace fotoday

int main() {
    using namespace fotoday;
    Position initial;
    std::string error;
    parseFen(START_FEN, initial, error);
    GameInput game{initial, initial, {}, {initial}};
    EngineOptions options;
    std::vector<TTEntry> tt(TT_SIZE);
    std::atomic<bool> stopFlag{false};
    std::thread worker;
    int ownerColor = 0;
    GameModeState sessionMode;
    bool sessionModeValid = false;
    bool quit = false;

    auto stopAndJoin = [&]() {
        stopFlag.store(true, std::memory_order_relaxed);
        if (worker.joinable()) worker.join();
    };

    std::string line;
    while (!quit && std::getline(std::cin, line)) {
        if (line.empty()) continue;
        std::istringstream in(line);
        std::string command;
        in >> command;

        if (command == "uci") {
            printUci();
        } else if (command == "isready") {
            std::cout << "readyok" << std::endl;
        } else if (command == "ucinewgame") {
            stopAndJoin();
            stopFlag.store(false, std::memory_order_relaxed);
            std::fill(tt.begin(), tt.end(), TTEntry{});
            ownerColor = 0;
            sessionMode = GameModeState{};
            sessionModeValid = false;
            game = GameInput{initial, initial, {}, {initial}};
        } else if (command == "setoption") {
            stopAndJoin();
            stopFlag.store(false, std::memory_order_relaxed);
            std::string rest = line;
            const auto namePos = rest.find("name ");
            const auto valuePos = rest.find(" value ");
            if (namePos != std::string::npos && valuePos != std::string::npos) {
                const std::string name = rest.substr(namePos + 5, valuePos - (namePos + 5));
                int value = 0;
                try { value = std::stoi(rest.substr(valuePos + 7)); } catch (...) { value = 0; }
                if (name == "GambitMaxMove") options.gambitMaxMove = std::clamp(value, 1, 30);
                else if (name == "GambitMinScore") options.gambitMinScore = std::clamp(value, -1200, -50);
                else if (name == "GambitOpportunityCost") options.gambitOpportunityCost = std::clamp(value, 50, 900);
                else if (name == "SacrificeSearchDepth") options.sacrificeSearchDepth = std::clamp(value, 1, 6);
            }
        } else if (command == "position") {
            stopAndJoin();
            stopFlag.store(false, std::memory_order_relaxed);
            if (!parsePositionCommand(line, game, error)) {
                std::cout << "info string position error: " << error << std::endl;
            } else if (sessionModeValid) {
                if (ownerColor != 0 && !game.moves.empty() && sessionMode.mode == Mode::HUNT) {
                    const GameModeState historyMode = inferMode(game, ownerColor, options.gambitMaxMove);
                    const int movesAlreadyCompleted = sessionMode.ownMoves;
                    if (historyMode.mode != Mode::HUNT) {
                        sessionMode = historyMode;
                        sessionMode.ownMoves = std::max(sessionMode.ownMoves, movesAlreadyCompleted);
                    } else {
                        sessionMode.ownMoves = std::max(sessionMode.ownMoves, historyMode.ownMoves);
                        if (historyMode.pendingOffer) {
                            sessionMode.pendingOffer = true;
                            sessionMode.pendingSquare = historyMode.pendingSquare;
                        }
                    }
                }
                advanceModeFromPosition(sessionMode, game.current, ownerColor);
            }
        } else if (command == "go") {
            stopAndJoin();
            stopFlag.store(false, std::memory_order_relaxed);
            const SearchLimits limits = parseGo(line);
            const GameInput gameCopy = game;
            const EngineOptions optionsCopy = options;
            if (ownerColor == 0) ownerColor = game.current.side;
            const int ownerCopy = ownerColor;
            if (!sessionModeValid) {
                sessionMode = inferMode(gameCopy, ownerCopy, optionsCopy.gambitMaxMove);
                sessionModeValid = true;
            }
            const GameModeState modeState = sessionMode;
            const Position root = game.current;
            worker = std::thread([&, root, gameCopy, limits, optionsCopy, ownerCopy, modeState]() {
                Searcher searcher(stopFlag, tt, modeState.mode, ownerCopy, gameCopy.history);
                const bool allowGambit = modeState.mode == Mode::HUNT &&
                    modeState.ownMoves < optionsCopy.gambitMaxMove;
                SearchResult result = searcher.iterative(root, limits, &optionsCopy, allowGambit);
                Move selected = result.best;
                bool deliberateQueenOffer = false;
                if (result.queenOffer.from >= 0) {
                    selected = result.queenOffer;
                    deliberateQueenOffer = true;
                } else if (allowGambit && !result.drawClaimAvailable &&
                           !stopFlag.load(std::memory_order_relaxed)) {
                    const auto rootMoves = legalMoves(root);
                    const Move gambit = findReasonableQueenSacrifice(root, rootMoves, ownerCopy, result.score, searcher, optionsCopy);
                    if (gambit.from >= 0) {
                        selected = gambit;
                        deliberateQueenOffer = true;
                        std::cout << "info string Fotoday found a queen offer; awaiting the opponent's response" << std::endl;
                    }
                }

                GameModeState nextMode = modeState;
                if (nextMode.mode == Mode::HUNT && !result.drawClaimAvailable &&
                    selected.from >= 0 && selected.to >= 0) {
                    ++nextMode.ownMoves;
                    if (deliberateQueenOffer) {
                        const Position afterMove = makeMove(root, selected);
                        int offeredQueenSquare = -1;
                        if (root.board[selected.from] == makePiece(ownerCopy, QUEEN) &&
                            queenCanBeCaptured(afterMove, ownerCopy, &offeredQueenSquare)) {
                            nextMode.pendingOffer = true;
                            nextMode.pendingSquare = offeredQueenSquare;
                        }
                    }
                    if (nextMode.ownMoves >= optionsCopy.gambitMaxMove && !nextMode.pendingOffer) {
                        nextMode.mode = Mode::FORTRESS;
                    }
                }
                sessionMode = nextMode;
                sessionModeValid = true;

                std::cout << "info string Fotoday mode " << modeName(nextMode.mode)
                          << "; own moves completed " << nextMode.ownMoves << std::endl;
                std::cout << "bestmove " << moveToUci(selected) << std::endl;
            });
        } else if (command == "stop") {
            stopAndJoin();
        } else if (command == "ponderhit") {
            // Pondering is not implemented; continue the current search as-is.
        } else if (command == "quit") {
            stopAndJoin();
            quit = true;
        } else if (command == "hashcheck") {
            stopAndJoin();
            stopFlag.store(false, std::memory_order_relaxed);
            auto hashMatchesReference = [&](const Position& position) {
                if (hashPosition(position) != recomputePositionHash(position)) return false;

                std::array<uint64_t, 2> referenceOccupancy{};
                std::array<std::array<uint64_t, 7>, 2> referencePieceBoards{};
                std::array<int8_t, 2> referenceKings{{-1, -1}};
                for (int square = 0; square < 64; ++square) {
                    const int piece = position.board[square];
                    if (piece == EMPTY) continue;
                    const int colorIndex = piece > 0 ? 0 : 1;
                    const int type = typeOf(piece);
                    const uint64_t bit = 1ULL << square;
                    referenceOccupancy[colorIndex] |= bit;
                    referencePieceBoards[colorIndex][type] |= bit;
                    if (type == KING) referenceKings[colorIndex] = static_cast<int8_t>(square);
                }
                if (position.occupancy != referenceOccupancy ||
                    position.pieceBoards != referencePieceBoards ||
                    position.kingSquares != referenceKings) return false;

                // Differentially verify attack detection and attacker counts
                // against the original mailbox implementation.
                for (int target = 0; target < 64; ++target) {
                    for (int color : {1, -1}) {
                        if (isSquareAttacked(position, target, color) !=
                            isSquareAttackedReference(position, target, color)) return false;
                        int fastLeast = INF, referenceLeast = INF;
                        const int fastCount = countAttackers(position, target, color, &fastLeast);
                        const int referenceCount = countAttackersReference(position, target, color, &referenceLeast);
                        if (fastCount != referenceCount || fastLeast != referenceLeast) return false;
                    }
                }

                uint64_t referenceRepetition = recomputePositionHash(position);
                if (position.ep >= 0 && !hasLegalEnPassantCapture(position)) {
                    Position normalized = position;
                    normalized.ep = -1;
                    referenceRepetition = recomputePositionHash(normalized);
                }
                return repetitionHash(position) == referenceRepetition;
            };

            auto samePosition = [](const Position& a, const Position& b) {
                return a.board == b.board && a.side == b.side &&
                    a.castling == b.castling && a.ep == b.ep &&
                    a.halfmove == b.halfmove && a.fullmove == b.fullmove &&
                    a.hashKey == b.hashKey && a.occupancy == b.occupancy &&
                    a.pieceBoards == b.pieceBoards && a.kingSquares == b.kingSquares;
            };
            bool valid = hashMatchesReference(game.current);
            uint64_t checked = 1;
            const auto moves = legalMoves(game.current);
            for (const Move& move : moves) {
                Position child = game.current;
                const Position referenceChild = makeMove(game.current, move);
                UndoState undo;
                makeMoveInPlace(child, move, undo);
                ++checked;
                if (!hashMatchesReference(child) || !samePosition(child, referenceChild)) {
                    valid = false;
                    break;
                }
                unmakeMoveInPlace(child, move, undo);
                if (!samePosition(child, game.current)) {
                    valid = false;
                    break;
                }
            }
            if (valid) {
                std::cout << "info string hashcheck ok positions " << checked
                          << " make-unmake roundtrips ok" << std::endl;
            } else {
                std::cout << "info string hashcheck FAILED after " << checked << " positions" << std::endl;
            }
        } else if (command == "perft") {
            stopAndJoin();
            stopFlag.store(false, std::memory_order_relaxed);
            int depth = 1;
            in >> depth;
            const auto begin = std::chrono::steady_clock::now();
            const uint64_t nodes = perft(game.current, std::max(0, std::min(8, depth)));
            const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin).count();
            std::cout << "info string perft depth " << depth << " nodes " << nodes << " time " << ms << std::endl;
        } else if (command == "d") {
            stopAndJoin();
            stopFlag.store(false, std::memory_order_relaxed);
            for (int r = 7; r >= 0; --r) {
                std::string row;
                for (int f = 0; f < 8; ++f) {
                    const int pc = game.current.board[r * 8 + f];
                    char c = '.';
                    if (pc) {
                        const char chars[] = " PNBRQK";
                        c = chars[typeOf(pc)];
                        if (pc < 0) c = char(std::tolower(static_cast<unsigned char>(c)));
                    }
                    row += c; row += ' ';
                }
                std::cout << row << std::endl;
            }
        }
    }
    stopAndJoin();
    return 0;
}
