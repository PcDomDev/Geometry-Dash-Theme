// Glass Hover — a light band sweeps over a button when the cursor enters it (desktop), when it is pressed,
// and (softly, one button at a time) on its own every few seconds.
#include <Geode/Geode.hpp>
#include <Geode/modify/CCMenuItemSpriteExtra.hpp>
#include <Geode/cocos/misc_nodes/CCClippingNode.h>
#include <Geode/cocos/actions/CCActionInterval.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>

using namespace geode::prelude;

static constexpr float SWEEP_SECONDS = 0.45f;   // duration of one sweep
static constexpr float MAX_BUTTON_SIZE = 320.f; // ignore huge sprites (backgrounds, banners)
static constexpr float MIN_BUTTON_SIZE = 16.f;  // ignore tiny sprites (dots, arrows)
static constexpr double IDLE_GATE_SECONDS = 1.4;  // at most one idle shimmer on screen per this many seconds

static float rand01() { return static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX); }
static double nowSeconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
static double s_lastIdleStart = 0.0;

// Per-frame driver attached to the button with runAction().
// Cocos stops the action automatically when the button is destroyed or leaves the scene,
// so no timer can outlive the button. (Overriding visit() does not work here because Geode
// on Windows does not hook CCMenuItemSpriteExtra::visit / CCNode::visit.)
class GlassTicker : public CCActionInterval {
public:
    static GlassTicker* create(CCSprite* band, CCSize const& size) {
        auto ret = new GlassTicker();
        if (ret && ret->initWithDuration(0.f)) {
            ret->m_band = band;
            ret->m_size = size;
            ret->m_idleTimer = 1.f + rand01() * static_cast<float>(Mod::get()->getSettingValue<double>("idle-interval"));
            ret->autorelease();
            return ret;
        }
        CC_SAFE_DELETE(ret);
        return nullptr;
    }

    void startWithTarget(CCNode* target) override {
        CCActionInterval::startWithTarget(target);
    }

    void step(float dt) override {
        auto item = static_cast<CCMenuItemSpriteExtra*>(m_pTarget);
        if (!item || !m_band) return;

        bool over = item->isSelected();   // pressed (works on mobile too)
#ifndef GEODE_IS_MOBILE
        if (!over && item->isEnabled() && nodeIsVisible(item)) {
            auto local = item->convertToNodeSpace(cocos::getMousePos());
            over = CCRect { 0.f, 0.f, m_size.width, m_size.height }.containsPoint(local);
        }
#endif
        if (over && !m_wasOver) { m_t = 0.f; m_strength = 1.f; }    // restart the sweep on enter / press
        m_wasOver = over;

        // soft idle shimmer: when nothing is happening on this button, it occasionally lets one band pass
        auto mod = Mod::get();
        if (!over && m_t >= 1.f && mod->getSettingValue<bool>("idle-shimmer") && item->isEnabled() && nodeIsVisible(item)) {
            m_idleTimer -= dt;
            if (m_idleTimer <= 0.f) {
                double now = nowSeconds();
                float interval = static_cast<float>(mod->getSettingValue<double>("idle-interval"));
                if (now - s_lastIdleStart > IDLE_GATE_SECONDS) {   // global gate: one shimmer at a time
                    s_lastIdleStart = now;
                    m_t = 0.f;
                    m_strength = 0.55f;
                }
                m_idleTimer = interval * (0.7f + 0.6f * rand01());
            }
        }

        if (m_t < 1.f) {
            m_t = std::min(1.f, m_t + std::max(0.f, dt) / SWEEP_SECONDS);
            float e = m_t * m_t * (3.f - 2.f * m_t);                       // smoothstep
            m_band->setPositionX(-0.6f * m_size.width + e * 2.2f * m_size.width);
            m_band->setOpacity(static_cast<GLubyte>(std::sin(m_t * 3.14159f) * 190.f * m_strength));
        } else {
            m_band->setOpacity(0);
        }
    }

    bool isDone() override { return false; }
    CCActionInterval* reverse() override { return nullptr; }
    void update(float) override {}
    CCObject* copyWithZone(CCZone*) override { return nullptr; }

private:
    CCSprite* m_band = nullptr;
    CCSize m_size {};
    float m_t = 1.f;            // sweep progress 0..1 (1 = idle)
    float m_strength = 1.f;     // 1 = hover/press, <1 = soft idle shimmer
    float m_idleTimer = 0.f;    // seconds until this button wants to shimmer again
    bool m_wasOver = false;
};

class $modify(GlassButton, CCMenuItemSpriteExtra) {
    bool init(CCNode* normalSprite, CCNode* selectedSprite, CCObject* target, SEL_MenuHandler callback) {
        if (!CCMenuItemSpriteExtra::init(normalSprite, selectedSprite, target, callback)) return false;

        auto spr = typeinfo_cast<CCSprite*>(normalSprite);
        if (!spr) return true;
        auto size = spr->getContentSize();
        if (size.width > MAX_BUTTON_SIZE || size.height > MAX_BUTTON_SIZE
            || size.width < MIN_BUTTON_SIZE || size.height < MIN_BUTTON_SIZE) return true;

        // Stencil = the button's own picture. Sprites loaded from a plain .png file
        // (not from a spritesheet) have no display frame, so build it from the texture.
        CCSprite* stencil = nullptr;
        if (auto frame = spr->displayFrame()) {
            stencil = CCSprite::createWithSpriteFrame(frame);
        } else if (auto tex = spr->getTexture()) {
            stencil = CCSprite::createWithTexture(tex);
            if (stencil) {
                stencil->setTextureRect(spr->getTextureRect());
                auto stencilSize = stencil->getContentSize();
                if (stencilSize.width > 0.f && stencilSize.height > 0.f) {
                    stencil->setScaleX(size.width / stencilSize.width);
                    stencil->setScaleY(size.height / stencilSize.height);
                }
            }
        }
        if (!stencil) return true;

        stencil->setAnchorPoint({ 0.5f, 0.5f });
        stencil->setPosition({ size.width / 2, size.height / 2 });
        auto clip = CCClippingNode::create(stencil);
        if (!clip) return true;
        clip->setAlphaThreshold(0.25f);
        clip->setContentSize(size);
        clip->setZOrder(100);

        auto band = CCSprite::create("glass-sheen.png"_spr);
        if (!band) {
            static bool warned = false;
            if (!warned) {
                warned = true;
                log::error("GlassHover: glass-sheen.png did not load");
            }
            return true;
        }
        band->setBlendFunc({ GL_SRC_ALPHA, GL_ONE });          // additive: only adds light
        band->setScaleX(size.width * 0.9f / band->getContentSize().width);
        band->setScaleY(size.height * 1.5f / band->getContentSize().height);
        band->setPosition({ -size.width, size.height / 2 });
        band->setOpacity(0);
        clip->addChild(band);
        spr->addChild(clip);

        // This is an action (not a scheduler timer), so it is tied to the button's lifetime.
        if (auto ticker = GlassTicker::create(band, size)) {
            this->runAction(ticker);
        }

        static bool logged = false;
        if (!logged) {
            logged = true;
            log::info("GlassHover: sheen attached to the first button ({}x{})", size.width, size.height);
        }
        return true;
    }
};
