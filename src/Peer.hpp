#pragma once
#include <algorithm>
#include <deque>
#include <map>
#include <sstream>
#include <string>
#include <vector>

// Only handshake requests are accepted before the owner confirms a sender.
// Every subsequent frame is bound to both fresh session IDs and the room.
struct Peer {
    unsigned room = 0, received = 0, applied = 0, sent = 0, confirmed = 0;
    std::string pending;
    int retry = 0, trusted = 0;
    int owner = 0, partner = 0, idle = 0, quiet = 0;
    bool prompted = false, host = false, joined = false, oweAck = false;
    std::string local, remote, layout, error, previous;
    std::map<std::string, unsigned> outstanding;
    struct Frame { unsigned seq, ack; std::string data; };
    std::deque<Frame> inbox;

    std::string prefix() const {
        return std::to_string(room) + " " + local + " " + remote + " ";
    }
    std::string hello() const {
        return std::to_string(room) + " " + local + " - H " + layout;
    }
    std::string accept() {
        joined = true;
        idle = 0;
        return prefix() + "A " + layout;
    }

    void receive(int sender, std::string const& msg) {
        if ((trusted && sender != trusted) || !room || sender <= 0 || (partner && partner != sender) || msg.size() > 12288) return;
        std::istringstream in(msg);
        unsigned channel;
        std::string from, to, op, fingerprint;
        if (!(in >> channel >> from >> to >> op) || channel != room || from.size() != 16 ||
            from.find_first_not_of("0123456789abcdef") != std::string::npos) return;
        if (!joined) {
            if (!(in >> fingerprint)) return;
            if (trusted && host && op == "H" && fingerprint != layout) {
                error = "Different levels";
                return;
            }
            if (host && !partner && op == "H" && to == "-" && fingerprint == layout) {
                partner = sender;
                remote = from;
            } else if (!host && sender == owner && op == "A" && to == local && fingerprint == layout) {
                remote = from;
                joined = true;
                idle = 0;
            }
            return;
        }
        if (from != remote || to != local) return;
        if (op == "X") {
            std::string reason;
            std::getline(in, reason);
            error = reason.empty() ? "Friend disconnected" : "Peer:" + reason.substr(0, 42);
            return;
        }
        unsigned seq, ack;
        if (op == "K") {
            if (in >> ack && ack == sent && ack > confirmed) {
                confirmed = ack;
                pending.clear();
                idle = 0;
            }
            return;
        }
        if (op != "D" || !(in >> seq >> ack) || !seq || ack > sent || in.get() != ' ') return;
        if (seq <= received) {
            if (seq <= applied) oweAck = true;
            return;
        }
        // One reliable frame in flight per direction. Only acknowledge applied edits.
        if (seq != received + 1 || !inbox.empty()) return;
        if (ack == sent) pending.clear();
        received = seq;
        confirmed = std::max(confirmed, ack);
        idle = 0;
        inbox.push_back({seq, ack, msg.substr(static_cast<size_t>(in.tellg()))});
    }

    bool conflict(std::string const& key) const {
        auto it = outstanding.find(key);
        return it != outstanding.end() && it->second > inbox.front().ack;
    }
    void finish(bool) {
        auto const& frame = inbox.front();
        applied = frame.seq;
        std::erase_if(outstanding, [&](auto const& item){ return item.second <= frame.ack; });
        oweAck = true;
        inbox.pop_front();
    }
    std::string update(std::string const& status, std::string const& edits,
                       std::vector<std::string> const& keys) {
        if (!pending.empty() || (edits.empty() && status == previous && ++quiet < 20)) {
            if (oweAck) {
                oweAck = false;
                return prefix() + "K " + std::to_string(applied);
            }
            if (!pending.empty() && ++retry >= 4) {
                retry = 0;
                return pending;
            }
            return {};
        }
        std::string msg = prefix() + "D " + std::to_string(sent+1) + " " +
            std::to_string(applied) + " " + status + edits;
        if (msg.size() > 12288) { error = "Edit too large"; return {}; }
        pending = msg;
        retry = 0;
        ++sent;
        for (auto const& key : keys) outstanding[key] = sent;
        previous = status;
        quiet = 0;
        oweAck = false;
        return msg;
    }
};
