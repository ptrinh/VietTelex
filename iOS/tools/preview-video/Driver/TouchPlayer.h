#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>

NS_ASSUME_NONNULL_BEGIN

/// Phát một chuỗi chạm có mốc thời gian chính xác (một lần gửi cho cả chuỗi), để tốc độ gõ
/// giống người thật — `XCUICoordinate.tap()` chờ app rảnh sau mỗi chạm nên chỉ được ~1 phím/giây.
/// Mỗi đường chạm: mảng các điểm [x, y, t] (toạ độ điểm màn hình, t = giây kể từ đầu chuỗi);
/// điểm đầu = đặt ngón, các điểm giữa = di ngón, điểm cuối = nhấc ngón.
@interface VTTouchPlayer : NSObject
+ (BOOL)play:(NSArray<NSArray<NSArray<NSNumber *> *> *> *)paths error:(NSError **)error;
@end

NS_ASSUME_NONNULL_END
