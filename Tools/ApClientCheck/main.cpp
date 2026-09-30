// AP1's client check (docs/AP1_PLAN.md §8): Archipelago::Client against a
// mock Archipelago server on localhost -- a websocketpp server speaking the
// protocol's subset (RoomInfo, GetDataPackage, Connect / Connected /
// ConnectionRefused, ReceivedItems, LocationChecks / RoomUpdate,
// LocationScouts / LocationInfo). No network beyond the loopback, and no real
// server needed.
//
//     ApClientCheck            run every check
//
// Exit code 0 when every check passes.

#include <websocketpp/config/asio_no_tls.hpp>
#include <websocketpp/server.hpp>

#include <nlohmann/json.hpp>

#include <atomic>
#include <exception>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "Archipelago/Client.h"
#include "Archipelago/SlotData.h"

namespace {

using json = nlohmann::json;
using Server = websocketpp::server<websocketpp::config::asio>;

int g_failures = 0;

void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++g_failures;
}

// The mock server: one room, seed "MOCKSEED", slot "Player1" with password
// "pw" (any other slot name is refused), one item waiting for it.
class MockServer {
public:
    explicit MockServer(uint16_t port) : port_(port) {
        server_.clear_access_channels(websocketpp::log::alevel::all);
        server_.clear_error_channels(websocketpp::log::elevel::all);
        server_.init_asio();
        server_.set_reuse_addr(true);
        server_.set_open_handler([this](websocketpp::connection_hdl hdl) { OnOpen(hdl); });
        server_.set_message_handler([this](websocketpp::connection_hdl hdl, Server::message_ptr msg) { OnMessage(hdl, msg->get_payload()); });
        server_.listen(websocketpp::lib::asio::ip::tcp::v4(), port_);
        server_.start_accept();
        thread_ = std::thread([this] { server_.run(); });
    }
    ~MockServer() {
        server_.stop_listening();
        {
            std::lock_guard<std::mutex> lock(mutex_);
            for (auto& hdl : connections_) {
                websocketpp::lib::error_code ec;
                server_.close(hdl, websocketpp::close::status::going_away, "", ec);
            }
        }
        server_.stop();
        if (thread_.joinable()) thread_.join();
    }
    // Drops every open connection (the client should reconnect).
    void DropAll() {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& hdl : connections_) {
            websocketpp::lib::error_code ec;
            server_.close(hdl, websocketpp::close::status::going_away, "dropped", ec);
        }
        connections_.clear();
    }
    std::vector<int64_t> Checked() {
        std::lock_guard<std::mutex> lock(mutex_);
        return checked_;
    }
    int Connects() const { return connects_.load(); }

private:
    void Send(websocketpp::connection_hdl hdl, const json& packet) {
        websocketpp::lib::error_code ec;
        server_.send(hdl, json::array({packet}).dump(), websocketpp::frame::opcode::text, ec);
    }
    void OnOpen(websocketpp::connection_hdl hdl) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            connections_.push_back(hdl);
        }
        json version = {{"major", 0}, {"minor", 6}, {"build", 0}, {"class", "Version"}};
        Send(hdl, {{"cmd", "RoomInfo"},
                   {"version", version},
                   {"generator_version", version},
                   {"tags", json::array({"AP"})},
                   {"password", true},
                   {"permissions", {{"release", 2}, {"collect", 2}, {"remaining", 2}}},
                   {"hint_cost", 10},
                   {"location_check_points", 1},
                   {"games", json::array({Archipelago::kGameName})},
                   {"datapackage_checksums", {{Archipelago::kGameName, "mockchecksum"}}},
                   {"seed_name", "MOCKSEED"},
                   {"time", 0.0}});
    }
    void OnMessage(websocketpp::connection_hdl hdl, const std::string& payload) {
        const json packets = json::parse(payload, nullptr, false);
        if (!packets.is_array()) return;
        for (const json& p : packets) {
            const std::string cmd = p.value("cmd", "");
            if (cmd == "GetDataPackage") {
                Send(hdl, {{"cmd", "DataPackage"},
                           {"data", {{"games", {{Archipelago::kGameName,
                                                {{"item_name_to_id", {{"SMB1 World 2", 1001}}},
                                                 {"location_name_to_id", {{"SMB1 1-1 Clear", 2001}}},
                                                 {"checksum", "mockchecksum"}}}}}}}});
            } else if (cmd == "Connect") {
                ++connects_;
                if (p.value("name", "") != "Player1" || p.value("password", "") != "pw" || p.value("game", "") != Archipelago::kGameName) {
                    Send(hdl, {{"cmd", "ConnectionRefused"}, {"errors", json::array({"InvalidSlot"})}});
                    continue;
                }
                Send(hdl, {{"cmd", "Connected"},
                           {"team", 0},
                           {"slot", 1},
                           {"players", json::array({{{"team", 0}, {"slot", 1}, {"alias", "Player1"}, {"name", "Player1"}, {"class", "NetworkPlayer"}}})},
                           {"missing_locations", json::array({2001, 2002})},
                           {"checked_locations", json::array()},
                           {"slot_data", {{"format", 1}, {"seed", "42"}, {"games", {{"3", {{"level_shuffle", "within_world"}}}}}}},
                           {"slot_info", {{"1", {{"name", "Player1"}, {"game", Archipelago::kGameName}, {"type", 1}, {"group_members", json::array()}, {"class", "NetworkSlot"}}}}},
                           {"hint_points", 0}});
                Send(hdl, {{"cmd", "ReceivedItems"},
                           {"index", 0},
                           {"items", json::array({{{"item", 1001}, {"location", 2002}, {"player", 1}, {"flags", 1}, {"class", "NetworkItem"}}})}});
            } else if (cmd == "LocationChecks") {
                json confirmed = json::array();
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    for (const json& l : p.value("locations", json::array())) {
                        checked_.push_back(l.get<int64_t>());
                        confirmed.push_back(l);
                    }
                }
                Send(hdl, {{"cmd", "RoomUpdate"}, {"checked_locations", confirmed}});
            } else if (cmd == "LocationScouts") {
                // 2001 holds a progression item for player 2, 2002 filler of our own.
                json infos = json::array();
                for (const json& l : p.value("locations", json::array())) {
                    const int64_t id = l.get<int64_t>();
                    infos.push_back({{"item", id == 2001 ? 77 : 1001}, {"location", id}, {"player", id == 2001 ? 2 : 1},
                                     {"flags", id == 2001 ? 1 : 0}, {"class", "NetworkItem"}});
                }
                Send(hdl, {{"cmd", "LocationInfo"}, {"locations", infos}});
            }
        }
    }

    uint16_t port_;
    Server server_;
    std::thread thread_;
    std::mutex mutex_;
    std::vector<websocketpp::connection_hdl> connections_;
    std::vector<int64_t> checked_;
    std::atomic<int> connects_{0};
};

// Polls `client` until `done` or `seconds` pass.
template <typename F>
bool PollUntil(Archipelago::Client& client, F done, double seconds) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
    while (std::chrono::steady_clock::now() < end) {
        client.Poll();
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

} // namespace

int Run();

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    try {
        return Run();
    } catch (const std::exception& e) {
        std::printf("FAIL  an exception escaped: %s\n", e.what());
        return 1;
    }
}

int Run() {
    std::printf("-- AP1: the Archipelago client against a mock server --\n");
    constexpr uint16_t kPort = 38999;
    const std::filesystem::path scratch = std::filesystem::temp_directory_path() / "smas_apclientcheck";
    std::filesystem::create_directories(scratch);
    const std::string uuidFile = (scratch / "uuid.txt").string();
    const std::string server = "ws://localhost:" + std::to_string(kPort);

    MockServer mock(kPort);

    // Connect: RoomInfo, the slot, slot_data and the waiting item.
    {
        Archipelago::Client client("", uuidFile);
        client.Connect(server, "Player1", "pw");
        const bool connected = PollUntil(client, [&] { return client.GetState() == Archipelago::State::Connected; }, 10.0);
        Check(connected, "connects: RoomInfo, then the slot (state Connected)");
        Check(client.SeedName() == "MOCKSEED" && client.PlayerNumber() == 1, "the room's seed (" + client.SeedName() + ") and this slot's player number");
        Randomizer::ArchipelagoRun run;
        std::string error;
        Check(Archipelago::ParseSlotData(client.SlotData(), run, error) && run.seed == 42 && run.games[3].present &&
                  run.games[3].levelShuffle == 1 && !run.games[0].present,
              "slot_data arrives and parses (format 1, seed 42, SMB3 within worlds): " + client.SlotData() + " " + error);
        Check(client.ServerMissing() == std::set<int64_t>{2001, 2002} && client.ServerChecked().empty(),
              "the slot's locations: 2001 and 2002 missing, none checked");

        // What the locations hold (LocationScouts).
        client.Scout({2001, 2002});
        std::vector<Archipelago::ScoutedItem> scouts;
        PollUntil(client, [&] {
            for (const auto& s : client.TakeScouts()) scouts.push_back(s);
            return scouts.size() >= 2;
        }, 5.0);
        Check(scouts.size() == 2 && scouts[0].location == 2001 && scouts[0].flags == 1 && scouts[0].player == 2 &&
                  scouts[1].location == 2002 && scouts[1].flags == 0,
              "scouting answers what each location holds (2001 progression for player 2, 2002 filler)");
        PollUntil(client, [] { return false; }, 0.3);
        const auto items = client.TakeItems();
        Check(items.size() == 1 && items[0].item == 1001 && items[0].index == 0 && items[0].flags == 1, "the waiting item arrives (ReceivedItems index 0, item 1001)");

        // Checks go to the server, and its RoomUpdate moves them to checked.
        client.SendChecks({2001, 2002});
        const bool sent = PollUntil(client, [&] { return mock.Checked().size() >= 2; }, 5.0);
        Check(sent, "checks reach the server (LocationChecks 2001, 2002)");
        const bool confirmed = PollUntil(client, [&] { return client.ServerChecked().count(2001) != 0; }, 5.0);
        Check(confirmed && client.ServerChecked() == std::set<int64_t>{2001, 2002} && client.ServerMissing().empty(),
              "the server's RoomUpdate confirms them: both checked, none missing");

        // The server drops the connection: the client comes back by itself.
        const int connectsBefore = mock.Connects();
        mock.DropAll();
        const bool back = PollUntil(client, [&] { return mock.Connects() > connectsBefore && client.GetState() == Archipelago::State::Connected; }, 20.0);
        Check(back, "after the server drops it, the client reconnects to the slot by itself");

        client.Disconnect();
        Check(client.GetState() == Archipelago::State::Disconnected, "Disconnect leaves it disconnected");
    }
    // A slot the room does not have: refused, and not retried.
    {
        Archipelago::Client client("", uuidFile);
        client.Connect(server, "Nobody", "pw");
        const bool refused = PollUntil(client, [&] { return !client.Refusal().empty(); }, 10.0);
        PollUntil(client, [] { return false; }, 0.5);
        Check(refused && client.Refusal().front() == "InvalidSlot" && client.GetState() == Archipelago::State::Disconnected,
              "an unknown slot is refused (InvalidSlot) and left disconnected");
    }
    // No server: it keeps trying, and says so.
    {
        Archipelago::Client client("", uuidFile);
        client.Connect("ws://localhost:38998", "Player1", "pw");
        PollUntil(client, [] { return false; }, 1.0);
        Check(client.GetState() == Archipelago::State::Connecting, "with no server there it stays Connecting (retrying)");
        client.Disconnect();
    }

    std::error_code ec;
    std::filesystem::remove_all(scratch, ec);
    std::printf("\nAP CLIENT CHECK: %s (%d failure%s)\n", g_failures == 0 ? "PASS" : "FAIL", g_failures, g_failures == 1 ? "" : "s");
    return g_failures == 0 ? 0 : 1;
}
