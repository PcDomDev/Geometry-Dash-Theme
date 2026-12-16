// Glass Hover — a light band sweeps over a button when the cursor enters it (desktop) or when it is pressed.
#include <Geode/Geode.hpp>
#include <Geode/modify/CCMenuItemSpriteExtra.hpp>
#include <Geode/cocos/misc_nodes/CCClippingNode.h>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;

static constexpr float SWEEP_SECONDS = 0.45f;   // duration of one sweep
static constexpr float MAX_BUTTON_SIZE = 320.f; // ignore huge sprites (backgrounds, banners)
static constexpr float MIN_BUTTON_SIZE = 16.f;  // ignore tiny sprites (dots, arrows)

class $modify(GlassButton, CCMenuItemSpriteExtra) {
    struct Fields {
        CCSprite* band = nullptr;   // the moving light band
        CCSize size {};
        float t = 1.f;              // sweep progress 0..1 (1 = idle)
        bool wasOver = false;
    };

    bool init(CCNode* normalSprite, CCNode* selectedSprite, CCObject* target, SEL_MenuHandler callback) {
        if (!CCMenuItemSpriteExtra::init(normalSprite, selectedSprite, target, callback)) return false;

        auto spr = typeinfo_cast<CCSprite*>(normalSprite);
        if (!spr) return true;
        auto size = spr->getContentSize();
        if (size.width > MAX_BUTTON_SIZE || size.height > MAX_BUTTON_SIZE
            || size.width < MIN_BUTTON_SIZE || size.height < MIN_BUTTON_SIZE) return true;

        auto band = CCSprite::create("glass-sheen.png"_spr);
        if (!band) {
            static bool warned = false;
            if (!warned) {
                warned = true;
                log::error("GlassHover: glass-sheen.png did not load");
            }
            return true;
        }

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

        static bool logged = false;
        if (!logged) {
            logged = true;
            log::info("GlassHover: sheen attached to the first button ({}x{})", size.width, size.height);
        }
        return true;
    }

    // Runs every frame while the button is on screen. No timer, so nothing can outlive the button.
    void visit() override {
        this->tickGlass();
        CCMenuItemSpriteExtra::visit();
    }

    void tickGlass() {
        auto f = m_fields.self();
        if (!f->band) return;

        bool over = this->isSelected();   // pressed (works on mobile too)
#ifndef GEODE_IS_MOBILE
        if (!over && this->isEnabled() && this->isVisible()) {
            auto local = this->convertToNodeSpace(getMousePos());
            over = CCRect { 0.f, 0.f, f->size.width, f->size.height }.containsPoint(local);
        }
#endif
        if (over && !f->wasOver) f->t = 0.f;    // restart the sweep on enter / press
        f->wasOver = over;

        if (f->t < 1.f) {
            float dt = CCDirector::sharedDirector()->getDeltaTime();
            f->t = std::min(1.f, f->t + dt / SWEEP_SECONDS);
            float e = f->t * f->t * (3.f - 2.f * f->t);                       // smoothstep
            f->band->setPositionX(-0.6f * f->size.width + e * 2.2f * f->size.width);
            f->band->setOpacity(static_cast<GLubyte>(std::sin(f->t * 3.14159f) * 190.f));
        } else {
            f->band->setOpacity(0);
        }
    }
};
