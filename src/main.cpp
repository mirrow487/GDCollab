#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/web.hpp>
#include <random>
#include <cmath>

using namespace geode::prelude;

// Compare layouts once on join. Ignore editor-specific IDs and array order.
static uint64_t layoutKey(CCArray* objects) {
    uint64_t sum = 0;
    for (auto obj : CCArrayExt<GameObject*>(objects)) {
        uint64_t key = obj->m_objectID;
        for (float v : {obj->getPositionX(), obj->getPositionY()})
            key = key * 1000003 + std::llround(v * 10);
        key ^= key >> 30;
        key *= 0xbf58476d1ce4e5b9ULL;
        sum += key ^ (key >> 27);
    }
    return sum;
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
        std::string prefix, url;
        geode::async::TaskHolder<geode::utils::web::WebResponse> task;
    };

    bool init(LevelEditorLayer* layer) {
        if (!EditorUI::init(layer)) return false;
        auto size = CCDirector::sharedDirector()->getWinSize();
        auto menu = CCMenu::create();
        menu->setPosition({size.width * .5f, size.height - 41});
        auto button = ButtonSprite::create("Collab");
        button->setScale(.45f);
        menu->addChild(CCMenuItemSpriteExtra::create(button, this, menu_selector(CollabUI::toggleRoom)));
        this->addChild(menu, 50);
        auto label = CCLabelBMFont::create("", "bigFont.fnt");
        label->setAnchorPoint({0, 1});
        label->setPosition({8, size.height - 65});
        label->setColor({120, 240, 255});
        this->addChild(label, 49);
        m_fields->panel = label;
        return true;
    }

    void displayPeer(std::string const& text) {
        auto label = m_fields->panel;
        label->setString(text.c_str());
        label->setScale(std::min(.32f, 190.f / std::max(1.f, label->getContentWidth())));
    }

    void toggleRoom(CCObject*) {
        auto f = m_fields.self();
        if (!f->prefix.empty()) {
            this->unschedule(schedule_selector(CollabUI::pollRoom));
            f->task.cancel();
            f->prefix.clear();
            displayPeer("");
            return;
        }
        auto room = Mod::get()->getSettingValue<std::string>("room");
        auto url = Mod::get()->getSettingValue<std::string>("relay");
        if (room.size() < 8 || room.size() > 64 ||
            room.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos ||
            !(url.starts_with("https://") || url.starts_with("http://"))) {
            FLAlertLayer::create("Collab", "Set a relay URL and room code in the mod settings first.", "OK")->show();
            return;
        }
        if (url.back() == '/') url.pop_back();
        f->url = url + "/sync";
        std::random_device rng;
        f->prefix = fmt::format("{}\n{:08x}{:08x}\n{:016x}\n", room, rng(), rng(), layoutKey(m_editorLayer->m_objects));
        displayPeer("Connecting...");
        this->schedule(schedule_selector(CollabUI::pollRoom), .5f);
    }

    void pollRoom(float) {
        auto f = m_fields.self();
        if (f->task.isPending()) return;
        auto selected = this->getSelectedObjects();
        auto count = selected ? selected->count() : 0;
        auto info = count == 1 ? describe(static_cast<GameObject*>(selected->objectAtIndex(0)))
                               : fmt::format("{} selected", count);
        geode::utils::web::WebRequest req;
        req.followRedirects(false).timeout(asp::Duration::fromSecs(5)).bodyString(f->prefix + info);
        f->task.spawn(req.post(f->url), [this](geode::utils::web::WebResponse response) {
            auto body = response.string().unwrapOr("");
            if (!response.ok() || body.empty() || body.size() > 256 ||
                !std::all_of(body.begin(), body.end(), [](unsigned char c) {
                    return c == '\n' || (c >= 32 && c <= 126);
                })) {
                displayPeer("Relay error - retrying");
                return;
            }
            displayPeer(body);
        });
    }
};
