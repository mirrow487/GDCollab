#pragma once
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <chrono>

// A pairing is valid for one editor opening in the current room only.
struct Lobby {
    using Clock = std::chrono::steady_clock;
    unsigned room = 0;
    int owner = 0, partner = 0;
    bool ready = false, host = false;
    std::string invitation;
    Clock::time_point expires{}, retry{};

    bool valid() const {
        return room && Clock::now() < expires && globed::api::net::isConnected() &&
            globed::api::room::getId() == room && globed::api::room::getOwner() == owner;
    }
    void confirm() {
        ready = true;
        expires = Clock::now() + std::chrono::minutes(3);
        CollabEvent("paired " + std::to_string(room) + " " + invitation).send(partner);
        Notification::create("Paired! Open your level copy.")->show();
    }
    void receive(int sender, std::string const& data) {
        if (!valid() || sender <= 0 || (partner && partner != sender)) return;
        auto tag = std::to_string(room) + " ";
        if (!host && !ready && sender == owner && data == "paired " + tag + invitation) {
            ready = true;
            expires = Clock::now() + std::chrono::minutes(3);
            Notification::create("Paired! Open your level copy.")->show();
        }
        if (!host || !data.starts_with("invite " + tag)) return;
        auto token = data.substr(7 + tag.size());
        if (token.size()!=16 || token.find_first_not_of("0123456789abcdef")!=std::string::npos) return;
        if (partner) {
            if (ready && token == invitation) CollabEvent("paired " + tag + invitation).send(sender);
            return;
        }
        invitation = token;
        partner = sender;
        if (globed::api::user::isFriend(sender)) return confirm();
        Notification::create("Guest request - press Collab")->show();
    }
    void start(unsigned id, int account) {
        if (!id || !globed::api::net::isConnected() || globed::api::room::getId()!=id ||
            globed::api::room::getOwner()!=account) return;
        *this = {};
        room = id;
        owner = account;
        host = globed::api::room::isOwner();
        expires = Clock::now() + std::chrono::minutes(2);
        if (!host) {
            partner = owner;
            std::random_device rng;
            invitation = fmt::format("{:08x}{:08x}", rng(), rng());
        }
        Notification::create(host ? "Waiting for guest..." : "Joining host...")->show();
    }
};
static Lobby lobby;

class CollabRoomButton : public CCNode {
public:
    void open(CCObject*) {
        auto id = globed::api::room::getId();
        int account = globed::api::room::getOwner();
        if (!id || account <= 0) return;
        if (lobby.valid()) {
            if (lobby.host && lobby.partner && !lobby.ready) {
                auto token = lobby.invitation;
                createQuickPopup("Collab request", fmt::format("Allow account <cy>{}</c> to edit your next level copy? Only accept a trusted guest.", lobby.partner),
                    "Decline", "Accept", [token](FLAlertLayer*, bool ok) {
                        if (!lobby.valid() || lobby.invitation != token) return;
                        if (ok) lobby.confirm();
                        else lobby = {};
                    });
            } else {
                createQuickPopup("Collab", lobby.ready ? "Paired! Both players can now open identical editable copies." :
                    "Waiting for your friend to press Collab in this room.", "OK", "Cancel link",
                    [](FLAlertLayer*, bool cancel){ if (cancel) lobby = {}; });
            }
            return;
        }
        bool host = globed::api::room::isOwner();
        createQuickPopup("GD Collab", fmt::format("Room <cy>{}</c> - {}<br>Live edits apply to the next level you open. Use a backup. Remote changes can clear undo.", id,
            host ? "Pair with the first GD friend who joins. Other guests need approval." :
            fmt::format("Trust room owner {} to edit with you?", account)),
            "Cancel", host ? "Host" : "Join", [id, account](FLAlertLayer*, bool ok){
                if (ok) lobby.start(id, account);
            });
    }
};

// Globed rebuilds its button row on room changes. Restore our item only when missing.
class RoomWatcher : public CCObject {
public:
    void tick(float) {
        if (!globed::api::available()) return;
        if (!lobby.valid()) lobby = {};
        else if (!lobby.host && !lobby.ready && Lobby::Clock::now() >= lobby.retry) {
            CollabEvent("invite " + std::to_string(lobby.room) + " " + lobby.invitation).send(lobby.owner);
            lobby.retry = Lobby::Clock::now() + std::chrono::seconds(4);
        }
        if (!globed::api::room::isInRoom()) return;
        auto scene = CCDirector::sharedDirector()->getRunningScene();
        if (!scene) return;
        for (auto layer : CCArrayExt<CCNode*>(scene->getChildren())) {
            auto list = layer->getChildByID("player-list-menu");
            if (!list || !list->getChildByID("room-name-btn")) continue;
            auto row = list->getChildByID("room-buttons");
            if (!row || row->getChildByID("collab-connect"_spr)) continue;
            auto target = new CollabRoomButton();
            target->init();
            auto sprite = ButtonSprite::create("Collab");
            sprite->setScale(.75f);
            auto item = CCMenuItemSpriteExtra::create(sprite, target, menu_selector(CollabRoomButton::open));
            item->addChild(target);
            target->release();
            item->setID("collab-connect"_spr);
            row->addChild(item);
            row->updateLayout();
        }
    }
};

class $modify(CollabStart, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        static bool installed = false;
        if (!installed) {
            installed = true;
            auto watcher = new RoomWatcher();
            CCDirector::sharedDirector()->getScheduler()->scheduleSelector(
                schedule_selector(RoomWatcher::tick), watcher, .5f, false);
            watcher->release();
            CollabEvent::listen([](CollabEvent const& ev, globed::EventOptions const& opts){
                lobby.receive(opts.sender, ev.data);
            }).leak();
        }
        return true;
    }
};
