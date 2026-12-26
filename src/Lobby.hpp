#pragma once
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <chrono>
#include "Snapshot.hpp"

static Snapshot captureLevel(LevelEditorLayer* editor) {
    auto l = editor->m_level;
    auto data = editor->getLevelString();
    if (!data.empty() && !data.starts_with("k"))
        data = ZipUtils::decompressString(data, false, 0);
    return {l->m_audioTrack, l->m_songID, l->m_levelLength, l->m_levelName,
        l->m_songIDs, l->m_sfxIDs, std::move(data)};
}

// Always allocate a fresh local level. Never import a remote level ID or save path.
static GJGameLevel* localCopy(Snapshot const& s, std::string prefix) {
    if (!s.level.starts_with("k")) return nullptr;
    auto encoded = ZipUtils::compressString(s.level, false, 6, 0);
    if (encoded.empty()) return nullptr;
    auto l = GameLevelManager::get()->createNewLevel();
    if (!l) return nullptr;
    l->m_levelName = prefix + s.name;
    l->m_songID = s.song;
    l->m_audioTrack = s.track;
    l->m_songIDs = s.songs;
    l->m_sfxIDs = s.effects;
    l->m_levelLength = s.length;
    l->setLevelString(encoded);
    l->setObjectCount(static_cast<int>(std::count(s.level.begin(),s.level.end(),';'))-1);
    auto levels = LocalLevelManager::get()->m_localLevels;
    if (!levels->containsObject(l)) levels->insertObject(l,0);
    return l;
}

struct Lobby {
    using Clock = std::chrono::steady_clock;
    unsigned room = 0;
    int owner = 0, partner = 0;
    bool ready = false, host = false;
    std::string token, packed;
    Download download;
    size_t sent = 0;
    LevelEditorLayer* editor = nullptr;
    GJGameLevel* opening = nullptr;
    Clock::time_point expires{}, retry{}, lastSend{};

    bool valid() const {
        return room && Clock::now() < expires && globed::api::net::isConnected() &&
            globed::api::room::getId() == room && globed::api::room::getOwner() == owner &&
            (!host || (editor && LevelEditorLayer::get() == editor));
    }
    void start(LevelEditorLayer* layer) {
        *this = {};
        room = globed::api::room::getId();
        owner = globed::api::room::getOwner();
        editor = layer;
        host = layer != nullptr;
        expires = Clock::now() + std::chrono::minutes(5);
        if (!host) {
            partner = owner;
            std::random_device rng;
            token = fmt::format("{:08x}{:08x}",rng(),rng());
        }
    }
    void receive(int sender, std::string const& data) {
        if (!valid() || sender<=0 || (partner && sender!=partner) || data.size()>Snapshot::chunk+128) return;
        if (!data.starts_with("GET ") && !data.starts_with("PART ")) return;
        std::istringstream in(data);
        unsigned id;
        std::string op, request;
        size_t off, size;
        if (!(in>>op>>id>>request>>off) || room!=id || request.size()!=16 ||
            request.find_first_not_of("0123456789abcdef")!=std::string::npos ||
            (!token.empty() && token!=request)) return;
        if (host && op=="GET") {
            if (!partner && !off) { partner=sender; token=request; }
            if (!ready || off>=packed.size() || off%Snapshot::chunk || off>sent ||
                Clock::now()-lastSend < std::chrono::milliseconds(150)) return;
            lastSend=Clock::now();
            auto bytes=packed.substr(off,Snapshot::chunk);
            sent=std::max(sent,off+bytes.size());
            CollabEvent(fmt::format("PART {} {} {} {} ",room,token,off,packed.size())+bytes).send(partner);
        } else if (!host && op=="PART" && !ready && in>>size && in.get()==' ') {
            if (download.append(off,size,std::string_view(data).substr(static_cast<size_t>(in.tellg()))))
                retry={};
        }
    }
};
static Lobby lobby;

class CollabRoomButton : public CCNode {
public:
    void open(CCObject*) {
        unsigned id=globed::api::room::getId();
        int owner=globed::api::room::getOwner();
        if (!id || owner<=0) return;
        if (globed::api::room::isOwner()) {
            FLAlertLayer::create("Host Level","Open your level in the editor and choose Collab, then Host Level. Your guest stays here and chooses Join Level.","OK")->show();
            return;
        }
        if (lobby.valid()) {
            lobby={};
            Notification::create("Download cancelled")->show();
            return;
        }
        createQuickPopup("Join Level",fmt::format("Download a new editable copy from account <cy>{}</c> and open it with live edits enabled? Only join a trusted host. Stay here during transfer.",owner),
            "Cancel","Join Level",[id,owner](FLAlertLayer*,bool ok){
                if (ok && id==globed::api::room::getId() && owner==globed::api::room::getOwner())
                    lobby.start(nullptr);
            });
    }
};

class RoomWatcher : public CCObject {
public:
    void tick(float) {
        if (!globed::api::available()) return;
        if (lobby.room && !lobby.valid()) {
            if (!lobby.host) Notification::create("Transfer expired or room changed")->show();
            lobby={};
        }
        if (!globed::api::room::isInRoom()) return;
        auto scene=CCDirector::sharedDirector()->getRunningScene();
        if (!scene) return;
        for (auto layer : CCArrayExt<CCNode*>(scene->getChildren())) {
            auto list=layer->getChildByID("player-list-menu");
            if (!list || !list->getChildByID("room-name-btn")) continue;
            auto row=list->getChildByID("room-buttons");
            if (!row) return;
            if (!row->getChildByID("collab-connect"_spr)) {
                auto target=new CollabRoomButton();
                target->init();
                auto sprite=ButtonSprite::create(globed::api::room::isOwner() ? "Collab" : "Join Level");
                sprite->setScale(.65f);
                auto item=CCMenuItemSpriteExtra::create(sprite,target,menu_selector(CollabRoomButton::open));
                item->addChild(target);
                target->release();
                item->setID("collab-connect"_spr);
                row->addChild(item);
                row->updateLayout();
            }
            auto bar=static_cast<CCLayerColor*>(list->getChildByID("download-bar"_spr));
            if (!bar) {
                bar=CCLayerColor::create({50,235,170,255},1,5);
                bar->setID("download-bar"_spr);
                bar->setPosition({10,3});
                list->addChild(bar,20);
            }
            bar->setVisible(lobby.room && !lobby.host);
            if (!lobby.room || lobby.host || lobby.ready) return;
            auto& d=lobby.download;
            bar->setContentSize({(list->getContentWidth()-20)*(d.total ? float(d.data.size())/d.total : .02f),5});
            if (d.done()) {
                Snapshot copy;
                if (!copy.unpack(d.data) || !(lobby.opening=localCopy(copy,"Collab "))) {
                    lobby={};
                    Notification::create("Invalid level - transfer stopped")->show();
                    return;
                }
                lobby.ready=true;
                GameLevelManager::get()->m_returnToLocalLevels=true;
                auto next=LevelEditorLayer::scene(lobby.opening,false);
                CCDirector::sharedDirector()->replaceScene(CCTransitionFade::create(.4f,next));
                return;
            }
            if (Lobby::Clock::now()>=lobby.retry) {
                CollabEvent(fmt::format("GET {} {} {}",lobby.room,lobby.token,d.data.size())).send(lobby.owner);
                lobby.retry=Lobby::Clock::now()+std::chrono::seconds(2);
            }
            return;
        }
        if (!lobby.host && !lobby.ready) lobby={};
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
                schedule_selector(RoomWatcher::tick), watcher, .25f, false);
            watcher->release();
            CollabEvent::listen([](CollabEvent const& ev, globed::EventOptions const& opts){
                lobby.receive(opts.sender, ev.data);
            }).leak();
        }
        return true;
    }
};
