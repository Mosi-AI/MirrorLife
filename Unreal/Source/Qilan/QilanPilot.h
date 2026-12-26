#pragma once
#include <algorithm>
#include <cmath>

// All distances below are in cm. The burner frame starts halfway up
// the slotted brass collar, 34 mm above the existing stone cutout.
namespace QPilot
{
constexpr double Tau=6.283185307179586;
inline double Clip(double x){return std::clamp(x,0.,1.);}
inline double Radius(int i){return i==1?5.6:i==3?3.9:4.8;}
struct Light{double R,G,B;};
inline Light Pigment(double day)
{
    const double energy=2.64+35.8*Clip(day);
    return {.809*energy,.912*energy,energy};
}
// The gas shuts down immediately. Only the tiny oxidised port lip keeps a
// faint, short-lived warm response after running hot. No simulated fuel tail.
struct Lip
{
    double Previous=-10.,Charge=0.;
    double Tick(double t,double temp,bool burning)
    {
        if(temp<45. || t<Previous){Charge=0.;Previous=-10.;return 0.;}
        const double heat=Clip((temp-55.)/188.);
        if(burning){Previous=t;Charge=heat;return heat;}
        const double age=t-Previous;
        return age>=.98?0.:std::min(heat,Charge)*std::exp(-age*4.1)*Clip((.98-age)*4.);
    }
};
// The lower envelopes are derived from the two existing meshes, including
// the kettle spout and pan handles. Clip only jets whose swept tube projects
// under a band. A raised vessel must uncover the burner immediately.
struct Space
{
    double Limit[34];
    Space(){Reset();}
    void Reset(){for(double& h:Limit)h=3.088;}
    bool Moved(const Space& other)const
    {
        for(int j=0;j<34;++j)if(std::abs(Limit[j]-other.Limit[j])>.009)return true;
        return false;
    }
    void Observe(int burner,int kind,double x,double y,double z,double nx,double ny,double nz)
    {
        // Base and normal are in the burner frame (centimetres).
        if(std::abs(x)>52. || std::abs(y)>52. || z>39. || z<-39.)return;
        constexpr double kettle[][3]={{-.002,.01,8.91},{.01,.61,9.11},{.6,1.71,10.04},
            {1.69,7.01,13.82},{6.99,13.01,15.61},{12.99,25.04,17.85}};
        constexpr double pan[][3]={{-.01,.06,7.41},{.059,.61,8.94},{.599,1.71,10.08},
            {1.699,7.13,14.32}};
        const double slant=std::sqrt(nx*nx+ny*ny);
        const double orbit=Radius(burner)+1.55;
        constexpr double reach=1.55; // encloses the full curved discharge
        for(int j=0;j<34;++j)
        {
            const double a=Tau*j/34.;
            const double dx=-std::sin(a)*orbit-x,dy=std::cos(a)*orbit-y;
            for(int b=0;b<(kind?4:6);++b)
            {
                const double* band=kind?pan[b]:kettle[b];
                const double lo=band[0],hi=band[1],r=band[2],mid=.5*(lo+hi);
                const double ax=dx-mid*nx,ay=dy-mid*ny;
                const double extent=r+.5*(hi-lo)*slant+reach;
                if(ax*ax+ay*ay>extent*extent)continue;
                if(z+std::max(lo*nz,hi*nz)+r*slant<-.11)continue;
                double bottom=z+std::min(lo*nz,hi*nz)-r*slant;
                if(nz>.28)bottom=std::max(bottom,z+(lo-dx*nx-dy*ny-reach*slant)/nz);
                Limit[j]=std::min(Limit[j],std::max(0.,bottom-.083));
            }
        }
    }
};

// The valve, interlocks and thermostat are authoritative. This clock only
// transports visible ignition from the ceramic pin to each side of the ring.
struct Front
{
    double Since=0.;
    bool WasOn=false;
    double Age(double t,bool on)
    {
        if(!on || !WasOn || t<Since)Since=t;
        WasOn=on;
        return on?t-Since:0.;
    }
};
inline double Ease(double t)
{
    const double u=Clip(t);
    return u*u*(3.-2.*u);
}
struct Sector
{
    double X,Y,Width,Height,Extent,Radius;
};
// Four tangent emitters. Each stays outside the solid cap. The cut-off
// radius is shorter than its radial offset, including on the smallest ring.
inline Sector LightAt(int i,int k)
{
    const double a=Tau*(k+.5)/4.,r=Radius(i)+1.789;
    return {r*std::cos(a),r*std::sin(a),.653,.923,.822*r,std::min(6.661,r-.119)};
}
struct Stream
{
    double X,Y,Head,Tail,Spread,Flutter,Lean,Whorl,Flux;
    bool Clear;
};
struct Crown
{
    Stream Port[34]{};
    double Lobe[4]{};
    double Opening,Collar;
    int Visible=0;
    Crown(int i,double gas,double t,double age,const Space& room)
    {
        Opening=Clip(gas);
        Collar=Radius(i)+.531;
        const double ex=2.6,ey=Radius(i)+1.1;
        const double electrode=std::atan2(ey,ex);
        const double roughness=.67+.33*Opening;
        // Much of the high-flow energy already comes from a longer,
        // wider column. Limit the peak when the two-sided layers overlap.
        const double density=Opening>.0001?(.361+.589*std::sqrt(Opening))*(1.138-.31*Opening):0.;
        double weight[4]{};
        for(int j=0;j<34;++j)
        {
            const double a=Tau*(j/34.+.25);
            auto& p=Port[j];
            const double x=p.X=std::cos(a),y=p.Y=std::sin(a);
            if(Collar*std::min(std::abs(x),std::abs(y))<.73)continue;
            if(x*ex+y*ey>0. && std::abs(x*ey-y*ex)<.72)continue;
            p.Clear=true;
            // The two fronts meet opposite the spark pin. Ignition occurs
            // once, not every time the regulator changes the flow rate.
            const double delta=std::abs(std::remainder(a-electrode,Tau));
            const double delay=(.141+.018*(Radius(i)-3.9))*Clip((delta-.28)*.352);
            const double start=Ease((age+.012-delay)/.043);
            const double phase=t*(15.97+.61*((j*17+5)%9))+j*8.117+i*1.239;
            const double breeze=std::sin(t*9.31+i*1.347-2.*a);
            const double turbulence=std::sin(phase)+.54*std::cos(phase*1.681+j);
            const double waist=1.+.027*std::cos(phase*.417)+.017*std::sin(3.81*j);
            const double pulse=1.+roughness*(.038*turbulence+.041*breeze)+.028*std::sin(2.791*j);
            // When the rising envelope reaches the pot, the reaction front
            // stays distinct while the outer skin bends along its underside.
            const double lift=(.682+2.315*Opening)*(.52+.48*start);
            const double freeHeight=lift*pulse;
            p.Head=std::min(room.Limit[j],freeHeight);
            p.Tail=Clip((freeHeight-p.Head+.084)/.49);
            p.Spread=(.525+1.491*Opening)*(.56+.44*start)*waist+.124*p.Tail;
            p.Flutter=waist;
            p.Lean=roughness*(.097*breeze+.074*std::sin(.83*phase));
            p.Whorl=roughness*(.060*std::sin(phase+.514)+.02*std::cos(.67*phase));
            p.Flux=start*density*Clip(p.Head/.31)*(.942+.036*breeze+.024*turbulence+.018*std::cos(j*19.61));
            if(p.Flux>0.)++Visible;
            for(int k=0;k<4;++k)
            {
                constexpr double axis=.7071067811865475;
                const double d=axis*((k==1||k==2?-x:x)+(k>1?-y:y));
                // The light at each quadrant sums its own active ports.
                const double w=Ease((d-.15)/.85);
                weight[k]+=w;
                Lobe[k]+=w*p.Flux*pulse;
            }
        }
        for(int k=0;k<4;++k)
            Lobe[k]=weight[k]>0. && density>0.?Lobe[k]/(weight[k]*density):0.;
    }
    double Lumens(int sector,double day,bool pot,bool spark)const
    {
        const double power=.277+.91*Opening;
        const double out=spark?(sector==0?.031:0.):power*(pot?.233:.212)*Lobe[sector];
        return out*(1.+13.5*Clip(day));
    }
};

struct Knot
{
    double R,H,D,W,Z,Alpha;
};
// UV.x is axial distance 0..1. UV.y selects outer envelope, reaction
// annulus, oxidised metal or spark. Keep the same topology from a cold
// spark until the last warm lip goes out. All units are centimetres.
template<class Position,class Triangle>
inline void Layers(int i,const Crown& jets,double t,bool spark,double warmth,Position&& add,Triangle&& tri)
{
    constexpr int sides=8,rows=9;
    constexpr double root=.7071067811865475;
    constexpr double cx[]={1.,root,0.,-root,-1.,-root,0.,root};
    constexpr double cy[]={0.,root,1.,root,0.,-root,-1.,-root};
    constexpr double h[]={0.,.052,.143,.247,.39,.55,.727,.885,1.};
    constexpr double size[]={.351,.695,.935,1.,.929,.762,.541,.293,.028};
    constexpr double cobalt[]={.029,.174,.328,.382,.337,.245,.144,.061,0.};
    constexpr double blue[]={.073,.336,.674,.759,.683,.517,.319,.14,0.};
    const double mouth=jets.Collar;
    auto join=[&](int a,int b)
    {
        for(int k=0;k<sides;++k)
        {
            const int m=(k+1)%sides;
            tri(a+k,a+m,b+k);
            tri(b+k,a+m,b+m);
        }
    };
    for(int j=0;j<34;++j)
    {
        const auto& p=jets.Port[j];
        if(!p.Clear)continue;
        const double x=p.X,y=p.Y;
        auto plume=[&](bool core)
        {
            Knot chain[rows]{};
            const double high=std::max(.001,p.Head)*(core?.531:1.);
            const double reach=p.Spread*(core?.603:1.);
            const double width=p.Flutter*(core?.095+.059*jets.Opening:.183+.126*jets.Opening);
            for(int k=0;k<rows;++k)
            {
                const double u=h[k];
                const double bend=p.Tail*(core?.071:.441);
                auto& q=chain[k];
                q.R=mouth+reach*u*(1.484-.484*u-.69*bend*(1.-u));
                q.Z=high*u*(.739+.261*u+bend*(1.-u));
                q.D=(core?.54:1.)*u*(p.Lean*u+4.*p.Whorl*u*(1.-u));
                q.W=width*size[k]*(1.+.79*bend*u);
                q.H=std::min(q.R-(mouth-.004),q.W*(core?.733:.815));
                q.Alpha=p.Flux*(core?blue[k]:cobalt[k]);
            }
            int last=0;
            for(int k=0;k<rows;++k)
            {
                const Knot& q=chain[k];
                const Knot& a=chain[k?k-1:0];
                const Knot& b=chain[k<rows-1?k+1:rows-1];
                const double u=h[k];
                const double red=core?.017+.022*u:.024+.052*u;
                const double green=core?.725-.441*u:.228-.147*u;
                const double cyan=core?1.:1.-.123*u;
                int start=0;
                for(int s=0;s<sides;++s)
                {
                    const double c=cx[s],v=cy[s];
                    const double r=q.R+q.H*v,w=q.D+q.W*c;
                    // Longitudinal derivative crossed with the ellipse
                    // tangent. The normal follows the curved jet, including
                    // a flattened tip, instead of pointing at the ceiling.
                    const double nr=(b.Z-a.Z)*q.W*v,nt=(b.Z-a.Z)*q.H*c;
                    const double nz=-q.W*v*(b.R-a.R+(b.H-a.H)*v)
                                    -q.H*c*(b.D-a.D+(b.W-a.W)*c);
                    const double inv=1./std::sqrt(nr*nr+nt*nt+nz*nz);
                    const int n=add(x*r-y*w,y*r+x*w,q.Z,red,green,cyan,q.Alpha,
                        u,core?.375:.125,(x*nr-y*nt)*inv,(y*nr+x*nt)*inv,nz*inv);
                    if(!s)start=n;
                }
                if(k)join(last,start);
                last=start;
            }
        };
        plume(false);plume(true);
        // The lip is part of the metal, never a floating yellow flame.
        const double lip=.055*Clip(warmth)*(.88+.12*std::cos(3.1*j));
        const int k=add(x*mouth,y*mouth,.008,1.,.263,.046,lip,0.,.625,x,y,0.);
        for(int q=0;q<sides;++q)
        {
            const double w=.183*cx[q];
            add(x*mouth-y*w,y*mouth+x*w,.008+.291*cy[q],.93,.109,.037,0.,1.,.625,x,y,0.);
            tri(k,k+1+q,k+1+(q+1)%sides);
        }
    }
    const double ex=2.6,ey=Radius(i)+1.1;
    const double r=std::sqrt(ex*ex+ey*ey);
    const double x=ex/r,y=ey/r;
    int previous=0;
    for(int k=0;k<=6;++k)
    {
        const double g=k/6.,span=4.*g*(1.-g);
        const double rad=mouth+(r-.165-mouth)*g*g*(.71+.29*g);
        const double wiggle=.094*span*std::sin(t*219.+k*3.85);
        const double z=.178+g*1.339+.037*span*std::cos(t*271.+k*4.52);
        const double flux=spark?.51+.31*std::sin(t*188.):0.;
        const int v=add(x*rad-y*wiggle,y*rad+x*wiggle,z,.61,.826,1.,flux,g,.875,x,y,0.);
        for(int j:{-1,1})
        {
            const double w=wiggle+j*.056;
            add(x*rad-y*w,y*rad+x*w,z,.083,.179,1.,0.,g,.875,x,y,0.);
        }
        if(k)
        {
            tri(previous,previous+1,v);tri(v,previous+1,v+1);
            tri(previous,previous+2,v);tri(v,previous+2,v+2);
        }
        previous=v;
    }
}
// Existing standalone checks can still instantiate the colour-only emitter.
template<class Position,class Triangle>
inline void Emit(int i,double gas,double t,bool spark,double warmth,const Space& room,Position&& add,Triangle&& tri)
{
    const Crown jets(i,spark?0.:gas,t,1.,room);
    auto colour=[&](double x,double y,double z,double r,double g,double b,double alpha,
                    double,double,double,double,double){return add(x,y,z,r,g,b,alpha);};
    Layers(i,jets,t,spark,warmth,colour,tri);
}
} // namespace QPilot
