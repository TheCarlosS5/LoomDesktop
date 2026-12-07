#pragma once

#include <d2d1_3.h>
#include <yoga/Yoga.h>
#include <utility>

namespace loom::m3e {

/// Lightweight RAII wrapper around Meta's Yoga Flexbox YGNodeRef.
class YogaNode {
public:
    YogaNode() : node_(YGNodeNew()) {}
    ~YogaNode() {
        if (node_) {
            YGNodeFree(node_);
        }
    }

    YogaNode(const YogaNode&) = delete;
    YogaNode& operator=(const YogaNode&) = delete;

    YogaNode(YogaNode&& other) noexcept : node_(std::exchange(other.node_, nullptr)) {}
    YogaNode& operator=(YogaNode&& other) noexcept {
        if (this != &other) {
            if (node_) YGNodeFree(node_);
            node_ = std::exchange(other.node_, nullptr);
        }
        return *this;
    }

    [[nodiscard]] YGNodeRef Raw() const noexcept { return node_; }

    YogaNode& Width(float px) { YGNodeStyleSetWidth(node_, px); return *this; }
    YogaNode& Height(float px) { YGNodeStyleSetHeight(node_, px); return *this; }
    YogaNode& WidthPercent(float pct) { YGNodeStyleSetWidthPercent(node_, pct); return *this; }
    YogaNode& HeightPercent(float pct) { YGNodeStyleSetHeightPercent(node_, pct); return *this; }
    YogaNode& MinWidth(float px) { YGNodeStyleSetMinWidth(node_, px); return *this; }

    YogaNode& Padding(YGEdge edge, float px) { YGNodeStyleSetPadding(node_, edge, px); return *this; }
    YogaNode& Margin(YGEdge edge, float px) { YGNodeStyleSetMargin(node_, edge, px); return *this; }
    YogaNode& Gap(YGGutter gutter, float px) { YGNodeStyleSetGap(node_, gutter, px); return *this; }

    YogaNode& FlexDirection(YGFlexDirection dir) { YGNodeStyleSetFlexDirection(node_, dir); return *this; }
    YogaNode& Justify(YGJustify j) { YGNodeStyleSetJustifyContent(node_, j); return *this; }
    YogaNode& AlignItems(YGAlign a) { YGNodeStyleSetAlignItems(node_, a); return *this; }
    YogaNode& FlexGrow(float g) { YGNodeStyleSetFlexGrow(node_, g); return *this; }

    void ClearChildren() { YGNodeRemoveAllChildren(node_); }

    void AddChild(YogaNode& child) {
        YGNodeInsertChild(node_, child.node_, YGNodeGetChildCount(node_));
    }

    void CalculateLayout(float avail_width, float avail_height, YGDirection dir = YGDirectionLTR) {
        YGNodeCalculateLayout(node_, avail_width, avail_height, dir);
    }

    [[nodiscard]] float Left() const noexcept { return YGNodeLayoutGetLeft(node_); }
    [[nodiscard]] float Top() const noexcept { return YGNodeLayoutGetTop(node_); }
    [[nodiscard]] float LayoutWidth() const noexcept { return YGNodeLayoutGetWidth(node_); }
    [[nodiscard]] float LayoutHeight() const noexcept { return YGNodeLayoutGetHeight(node_); }

    [[nodiscard]] D2D1_RECT_F Bounds(float offset_x = 0.0f, float offset_y = 0.0f) const noexcept {
        const float l = offset_x + Left();
        const float t = offset_y + Top();
        return D2D1::RectF(l, t, l + LayoutWidth(), t + LayoutHeight());
    }

private:
    YGNodeRef node_ = nullptr;
};

} // namespace loom::m3e
