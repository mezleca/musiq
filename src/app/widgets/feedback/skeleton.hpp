#pragma once

#include <arbor/tree/node.hpp>

template <class Base>
class skeletonNode : public Base {
protected:
    using Base::Base;

    void show_skeleton(ui::Node& content, bool shown) {
        if (shown && !m_skeleton) {
            m_skeleton = &build_skeleton();
            m_skeleton->set_enabled(false);
        }

        content.set_visible(!shown);
        if (m_skeleton) m_skeleton->set_visible(shown);
    }

    virtual ui::Node& build_skeleton() = 0;

private:
    ui::Node* m_skeleton = nullptr;
};
