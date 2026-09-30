// The Archipelago client (docs/AP1_PLAN.md §4): one connection to an
// Archipelago server, for one slot. It knows nothing of the games; the app
// hands it the checks the games report and takes the items it receives.
//
// Built on apclientpp (ThirdParty/apclientpp, MIT) over wswrap/websocketpp/
// asio, which this header keeps out of every other file (Client.cpp alone
// includes them). Poll() is non-blocking -- the name lookup, the socket and
// the protocol all run inside it -- and is called once a frame; every
// handler fires from inside it, on the calling thread.

#pragma once

#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

namespace Archipelago {

// This world's name on the server (the APWorld's `game`).
inline constexpr const char* kGameName = "Super Mario All-Stars";

enum class State : uint8_t {
    Disconnected, // not connecting (never asked, disconnected, or refused)
    Connecting,   // the socket is being opened (retried until it is)
    RoomInfo,     // the server answered; the slot is being connected
    Connected,    // the slot is connected: items and checks flow
};
const char* StateName(State state);

struct LogLine {
    enum class Kind : uint8_t { Info, Error, Server };
    Kind kind = Kind::Info;
    std::string text;
};

// One item the server sent this slot, in the server's order (`index`).
struct ReceivedItem {
    int index = -1;
    int64_t item = 0;
    int64_t location = 0; // where it was found (in the finder's world)
    int player = 0;       // who found it
    unsigned flags = 0;   // progression 1, useful 2, trap 4
};

class Client {
public:
    // `certStore`: a PEM bundle for wss:// (ThirdParty/cacert/cacert.pem);
    // `uuidFile`: where this installation's client UUID is kept.
    Client(std::string certStore, std::string uuidFile);
    ~Client();
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    // `server` as typed ("archipelago.gg:38281", "localhost", "ws://...").
    // Without a scheme both wss:// and ws:// are tried.
    void Connect(const std::string& server, const std::string& slot, const std::string& password);
    void Disconnect();
    void Poll();

    State GetState() const;
    const std::string& Server() const { return server_; }
    const std::string& Slot() const { return slot_; }
    std::string SeedName() const;  // the room's seed, once RoomInfo arrived
    int PlayerNumber() const;      // this slot's, once connected
    const std::string& SlotData() const { return slotData_; } // Connected's slot_data, as JSON text
    // Why the last slot connection was refused (the server's words), if it was.
    const std::vector<std::string>& Refusal() const { return refusal_; }

    const std::deque<LogLine>& Log() const { return log_; }
    void ClearLog() { log_.clear(); }

    // Items received since the last call, in order.
    std::vector<ReceivedItem> TakeItems();
    // Checks for the server; sent now if connected, else kept for the next
    // connection (apclientpp queues them).
    void SendChecks(const std::vector<int64_t>& locations);

private:
    struct Impl;
    void AddLog(LogLine::Kind kind, std::string text);

    std::unique_ptr<Impl> impl_;
    std::string certStore_, uuidFile_;
    std::string server_, slot_, password_;
    std::string slotData_;
    std::vector<std::string> refusal_;
    std::deque<LogLine> log_;
    std::vector<ReceivedItem> items_;
};

} // namespace Archipelago
