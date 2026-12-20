/* This test replaces the modal loop and focus requests in a temporary copy
 * of the menu. It never creates a visible window or calls the game entry point. */
#import <Cocoa/Cocoa.h>
#include <assert.h>
#include <stdlib.h>
static NSModalResponse answer;

static NSModalResponse check_picker(NSAlert *alert)
{
    [alert layout];
    NSPopUpButton *opening = nil, *stage = nil;
    NSImageView *image = nil;
    NSView *view = alert.accessoryView;
    assert(!alert.window.visible && alert.buttons.count == 3);
    for (NSView *child in view.subviews) {
        if ([child isKindOfClass:[NSPopUpButton class]]) {
            if (!opening) opening = (id)child;
            else stage = (id)child;
        }
        if ([child isKindOfClass:[NSImageView class]]) image = (id)child;
    }
    assert(opening.numberOfItems == EXPECTED_BATTLES && stage.numberOfItems == EXPECTED_STAGES + 1);
    assert(opening.indexOfSelectedItem == 0 && stage.indexOfSelectedItem == 0);
    if (answer == NSAlertFirstButtonReturn) {
        const char *capture = getenv("SPECTACLE_PICKER_PREVIEW");
        if (capture) {
            NSString *path = [NSString stringWithUTF8String:capture];
            assert(![[NSFileManager defaultManager] fileExistsAtPath:path]);
            NSView *panel = alert.window.contentView;
            NSImage *snapshot = [[[NSImage alloc] initWithSize:panel.bounds.size] autorelease];
            [alert.window setAppearance:[NSAppearance appearanceNamed:NSAppearanceNameAqua]];
            [alert.window.appearance performAsCurrentDrawingAppearance:^{
                [snapshot lockFocus];
                [[NSColor windowBackgroundColor] setFill];
                NSRectFill(panel.bounds);
                [panel displayRectIgnoringOpacity:panel.bounds inContext:NSGraphicsContext.currentContext];
                [snapshot unlockFocus];
            }];
            NSBitmapImageRep *png = [NSBitmapImageRep imageRepWithData:snapshot.TIFFRepresentation];
            assert([[png representationUsingType:NSBitmapImageFileTypePNG properties:@{}]
                    writeToFile:path options:NSDataWritingWithoutOverwriting error:nil]);
        }
        for (NSInteger i = 0; i < opening.numberOfItems; i++) {
            [opening selectItemAtIndex:i];
            assert(opening.titleOfSelectedItem.length > 0);
        }
        for (NSInteger i = 0; i < stage.numberOfItems; i++) {
            @autoreleasepool {
                [stage selectItemAtIndex:i];
                assert([stage sendAction:stage.action to:stage.target]);
                assert(image.image && image.image.size.width > 100);
            }
        }
        NSBitmapImageRep *rep = [view bitmapImageRepForCachingDisplayInRect:view.bounds];
        [view cacheDisplayInRect:view.bounds toBitmapImageRep:rep];
        assert(rep.pixelsWide >= 480 && rep.pixelsHigh > 300 && !alert.window.visible);
    }
    return answer;
}
