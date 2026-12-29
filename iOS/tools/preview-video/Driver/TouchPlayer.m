#import "TouchPlayer.h"
#import <UIKit/UIKit.h>

// Lớp tổng hợp sự kiện của XCUIAutomation (không công khai; XCUICoordinate.tap() cũng dùng chúng).
@interface VTPointerPathProto : NSObject
- (instancetype)initForTouchAtPoint:(CGPoint)point offset:(double)offset;
- (void)moveToPoint:(CGPoint)point atOffset:(double)offset;
- (void)liftUpAtOffset:(double)offset;
@end

@interface VTEventRecordProto : NSObject
- (instancetype)initWithName:(NSString *)name interfaceOrientation:(long long)orientation;
- (void)addPointerEventPath:(id)path;
- (BOOL)synthesizeWithError:(NSError **)error;
@end

@implementation VTTouchPlayer

+ (BOOL)play:(NSArray<NSArray<NSArray<NSNumber *> *> *> *)paths error:(NSError **)error {
    Class pathClass = NSClassFromString(@"XCPointerEventPath");
    Class recordClass = NSClassFromString(@"XCSynthesizedEventRecord");
    if (!pathClass || !recordClass) {
        if (error) {
            *error = [NSError errorWithDomain:@"VTTouchPlayer" code:1
                                     userInfo:@{NSLocalizedDescriptionKey: @"XCUIAutomation event classes not found"}];
        }
        return NO;
    }
    VTEventRecordProto *record = [(VTEventRecordProto *)[recordClass alloc]
        initWithName:@"preview taps" interfaceOrientation:UIInterfaceOrientationPortrait];
    for (NSArray<NSArray<NSNumber *> *> *pts in paths) {
        if (pts.count < 2) { continue; }
        CGPoint p0 = CGPointMake(pts[0][0].doubleValue, pts[0][1].doubleValue);
        VTPointerPathProto *path = [(VTPointerPathProto *)[pathClass alloc]
            initForTouchAtPoint:p0 offset:pts[0][2].doubleValue];
        for (NSUInteger i = 1; i + 1 < pts.count; i++) {
            [path moveToPoint:CGPointMake(pts[i][0].doubleValue, pts[i][1].doubleValue)
                     atOffset:pts[i][2].doubleValue];
        }
        [path liftUpAtOffset:pts.lastObject[2].doubleValue];
        [record addPointerEventPath:path];
    }
    return [record synthesizeWithError:error];
}

@end
