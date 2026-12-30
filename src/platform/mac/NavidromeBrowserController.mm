#import "NavidromeBrowserController+Private.h"
#import "MacI18n.h"
#import "MacSubsonicBrowserClient.h"
#import <objc/runtime.h>
#include "../../core/SubsonicTypes.h"
#include "../../core/NavidromeBrowserModel.h"
#include "../../core/NavidromeBrowserEnqueue.h"
#include "../../core/NavidromeAudioMuse.h"
#include "../../core/NavidromeLastFm.h"
#include "../../core/NavidromeOfflineCache.h"
#include "../../core/NavidromeDebugLog.h"
#include "../../core/NavidromeSettings.h"
#include "../../core/NavidromeLibraryPlatform.h"
#include <SDK/playlist.h>
#include <SDK/metadb.h>
#include <SDK/playable_location.h>
#include <SDK/playback_control.h>

navidrome::IBrowserClient& NBCBrowserClient() {
    static std::unique_ptr<navidrome::IBrowserClient> inst = navidrome::makeMacBrowserClient();
    return *inst;
}

@interface NavidromeTrackDragProvider : NSObject <NSPasteboardItemDataProvider>
@property (nonatomic, copy) NSArray<NavidromeNode *> *nodes;
@property (nonatomic, weak) NavidromeBrowserController *browser;
@end

@implementation NavidromeTrackDragProvider {
    NSArray<NavidromeNode *> *_songs;
}

- (NSArray<NavidromeNode *> *)resolvedSongs {
    if (_songs) return _songs;
    NSError *err = nil;
    _songs = [self.browser collectSelectionSongs:self.nodes error:&err] ?: @[];
    if (err) NAVIDROME_WARN("UI", "drag: " + NBCStr(err.localizedDescription));
    NAVIDROME_LOG("UI", "drag: " + std::to_string(self.nodes.count) + " node(s) -> " +
                            std::to_string(_songs.count) + " track(s)");
    return _songs;
}

- (void)pasteboard:(NSPasteboard *)pasteboard item:(NSPasteboardItem *)item provideDataForType:(NSPasteboardType)type {
    std::vector<navidrome::BrowserNodePtr> core;
    for (NavidromeNode *n in [self resolvedSongs])
        core.push_back(std::make_shared<navidrome::BrowserNode>([n coreNode]));
    if ([type isEqualToString:NSPasteboardTypeURL]) {
        if (core.size() != 1) return;
        const std::string uri = navidrome::buildTrackURI(navidrome::trackURIFromNode(*core.front()));
        [item setString:@(uri.c_str()) forType:NSPasteboardTypeURL];
        return;
    }
    [item setString:@(navidrome::trackDragLines(core).c_str()) forType:type];
}
@end

@implementation NavidromeNode

+ (instancetype)loadingNode {
    NavidromeNode *n = [NavidromeNode new];
    n.type        = NavidromeNodeTypeLoading;
    n.displayName = NDTr("Loading…");
    n.children    = [NSMutableArray array];
    n.childrenLoaded = YES;
    return n;
}

+ (instancetype)errorNodeWithMessage:(NSString *)msg {
    NavidromeNode *n = [NavidromeNode new];
    n.type        = NavidromeNodeTypeError;
    n.displayName = msg;
    n.children    = [NSMutableArray array];
    n.childrenLoaded = YES;
    return n;
}

- (BOOL)isLeaf { return self.type == NavidromeNodeTypeSong ||
                        self.type == NavidromeNodeTypeRadioStation ||
                        self.type == NavidromeNodeTypeLoading ||
                        self.type == NavidromeNodeTypeError ||
                        [self isAllSongs]; }

- (BOOL)isAllSongs { return self.type == NavidromeNodeTypeCategory &&
                            self.categoryKind == NavidromeCategoryAllSongs; }

+ (instancetype)wrapCoreNode:(const navidrome::BrowserNode &)c {
    NavidromeNode *n = [NavidromeNode new];
    n.type        = (NavidromeNodeType)(int)c.type;
    n.categoryKind = (NavidromeCategoryKind)(int)c.category;
    n.nodeId      = c.id.empty()         ? nil : @(c.id.c_str());
    n.displayName = @(c.displayName.c_str());
    n.subtitle    = c.subtitle.empty()   ? nil : @(c.subtitle.c_str());
    n.albumName   = c.album.empty()      ? nil : @(c.album.c_str());
    n.albumId     = c.albumId.empty()    ? nil : @(c.albumId.c_str());
    n.libraryId   = c.libraryId.empty()  ? nil : @(c.libraryId.c_str());
    n.coverArtId  = c.coverArtId.empty() ? nil : @(c.coverArtId.c_str());
    n.suffix      = c.suffix.empty()     ? nil : @(c.suffix.c_str());
    n.trackNumber = c.track;
    n.year        = c.year;
    n.duration    = c.duration;
    n.starred     = c.starred;
    n.rating      = c.rating;
    n.bookmarkPositionMs = c.bookmarkPositionMs;
    n.infoText    = c.infoText.empty()   ? nil : @(c.infoText.c_str());
    n.tags        = c.tags;
    n.childrenLoaded = c.childrenLoaded;
    n.children    = [NSMutableArray arrayWithCapacity:c.children.size()];
    if (c.childrenLoaded)
        for (const auto &child : c.children)
            if (child) [n.children addObject:[NavidromeNode wrapCoreNode:*child]];
    return n;
}

- (navidrome::BrowserNode)coreNode {
    navidrome::BrowserNode c;
    c.type       = (navidrome::BrowserNode::Type)(int)self.type;
    c.category   = (navidrome::BrowserNode::CategoryKind)(int)self.categoryKind;
    c.id         = NBCStr(self.nodeId);
    c.displayName = NBCStr(self.displayName);
    c.subtitle   = NBCStr(self.subtitle);
    c.album      = NBCStr(self.albumName);
    c.albumId    = NBCStr(self.albumId);
    c.libraryId  = NBCStr(self.libraryId);
    c.coverArtId = NBCStr(self.coverArtId);
    c.suffix     = NBCStr(self.suffix);
    c.track      = (int)self.trackNumber;
    c.year       = (int)self.year;
    c.duration   = self.duration;
    c.starred    = self.starred ? true : false;
    c.rating     = (int)self.rating;
    c.bookmarkPositionMs = self.bookmarkPositionMs;
    c.infoText   = NBCStr(self.infoText);
    c.tags       = self.tags;
    c.childrenLoaded = self.childrenLoaded ? true : false;
    return c;
}

@end

static NSMutableArray<NavidromeNode *> *
NBCWrapList(const std::vector<navidrome::BrowserNodePtr> &nodes) {
    NSMutableArray<NavidromeNode *> *out = [NSMutableArray arrayWithCapacity:nodes.size()];
    for (const auto &p : nodes)
        if (p) [out addObject:[NavidromeNode wrapCoreNode:*p]];
    return out;
}

@interface NavidromeCommitOutlineView : NSOutlineView
@property (nonatomic, copy) void (^onCommit)(void);
@property (nonatomic, copy) void (^onAdd)(void);
@property (nonatomic, copy) void (^onRefresh)(void);
@property (nonatomic, copy) void (^onFind)(void);
@end

@implementation NavidromeCommitOutlineView
- (void)keyDown:(NSEvent *)event {
    NSString *chars = event.charactersIgnoringModifiers;
    unichar c = chars.length ? [chars characterAtIndex:0] : 0;
    const BOOL shift = (event.modifierFlags & NSEventModifierFlagShift) != 0;
    if ((c == NSCarriageReturnCharacter || c == NSEnterCharacter) && shift && self.onAdd) {
        self.onAdd();
        return;
    }
    if ((c == NSCarriageReturnCharacter || c == NSEnterCharacter) && self.onCommit) {
        self.onCommit();
        return;
    }
    [super keyDown:event];
}

- (BOOL)performKeyEquivalent:(NSEvent *)event {
    const NSEventModifierFlags mods = event.modifierFlags & NSEventModifierFlagDeviceIndependentFlagsMask;
    if (self.window.firstResponder == self && mods == NSEventModifierFlagCommand) {
        NSString *chars = event.charactersIgnoringModifiers.lowercaseString;
        if ([chars isEqualToString:@"r"] && self.onRefresh) { self.onRefresh(); return YES; }
        if ([chars isEqualToString:@"f"] && self.onFind) { self.onFind(); return YES; }
    }
    return [super performKeyEquivalent:event];
}

- (NSMenu *)menuForEvent:(NSEvent *)event {
    NSPoint pt = [self convertPoint:event.locationInWindow fromView:nil];
    NSInteger row = [self rowAtPoint:pt];
    if (row < 0) return nil;
    if (![self.selectedRowIndexes containsIndex:(NSUInteger)row])
        [self selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)row]
          byExtendingSelection:NO];
    return [super menuForEvent:event];
}
@end

NSNotificationName const NavidromeBrowserSectionsDidChangeNotification =
    @"NavidromeBrowserSectionsDidChangeNotification";

@implementation NavidromeBrowserController

- (instancetype)init {
    self = [super initWithNibName:nil bundle:nil];
    if (self) {
        _rootNodes     = [NSMutableArray array];
        _filteredNodes = [NSMutableArray array];
        [NSNotificationCenter.defaultCenter addObserver:self
                                               selector:@selector(browserSectionsChanged:)
                                                   name:NavidromeBrowserSectionsDidChangeNotification
                                                 object:nil];
    }
    return self;
}

- (void)dealloc {
    [NSNotificationCenter.defaultCenter removeObserver:self];
}

- (void)browserSectionsChanged:(NSNotification *)note {
    if (!self.isViewLoaded) return;
    NAVIDROME_LOG("UI", "browser sections changed, reloading tree");
    [self refresh:nil];
}

- (void)loadView {
    NSView *content = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 520, 600)];
    content.wantsLayer = YES;
    self.view = content;
    [self buildUI];
    [self loadArtists];
}

- (void)buildUI {
    NSView *content = self.view;

    _searchField = [NSSearchField new];
    _searchField.translatesAutoresizingMaskIntoConstraints = NO;
    _searchField.placeholderString = NDTr("Search artists, albums, songs…");
    _searchField.target = self;
    _searchField.action = @selector(searchChanged:);
    _searchField.delegate = self;
    [content addSubview:_searchField];

    _spinner = [[NSProgressIndicator alloc] init];
    _spinner.translatesAutoresizingMaskIntoConstraints = NO;
    _spinner.style = NSProgressIndicatorStyleSpinning;
    _spinner.controlSize = NSControlSizeSmall;
    [_spinner setDisplayedWhenStopped:NO];
    [content addSubview:_spinner];

    NavidromeCommitOutlineView *outline = [[NavidromeCommitOutlineView alloc] init];
    __weak typeof(self) weakSelf = self;
    outline.onCommit = ^{ [weakSelf commitSelectionFromKeyboard]; };
    outline.onAdd = ^{
        NavidromeBrowserController *strongSelf = weakSelf;
        if (strongSelf) [strongSelf addNodesToPlaylist:[strongSelf selectedNodes] play:NO];
    };
    outline.onRefresh = ^{
        NAVIDROME_LOG("UI", "key: Cmd+R refresh");
        [weakSelf refresh:nil];
    };
    outline.onFind = ^{
        NavidromeBrowserController *strongSelf = weakSelf;
        if (strongSelf) [strongSelf.view.window makeFirstResponder:strongSelf.searchField];
    };
    _outlineView = outline;
    _outlineView.dataSource = self;
    _outlineView.delegate   = self;
    _outlineView.usesAlternatingRowBackgroundColors = YES;
    _outlineView.rowHeight = 20.0;
    _outlineView.allowsMultipleSelection = YES;
    _outlineView.autoresizesOutlineColumn = NO;
    _outlineView.target = self;
    _outlineView.doubleAction = @selector(doubleClicked:);
    [_outlineView setDraggingSourceOperationMask:NSDragOperationCopy forLocal:NO];

    NSMenu *rowMenu = [[NSMenu alloc] init];
    NSMenuItem *playItem = [rowMenu addItemWithTitle:NDTr("Play Now")
                                              action:@selector(playNow:)
                                       keyEquivalent:@"\r"];
    playItem.keyEquivalentModifierMask = 0;
    playItem.target = self;
    NSMenuItem *addItem = [rowMenu addItemWithTitle:NDTr("Add to Playlist")
                                             action:@selector(addToPlaylist:)
                                      keyEquivalent:@"\r"];
    addItem.keyEquivalentModifierMask = NSEventModifierFlagShift;
    addItem.target = self;
    NSMenuItem *similarItem = [rowMenu addItemWithTitle:NDTr("Instant Mix")
                                                 action:@selector(playSimilarSelection:)
                                          keyEquivalent:@""];
    similarItem.target = self;
    _alchemyItem = [rowMenu addItemWithTitle:NDTr("Song Alchemy (AudioMuse-AI)")
                                      action:@selector(alchemySelection:)
                               keyEquivalent:@""];
    _alchemyItem.target = self;
    _smartFadeItem = [rowMenu addItemWithTitle:NDTr("Smart Fade (AudioMuse-AI)")
                                        action:@selector(smartFadeSelection:)
                                 keyEquivalent:@""];
    _smartFadeItem.target = self;
    rowMenu.delegate = self;
    NSMenuItem *artistInfoItem = [rowMenu addItemWithTitle:NDTr("Artist Info")
                                                     action:@selector(showArtistInfo:)
                                              keyEquivalent:@""];
    artistInfoItem.target = self;
    NSMenuItem *albumInfoItem = [rowMenu addItemWithTitle:NDTr("Album Info")
                                                    action:@selector(showAlbumInfo:)
                                             keyEquivalent:@""];
    albumInfoItem.target = self;

    [rowMenu addItem:[NSMenuItem separatorItem]];
    NSMenuItem *starItem = [rowMenu addItemWithTitle:NDTr("Star")
                                              action:@selector(starSelection:)
                                       keyEquivalent:@""];
    starItem.target = self;
    NSMenuItem *unstarItem = [rowMenu addItemWithTitle:NDTr("Unstar")
                                                action:@selector(unstarSelection:)
                                         keyEquivalent:@""];
    unstarItem.target = self;
    NSMenuItem *removeBookmarkItem = [rowMenu addItemWithTitle:NDTr("Remove Bookmark")
                                                        action:@selector(removeBookmarkSelection:)
                                                 keyEquivalent:@""];
    removeBookmarkItem.target = self;

    NSMenuItem *ratingItem = [rowMenu addItemWithTitle:NDTr("Rating")
                                                action:nil
                                         keyEquivalent:@""];
    NSMenu *ratingMenu = [[NSMenu alloc] init];
    for (NSInteger stars = 0; stars <= 5; stars++) {
        NSString *title = stars == 0 ? NDTr("None")
                        : [@"" stringByPaddingToLength:(NSUInteger)stars * 1
                                            withString:@"★" startingAtIndex:0];
        NSMenuItem *it = [ratingMenu addItemWithTitle:title
                                               action:@selector(setRatingFromMenu:)
                                        keyEquivalent:@""];
        it.target = self;
        it.tag    = stars;
    }
    [rowMenu setSubmenu:ratingMenu forItem:ratingItem];

    [rowMenu addItem:[NSMenuItem separatorItem]];
    NSMenuItem *addToPlaylistItem = [rowMenu addItemWithTitle:NDTr("Add to Navidrome Playlist")
                                                       action:nil
                                                keyEquivalent:@""];
    _playlistsMenu = [[NSMenu alloc] init];
    _playlistsMenu.delegate = self;
    [rowMenu setSubmenu:_playlistsMenu forItem:addToPlaylistItem];

    NSMenuItem *removeItem = [rowMenu addItemWithTitle:NDTr("Remove from Playlist")
                                                action:@selector(removeFromPlaylist:)
                                         keyEquivalent:@""];
    removeItem.target = self;
    NSMenuItem *renameItem = [rowMenu addItemWithTitle:NDTr("Rename Playlist…")
                                                action:@selector(renamePlaylist:)
                                         keyEquivalent:@""];
    renameItem.target = self;
    NSMenuItem *deleteItem = [rowMenu addItemWithTitle:NDTr("Delete Playlist…")
                                                action:@selector(deletePlaylist:)
                                         keyEquivalent:@""];
    deleteItem.target = self;

    [rowMenu addItem:[NSMenuItem separatorItem]];
    NSMenuItem *newRadioItem = [rowMenu addItemWithTitle:NDTr("New Radio Station…")
                                                  action:@selector(newRadioStation:)
                                           keyEquivalent:@""];
    newRadioItem.target = self;
    NSMenuItem *editRadioItem = [rowMenu addItemWithTitle:NDTr("Edit Radio Station…")
                                                   action:@selector(editRadioStation:)
                                            keyEquivalent:@""];
    editRadioItem.target = self;
    NSMenuItem *deleteRadioItem = [rowMenu addItemWithTitle:NDTr("Delete Radio Station…")
                                                     action:@selector(deleteRadioStation:)
                                              keyEquivalent:@""];
    deleteRadioItem.target = self;

    [rowMenu addItem:[NSMenuItem separatorItem]];
    NSMenuItem *subscribePodcastItem = [rowMenu addItemWithTitle:NDTr("Subscribe to Podcast…")
                                                           action:@selector(subscribePodcast:)
                                                    keyEquivalent:@""];
    subscribePodcastItem.target = self;
    NSMenuItem *unsubscribePodcastItem = [rowMenu addItemWithTitle:NDTr("Unsubscribe from Podcast…")
                                                             action:@selector(unsubscribePodcast:)
                                                      keyEquivalent:@""];
    unsubscribePodcastItem.target = self;

    [rowMenu addItem:[NSMenuItem separatorItem]];
    NSMenuItem *uploadItem = [rowMenu addItemWithTitle:NDTr("Send Active Playlist to Navidrome")
                                                action:@selector(sendActivePlaylist:)
                                         keyEquivalent:@""];
    uploadItem.target = self;

    NSMenuItem *randomMixItem = [rowMenu addItemWithTitle:NDTr("Random Mix")
                                                    action:@selector(playRandomMix:)
                                             keyEquivalent:@""];
    randomMixItem.target = self;

    NSMenuItem *downloadItem = [rowMenu addItemWithTitle:NDTr("Download Original Files…")
                                                  action:@selector(downloadSelection:)
                                           keyEquivalent:@""];
    downloadItem.target = self;

    NSMenuItem *offlineItem = [rowMenu addItemWithTitle:NDTr("Make Available Offline")
                                                 action:@selector(makeSelectionAvailableOffline:)
                                          keyEquivalent:@""];
    offlineItem.target = self;

    NSMenuItem *removeOfflineItem = [rowMenu addItemWithTitle:NDTr("Remove Offline Copy")
                                                       action:@selector(removeSelectionOfflineCopies:)
                                                keyEquivalent:@""];
    removeOfflineItem.target = self;

    _outlineView.menu = rowMenu;

    NSTableColumn *nameCol = [[NSTableColumn alloc] initWithIdentifier:@"name"];
    nameCol.title = NDTr("Name");
    nameCol.minWidth = 160;
    nameCol.width = 280;
    [_outlineView addTableColumn:nameCol];
    _outlineView.outlineTableColumn = nameCol;

    NSTableColumn *subCol = [[NSTableColumn alloc] initWithIdentifier:@"sub"];
    subCol.title = NDTr("Artist / Album");
    subCol.minWidth = 80;
    subCol.width = 160;
    [_outlineView addTableColumn:subCol];

    NSTableColumn *durCol = [[NSTableColumn alloc] initWithIdentifier:@"dur"];
    durCol.title = NDTr("Duration");
    durCol.minWidth = 50;
    durCol.width = 60;
    [_outlineView addTableColumn:durCol];

    NSScrollView *scrollView = [[NSScrollView alloc] init];
    scrollView.translatesAutoresizingMaskIntoConstraints = NO;
    scrollView.documentView = _outlineView;
    scrollView.hasVerticalScroller = YES;
    scrollView.hasHorizontalScroller = NO;
    scrollView.borderType = NSBezelBorder;
    [content addSubview:scrollView];

    _statusLabel = [NSTextField labelWithString:@""];
    _statusLabel.translatesAutoresizingMaskIntoConstraints = NO;
    _statusLabel.textColor = [NSColor secondaryLabelColor];
    _statusLabel.font = [NSFont systemFontOfSize:11];
    [content addSubview:_statusLabel];

    NSButton *addBtn = [NSButton buttonWithTitle:NDTr("Add to Playlist")
                                          target:self
                                          action:@selector(addToPlaylist:)];
    addBtn.translatesAutoresizingMaskIntoConstraints = NO;

    NSButton *playBtn = [NSButton buttonWithTitle:NDTr("Play Now")
                                           target:self
                                           action:@selector(playNow:)];
    playBtn.translatesAutoresizingMaskIntoConstraints = NO;

    NSButton *refreshBtn = [NSButton buttonWithTitle:NDTr("Refresh")
                                              target:self
                                              action:@selector(refresh:)];
    refreshBtn.translatesAutoresizingMaskIntoConstraints = NO;

    [content addSubview:addBtn];
    [content addSubview:playBtn];
    [content addSubview:refreshBtn];

    CGFloat pad = 10;
    [NSLayoutConstraint activateConstraints:@[
        [_searchField.topAnchor constraintEqualToAnchor:content.topAnchor constant:pad],
        [_searchField.leadingAnchor constraintEqualToAnchor:content.leadingAnchor constant:pad],
        [_searchField.trailingAnchor constraintEqualToAnchor:_spinner.leadingAnchor constant:-pad],

        [_spinner.centerYAnchor constraintEqualToAnchor:_searchField.centerYAnchor],
        [_spinner.trailingAnchor constraintEqualToAnchor:content.trailingAnchor constant:-pad],

        [scrollView.topAnchor constraintEqualToAnchor:_searchField.bottomAnchor constant:pad],
        [scrollView.leadingAnchor constraintEqualToAnchor:content.leadingAnchor constant:pad],
        [scrollView.trailingAnchor constraintEqualToAnchor:content.trailingAnchor constant:-pad],
        [scrollView.bottomAnchor constraintEqualToAnchor:addBtn.topAnchor constant:-pad],

        [addBtn.bottomAnchor constraintEqualToAnchor:content.bottomAnchor constant:-pad],
        [addBtn.trailingAnchor constraintEqualToAnchor:content.trailingAnchor constant:-pad],

        [playBtn.bottomAnchor constraintEqualToAnchor:content.bottomAnchor constant:-pad],
        [playBtn.trailingAnchor constraintEqualToAnchor:addBtn.leadingAnchor constant:-pad],

        [refreshBtn.bottomAnchor constraintEqualToAnchor:content.bottomAnchor constant:-pad],
        [refreshBtn.leadingAnchor constraintEqualToAnchor:content.leadingAnchor constant:pad],

        [_statusLabel.centerYAnchor constraintEqualToAnchor:addBtn.centerYAnchor],
        [_statusLabel.leadingAnchor constraintEqualToAnchor:refreshBtn.trailingAnchor constant:pad],
        [_statusLabel.trailingAnchor constraintEqualToAnchor:playBtn.leadingAnchor constant:-pad],
    ]];
}

- (NSArray<NavidromeNode *> *)buildCategoryNodes {
    return NBCWrapList(navidrome::buildCategoryNodes());
}

- (void)loadArtists {
    if (![SubsonicClient.sharedClient isConfigured]) {
        _statusLabel.stringValue = NDTr("Not configured — set server in Preferences > Navidrome");
        return;
    }
    [_spinner startAnimation:nil];
    _statusLabel.stringValue = NDTr("Loading artists…");
    [_rootNodes removeAllObjects];
    [_outlineView reloadData];
    [self refreshServerPlaylists];
    [self refreshRadioStations];

    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        std::string err;
        auto coreRoots = navidrome::buildRootNodes(NBCBrowserClient(), err);
        NSMutableArray<NavidromeNode *> *roots = NBCWrapList(coreRoots);
        NSString *summary = @(navidrome::rootLoadSummary(coreRoots).c_str());
        std::string errCopy = err;
        dispatch_async(dispatch_get_main_queue(), ^{
            [self->_spinner stopAnimation:nil];
            if (!errCopy.empty()) {
                self->_reloadNotice = nil;
                self->_statusLabel.stringValue = NDTrf("Error: {0}", { errCopy });
                return;
            }
            self->_treeLoadedAtMs = navidrome::browserNowMs();
            [self->_rootNodes addObjectsFromArray:roots];
            NSString *notice = self->_reloadNotice;
            self->_reloadNotice = nil;
            self->_statusLabel.stringValue = notice ? notice : summary;
            [self->_outlineView reloadData];
            [self startPathRestore];
        });
    });
}

- (NSMutableArray<NavidromeNode *> *)fetchChildrenOf:(NavidromeNode *)node
                                               error:(NSError **)outError {
    std::string err;
    navidrome::BrowserNode core = [node coreNode];
    auto kids = navidrome::fetchChildren(NBCBrowserClient(), core, err);
    navidrome::markOfflineAvailability(kids);
    if (!err.empty()) {
        if (outError)
            *outError = [NSError errorWithDomain:@"Navidrome"
                                            code:-1
                                        userInfo:@{ NSLocalizedDescriptionKey: @(err.c_str()) }];
        return [NSMutableArray array];
    }
    return NBCWrapList(kids);
}

- (void)loadChildrenOfNode:(NavidromeNode *)node inOutlineView:(NSOutlineView *)ov {
    if (node.childrenLoaded || node.isLoading) return;
    node.isLoading = YES;

    [node.children removeAllObjects];
    [node.children addObject:[NavidromeNode loadingNode]];
    [ov reloadItem:node reloadChildren:YES];

    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        NSError *err = nil;
        NSMutableArray<NavidromeNode *> *childNodes = [self fetchChildrenOf:node error:&err];

        dispatch_async(dispatch_get_main_queue(), ^{
            node.isLoading = NO;
            node.childrenLoaded = YES;
            [node.children removeAllObjects];
            if (err) {
                NAVIDROME_WARN("UI", "expand " + NDStd(node.displayName) + " failed: " +
                                         NDStd(err.localizedDescription));
                [node.children addObject:[NavidromeNode errorNodeWithMessage:
                    NDTrf("Error: {0}. Double-click or press Enter to retry.",
                          { NDStd(err.localizedDescription) })]];
            } else {
                [node.children addObjectsFromArray:childNodes];
            }
            [ov reloadItem:node reloadChildren:YES];
            if (self->_restoreWaiting == node) [self continuePathRestoreUnder:node];
        });
    });
}

- (void)searchChanged:(id)sender {
    [_searchDebounceTimer invalidate];
    [self dispatchSearch];
}

- (void)controlTextDidChange:(NSNotification *)note {
    if (note.object != _searchField) return;
    [_searchDebounceTimer invalidate];
    __weak typeof(self) weakSelf = self;
    _searchDebounceTimer = [NSTimer scheduledTimerWithTimeInterval:0.3
                                                             repeats:NO
                                                               block:^(NSTimer *timer) {
        [weakSelf dispatchSearch];
    }];
}

- (void)dispatchSearch {
    _searchDebounceTimer = nil;
    NSString *query = [_searchField stringValue];
    NSUInteger generation = ++_searchGeneration;

    const std::string queryUtf8 = query.UTF8String ?: "";
    if (!navidrome::isSearchQuery(queryUtf8)) {
        const BOOL wasSearching = _isSearching;
        _isSearching = NO;
        [_filteredNodes removeAllObjects];
        [_outlineView reloadData];
        _statusLabel.stringValue = @"";
        if (wasSearching) [self startPathRestore];
        return;
    }

    _isSearching = YES;
    [_spinner startAnimation:nil];
    _statusLabel.stringValue = NDTr("Searching…");

    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        std::string err;
        auto nodes = navidrome::searchNodes(NBCBrowserClient(), queryUtf8, err);
        navidrome::markOfflineAvailability(nodes);
        navidrome::syncBrowserNodesToPlaylists(nodes);
        dispatch_async(dispatch_get_main_queue(), ^{
            if (generation != self->_searchGeneration) return;

            [self->_spinner stopAnimation:nil];
            [self->_filteredNodes removeAllObjects];

            if (!err.empty()) {
                self->_statusLabel.stringValue = NDTrf("Search error: {0}", { err });
                [self->_outlineView reloadData];
                return;
            }

            for (const auto &n : nodes)
                [self->_filteredNodes addObject:[NavidromeNode wrapCoreNode:*n]];

            self->_statusLabel.stringValue = @(navidrome::searchSummary(nodes).c_str());

            [self->_outlineView reloadData];
            for (NavidromeNode *group in self->_filteredNodes)
                [self->_outlineView expandItem:group];
        });
    });
}

- (NSArray<NavidromeNode *> *)selectedNodes {
    NSMutableArray<NavidromeNode *> *nodes = [NSMutableArray array];
    NSIndexSet *selected = [_outlineView selectedRowIndexes];
    [selected enumerateIndexesUsingBlock:^(NSUInteger idx, BOOL *stop) {
        NavidromeNode *node = [_outlineView itemAtRow:idx];
        if (node.type != NavidromeNodeTypeLoading &&
            node.type != NavidromeNodeTypeError) {
            [nodes addObject:node];
        }
    }];
    return nodes;
}

- (void)addNodesToPlaylist:(NSArray<NavidromeNode *> *)nodes play:(BOOL)play {
    [self addNodesToPlaylist:nodes play:play closeWhenDone:NO];
}

- (void)addNodesToPlaylist:(NSArray<NavidromeNode *> *)nodes
                      play:(BOOL)play
             closeWhenDone:(BOOL)closeWhenDone {
    if (nodes.count == 0) {
        _statusLabel.stringValue = NDTr("Select at least one item first");
        return;
    }
    NAVIDROME_LOG("UI", "queueNodes: " + std::to_string((unsigned long)nodes.count) +
                  " selected node(s), play=" + (play ? "1" : "0"));

    BOOL allSongs = YES;
    for (NavidromeNode *n in nodes)
        if (n.type != NavidromeNodeTypeSong) { allSongs = NO; break; }
    if (allSongs) {
        [self enqueueNodes:nodes play:play];
        if (closeWhenDone) [self closeStandaloneWindow];
        return;
    }

    [_spinner startAnimation:nil];
    _statusLabel.stringValue = NDTr("Loading tracks…");

    NSArray *nodesCopy = [nodes copy];
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        NSError *err = nil;
        NSMutableArray<NavidromeNode *> *songs = [self collectSelectionSongs:nodesCopy error:&err];
        if (err) NAVIDROME_WARN("UI", "addNodesToPlaylist: " + NBCStr(err.localizedDescription));
        dispatch_async(dispatch_get_main_queue(), ^{
            [self->_spinner stopAnimation:nil];
            const bool stale = navidrome::browserTreeIsStale(self->_treeLoadedAtMs,
                                                             navidrome::browserNowMs());
            const bool gotSongs = !err && songs.count > 0;
            const std::string errText = err ? NBCStr(err.localizedDescription) : std::string();
            const bool reload =
                navidrome::shouldReloadAfterEmptyCollect(gotSongs, err != nil, stale);
            const std::string problem = navidrome::queueProblemMessage(gotSongs, errText, reload);
            if (!problem.empty()) navidrome::showBrowserQueueError(problem);
            if (reload) {
                NAVIDROME_WARN("UI", "addNodesToPlaylist: nothing to queue, reloading the browse tree");
                self.reloadNotice = NDTr("Couldn't load tracks — list reloaded, select again");
                [self refresh:nil];
            } else if (!gotSongs) {
                NAVIDROME_WARN("UI", "addNodesToPlaylist: the selection resolved to no tracks");
                self->_statusLabel.stringValue = NDTr("No tracks found — try Refresh");
            } else {
                [self enqueueNodes:songs play:play];
                if (closeWhenDone) [self closeStandaloneWindow];
            }
        });
    });
}

- (void)commitSelectionFromKeyboard {
    NSInteger row = _outlineView.selectedRow;
    if (row >= 0 && [self retryFailedLoadAt:[_outlineView itemAtRow:row]]) return;
    [self addNodesToPlaylist:[self selectedNodes] play:YES closeWhenDone:YES];
}

static BOOL childrenFailed(NavidromeNode *n) {
    return n.childrenLoaded && n.children.count == 1 && n.children.firstObject.type == NavidromeNodeTypeError;
}

- (BOOL)retryFailedLoadAt:(NavidromeNode *)node {
    if (node.type != NavidromeNodeTypeError) return NO;
    NavidromeNode *parent = [_outlineView parentForItem:node];
    if (!parent) return YES;
    NAVIDROME_LOG("UI", "retrying " + NDStd(parent.displayName));
    parent.childrenLoaded = NO;
    [self loadChildrenOfNode:parent inOutlineView:_outlineView];
    NSInteger parentRow = [_outlineView rowForItem:parent];
    if (parentRow >= 0)
        [_outlineView selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)parentRow] byExtendingSelection:NO];
    return YES;
}

- (void)closeStandaloneWindow {
    if (self.standalone) [self.view.window close];
}

static BOOL isArtistSubCategoryNode(NavidromeNode *n) {
    return n.type == NavidromeNodeTypeCategory &&
           (n.categoryKind == NavidromeCategoryArtistTopSongs ||
            n.categoryKind == NavidromeCategoryArtistSimilarArtists);
}

- (void)collectSongsDeep:(NavidromeNode *)node
                    into:(NSMutableArray<NavidromeNode *> *)songs
                   error:(NSError **)outError {
    if (node.type == NavidromeNodeTypeSong || node.type == NavidromeNodeTypeRadioStation) {
        [songs addObject:node];
        return;
    }
    if (node.type == NavidromeNodeTypeLoading || node.type == NavidromeNodeTypeError)
        return;

    NSArray<NavidromeNode *> *children;
    if (node.childrenLoaded && node.children.count > 0) {
        children = node.children;
    } else {
        children = [self fetchChildrenOf:node error:outError];
        if (outError && *outError) return;
    }

    for (NavidromeNode *child in children) {
        if (isArtistSubCategoryNode(child)) continue;
        [self collectSongsDeep:child into:songs error:outError];
        if (outError && *outError) return;
    }
}

- (NSMutableArray<NavidromeNode *> *)collectSelectionSongs:(NSArray<NavidromeNode *> *)nodes
                                                     error:(NSError **)outError {
    NSMutableArray<NavidromeNode *> *out = [NSMutableArray array];
    NSMutableSet<NSString *> *fromEarlierNodes = [NSMutableSet set];
    for (NavidromeNode *node in nodes) {
        NSMutableArray<NavidromeNode *> *part = [NSMutableArray array];
        [self collectSongsDeep:node into:part error:outError];
        if (outError && *outError) break;
        for (NavidromeNode *s in part)
            if (s.nodeId.length == 0 || ![fromEarlierNodes containsObject:s.nodeId])
                [out addObject:s];
        for (NavidromeNode *s in part)
            if (s.nodeId.length) [fromEarlierNodes addObject:s.nodeId];
    }
    return out;
}

- (void)enqueueNodes:(NSArray<NavidromeNode *> *)songNodes play:(BOOL)play {
    __unsafe_unretained NavidromeBrowserController *weakSelf = self;
    std::vector<navidrome::BrowserNodePtr> nodes;
    nodes.reserve(songNodes.count);
    for (NavidromeNode *n in songNodes)
        nodes.push_back(std::make_shared<navidrome::BrowserNode>([n coreNode]));

    std::string status;
    navidrome::enqueueBrowserNodes(
        nodes, play, play,
        [weakSelf](const std::string &radioId) -> std::string {
            NSString *url = [weakSelf radioStationForId:@(radioId.c_str())].streamUrl;
            return url ? std::string(url.UTF8String) : std::string();
        },
        status);
    _statusLabel.stringValue = @(status.c_str());
}

- (IBAction)addToPlaylist:(id)sender {
    [self addNodesToPlaylist:[self selectedNodes] play:NO];
}

- (IBAction)playNow:(id)sender {
    [self addNodesToPlaylist:[self selectedNodes] play:YES];
}

- (IBAction)playSimilarSelection:(id)sender {
    NavidromeNode *node = [self selectedNodes].firstObject;
    navidrome::BrowserNode core = node ? [node coreNode] : navidrome::BrowserNode{};
    if (!node || !navidrome::isSimilarEligible(core)) {
        _statusLabel.stringValue = NDTr("Instant Mix needs an artist, album, or song");
        return;
    }
    navidrome::startInstantMix(std::make_shared<navidrome::BrowserNode>(core));
}

- (IBAction)alchemySelection:(id)sender {
    std::vector<navidrome::BrowserNodePtr> core;
    for (NavidromeNode *n in [self selectedNodes])
        core.push_back(std::make_shared<navidrome::BrowserNode>([n coreNode]));
    std::string label;
    auto seeds = navidrome::audiomuse::seedsFromNodes(core, label);
    if (seeds.empty()) {
        _statusLabel.stringValue = NDTr("Song Alchemy needs songs or artists");
        return;
    }
    navidrome::audioMuseAlchemy(std::move(seeds), std::move(label));
}

- (IBAction)smartFadeSelection:(id)sender {
    std::vector<navidrome::BrowserNodePtr> core;
    for (NavidromeNode *n in [self selectedNodes])
        core.push_back(std::make_shared<navidrome::BrowserNode>([n coreNode]));
    std::string label;
    auto ids = navidrome::audiomuse::smartFadeIdsFromNodes(core, label);
    if (ids.empty()) {
        _statusLabel.stringValue = NDTr("Smart Fade needs songs");
        return;
    }
    navidrome::audioMuseSmartFade(std::move(ids), std::move(label));
}

- (IBAction)showArtistInfo:(id)sender {
    NavidromeNode *node = [self selectedNodes].firstObject;
    if (!node || node.type != NavidromeNodeTypeArtist) {
        _statusLabel.stringValue = NDTr("Artist Info needs an artist");
        return;
    }

    [_spinner startAnimation:nil];
    _statusLabel.stringValue = NDTr("Fetching artist info…");
    std::string artistId = NBCStr(node.nodeId);
    NSString *artistName = node.displayName;
    std::string artistNameU8 = NBCStr(artistName);
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        std::string err;
        auto info = navidrome::artistInfoForDisplay(artistId, artistNameU8, err);
        NSString *text = @(navidrome::formatArtistBiography(info).c_str());
        NSString *lastFmUrl = info.lastFmUrl.empty() ? nil : @(info.lastFmUrl.c_str());
        std::string errCopy = err;
        dispatch_async(dispatch_get_main_queue(), ^{
            [self->_spinner stopAnimation:nil];
            if (!errCopy.empty()) {
                self->_statusLabel.stringValue = NDTrf("Error: {0}", { errCopy });
                return;
            }
            self->_statusLabel.stringValue = @"";
            NSAlert *alert = [[NSAlert alloc] init];
            alert.messageText = artistName;
            alert.informativeText = text;
            [alert addButtonWithTitle:NDTr("OK")];
            if (lastFmUrl) [alert addButtonWithTitle:NDTr("Open on Last.fm")];
            if ([alert runModal] == NSAlertSecondButtonReturn && lastFmUrl) {
                [[NSWorkspace sharedWorkspace] openURL:[NSURL URLWithString:lastFmUrl]];
            }
        });
    });
}

- (IBAction)showAlbumInfo:(id)sender {
    NavidromeNode *node = [self selectedNodes].firstObject;
    auto target = node ? navidrome::albumInfoTarget([node coreNode]) : navidrome::AlbumInfoTarget{};
    if (target.albumId.empty()) {
        _statusLabel.stringValue = NDTr("Album Info needs an album or a song");
        return;
    }

    [_spinner startAnimation:nil];
    _statusLabel.stringValue = NDTr("Fetching album info…");
    NSString *albumTitle = @(target.title.c_str());
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        std::string err;
        auto info = NBCBrowserClient().getAlbumInfo(target.albumId, err);
        if (!err.empty()) NAVIDROME_WARN("UI", "album info " + target.albumId + ": " + err);
        else NAVIDROME_LOG("UI", "album info " + target.albumId + ": notes=" +
                           (info.notes.empty() ? "none" : std::to_string(info.notes.size()) + " chars"));
        NSString *text = @(navidrome::formatAlbumNotes(info).c_str());
        NSString *lastFmUrl = info.lastFmUrl.empty() ? nil : @(info.lastFmUrl.c_str());
        std::string errCopy = err;
        dispatch_async(dispatch_get_main_queue(), ^{
            [self->_spinner stopAnimation:nil];
            if (!errCopy.empty()) {
                self->_statusLabel.stringValue = NDTrf("Error: {0}", { errCopy });
                return;
            }
            self->_statusLabel.stringValue = @"";
            NSAlert *alert = [[NSAlert alloc] init];
            alert.messageText = albumTitle;
            alert.informativeText = text;
            [alert addButtonWithTitle:NDTr("OK")];
            if (lastFmUrl) [alert addButtonWithTitle:NDTr("Open on Last.fm")];
            if ([alert runModal] == NSAlertSecondButtonReturn && lastFmUrl) {
                [[NSWorkspace sharedWorkspace] openURL:[NSURL URLWithString:lastFmUrl]];
            }
        });
    });
}

- (IBAction)playRandomMix:(id)sender {
    [_spinner startAnimation:nil];
    _statusLabel.stringValue = NDTr("Fetching random mix…");
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        std::string err;
        auto nodes = navidrome::fetchRandomMix(NBCBrowserClient(), 100, err);
        NSMutableArray<NavidromeNode *> *songNodes = NBCWrapList(nodes);
        std::string errCopy = err;
        dispatch_async(dispatch_get_main_queue(), ^{
            [self->_spinner stopAnimation:nil];
            if (!errCopy.empty()) {
                self->_statusLabel.stringValue = NDTrf("Error: {0}", { errCopy });
                return;
            }
            if (songNodes.count == 0) {
                self->_statusLabel.stringValue = NDTr("No tracks found");
                return;
            }
            [self enqueueNodes:songNodes play:YES];
        });
    });
}

- (IBAction)refresh:(id)sender {
    [_searchDebounceTimer invalidate];
    _searchDebounceTimer = nil;
    ++_searchGeneration;
    _isSearching = NO;
    _searchField.stringValue = @"";
    [self loadArtists];
}

- (void)doubleClicked:(id)sender {
    NSInteger row = [_outlineView clickedRow];
    if (row < 0) return;
    NavidromeNode *node = [_outlineView itemAtRow:row];
    if (!node) return;
    if ([self retryFailedLoadAt:node]) return;

    if (node.type == NavidromeNodeTypeSong || node.type == NavidromeNodeTypeRadioStation ||
        node.isAllSongs) {
        [self addNodesToPlaylist:@[node] play:YES];
    } else {
        if ([_outlineView isItemExpanded:node])
            [_outlineView collapseItem:node];
        else
            [_outlineView expandItem:node];
    }
}

- (NSInteger)outlineView:(NSOutlineView *)ov numberOfChildrenOfItem:(id)item {
    if (item == nil) {
        return (NSInteger)(_isSearching ? _filteredNodes.count : _rootNodes.count);
    }
    NavidromeNode *node = (NavidromeNode *)item;
    if (node.isLeaf) return 0;
    if (!node.childrenLoaded && !node.isLoading) return 1;
    return (NSInteger)node.children.count;
}

- (id)outlineView:(NSOutlineView *)ov child:(NSInteger)index ofItem:(id)item {
    if (item == nil) {
        NSArray *roots = _isSearching ? _filteredNodes : _rootNodes;
        return roots[(NSUInteger)index];
    }
    NavidromeNode *node = (NavidromeNode *)item;
    if (!node.childrenLoaded && !node.isLoading && index == 0) {
        return [NavidromeNode loadingNode];
    }
    return node.children[(NSUInteger)index];
}

- (BOOL)outlineView:(NSOutlineView *)ov isItemExpandable:(id)item {
    NavidromeNode *node = (NavidromeNode *)item;
    return !node.isLeaf;
}

- (NSView *)outlineView:(NSOutlineView *)ov
     viewForTableColumn:(NSTableColumn *)tableColumn
                   item:(id)item {
    NavidromeNode *node = (NavidromeNode *)item;

    NSTextField *cell = [ov makeViewWithIdentifier:tableColumn.identifier owner:self];
    if (!cell) {
        cell = [NSTextField labelWithString:@""];
        cell.identifier = tableColumn.identifier;
    }

    if (node.type == NavidromeNodeTypeLoading || node.type == NavidromeNodeTypeError) {
        cell.textColor = [NSColor secondaryLabelColor];
        cell.stringValue = [tableColumn.identifier isEqualToString:@"name"] ? node.displayName : @"";
        cell.toolTip = node.type == NavidromeNodeTypeError ? node.displayName : nil;
        return cell;
    }

    cell.textColor = [NSColor labelColor];
    cell.toolTip = nil;

    navidrome::NodeDisplay d = navidrome::nodeDisplay([node coreNode]);

    if ([tableColumn.identifier isEqualToString:@"name"]) {
        cell.stringValue = @(d.name.c_str());
    } else if ([tableColumn.identifier isEqualToString:@"sub"]) {
        NSString *sub = @(d.subtitle.c_str());
        NSString *stars = @(d.ratingStars.c_str());
        if (stars.length)
            sub = sub.length ? [NSString stringWithFormat:@"%@  %@", sub, stars] : stars;
        if (!d.bookmarkText.empty()) {
            NSString *bm = @(d.bookmarkText.c_str());
            sub = sub.length ? [NSString stringWithFormat:@"%@  %@", sub, bm] : bm;
        }
        if (!d.infoText.empty()) {
            NSString *info = @(d.infoText.c_str());
            sub = sub.length ? [NSString stringWithFormat:@"%@  %@", sub, info] : info;
        }
        cell.stringValue = sub;
        cell.textColor = [NSColor secondaryLabelColor];
    } else if ([tableColumn.identifier isEqualToString:@"dur"]) {
        cell.stringValue = @(d.durationText.c_str());
        cell.textColor = [NSColor secondaryLabelColor];
        cell.alignment = NSTextAlignmentRight;
    }

    return cell;
}

static std::string NBCNodeKey(NavidromeNode *n) {
    return navidrome::browserNodeKey((int)n.type, (int)n.categoryKind, NBCStr(n.nodeId));
}

- (void)startPathRestore {
    _restore.start(navidrome::cfg_browser_last_path.get().c_str());
    _restoreWaiting = nil;
    if (_restore.active()) [self continuePathRestoreUnder:nil];
}

- (void)continuePathRestoreUnder:(NavidromeNode *)parent {
    _restoreWaiting = nil;
    if (!_restore.active() || _isSearching) return;
    NSArray<NavidromeNode *> *children = parent ? parent.children : _rootNodes;
    NavidromeNode *found = nil;
    for (NavidromeNode *n in children)
        if (NBCNodeKey(n) == _restore.nextKey()) { found = n; break; }
    if (!found) {
        NAVIDROME_LOG("UI", "restore: saved row not found, stopping");
        _restore.cancel();
        return;
    }
    if (_restore.advance()) {
        NSInteger row = [_outlineView rowForItem:found];
        if (row < 0) return;
        _restoringSelection = YES;
        [_outlineView selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)row] byExtendingSelection:NO];
        [_outlineView scrollRowToVisible:row];
        _restoringSelection = NO;
        NAVIDROME_LOG("UI", "restore: selected " + NBCStr(found.displayName));
        return;
    }
    if (found.childrenLoaded) {
        [_outlineView expandItem:found];
        [self continuePathRestoreUnder:found];
        return;
    }
    _restoreWaiting = found;
    [_outlineView expandItem:found];
}

- (void)outlineViewSelectionDidChange:(NSNotification *)notification {
    if (_restoringSelection || _outlineView.selectedRow < 0) return;
    _restore.cancel();
    _restoreWaiting = nil;
    if (_isSearching) return;
    std::vector<std::string> keys;
    for (NavidromeNode *n = [_outlineView itemAtRow:_outlineView.selectedRow]; n; n = [_outlineView parentForItem:n]) {
        if (!navidrome::browserNodeRestorable((int)n.type)) return;
        keys.insert(keys.begin(), NBCNodeKey(n));
    }
    navidrome::cfg_browser_last_path.set(navidrome::joinBrowserPath(keys).c_str());
}

- (id<NSPasteboardWriting>)outlineView:(NSOutlineView *)ov pasteboardWriterForItem:(id)item {
    NavidromeNode *node = item;
    if (!navidrome::browserNodeRestorable((int)node.type)) return nil;
    NSArray<NavidromeNode *> *nodes = [ov isRowSelected:[ov rowForItem:node]] ? [self selectedNodes] : @[ node ];
    if (nodes.firstObject != node) return nil;
    NavidromeTrackDragProvider *provider = [NavidromeTrackDragProvider new];
    provider.nodes = nodes;
    provider.browser = self;
    NSPasteboardItem *pbItem = [NSPasteboardItem new];
    NSMutableArray<NSPasteboardType> *types = [NSMutableArray arrayWithObject:@(navidrome::kTrackDragPasteboardType)];
    if (nodes.count == 1 && node.type == NavidromeNodeTypeSong) [types addObject:NSPasteboardTypeURL];
    [pbItem setDataProvider:provider forTypes:types];
    objc_setAssociatedObject(pbItem, @selector(outlineView:pasteboardWriterForItem:), provider,
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    NAVIDROME_LOG("UI", "drag: started with " + std::to_string(nodes.count) + " node(s)");
    return pbItem;
}

- (void)outlineViewItemDidCollapse:(NSNotification *)notification {
    NavidromeNode *node = notification.userInfo[@"NSObject"];
    if (!node || !childrenFailed(node) || node.isLoading) return;
    NAVIDROME_LOG("UI", "collapse: " + NDStd(node.displayName) + " will load again on expand");
    node.childrenLoaded = NO;
    [node.children removeAllObjects];
    [_outlineView reloadItem:node reloadChildren:YES];
}

- (void)outlineViewItemWillExpand:(NSNotification *)notification {
    NavidromeNode *node = notification.userInfo[@"NSObject"];
    if (node && !node.childrenLoaded && !node.isLoading) {
        [self loadChildrenOfNode:node inOutlineView:_outlineView];
    }
}

@end

@interface NavidromeBrowserWindowOwner : NSObject <NSWindowDelegate>
@property (nonatomic, strong) NSWindow *window;
@property (nonatomic, strong) NavidromeBrowserController *vc;
@end

static NSMutableSet<NavidromeBrowserWindowOwner *> *gStandaloneOwners = nil;

@implementation NavidromeBrowserWindowOwner
- (void)windowWillClose:(NSNotification *)note {
    [gStandaloneOwners removeObject:self];
}
@end

void navidrome::showBrowserWindow() { NavidromeShowStandaloneBrowser(); }

void NavidromeShowStandaloneBrowser(void) {
    dispatch_async(dispatch_get_main_queue(), ^{
        if (!gStandaloneOwners) gStandaloneOwners = [NSMutableSet set];

        NavidromeBrowserWindowOwner *owner = [NavidromeBrowserWindowOwner new];
        owner.vc = [NavidromeBrowserController new];
        owner.vc.standalone = YES;

        NSWindow *win = [[NSWindow alloc]
                         initWithContentRect:NSMakeRect(0, 0, 520, 600)
                         styleMask:(NSWindowStyleMaskTitled |
                                    NSWindowStyleMaskClosable |
                                    NSWindowStyleMaskMiniaturizable |
                                    NSWindowStyleMaskResizable)
                         backing:NSBackingStoreBuffered
                         defer:NO];
        win.title = NDTr("Navidrome Browser");
        win.minSize = NSMakeSize(360, 300);
        win.releasedWhenClosed = NO;
        win.contentViewController = owner.vc;
        win.delegate = owner;
        [win center];

        owner.window = win;
        [gStandaloneOwners addObject:owner];
        [win makeKeyAndOrderFront:nil];
    });
}

bool navidrome::promptForText(const char* title, const char* label, std::string& inOut) {
    NSAlert *alert = [[NSAlert alloc] init];
    alert.messageText = @(title);
    alert.informativeText = @(label);
    [alert addButtonWithTitle:NDTr("OK")];
    [alert addButtonWithTitle:NDTr("Cancel")];

    NSTextField *input = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 320, 24)];
    input.stringValue = @(inOut.c_str()) ?: @"";
    alert.accessoryView = input;
    [alert layout];
    [alert.window setInitialFirstResponder:input];

    if ([alert runModal] != NSAlertFirstButtonReturn) return false;
    [input validateEditing];
    NSString *trimmed = [input.stringValue stringByTrimmingCharactersInSet:
                         [NSCharacterSet whitespaceAndNewlineCharacterSet]];
    inOut = trimmed.UTF8String ?: "";
    return true;
}
