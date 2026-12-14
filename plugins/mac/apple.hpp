#pragma once
#include "common/editor.hpp"
#include <objc/NSObject.h>
// Only the 64-bit Objective-C interfaces used by these bundles.
// For a native build on macOS, compile against the platform SDK.
#if __has_include(<Cocoa/Cocoa.h>)
#import <Cocoa/Cocoa.h>
#else
struct NSPoint { double x,y; };
struct NSSize { double width,height; };
struct NSRect { NSPoint origin; NSSize size; };
@class NSDictionary,NSWindow,NSURL,NSMenu,NSEvent;
@interface NSString:NSObject
+(instancetype)stringWithUTF8String:(const char*)s;
+(instancetype)stringWithCharacters:(const unsigned short*)s length:(NSUInteger)n;
-(const char*)UTF8String;
-(const char*)fileSystemRepresentation;
-(NSSize)sizeWithAttributes:(NSDictionary*)attributes;
-(void)drawAtPoint:(NSPoint)origin withAttributes:(NSDictionary*)attributes;
@end
@interface NSDictionary:NSObject
+(instancetype)dictionaryWithObjects:(const id*)items forKeys:(const id*)keys count:(NSUInteger)n;
-(id)objectForKey:(id)key;
@end
@interface NSArray:NSObject
+(instancetype)arrayWithObjects:(const id*)items count:(NSUInteger)n;
@end
@interface NSNumber:NSObject
+(instancetype)numberWithInt:(int)x;
+(instancetype)numberWithUnsignedInt:(unsigned)x;
-(unsigned)unsignedIntValue;
@end
@interface NSData:NSObject
+(instancetype)dataWithBytes:(const void*)data length:(NSUInteger)n;
-(NSUInteger)length;
-(const void*)bytes;
@end
@interface NSBundle:NSObject
+(instancetype)mainBundle;
+(instancetype)bundleForClass:(Class)c;
-(NSString*)pathForResource:(NSString*)name ofType:(NSString*)ext;
-(NSURL*)bundleURL;
@end
@interface NSURL:NSObject
-(NSString*)path;
@end
@interface NSTimer:NSObject
+(instancetype)scheduledTimerWithTimeInterval:(double)sec target:(id)t selector:(SEL)sel userInfo:(id)user repeats:(BOOL)r;
-(void)invalidate;
@end
@interface NSFont:NSObject
+(instancetype)fontWithName:(NSString*)name size:(double)s;
+(instancetype)systemFontOfSize:(double)s weight:(double)w;
@end
@interface NSColor:NSObject
+(instancetype)colorWithSRGBRed:(double)r green:(double)g blue:(double)b alpha:(double)a;
-(void)set;
@end
@interface NSGraphicsContext:NSObject
+(void)saveGraphicsState;
+(void)restoreGraphicsState;
@end
@interface NSBezierPath:NSObject
+(void)fillRect:(NSRect)r;
+(void)clipRect:(NSRect)r;
+(instancetype)bezierPath;
+(instancetype)bezierPathWithRoundedRect:(NSRect)rect xRadius:(double)x yRadius:(double)y;
-(void)moveToPoint:(NSPoint)p;
-(void)lineToPoint:(NSPoint)p;
-(void)appendBezierPathWithArcWithCenter:(NSPoint)p radius:(double)r startAngle:(double)a endAngle:(double)b clockwise:(BOOL)c;
-(void)fill;
-(void)stroke;
-(void)setLineWidth:(double)w;
@end
@interface NSImage:NSObject
-(instancetype)initWithContentsOfFile:(NSString*)path;
-(void)drawInRect:(NSRect)r fromRect:(NSRect)src operation:(NSUInteger)op fraction:(double)f respectFlipped:(BOOL)b hints:(NSDictionary*)h;
@end
@interface NSEvent:NSObject
-(NSPoint)locationInWindow;
-(double)scrollingDeltaY;
-(unsigned short)keyCode;
-(BOOL)isARepeat;
-(NSUInteger)modifierFlags;
@end
@interface NSView:NSObject
-(instancetype)initWithFrame:(NSRect)r;
-(void)addSubview:(NSView*)v;
-(void)removeFromSuperview;
-(void)setHidden:(BOOL)hidden;
-(void)setNeedsDisplay:(BOOL)v;
-(NSPoint)convertPoint:(NSPoint)pos fromView:(NSView*)v;
-(NSWindow*)window;
-(void)viewDidMoveToWindow;
-(void)keyDown:(NSEvent*)e;
-(void)keyUp:(NSEvent*)e;
@end
@interface NSWindow:NSObject
-(instancetype)initWithContentRect:(NSRect)r styleMask:(NSUInteger)s backing:(NSUInteger)b defer:(BOOL)d;
-(BOOL)makeFirstResponder:(id)v;
-(void)setTitle:(NSString*)s;
-(void)setReleasedWhenClosed:(BOOL)flag;
-(void)setContentView:(NSView*)v;
-(void)center;
-(void)makeKeyAndOrderFront:(id)sender;
-(BOOL)isKeyWindow;
@end
extern "C" NSString* const NSFontAttributeName;
extern "C" NSString* const NSForegroundColorAttributeName;
#endif

namespace rg {
inline NSString* str(const char* x){return [NSString stringWithUTF8String:x];}
inline NSString* str(const std::wstring& x){
    std::u16string result;
    for(unsigned ch:x){
        if(ch>65535){ch-=65536;result+=char16_t(0xd800+(ch>>10));ch=0xdc00+(ch&1023);}
        result+=char16_t(ch);
    }
    return [NSString stringWithCharacters:reinterpret_cast<const unsigned short*>(result.data()) length:result.size()];
}
NSView* makeView(Engine&,Standalone* player=nullptr);
}
