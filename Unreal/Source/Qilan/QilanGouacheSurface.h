#pragma once
#include "QilanGouacheField.h"

// Centimetres in the world, normalised sheet coordinates, millimetres at the nib.
namespace QWash
{
struct Point
{
    double X=0,Y=0,Z=0;
    Point operator+(const Point& b)const{return {X+b.X,Y+b.Y,Z+b.Z};}
    Point operator-(const Point& b)const{return {X-b.X,Y-b.Y,Z-b.Z};}
    Point operator*(double k)const{return {X*k,Y*k,Z*k};}
    double Dot(const Point& b)const{return X*b.X+Y*b.Y+Z*b.Z;}
    double Sq()const{return Dot(*this);}
    double Cross2(const Point& b)const{return X*b.Y-Y*b.X;}
};
struct Trace
{
    Contact Zone=Air;
    int Slot=-1;
    double U=0,V=0,Gap=0,Range=0;
    Point Surface;
};
inline int Closest(double v,int end)
{
    if(v<0.)return 0;
    if(v>=double(end))return end;
    return int(v);
}
inline double Limit(double v,double low,double high){return v<low?low:v>high?high:v;}
struct Leaf
{
    static constexpr int Cols=33,Rows=15;
    Point Corner,DU,DV;
    double Z[Cols*Rows]{};
    double Det=0;
    bool Mount()
    {
        Det=DU.Cross2(DV);
        return Det>290.&&Det<310.&&std::abs(DU.Dot(DV))<.05;
    }
    bool Project(const Point& p,Trace& t)const
    {
        if(Det<1.)return false;
        t.U=(p-Corner).Cross2(DV)/Det;
        t.V=DU.Cross2(p-Corner)/Det;
        return t.U>=0.&&t.U<=1.&&t.V>=0.&&t.V<=1.;
    }
    Point At(double u,double v)const
    {
        // Identical diagonal to geo.gridfaces. Interpolating curved leaves
        // bilinearly would place the graphite slightly above a triangle.
        const double x=Limit(u,0.,1.)*(Cols-1),y=Limit(v,0.,1.)*(Rows-1);
        const int c=Closest(x,Cols-2),r=Closest(y,Rows-2);
        const int p=r*Cols+c;
        const double a=x-c,b=y-r;
        const double dz=a>b?
            Z[p]*(1.-a)+Z[p+1]*(a-b)+Z[p+Cols+1]*b:
            Z[p]*(1.-b)+Z[p+Cols]*(b-a)+Z[p+Cols+1]*a;
        return Corner+DU*u+DV*v+Point{0.,0.,dz};
    }
    static bool Clip(const Trace& h){return h.U>.837&&h.V<.116;}
    static bool UnderTape(const Trace& h){return h.U>.889&&h.V<.072;}
    bool Cast(const Point& eye,const Point& ray,Trace& t)const
    {
        if(ray.Z>-.36||Det<=0.)return false;
        double d=(Corner.Z-eye.Z)/ray.Z;
        if(d<12.||d>170.)return false;
        for(int i=0;i<10;++i)
        {
            Project(eye+ray*d,t);
            const auto s=At(t.U,t.V);
            const double next=(s.Z-eye.Z)/ray.Z;
            if(std::abs(next-d)<.00012){d=next;break;}
            d=next;
        }
        if(!Project(eye+ray*d,t))return false;
        t.Surface=At(t.U,t.V);
        if((t.Surface-(eye+ray*d)).Sq()>.000016)return false;
        t.Range=d;t.Zone=Sheet;t.Slot=0;
        return true;
    }
    bool ContactAt(const Point& tip,bool pencil,Trace& t)const
    {
        if(!Project(tip,t)||UnderTape(t))return false;
        t.Surface=At(t.U,t.V);
        t.Gap=tip.Z-t.Surface.Z;
        if(t.Gap<-(pencil?.068:.105)||t.Gap>(pencil?.124:.185))return false;
        t.Zone=Sheet;t.Slot=0;
        return true;
    }
};
// Coordinates below are local to the closed rigid in the Studio assembly.
// The lid's inverse pose is applied before any well can receive pigment.
constexpr double CakeZ=.4625; // 20.45 mm above base
constexpr double BloomZ=.6415; // 22.24 mm above base
inline Point Centre(Contact zone,int n)
{
    if(zone==Cake)return {2.07*((n%6)-2.5),1.45*(2*(n/6)-1),CakeZ};
    return {4.37*(n-1),-.1,BloomZ};
}
inline bool Palette(const Point& eye,const Point& ray,bool inner,Trace& t)
{
    if((inner?-ray.Z:ray.Z)>-.28)return false;
    const double h=inner?BloomZ:CakeZ;
    const double d=(h-eye.Z)/ray.Z;
    if(d<12.||d>159.)return false;
    const Point impact=eye+ray*d;
    for(int n=0;n<(inner?3:12);++n)
    {
        const Contact kind=inner?Well:Cake;
        const Point centre=Centre(kind,n);
        const Point q=impact-centre;
        if(std::abs(q.X)>(inner?1.98:.935)||std::abs(q.Y)>(inner?2.831:1.205))continue;
        t.Zone=kind;t.Slot=n;t.Range=d;
        // Rest the tip inside the enamel edge even on an imprecise touch.
        const double a=inner?1.29:.394,b=inner?1.896:.584;
        t.Surface=centre+Point{Limit(q.X,-a,a),Limit(q.Y,-b,b),0.};
        return true;
    }
    return false;
}
inline bool PaletteContact(const Point& tip,Contact area,int n,Trace& t)
{
    if(!Artist::Inside(area,n)||area==Rinse)return false;
    const Point d=tip-Centre(area,n);
    const bool inner=area==Well;
    if(std::abs(d.X)>(inner?1.77:.79)||std::abs(d.Y)>(inner?2.51:1.01))return false;
    t.Gap=inner?-d.Z:d.Z;
    if(t.Gap<-.13||t.Gap>.205)return false;
    t.Zone=area;t.Slot=n;
    t.Surface=tip-Point{0,0,d.Z};
    return true;
}
inline bool WashAim(const Point& eye,const Point& ray,Trace& t)
{
    if(ray.Z>-.4)return false;
    const double d=-eye.Z/ray.Z;
    if(d<12.||d>158.)return false;
    const Point q=eye+ray*d;
    if(q.Sq()>3.1*3.1)return false;
    // Two spare brushes lean towards the far side. Dip a little to the
    // near side, clear of both ferrules and the ceramic throat.
    t.Surface={Limit(q.X*.45,-.69,.69),Limit(1.35+q.Y*.14,1.16,1.62),-.87};
    t.Range=d;t.Zone=Rinse;t.Slot=0;
    return true;
}
inline bool WashContact(const Point& tip,Trace& t)
{
    if(tip.Z>-.096||tip.Z<-1.36||tip.X*tip.X+tip.Y*tip.Y>2.75*2.75)return false;
    t.Zone=Rinse;t.Slot=0;t.Gap=tip.Z;
    t.Surface={tip.X,tip.Y,0.};
    return true;
}
}
