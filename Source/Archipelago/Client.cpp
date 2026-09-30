// The Archipelago client (Client.h): apclientpp, and the log and queues the
// app reads. ASIO_STANDALONE, AP_NO_SCHEMA and the Windows defines come from
// CMakeLists.txt (the ap_client_deps target).

#include "Archipelago/Client.h"

#include <apclient.hpp>
#include <apuuid.hpp>

#include <chrono>
#include <exception>
#include <list>
#include <utility>

namespace Archipelago {

namespace {
constexpr size_t kLogLines = 500;
// Every item, the slot's own and its starting inventory too (§6: they are
// applied the same way wherever they come from).
constexpr int kItemsHandling = 0b111;
constexpr const char* kDeathLinkTag = "DeathLink";
constexpr size_t kSentDeathsKept = 16;
} // namespace

const char* StateName(State state) {
    switch (state) {
        case State::Disconnected: return "Disconnected";
        case State::Connecting: return "Connecting";
        case State::RoomInfo: return "Connecting to the slot";
        case State::Connected: return "Connected";
    }
    return "?";
}

struct Client::Impl {
    std::unique_ptr<APClient> ap;
    bool dropAfterPoll = false; // a handler asked to end the connection
};

Client::Client(std::string certStore, std::string uuidFile)
    : impl_(std::make_unique<Impl>()), certStore_(std::move(certStore)), uuidFile_(std::move(uuidFile)) {}

Client::~Client() = default;

void Client::AddLog(LogLine::Kind kind, std::string text) {
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
    log_.push_back({kind, std::move(text)});
    while (log_.size() > kLogLines) log_.pop_front();
}

void Client::Connect(const std::string& server, const std::string& slot, const std::string& password) {
    Disconnect();
    impl_->dropAfterPoll = false;
    server_ = server;
    slot_ = slot;
    password_ = password;
    slotData_.clear();
    refusal_.clear();
    try {
        const std::string uuid = ap_get_uuid(uuidFile_, server);
        impl_->ap = std::make_unique<APClient>(uuid, kGameName, server, certStore_);
    } catch (const std::exception& e) {
        AddLog(LogLine::Kind::Error, std::string("Could not start the connection: ") + e.what());
        impl_->ap.reset();
        return;
    }
    APClient& ap = *impl_->ap;
    AddLog(LogLine::Kind::Info, "Connecting to " + server + "...");
    ap.set_socket_connected_handler([this] { AddLog(LogLine::Kind::Info, "Connected to the server."); });
    ap.set_socket_error_handler([this](const std::string& error) {
        if (!error.empty()) AddLog(LogLine::Kind::Error, "Connection error: " + error);
    });
    ap.set_socket_disconnected_handler([this] { AddLog(LogLine::Kind::Info, "Disconnected from the server; retrying."); });
    ap.set_room_info_handler([this] {
        AddLog(LogLine::Kind::Info, "Room found (seed " + impl_->ap->get_seed() + "); connecting slot \"" + slot_ + "\"...");
        std::list<std::string> tags;
        if (deathLink_) tags.push_back(kDeathLinkTag);
        impl_->ap->ConnectSlot(slot_, password_, kItemsHandling, tags);
    });
    ap.set_slot_connected_handler([this](const nlohmann::json& slotData) {
        slotData_ = slotData.dump();
        AddLog(LogLine::Kind::Info, "Slot \"" + slot_ + "\" connected (player " + std::to_string(impl_->ap->get_player_number()) + ").");
    });
    ap.set_slot_refused_handler([this](const std::list<std::string>& errors) {
        refusal_.assign(errors.begin(), errors.end());
        std::string why;
        for (const std::string& e : errors) why += (why.empty() ? "" : ", ") + e;
        AddLog(LogLine::Kind::Error, "The server refused the slot: " + (why.empty() ? std::string("no reason given") : why));
        // Refused is final: retrying the same name and password would only be
        // refused again. (After poll() returns: this runs inside it.)
        impl_->dropAfterPoll = true;
    });
    ap.set_slot_disconnected_handler([this] { AddLog(LogLine::Kind::Info, "Slot disconnected."); });
    ap.set_items_received_handler([this](const std::list<APClient::NetworkItem>& items) {
        for (const APClient::NetworkItem& i : items) {
            items_.push_back({i.index, i.item, i.location, i.player, i.flags});
        }
    });
    ap.set_print_json_handler([this](const std::list<APClient::TextNode>& message) {
        AddLog(LogLine::Kind::Server, impl_->ap->render_json(message, APClient::RenderFormat::TEXT));
    });
    ap.set_print_handler([this](const std::string& text) { AddLog(LogLine::Kind::Server, text); });
    ap.set_location_info_handler([this](const std::list<APClient::NetworkItem>& items) {
        for (const APClient::NetworkItem& i : items) {
            scouts_.push_back({i.location, i.item, i.player, i.flags});
        }
    });
    ap.set_bounced_handler([this](const nlohmann::json& packet) {
        const auto tags = packet.find("tags");
        bool deathLink = false;
        if (tags != packet.end() && tags->is_array()) {
            for (const nlohmann::json& t : *tags) deathLink = deathLink || (t.is_string() && t == kDeathLinkTag);
        }
        const auto data = packet.find("data");
        if (!deathLink_ || !deathLink || data == packet.end() || !data->is_object()) {
            return;
        }
        const double time = data->value("time", 0.0);
        for (double sent : sentDeaths_) {
            if (sent == time) return; // our own, bounced back
        }
        DeathLinkEvent death;
        death.source = data->value("source", std::string());
        death.cause = data->value("cause", std::string());
        AddLog(LogLine::Kind::Info, death.cause.empty() ? "DeathLink: " + death.source + " died."
                                                        : "DeathLink: " + death.cause);
        deaths_.push_back(std::move(death));
    });
}

void Client::Disconnect() {
    if (impl_->ap) {
        impl_->ap.reset();
        AddLog(LogLine::Kind::Info, "Disconnected.");
    }
}

void Client::Poll() {
    if (!impl_->ap) return;
    try {
        impl_->ap->poll();
    } catch (const std::exception& e) {
        AddLog(LogLine::Kind::Error, std::string("Connection failed: ") + e.what());
        impl_->ap.reset();
    }
    if (impl_->dropAfterPoll) {
        impl_->dropAfterPoll = false;
        impl_->ap.reset();
    }
}

State Client::GetState() const {
    if (!impl_->ap) return State::Disconnected;
    switch (impl_->ap->get_state()) {
        case APClient::State::DISCONNECTED:
        case APClient::State::SOCKET_CONNECTING:
        case APClient::State::SOCKET_CONNECTED: return State::Connecting;
        case APClient::State::ROOM_INFO: return State::RoomInfo;
        case APClient::State::SLOT_CONNECTED: return State::Connected;
    }
    return State::Disconnected;
}

std::string Client::SeedName() const { return impl_->ap ? impl_->ap->get_seed() : std::string(); }

int Client::PlayerNumber() const { return impl_->ap ? impl_->ap->get_player_number() : -1; }

std::string Client::PlayerName(int slot) const { return impl_->ap ? impl_->ap->get_player_alias(slot) : std::string(); }

std::vector<ReceivedItem> Client::TakeItems() { return std::exchange(items_, {}); }

void Client::SendChecks(const std::vector<int64_t>& locations) {
    if (!impl_->ap || locations.empty()) return;
    impl_->ap->LocationChecks(std::list<int64_t>(locations.begin(), locations.end()));
}

std::set<int64_t> Client::ServerChecked() const {
    return impl_->ap ? impl_->ap->get_checked_locations() : std::set<int64_t>{};
}

std::set<int64_t> Client::ServerMissing() const {
    return impl_->ap ? impl_->ap->get_missing_locations() : std::set<int64_t>{};
}

void Client::Scout(const std::vector<int64_t>& locations) {
    if (!impl_->ap || locations.empty()) return;
    impl_->ap->LocationScouts(std::list<int64_t>(locations.begin(), locations.end()));
}

std::vector<ScoutedItem> Client::TakeScouts() { return std::exchange(scouts_, {}); }

void Client::SendGoal() {
    if (!impl_->ap) return;
    impl_->ap->StatusUpdate(APClient::ClientStatus::GOAL);
    AddLog(LogLine::Kind::Info, "Goal complete: the server has been told.");
}

void Client::SendTags() {
    if (!impl_->ap || impl_->ap->get_state() != APClient::State::SLOT_CONNECTED) return;
    std::list<std::string> tags;
    if (deathLink_) tags.push_back(kDeathLinkTag);
    impl_->ap->ConnectUpdate(false, 0, true, tags);
}

void Client::SetDeathLink(bool on) {
    if (on == deathLink_) return;
    deathLink_ = on;
    if (!on) deaths_.clear();
    SendTags(); // a connection made later carries it in its Connect
    AddLog(LogLine::Kind::Info, on ? "DeathLink is on." : "DeathLink is off.");
}

void Client::SendDeath(const std::string& cause) {
    if (!deathLink_ || !impl_->ap || impl_->ap->get_state() != APClient::State::SLOT_CONNECTED) return;
    const double time =
        std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    sentDeaths_.push_back(time);
    if (sentDeaths_.size() > kSentDeathsKept) sentDeaths_.erase(sentDeaths_.begin());
    nlohmann::json data = {{"time", time}, {"source", slot_}};
    if (!cause.empty()) data["cause"] = cause;
    impl_->ap->Bounce(data, {}, {}, {kDeathLinkTag});
    AddLog(LogLine::Kind::Info, "DeathLink: sent" + (cause.empty() ? std::string(".") : ": " + cause));
}

std::vector<DeathLinkEvent> Client::TakeDeaths() { return std::exchange(deaths_, {}); }

} // namespace Archipelago
