#include "apple.hpp"
#if RG_VST
#define PianoView NefoxyaV12VSTView
#elif RG_CLAP
#define PianoView NefoxyaV12ClapView
#elif RG_AU
#define PianoView NefoxyaV12UnitView
#else
#define PianoView NefoxyaV12GrandView
#endif
namespace rg {
namespace {
NSColor* paint(unsigned c){
    return [NSColor colorWithSRGBRed:((c>>16)&255)/255. green:((c>>8)&255)/255. blue:(c&255)/255. alpha:(c>>24)/255.];
}
struct Drawing:Canvas {
    NSImage* img;
    void box(float x,float y,float w,float h,Color c,float rad)override{
        NSRect rect={{x,y},{w,h}};
        [paint(c) set];
        if(rad)[[NSBezierPath bezierPathWithRoundedRect:rect xRadius:rad yRadius:rad]fill];
        else [NSBezierPath fillRect:rect];
    }
    void text(const std::wstring& s,float x,float y,float w,float h,float size,Color c,int align,int style)override{
        NSFont* f=style<2?nil:[NSFont fontWithName:style==3?@"Georgia":@"Georgia-Bold" size:size];
        if(!f)f=[NSFont systemFontOfSize:size weight:style?.28:0.];
        auto* a=@{NSFontAttributeName:f,NSForegroundColorAttributeName:paint(c)};
        auto* t=str(s);NSSize extent=[t sizeWithAttributes:a];
        [NSGraphicsContext saveGraphicsState];
        [NSBezierPath clipRect:NSRect{{x,y},{w,h}}];
        [t drawAtPoint:NSPoint{x+std::max(0.,w-extent.width)*align*.5,y+(h-extent.height)*.5} withAttributes:a];
        [NSGraphicsContext restoreGraphicsState];
    }
    void line(float x,float y,float x2,float y2,Color c,float pen)override{
        auto* path=[NSBezierPath bezierPath];[paint(c)set];
        [path moveToPoint:NSPoint{x,y}];[path lineToPoint:NSPoint{x2,y2}];[path setLineWidth:pen];[path stroke];
    }
    void ring(float x,float y,float r,Color c,float pen,float start,float sweep)override{
        if(sweep<=0)return;
        auto* path=[NSBezierPath bezierPath];[paint(c)set];
        [path appendBezierPathWithArcWithCenter:NSPoint{x,y} radius:r startAngle:start endAngle:start+sweep clockwise:NO];
        [path setLineWidth:pen];[path stroke];
    }
    void image(float x,float y,float w,float h)override{
        [img drawInRect:NSRect{{x,y},{w,h}} fromRect:NSRect{} operation:2 fraction:1 respectFlipped:YES hints:nil];
    }
};
}
}
@interface PianoView:NSView {
@public
    std::shared_ptr<rg::Engine>* owner;
    rg::Panel* panel;
    rg::DisplayState lastFrame;
    NSImage* plate;
    NSTimer* timer;
    bool held[128],pedal;
}
@end
@implementation PianoView
-(BOOL)isFlipped{return YES;}
-(BOOL)isOpaque{return YES;}
-(BOOL)acceptsFirstResponder{return panel&&panel->player;}
-(void)clearKeys{
    if(!panel)return;
    for(int k=0;k<128;++k)if(held[k]){held[k]=false;panel->e.keyboard[k]=0;}
    if(pedal){pedal=false;panel->e.edit(rg::Sustain,0);}
    panel->up();
}
-(void)refresh:(id)sender{
    if(!panel)return;
    if(panel->player){
        if(![[self window]isKeyWindow])[self clearKeys];
    }else if(panel->displayState()==lastFrame)return;
    [self setNeedsDisplay:YES];
}
-(void)viewDidMoveToWindow{
    [super viewDidMoveToWindow];
    [timer invalidate];timer=nil;
    if([self window])timer=[NSTimer scheduledTimerWithTimeInterval:1./30 target:self selector:@selector(refresh:) userInfo:nil repeats:YES];
    else [self clearKeys];
}
-(void)dealloc{
    [timer invalidate];delete panel;delete owner;[plate release];[super dealloc];
}
-(void)drawRect:(NSRect)dirty{
    if(!panel)return;
    // Take the snapshot before drawing so changes during drawing still
    // cause a subsequent refresh. Mouse edits also invalidate directly.
    if(!panel->player)lastFrame=panel->displayState();
    @autoreleasepool {try{rg::Drawing drawing;drawing.img=plate;panel->draw(drawing);}catch(...){}}
}
-(void)mouseDown:(NSEvent*)e{
    if(panel->player)[[self window]makeFirstResponder:self];
    NSPoint pos=[self convertPoint:[e locationInWindow] fromView:nil];
    try{panel->down(pos.x,pos.y);}catch(...){panel->e.problem=true;}
    [self setNeedsDisplay:YES];
}
-(void)mouseDragged:(NSEvent*)e{
    NSPoint pos=[self convertPoint:[e locationInWindow] fromView:nil];panel->move(pos.x,pos.y);[self setNeedsDisplay:YES];
}
-(void)mouseUp:(NSEvent*)e{panel->up();[self setNeedsDisplay:YES];}
-(void)scrollWheel:(NSEvent*)e{
    NSPoint pos=[self convertPoint:[e locationInWindow] fromView:nil];
    if([e scrollingDeltaY]){
        panel->scroll(pos.x,pos.y,[e scrollingDeltaY]>0?1:-1);
        [self setNeedsDisplay:YES];
    }
}
-(BOOL)handle:(NSEvent*)e down:(BOOL)down{
    if(!panel->player||([e modifierFlags]&(1<<20)))return NO;
    if(down&&[e isARepeat])return YES;
    const int code=[e keyCode];
    if(code==49){pedal=down;panel->e.edit(rg::Sustain,down?1:0);return YES;}
    // Physical A W S E D F T G Y H U J K O L P ; (independent of input language).
    constexpr int codes[]={0,13,1,14,2,3,17,5,16,4,32,38,40,31,37,35,41};
    for(int i=0;i<int(std::size(codes));i++)if(code==codes[i]){
        held[i+60]=down;panel->e.keyboard[i+60]=down?(([e modifierFlags]&(1<<17))?116:84):0;return YES;
    }
    return NO;
}
-(void)keyDown:(NSEvent*)e{if(![self handle:e down:YES])[super keyDown:e];}
-(void)keyUp:(NSEvent*)e{if(![self handle:e down:NO])[super keyUp:e];}
@end

namespace rg {
NSView* makeView(Engine& e,Standalone* player){
    auto p=std::make_unique<Panel>(e,player);
    auto* v=[[PianoView alloc]initWithFrame:NSRect{{0,0},{width,height}}];
    if(!v)return nil;
    v->panel=p.release();
    NSString* file=[[NSBundle bundleForClass:[PianoView class]]pathForResource:@"plate" ofType:@"png"];
    if(file)v->plate=[[NSImage alloc]initWithContentsOfFile:file];
    return v;
}
NSView* sharedView(std::shared_ptr<Engine> engine){
    auto owner=std::make_unique<std::shared_ptr<Engine>>(engine);
    auto* v=(PianoView*)makeView(*engine);
    if(v)v->owner=owner.release();
    return v;
}
void* openEditor(Engine& e,void* parent){
    @autoreleasepool{
        if(!parent)return nullptr;
        auto* v=makeView(e);
        if(v)[(NSView*)parent addSubview:v];
        return v;
    }
}
void closeEditor(void* token){
    NSView* v=(NSView*)token;[v removeFromSuperview];[v release];
}
void showEditor(void* token,bool visible){[(NSView*)token setHidden:!visible];}
}
