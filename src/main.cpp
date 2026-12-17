// Glass Hover — a light band sweeps over a button when the cursor enters it (desktop) or when it is pressed.
#include <Geode/Geode.hpp>
#include <Geode/modify/CCMenuItemSpriteExtra.hpp>
#include <Geode/cocos/misc_nodes/CCClippingNode.h>
#include <Geode/cocos/layers_scenes_transitions_nodes/CCLayer.h>
#include <Geode/cocos/actions/CCActionInterval.h>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;

static constexpr float SWEEP_SECONDS = 0.45f;    // duration of one sweep
static constexpr float MAX_BUTTON_SIZE = 400.f;  // ignore huge sprites (backgrounds, banners)
static constexpr float MIN_BUTTON_SIZE = 12.f;   // ignore tiny sprites (dots, arrows)
static constexpr int SHEEN_CLIP_TAG = 0x51A5001;
static constexpr int SHEEN_BAND_TAG = 0x51A5002;

// Where the button's picture sits inside the button node, in the button's own coordinates.
static void syncClipToPicture(CCMenuItemSpriteExtra* item, CCClippingNode* clip) {
    auto normal = item->getNormalImage();
    if (!normal) return;
    clip->setPosition(item->convertToNodeSpace(normal->convertToWorldSpace(CCPointZero)));
    clip->setScaleX(normal->getScaleX());
    clip->setScaleY(normal->getScaleY());
}

// True when the node and all its parents are running, visible and not fully transparent.
static bool isShown(CCNode* node) {
    if (!node || !node->isRunning()) return false;
    for (auto n = node; n; n = n->getParent()) {
        if (!n->isVisible()) return false;
        if (auto rgba = typeinfo_cast<CCNodeRGBA*>(n)) {
            if (rgba->getOpacity() == 0) return false;
        }
    }
    return true;
}

// Per-frame driver attached to the clip node with runAction().
// It must not run on the button itself: CCMenuItemSpriteExtra::activate() calls
// stopAllActions() on the button when it is pressed, which would freeze the sheen.
// The sheen lives as a tagged child of the button itself, and is looked up by tag every frame,
// so it can never be a dangling pointer if the button's picture is replaced or freed.
class GlassTicker : public CCActionInterval {
public:
    static GlassTicker* create() {
        auto ret = new GlassTicker();
        if (ret && ret->initWithDuration(0.f)) {
            ret->autorelease();
            return ret;
        }
        CC_SAFE_DELETE(ret);
        return nullptr;
    }

    void step(float dt) override {
        auto clip = typeinfo_cast<CCClippingNode*>(m_pTarget);
        if (!clip) return;
        auto item = typeinfo_cast<CCMenuItemSpriteExtra*>(clip->getParent());
        if (!item) return;
        auto band = static_cast<CCSprite*>(clip->getChildByTag(SHEEN_BAND_TAG));
        if (!band) return;

        syncClipToPicture(item, clip);

        bool shown = item->isEnabled() && isShown(item);
        bool pressed = shown && item->isSelected();
        bool over = pressed;
#ifndef GEODE_IS_MOBILE
        if (!over && shown) {
            auto size = clip->getContentSize();
            auto scale = clip->getScale();
            auto origin = clip->getPosition();
            float w = size.width * scale;
            float h = size.height * scale;
            if (w > 0.f && h > 0.f) {
                auto local = item->convertToNodeSpace(cocos::getMousePos());
                over = CCRect { origin.x, origin.y, w, h }.containsPoint(local);
            }
        }
#endif
        if ((over && !m_wasOver) || (pressed && !m_wasPressed)) {
            m_t = 0.f;   // restart the sweep on enter / press
        }
        m_wasOver = over;
        m_wasPressed = pressed;

        if (m_t < 1.f) {
            m_t = std::min(1.f, m_t + std::max(0.f, dt) / SWEEP_SECONDS);
            float e = m_t * m_t * (3.f - 2.f * m_t);                       // smoothstep
            auto size = clip->getContentSize();
            band->setPositionX(-0.6f * size.width + e * 2.2f * size.width);
            band->setOpacity(static_cast<GLubyte>(std::sin(m_t * 3.14159f) * 190.f));
        } else if (band->getOpacity() != 0) {
            band->setOpacity(0);
        }
    }

    bool isDone() override { return false; }
    CCActionInterval* reverse() override { return nullptr; }
    void update(float) override {}
    CCObject* copyWithZone(CCZone*) override { return nullptr; }

private:
    float m_t = 1.f;               // sweep progress 0..1 (1 = idle)
    bool m_wasOver = false;
    bool m_wasPressed = false;
};

class $modify(GlassButton, CCMenuItemSpriteExtra) {
    bool init(CCNode* normalSprite, CCNode* selectedSprite, CCObject* target, SEL_MenuHandler callback) {
        if (!CCMenuItemSpriteExtra::init(normalSprite, selectedSprite, target, callback)) return false;
        if (!normalSprite) return true;

        auto size = normalSprite->getContentSize();
        if (size.width > MAX_BUTTON_SIZE || size.height > MAX_BUTTON_SIZE
            || size.width < MIN_BUTTON_SIZE || size.height < MIN_BUTTON_SIZE) return true;

        // Stencil = the shape the sheen is clipped to. For sprites we copy the picture itself;
        // sprites loaded from a plain .png file (not from a spritesheet) have no display frame,
        // so build it from the texture. For other nodes fall back to a plain rectangle.
        CCNode* stencil = nullptr;
        if (auto spr = typeinfo_cast<CCSprite*>(normalSprite)) {
            if (auto frame = spr->displayFrame()) {
                stencil = CCSprite::createWithSpriteFrame(frame);
            }
            if (!stencil) {
                if (auto tex = spr->getTexture()) {
                    auto copy = CCSprite::createWithTexture(tex);
                    if (copy) {
                        copy->setTextureRect(spr->getTextureRect());
                        copy->setAnchorPoint({ 0.f, 0.f });
                        auto copySize = copy->getContentSize();
                        if (copySize.width > 0.f && copySize.height > 0.f) {
                            copy->setScaleX(size.width / copySize.width);
                            copy->setScaleY(size.height / copySize.height);
                        }
                        stencil = copy;
                    }
                }
            }
        }
        if (!stencil) {
            auto rect = CCLayerColor::create({ 255, 255, 255, 255 }, size.width, size.height);
            stencil = rect;
        }
        if (!stencil) return true;
        // A CCSprite has a default anchor point of (0.5, 0.5); without this the mask
        // would sit half a button down and to the left.
        stencil->setAnchorPoint({ 0.f, 0.f });
        stencil->setPosition({ 0.f, 0.f });

        auto clip = CCClippingNode::create(stencil);
        if (!clip) return true;
        clip->setAlphaThreshold(0.25f);
        clip->setContentSize(size);
        clip->setAnchorPoint({ 0.f, 0.f });
        clip->setPosition({ 0.f, 0.f });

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
        clip->addChild(band, 0, SHEEN_BAND_TAG);

        // The overlay is a child of the button (not of its picture), so it stays in place even
        // when the game swaps or hides the normal sprite.
        this->addChild(clip, 100, SHEEN_CLIP_TAG);
        syncClipToPicture(this, clip);

        // This is an action (not a scheduler timer), so it is tied to the button's lifetime.
        // It runs on the clip node, not on the button, so the button's own stopAllActions()
        // on press does not stop it.
        if (auto ticker = GlassTicker::create()) {
            clip->runAction(ticker);
        }

        static bool logged = false;
        if (!logged) {
            logged = true;
            log::info("GlassHover: sheen attached to the first button ({}x{})", size.width, size.height);
        }
        return true;
    }
};
