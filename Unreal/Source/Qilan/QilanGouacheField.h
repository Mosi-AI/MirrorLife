#pragma once

// Portable cold-press paper field. Lengths on the sheet are millimetres.
// Pigment is stored in absorbance space. An extra wash adds density to
// the fibre. Only the unfixed share diffuses while there is free water.
#include <cmath>
#include <cstdint>

namespace QWash
{
constexpr int W=432, H=624, Tile=16, NX=W/Tile, NY=H/Tile;
constexpr float Width=142.8565f, Height=209.818f;
enum Contact {Air=0, Sheet, Cake, Well, Rinse};
enum Implement {Round=0, Flat, Lead};
inline float Clamp(float x,float lo=0.f,float hi=1.f){return x<lo?lo:x>hi?hi:x;}
inline float Lesser(float a,float b){return a<b?a:b;}
inline float Greater(float a,float b){return a>b?a:b;}
inline float Noise(int x,int y)
{
    uint32_t h=uint32_t(x)*0xc2b2ae35u+uint32_t(y)*0x27d4eb2fu+0x68e31da4u;
    h=(h^(h>>16))*0x45d9f3bu;
    return float((h^(h>>13))&65535u)/65535.f;
}
struct Colour
{
    float R=0,G=0,B=0;
    Colour operator+(Colour p)const{return {R+p.R,G+p.G,B+p.B};}
    Colour operator-(Colour p)const{return {R-p.R,G-p.G,B-p.B};}
    Colour operator*(float s)const{return {R*s,G*s,B*s};}
    float Weight()const{return (R+G+B)*(1.f/3.f);}
};
inline Colour Blend(Colour a,Colour b,float t){return a+(b-a)*Clamp(t);}
inline Colour Bounded(Colour p,float z)
{
    return {Clamp(p.R,0,z),Clamp(p.G,0,z),Clamp(p.B,0,z)};
}
inline Colour Absorb(uint32_t rgb)
{
    auto channel=[](uint32_t c){return -std::log((float(c&255u)+7.f)/262.f);};
    return {channel(rgb>>16),channel(rgb>>8),channel(rgb)};
}
inline Colour Pigment(int p)
{
    // Swatches on the real cakes in nook.bind, in their two physical rows.
    constexpr uint32_t pans[12]={0xf3df9f,0xd59a46,0xb74c2e,0x873628,0x9d3f46,0x371d23,
                                0x9484a3,0x466ba4,0x1c3856,0x58a086,0x455d3b,0x34352f};
    return (p>=0&&p<12)?Absorb(pans[p]):Colour{};
}
inline uint8_t Encode(float v){return uint8_t(255.f*Clamp(v)+.5f);}
struct InkPixel{uint8_t B,G,R,A;};
static_assert(sizeof(InkPixel)==4);
inline InkPixel ColourChip(Colour density,float water)
{
    return {Encode(std::exp(-density.B)),Encode(std::exp(-density.G)),Encode(std::exp(-density.R)),Encode(water)};
}
struct Fibre{Colour Fixed,Mobile;float Water=0;};
struct Bounds
{
    int X0=W,Y0=H,X1=0,Y1=0;
    void Include(int x,int y)
    {
        if(x<X0)X0=x;
        if(y<Y0)Y0=y;
        if(x+1>X1)X1=x+1;
        if(y+1>Y1)Y1=y+1;
    }
    bool Any()const{return X0<X1&&Y0<Y1;}
};
struct Puddle
{
    Colour Tone;
    float Load=0,Water=0;
    // Return the amount of mobile colour deposited in this tray.
    float Deposit(Colour incoming,float amount)
    {
        const float accepted=Lesser(amount,Greater(0,1.f-Load));
        if(accepted>0)
        {
            Tone=Blend(Tone,incoming,accepted/(Load+accepted));
            Load+=accepted;
        }
        return accepted;
    }
};
struct Brush:Puddle
{
    int Swatch=-1;
};
struct Artist
{
    // Reset clears every cell. An aggregate initializer here expands over 269,568 fibres on MSVC.
    Fibre Cells[H][W];
    bool Damp[NY][NX]{};
    Brush Tips[2];
    Puddle Pool[3],Waterjar;
    Bounds Pending;
    float Debt=0,PrevX=0,PrevY=0,PrevForce=0,Distance=0;
    int Prev=-1,Steps=0,Strokes=0,Generation=0;
    bool Marked=false;
    Artist(){Reset();}
    void Raise(){Prev=-1;PrevForce=0;}
    void ReplaceSheet()
    {
        for(auto& row:Cells)for(auto& cell:row)cell={};
        for(auto& row:Damp)for(auto& patch:row)patch=false;
        Raise();
        Debt=Distance=0;
        Steps=Strokes=0;Marked=false;
        Pending={0,0,W,H};
        ++Generation;
    }
    void Reset()
    {
        ReplaceSheet();
        Tips[0]={};Tips[0].Water=.49f;
        Tips[1]={};Tips[1].Water=.58f;
        for(auto& p:Pool)p={};
        Waterjar={};Waterjar.Water=1;
    }
    static float Tooth(int x,int y)
    {
        // Small changes in sizing. Clumps of cellulose run farther in X.
        const float fine=Noise(x,y)-.5f;
        const float fibres=Noise((x+y/19)/4,y/2)-.5f;
        return fine*.74f+fibres*.44f;
    }
    InkPixel Texel(int x,int y)const
    {
        const auto& c=Cells[y][x];
        const float w=Clamp(c.Water);
        const float grain=Tooth(x,y);
        const float tint=(1.f+.061f*grain)*(1.f-.078f*w);
        const Colour ink=c.Fixed+c.Mobile*(1.f+.125f*w);
        // sRGB albedo with linear water fraction in alpha.
        return {Encode(.853f*tint*std::exp(-ink.B)),Encode(.921f*tint*std::exp(-ink.G)),
                Encode(.964f*tint*std::exp(-ink.R)),Encode(w)};
    }
    static bool Inside(Contact where,int n)
    {
        return (where==Cake&&n>=0&&n<12)||(where==Well&&n>=0&&n<3)||where==Rinse;
    }
    bool Wet(int tool,Contact where,int n,float force,float dt)
    {
        Raise();
        if(tool<0||tool>1||!Inside(where,n)||force<=0||dt<=0)return false;
        Brush& tip=Tips[tool];
        const float t=Lesser(dt,.1f)*Clamp(force);
        if(where==Rinse)
        {
            const float take=1.f-std::exp(-11.f*t);
            const float released=tip.Load*take;
            tip.Load-=released;
            Waterjar.Deposit(tip.Tone,released*.033f);
            tip.Water=Clamp(tip.Water+(1.f-tip.Water)*take);
            if(tip.Load<.007f){tip.Load=0;tip.Swatch=-1;tip.Tone={};}
            return true;
        }
        if(where==Cake)
        {
            if(tip.Water<.042f)return false;
            const float take=1.f-std::exp(-10.4f*t);
            // Rework the existing colour with the freshly wetted pigment.
            const float q=tip.Load*(1.f-take);
            tip.Tone=Blend(tip.Tone,Pigment(n),take/Greater(.0001f,q+take));
            tip.Load=Clamp(q+take);
            tip.Swatch=n;
            tip.Water=Greater(.043f,tip.Water-.074f*take*(1.f-q));
            return true;
        }
        Puddle& tray=Pool[n];
        const float couple=1.f-std::exp(-8.f*t);
        // Equalise concentrations between the brush and a mixing well.
        // Repeated visits let a rinsed brush pick up the old mixture.
        const float both=tray.Load+tip.Load;
        const Colour common=Blend(tray.Tone,tip.Tone,tip.Load/Greater(.0001f,both));
        const float water=(tip.Water+tray.Water)*.5f;
        auto exchange=[&](Puddle& side){
            const float held=side.Load*(1.f-couple);
            const float fresh=both*.5f*couple;
            side.Tone=Blend(side.Tone,common,fresh/Greater(.0001f,held+fresh));
            side.Load=Clamp(held+fresh);
            side.Water=Clamp(side.Water+(water-side.Water)*couple);
        };
        exchange(tip);exchange(tray);
        if(tip.Load>.008f)tip.Swatch=12+n;
        return true;
    }
    bool Dab(int tool,float u,float v,float force,float feed)
    {
        const bool lead=tool==Lead;
        Brush& tip=Tips[lead?Round:tool];
        const float wet=lead?0.f:tip.Water;
        if(!lead&&wet<.005f&&tip.Load<.005f)return false;
        const float radius=lead?.18f+.36f*force:
            (tool==Round?.55f+1.53f*force:1.32f+2.83f*force)*(.81f+.39f*wet);
        const float sx=float(W)/Width,sy=float(H)/Height;
        const int x0=int(Clamp((u-radius-.4f)*sx,0,float(W-1)));
        const int y0=int(Clamp((v-radius-.4f)*sy,0,float(H-1)));
        const int x1=int(Clamp((u+radius+.4f)*sx,0,float(W-1)));
        const int y1=int(Clamp((v+radius+.4f)*sy,0,float(H-1)));
        bool wrote=false;
        const float bend=tool==Flat?1.79f:tool==Round?1.054f:1.12f;
        const float gain=Greater(.001f,feed)*(lead?1.08f:.66f+.26f*force);
        const float ink=lead?1.f:tip.Load*(.35f+.65f*std::sqrt(wet));
        const float speed=lead?0.f:(tool==Round?.00213f:.00138f);
        for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x)
        {
            const float dx=(float(x)+.5f)/sx-u,dy=(float(y)+.5f)/sy-v;
            const float a=dx*.83f+dy*.558f,b=(dy*.83f-dx*.558f)*bend;
            if(a*a+b*b>(radius+.22f)*(radius+.22f))continue;
            const float d=std::sqrt(a*a+b*b);
            const float edge=Clamp(.5f+(radius-d)/.347f);
            const float grain=Tooth(x,y);
            const float hairy=tool==Flat?Clamp(.43f+1.03f*wet+.38f*Noise(int(a*4+51),0)):1.f;
            const float contact=Clamp((lead?.69f:.73f)+force*.35f+grain*(1.09f-.64f*wet));
            const float touch=edge*contact*gain*hairy;
            if(touch<.0003f)continue;
            Fibre& f=Cells[y][x];
            if(lead)
            {
                const float loss=touch*(.29f+.64f*force);
                f.Fixed=Bounded(f.Fixed+Colour{.89f,.896f,.901f}*loss,3.65f);
                Marked=true;
            }
            else
            {
                const float bleed=touch*Greater(.065f,wet*.8f);
                const float rim=1.f+wet*.27f*Clamp(1.f-std::abs(d-radius+.26f)/.41f);
                const float dissolve=Clamp(bleed*.022f);
                const Colour lifted=f.Fixed*dissolve;
                f.Fixed=f.Fixed-lifted;
                f.Mobile=Bounded(f.Mobile+tip.Tone*(touch*ink*rim)+lifted,3.65f);
                f.Water=Clamp(f.Water+bleed);
                Damp[y/Tile][x/Tile]=true;
                if(ink>.002f)Marked=true;
            }
            wrote=true;
            Pending.Include(x,y);
        }
        if(wrote&&!lead)
        {
            // Charge is finite. A round brush lays about two 150 mm
            // passes before needing reloading, with a faint dry tail.
            const float used=feed*radius*speed*(.56f+.66f*force);
            tip.Load=Greater(0,tip.Load-used*Greater(.28f,ink));
            tip.Water=Greater(0,tip.Water-used*.57f);
            if(tip.Load<.004f){tip.Load=0;tip.Swatch=-1;}
        }
        return wrote;
    }
    // Called only after the measured tip clears the paper's contact test.
    // Break the stroke on invalid samples, time gaps or impossible travel.
    bool Touch(int tool,Contact area,int n,float x,float y,float force,float dt)
    {
        if(tool<0||tool>Lead||area==Air||!std::isfinite(dt)||dt<=0||dt>.14f||
           !std::isfinite(force)||force<=0||!std::isfinite(x)||!std::isfinite(y))
        {Raise();return false;}
        force=Clamp(force);
        if(area!=Sheet)return Wet(tool,area,n,force,dt);
        if(x<0||y<0||x>Width||y>Height){Raise();return false;}
        const float dx=x-PrevX,dy=y-PrevY;
        const float dist=std::sqrt(dx*dx+dy*dy);
        const bool start=Prev!=tool||dist>Greater(5.2f,dt*1550.f+.8f);
        const float pitch=tool==Lead?.257f:tool==Round?.601f:.984f;
        bool inked=false;
        if(start)
        {
            inked=Dab(tool,x,y,force,.72f);
            if(inked)++Strokes;
        }
        else
        {
            const float rx=tool==Lead?.18f+.36f*force:
                (tool==Round?.55f+1.53f*force:1.32f+2.83f*force)*(.81f+.39f*Tips[tool].Water);
            const int samples=1+int(dist/pitch);
            const float charge=Lesser(2.8f,dist/Greater(.36f,rx*1.47f)/float(samples))+
                dt*(tool==Lead?.11f:.49f)/float(samples);
            for(int i=1;i<=samples;++i)
            {
                const float t=float(i)/float(samples);
                inked=Dab(tool,PrevX+t*dx,PrevY+t*dy,PrevForce+(force-PrevForce)*t,charge)||inked;
            }
            if(inked)Distance+=dist;
        }
        Prev=tool;PrevX=x;PrevY=y;PrevForce=force;
        return inked;
    }
    // Pair flux always removes precisely the quantity added to its neighbour.
    static void Share(Fibre& a,Fibre& b)
    {
        const float wet=Greater(a.Water,b.Water);
        if(wet<.012f)return;
        const float flow=(a.Water-b.Water)*(.013f+.026f*wet);
        const float k=.036f*wet;
        const Colour transfer=(a.Mobile-b.Mobile)*k+(flow>0?a.Mobile:b.Mobile)*(flow*.41f);
        a.Water-=flow;b.Water+=flow;
        a.Mobile=a.Mobile-transfer;b.Mobile=b.Mobile+transfer;
    }
    void Wick()
    {
        bool again[NY][NX]{};
        ++Steps;
        const int sense=Steps&1?1:-1;
        for(int iy=0;iy<NY;++iy)for(int ix=0;ix<NX;++ix)
        {
            const int cy=sense>0?iy:NY-iy-1,cx=sense>0?ix:NX-ix-1;
            if(!Damp[cy][cx])continue;
            const int x0=cx*Tile,y0=cy*Tile;
            bool live=false;
            for(int j=0;j<Tile;++j)for(int i=0;i<Tile;++i)
            {
                const int y=y0+(sense>0?j:Tile-1-j),x=x0+(sense>0?i:Tile-1-i);
                Fibre& f=Cells[y][x];
                if(f.Water<=0.f&&f.Mobile.Weight()<=.00001f)continue;
                if(f.Water>.012f)
                {
                    for(int axis=0;axis<2;++axis)
                    {
                        const int a=axis==0?x+sense:x,b=axis==0?y:y+sense;
                        if(a<0||b<0||a>=W||b>=H)continue;
                        Share(f,Cells[b][a]);
                        if(a/Tile!=cx||b/Tile!=cy)
                        {
                            again[b/Tile][a/Tile]=true;
                            Pending.Include(a,b);
                        }
                    }
                }
                const float grain=Tooth(x,y);
                f.Water=Greater(0,f.Water-.0081f-grain*.0038f);
                const float settle=f.Water<.0001f?1.f:Clamp(.074f-.057f*f.Water+grain*.012f);
                f.Fixed=Bounded(f.Fixed+f.Mobile*settle,4.8f);
                f.Mobile=f.Mobile*(1.f-settle);
                Pending.Include(x,y);
                if(f.Water>0.f)live=true;
            }
            if(live)again[cy][cx]=true;
        }
        for(int y=0;y<NY;++y)for(int x=0;x<NX;++x)Damp[y][x]=again[y][x];
    }
    void Advance(float dt)
    {
        if(!std::isfinite(dt)||dt<=0)return;
        if(dt>.14f)Raise();
        dt=Lesser(dt,.1f);
        for(auto& tip:Tips)tip.Water=Greater(0,tip.Water-dt*.0048f);
        for(auto& tray:Pool)tray.Water=Greater(0,tray.Water-dt*.007f);
        Debt+=dt;
        if(Debt>=.1f){Debt-=.1f;Wick();}
    }
};
}
