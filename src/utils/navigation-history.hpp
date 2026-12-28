#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

template <typename Page>
class NavigationHistory {
public:
    // discard pages before destroying them
    void visit(Page& page) {
        if (m_pages.empty()) {
            m_pages.push_back(&page);
            return;
        }

        if (&page == current()) {
            return;
        }

        m_pages.erase(m_pages.begin() + static_cast<std::ptrdiff_t>(m_position + 1), m_pages.end());
        m_pages.push_back(&page);
        ++m_position;
    }

    void discard(Page& page) {
        if (m_pages.empty()) {
            return;
        }

        // count surviving visits up to the cursor before erasing every visit to the discarded page
        const auto end = m_pages.begin() + static_cast<std::ptrdiff_t>(m_position + 1);
        const auto kept = std::count_if(m_pages.begin(), end, [&page](const auto* entry) { return entry != &page; });

        std::erase(m_pages, &page);
        m_position = kept > 0 ? static_cast<std::size_t>(kept - 1) : 0;
    }

    bool back() {
        if (!can_back()) return false;
        --m_position;
        return true;
    }

    bool forward() {
        if (!can_forward()) return false;
        ++m_position;
        return true;
    }

    Page* current() const {
        return m_pages.empty() ? nullptr : m_pages[m_position];
    }

    bool can_back() const {
        return m_position > 0;
    }

    bool can_forward() const {
        return m_position + 1 < m_pages.size();
    }

private:
    std::vector<Page*> m_pages;
    std::size_t m_position = 0;
};
