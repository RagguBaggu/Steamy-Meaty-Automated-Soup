#include "Randomizer/Characters.h"

namespace Randomizer {

namespace {

constexpr Character kSmb1[] = {Character::Smb1Mario, Character::Smb1Luigi};
constexpr Character kSmbll[] = {Character::SmbllMario, Character::SmbllLuigi};
constexpr Character kSmb2u[] = {Character::Smb2Mario, Character::Smb2Luigi, Character::Smb2Toad, Character::Smb2Peach};
constexpr Character kSmb3[] = {Character::Smb3Mario, Character::Smb3Luigi};

} // namespace

uint8_t CharacterGame(Character c) {
    switch (c) {
        case Character::Smb1Mario: case Character::Smb1Luigi: return 0;
        case Character::SmbllMario: case Character::SmbllLuigi: return 1;
        case Character::Smb2Mario: case Character::Smb2Luigi: case Character::Smb2Toad: case Character::Smb2Peach: return 2;
        case Character::Smb3Mario: case Character::Smb3Luigi: return 3;
    }
    return 0;
}

uint8_t CharacterIndex(Character c) {
    switch (c) {
        case Character::Smb1Luigi: case Character::SmbllLuigi: case Character::Smb2Luigi: case Character::Smb3Luigi: return 1;
        case Character::Smb2Toad: return 2;
        case Character::Smb2Peach: return 3;
        default: return 0;
    }
}

Persona CharacterPersona(Character c) { return static_cast<Persona>(CharacterIndex(c)); }

const char* CharacterName(Character c) {
    switch (c) {
        case Character::Smb1Mario: return "SMB1 Mario";
        case Character::Smb1Luigi: return "SMB1 Luigi";
        case Character::SmbllMario: return "Lost Levels Mario";
        case Character::SmbllLuigi: return "Lost Levels Luigi";
        case Character::Smb2Mario: return "SMB2 Mario";
        case Character::Smb2Luigi: return "SMB2 Luigi";
        case Character::Smb2Toad: return "SMB2 Toad";
        case Character::Smb2Peach: return "SMB2 Peach";
        case Character::Smb3Mario: return "SMB3 Mario";
        case Character::Smb3Luigi: return "SMB3 Luigi";
    }
    return "?";
}

std::span<const Character> CharactersOf(uint8_t game) {
    if (game == 0) return kSmb1;
    if (game == 1) return kSmbll;
    if (game == 2) return kSmb2u;
    if (game == 3) return kSmb3;
    return {};
}

Character CharacterFor(uint8_t game, Persona persona) {
    const std::span<const Character> all = CharactersOf(game);
    for (Character c : all) {
        if (CharacterPersona(c) == persona) return c;
    }
    return all.empty() ? Character::Smb1Mario : all[0];
}

Character CharacterAt(uint8_t game, uint8_t index) {
    return CharacterFor(game, static_cast<Persona>(index & 3));
}

} // namespace Randomizer
