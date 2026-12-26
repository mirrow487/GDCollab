#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/web.hpp>
#include <random>
#include <dankmeme.globed2/soft-link/API.hpp>
#include <dankmeme.globed2/core/Event.hpp>
#include "Peer.hpp"
#include <cmath>

#include <map>
#include <sstream>
#include <unordered_map>
using namespace geode::prelude;

using Records = std::map<std::string, std::string>;
struct CollabEvent : globed::ServerEvent<CollabEvent, globed::EventServer::Central> {
    static constexpr auto Id = "edits-v5"_spr;
    std::string data;
    explicit CollabEvent(std::string value) : data(std::move(value)) {}
    std::vector<uint8_t> encode() const { return {data.begin(), data.end()}; }
    static Result<CollabEvent> decode(std::span<const uint8_t> bytes) {
        if (bytes.empty() || bytes.size() > 12288) return Err("Invalid collab frame");
        return Ok(CollabEvent(std::string(bytes.begin(), bytes.end())));
    }
};

#include "Lobby.hpp"

struct Session {
    Peer peer;
    std::string url, prefix, client, reply;
    unsigned seq = 0, ack = 0, next = 0;
    std::unordered_map<int, std::string> ids;
    Records saved;
};

static std::string serializeObject(GameObject* o, LevelEditorLayer* layer) {
    auto s = o->getSaveString(layer);
    if (s.ends_with(';')) s.pop_back();
    return s;
}

static bool validRecord(std::string const& s) {
    return s.size() <= 16384 && s.starts_with("1,") &&
        s.find(',', 2) != std::string::npos && std::all_of(s.begin(), s.end(),
            [](unsigned char c){ return c > 32 && c < 127 && c != ';'; });
}
static std::string describe(GameObject* o) {
    std::string groups;
    for (int i = 0; i < o->m_groupCount && i < 6; ++i)
        groups += fmt::format(" {}", o->getGroupID(i));
    if (o->m_groupCount > 6) groups += " ...";
    return fmt::format(
        "ID {}   X {:.1f}   Y {:.1f}\nRotation {:.1f}   Scale {:.2f} x {:.2f}\n"
        "Layers {} / {}   Z {} / {}\nBase {}   Detail {}\nGroups{}",
        o->m_objectID, o->getPositionX(), o->getPositionY(), o->getRotation(),
        o->m_customScaleX, o->m_customScaleY, o->m_editorLayer, o->m_editorLayer2,
        static_cast<int>(o->getObjectZLayer()), o->getObjectZOrder(),
        o->m_baseColor ? o->m_baseColor->getColorMode() : 0,
        o->m_detailColor ? o->m_detailColor->getColorMode() : 0,
        groups.empty() ? " none" : groups);
}

class $modify(CollabUI, EditorUI) {
    struct Fields {
        CCLabelBMFont* panel;
        CCLabelBMFont* cursor;
        Session session;
        std::optional<geode::ListenerHandle> listener;
        geode::async::TaskHolder<geode::utils::web::WebResponse> task;
    };
    bool init(LevelEditorLayer* layer) {
        if (!EditorUI::init(layer)) return false;
        auto size = CCDirector::sharedDirector()->getWinSize();
        auto menu = CCMenu::create();
        menu->setPosition({size.width * .5f, size.height - 41});
        auto button = ButtonSprite::create("Collab");
        button->setScale(.45f);
        menu->addChild(CCMenuItemSpriteExtra::create(button, this, menu_selector(CollabUI::onCollab)));
        this->addChild(menu, 50);
        auto label = CCLabelBMFont::create("", "bigFont.fnt");
        label->setAnchorPoint({0, 1});
        label->setPosition({8, size.height - 65});
        label->setColor({120, 240, 255});
        this->addChild(label, 49);
        m_fields->panel = label;
        auto cursor = CCLabelBMFont::create("+ Friend", "bigFont.fnt");
        cursor->setColor({120, 240, 255});
        cursor->setAnchorPoint({0, .5f});
        cursor->setScale(.32f);
        cursor->setVisible(false);
        this->addChild(cursor, 48);
        m_fields->cursor = cursor;
        if (lobby.opening == m_editorLayer->m_level && lobby.ready && lobby.valid())
            this->scheduleOnce(schedule_selector(CollabUI::autoConnect), .25f);
        return true;
    }

    void onCollab(CCObject*) {
        auto& session=m_fields->session;
        if (!session.prefix.empty()) {
            if (session.peer.joined && !session.peer.host) {
                createQuickPopup("Guest editor","Save a Copy creates another local level. Your host keeps the original.",
                    "Disconnect","Save a Copy",[self=Ref<CollabUI>(this)](FLAlertLayer*,bool save){
                        if (!self->isRunning()) return;
                        if (!save) return self->stopRoom("");
                        auto copy=localCopy(captureLevel(self->m_editorLayer),"Copy ");
                        Notification::create(copy ? "Saved a local copy" : "Copy failed")->show();
                    });
                return;
            }
            return toggleRoom(nullptr);
        }
        if (lobby.host && lobby.valid()) {
            if (!lobby.partner) {
                lobby={};
                return displayPeer("Hosting cancelled");
            }
            auto guest=lobby.partner;
            auto token=lobby.token;
            createQuickPopup("Share Level",fmt::format("Send this level to account <cy>{}</c> and allow live edits? Verify the ID with your friend.",guest),
                "Decline","Share",[self=Ref<CollabUI>(this),guest,token](FLAlertLayer*,bool ok){
                    if (!self->isRunning() || !lobby.valid() || lobby.partner!=guest || lobby.token!=token) return;
                    if (!ok) { lobby={}; return self->displayPeer("Declined"); }
                    if (self->m_editorLayer->m_playbackMode!=PlaybackMode::Not) return;
                    auto snap=captureLevel(self->m_editorLayer);
                    lobby.packed=snap.pack();
                    Snapshot check;
                    if (!check.unpack(lobby.packed) || !localCopy(snap,"Backup ")) {
                        lobby={};
                        return self->displayPeer("Unsupported or large level");
                    }
                    lobby.ready=true;
                    lobby.expires=Lobby::Clock::now()+std::chrono::minutes(5);
                    self->toggleRoom(nullptr);
                });
            return;
        }
        if (!globed::api::available() || !globed::api::room::isOwner() || !globed::api::room::isInRoom())
            return toggleRoom(nullptr);
        auto id=globed::api::room::getId();
        createQuickPopup("Collab","Host this level for one trusted guest. A local backup is created before sending. Remote changes can clear undo.",
            "Same Copy","Host Level",[self=Ref<CollabUI>(this),id](FLAlertLayer*,bool host){
                if (!self->isRunning() || id!=globed::api::room::getId() || !globed::api::room::isOwner()) return;
                if (!host) return self->toggleRoom(nullptr);
                lobby.start(self->m_editorLayer);
                self->schedule(schedule_selector(CollabUI::hostStatus),.25f);
                self->displayPeer("Hosting - waiting for guest");
            });
    }

    void hostStatus(float) {
        if (!lobby.host || !lobby.valid() || lobby.editor!=m_editorLayer) {
            this->unschedule(schedule_selector(CollabUI::hostStatus));
            if (m_fields->session.prefix.empty()) displayPeer("Hosting ended");
            return;
        }
        if (!lobby.ready && lobby.partner)
            displayPeer(fmt::format("Account {} wants to join\nClick Collab to review",lobby.partner));
        if (lobby.ready && !lobby.packed.empty())
            displayPeer(fmt::format("Sending level {}%",100*lobby.sent/lobby.packed.size()));
    }

    void autoConnect(float) {
        if (lobby.opening == m_editorLayer->m_level && lobby.ready && lobby.valid() && m_fields->session.prefix.empty()) toggleRoom(nullptr);
    }

    void displayPeer(std::string const& text) {
        auto label = m_fields->panel;
        label->setString(text.c_str());
        label->setScale(std::min(.32f, 190.f / std::max(1.f, label->getContentWidth())));
    }

    void stopRoom(std::string message) {
        this->unschedule(schedule_selector(CollabUI::pollRoom));
        auto& peer = m_fields->session.peer;
        if (peer.joined && globed::api::room::getId() == peer.room)
            CollabEvent(peer.prefix() + "X" + (message.empty() ? "" : " " + message)).send(peer.partner);
        if (lobby.host && lobby.editor==m_editorLayer) lobby={};
        m_fields->listener.reset();
        m_fields->task.cancel();
        m_fields->session = Session{};
        m_fields->cursor->setVisible(false);
        displayPeer(message.empty() ? "" : "Sync stopped\n" + message);
    }

    void toggleRoom(CCObject*) {
        auto& s = m_fields->session;
        auto& peer = s.peer;
        if (peer.host && peer.partner && !peer.joined && peer.prompted) {
            if (globed::api::room::getId() != peer.room || !globed::api::room::isOwner())
                return stopRoom("Room changed");
            CollabEvent(peer.accept()).send(peer.partner);
            displayPeer("Connecting...");
            return;
        }
        if (!s.prefix.empty()) return stopRoom("");
        bool paired = lobby.ready && lobby.valid();
        if (!paired && !Mod::get()->getSettingValue<bool>("live")) {
            FLAlertLayer::create("Live editing", "Use a backup copy. Remote changes can clear undo history. Enable live edits in settings for trusted friends only.", "OK")->show();
            return;
        }
        auto room = Mod::get()->getSettingValue<std::string>("room");
        auto url = Mod::get()->getSettingValue<std::string>("relay");
        bool useGlobed = paired || Mod::get()->getSettingValue<bool>("globed");
        if (useGlobed && (!globed::api::available() || !globed::api::net::isConnected() ||
            !globed::api::room::isInRoom() || !globed::api::room::getId() || globed::api::room::getOwner() <= 0)) {
            FLAlertLayer::create("Collab", "Join a trusted Globed room first. Use Globed 2.3 or newer.", "OK")->show();
            return;
        }
        if (!useGlobed && (room.size() < 8 || room.size() > 64 ||
            room.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos ||
            !(url.starts_with("https://") || url.starts_with("http://")))) {
            FLAlertLayer::create("Collab", "Set a relay URL and room code in the mod settings first.", "OK")->show();
            return;
        }
        if (m_editorLayer->m_playbackMode != PlaybackMode::Not) return;
        if (!url.empty() && url.back() == '/') url.pop_back();
        s.url = url + "/edit2";
        std::random_device rng;
        s.client = fmt::format("{:08x}{:08x}", rng(), rng());
        // Stable baseline keys even if the two editors enumerate objects differently.
        std::vector<std::pair<std::string, int>> baseline;
        for (auto o : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            auto record = serializeObject(o, m_editorLayer);
            if (!validRecord(record)) return stopRoom("Unsupported object");
            baseline.emplace_back(record, o->m_uniqueID);
        }
        std::sort(baseline.begin(), baseline.end());
        uint64_t hash = 14695981039346656037ULL;
        for (auto const& [record, id] : baseline) {
            auto key = fmt::format("b_{}", s.saved.size());
            s.ids[id] = key;
            s.saved[key] = record;
            for (unsigned char c : record + ";") hash = (hash ^ c) * 1099511628211ULL;
        }
        s.prefix = fmt::format("{} {} {:016x}", room, s.client, hash);
        if (useGlobed) {
            peer.room = globed::api::room::getId();
            peer.owner = globed::api::room::getOwner();
            peer.host = globed::api::room::isOwner();
            if (paired) {
                peer.trusted = lobby.partner;
                if (!peer.host) {
                    s.client = lobby.token;
                    lobby = {};
                }
            }
            peer.local = s.client;
            peer.layout = fmt::format("{:016x}", hash);
            m_fields->listener.emplace(CollabEvent::listen([this](CollabEvent const& ev, globed::EventOptions const& opts) {
                auto& peer=m_fields->session.peer;
                if (peer.host && lobby.host && lobby.ready && ev.data.starts_with(std::to_string(peer.room)+" ") &&
                    !ev.data.starts_with(std::to_string(peer.room)+" "+lobby.token+" ")) return;
                peer.receive(opts.sender, ev.data);
            }));
            if (!peer.host) {
                peer.partner = peer.owner;
                CollabEvent(peer.hello()).send(peer.owner);
            }
            displayPeer(peer.host ? "Waiting for guest" : "Waiting for owner");
        } else displayPeer("Connecting...");
        this->schedule(schedule_selector(CollabUI::pollRoom), .5f);
    }

    void pollRoom(float) {
        auto f = m_fields.self();
        auto& s = f->session;
        auto layer = m_editorLayer;
        if (s.prefix.empty() || f->task.isPending() || layer->m_playbackMode != PlaybackMode::Not) return;

        auto& peer = s.peer;
        if (peer.room) {
            if (!globed::api::net::isConnected() || globed::api::room::getId() != peer.room ||
                globed::api::room::getOwner() != peer.owner) return stopRoom("Room changed");
            if (!peer.error.empty()) return stopRoom(peer.error);
            if (peer.host && peer.trusted && !peer.joined && !peer.partner) {
                if (!lobby.valid()) return stopRoom("Transfer expired");
                return;
            }
            if (++peer.idle > 180) return stopRoom("Timeout - check copies");
            if (!peer.joined) {
                if (peer.host && peer.partner && (peer.trusted || globed::api::user::isFriend(peer.partner))) {
                    if (peer.trusted) lobby={};
                    CollabEvent(peer.accept()).send(peer.partner);
                    displayPeer("Connecting...");
                    return;
                }
                peer.prompted = peer.host && peer.partner;
                if (peer.host && peer.partner)
                    displayPeer(fmt::format("Account {}\nCollab to accept\nIgnore if unknown", peer.partner));
                if (!peer.host && peer.idle % 8 == 0) CollabEvent(peer.hello()).send(peer.owner);
                return;
            }
            if (peer.host && !peer.received) {
                if (peer.idle % 8 == 0) CollabEvent(peer.prefix() + "A " + peer.layout).send(peer.partner);
                return;
            }
            if (!peer.inbox.empty()) {
                auto const& frame = peer.inbox.front();
                s.reply = fmt::format("{} {}", frame.seq, frame.data);
            }
        }
        Records current;
        std::map<std::string, GameObject*> live;
        for (auto o : CCArrayExt<GameObject*>(layer->m_objects)) {
            auto& key = s.ids[o->m_uniqueID];
            if (key.empty()) key = fmt::format("{}_{}", s.client, ++s.next);
            live[key] = o;
            current[key] = serializeObject(o, layer);
            if (!validRecord(current[key])) return stopRoom("Unsupported object");
        }
        auto selected = this->getSelectedObjects();
        if (!s.reply.empty()) {
            std::istringstream input(s.reply);
            std::string header, info, row;
            unsigned ack, pending;
            int x, y;
            std::getline(input, header);
            std::istringstream meta(header);
            if (!(meta >> ack >> x >> y >> pending) || ack < s.ack ||
                !std::getline(input, info) || info.size() > 240) return stopRoom("Invalid reply");
            Records edits;
            bool busy = false;
            while (std::getline(input, row)) {
                auto split = row.find(' ');
                if (split == std::string::npos) return stopRoom("Invalid edit");
                auto key = row.substr(0, split);
                auto value = row.substr(split + 1);
                if (peer.room && (peer.conflict(key) || edits.contains(key))) return stopRoom("Edit conflict");
                if (peer.room && !s.saved.contains(key) && !key.starts_with(peer.remote + "_"))
                    return stopRoom("Unknown object");
                if (value != "-" && !validRecord(value)) return stopRoom("Invalid object");
                if (current.contains(key) != s.saved.contains(key) ||
                    (current.contains(key) && current.at(key) != s.saved.at(key)))
                    return stopRoom("Edit conflict");
                if (live.contains(key) && selected && selected->containsObject(live.at(key))) busy = true;
                edits[key] = value;
            }
            if (busy) return displayPeer("Deselect to sync");
            for (auto const& [key, value] : edits) {
                GameObject* replacement = nullptr;
                if (value != "-") {
                    auto added = layer->createObjectsFromString(value + ";", true, true);
                    if (!added || added->count() != 1) return stopRoom("Import failed");
                    replacement = static_cast<GameObject*>(added->objectAtIndex(0));
                }
                if (live.contains(key)) {
                    // Undo entries can point to the object about to be destroyed.
                    layer->m_undoObjects->removeAllObjects();
                    layer->m_redoObjects->removeAllObjects();
                    s.ids.erase(live.at(key)->m_uniqueID);
                    layer->removeObject(live.at(key), true);
                }
                if (replacement) {
                    s.ids[replacement->m_uniqueID] = key;
                    current[key] = s.saved[key] = serializeObject(replacement, layer);
                } else {
                    current.erase(key);
                    s.saved.erase(key);
                }
            }
            if (!edits.empty()) this->updateButtons();
            if (peer.room) peer.finish(!edits.empty());
            s.ack = ack;
            s.reply.clear();
            f->cursor->setVisible(ack != 0);
            auto point = layer->m_objectLayer->convertToWorldSpace({float(x), float(y)});
            f->cursor->setPosition(this->convertToNodeSpace(point));
            std::replace(info.begin(), info.end(), '|', '\n');
            displayPeer(ack ? (pending ? "Sending edits\n" : "Friend\n") + info : info);
        }

        auto count = selected ? selected->count() : 0;
        auto info = count == 1 ? describe(static_cast<GameObject*>(selected->objectAtIndex(0)))
                               : fmt::format("{} selected", count);
        std::replace(info.begin(), info.end(), '\n', '|');
        auto mouse = layer->m_objectLayer->convertToNodeSpace(geode::cocos::getMousePos());
        std::string edits;
        std::vector<std::string> keys;
        for (auto const& [key, value] : current)
            if (!s.saved.contains(key) || s.saved.at(key) != value) {
                edits += "\n" + key + " " + value;
                keys.push_back(key);
            }
        for (auto const& [key, value] : s.saved)
            if (!current.contains(key)) {
                edits += "\n" + key + " -";
                keys.push_back(key);
            }
        if (peer.room) {
            auto status = fmt::format("{:.0f} {:.0f} 0\n{}", mouse.x, mouse.y, info);
            auto before = peer.sent;
            auto msg = peer.update(status, edits, keys);
            if (!peer.error.empty()) return stopRoom(peer.error);
            if (!msg.empty()) CollabEvent(std::move(msg)).send(peer.partner);
            if (peer.sent != before) s.saved = std::move(current);
            return;
        }
        auto packet = fmt::format("{} {} {} {:.0f} {:.0f}\n{}", s.prefix, ++s.seq, s.ack, mouse.x, mouse.y, info) + edits;
        if (packet.size() > 262144) return stopRoom("Edit too large");
        s.saved = std::move(current);
        geode::utils::web::WebRequest req;
        req.followRedirects(false).timeout(asp::Duration::fromSecs(5)).bodyString(packet);
        f->task.spawn(req.post(s.url), [this](geode::utils::web::WebResponse response) {
            auto body = response.string().unwrapOr("");
            if (!response.ok() || body.empty() || body.size() > 263000) {
                auto message = body.size() < 50 && !body.empty() &&
                    std::all_of(body.begin(), body.end(), [](unsigned char c){return c >= 32 && c <= 126;})
                    ? body : "Check relay";
                return stopRoom(message);
            }
            m_fields->session.reply = std::move(body);
        });
    }
};
