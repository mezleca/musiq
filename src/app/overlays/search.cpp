#include "search.hpp"

#include <utility>

SearchOverlay::SearchOverlay(std::string query, ThumbnailCache& thumbnails, CatalogActions actions)
    : CatalogResultsWidget(thumbnails, std::move(actions), query), m_query(std::move(query)) {}
