/* Runs on the game's main thread before SDL creates the XD window. */
#import <Cocoa/Cocoa.h>
#include <stdlib.h>
extern unsigned orre11_count(void), orre11_stage_count(void), orre11_stage_id(unsigned);
extern const char *orre11_title(unsigned), *orre11_stage_name(unsigned);
extern int orre11_select(unsigned, unsigned);

@interface OrreVenue : NSObject {
@public
    NSImageView *preview;
    NSTextField *description;
}
- (void)changed:(NSPopUpButton *)sender;
@end

@implementation OrreVenue
- (void)changed:(NSPopUpButton *)sender
{
    NSInteger selection = sender.indexOfSelectedItem;
    unsigned index = selection > 0 ? (unsigned)selection - 1 : 0;
    unsigned row = orre11_stage_id(index);
    const char *art = getenv("ORRE11_PREVIEWS");
    NSString *file = art ? [NSString stringWithFormat:@"%s/%02u.jpg", art, row] : nil;
    preview.image = file ? [[[NSImage alloc] initWithContentsOfFile:file] autorelease] : nil;
    NSString *name = [NSString stringWithUTF8String:orre11_stage_name(index)];
    description.stringValue = selection ?
        [NSString stringWithFormat:@"Stadium %02u  ·  %@", row, name] :
        [NSString stringWithFormat:@"First stop  ·  %@", name];
}
@end

static NSTextField *orre11_label(NSView *view, NSString *text, NSRect frame)
{
    NSTextField *label = [NSTextField labelWithString:text];
    label.frame = frame;
    label.font = [NSFont systemFontOfSize:12 weight:NSFontWeightSemibold];
    label.textColor = [NSColor secondaryLabelColor];
    [view addSubview:label];
    return label;
}

int orre11_menu(void)
{
    if (getenv("SMS_HEADLESS") || getenv("COLO_HEADLESS")) return 1;
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        [NSApp activateIgnoringOtherApps:YES];
        NSAlert *dialog = [[[NSAlert alloc] init] autorelease];
        dialog.messageText = @"Spectacle 11g";
        dialog.informativeText = @"Watch a staged exhibition, or play XD on a private card. Exhibitions continue to the next battle automatically and never write a save.";
        NSView *view = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 482, 317)] autorelease];
        orre11_label(view, [NSString stringWithFormat:@"Opening battle  ·  %u exhibitions", orre11_count()],
                     NSMakeRect(1, 295, 480, 18));
        NSPopUpButton *match = [[[NSPopUpButton alloc] initWithFrame:NSMakeRect(-2, 263, 486, 29) pullsDown:NO] autorelease];
        for (unsigned i = 0; i < orre11_count(); ++i)
            [match addItemWithTitle:[NSString stringWithUTF8String:orre11_title(i)]];
        [view addSubview:match];
        orre11_label(view, [NSString stringWithFormat:@"Venue  ·  %u stadiums", orre11_stage_count()],
                     NSMakeRect(1, 235, 480, 18));
        NSPopUpButton *venue = [[[NSPopUpButton alloc] initWithFrame:NSMakeRect(-2, 203, 486, 29) pullsDown:NO] autorelease];
        [venue addItemWithTitle:@"Rotate through all stadiums"];
        for (unsigned i = 0; i < orre11_stage_count(); ++i) {
            [venue addItemWithTitle:[NSString stringWithFormat:@"%02u   %@", orre11_stage_id(i),
                                    [NSString stringWithUTF8String:orre11_stage_name(i)]]];
        }
        [view addSubview:venue];
        OrreVenue *info = [[[OrreVenue alloc] init] autorelease];
        info->preview = [[[NSImageView alloc] initWithFrame:NSMakeRect(0, 28, 482, 164)] autorelease];
        info->preview.imageScaling = NSImageScaleProportionallyUpOrDown;
        [view addSubview:info->preview];
        info->description = orre11_label(view, @"", NSMakeRect(0, 3, 482, 18));
        info->description.alignment = NSTextAlignmentCenter;
        venue.target = info;
        venue.action = @selector(changed:);
        [info changed:venue];
        dialog.accessoryView = view;
        [dialog addButtonWithTitle:@"Watch battle"];
        [dialog addButtonWithTitle:@"Play XD"];
        [dialog addButtonWithTitle:@"Quit"];
        NSModalResponse choice = [dialog runModal];
        if (choice == NSAlertSecondButtonReturn) return 1;
        if (choice != NSAlertFirstButtonReturn) return 0;
        return orre11_select((unsigned)match.indexOfSelectedItem, (unsigned)venue.indexOfSelectedItem);
    }
}
