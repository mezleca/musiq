# v0.13.0
- **Playlist**: 
    - rework skeleton system (no unecessary re-builds, looks better)
    - added "Refresh" button to recommended tracks section
- **Track:** 
    - added "Add to playlist" action to recommended track card
    - added "Download track" action
- **PlayerBar:** 
    - shrink it
    - removed floating queue button and placed it next to volume
- **Window:** set min size to 640x480
- **UI:** updated arbor to fix unecessary re-drawns on offscreen nodes and file dialog stuff

# v0.12.3
- **Build:** use latest container for arch-linux

# v0.12.2
- **ContextMenu:**
	- fixed context menu closing too early
	- fixed some context menu items not updating on hover

# v0.12.1
- **Search:** 
    - added search filters
    - added cover gradient
- **Profile:** 
    - use correct avatar for users and artists
    - show channel tabs for sections without a browse link
- **Home:** added cover gradient
- **Track:** added "copy url" action
- **Overlay:** fixed home and search overlay flicks on load

# v0.12.0
- **Playlist:** 
	- use link widget for author
	- update card playing status on other places (home, profile, etc...)
- **Track:** 
    - fix track only being selected at queue's origin
    - fix album track sometimes being linked to music videos
    - preload next track
- **Navigation:** 
    - now the search box query will persist across pages (before, it would store query, params per page...)
    - fixed some issues with the recommendation box
- **Search:** dont show pending recommendations after search
- **Profile:** fix parser error on unrecognized thumbnail renderer

# v0.11.0
- **Sidebar:**
    - match page background and show right border
    - hide resize grip if sidebar is not focused
    - added "Create" and "Refresh" options to the playlists section context menu
- **TrackList:**
    - added like/favorite
- **Packaging:** use consistent package format across all packagers (windows, linux) 
- **UI:** use accent color for more elements, more fixes towards focus and active style stat.
- **Settings:** added accent color to appearance section

# v0.10.0
- **Navigation:**
    - reworked profile widget (icon only)
    - fixed being able to click behind the navigation bar
    - fixed being able to hover behind the channel selector
    - fixed profile not closing properly after being opened
- **Playlist:**
    - improve feedback from creating and removing a playlist
    - reworked the whole control section
    - show correct playlist description
    - fixed some albums not loading the cover properly
- **PlayerBarOverlay:**
    - allow user interaction with "random" and "repeat" without a loaded track
    - support opening artist, albums and singles from the current track
- **Overlay:** added overlay for artist and profile
- **Search Suggestion:** fixed parser error on empty responses
- **Session:** preserve the current session when switching channels fails
- **Sidebar:** set width bounds to 10% min - 50% max
- **TrackList:** improve feedback from removing a track
- **Track:** open artist profiles from track links and albums from the context menu
- **Playback:** retire rejected anonymous visitor IDs and retry direct audio once before falling back to yt-dlp

# v0.9.0
- PlaylistOverlay: ensure virtual list size follows track count instead of updating at the end of the scroll
- Playlist: added "Save to Library" option (context menu)
- TrackList: show track duration
- Playback: added "random selection mode" (True random, Never repeat)
- Catalog: give artists, profiles its own widget
- UI: update arbor to the latest commit

# v0.8.1
- UI: update Arbor and reduce redraws while idle
- Artwork: reduce thumbnail memory usage and reuse connections between downloads

# v0.8.0
- Playback: fixed dlp fallback not working due to invalid headers
- HomeOverlay: improved page startup (up to 2x faster)
- PlaylistOverlay: improved page startup (a bit faster)
- PlaylistOverlay: fixed unecessary reload while removing a track
- PlaylistOverlay: more design adjustments (also fixes recommended being too glued to the player bar) 
- Playlist: filter out liked music and not owned playlist from "add to playlist" menu and other actions
- Playlist: fix mixes not loading due to incorrect parse
- Sidebar: update the playlist cover properly on new tracks
- ContextMenu: wait 2 seconds before closing context menu (previously was 1) 
- ContextMenu: improve "add to playlist" item feedback

# v0.7.1
- Sidebar: fixed newly created playlist not appearing
- PlaylistRemoval: use a simple confirmation instead of re-using the edit one

# v0.7.0
- Queue: rework queue creation on playlist (first track should load a bit faster and queue will hold all of the songs instead of limiting itself to 100)
- QueueModal: updated "load more" button
- Playlist: allow removing and editing cover from created playlist
- PlaylistOverlay: added placeholder icon for creation modal's cover
- PlaylistOverlay: added recommended songs section
- PlaylistOverlay: copy playlist cover to the edit modal
- PlaylistOverlay: fixed newly created playlist failing to load properly
- PlaylistOverlay: fixed stretched playlist cover
- SearchBox: fixed input losing focus while active
- SearchBox: only show search suggestions if input is focused
- SearchOverlay: remove unecessary spacing between tracks
- SearchOverlay: organize playlists using wrap containers
- SettingsOverlay: update interface scale on mouse down instead of debounce
- UI: added menu triggers (context menu) to all available widgets

# v0.6.1
- Tests: Use a local python http server to test endpoint parsing, etc 
- Core(ThreadPool): Separate workers by priority
- Core: Simplified a bunch of fetch tasks by removing uncessary logic and using basic state machines
- UI: Updated framework to the latest commit
- UI: Removed a bunch of unecessary tooltips
- UI(Playlist): Whole overlay revamp
- UI(Playlist): Fixed tracks sometimes not loading properly on scroll

# v0.6.0
- UI: Updated framework to the latest commit
- UI(Catalog): Removed unecessary padding that was causing early clipping
- UI(Playback): Updated "Repeat" and "Shuffle / Random" icons
- UI(Playlist / Sidebar): Create and modify playlist button
- UI(Track, Cover): Use skeleton while loading
- UI(Settings) + Playback: Added Loop mode (Off, Once, Track, Playlist)
- Core(Linux): Added Media Session (mpris)
- Core: Execute tasks using TaskQueue system
- Core: Added "MUSIQ_ENABLE_DEBUGGER" env var

# v0.5.0
- UI(Settings): Added interface scale option
- UI: updated framework to the latest commit

# v0.4.1
- Core(Fonts): Fix high memory usage

# v0.4.0
- UI(Sidebar): Make it resizable
- UI(Sidebar): Added Saved playlists section
- UI(Catalog): Fixed Widgets dissapearing on resize
- UI(Settings): Added "Main Font" and "Fallback Font" selectors
- UI(TrackList): Fix track only showing selected at playlist or queue lists 
- Core(Windows): Hide console window

# v0.3.0
- MPV: Enable "cache" and "cache-pause"
- Queue: Removed "AutoPlay" (recommended songs are now loaded via the "load more" button)
- Http: Reuse connection per thread (everything should load a bit faster)
- Session: Cache and restore last session data (should start a bit faster)
- Playback: Fixed song switch on network errors
- UI: Fixed broken font on some languages (Manrope -> Inter with fallback to NotoSans)
- UI(HomeOverlay): Load more sections on scroll
- UI(PlaylistOverlay): Use "play" / "pause" icons instead of text
- UI(ChannelPicker): Fixed invisible border

# v0.2.0
- Inno(Windows), Portable(Windows) and tarball(arch linux) packaging
- MIT -> GPL-3.0 license
- Implemented Random & Repeat
- Show selected track on playlist and queue list
- Fix cursor flicking on disabled items
- Fix recommended songs removing queue origin 
- Disable UI debugger on release builds

# v0.1.1
- Fix appimage packaging

# v0.1.0
## Initial release

- Home, Search and playlist browsing
- queue and radio playback through libmpv
- Login using the system webview
- Linux AppImage packaging
