// Glass Hover — a light band sweeps over a button when the cursor enters it (desktop), when it is pressed,
// and (softly, one button at a time) on its own every few seconds.
// DRAFT: written against the Geode docs, not compiled or tested in-game. See README.md for the 3 spots most likely to need a tweak.
#include <Geode/Geode.hpp>
#include <Geode/modify/CCMenuItemSpriteExtra.hpp>
#include <chrono>
#include <cstdlib>

using namespace geode::prelude;

static constexpr float SWEEP_SECONDS = 0.45f;   // duration of one sweep
static constexpr float MAX_BUTTON_SIZE = 320.f; // ignore huge sprites (backgrounds, banners)
static constexpr double IDLE_GATE_SECONDS = 1.4;  // at most one idle shimmer on screen per this many seconds

static float rand01() { return static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX); }
static double nowSeconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
static double s_lastIdleStart = 0.0;

class $modify(GlassButton, CCMenuItemSpriteExtra) {
    struct Fields {
        CCSprite* band = nullptr;   // the moving light band
        CCSize size {};
        float t = 1.f;              // sweep progress 0..1 (1 = idle)
        float strength = 1.f;       // 1 = hover/press, <1 = soft idle shimmer
        float idleTimer = 0.f;      // seconds until this button wants to shimmer again
        bool wasOver = false;
    };

    // [tweak 1] if this signature does not match your Geode/GD version, hook the matching init overload
    bool init(CCNode* normalSprite, CCNode* selectedSprite, CCObject* target, SEL_MenuHandler callback) {
        if (!CCMenuItemSpriteExtra::init(normalSprite, selectedSprite, target, callback)) return false;

        auto spr = typeinfo_cast<CCSprite*>(normalSprite);
        if (!spr || !spr->displayFrame()) return true;
        auto size = spr->getContentSize();
        if (size.width > MAX_BUTTON_SIZE || size.height > MAX_BUTTON_SIZE || size.width < 16.f) return true;

        // clip the band to the button's own silhouette so light never leaks outside the shape
        auto stencil = CCSprite::createWithSpriteFrame(spr->displayFrame());
        stencil->setPosition({ size.width / 2, size.height / 2 });
        auto clip = CCClippingNode::create(stencil);
        clip->setAlphaThreshold(0.25f);
        clip->setContentSize(size);
        clip->setZOrder(100);

        auto band = CCSprite::create("glass-sheen.png"_spr);
        if (!band) return true;
        band->setBlendFunc({ GL_SRC_ALPHA, GL_ONE });          // additive: only adds light
        band->setScaleX(size.width * 0.9f / band->getContentSize().width);
        band->setScaleY(size.height * 1.5f / band->getContentSize().height);
        band->setPosition({ -size.width, size.height / 2 });
        band->setOpacity(0);
        clip->addChild(band);
        spr->addChild(clip);

        auto f = m_fields.self();
        f->band = band;
        f->size = size;
        f->idleTimer = 1.f + rand01() * static_cast<float>(Mod::get()->getSettingValue<double>("idle-interval"));
        this->schedule(schedule_selector(GlassButton::tickGlass));
        return true;
    }

    void tickGlass(float dt) {
        auto f = m_fields.self();
        if (!f->band) return;

        bool over = this->isSelected();   // pressed (works on mobile too)
#ifndef GEODE_IS_MOBILE
        if (!over && this->isEnabled() && nodeIsVisible(this)) {
            // [tweak 2] getMousePos() should be in the same coordinate space as touches; if hover is offset, convert it here
            auto local = this->convertToNodeSpace(getMousePos());
            auto s = this->getContentSize();
            over = CCRect { 0.f, 0.f, s.width, s.height }.containsPoint(local);
        }
#endif
        if (over && !f->wasOver) { f->t = 0.f; f->strength = 1.f; }    // restart the sweep on enter / press
        f->wasOver = over;

        // soft idle shimmer: when nothing is happening on this button, it occasionally lets one band pass
        auto mod = Mod::get();
        if (!over && f->t >= 1.f && mod->getSettingValue<bool>("idle-shimmer") && this->isEnabled() && nodeIsVisible(this)) {
            f->idleTimer -= dt;
            if (f->idleTimer <= 0.f) {
                double now = nowSeconds();
                float interval = static_cast<float>(mod->getSettingValue<double>("idle-interval"));
                if (now - s_lastIdleStart > IDLE_GATE_SECONDS) {   // global gate: one shimmer at a time
                    s_lastIdleStart = now;
                    f->t = 0.f; f->strength = 0.55f;
                }
                f->idleTimer = interval * (0.7f + 0.6f * rand01());
            }
        }

        if (f->t < 1.f) {
            f->t = std::min(1.f, f->t + dt / SWEEP_SECONDS);
            float e = f->t * f->t * (3.f - 2.f * f->t);                       // smoothstep
            f->band->setPositionX(-0.6f * f->size.width + e * 2.2f * f->size.width);
            f->band->setOpacity(static_cast<GLubyte>(std::sin(f->t * 3.14159f) * 190.f * f->strength));
        } else {
            f->band->setOpacity(0);
        }
    }
};
