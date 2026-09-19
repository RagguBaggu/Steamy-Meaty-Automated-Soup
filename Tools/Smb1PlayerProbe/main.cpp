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

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "Assets/AssetStore.h"
#include "Core/APU.h"
#include "Core/Bus.h"
#include "Core/IRQ.h"
#include "Core/Input.h"
#include "Core/PPU.h"
#include "Games/SMAS/Cartridge.h"
#include "Games/SMAS/SaveData.h"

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

const char* ButtonsFor(int frame) {
    if (gRunScript) {
        // Run right, jumping on a fixed cadence so a wall or a gap does
        // not park the survey a hundred pixels into the level.
        return (frame % 40) < 14 ? "RYB" : "RY";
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

} // namespace

int main(int argc, char** argv) {
    std::string assetsDir = "Assets";
    std::string saveDir = "Save";
    bool entryMode = false;
    bool spriteMode = false;
    int oamSlot = -1;
    struct Poke {
        int frame;
        uint16_t address;
        uint8_t value;
    };
    std::vector<Poke> pokes;
    // --ram: extra WRAM columns appended to whichever mode is running.
    // A survey aid, like --run and --poke: no Mesen counterpart.
    std::vector<uint16_t> extraColumns;
    int world = 0;
    int level = 0;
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
        } else if (std::strcmp(argv[i], "--run") == 0) {
            gRunScript = true;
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
            pokes.push_back(Poke{at, static_cast<uint16_t>(address),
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
                extraColumns.push_back(static_cast<uint16_t>(address));
                list += consumed;
                if (*list == ',') {
                    ++list;
                }
            }
        } else if (std::strcmp(argv[i], "--world") == 0 && i + 1 < argc) {
            world = std::atoi(argv[++i]) - 1;
        } else if (std::strcmp(argv[i], "--level") == 0 && i + 1 < argc) {
            level = std::atoi(argv[++i]) - 1;
        } else if (std::strcmp(argv[i], "--start-frame") == 0 && i + 1 < argc) {
            // When the probe presses Start on SMB1's title screen. Useful
            // with --entry: the loader's preview wait is on $07B0, which
            // the free-running $0709 generic timer only decrements every
            // 21st frame, so the preview screen's length depends on that
            // timer's phase -- i.e. on when Start was pressed.
            startFrame = std::atoi(argv[++i]);
        } else {
            std::fprintf(stderr,
                         "usage: Smb1PlayerProbe [--entry|--sprites|--oam <slot>] [--ram A[,A]] [--world N] "
                         "[--level N] [--poke ADDR:VAL@T] [--assets <dir>] [--save <dir>]\n");
            return 2;
        }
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

    Assets::AssetStore assets(assetsDir);
    std::string err;
    if (!assets.LoadAll(err)) {
        std::fprintf(stderr, "asset load failed: %s\n", err.c_str());
        return 1;
    }
    assets.MapOntoBus(bus);
    // Without this Bus::AllocateSRAM never runs, every SRAM read returns
    // $FF and every SRAM write is dropped -- which makes the joypad-port
    // flags (and so SMB1's controller reads) nonsense.
    Games::SMAS::SaveData(saveDir).LoadInto(bus);

    Games::SMAS::Cartridge::ShellAssets shellAssets;
    Games::SMAS::Cartridge cart(bus, ppu, apu, input, irq, shellAssets);
    cart.PowerOn();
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
            cart.RunFrame();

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
                std::printf("\n");
            }

            std::printf("%03d", n);
            for (uint16_t column : kEntryColumns) {
                std::printf(" %02X", game.DebugPeekRam(column));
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

    std::printf("TRACE BEGIN smb1_%s_probe len=%d port\n",
                oamSlot >= 0 ? "oam" : (spriteMode ? "sprite" : "player"), scriptLength);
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
    for (uint16_t column : extraColumns) {
        std::printf("%04X ", column);
    }
    std::printf("\n");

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
        for (const Poke& poke : pokes) {
            if (armed && poke.frame == t) {
                game.DebugPokeRam(poke.address, poke.value);
            }
        }
        input.DebugSetState(0, pad);
        cart.RunFrame();

        if (!armed) {
            if (game.GameMode() == 1 && game.CurrentState() == 3 &&
                game.DebugPeekRam(0x000F) == 0x08) {
                armed = true;
                t = 0;
            }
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
        for (uint16_t column : extraColumns) {
            std::printf(" %02X", game.DebugPeekRam(column));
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
