// SMB1 player/physics probe -- the port half of milestone M2f.
//
// Boots the real cartridge path headlessly (shell -> game select ->
// SMB1 -> world 1-1), drives the player with a *fixed* input script and
// prints the player's whole physics state once per frame. The other half
// is `smb1_player_probe.lua`, which runs the same script on the real ROM
// in Mesen and prints the identical layout; `compare.py` diffs the two.
//
// Anchor: the first frame with GameMode ($0770) = 1, level state ($0772)
// = 3 and player state ($000F) = 8 (the normal in-level state). Trace
// frame t = 0 is the frame after that. The Lua probe anchors on exactly
// the same condition.
//
// `--entry` switches to the second, input-free trace: the level-entry
// sequence (the fades, the shared loader's sub-states, the preview
// screen and the hand-off to gameplay), matching
// `smb1_level_entry_probe.lua`. It exists because the physics compare
// left one column disagreeing -- $0009, the frame counter, which only
// advances while no fade is running.
//
// Run it from the repo root (Assets/ and Save/ resolve relative to the
// working directory):
//     build\windows-debug\Debug\Smb1PlayerProbe.exe > port.txt
//     build\windows-debug\Debug\Smb1PlayerProbe.exe --entry > port_entry.txt

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "Assets/AssetStore.h"
#include "Core/APU.h"
#include "Core/Bus.h"
#include "Core/DMA.h"
#include "Core/HDMA.h"
#include "Core/IRQ.h"
#include "Core/Input.h"
#include "Core/PPU.h"
#include "Core/SpcSongProvider.h"
#include "Games/SMAS/Cartridge.h"
#include "Games/SMBLL/Game.h"
#include "Games/SMAS/SaveData.h"
#include "Packs/Pack.h"
#include "Packs/Runtime.h"

namespace {

// ---------------------------------------------------------------------
// The input script. KEEP IN SYNC with smb1_player_probe.lua.
// Each entry is {first trace frame it applies to, buttons}; letters are
// R/L/U/D = d-pad, B = jump, Y = run, A/X = the alternate jump/run, S =
// Start, s = Select.
// ---------------------------------------------------------------------
struct ScriptEntry {
    int fromFrame;
    const char* buttons;
};

constexpr ScriptEntry kScript[] = {
    {0, ""},        // settle: no input, the player just stands
    {20, "R"},      // walk right from rest (walk acceleration + top speed)
    {50, ""},       // release: friction decelerates back to a stop
    {70, "RY"},     // run right (run acceleration + the higher top speed)
    {110, "L"},     // hold left at full run speed: the skid and turnaround
    {130, ""},      // coast to a stop
    {140, "B"},     // standing jump, B released at t=148 -> a short hop
    {148, ""},      // fall and land
    {170, "RY"},    // run right again, this time long enough to hit $28
    {210, "RYB"},   // jump at full running speed: DATA_03B4A0's impulse
    {230, "RY"},    // still airborne -- air control, then the landing
    {260, "LY"},    // reverse: an air turn, then a skid at full speed
    {290, ""},      // release everything and settle
};
constexpr int kScriptLength = 300;

// The stomp script (M3i). The M2f script above runs at full speed and
// sails clean over 1-1's first Goomba, so the compare has never touched
// a contact path. This one walks -- deliberately not running -- into the
// same Goomba and jumps so that the descent lands on its head, which
// reaches CODE_03DF15's stomp-or-hurt decision, CODE_03E012's ordinary
// stomp, CODE_03E7ED's flattened-enemy branch and the score popup.
//
// The player deliberately *stops* and lets the Goomba walk into him
// rather than closing on it. Walking into it head-on closes at about
// 1.7px per frame and leaves only an 8-frame window in which the jump
// stomps -- narrow enough that the console missed it on the first run,
// landing just past the Goomba. Standing still drops the closing speed
// to ~0.7px/frame and widens the window to roughly frames 186-238, so a
// few frames of divergence between the two sides no longer decides
// whether contact happens at all. Jump at 210 is near its centre.
// KEEP IN SYNC with the Lua probe's SCRIPTS.stomp.
constexpr ScriptEntry kStompScript[] = {
    {0, ""},     // settle: the anchor frame wants no input
    {20, "R"},   // walk right from rest -- no Y, the approach is slow
    {180, ""},   // stop at X $118 and let the Goomba come to us
    {210, "B"},  // jump straight up; the Goomba walks in underneath
    {224, ""},   // release B; the descent lands on its head at t=244
};
constexpr int kStompScriptLength = 300;

// M3j: the three interaction scripts -- a power-up, taking damage, and a
// shell kick. All three use the stomp script's geometry lesson: the
// player parks and lets the thing come to him, so no event depends on a
// few frames of timing. KEEP IN SYNC with the Lua probe's SCRIPTS.
//
// power (1-1): stomp the Goomba (it blocks the way), then bump the $E8
// block at level X $150 and collect the mushroom.
//
// **The block is bumped on the way back, not on the way past.** Only a
// ~12-frame window of jump frames lands under $150 rather than one of
// the bricks either side, and hanging that on a 300-frame approach is
// what made the console bump a brick instead. So the player first walks
// straight past the blocks into the pipe, which stops him at exactly
// X $1B2 however he got there -- a wall is the one position that cannot
// drift -- and only then turns back left to jump. That cuts the
// drift-exposed stretch from ~300 frames to ~78. The window is unchanged
// at 474-483; the jump sits in its centre.
//
// Collection then uses the same wall again: the mushroom emerges on the
// brick row, walks right, drops off the end, and the player -- back
// wedged against the pipe -- is stood where it must arrive.
//   t=487 block bumped ($0645 $E8 -> $27, $FC at t=500), t=640
//   collected ($0756 0->1), t=647 $0754 1->0, grow ends t=684.
constexpr ScriptEntry kPowerScript[] = {
    {0, ""},     {20, "R"},   {180, ""},   {210, "B"},  {224, ""},
    {275, "R"},  // walk right *past* the blocks into the pipe: X $1B2, t=378
    {400, "L"},  // then back left -- the pipe has re-anchored the position
    {478, "LB"}, // jump under the $E8 block (window 474-483, centred)
    {492, "L"},
    {518, "R"},  // return to the pipe and wait for the mushroom
};
// damage (1-1): big Mario is *staged* (see kDamagePokes), so this is
// exactly the stomp script's approach with the jump taken out -- walk
// right, stop at 180, and let 1-1's first Goomba walk into a player who
// is standing on the ground. Grounded contact is what makes it damage
// instead of a stomp. Stable for stop frames 170-190.
//   t=238 hurt ($07AE, player Y $B0), t=253 $0754 0->1 (shrink).
constexpr ScriptEntry kDamageScript[] = {
    {0, ""}, {20, "R"}, {180, ""},
};

// Staged writes a script set applies at the start of a trace frame, the
// same idea as --poke and the same thing the M3e/M3f checks did. The Lua
// makes the identical writes at the identical frame, so the comparison
// stays honest -- this stages a *starting state*, it does not stage the
// behaviour under test.
struct ScriptPoke {
    uint32_t address;
    uint8_t value;
    int frame;
};

// Being big is damage's precondition, not its subject. Reaching it by
// play costs ~700 frames of pipe-jumping whose jump *phase* decides
// whether the third Goomba is stomped or walked into -- a coin flip the
// compare would read as a divergence. Staged, damage reuses the stomp
// script's own verified approach: identical input through t=180.
constexpr ScriptPoke kDamagePokes[] = {
    {0x0754, 0x00, 0},  // CurrentSize = big
    {0x0756, 0x01, 0},  // CurrentPowerUp = big
};
// shell (**5-1**, not 1-1): 1-1 has no Koopa a script can reach, so this
// needs another level -- and it has to be a *world's first* level,
// because SMB1's file-select picks a world, not a level. 3-2 was the
// first candidate found but is unreachable without playing 3-1; 5-1 has
// a green Koopa from frame 0 and is selectable directly.
//
// The same park-and-wait stomp turns it into a shell and the player,
// landing beside it, kicks it.
//   t=256 stomped ($0029 $00 -> $04), t=280 kicked ($0029 -> $84 and
//   $005E -> $30, DATA_03DE51's rightward kick), t=356 gone.
// Jump window 213-234 for a rightward kick (236+ kicks it left); 223 is
// centred.
constexpr ScriptEntry kShellScript[] = {
    {0, ""},    {20, "R"},  {80, ""},  {223, "B"}, {237, ""},
};

// The columns the three interaction scripts add on top of the player
// set. Slot $09 is where Blocks.cpp puts a power-up -- outside the
// slots 0-5 the sprite columns cover, which is why the mushroom looked
// invisible at first.
constexpr uint16_t kInteractionColumns[] = {
    0x0019, 0x0025, 0x0032, 0x0082, 0x0223, 0x0241,  // slot $09: exists/ID/status/X/Y
    0x0754, 0x0756, 0x070B, 0x07AE,  // size, power-up, grow animation, hurt timer
    0x005E,                          // slot 0 X speed -- the kicked shell's $30/$D0
    0x0645,                          // the $150 power-up block's Map16 byte
};

// bowser (1-1). He is unreachable by play -- `--run` cannot survive a
// castle, and the file-select picks a world, not a level, so no console
// run can start in an x-4 either. So he is *staged*: writing his ID to
// $06CD (Level_SpriteToSpawnFromGeneratorObject) makes the next empty
// slot spawn him through CODE_03C4C7 and run the real
// initialisation dispatch, exactly as a generator object would.
//
// The script is the verified stomp: its first 244 frames clear 1-1's
// Goomba out of the way (byte-exact against the cartridge), and Bowser
// is staged at 280, once the slot it frees is empty again.
//
// His main routine then runs for real -- the first execution of that
// code anywhere. Expect HP $05, $0363 toggling 00/01 as he turns,
// $0364 counting $20 down to $00 and reloading, and $014C cycling his
// three tile rows while he walks right and bobs.
//
// What this does NOT reach: the bridge, the axe and the lava check all
// need castle geometry. Those stay unverified until a run can start in
// an x-4.
constexpr ScriptEntry kBowserScript[] = {
    {0, ""}, {20, "R"}, {180, ""}, {210, "B"}, {224, ""},
};

constexpr ScriptPoke kBowserPokes[] = {
    {0x06CD, 0x2D, 280},  // SpriteToSpawnFromGeneratorObject = Bowser
    // Seed the RNG as well. Bowser is the first thing any compare script
    // reads it through -- his wander range and his jump delay are both
    // DATA_03D55A[RandomByte1,x & 3] -- and the two sides arrive at the
    // anchor with the shift register at *different points in the same
    // sequence*: the first Bowser run measured the cartridge running
    // exactly 86 frames behind the port, a 100% match at that offset.
    // The RNG is not what is under test here, Bowser's response to it
    // is, so it is staged like damage's bigness. All seven bytes are
    // needed -- $07B7-$07BD is one shift register, and seeding four
    // would leave the rest to diverge. The values are a real state
    // lifted from a port run, not invented.
    {0x07B7, 0xD2, 280}, {0x07B8, 0xF3, 280}, {0x07B9, 0x56, 280},
    {0x07BA, 0xB0, 280}, {0x07BB, 0x1D, 280}, {0x07BC, 0x7D, 280},
    {0x07BD, 0x47, 280},
};

// Bowser's own state, from SpritesBowser.cpp's table of his RAM. Kept
// separate from kInteractionColumns so power/damage/shell keep the exact
// 77 columns their console logs hold.
constexpr uint16_t kBowserColumns[] = {
    0x0283,  // CurrentHP
    0x0363,  // FacingPhase: bit 0 which way he looks, bit 7 breathing
    0x0364,  // WaitBeforeBreakingNextBridgeSegment
    0x0365,  // XAcceleration
    0x0366,  // InitialXPosLo
    0x0368,  // his slot
    0x0369,  // BrokenBridgeSegments
    0x03CA,  // WoozyEffectAnimationFrame
    0x03CB,  // FeelingWoozyFlag
    0x014C,  // DATA_05CF74's tile-row pick for this frame
    // The RNG, because Bowser reads it: his jump delay and his wander
    // range are both DATA_03D55A[RandomByte1,x & 3]. Nothing in the 65
    // base columns is RNG-driven, so a divergence here has been
    // invisible to every compare so far -- and the first Bowser run
    // disagreed on exactly this, his jump delay coming out $21 in the
    // port where the cartridge used $11 (index 0 against index 2).
    0x07B7, 0x07B8, 0x07B9, 0x07BA, 0x07BB, 0x07BC, 0x07BD,  // RandomByte1..7
};

// A named input script, its length, and the window of trace frames it
// actually prints. The window matters: the Mesen Script Window's log
// pane is a ring buffer that silently drops the oldest lines, so a
// 900-frame script has to report only the ~140 frames its event lives
// in. HDR is always printed.
struct NamedScript {
    const char* name;
    const ScriptEntry* entries;
    int count;
    int length;
    int printFrom;
    int printTo;
    const uint16_t* extraColumns;  // appended to kColumns; nullptr = just the 65
    int extraColumnCount;
    int world;  // 0-based; -1 leaves the default (1-1)
    int level;
    const ScriptPoke* pokes;
    int pokeCount;
};

constexpr NamedScript kNamedScripts[] = {
    {"m2f", kScript, static_cast<int>(std::size(kScript)), kScriptLength, 0, 299, nullptr, 0, -1,
     -1, nullptr, 0},
    {"stomp", kStompScript, static_cast<int>(std::size(kStompScript)), kStompScriptLength, 0, 299,
     nullptr, 0, -1, -1, nullptr, 0},
    {"power", kPowerScript, static_cast<int>(std::size(kPowerScript)), 720, 460, 720,
     kInteractionColumns, static_cast<int>(std::size(kInteractionColumns)), -1, -1, nullptr, 0},
    {"damage", kDamageScript, static_cast<int>(std::size(kDamageScript)), 320, 200, 320,
     kInteractionColumns, static_cast<int>(std::size(kInteractionColumns)), -1, -1, kDamagePokes,
     static_cast<int>(std::size(kDamagePokes))},
    {"shell", kShellScript, static_cast<int>(std::size(kShellScript)), 420, 240, 380,
     kInteractionColumns, static_cast<int>(std::size(kInteractionColumns)), 4, 0, nullptr, 0},
    {"bowser", kBowserScript, static_cast<int>(std::size(kBowserScript)), 520, 280, 520,
     kBowserColumns, static_cast<int>(std::size(kBowserColumns)), -1, -1, kBowserPokes,
     static_cast<int>(std::size(kBowserPokes))},
};
// The dumped columns, in order. Same list, same order, in the Lua probe.
constexpr uint16_t kColumns[] = {
    0x0009,  // Global_FrameCounter
    0x000A,  // ControllerABXYHeld
    0x000B,  // ControllerUpDownHeld
    0x000C,  // ControllerLeftRightHeld
    0x000F,  // Player_CurrentState
    0x0028,  // Level_Player_CurrentPhysicsType
    0x005D,  // Player_XSpeed
    0x0700,  // |XSpeed|
    0x0705,  // sub X speed
    0x0703,  // skidding
    0x0706,  // jump minimum height
    0x0709,  // current gravity
    0x070A,  // falling gravity
    0x0219,  // Player_XPosLo
    0x0078,  // Player_XPosHi
    0x0401,  // Player sub X pos
    0x0237,  // Player_YPosLo
    0x00BB,  // Player_YPosHi
    0x041C,  // Player_SubYPos
    0x043C,  // Player_SubYSpeed
    0x00A0,  // Player_YSpeed
    0x0202,  // Player facing direction
    0x0755,  // player X within the screen (the scroll trigger)
    0x03AD,  // player screen X lo
    0x03B8,  // player screen Y
    0x071A,  // CurrentLayer1XPosHi
    0x073F,  // CurrentLayer1XPosLo
    0x0770,  // Global_GameMode
    0x0772,  // Level_CurrentState
    // M3h: the live sprite population, slots 0-5. Same six bases,
    // same order, in smb1_player_probe.lua -- the physics compare now
    // runs against a 1-1 with its real enemies in it.
    0x0010, 0x0011, 0x0012, 0x0013, 0x0014, 0x0015,  // NorSpr_SpriteSlotExistsFlag,0-5
    0x001C, 0x001D, 0x001E, 0x001F, 0x0020, 0x0021,  // NorSpr_SpriteID,0-5
    0x0029, 0x002A, 0x002B, 0x002C, 0x002D, 0x002E,  // NorSpr_SpriteStatusFlags,0-5
    0x0079, 0x007A, 0x007B, 0x007C, 0x007D, 0x007E,  // NorSpr_XPosHi,0-5
    0x021A, 0x021B, 0x021C, 0x021D, 0x021E, 0x021F,  // NorSpr_XPosLo,0-5
    0x0238, 0x0239, 0x023A, 0x023B, 0x023C, 0x023D,  // NorSpr_YPosLo,0-5
};

// --entry mode. Same list, same order, in smb1_level_entry_probe.lua.
constexpr uint16_t kEntryColumns[] = {
    0x0770,  // Global_GameMode
    0x0772,  // Level_CurrentState
    0x073C,  // the shared loader's sub-state
    0x000F,  // Player_CurrentState
    0x0E7F,  // Global_FadeDirection
    0x1201,  // Global_ScreenDisplayRegisterMirror (the brightness)
    0x0009,  // Global_FrameCounter
    0x000E,  // the fade's "engine already ran this fade" latch
    0x0E66,  // skips that engine call entirely
    0x0774,
};
// --sprites mode: slots 0-5 of the normal-sprite tables, five bytes
// each. Same order in smb1_sprite_probe.lua (M3h).
constexpr uint16_t kSpriteColumnBases[] = {
    0x0010,  // NorSpr_SpriteSlotExistsFlag
    0x001C,  // NorSpr_SpriteID
    0x0029,  // NorSpr_SpriteStatusFlags
    0x0079,  // NorSpr_XPosHi
    0x021A,  // NorSpr_XPosLo
    0x0238,  // NorSpr_YPosLo
};
constexpr int kSpriteSlots = 6;

// --oam mode: one normal-sprite slot's six OAM entries and their six
// tile-size bytes, plus the thrown hammer's single entry. The two live
// at different bases -- a normal sprite's index (RAM_SMB1_Level_
// SpriteOAMIndexTable+1,x) counts from OAM entry $40, the hammer's
// (+$1D,x) from entry $00 -- which is exactly what the drawing routines
// in bank $05 assume.
constexpr uint16_t kOAMBuffer = 0x0800;
constexpr uint16_t kOAMTileSizeBuffer = 0x0C00;
constexpr uint16_t kSpriteOAMIndexTable = 0x0B45;
constexpr uint16_t kSpriteOAMOrigin = kOAMBuffer + 0x40 * 4;
constexpr uint16_t kSpriteOAMSizeOrigin = kOAMTileSizeBuffer + 0x40 * 4;

constexpr int kEntryFrames = 240;
constexpr int kEntrySettleFrames = 25;

// --run replaces the script with "hold right and run", which is how to
// get the camera far enough into a level for its later sprites to spawn.
// It is a survey tool, not part of the M2f compare.
bool gRunScript = false;

// --pad2 mirrors the script onto port 2 once the script is running,
// for the paths that read the *other* player's controller -- the pause
// menu reads the pad belonging to CurrentCharacter, so staging a Luigi
// save needs one.
bool gMirrorToPad2 = false;

// --script does the same with an explicit "FRAME:BUTTONS,..." list, for
// input the fixed physics script has no reason to contain -- Start, to
// open the pause menu, and the d-pad presses that work it.
std::vector<ScriptEntry> gCustomScript;
std::vector<std::string> gCustomButtons;

const NamedScript* gNamedScript = nullptr;

const char* ButtonsFor(int frame) {
    if (gNamedScript != nullptr) {
        const char* buttons = gNamedScript->entries[0].buttons;
        for (int entry = 0; entry < gNamedScript->count; ++entry) {
            if (gNamedScript->entries[entry].fromFrame > frame) {
                break;
            }
            buttons = gNamedScript->entries[entry].buttons;
        }
        return buttons;
    }
    if (gRunScript) {
        // Run right, jumping on a fixed cadence so a wall or a gap does
        // not park the survey a hundred pixels into the level.
        return (frame % 40) < 14 ? "RYB" : "RY";
    }
    if (!gCustomScript.empty()) {
        const char* custom = "";
        for (const ScriptEntry& entry : gCustomScript) {
            if (entry.fromFrame > frame) {
                break;
            }
            custom = entry.buttons;
        }
        return custom;
    }
    const char* buttons = kScript[0].buttons;
    for (const ScriptEntry& entry : kScript) {
        if (entry.fromFrame > frame) {
            break;
        }
        buttons = entry.buttons;
    }
    return buttons;
}

uint16_t PadFor(const char* buttons) {
    uint16_t pad = 0;
    for (const char* c = buttons; *c != '\0'; ++c) {
        switch (*c) {
            case 'R': pad |= Soup::Input::kRight; break;
            case 'L': pad |= Soup::Input::kLeft; break;
            case 'U': pad |= Soup::Input::kUp; break;
            case 'D': pad |= Soup::Input::kDown; break;
            case 'B': pad |= Soup::Input::kB; break;
            case 'Y': pad |= Soup::Input::kY; break;
            case 'A': pad |= Soup::Input::kA; break;
            case 'X': pad |= Soup::Input::kX; break;
            case 'S': pad |= Soup::Input::kStart; break;
            case 's': pad |= Soup::Input::kSelect; break;
            default: break;
        }
    }
    return pad;
}

// --replay: a console run of smbll_ending_probe.lua (in the Mesen scripts
// folder), replayed. The log carries a low-WRAM snapshot taken after the
// main-loop pass that set $0770 to 2, the pad for every pass after it,
// what the four APU ports read, and rows of state for
// smbll_replay_compare.py. Only the last run in the log counts.
struct ReplayLog {
    std::vector<uint8_t> wram = std::vector<uint8_t>(0x2000, 0);
    std::vector<uint16_t> columns;                // HDR
    std::map<int, std::string> pads;              // I: pass -> letters from then on
    std::map<int, std::array<uint8_t, 4>> ports;  // A: pass -> what the ports read after it
    uint32_t slotAddress = 0;                     // the first S line
    std::vector<uint8_t> slot;
    std::vector<uint8_t> topScore;                // the first T line
    int lastPass = -1;
    bool complete = false;
    // "ports=reads" in the TRACE BEGIN line: each A entry is what the CPU
    // read *during* that pass (a read hook), not a peek after it, so it is
    // fed to the same pass. (Mesen's debug peek of $2140-$2143 always
    // returns 0, which is what the first console log recorded.)
    bool portsAreReads = false;
    // G lines: SMAS-global SRAM outside the save slot, as it was at the
    // trigger. The ending reads some of it -- $70000F, SMB1's heart-eyes
    // flag, picks the close-up SMBLL shows.
    std::vector<std::pair<uint32_t, std::vector<uint8_t>>> sram;
};

bool LoadReplayLog(const char* path, ReplayLog& log) {
    std::ifstream in(path);
    if (!in) {
        return false;
    }
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        lines.push_back(line);
    }
    size_t begin = lines.size();
    for (size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].rfind("TRACE BEGIN smbll_ending_probe", 0) == 0) {
            begin = i;
            log.portsAreReads = lines[i].find("ports=reads") != std::string::npos;
        }
    }
    if (begin == lines.size()) {
        return false;
    }
    auto hexByte = [](const std::string& text, size_t at) {
        return static_cast<uint8_t>(std::stoul(text.substr(at, 2), nullptr, 16));
    };
    bool sawStartSave = false;
    for (size_t i = begin; i < lines.size(); ++i) {
        std::istringstream fields(lines[i]);
        std::string tag;
        fields >> tag;
        if (tag == "HDR") {
            std::string token;
            fields >> token; // "t"
            while (fields >> token) {
                log.columns.push_back(static_cast<uint16_t>(std::stoul(token, nullptr, 16)));
            }
        } else if (tag == "W") {
            std::string address, hex;
            fields >> address >> hex;
            const uint32_t base = std::stoul(address, nullptr, 16);
            for (size_t k = 0; k + 1 < hex.size(); k += 2) {
                if (base + k / 2 < log.wram.size()) {
                    log.wram[base + k / 2] = hexByte(hex, k);
                }
            }
        } else if (tag == "G") {
            std::string address, hex;
            fields >> address >> hex;
            std::vector<uint8_t> bytes;
            for (size_t k = 0; k + 1 < hex.size(); k += 2) {
                bytes.push_back(hexByte(hex, k));
            }
            log.sram.emplace_back(static_cast<uint32_t>(std::stoul(address, nullptr, 16)),
                                  std::move(bytes));
        } else if (tag == "S" && !sawStartSave) {
            std::string address, byte;
            fields >> address;
            log.slotAddress = std::stoul(address, nullptr, 16);
            while (fields >> byte) {
                log.slot.push_back(hexByte(byte, 0));
            }
        } else if (tag == "T" && !sawStartSave) {
            std::string byte;
            while (fields >> byte) {
                log.topScore.push_back(hexByte(byte, 0));
            }
            sawStartSave = true;
        } else if (tag == "A") {
            std::string entry;
            while (fields >> entry) {
                const size_t colon = entry.find(':');
                const int pass = std::stoi(entry.substr(0, colon));
                const std::string hex = entry.substr(colon + 1);
                std::array<uint8_t, 4> read{};
                for (size_t k = 0; k < 4; ++k) {
                    read[k] = hexByte(hex, k * 2);
                }
                log.ports[pass] = read;
                log.lastPass = std::max(log.lastPass, pass);
            }
        } else if (tag == "I") {
            int pass = 0;
            std::string letters;
            fields >> pass >> letters;
            log.pads[pass] = letters == "-" ? "" : letters;
        } else if (tag == "R") {
            int pass = 0;
            fields >> pass;
            log.lastPass = std::max(log.lastPass, pass);
        } else if (lines[i] == "TRACE COMPLETE") {
            log.complete = true;
            break;
        }
    }
    return !log.columns.empty();
}

// The console's side of the four APU ports, fed from the log: the probe
// has no sound engine, and without one a port reads back the CPU's own
// last write, which never lets CODE_0E81E3's "the music has finished"
// wait end. Writes go nowhere.
//
// `echo` (--replay-echo) instead reads back the CPU's own last write, the
// way the probe's silent provider does, for replaying a --record-replay
// log: that side's echo is instant, which a once-per-pass port log cannot
// express.
class ReplayPortsProvider : public Soup::Audio::ISongProvider {
public:
    std::array<uint8_t, 4> read{};
    bool echo = false;
    void PlayMusic(uint8_t) override {}
    void PlaySoundEffect(uint8_t) override {}
    void StopAll() override {}
    void RenderAudio(int16_t* out, size_t frameCount, int) override {
        std::fill(out, out + frameCount * 2, static_cast<int16_t>(0));
    }
    bool EmulatesPorts() const override { return true; }
    void WritePort(int port, uint8_t value) override {
        if (echo) {
            read[static_cast<size_t>(port) & 3] = value;
        }
    }
    uint8_t ReadPort(int port) override { return read[static_cast<size_t>(port) & 3]; }
};

// The save slot the --replay log names and the top score, as S/T lines.
void PrintSaveLines(std::FILE* out, Soup::Bus& bus, uint32_t slot) {
    std::fprintf(out, "S %06X", slot);
    for (uint32_t k = 0; k < 8; ++k) {
        std::fprintf(out, " %02X", bus.Read8(slot + k));
    }
    std::fprintf(out, "\nT");
    for (uint32_t k = 0; k < 6; ++k) {
        std::fprintf(out, " %02X", bus.Read8(0x701FE8 + k));
    }
    std::fprintf(out, "\n");
}

// smbll_ending_probe.lua's COLS. KEEP IN SYNC -- the replay itself takes
// its columns from the log's HDR line; this copy is only for
// --record-replay.
constexpr uint16_t kReplayColumns[] = {
    0x0770, 0x0772, 0x075F, 0x0760, 0x075C, 0x075A, 0x07FB, 0x07FC, 0x0F2B,
    0x1680, 0x0776, 0x0B75, 0x0B77, 0x0F80, 0x0F87, 0x0719, 0x0754,
    0x0009, 0x0219, 0x0078, 0x0237, 0x021A, 0x0238, 0x00A1, 0x0B9F, 0x0BA0,
    0x0B9A, 0x0BA3, 0x0749, 0x07B1, 0x07E9, 0x07EA, 0x07EB, 0x0F7D, 0x0F7E,
    0x0F7F, 0x0F81, 0x0F89, 0x03CE, 0x1600, 0x1601, 0x1602, 0x1603,
};

std::string LettersFor(uint16_t pad) {
    std::string letters;
    const std::pair<uint16_t, char> buttons[] = {
        {Soup::Input::kRight, 'R'}, {Soup::Input::kLeft, 'L'}, {Soup::Input::kUp, 'U'},
        {Soup::Input::kDown, 'D'},  {Soup::Input::kB, 'B'},    {Soup::Input::kY, 'Y'},
        {Soup::Input::kA, 'A'},     {Soup::Input::kX, 'X'},    {Soup::Input::kStart, 'S'},
        {Soup::Input::kSelect, 's'},
    };
    for (const auto& [bit, letter] : buttons) {
        if ((pad & bit) != 0) {
            letters += letter;
        }
    }
    return letters;
}

// --record-replay, one RunFrame at a time: `pass` is -2 until $0770 first
// reads 2 (then the snapshot, as the Lua takes it), and counts the passes
// after that. Every pass gets a row -- the Lua's change-only rows are a
// log-size economy the compare does not depend on.
void RecordReplayPass(std::FILE* out, int& pass, const Games::SMBLL::Game& g, Soup::Bus& bus,
                      uint16_t pad) {
    static std::string lastLetters;
    static std::string lastPorts;
    auto portsNow = [&] {
        char text[16];
        std::snprintf(text, sizeof(text), "%02X%02X%02X%02X", bus.Read8(0x2140),
                      bus.Read8(0x2141), bus.Read8(0x2142), bus.Read8(0x2143));
        return std::string(text);
    };
    if (pass == -2) {
        if (g.GameMode() != 2) {
            return;
        }
        std::fprintf(out, "TRACE BEGIN smbll_ending_probe menu_choice=port\nHDR  t   ");
        for (uint16_t column : kReplayColumns) {
            std::fprintf(out, " %04X", column);
        }
        std::fprintf(out, "\n");
        for (uint32_t row = 0; row < 0x2000; row += 0x80) {
            std::string hex;
            bool any = false;
            for (uint32_t k = 0; k < 0x80; ++k) {
                const uint8_t v = g.DebugPeekRam(static_cast<uint16_t>(row + k));
                any = any || v != 0;
                char byte[3];
                std::snprintf(byte, sizeof(byte), "%02X", v);
                hex += byte;
            }
            if (any) {
                std::fprintf(out, "W %04X %s\n", row, hex.c_str());
            }
        }
        PrintSaveLines(out, bus, 0x700010 + bus.Read8(0x700004) + bus.Read8(0x700005) * 256u);
        lastPorts = portsNow();
        lastLetters.clear();
        std::fprintf(out, "A -1:%s\n", lastPorts.c_str());
        pass = 0;
        return;
    }
    const std::string letters = LettersFor(pad);
    if (letters != lastLetters) {
        std::fprintf(out, "I %04d %s\n", pass, letters.empty() ? "-" : letters.c_str());
        lastLetters = letters;
    }
    std::fprintf(out, "R %04d", pass);
    for (uint16_t column : kReplayColumns) {
        std::fprintf(out, " %02X", g.DebugPeekRam(column));
    }
    std::fprintf(out, "\n");
    const std::string ports = portsNow();
    if (ports != lastPorts) {
        std::fprintf(out, "A %d:%s\n", pass, ports.c_str());
        lastPorts = ports;
    }
    ++pass;
}

} // namespace

int main(int argc, char** argv) {
    std::string assetsDir = "Assets";
    std::string saveDir = "Save";
    bool entryMode = false;
    bool spriteMode = false;
    bool toadMode = false;
    bool demoMode = false;
    bool smbllMode = false;         // --smbll: boot SMBLL's M0 skeleton
    bool smbllTrace = false;        // --trace: with --smbll, SMBLL M2's physics compare
    bool smbllLuigi = false;        // --luigi: with --smbll --trace, pick LUIGI GAME
    bool smbllLiveSprites = false;  // --live-sprites: with --smbll --trace, do not clear the slots
    bool map16Mode = false;         // --map16: with --smbll, dump the $0500 metatile buffer
    const char* replayPath = nullptr; // --replay LOG: with --smbll, replay smbll_ending_probe.lua
    bool replayNoVBlank = false;    // --replay-no-vblank: skip the snapshot pass's own VBlank
    bool replayEcho = false;        // --replay-echo: ports read back the CPU's writes (self-test)
    const char* recordPath = nullptr; // --record-replay FILE: with --smbll, write a --replay log
    const char* gfxMode = nullptr;  // --gfx vram|cgram|oam|screen
    int gfxAtFrame = -1;            // --at N (default: the window's end)
    const char* ppmPath = nullptr;  // --ppm FILE, with --gfx screen
    // --hide-bg: layers to force off before the --gfx screen render, as a
    // comma list of 1-4 (a BG) or 'obj'. Attributes a pixel defect to a
    // layer without touching game code: if the status bar's garbage
    // columns survive --hide-bg 3, they are not BG3's.
    uint8_t hideLayerMask = 0;
    // --raw-dump PREFIX: PREFIX.vram/.cgram/.oam plus PREFIX.regs, the
    // BG config as text. The --gfx dumps are checksums because Mesen's
    // log pane is small; on this side nothing stops us keeping the bytes,
    // and decoding a tilemap offline is what turns "these pixels are
    // wrong" into "this tile number is wrong".
    const char* rawDumpPrefix = nullptr;
    int windowFrom = -1, windowTo = -1;   // --window FIRST:LAST
    // --start-screen N: load the level at screen N instead of its
    // beginning, which is the same mechanism a checkpoint uses
    // ($075B, read by the loader as it fast-forwards the object
    // stream). Teleporting the player cannot do this -- the level is a
    // sequential stream and the column pipeline has no seek -- so this
    // is the only way to reach the back half of a level, including
    // every flagpole and castle.
    int startScreen = -1;
    // --scroll N: drive the camera N metatiles (16 px each) right through
    // Game::DebugScrollOneMetatile once the level is running, for a long
    // continuous scroll that an input script cannot give (the player dies
    // or gets stuck) and that --start-screen cannot either, since it
    // RELOADS the level and resets anything that accumulates.
    //
    // NOT YET TRUSTWORTHY: as written it outruns the column pipeline. The
    // layer positions advance 16 px per call but DebugScrollOneMetatile
    // returns early on alternate calls, so columns are produced at half
    // the rate the camera moves and even BG1 -- which is byte-exact
    // against the cartridge -- develops unwritten columns. Any gap it
    // reports is the harness's, not the game's. Fix the rate first.
    int scrollMetatiles = 0;
    // --l2check: every frame, verify BG2's VISIBLE columns against the
    // Layer 2 Map16 table they are produced from, and report only the
    // frames that fail. The hills defect is a ~2-column vertical seam
    // that appears only while scrolling, so any single-frame dump can
    // miss it entirely; this is the per-frame version. It reports three
    // distinct failures so they cannot be confused:
    //   CLEAR  a visible column still holds the loader's $0024 fill
    //          (palette 0) rather than BG2's own $1024 blank, i.e. the
    //          column producer never wrote it
    //   ALIEN  a visible column matches no Map16 column at all
    //   JUMP   two adjacent visible columns come from non-consecutive
    //          Map16 columns -- the shape of a seam
    // Only columns inside the visible window are checked: a column the
    // camera has not reached yet is legitimately unwritten, which is the
    // trap that produced three wrong diagnoses before this existed.
    bool l2check = false;
    // --state-digest: after every frame the probe runs, one "D" line of
    // the whole machine state a game keeps -- low WRAM as the running
    // game's DebugPeekRam sees it ($0000-$0007 raw, then a hash per $100
    // page, page 0 from $0008), then hashes of VRAM per 4 KB, CGRAM and
    // OAM. The WRAM migration's gate (wram_gate.py)
    // diffs these, so a byte that moves on a path no column prints still
    // shows up.
    bool stateDigest = false;
    // --audio: the real sound engine, a frame's samples rendered after each
    // frame as the app does; --music-report (implies it): at the end, how
    // long a pack's music replaced a song, and how often a sound effect
    // played over it (docs/EDITOR_PLAN.md §8, E4).
    bool audio = false;
    bool musicReport = false;
    // --relocate-levels: the level-source A/B (docs/EDITOR_PLAN.md §2, E0).
    // SMB1's and The Lost Levels' level-data bank halves ($04/$0E:8000-FFFF)
    // are copied $40 banks up, into the ROM image's free space, and every
    // area is pointed there through Options::levelSource. The game must
    // play identically; only the pointers' bank bytes can differ, which
    // --digest-mask F5,FC,FF leaves out of the digest (run both sides with
    // it). relocation_ab.py drives the comparison.
    bool relocateLevels = false;
    // --pack DIR: a content pack (docs/EDITOR_PLAN.md §5) installed onto the
    // bus and handed to SMB1 and SMBLL as their level entry and source. A
    // pack of the cartridge's own levels (PackCheck --make-vanilla) must play
    // exactly as the cartridge: relocation_ab.py --pack DIR.
    std::string packDir;
    // --relocate-blank: the A/B's positive control -- the same, but the
    // copy is left $FF, so a game that really reads the moved streams plays
    // differently.
    bool relocateBlank = false;
    std::vector<uint16_t> digestMask;
    int oamSlot = -1;
    struct Poke {
        int frame;
        uint32_t address;
        uint8_t value;
    };
    std::vector<Poke> pokes;
    // --ram: extra memory columns appended to whichever mode is running.
    // A survey aid, like --run and --poke: no Mesen counterpart. An
    // address wider than 16 bits is read straight off the bus, which is
    // how the $7E/$7F buffers (the Map16 page, the HDMA tables) are
    // reachable at all.
    std::vector<uint32_t> extraColumns;
    int world = 0;
    int level = 0;
    bool levelWasGiven = false;
    int startFrame = 80;
    int scriptLength = kScriptLength;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--assets") == 0 && i + 1 < argc) {
            assetsDir = argv[++i];
        } else if (std::strcmp(argv[i], "--save") == 0 && i + 1 < argc) {
            saveDir = argv[++i];
        } else if (std::strcmp(argv[i], "--entry") == 0) {
            entryMode = true;
        } else if (std::strcmp(argv[i], "--sprites") == 0) {
            spriteMode = true;
        } else if (std::strcmp(argv[i], "--toad") == 0) {
            toadMode = true;
        } else if (std::strcmp(argv[i], "--smbll") == 0) {
            smbllMode = true;
        } else if (std::strcmp(argv[i], "--trace") == 0) {
            smbllTrace = true;
        } else if (std::strcmp(argv[i], "--luigi") == 0) {
            smbllLuigi = true;
        } else if (std::strcmp(argv[i], "--live-sprites") == 0) {
            smbllLiveSprites = true;
        } else if (std::strcmp(argv[i], "--replay") == 0 && i + 1 < argc) {
            replayPath = argv[++i];
        } else if (std::strcmp(argv[i], "--replay-no-vblank") == 0) {
            replayNoVBlank = true;
        } else if (std::strcmp(argv[i], "--replay-echo") == 0) {
            replayEcho = true;
        } else if (std::strcmp(argv[i], "--record-replay") == 0 && i + 1 < argc) {
            recordPath = argv[++i];
        } else if (std::strcmp(argv[i], "--map16") == 0) {
            map16Mode = true;
        } else if (std::strcmp(argv[i], "--demo") == 0) {
            demoMode = true;
        } else if (std::strcmp(argv[i], "--script") == 0 && i + 1 < argc) {
            // --script FRAME:BUTTONS[,FRAME:BUTTONS...], same letters as
            // the fixed script. An empty BUTTONS means "release".
            const std::string list = argv[++i];
            size_t at = 0;
            for (;;) {
                const size_t comma = list.find(',', at);
                const std::string item =
                    list.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
                const size_t colon = item.find(':');
                if (colon == std::string::npos) {
                    std::fprintf(stderr, "bad --script entry (want FRAME:BUTTONS)\n");
                    return 2;
                }
                gCustomScript.push_back(
                    ScriptEntry{std::atoi(item.substr(0, colon).c_str()), nullptr});
                gCustomButtons.push_back(item.substr(colon + 1));
                if (comma == std::string::npos) {
                    break;
                }
                at = comma + 1;
            }
            for (size_t entry = 0; entry < gCustomScript.size(); ++entry) {
                gCustomScript[entry].buttons = gCustomButtons[entry].c_str();
            }
        } else if (std::strcmp(argv[i], "--pad2") == 0) {
            gMirrorToPad2 = true;
        } else if (std::strcmp(argv[i], "--run") == 0) {
            gRunScript = true;
        } else if (std::strcmp(argv[i], "--gfx") == 0 && i + 1 < argc) {
            gfxMode = argv[++i];
            if (std::strcmp(gfxMode, "vram") != 0 && std::strcmp(gfxMode, "cgram") != 0 &&
                std::strcmp(gfxMode, "oam") != 0 && std::strcmp(gfxMode, "screen") != 0) {
                std::fprintf(stderr, "bad --gfx (want vram, cgram, oam or screen)\n");
                return 2;
            }
        } else if (std::strcmp(argv[i], "--ppm") == 0 && i + 1 < argc) {
            ppmPath = argv[++i];
        } else if (std::strcmp(argv[i], "--window") == 0 && i + 1 < argc) {
            // Override the named script's own print window. Each script
            // ships the window its Mesen half can fit in the log pane; when
            // the question is "what did RAM look like at frame 130" rather
            // than "does this match the console", that window is in the way.
            if (std::sscanf(argv[++i], "%d:%d", &windowFrom, &windowTo) != 2) {
                std::fprintf(stderr, "--window takes FIRST:LAST\n");
                return 2;
            }
        } else if (std::strcmp(argv[i], "--state-digest") == 0) {
            stateDigest = true;
        } else if (std::strcmp(argv[i], "--audio") == 0) {
            audio = true;
        } else if (std::strcmp(argv[i], "--music-report") == 0) {
            audio = musicReport = true;
        } else if (std::strcmp(argv[i], "--pack") == 0 && i + 1 < argc) {
            packDir = argv[++i];
        } else if (std::strcmp(argv[i], "--relocate-levels") == 0) {
            relocateLevels = true;
        } else if (std::strcmp(argv[i], "--relocate-blank") == 0) {
            relocateLevels = relocateBlank = true;
        } else if (std::strcmp(argv[i], "--digest-mask") == 0 && i + 1 < argc) {
            for (const char* p = argv[++i]; *p != '\0';) {
                char* end = nullptr;
                digestMask.push_back(static_cast<uint16_t>(std::strtoul(p, &end, 16)));
                p = (*end == ',') ? end + 1 : end;
                if (end == p && *p != '\0') {
                    std::fprintf(stderr, "--digest-mask takes hex addresses, comma-separated\n");
                    return 2;
                }
            }
        } else if (std::strcmp(argv[i], "--l2check") == 0) {
            l2check = true;
        } else if (std::strcmp(argv[i], "--scroll") == 0 && i + 1 < argc) {
            scrollMetatiles = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--start-screen") == 0 && i + 1 < argc) {
            startScreen = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--raw-dump") == 0 && i + 1 < argc) {
            rawDumpPrefix = argv[++i];
        } else if (std::strcmp(argv[i], "--hide-bg") == 0 && i + 1 < argc) {
            for (const char* p = argv[++i]; *p != '\0';) {
                if (std::strncmp(p, "obj", 3) == 0) {
                    hideLayerMask |= 0x10;
                    p += 3;
                } else if (*p >= '1' && *p <= '4') {
                    hideLayerMask |= static_cast<uint8_t>(1 << (*p - '1'));
                    ++p;
                } else if (*p == ',') {
                    ++p;
                } else {
                    std::fprintf(stderr, "--hide-bg takes a comma list of 1-4 and/or obj\n");
                    return 2;
                }
            }
        } else if (std::strcmp(argv[i], "--at") == 0 && i + 1 < argc) {
            gfxAtFrame = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--stomp") == 0) {
            gNamedScript = &kNamedScripts[1];  // the "stomp" set
        } else if (std::strcmp(argv[i], "--set") == 0 && i + 1 < argc) {
            const char* wanted = argv[++i];
            gNamedScript = nullptr;
            for (const NamedScript& candidate : kNamedScripts) {
                if (std::strcmp(candidate.name, wanted) == 0) {
                    gNamedScript = &candidate;
                    break;
                }
            }
            if (gNamedScript == nullptr) {
                std::fprintf(stderr, "unknown --set '%s' (want", wanted);
                for (const NamedScript& candidate : kNamedScripts) {
                    std::fprintf(stderr, " %s", candidate.name);
                }
                std::fprintf(stderr, ")\n");
                return 2;
            }
        } else if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            scriptLength = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--oam") == 0 && i + 1 < argc) {
            // Dump normal-sprite slot N's OAM instead of the physics
            // columns -- the way to see what a drawing routine actually
            // wrote.
            oamSlot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--poke") == 0 && i + 1 < argc) {
            // --poke ADDR:VAL@T writes VAL to WRAM ADDR (both hex) at
            // the start of trace frame T, for staging a state the input
            // script cannot reach -- a shell already kicked, say.
            unsigned address = 0;
            unsigned value = 0;
            int at = 0;
            if (std::sscanf(argv[++i], "%x:%x@%d", &address, &value, &at) != 3) {
                std::fprintf(stderr, "bad --poke (want ADDR:VAL@FRAME)\n");
                return 2;
            }
            pokes.push_back(Poke{at, static_cast<uint32_t>(address),
                                 static_cast<uint8_t>(value)});
        } else if (std::strcmp(argv[i], "--ram") == 0 && i + 1 < argc) {
            const char* list = argv[++i];
            while (*list != 0) {
                unsigned address = 0;
                int consumed = 0;
                if (std::sscanf(list, "%x%n", &address, &consumed) != 1) {
                    std::fprintf(stderr, "bad --ram list (want ADDR[,ADDR...] in hex)\n");
                    return 2;
                }
                extraColumns.push_back(static_cast<uint32_t>(address));
                list += consumed;
                if (*list == ',') {
                    ++list;
                }
            }
        } else if (std::strcmp(argv[i], "--world") == 0 && i + 1 < argc) {
            world = std::atoi(argv[++i]) - 1;
            levelWasGiven = true;
        } else if (std::strcmp(argv[i], "--level") == 0 && i + 1 < argc) {
            level = std::atoi(argv[++i]) - 1;
            levelWasGiven = true;
        } else if (std::strcmp(argv[i], "--start-frame") == 0 && i + 1 < argc) {
            // When the probe presses Start on SMB1's title screen. Useful
            // with --entry: the loader's preview wait is on $07B0, which
            // the free-running $0709 generic timer only decrements every
            // 21st frame, so the preview screen's length depends on that
            // timer's phase -- i.e. on when Start was pressed.
            startFrame = std::atoi(argv[++i]);
        } else {
            std::fprintf(stderr,
                         "usage: Smb1PlayerProbe [--entry|--sprites|--toad|--oam <slot>] [--ram A[,A]] [--world N] "
                         "[--level N] [--poke ADDR:VAL@T] [--script F:BTNS[,F:BTNS]] [--stomp] "
                         "[--assets <dir>] [--save <dir>]\n");
            return 2;
        }
    }

    // A named script carries its own length, print window, extra columns
    // and (for "shell") its own level -- each overridable from the
    // command line.
    int printFrom = 0;
    int printTo = scriptLength - 1;
    if (gNamedScript != nullptr) {
        if (scriptLength == kScriptLength) {
            scriptLength = gNamedScript->length;
        }
        printFrom = gNamedScript->printFrom;
        printTo = gNamedScript->printTo;
        for (int entry = 0; entry < gNamedScript->extraColumnCount; ++entry) {
            extraColumns.push_back(gNamedScript->extraColumns[entry]);
        }
        for (int entry = 0; entry < gNamedScript->pokeCount; ++entry) {
            const ScriptPoke& staged = gNamedScript->pokes[entry];
            pokes.push_back(Poke{staged.frame, staged.address, staged.value});
        }
        if (gNamedScript->world >= 0 && !levelWasGiven) {
            world = gNamedScript->world;
            level = gNamedScript->level;
        }
    }
    if (windowFrom >= 0) {
        printFrom = windowFrom;
        printTo = windowTo;
    }

    Soup::Bus bus;
    Soup::PPU ppu;
    Soup::APU apu;
    Soup::Input input;
    Soup::IRQ irq;
    ppu.AttachToBus(bus);
    apu.AttachToBus(bus);
    irq.AttachToBus(bus);
    input.AttachToBus(bus);
    // The RAM-only traces never needed these, so the probe went without
    // them for a long time: with no DMA on the bus, every $420B write is
    // dropped and not one transfer runs, leaving VRAM, CGRAM and OAM
    // permanently empty. Harmless while the compares only read WRAM --
    // and the reason the first --gfx dump came back all zeros.
    Soup::HDMA hdma;
    hdma.AttachToBus(bus);
    Soup::DMA dma(hdma);
    dma.AttachToBus(bus);

    Assets::AssetStore assets(assetsDir);
    std::string err;
    if (!assets.LoadAll(err)) {
        std::fprintf(stderr, "asset load failed: %s\n", err.c_str());
        return 1;
    }
    assets.MapOntoBus(bus);
    // --audio: the real engine as the APU's provider before the cartridge
    // boots (Boot::Init's engine "upload" is a power cycle of it).
    Soup::Audio::SpcSongProvider* spc = nullptr;
    if (audio) {
        auto provider = std::make_unique<Soup::Audio::SpcSongProvider>();
        const std::vector<uint8_t>* engine = assets.Find("SMAS_SPCEngine");
        if (engine && provider->LoadEngine(engine->data(), engine->size(), 0x0500)) {
            spc = provider.get();
            apu.SetSongProvider(std::move(provider));
        }
    }
    // --pack: laid out and mapped before the cartridge (and any guest machine,
    // which copies the ROM when it is made) exists.
    std::shared_ptr<const Packs::Installed> pack;
    struct ReportPack {
        const std::shared_ptr<const Packs::Installed>& pack;
        ~ReportPack() {
            if (!pack) return;
            std::fprintf(stderr, "pack areas used: %d\n", pack->Uses());
            for (const auto& [key, n] : pack->FellThrough()) {
                std::fprintf(stderr, "pack fell through: %s area $%02X x%d\n", (key >> 8) ? "SMBLL" : "SMB1",
                             key & 0xFF, n);
            }
            for (const auto& [key, n] : pack->OtherSlots()) {
                std::fprintf(stderr, "pack other slot: %s world %d index %d x%d\n", (key >> 12) ? "SMBLL" : "SMB1",
                             (key >> 4) & 0xFF, key & 0x0F, n);
            }
        }
    } reportPack{pack};
    if (!packDir.empty()) {
        if (relocateLevels) {
            std::fprintf(stderr, "--pack and --relocate-levels do not go together\n");
            return 2;
        }
        std::string packError;
        const std::optional<Packs::Pack> loaded = Packs::Load(packDir, packError);
        if (loaded) pack = Packs::Installed::Install(*loaded, bus, packError, &assets);
        if (!pack) {
            std::fprintf(stderr, "--pack %s: %s\n", packDir.c_str(), packError.c_str());
            return 1;
        }
    }
    // Without this Bus::AllocateSRAM never runs, every SRAM read returns
    // $FF and every SRAM write is dropped -- which makes the joypad-port
    // flags (and so SMB1's controller reads) nonsense.
    Games::SMAS::SaveData(saveDir).LoadInto(bus);

    Games::SMAS::Cartridge::ShellAssets shellAssets;
    if (spc) {
        shellAssets.audio.randomChatterSamples = *assets.Find("SMAS_RandomChatterSamples");
        shellAssets.audio.mainSamples = *assets.Find("SMAS_MainSamples");
        shellAssets.audio.smb1MusicBank = *assets.Find("SMB1_MusicBank");
        shellAssets.audio.smb2uMusicBank = *assets.Find("SMB2U_MusicBank");
        shellAssets.audio.smb3LevelMusicBank = *assets.Find("SMB3_MusicBank_Level");
        shellAssets.audio.smb3OverworldMusicBank = *assets.Find("SMB3_MusicBank_Overworld");
        shellAssets.hasAudio = true;
    }
    Games::SMAS::Cartridge cart(bus, ppu, apu, input, irq, shellAssets);
    cart.PowerOn();

    // A frame of the game, and (--audio) its samples.
    double audioCarry = 0.0;
    std::vector<int16_t> audioBuffer;
    struct MusicReport {
        bool on = false;
        int replaced = 0, withEffects = 0;
        uint8_t song = 0;
        double sum = 0.0;
        long samples = 0;
        ~MusicReport() {
            if (on) {
                std::printf("MUSIC replaced song $%02X for %d frames, a sound effect over it on %d of them, RMS %.1f\n", song, replaced,
                            withEffects, samples ? std::sqrt(sum / static_cast<double>(samples)) : 0.0);
            }
        }
    } musicReportOut;
    musicReportOut.on = musicReport;
    auto runFrame = [&]() {
        cart.RunFrame();
        if (!spc) return;
        audioCarry += 32000.0 / 60.0988;
        const int n = static_cast<int>(audioCarry);
        audioCarry -= n;
        audioBuffer.resize(static_cast<size_t>(n) * 2);
        spc->RenderAudio(audioBuffer.data(), static_cast<size_t>(n), 32000);
        if (const uint8_t song = spc->ReplacingSong()) {
            ++musicReportOut.replaced;
            musicReportOut.song = song;
            if (spc->PeekRam(Soup::Audio::SpcSongProvider::kSfxVoicesAddress) != 0) ++musicReportOut.withEffects;
            for (int16_t sample : audioBuffer) musicReportOut.sum += static_cast<double>(sample) * sample;
            musicReportOut.samples += static_cast<long>(audioBuffer.size());
        }
    };

    // --relocate-levels: before anything builds a guest machine, which copies
    // the ROM when it is made.
    constexpr uint32_t kRelocateBanks = 0x400000;
    int relocatedAreas = 0; // areas the level source moved: the A/B's coverage
    struct ReportRelocated {
        const bool& on;
        const int& count;
        ~ReportRelocated() {
            if (on) {
                std::fprintf(stderr, "relocated areas: %d\n", count);
            }
        }
    } reportRelocated{relocateLevels, relocatedAreas};
    if (relocateLevels) {
        for (uint32_t bank : {0x048000u, 0x0E8000u}) {
            std::vector<uint8_t> half(0x8000, 0xFF);
            for (uint32_t k = 0; k < half.size() && !relocateBlank; ++k) {
                half[k] = bus.Read8(bank + k);
            }
            bus.MapROMRegion(bank + kRelocateBanks, half.data(), half.size());
        }
    }
    // Every frame, as the app's UI::ApplyGameOptions does: Cartridge makes a
    // fresh module per launch, which starts with the faithful defaults.
    auto applyOptions = [&]() {
        if (pack) {
            Games::SMB1::Game::Options smb1;
            smb1.levelEntry = pack->SmbEntry(Packs::Game::Smb1);
            smb1.levelSource = pack->SmbSource(Packs::Game::Smb1);
            smb1.areaMusic = pack->SmbMusic(Packs::Game::Smb1);
            cart.Smb1().SetOptions(smb1);
            Games::SMBLL::Game::Options smbll;
            smbll.levelEntry = pack->SmbEntry(Packs::Game::Smbll);
            smbll.levelSource = pack->SmbSource(Packs::Game::Smbll);
            smbll.areaMusic = pack->SmbMusic(Packs::Game::Smbll);
            cart.Smbll().SetOptions(smbll);
            return;
        }
        if (!relocateLevels) {
            return;
        }
        const Games::SmbLevelSource moveUp = [&](const Games::SmbAreaQuery&, Games::SmbAreaStreams& streams) {
            streams.objects += kRelocateBanks;
            streams.sprites += kRelocateBanks;
            ++relocatedAreas;
        };
        Games::SMB1::Game::Options smb1;
        smb1.levelSource = moveUp;
        cart.Smb1().SetOptions(smb1);
        Games::SMBLL::Game::Options smbll;
        smbll.levelSource = moveUp;
        cart.Smbll().SetOptions(smbll);
    };

    int digestFrame = 0;
    auto emitDigest = [&]() {
        if (!stateDigest) {
            return;
        }
        auto fnv = [](uint32_t h, uint8_t byte) { return (h ^ byte) * 16777619u; };
        const uint8_t active = cart.ActiveGameX2();
        auto peek = [&](uint16_t address) -> uint8_t {
            if (std::find(digestMask.begin(), digestMask.end(), address) != digestMask.end()) {
                return 0;
            }
            if (active == 2) {
                return cart.Smb1().DebugPeekRam(address);
            }
            if (active == 4) {
                return cart.Smbll().DebugPeekRam(address);
            }
            return bus.Read8(address);
        };
        // $0000-$0007 raw and on their own: the direct-page scratch bytes,
        // which the WRAM migration's Phase 2 merges with the bus bytes the
        // DMA fills stage at $0000 -- a move there is expected by design
        // and must not hide a move in the rest of page 0.
        std::printf("D %05d %02X ", digestFrame++, active);
        for (uint16_t a = 0; a < 8; ++a) {
            std::printf("%02X", peek(a));
        }
        for (uint32_t page = 0; page < 0x2000; page += 0x100) {
            uint32_t h = 2166136261u;
            for (uint32_t a = (page == 0 ? 8 : page); a < page + 0x100; ++a) {
                h = fnv(h, peek(static_cast<uint16_t>(a)));
            }
            std::printf(" %08X", h);
        }
        auto block = [&](const uint8_t* bytes, uint32_t size) {
            uint32_t h = 2166136261u;
            for (uint32_t k = 0; k < size; ++k) {
                h = fnv(h, bytes[k]);
            }
            std::printf(" %08X", h);
        };
        std::printf(" |");
        for (uint32_t chunk = 0; chunk < 0x10000; chunk += 0x1000) {
            block(ppu.DebugVRAM() + chunk, 0x1000);
        }
        block(ppu.DebugCGRAM(), 512);
        block(ppu.DebugOAM(), 544);
        std::printf("\n");
    };

    if (smbllMode && replayPath != nullptr) {
        // SMBLL M4's gate: a castle's cutscene (and, from 8-4, the whole
        // ending) replayed from the console's own starting point, since
        // there is no way to stage one faithfully by hand. The level the
        // log was taken in is booted only to get the game running; the
        // snapshot then replaces all of low WRAM, the save slot and top
        // score are copied into the same SRAM file, and from there every
        // main-loop pass gets the console's pad and APU-port reads.
        ReplayLog log;
        if (!LoadReplayLog(replayPath, log)) {
            std::fprintf(stderr, "no smbll_ending_probe run in %s\n", replayPath);
            return 1;
        }
        if (!log.complete) {
            std::fprintf(stderr, "warning: %s has no TRACE COMPLETE; replaying what is there\n",
                         replayPath);
        }
        const uint8_t logWorld = log.wram[0x075F];
        const uint8_t logLevel = log.wram[0x075C];
        cart.DebugLaunchSMBLL(logWorld < 0x08 ? logWorld : 0x00, logWorld < 0x08 ? logLevel : 0x00);
        Games::SMBLL::Game& g = cart.Smbll();
        bool running = false;
        for (int frame = 0; frame < 3000 && !running; ++frame) {
            uint16_t pad = 0;
            if (g.GameMode() == 0 && g.CurrentState() == 3 && frame > startFrame &&
                frame <= startFrame + 6) {
                pad |= Soup::Input::kStart;
            }
            input.DebugSetState(0, pad);
            applyOptions();
            runFrame();
            running = g.GameMode() == 1 && g.CurrentState() == 3;
        }
        if (!running) {
            std::fprintf(stderr, "never reached SMBLL gameplay to replay into\n");
            return 1;
        }

        // The global SRAM the log carries, then the save file: the same
        // slot offset, its bytes and the top score.
        for (const auto& [address, bytes] : log.sram) {
            for (size_t k = 0; k < bytes.size(); ++k) {
                bus.Write8(address + static_cast<uint32_t>(k), bytes[k]);
            }
        }
        if (log.slotAddress >= 0x700010) {
            const uint32_t offset = log.slotAddress - 0x700010;
            bus.Write8(0x700004, static_cast<uint8_t>(offset & 0xFF));
            bus.Write8(0x700005, static_cast<uint8_t>(offset >> 8));
            for (size_t k = 0; k < log.slot.size(); ++k) {
                bus.Write8(log.slotAddress + static_cast<uint32_t>(k), log.slot[k]);
            }
        }
        for (size_t k = 0; k < log.topScore.size(); ++k) {
            bus.Write8(0x701FE8 + static_cast<uint32_t>(k), log.topScore[k]);
        }

        auto ports = std::make_unique<ReplayPortsProvider>();
        ReplayPortsProvider* portsRead = ports.get();
        portsRead->echo = replayEcho;
        apu.SetSongProvider(std::move(ports));
        if (auto first = log.ports.find(-1); first != log.ports.end()) {
            portsRead->read = first->second;
        }
        for (uint32_t address = 0; address < 0x2000; ++address) {
            g.DebugPokeRam(static_cast<uint16_t>(address), log.wram[address]);
        }
        // Mesen's endFrame -- where the snapshot was taken -- comes before
        // the NMI, so the snapshot pass's own VBlank is still to run.
        if (!replayNoVBlank) {
            g.DebugRunVBlank();
        }

        std::printf("TRACE BEGIN smbll_ending_replay port passes=%d\n", log.lastPass + 1);
        std::printf("HDR  t   ");
        for (uint16_t column : log.columns) {
            std::printf(" %04X", column);
        }
        std::printf("\n");
        for (int t = 0; t <= log.lastPass; ++t) {
            std::string letters;
            if (auto next = log.pads.upper_bound(t); next != log.pads.begin()) {
                letters = std::prev(next)->second;
            }
            input.DebugSetState(0, PadFor(letters.c_str()));
            if (auto read = log.ports.find(t);
                read != log.ports.end() && log.portsAreReads && !replayEcho) {
                portsRead->read = read->second;
            }
            applyOptions();
            runFrame();
            emitDigest();
            std::printf("R %04d", t);
            for (uint16_t column : log.columns) {
                std::printf(" %02X", g.DebugPeekRam(column));
            }
            std::printf("\n");
            if (auto read = log.ports.find(t);
                read != log.ports.end() && !log.portsAreReads && !replayEcho) {
                portsRead->read = read->second;
            }
            if (cart.ActiveGameX2() != 0x04) {
                std::printf("LEFT SMBLL at pass %d (game x2 = %d)\n", t, cart.ActiveGameX2());
                break;
            }
        }
        PrintSaveLines(stdout, bus, log.slotAddress);
        std::printf("TRACE COMPLETE\n");
        return 0;
    }

    if (smbllMode && smbllTrace) {
        // SMBLL M2's gate: the M2f physics compare, run on SMBLL's 1-1.
        // Same anchor, same input script, same 29 player columns as the
        // SMB1 trace (every one of them is at the same address in SMBLL),
        // so compare.py diffs it unchanged against smbll_player_probe.lua.
        // The Lua clears every enemy slot each frame on the cartridge
        // (SMB1's M2f-era SUPPRESS_SPRITES), so this side does the same
        // at the same point -- the end of each level frame -- or 1-1's
        // Parakoopa kills the player once M3 gives sprites contact.
        // --live-sprites turns it off.
        //
        // --luigi picks LUIGI GAME on the title menu: Select once to move
        // the cursor, then Start. On the console, do the same by hand.
        cart.DebugLaunchSMBLL(static_cast<uint8_t>(world), static_cast<uint8_t>(level));
        Games::SMBLL::Game& g = cart.Smbll();
        // kColumns up to $0772 for the M2 gate; with --live-sprites, M3's
        // gate, the whole list -- the six sprite-slot groups SMB1's M3h
        // added, matching smbll_player_probe.lua with SUPPRESS_SPRITES off.
        const int kPlayerColumns = smbllLiveSprites ? static_cast<int>(std::size(kColumns)) : 29;
        std::printf("TRACE BEGIN smbll_player_probe len=%d script=%s window=0-%d %s port\n",
                    scriptLength, gCustomScript.empty() ? "m2f" : "custom", scriptLength - 1,
                    smbllLuigi ? "luigi" : "mario");
        std::printf("HDR  t  ");
        for (int c = 0; c < kPlayerColumns; ++c) {
            std::printf("%04X ", kColumns[c]);
        }
        for (uint32_t column : extraColumns) {
            std::printf(column > 0xFFFF ? "%06X " : "%04X ", column);
        }
        std::printf("\n");
        int menuFrame = -1; // frames since the title menu first took input
        bool armed = false;
        int t = 0;
        const int kMaxFrames = 1500 + scriptLength * 3;
        for (int frame = 0; frame < kMaxFrames && t < scriptLength; ++frame) {
            uint16_t pad = 0;
            if (armed) {
                pad = PadFor(ButtonsFor(t));
            } else if (g.GameMode() == 0 && g.CurrentState() == 3 && frame > startFrame) {
                ++menuFrame;
                if (smbllLuigi) {
                    // Select for four frames, let go for six, then Start.
                    if (menuFrame < 4) {
                        pad |= Soup::Input::kSelect;
                    } else if (menuFrame >= 10 && menuFrame < 16) {
                        pad |= Soup::Input::kStart;
                    }
                } else if (menuFrame < 6) {
                    pad |= Soup::Input::kStart;
                }
            }
            for (const Poke& poke : pokes) {
                if (armed && poke.frame == t) {
                    if (poke.address > 0xFFFF) {
                        bus.Write8(poke.address, poke.value);
                    } else {
                        g.DebugPokeRam(static_cast<uint16_t>(poke.address), poke.value);
                    }
                }
            }
            input.DebugSetState(0, pad);
            applyOptions();
            runFrame();
            emitDigest();
            if (!smbllLiveSprites && g.GameMode() == 1) {
                for (uint16_t slot = 0; slot < 9; ++slot) {
                    g.DebugPokeRam(static_cast<uint16_t>(0x0010 + slot), 0x00); // exists
                    g.DebugPokeRam(static_cast<uint16_t>(0x001C + slot), 0x00); // ID
                    g.DebugPokeRam(static_cast<uint16_t>(0x0029 + slot), 0x00); // status
                }
            }
            if (!armed) {
                if (g.GameMode() == 1 && g.CurrentState() == 3 && g.DebugPeekRam(0x000F) == 0x08) {
                    armed = true;
                    t = 0;
                }
                continue;
            }
            std::printf("%03d", t);
            for (int c = 0; c < kPlayerColumns; ++c) {
                std::printf(" %02X", g.DebugPeekRam(kColumns[c]));
            }
            for (uint32_t column : extraColumns) {
                std::printf(" %02X", column > 0xFFFF
                                         ? bus.Read8(column)
                                         : g.DebugPeekRam(static_cast<uint16_t>(column)));
            }
            std::printf("\n");
            ++t;
        }
        if (t < scriptLength) {
            std::fprintf(stderr, "never reached SMBLL gameplay ($0770=1 $0772=3 $000F=08)\n");
            return 1;
        }
        std::printf("TRACE COMPLETE\n");
        return 0;
    }

    // CODE_04EE26 / SMBLL's CODE_00D626 on its own (--toad). A generic
    // lambda so the same staging and trace serve both games -- SMBLL's
    // scenes are SMB1's code relocated, so toad_model.py checks both.
    auto runToadTrace = [&](auto& game) {
        // CODE_04EE26 on its own. The level underneath is only there to
        // give the scene a booted Game to run in: the trace stages the
        // pair sprite by hand and then steps the scene directly, with
        // the frame counter driven off the trace index and the RNG held
        // at a fixed pattern, so the whole thing is a pure function of
        // (world, frame) that a model can reproduce.
        //
        // `--world N` picks which of the seven scenes runs (1-based, as
        // everywhere else); `--frames N` how long to run it for.
        game.DebugStageToadScene(static_cast<uint8_t>(world));
        for (uint8_t i = 0; i < 7; ++i) {
            game.DebugPokeRam(static_cast<uint16_t>(0x07B7 + i), static_cast<uint8_t>(i + 1));
        }
        const int frames = scriptLength == kScriptLength ? 240 : scriptLength;
        std::printf("TRACE BEGIN smb1_toad_probe world=%d len=%d port\n", world + 1, frames);
        std::printf("HDR    n  B9C B9D B9E B9F BA0 BA1 BA4 BA6 BA7 "
                    "BB0 BB1 BB2 BB3 BB4 BB5 BB6 BB7 BB8 BB9 BBA BBB "
                    "F7D F7F 021D 03AE 03CE 0E67 YLO YSP SYS SYP CH1 CH2 OAM...\n");
        for (int frame = 0; frame < frames; ++frame) {
            for (const Poke& poke : pokes) {
                if (poke.frame == frame) {
                    if (poke.address > 0xFFFF) {
                        bus.Write8(poke.address, poke.value);
                    } else {
                        game.DebugPokeRam(static_cast<uint16_t>(poke.address), poke.value);
                    }
                }
            }
            game.DebugStepToadScene(static_cast<uint8_t>(frame & 0xFF));
            emitDigest();
            std::printf("%03d", frame);
            for (uint16_t address : {0x0B9C, 0x0B9D, 0x0B9E, 0x0B9F, 0x0BA0, 0x0BA1, 0x0BA4,
                                     0x0BA6, 0x0BA7, 0x0BB0, 0x0BB1, 0x0BB2, 0x0BB3, 0x0BB4,
                                     0x0BB5, 0x0BB6, 0x0BB7, 0x0BB8, 0x0BB9, 0x0BBA, 0x0BBB,
                                     0x0F7D, 0x0F7F, 0x021D, 0x03AE, 0x03CE, 0x0E67, 0x0238,
                                     0x00A1, 0x043D, 0x041D, 0x1600, 0x1601}) {
                std::printf(" %02X", game.DebugPeekRam(address));
            }
            // The sparkle band (OAM entries $00-$03) and the whole
            // sprite band ($40-$7F), then their tile-size bytes.
            for (uint32_t byte = 0x0800; byte < 0x0810; ++byte) {
                std::printf(" %02X", bus.Read8(byte));
            }
            for (uint32_t byte = 0x0900; byte < 0x0A00; ++byte) {
                std::printf(" %02X", bus.Read8(byte));
            }
            for (uint32_t byte = 0x0D00; byte < 0x0E00; ++byte) {
                std::printf(" %02X", bus.Read8(byte));
            }
            std::printf("\n");
        }
        std::printf("TRACE COMPLETE\n");
    };
    if (toadMode && smbllMode) {
        cart.DebugLaunchSMBLL(static_cast<uint8_t>(world), static_cast<uint8_t>(level));
        runToadTrace(cart.Smbll());
        return 0;
    }

    if (smbllMode) {
        // SMBLL's M0 skeleton: SMASSMBLLReset, then the main loop and the
        // VBlank routine with every game-mode leaf still stubbed. What
        // this checks is that the boot path runs and its three DMAs land
        // -- SMBLL's own FG tiles and title logo at VRAM $1000 (from bank
        // $10, NOT SMB1's bank $06), the shared sprite tiles at $6000 and
        // the shared Layer 3 tiles at $5000, then CODE_0480AE's fill of
        // the BG3 tilemap at $5800 with tile $0028.
        const int frames = scriptLength == kScriptLength ? 8 : scriptLength;
        cart.DebugLaunchSMBLL(static_cast<uint8_t>(world), static_cast<uint8_t>(level));
        Games::SMBLL::Game& g = cart.Smbll();
        std::printf("TRACE BEGIN smbll_boot_probe len=%d port\n", frames);
        std::printf("HDR    n GAMEX2 MODE STATE FRAME WORLD LEVEL BRIGHT LOADER");
        for (uint32_t column : extraColumns) {
            std::printf(column > 0xFFFF ? " %06X" : " %04X", column);
        }
        std::printf("%c", 10);
        // --world/--level: hold Start on the title menu's MARIO GAME entry
        // so the run reaches the level loader, the same way the SMB1 modes
        // press Start on SMB1's own title screen. Without either flag the
        // run stays on the title screen, which is what M0 checked.
        const bool enterLevel = levelWasGiven;
        bool startSent = false;
        // --record-replay FILE: write what smbll_ending_probe.lua would
        // have logged from this run, so --replay can be checked against
        // the port itself (replay it with --replay-no-vblank: this side's
        // snapshot is taken after RunFrame, VBlank included).
        std::FILE* recordFile = recordPath != nullptr ? std::fopen(recordPath, "w") : nullptr;
        int recordPass = -2; // -2 waiting for $0770 = 2
        if (recordPath != nullptr && recordFile == nullptr) {
            std::fprintf(stderr, "cannot write %s\n", recordPath);
            return 1;
        }
        for (int frame = 0; frame < frames; ++frame) {
            uint16_t pad = 0;
            if (enterLevel && !startSent && g.GameMode() == 0 && g.CurrentState() == 3 &&
                frame > startFrame) {
                pad |= Soup::Input::kStart;
                if (frame > startFrame + 4) {
                    startSent = true;
                }
            }
            // --script drives the title menu here (Down/Select move the
            // cursor, Start confirms), the same letters as everywhere else.
            if (!gCustomScript.empty()) {
                pad |= PadFor(ButtonsFor(frame));
            }
            input.DebugSetState(0, pad);
            // --poke and --ram work here for the same reason they do in
            // the SMB1 modes: several of SMBLL's leaves are reached only
            // from states the title screen never enters, so the way to
            // exercise them at all is to stage the state they read.
            for (const Poke& poke : pokes) {
                if (poke.frame == frame) {
                    if (poke.address > 0xFFFF) {
                        bus.Write8(poke.address, poke.value);
                    } else {
                        g.DebugPokeRam(static_cast<uint16_t>(poke.address), poke.value);
                    }
                }
            }
            std::printf("%4d %6d %4d %5d %5d %5d %5d %6d %6d", frame,
                        cart.ActiveGameX2(), g.GameMode(), g.CurrentState(),
                        g.FrameCounter(), g.CurrentWorld(), g.CurrentLevel(),
                        g.ScreenDisplayMirror(), g.DebugPeekRam(0x073C));
            for (uint32_t column : extraColumns) {
                std::printf(" %02X", column > 0xFFFF
                                         ? bus.Read8(column)
                                         : g.DebugPeekRam(static_cast<uint16_t>(column)));
            }
            std::printf("%c", 10);
            applyOptions();
            runFrame();
            emitDigest();
            if (recordFile != nullptr) {
                RecordReplayPass(recordFile, recordPass, g, bus, pad);
            }
        }
        if (recordFile != nullptr) {
            PrintSaveLines(recordFile, bus,
                           0x700010 + bus.Read8(0x700004) + bus.Read8(0x700005) * 256u);
            std::fprintf(recordFile, "TRACE COMPLETE\n");
            std::fclose(recordFile);
        }
        // Checksum the three VRAM windows the boot DMAs fill, plus the
        // BG3 tilemap CODE_0480AE writes.
        const uint8_t* vram = ppu.DebugVRAM();
        auto window = [&](const char* name, uint32_t wordAddr, uint32_t words) {
            uint32_t sum = 0;
            uint32_t nonzero = 0;
            for (uint32_t i = 0; i < words; ++i) {
                uint32_t byteAddr = ((wordAddr + i) & 0x7FFF) * 2;
                uint16_t v = static_cast<uint16_t>(vram[byteAddr] | (vram[byteAddr + 1] << 8));
                sum = sum * 31u + v;
                if (v != 0) {
                    ++nonzero;
                }
            }
            std::printf("VRAM %-14s $%04X x%04X  sum=%08X nonzero=%u\n",
                        name, wordAddr, words, sum, nonzero);
        };
        // BG1's tilemap: empty until the title logo's stripe lands, so
        // this is the window that shows M1 progress. The logo reaches it
        // through DATA_0FF391 entry 5, which is $001702 -- the WRAM
        // buffer, read through the bank-$0F WRAM mirror.
        // CGRAM, so the palette build is visible too: the VBlank DMAs
        // the $1000 mirror over it whenever $1200 is set.
        {
            const uint8_t* cgram = ppu.DebugCGRAM();
            uint32_t sum = 0;
            uint32_t nonzero = 0;
            for (uint32_t i = 0; i < 256; ++i) {
                uint16_t v = static_cast<uint16_t>(cgram[i * 2] | (cgram[i * 2 + 1] << 8));
                sum = sum * 31u + v;
                if (v != 0) {
                    ++nonzero;
                }
            }
            std::printf("CGRAM  %-14s  256 colours  sum=%08X nonzero=%u\n", "palette", sum, nonzero);
        }
        window("BG1tilemap", 0x0000, 0x0800);
        window("FG+logo", 0x1000, 0x2000);
        window("Layer3tiles", 0x5000, 0x0400);
        window("BG3tilemap", 0x5800, 0x0200);
        window("SpriteTiles", 0x6000, 0x2000);
        if (map16Mode) {
            // --map16: the $0500 metatile buffer the column pipeline
            // fills, 13 rows of 32 columns (two screens; the second
            // screen's half starts $D0 in), plus the pipeline's own
            // state. This is what an independent model of CODE_0DA054
            // is compared against.
            std::printf("MAP16 rows=13 cols=32%c", 10);
            for (int row = 0; row < 13; ++row) {
                std::printf("R%02d", row);
                for (int col = 0; col < 32; ++col) {
                    const uint16_t address = static_cast<uint16_t>(
                        0x0500 + (col < 16 ? col : 0xD0 + (col - 16)) + row * 0x10);
                    std::printf(" %02X", g.DebugPeekRam(address));
                }
                std::printf("%c", 10);
            }
            // The Layer 2 chain's two intermediate buffers, so a run
            // shows whether CODE_0F8000 produced cells and CODE_0F91CF
            // expanded them -- neither is in VRAM, so no window sees them.
            {
                uint32_t cells = 0, tiles = 0;
                for (uint32_t i = 0; i < 0x1300; ++i) {
                    if (bus.Read8(0x7ED000 + i) != 0) ++cells;
                }
                for (uint32_t i = 0; i < 0x2400; i += 2) {
                    if (bus.Read16(0x7E2000 + i) != 0) ++tiles;
                }
                std::printf("LAYER2 cells=%u tiles=%u%c", cells, tiles, 10);
            }
            std::printf("PIPE");
            for (uint16_t address : {0x00FA, 0x00FB, 0x00FC, 0x00DB, 0x00BA, 0x005C,
                                     0x072C, 0x072D, 0x0725, 0x0726, 0x06A0, 0x071E,
                                     0x071F, 0x0727, 0x0741, 0x0742, 0x0743, 0x0733,
                                     0x0744, 0x0750, 0x074F, 0x0715, 0x0710}) {
                std::printf(" %02X", g.DebugPeekRam(address));
            }
            std::printf("%c", 10);
        }
        if (rawDumpPrefix != nullptr) {
            // --smbll --raw-dump PREFIX: the whole 64KB of VRAM, so a
            // tileset upload can be diffed against the ROM blob it came
            // from (see "the tileset check" in the README), plus low WRAM,
            // which is where the gradient HDMA's scanline and colour
            // tables are built ($1400../$1520..).
            auto writeBin = [&](const char* ext, const void* data, size_t size) {
                const std::string path = std::string(rawDumpPrefix) + ext;
                if (std::FILE* out = std::fopen(path.c_str(), "wb")) {
                    std::fwrite(data, 1, size, out);
                    std::fclose(out);
                    std::fprintf(stderr, "wrote %s\n", path.c_str());
                } else {
                    std::fprintf(stderr, "could not open %s\n", path.c_str());
                }
            };
            writeBin(".vram", ppu.DebugVRAM(), 0x10000);
            {
                // Both WRAM banks, as the SMB1 modes dump them: $7E0000
                // for the gradient's tables and the Map16 tilemap at
                // $7E2000, $7F0000 (offset $10000 here) for the Layer 2
                // queue, the underwater wave table and the cloud map.
                std::vector<uint8_t> wram(0x20000);
                for (size_t w = 0; w < wram.size(); ++w) {
                    wram[w] = bus.Read8(static_cast<uint32_t>(0x7E0000 + w));
                }
                writeBin(".wram", wram.data(), wram.size());
            }
            {
                // Low WRAM as a memory dump would show it: member-backed
                // addresses (the $0500 Map16 buffer, most of page $07) are
                // not on the bus, so .wram alone reads them as stale.
                std::vector<uint8_t> ram(0x2000);
                for (size_t r = 0; r < ram.size(); ++r) {
                    ram[r] = g.DebugPeekRam(static_cast<uint16_t>(r));
                }
                writeBin(".smbllram", ram.data(), ram.size());
            }
            writeBin(".cgram", ppu.DebugCGRAM(), 512);
            {
                // The composited picture, so the gradient HDMA and the
                // tileset uploads can be looked at and not only summed.
                std::vector<uint32_t> fb(static_cast<size_t>(Soup::PPU::kScreenWidth) *
                                         Soup::PPU::kScreenHeight);
                if (hideLayerMask != 0) {
                    const uint8_t keep = static_cast<uint8_t>(~hideLayerMask);
                    bus.Write8(0x00212C, static_cast<uint8_t>(ppu.DebugMainScreen() & keep));
                    bus.Write8(0x00212D, static_cast<uint8_t>(ppu.DebugSubScreen() & keep));
                }
                ppu.RenderFrame(fb.data(), bus, hdma, irq);
                const std::string header = "P6\n" + std::to_string(Soup::PPU::kScreenWidth) +
                                           " " + std::to_string(Soup::PPU::kScreenHeight) +
                                           "\n255\n";
                std::vector<uint8_t> ppm(header.begin(), header.end());
                for (uint32_t px : fb) {
                    ppm.push_back(static_cast<uint8_t>(px & 0xFF));
                    ppm.push_back(static_cast<uint8_t>((px >> 8) & 0xFF));
                    ppm.push_back(static_cast<uint8_t>((px >> 16) & 0xFF));
                }
                writeBin(".ppm", ppm.data(), ppm.size());
            }
        }
        std::printf("TRACE COMPLETE\n");
        return 0;
    }

    if (demoMode) {
        // The real attract-demo path, end to end: boot the cart and hold
        // no buttons at all, so the SMAS shell's title screen times out
        // into SMAS_GameMode09_LoadGameDemo, which picks a game, wipes
        // RAM, installs a premade save file and sets $7FFF00. Nothing is
        // staged and nothing is pressed -- everything below is the shell
        // and SMB1 running by themselves.
        const int frames = scriptLength == kScriptLength ? 2000 : scriptLength;
        std::printf("TRACE BEGIN smb1_demo_probe len=%d port\n", frames);
        std::printf("HDR    n  GAMEX2 SHELLMODE DEMO# RUNDEMO SMB1MODE STATE "
                    "0717 0718 07FB PADHOLD PLAYERX PLAYERSUB SPEED\n");
        std::string last;
        for (int frame = 0; frame < frames; ++frame) {
            input.DebugSetState(0, 0);
            input.DebugSetState(1, 0);
            applyOptions();
            runFrame();
            emitDigest();
            // --at N --ppm FILE: render the SHELL's own picture at frame N.
            // Nothing else in this tool can do that -- every other mode
            // jumps straight into SMB1 via DebugLaunchSMB1 -- so a report
            // of "the screen is black" on the title screen had no way to be
            // checked headlessly.
            if (ppmPath != nullptr && frame == gfxAtFrame) {
                std::vector<uint32_t> fb(static_cast<size_t>(Soup::PPU::kScreenWidth) *
                                         Soup::PPU::kScreenHeight);
                ppu.RenderFrame(fb.data(), bus, hdma, irq);
                if (std::FILE* out = std::fopen(ppmPath, "wb")) {
                    std::fprintf(out, "P6\n%d %d\n255\n", Soup::PPU::kScreenWidth,
                                 Soup::PPU::kScreenHeight);
                    for (uint32_t px : fb) {
                        const unsigned char rgb[3] = {
                            static_cast<unsigned char>(px & 0xFF),
                            static_cast<unsigned char>((px >> 8) & 0xFF),
                            static_cast<unsigned char>((px >> 16) & 0xFF)};
                        std::fwrite(rgb, 1, 3, out);
                    }
                    std::fclose(out);
                    std::fprintf(stderr, "wrote %s (shell frame %d)\n", ppmPath, frame);
                }
            }
            const uint8_t gameX2 = bus.Read8(0x7FFF00);
            char row[256];
            if (gameX2 == 0) {
                std::snprintf(row, sizeof(row), "   %02X        %02X    %02X      %02X"
                                                "       --    --   --   --   --      --      --    --  title %02X",
                              gameX2, cart.Shell().GameMode(), bus.Read8(0x701FF0),
                              bus.Read8(0x701FF2), cart.Shell().TitleScreenState());
            } else if (gameX2 == 0x04) {
                // Demo 1 is SMBLL. Same columns, read from SMBLL's module;
                // PADHOLD is its $0FF4, the pad CODE_0FF760's script drives.
                Games::SMBLL::Game& g = cart.Smbll();
                std::snprintf(row, sizeof(row), "   %02X        --    %02X      %02X"
                                                "       %02X    %02X   %02X   %02X   %02X   %02X      %02X      %02X    %02X",
                              gameX2, bus.Read8(0x701FF0), bus.Read8(0x701FF2),
                              g.GameMode(), g.CurrentState(), g.DebugPeekRam(0x0717),
                              g.DebugPeekRam(0x0718), g.DebugPeekRam(0x07FB),
                              g.DebugPeekRam(0x0FF4), g.DebugPeekRam(0x0086),
                              g.DebugPeekRam(0x0400), g.DebugPeekRam(0x0057));
            } else {
                Games::SMB1::Game& g = cart.Smb1();
                std::snprintf(row, sizeof(row), "   %02X        --    %02X      %02X"
                                                "       %02X    %02X   %02X   %02X   %02X   %02X      %02X      %02X    %02X",
                              gameX2, bus.Read8(0x701FF0), bus.Read8(0x701FF2),
                              g.GameMode(), g.CurrentState(), g.DebugPeekRam(0x0717),
                              g.DebugPeekRam(0x0718), g.DebugPeekRam(0x07FB),
                              g.DebugPeekRam(0x0FF4), g.DebugPeekRam(0x0086),
                              g.DebugPeekRam(0x0400), g.DebugPeekRam(0x0057));
            }
            // Only print when something changes; a 2000-frame idle is
            // mostly the title screen sitting still.
            if (row != last) {
                std::printf("%04d%s\n", frame, row);
                last = row;
            }
        }
        std::printf("TRACE COMPLETE\n");
        return 0;
    }

    cart.DebugLaunchSMB1(static_cast<uint8_t>(world), static_cast<uint8_t>(level));  // 0-based
    Games::SMB1::Game& game = cart.Smb1();

    // DebugLaunchSMB1 lands on SMB1's own title screen (GameMode 0), so
    // the probe still has to press Start on 1 PLAYER GAME to reach the
    // level, exactly as a player would in Mesen.
    bool startSent = false;
    bool armed = false;
    int t = 0;

    if (entryMode) {
        // The input-free level-entry trace: arm when the level game mode
        // starts, then log every frame until gameplay has been running
        // (state 3, no fade) for a while. Mirrors smb1_level_entry_probe.lua.
        bool entryArmed = false;
        int n = 0;
        int settled = 0;
        for (int frame = 0; frame < 4000; ++frame) {
            uint16_t pad = 0;
            if (!startSent && game.GameMode() == 0 && game.CurrentState() == 3 && frame > startFrame) {
                pad |= Soup::Input::kStart;
                if (frame > startFrame + 4) {
                    startSent = true;
                }
            }
            input.DebugSetState(0, pad);
            applyOptions();
            runFrame();
            emitDigest();

            if (!entryArmed) {
                if (game.GameMode() != 1) {
                    continue;
                }
                entryArmed = true;
                std::printf("TRACE BEGIN smb1_level_entry_probe port\n");
                std::printf("HDR    n ");
                for (uint16_t column : kEntryColumns) {
                    std::printf(" %04X", column);
                }
                for (uint32_t column : extraColumns) {
                    std::printf(column > 0xFFFF ? " %06X" : " %04X", column);
                }
                std::printf("\n");
            }

            std::printf("%03d", n);
            for (uint16_t column : kEntryColumns) {
                std::printf(" %02X", game.DebugPeekRam(column));
            }
            for (uint32_t column : extraColumns) {
                std::printf(" %02X", column > 0xFFFF
                                         ? bus.Read8(column)
                                         : game.DebugPeekRam(static_cast<uint16_t>(column)));
            }
            std::printf("\n");
            ++n;

            if (game.CurrentState() == 3 && game.FadeDirection() == 0) {
                ++settled;
            }
            if (settled >= kEntrySettleFrames || n >= kEntryFrames) {
                std::printf("TRACE COMPLETE\n");
                return 0;
            }
        }
        std::fprintf(stderr, "never reached the level game mode\n");
        return 1;
    }

    if (toadMode) {
        runToadTrace(game);
        return 0;
    }

    if (gfxMode != nullptr) {
        // --gfx: one snapshot of what the game actually uploaded -- or, in
        // `screen` mode, of what it actually drew -- in the row/column
        // layout compare.py already understands. VRAM goes out as 16
        // rolling checksums per 256-byte block rather than raw, so the
        // whole 64K fits in 256 lines -- the Script Window's log pane
        // drops the oldest lines past roughly 300. A differing row names
        // the block; the column narrows it to 16 bytes. `screen` uses the
        // same trick per scanline: a row is a scanline, a column is 16
        // pixels.
        if (gfxAtFrame < 0) {
            gfxAtFrame = printTo;
        }
        std::printf("TRACE BEGIN smb1_gfx_probe area=%s at=%d script=%s port\n", gfxMode,
                    gfxAtFrame, gNamedScript != nullptr ? gNamedScript->name : "custom");
        std::printf("HDR  n  ");
        for (int column = 0; column < 16; ++column) {
            std::printf("%02X ", column);
        }
        std::printf("\n");
    } else {
    std::printf("TRACE BEGIN smb1_%s_probe len=%d script=%s window=%d-%d port\n",
                oamSlot >= 0 ? "oam" : (spriteMode ? "sprite" : "player"), scriptLength,
                gNamedScript != nullptr ? gNamedScript->name : "custom", printFrom, printTo);
    std::printf("HDR  t  ");
    if (oamSlot >= 0) {
        std::printf("ID IDX 0F49 ");
        for (int entry = 0; entry < 6; ++entry) {
            std::printf("E%dX E%dY E%dT E%dP ", entry, entry, entry, entry);
        }
        for (int entry = 0; entry < 6; ++entry) {
            std::printf("S%d ", entry);
        }
        std::printf("HST HIDX HX HY HT HP HS ");
    } else if (spriteMode) {
        for (uint16_t base : kSpriteColumnBases) {
            for (int slot = 0; slot < kSpriteSlots; ++slot) {
                std::printf("%04X ", static_cast<uint16_t>(base + slot));
            }
        }
    } else {
        for (uint16_t column : kColumns) {
            std::printf("%04X ", column);
        }
    }
    for (uint32_t column : extraColumns) {
        std::printf(column > 0xFFFF ? "%06X " : "%04X ", column);
    }
    std::printf("\n");
    }

    // Generous ceiling: the title screen plus the level load take a few
    // hundred frames before the anchor condition is ever true.
    const int kMaxFrames = 1000 + scriptLength * 3;
    for (int frame = 0; frame < kMaxFrames && t < scriptLength; ++frame) {
        uint16_t pad = 0;
        if (armed) {
            pad = PadFor(ButtonsFor(t));
        } else if (!startSent && game.GameMode() == 0 && game.CurrentState() == 3 && frame > startFrame) {
            pad |= Soup::Input::kStart;
            if (frame > startFrame + 4) {
                startSent = true;
            }
        }
        // Held until the level is actually running, because SMB1's own
        // reset and title screen both zero $075B on the way through.
        if (startScreen >= 0 && !armed) {
            game.DebugPokeRam(0x075B, static_cast<uint8_t>(startScreen));
        }
        for (const Poke& poke : pokes) {
            if (armed && poke.frame == t) {
                // Wider than 16 bits means the bus, the same way --ram
                // reads it: that is how SRAM ($70xxxx) gets staged.
                if (poke.address > 0xFFFF) {
                    bus.Write8(poke.address, poke.value);
                } else {
                    game.DebugPokeRam(static_cast<uint16_t>(poke.address), poke.value);
                }
            }
        }
        input.DebugSetState(0, pad);
        // Only once the script is running: the title screen's own
        // 1P/2P menu reads both pads, so mirroring the Start that
        // starts the game would pick the two-player entry.
        input.DebugSetState(1, (gMirrorToPad2 && armed) ? pad : 0);
        applyOptions();
        runFrame();
        emitDigest();
        // Only while the level is actually being played: during a death,
        // a level reload or a fade, BG2 is legitimately cleared and every
        // visible column reports CLEAR. Reporting those is how this check
        // first produced hundreds of meaningless failures.
        const uint8_t l2PlayerState = game.DebugPeekRam(0x000F);
        // The player-state list used to be part of this gate, to keep level
        // reloads from being reported. It also cut the check's coverage to
        // almost nothing -- a swimming level or a run that ends in a pit
        // reported a few hundred checked frames out of thousands, and a
        // check that is not running cannot find anything. The reload noise
        // is better handled by REPORTING the state and letting the reader
        // see it: a reload shows the whole visible window failing at once
        // with hofs snapping to $0000, which is nothing like the two-column
        // gap this is hunting.
        const bool l2Playing = armed && game.GameMode() == 1 && game.CurrentState() == 3;
        if (l2check && l2Playing) {
            // Positive control: prove the check is actually reached, and
            // prove it can report. A null result from a gate that never
            // opened looks identical to a clean run, which is the exact
            // mistake this check has made repeatedly. SOUP_L2_SELFTEST=1
            // corrupts one word of BG2 every 300th checked frame; if no
            // failure is reported on those frames, the check is broken.
            static int l2Frames = 0;
            ++l2Frames;
            if (l2Frames % 300 == 0) {
                std::fprintf(stderr, "L2CHECK alive: %d frames checked\n", l2Frames);
            }
            const Soup::PPU::DebugBGConfig cfg = ppu.DebugBG();
            const uint8_t* vram = ppu.DebugVRAM();
            const uint32_t bg2Base = ((cfg.sc[1] >> 2) & 0x3F) * 0x400u;
            auto bg2 = [&](int col, int row) {
                const uint32_t word = bg2Base + (col >= 32 ? 0x400u : 0u) + row * 32u + (col & 31);
                return static_cast<uint16_t>(vram[word * 2] | (vram[word * 2 + 1] << 8));
            };
            // POSITIONAL check. The previous version keyed each visible
            // BG2 column by its CONTENT and looked that up in a table of
            // every Map16 column, which cannot work: Layer 2 is full of
            // duplicated columns (plain sky, plain hillside), so a column
            // emitted in the WRONG PLACE still matches some legitimate entry
            // and passes. It also marked duplicated content ambiguous (-1),
            // which skipped that column's own test AND reset `previous`,
            // disabling the sequence test for its neighbour too. That is why
            // this check called the hills clean while a capture of the same
            // level showed two columns of the loader's $1024 fill sitting in
            // the middle of a hill.
            //
            // BG2 column (hofs>>3 + step) & 63 must hold Map16 tile column
            // (hofs>>3 + step) counted from the start of the level -- the
            // tilemap is a 64-column sliding window onto that array. Compare
            // those words directly. No lookup, no keys, nothing to be
            // ambiguous about.
            const int first = (cfg.hofs[1] >> 3) & 63;
            const int firstAbs = cfg.hofs[1] >> 3;
            static const bool selfTest = std::getenv("SOUP_L2_SELFTEST") != nullptr;
            if (selfTest && l2Frames % 300 == 0) {
                // Blank one visible column the way the defect does.
                const int col = (first + 4) & 63;
                const uint32_t word =
                    bg2Base + (col >= 32 ? 0x400u : 0u) + 10 * 32u + (col & 31);
                const_cast<uint8_t*>(vram)[word * 2] = 0xFF;
                const_cast<uint8_t*>(vram)[word * 2 + 1] = 0xFF;
            }
            std::string problems;
            for (int step = 0; step < 33; ++step) {
                // The 33rd column is only on screen when the scroll is not
                // a multiple of 8.
                if (step == 32 && (cfg.hofs[1] & 7) == 0) break;
                const int col = (first + step) & 63;
                const int abs = firstAbs + step;
                const int screen = abs / 32;
                const int mcol = abs % 32;
                if (screen >= 13) continue; // past the level's Map16 data
                int bad = -1;
                uint16_t got = 0, want = 0;
                for (int row = 0; row < 32; ++row) {
                    // The emitter forces the bottom row blank rather than
                    // copying it (CODE_049BBC writes $0024 after the 33-word
                    // run), so row 31 is expected to differ.
                    if (row == 31) continue;
                    const uint16_t v = bg2(col, row);
                    const uint32_t at = 0x7E2000u + screen * 0x800u + row * 0x40u + mcol * 2u;
                    const uint16_t w =
                        static_cast<uint16_t>(bus.Read8(at) | (bus.Read8(at + 1) << 8));
                    if (v != w) { bad = row; got = v; want = w; break; }
                }
                if (bad >= 0) {
                    char note[96];
                    std::snprintf(note, sizeof note, " c%d(abs%d,r%d %04X!=%04X)",
                                  col, abs, bad, got, want);
                    problems += note;
                }
            }
            if (!problems.empty()) {
                std::printf("L2 t=%d hofs=%04X st=%02X n=%d%s\n", t, cfg.hofs[1],
                            l2PlayerState, static_cast<int>(problems.size()), problems.c_str());
            }
        }

        if (!armed) {
            if (game.GameMode() == 1 && game.CurrentState() == 3 &&
                game.DebugPeekRam(0x000F) == 0x08) {
                armed = true;
                t = 0;
            }
            continue;
        }

        if (gfxMode != nullptr) {
            if (scrollMetatiles > 0 && t == 0) {
                for (int step = 0; step < scrollMetatiles; ++step) {
                    game.DebugScrollOneMetatile();
                }
            }
            // Run silently until the snapshot frame, then dump and stop.
            if (t < gfxAtFrame) {
                ++t;
                continue;
            }
            // The animated-tile upload is gated on frameCounter & 7, so
            // VRAM depends on $0009's phase exactly as the RAM traces do.
            // The snapshot has no column for it, so report it here.
            std::printf("FC %02X\n", game.DebugPeekRam(0x0009));
            if (rawDumpPrefix != nullptr) {
                auto writeBin = [&](const char* ext, const void* data, size_t size) {
                    const std::string path = std::string(rawDumpPrefix) + ext;
                    if (std::FILE* out = std::fopen(path.c_str(), "wb")) {
                        std::fwrite(data, 1, size, out);
                        std::fclose(out);
                        std::fprintf(stderr, "wrote %s\n", path.c_str());
                    } else {
                        std::fprintf(stderr, "could not open %s\n", path.c_str());
                    }
                };
                writeBin(".vram", ppu.DebugVRAM(), 0x10000);
                writeBin(".cgram", ppu.DebugCGRAM(), 512);
                writeBin(".oam", ppu.DebugOAM(), 544);
                // SMB1 splits its RAM between the bus and C++ members, so
                // the .wram dump below (which goes through the bus) is
                // garbage for anything member-backed -- including $00DB,
                // the Layer 2 area index that l2_model.py needs. Same file
                // the app's "Capture frame" writes.
                {
                    std::vector<uint8_t> smb1(0x2000);
                    for (size_t r = 0; r < smb1.size(); ++r) {
                        smb1[r] = game.DebugPeekRam(static_cast<uint16_t>(r));
                    }
                    writeBin(".smb1ram", smb1.data(), smb1.size());
                }
                // Low WRAM too: every stripe the VBlank uploads is built in
                // WRAM first ($1700 and $1A00), so a bad tilemap word can be
                // traced back to the stripe that carried it.
                {
                    std::vector<uint8_t> wram(0x20000);
                    for (size_t w = 0; w < wram.size(); ++w) {
                        wram[w] = bus.Read8(static_cast<uint32_t>(0x7E0000 + w));
                    }
                    writeBin(".wram", wram.data(), wram.size());
                }
                const Soup::PPU::DebugBGConfig cfg = ppu.DebugBG();
                const std::string regsPath = std::string(rawDumpPrefix) + ".regs";
                if (std::FILE* out = std::fopen(regsPath.c_str(), "w")) {
                    std::fprintf(out, "BGMODE %02X\nTM %02X\nTS %02X\nOBSEL %02X\n",
                                 cfg.bgMode, cfg.mainScreen, cfg.subScreen, cfg.obsel);
                    std::fprintf(out, "CGWSEL %02X\nCGADSUB %02X\n"
                                      "W12SEL %02X\nW34SEL %02X\nWOBJSEL %02X\n"
                                      "WIN1 %02X-%02X\nWIN2 %02X-%02X\n"
                                      "WBGLOG %02X\nWOBJLOG %02X\n",
                                 cfg.cgwsel, cfg.cgadsub, cfg.w2123, cfg.w2124, cfg.w2125,
                                 cfg.win1Left, cfg.win1Right, cfg.win2Left, cfg.win2Right,
                                 cfg.bgWindowLogic, cfg.objColorWindowLogic);
                    for (int b = 0; b < 4; ++b) {
                        std::fprintf(out, "BG%d SC %02X NBA %X HOFS %04X VOFS %04X\n", b + 1,
                                     cfg.sc[b], (cfg.nba[b / 2] >> ((b % 2) * 4)) & 0x0F,
                                     cfg.hofs[b], cfg.vofs[b]);
                    }
                    std::fclose(out);
                    std::fprintf(stderr, "wrote %s\n", regsPath.c_str());
                }
            }
            if (std::strcmp(gfxMode, "screen") == 0) {
                // The only compare in this tool that looks at rendered
                // pixels. Everything else here dumps memory, so a bug that
                // lives purely in the compositor -- a layer one line out,
                // a colour-math operand, a sprite that loses a
                // per-scanline slot it should have kept -- is invisible to
                // all of them.
                //
                // Compared in BGR555, not RGBA8: both sides shift each
                // channel down to the 5 bits CGRAM actually holds, so the
                // two emulators' 5->8 bit expansions can't disagree.
                // --hide-bg: re-write $212C/$212D with the named layers
                // masked out, so the same frame renders without them. The
                // game has already finished its frame, so this changes only
                // what the compositor draws, never what it computed. HDMA
                // could write these registers back mid-frame, so the
                // effective masks are reported after the render too.
                if (hideLayerMask != 0) {
                    const uint8_t keep = static_cast<uint8_t>(~hideLayerMask);
                    bus.Write8(0x00212C, static_cast<uint8_t>(ppu.DebugMainScreen() & keep));
                    bus.Write8(0x00212D, static_cast<uint8_t>(ppu.DebugSubScreen() & keep));
                }

                std::vector<uint32_t> framebuffer(
                    static_cast<size_t>(Soup::PPU::kScreenWidth) * Soup::PPU::kScreenHeight);
                ppu.RenderFrame(framebuffer.data(), bus, hdma, irq);

                if (hideLayerMask != 0) {
                    std::fprintf(stderr, "hid layers %02X; TM/TS after render %02X/%02X\n",
                                 hideLayerMask, ppu.DebugMainScreen(), ppu.DebugSubScreen());
                }

                // Master brightness is applied over the finished frame and
                // the two emulators scale at different points (this port
                // scales the 8-bit value, hardware the 5-bit one), so a
                // frame mid-fade can differ for that reason alone. It is
                // $0F for all of gameplay; reported so a fade is obvious
                // rather than mysterious. ($1201, the game's own INIDISP
                // mirror -- what VBlankRoutine last wrote to $2100.)
                std::printf("BRI %02X\n", game.ScreenDisplayMirror());

                // The level timer, so a graphics dump carries proof that
                // the two sides are at the same point in the level. A
                // 2026-09-19 note had the console reading TIME 384 where
                // the port read 398 at "the same" frame and called it a
                // behavioural gap; the timer traces later showed both
                // sides tick identically (401 to start, first drop within
                // a frame of each other, every 24 frames after), and 384
                // only happens about 400 frames past the anchor -- the two
                // runs were simply not at the same frame. With this line in
                // both halves that cannot go unnoticed again.
                std::printf("TIME %u%u%u  frame9 %02X\n",
                            game.DebugPeekRam(0x07E9), game.DebugPeekRam(0x07EA),
                            game.DebugPeekRam(0x07EB), game.FrameCounter());

                auto pixel555 = [&](int x, int y) {
                    const uint32_t p = framebuffer[static_cast<size_t>(y) * Soup::PPU::kScreenWidth + x];
                    const unsigned r5 = (p & 0xFF) >> 3;
                    const unsigned g5 = ((p >> 8) & 0xFF) >> 3;
                    const unsigned b5 = ((p >> 16) & 0xFF) >> 3;
                    return (b5 << 10) | (g5 << 5) | r5;
                };

                // Calibration line: 16 raw pixels from the middle of the
                // screen. If the checksums disagree everywhere, read this
                // first -- matching colours here but differing checksums
                // means an alignment problem, differing colours here means
                // the two sides' palette handling disagrees. Has its own
                // field count, so compare.py skips it as a non-data line.
                std::printf("PIX %03d", Soup::PPU::kScreenHeight / 2);
                for (int x = 0; x < 16; ++x) {
                    std::printf(" %04X", pixel555(x + Soup::PPU::kScreenWidth / 2, Soup::PPU::kScreenHeight / 2));
                }
                std::printf("\n");

                // --ppm: the same frame as an image, for looking at rather
                // than diffing. A checksum mismatch says "scanline 98,
                // pixels 64-79"; this says what that actually looked like.
                // P6 because it is three lines of header and raw RGB --
                // no encoder, no dependency.
                if (ppmPath != nullptr) {
                    if (std::FILE* out = std::fopen(ppmPath, "wb")) {
                        std::fprintf(out, "P6\n%d %d\n255\n", Soup::PPU::kScreenWidth,
                                     Soup::PPU::kScreenHeight);
                        for (uint32_t p : framebuffer) {
                            const unsigned char rgb[3] = {
                                static_cast<unsigned char>(p & 0xFF),
                                static_cast<unsigned char>((p >> 8) & 0xFF),
                                static_cast<unsigned char>((p >> 16) & 0xFF)};
                            std::fwrite(rgb, 1, 3, out);
                        }
                        std::fclose(out);
                        std::fprintf(stderr, "wrote %s\n", ppmPath);
                    } else {
                        std::fprintf(stderr, "could not open %s for writing\n", ppmPath);
                    }
                }

                for (int line = 0; line < Soup::PPU::kScreenHeight; ++line) {
                    std::printf("%03d", line);
                    for (int group = 0; group < 16; ++group) {
                        // Same h = h*31 + v checksum the VRAM mode uses,
                        // folded over each channel separately so two
                        // channels can't cancel each other out. Arithmetic
                        // only, so the Lua half needs no bitwise operators.
                        unsigned h = 0;
                        for (int x = 0; x < Soup::PPU::kScreenWidth / 16; ++x) {
                            const unsigned c = pixel555(group * (Soup::PPU::kScreenWidth / 16) + x, line);
                            h = (h * 31 + (c & 0x1F)) & 0xFF;
                            h = (h * 31 + ((c >> 5) & 0x1F)) & 0xFF;
                            h = (h * 31 + ((c >> 10) & 0x1F)) & 0xFF;
                        }
                        std::printf(" %02X", h);
                    }
                    std::printf("\n");
                }
            } else if (std::strcmp(gfxMode, "vram") == 0) {
                const uint8_t* vram = ppu.DebugVRAM();
                for (int block = 0; block < 256; ++block) {
                    std::printf("%03d", block);
                    for (int group = 0; group < 16; ++group) {
                        // h = h*31 + byte, kept 8-bit: arithmetic only, so
                        // the Lua half needs no bitwise operators.
                        unsigned h = 0;
                        for (int byte = 0; byte < 16; ++byte) {
                            h = (h * 31 + vram[block * 256 + group * 16 + byte]) & 0xFF;
                        }
                        std::printf(" %02X", h);
                    }
                    std::printf("\n");
                }
            } else {
                const bool cg = std::strcmp(gfxMode, "cgram") == 0;
                const uint8_t* data = cg ? ppu.DebugCGRAM() : ppu.DebugOAM();
                const int rows = cg ? 32 : 34;
                for (int row = 0; row < rows; ++row) {
                    std::printf("%03d", row);
                    for (int byte = 0; byte < 16; ++byte) {
                        const int index = row * 16 + byte;
                        std::printf(" %02X", index < (cg ? 512 : 544) ? data[index] : 0);
                    }
                    std::printf("\n");
                }
            }
            std::printf("TRACE COMPLETE\n");
            return 0;
        }
        if (t < printFrom || t > printTo) {
            // Outside this script's reporting window: run the frame but
            // do not log it. See NamedScript for why the window exists.
            ++t;
            continue;
        }
        std::printf("%03d", t);
        if (oamSlot >= 0) {
            const uint8_t slot = static_cast<uint8_t>(oamSlot);
            const uint16_t oam = static_cast<uint16_t>(
                kSpriteOAMOrigin +
                game.DebugPeekRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot)));
            const uint16_t size = static_cast<uint16_t>(
                kSpriteOAMSizeOrigin +
                game.DebugPeekRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot)));
            std::printf(" %02X %02X %02X",
                        game.DebugPeekRam(static_cast<uint16_t>(0x001C + slot)),
                        game.DebugPeekRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot)),
                        game.DebugPeekRam(0x0F49));
            for (int byte = 0; byte < 24; ++byte) {
                std::printf(" %02X", game.DebugPeekRam(static_cast<uint16_t>(oam + byte)));
            }
            for (int entry = 0; entry < 6; ++entry) {
                std::printf(" %02X", game.DebugPeekRam(static_cast<uint16_t>(size + entry * 4)));
            }
            const uint16_t hammerIndex =
                game.DebugPeekRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 0x1D));
            std::printf(" %02X %02X", game.DebugPeekRam(0x0039),
                        static_cast<unsigned>(hammerIndex));
            for (int byte = 0; byte < 4; ++byte) {
                std::printf(" %02X",
                            game.DebugPeekRam(static_cast<uint16_t>(kOAMBuffer + hammerIndex + byte)));
            }
            std::printf(" %02X",
                        game.DebugPeekRam(
                            static_cast<uint16_t>(kOAMTileSizeBuffer + hammerIndex)));
        } else if (spriteMode) {
            for (uint16_t base : kSpriteColumnBases) {
                for (int slot = 0; slot < kSpriteSlots; ++slot) {
                    std::printf(" %02X", game.DebugPeekRam(static_cast<uint16_t>(base + slot)));
                }
            }
        } else {
            for (uint16_t column : kColumns) {
                std::printf(" %02X", game.DebugPeekRam(column));
            }
        }
        for (uint32_t column : extraColumns) {
            std::printf(" %02X", column > 0xFFFF
                                     ? bus.Read8(column)
                                     : game.DebugPeekRam(static_cast<uint16_t>(column)));
        }
        std::printf("\n");
        ++t;
    }

    if (t < scriptLength) {
        std::fprintf(stderr, "never reached 1-1 gameplay ($0770=1 $0772=3 $000F=08) in %d frames\n",
                     kMaxFrames);
        return 1;
    }
    std::printf("TRACE COMPLETE\n");
    return 0;
}
