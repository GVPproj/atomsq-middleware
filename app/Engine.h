#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@interface SQStatus : NSObject
@property (readonly) BOOL failedToStart, active;
@property (readonly) uint64_t connection;
@property (readonly) uint16_t roots;
@property (readonly) NSString *message, *mode, *roll, *hold, *title, *notes, *detail, *pattern;
@end

typedef NS_ENUM(NSInteger, SQAction) {
    SQActionEnable, SQActionDisable, SQActionPanic
};

// Main-thread interface. Only immutable snapshots cross back from the MIDI thread.
@interface SQEngine : NSObject
- (void)start:(void (^)(SQStatus *))update;
- (void)request:(SQAction)action connection:(uint64_t)connection;
- (void)stop;
@end

NS_ASSUME_NONNULL_END
