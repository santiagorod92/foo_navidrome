#import "NavidromePreferencesController.h"
#include <SDK/cfg_var.h>
#include "../../core/LocalPaths.h"
#include "../../core/NavidromeDebugLog.h"
#include "../../core/NavidromeSettings.h"
#import "MacI18n.h"

@implementation NavidromeLocalPrefsController {
    NSButton   *_enableBox;
    NSTextView *_mappingsView;
    size_t      _loggedMappings;
}

- (instancetype)init {
    self = [super initWithNibName:nil bundle:nil];
    return self;
}

- (void)loadView {
    NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 560, 420)];

    NSTextField *intro = [NSTextField wrappingLabelWithString:
        NDTr("Play the files on this computer instead of streaming them. Navidrome still provides the "
             "metadata, ratings and play counts.")];
    intro.translatesAutoresizingMaskIntoConstraints = NO;
    [root addSubview:intro];

    _enableBox = [NSButton checkboxWithTitle:NDTr("Play from local files when available")
                                      target:self action:@selector(enableChanged:)];
    _enableBox.translatesAutoresizingMaskIntoConstraints = NO;
    [root addSubview:_enableBox];

    NSTextField *label = [NSTextField labelWithString:
        NDTr("Path mappings (server path=local path, one per line):")];
    label.translatesAutoresizingMaskIntoConstraints = NO;
    [root addSubview:label];

    NSScrollView *scroll = [[NSScrollView alloc] init];
    scroll.translatesAutoresizingMaskIntoConstraints = NO;
    scroll.hasVerticalScroller = YES;
    scroll.borderType = NSBezelBorder;
    NSTextView *tv = [[NSTextView alloc] init];
    tv.minSize = NSMakeSize(0, 0);
    tv.maxSize = NSMakeSize(CGFLOAT_MAX, CGFLOAT_MAX);
    tv.verticallyResizable = YES;
    tv.horizontallyResizable = NO;
    tv.autoresizingMask = NSViewWidthSizable;
    tv.richText = NO;
    tv.automaticQuoteSubstitutionEnabled = NO;
    tv.automaticDashSubstitutionEnabled = NO;
    tv.font = [NSFont userFixedPitchFontOfSize:12];
    scroll.documentView = tv;
    _mappingsView = tv;
    [root addSubview:scroll];

    NSTextField *example = [NSTextField labelWithString:NDTr("e.g. /music=/Volumes/Music")];
    example.translatesAutoresizingMaskIntoConstraints = NO;
    [root addSubview:example];

    NSTextField *hint = [NSTextField wrappingLabelWithString:
        NDTr("On Navidrome, turn on Report Real Path. For a server that sends paths relative to its "
             "music folder (LMS, gonic), add a line that starts with = followed by that folder on this "
             "computer. A track whose file exists plays from it; everything else streams. Longest server "
             "prefix wins.")];
    hint.translatesAutoresizingMaskIntoConstraints = NO;
    hint.textColor = [NSColor secondaryLabelColor];
    hint.font = [NSFont systemFontOfSize:11];
    [root addSubview:hint];

    [NSLayoutConstraint activateConstraints:@[
        [intro.topAnchor constraintEqualToAnchor:root.topAnchor constant:16],
        [intro.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:16],
        [intro.trailingAnchor constraintEqualToAnchor:root.trailingAnchor constant:-16],

        [_enableBox.topAnchor constraintEqualToAnchor:intro.bottomAnchor constant:12],
        [_enableBox.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:16],
        [_enableBox.trailingAnchor constraintLessThanOrEqualToAnchor:root.trailingAnchor constant:-16],

        [label.topAnchor constraintEqualToAnchor:_enableBox.bottomAnchor constant:12],
        [label.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:16],
        [label.trailingAnchor constraintLessThanOrEqualToAnchor:root.trailingAnchor constant:-16],

        [scroll.topAnchor constraintEqualToAnchor:label.bottomAnchor constant:6],
        [scroll.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:16],
        [scroll.trailingAnchor constraintEqualToAnchor:root.trailingAnchor constant:-16],
        [scroll.bottomAnchor constraintEqualToAnchor:example.topAnchor constant:-8],
        [scroll.heightAnchor constraintGreaterThanOrEqualToConstant:120],

        [example.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:16],
        [example.trailingAnchor constraintLessThanOrEqualToAnchor:root.trailingAnchor constant:-16],
        [example.bottomAnchor constraintEqualToAnchor:hint.topAnchor constant:-6],

        [hint.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:16],
        [hint.trailingAnchor constraintEqualToAnchor:root.trailingAnchor constant:-16],
        [hint.bottomAnchor constraintEqualToAnchor:root.bottomAnchor constant:-16],
    ]];

    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(mappingsChanged:)
                                                 name:NSTextDidChangeNotification
                                               object:_mappingsView];

    self.view = root;
}

- (void)viewDidLoad {
    [super viewDidLoad];
    _enableBox.state = navidrome::cfg_local_playback.get() ? NSControlStateValueOn : NSControlStateValueOff;
    _mappingsView.string = [NSString stringWithUTF8String:navidrome::cfg_local_paths.get().c_str()] ?: @"";
    _loggedMappings = navidrome::parsePathMappings(navidrome::cfg_local_paths.get().c_str()).size();
}

- (void)enableChanged:(id)sender {
    navidrome::cfg_local_playback.set(_enableBox.state == NSControlStateValueOn);
    NAVIDROME_LOG("UI", std::string("local playback ") + (navidrome::cfg_local_playback.get() ? "on" : "off"));
}

- (void)mappingsChanged:(NSNotification *)note {
    const std::string mappings = [_mappingsView.string UTF8String] ?: "";
    navidrome::cfg_local_paths.set(mappings.c_str());
    const size_t count = navidrome::parsePathMappings(mappings).size();
    if (count == _loggedMappings) return;
    _loggedMappings = count;
    NAVIDROME_LOG("UI", "local playback mappings: " + std::to_string(count));
}

- (void)dealloc {
    [[NSNotificationCenter defaultCenter] removeObserver:self];
}

@end
