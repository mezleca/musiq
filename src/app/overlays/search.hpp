#pragma once

#include "catalog-results.hpp"

#include <string>

class SearchOverlay final : public CatalogResultsWidget {
public:
    SearchOverlay(std::string query, ThumbnailCache& thumbnails, CatalogActions actions);
    const std::string& query() const {
        return m_query;
    }

private:
    std::string m_query;
};
