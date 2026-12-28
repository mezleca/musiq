#pragma once

#include <arbor/style/color.hpp>
#include <arbor/style/styled-node.hpp>

class ItemActionProgress final : public ui::StyledNode {
public:
    ItemActionProgress();
    void set_progress(float progress);

protected:
    void apply_theme_defaults(const ui::Theme& theme) override;
    bool paint() override;

private:
    float m_progress = 0.0f;
    ui::Color m_track;
    ui::Color m_fill;
};
