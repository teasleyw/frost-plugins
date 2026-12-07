// FROST CHIP's LEAD DESK: the screen the window opens on since 2026-11-30 (au/ChipDesk.mm draws it). The owner pointed
// at a lead plugin and said Frost Chip "should basically be" that; he picked a whole new main screen in Frost's own retro
// desktop look, with every older screen kept one click away. The desk is its own view, laid over the window
// (au/ChipView.mm) whenever the window shows it; it asks the window for everything that touches the plugin.
#pragma once
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#include <vector>

#define DESK_CLASS FrostChipDesk_15            // versioned with the window's class (ChipView.mm VIEW_CLASS)

// what the desk asks of the window that holds it
@protocol ChipDeskHost <NSObject>
- (float)get:(int)p;
- (void)set:(int)p to:(float)v;                       // the plugin, the host's own knobs and automation
- (void)change:(int)p to:(float)v;                    // the same, wrapped in a gesture (what FL records)
- (void)gesture:(int)p begin:(BOOL)b;
- (void)loadPreset:(int)i;                            // a factory sound (and plays it when a click plays a note)
- (int)presentPreset;
- (void)goMenu:(int)menu hands:(BOOL)hands;           // to one of the older screens (0 the cloud, 1 knobs, 2 drums, 3 your sound)
- (BOOL)auditionOn;
- (void)setAuditionOn:(BOOL)on;
- (void)keyDown:(int)note velocity:(int)vel;          // a key of the desk's keyboard
- (void)keyUp:(int)note;
- (BOOL)getProperty:(AudioUnitPropertyID)pid element:(UInt32)el data:(void *)data size:(UInt32)size;
- (BOOL)setProperty:(AudioUnitPropertyID)pid data:(const void *)data size:(UInt32)size;
- (BOOL)readSoundAt:(NSURL *)url into:(std::vector<float> &)x rate:(double &)rate;
- (void *)unitKey;                                    // which plugin this window belongs to (the desk keeps its history per plugin)
@end

// what the window asks of the desk
@protocol ChipDeskView <NSObject>
- (void)tick;                                         // twelve times a second while it shows
- (void)hostGone;                                     // the plugin is going: never ask the window for it again
@end

NSView<ChipDeskView> *chipMakeDesk(NSRect frame, id<ChipDeskHost> host);
// the plugin `au` is gone (ChipView.mm's chipViewsAUGone, on the main thread): forget the history kept for it
void chipDeskAUGone(void *au);
