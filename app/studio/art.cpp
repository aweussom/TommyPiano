#include "window.hpp"

namespace studio {
void Canvas::box(float x,float y,float w,float h,Col c){
    gp::SolidBrush b{gp::Color(c)};g.FillRectangle(&b,x,y,w,h);
}
void Canvas::line(float x,float y,float a,float b,Col c,float width){
    gp::Pen pen(c,width);g.DrawLine(&pen,x,y,a,b);
}
void Canvas::circ(float x,float y,float r,Col c){
    gp::SolidBrush b{gp::Color(c)};g.FillEllipse(&b,x-r,y-r,2*r,2*r);
}
void Canvas::ring(float x,float y,float r,Col c,float width,float start,float arc){
    gp::Pen p(c,width);g.DrawArc(&p,x-r,y-r,2*r,2*r,start,arc);
}
void Canvas::round(float x,float y,float w,float h,float r,Col c,Col border){
    if(w<.1f||h<.1f)return;
    const float d=std::min({w,h,2*r});
    gp::GraphicsPath path;
    path.AddArc(x,y,d,d,180,90);path.AddArc(x+w-d,y,d,d,270,90);
    path.AddArc(x+w-d,y+h-d,d,d,0,90);path.AddArc(x,y+h-d,d,d,90,90);path.CloseFigure();
    gp::SolidBrush b{gp::Color(c)};g.FillPath(&b,&path);
    if(border){gp::Pen p(border,1.f);g.DrawPath(&p,&path);}
}
void Canvas::grad(float x,float y,float w,float h,Col c,Col d,bool across){
    if(w<=0||h<=0)return;
    gp::LinearGradientBrush b(Pt(x-.1f,y-.1f),Pt(across?x+w+.1f:x-.1f,across?y-.1f:y+h+.1f),c,d);
    g.FillRectangle(&b,x,y,w,h);
}
void Canvas::poly(std::initializer_list<Pt> pts,Col c){
    gp::SolidBrush b{gp::Color(c)};g.FillPolygon(&b,pts.begin(),int(pts.size()));
}
void Canvas::text(const Str& s,float x,float y,float w,float h,float size,Col c,int align,int weight,const wchar_t* font){
    if(s.empty()||w<1)return;
    gp::Font f(font,size,weight,gp::UnitPixel);
    gp::StringFormat fmt;fmt.SetAlignment(gp::StringAlignment(align));
    fmt.SetLineAlignment(gp::StringAlignmentCenter);fmt.SetFormatFlags(gp::StringFormatFlagsNoWrap);
    fmt.SetTrimming(gp::StringTrimmingEllipsisCharacter);
    gp::SolidBrush b{gp::Color(c)};
    g.DrawString(s.c_str(),int(s.size()),&f,Rect(x,y,w,h),&fmt,&b);
}
void Canvas::tag(const Str& s,float x,float y,float w,float h,Col c,int align,float size){
    text(s,x,y,w,h,size,c,align,0,L"Consolas");
}
void logo(Canvas& c,float x,float y,float k){
    const auto state=c.g.Save();c.g.TranslateTransform(x,y);c.g.ScaleTransform(k,k);
    for(int i=0;i<6;++i){
        float xx=i*5.f;
        gp::Pen p(gold,2.4f);
        c.g.DrawBezier(&p,Pt(xx,32),Pt(xx,7+i*2.f),Pt(4+xx*.78f,1+i*3.f),Pt(33,1+i*3.f));
    }
    c.g.Restore(state);
}
void icon(Canvas& c,int id,float x,float y,Col ink){
    const auto state=c.g.Save();c.g.TranslateTransform(x,y);
    auto l=[&](float a,float b,float d,float e){c.line(a,b,d,e,ink,1.8f);};
    switch(id){
    case Play:c.poly({{-5,-9},{9,0},{-5,9}},ink);break;
    case -Play:c.box(-6,-8,4,16,ink);c.box(2,-8,4,16,ink);break;
    case Rec:c.circ(0,0,6.3f,ink);break;
    case Stop:c.round(-6,-6,12,12,1.8f,ink);break;
    case Repeat:
        l(-8,-5,7,-5);l(3,-9,7,-5);l(3,-1,7,-5);l(-8,-5,-8,0);
        l(8,5,-7,5);l(-3,9,-7,5);l(-3,1,-7,5);l(8,0,8,5);break;
    case Previous:case Next:{
        float q=id==Previous?-1:1;
        l(-3*q,-7,4*q,0);l(4*q,0,-3*q,7);break;}
    case OctDown:case OctUp:l(-5,0,5,0);if(id==OctUp)l(0,-5,0,5);break;
    case Close:l(-6,-6,6,6);l(6,-6,-6,6);break;
    case Browse:for(int j:{-6,5})for(int i:{-6,5})c.round(i-3,j-3,7,7,1.5f,ink);break;
    case Devices:
        for(int i:{-7,0,7}){l(-10,i,10,i);c.circ(i==0?4:-4,i,3.3f,ink);c.circ(i==0?4:-4,i,1.5f,panel);}break;
    case Bounce:case MidiSave:
        l(0,-9,0,4);l(-5,-1,0,4);l(0,4,5,-1);l(-9,3,-9,9);l(-9,9,9,9);l(9,9,9,3);break;
    case MidiOpen:
        l(-10,-7,-3,-7);l(-3,-7,0,-4);l(0,-4,9,-4);l(9,-4,9,7);l(9,7,-10,7);l(-10,7,-10,-7);
        l(-9,-1,9,-1);break;
    case Info:c.ring(0,0,9,ink,1.5);l(0,-1,0,5);c.circ(0,-5,1.4,ink);break;
    case Reset:c.ring(0,0,7,ink,1.6f,211,295);l(-6,-4,-1,-4);l(-6,-4,-6,-9);break;
    }
    c.g.Restore(state);
}

// Static plate, strings and bridges are drawn once at double resolution.
// Only the light reflected on sounding strings is repainted when playing.
std::unique_ptr<gp::Bitmap> plate(){
    auto b=std::make_unique<gp::Bitmap>(1648,844,PixelFormat32bppPARGB);
    gp::Graphics g(b.get());g.ScaleTransform(2,2);
    Canvas c(g);
    c.grad(0,0,824,422,0xff141713,0xff261e17);
    unsigned seed=157;
    auto noise=[&](){seed=seed*1664525u+1013904223u;return (seed>>8)/16777216.f;};
    auto bolt=[&](float x,float y,float r){
        c.circ(x+2,y+3,r*1.22f,0x990c0906);c.circ(x,y,r*1.19f,0xff614729);
        c.ring(x,y,r*1.13f,0xfff0cf87,1.1f,150,165);
        c.ring(x,y,r*.85f,0xff100c09,r*.36f);
        c.circ(x,y,r*.68f,0xff967146);c.circ(x-1,y-1,r*.46f,0xffcca665);
        c.line(x-r*.43f,y+r*.24f,x+r*.43f,y-r*.24f,0xff302315,r*.20f);
    };
    auto rib=[&](Pt a,Pt b,Pt d,Pt e,float size){
        auto stroke=[&](float shift,float thick,Col ink){
            gp::Pen p(ink,thick);g.DrawBezier(&p,Pt(a.X+shift,a.Y),Pt(b.X+shift,b.Y),
                                               Pt(d.X+shift,d.Y),Pt(e.X+shift,e.Y));
        };
        stroke(15,size+14,0x91090503);stroke(10,size+5,0xff3f2915);
        stroke(5,size+5,0xff967042);stroke(0,size,0xffb98a4f);
        stroke(-size*.47f,2.1,0xfff4d493);stroke(size*.46f,2,0xff76512a);
        for(int j=0;j<20;++j)stroke((noise()-.5f)*size,noise()*1.8f,0x0d604020);
        stroke(-size*.33f,1.2,0xff816137);stroke(-size*.30f,.8,0xffdfbd77);
    };
    // Lacquered soundboard in shadow and angled grain.
    for(int i=0;i<1300;++i){
        float x=noise()*1100;
        c.line(x,0,x-173,422,noise()<.5?0x12553a20:0x13050605,.45f+noise()*3);
    }
    for(int i=0;i<4;++i){
        const float x=438+i*158.f;
        c.line(x,0,x-180,422,0x80181009,15);c.line(x-7,0,x-187,422,0x33574329,1.5);
    }
    // Cast-iron crown and the curved felt-lined hitch bridge.
    c.poly({{344,0},{824,0},{824,111},{742,103},{650,73},{526,62},{430,109}},0xff997040);
    rib({260,204},{490,-68},{710,101},{892,132},74);
    for(int i=0;i<52;++i){
        float x=377+i*9.3f,t=(x-605)/238.f;
        float y=61+.00057f*(x-591)*(x-591)+2*std::sin(t*3);
        c.line(x,y,x-5,y+14,0xff362319,3.6);bolt(x,y,3.2f);
    }
    c.line(418,55,882,142,0xff310e0c,10);
    c.line(418,54,882,141,0xff924330,6);
    auto wire=[&](float x,float y,float a,float b,float w,Col ink){
        c.line(x+3,y+1,a+3,b+1,0x970a0806,w+1.6f);
        c.line(x,y,a,b,ink,w);
        c.line(x-w*.26f,y,a-w*.26f,b,0xc0ffe1aa,w*.24f);
    };
    for(int i=0;i<35;++i){
        float x=409+i*12.3f;
        for(int j=0;j<3;++j)wire(x+j*2.7f,44+(x-410)*.188f,x+97+j*3,450,.9f,0xff99815f);
    }
    rib({804,-50},{733,133},{706,288},{570,464},48);
    rib({425,-40},{466,127},{506,293},{548,475},32);
    for(auto p:{Pt(773,42),Pt(741,142),Pt(701,247),Pt(642,359),Pt(457,90),Pt(514,335)})
        bolt(p.X,p.Y,7.3f);
    // Bass winding over the treble courses.
    for(int i=0;i<20;++i){
        float q=i/20.f;
        for(int j=0;j<(i<6?1:2);++j){
            float a=407+i*14.1f+j*4.8f,z=100+i*18.6f+j*5.2f;
            float w=i<6?4.f:2.6f;
            wire(a,-12,z,448,w,0xff9d5328);
            for(int n=0;n<230;++n){
                float t=n/230.f,xx=a+(z-a)*t,yy=-12+t*460;
                c.line(xx-w*.39f,yy-.7f,xx+w*.39f,yy+.7f,alpha(0xffedb571,32+int(noise()*80)),.8f);
            }
            c.line(a,-12,z,448,alpha(0xffdbab67,int(q*98)),.6f);
        }
    }
    // Main brass flange, overlaid with dark resonator apertures.
    rib({716,-73},{615,98},{610,293},{337,487},97);
    for(auto p:{Pt(667,23),Pt(617,139),Pt(555,249),Pt(460,360)}){
        float r=29;
        c.circ(p.X,p.Y,r+2,0xffeed18d);
        c.circ(p.X+1,p.Y-1,r+1,0xff7c582c);
        c.circ(p.X+1,p.Y-1,r-2,0xff452e19);
        c.circ(p.X+3,p.Y+3,r-7,0xff110e09);
        c.ring(p.X,p.Y,r-3,0xffc48a47,2.1,205,136);
        c.ring(p.X,p.Y,r+5,0xff795229,.8);
    }
    bolt(642,81,8);bolt(590,194,9);bolt(514,310,9);
    // Vignette, patina and naturally uneven specular highlights.
    for(int i=0;i<35000;++i)c.circ(noise()*824,noise()*422,noise()*.9f,noise()>.48f?0x15301d0b:0x0ff6dba3);
    c.grad(0,0,824,422,0x620d100e,0x18070c0a);
    c.grad(0,270,824,152,0x000e100f,0xf0121312);
    c.grad(0,0,640,422,0xff101311,0x02101311,true);
    c.grad(0,0,490,422,0xf8131614,0x00131614,true);
    c.grad(0,0,390,422,0xee131614,0x00131614,true);
    return b;
}
void png(gp::Bitmap& image,const fs::path& path){
    CLSID pngClass={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
    if(image.Save(path.c_str(),&pngClass,nullptr)!=gp::Ok)throw std::runtime_error("PNG failed");
}
}
