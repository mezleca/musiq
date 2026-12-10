#pragma once

#include "catalog-results.hpp"

class CatalogShelves {
public:
    enum class Layout {
        Grid,
        List
    };

    CatalogShelves(ui::Container& rows, ThumbnailCache& thumbnails, const CatalogActions& actions);
    void append(const std::shared_ptr<const MusicPage>& page, std::size_t index, Layout layout);

private:
    void grid_tracks(ui::Container&, const std::shared_ptr<const MusicPage>&, std::size_t, std::size_t, std::size_t);

    ui::Container& m_rows;
    ThumbnailCache& m_thumbnails;
    const CatalogActions& m_actions;
};
