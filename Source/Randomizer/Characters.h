#pragma once

#include <cstdint>
#include <span>

// The randomizer's player characters (docs/RANDOMIZER_PLAN.md §6, R4 unit 6):
// every character each game can play as, natively. A level is always played
// by one of its own game's characters (guest players, any character in any
// game, are R6); which one is the seed's (Record::characterMap, the Mario
// randomizer) or the settings' (GameSettings::playAs), and each keeps his own
// power-up between levels and games (Store's profiles).
namespace Randomizer {

enum class Character : uint8_t {
    Smb1Mario,
    Smb1Luigi,
    SmbllMario,
    SmbllLuigi,
    Smb2Mario,
    Smb2Luigi,
    Smb2Toad,
    Smb2Peach,
    Smb3Mario,
    Smb3Luigi,
};
inline constexpr int kCharacterCount = 10;

// Who a character is, whatever the game: "always play as Luigi" means each
// game's Luigi (in R4); Toad and Peach, whom only SMB2 has, are Mario
// elsewhere.
enum class Persona : uint8_t { Mario, Luigi, Toad, Peach };

uint8_t CharacterGame(Character c);    // 0 SMB1, 1 SMBLL, 2 SMB2U, 3 SMB3
uint8_t CharacterIndex(Character c);   // its number in its own game (0 Mario, 1 Luigi, 2 Toad, 3 Peach)
Persona CharacterPersona(Character c);
const char* CharacterName(Character c); // "SMB3 Luigi"
// `game`'s characters, in their own order.
std::span<const Character> CharactersOf(uint8_t game);
// `game`'s character for `persona`, Mario if it has none.
Character CharacterFor(uint8_t game, Persona persona);
// `game`'s character number `index` (CharacterIndex), Mario if it has none.
Character CharacterAt(uint8_t game, uint8_t index);

} // namespace Randomizer
