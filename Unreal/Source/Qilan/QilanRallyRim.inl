// Included inside QRally after guard(). A 40 mm ball can brush a thin
// paddle edge between two separable endpoints, even at 600 Hz. Never
// invoke this for a successful return, a grip hit or a prior impulse.
struct RimContact
{
    struct Profile
    {
        V wood[89],sponge[71],gum[71];
        Profile()
        {
            // Studio/rally.py outline() and court_edge() use 70 chords
            // per half. Averages of adjacent chord normals define the
            // two sheet offsets. Omit the straight cut at the handle.
            V raw[71];
            const double bare=std::acos(-Shoulder/BladeAlong)/70.;
            const double sheet=std::acos(-.05975/BladeAlong)/70.;
            for(int i=0;i<=70;++i)
            {
                wood[i]={-BladeAlong*std::cos(i*bare),BladeAcross*std::sin(i*bare),0.};
                raw[i]={-BladeAlong*std::cos(i*sheet),BladeAcross*std::sin(i*sheet),0.};
            }
            const auto outward=[](V d){return unit(V{-d.y,d.x,0.});};
            // The last sheet chord meets its straight cut. The bare
            // wood continues through the 18 shoulders of outline(True).
            for(int i=1;i<=18;++i)
            {
                const double t=i/18.,u=1.-t;
                wood[70+i]={Shoulder*u*u*u+.0688*3.*t*u*u+.0713*3.*t*t*u+BladeAlong*t*t*t,
                            wood[70].y*u*u*u+.03876*3.*t*u*u+.01597*3.*t*t*u+.01597*t*t*t,0.};
            }
            const V cut=unit(outward(raw[70]-raw[69])+V{1.,0.,0.});
            sponge[70]=raw[70]-cut*.00021;
            gum[70]=raw[70]-cut*.000125;
            for(int i=0;i<70;++i)
            {
                const V n=i?unit(outward(raw[i]-raw[i-1])+outward(raw[i+1]-raw[i])):V{-1.,0.,0.};
                sponge[i]=raw[i]-n*.00021;
                gum[i]=raw[i]-n*.000125;
            }
        }
    };
    static const Profile& profile(){static const Profile geometry;return geometry;}
    Sweep best;
    V origin{},delta{};
    bool overlapping=false;
    double closest=0.;
    bool wood()const{return best.time<=1. && best.kind==HitKind::Handle;}
    void strip(V p,V q,double centre,double half,HitKind kind)
    {
        const V edge=q-p;
        const double span=std::sqrt(edge.sq());
        const V u=edge*(1./span),v{-u.y,u.x,0.};
        const V mid=(p+q)*.5+V{0.,0.,centre};
        const V r=origin-mid;
        const V a{r.dot(u),r.dot(v),r.z},d{delta.dot(u),delta.dot(v),delta.z};
        const double x=std::max(0.,std::abs(a.x)-span*.5);
        const double z=std::max(0.,std::abs(a.z)-half);
        if(x*x+a.y*a.y+z*z<=Radius*Radius){overlapping=true;return;}
        if(a.y<0. && d.y<=0.)return;
        Sweep local;
        local.time=best.time;
        local.box(a,d,{},{span*.5,0.,half},kind);
        if(local.time>=best.time || local.n.y<.45)return;
        const V point=mid+u*local.point.x+V{0.,0.,local.point.z};
        if(point.x>.050)return;
        best.time=local.time;best.kind=kind;best.point=point;
        best.n=u*local.n.x+v*local.n.y+V{0.,0.,local.n.z};
    }
    bool scan(V start,V end)
    {
        // This deliberately targets side contact only. Leave front-face
        // hits, corners at the neck and the 0.113 mm rolled lip alone.
        if(std::abs(start.z)>.011 || std::abs(end.z)>.011 ||
           std::min(start.x,end.x)>.067 || std::max(start.x,end.x)<-.09851)return false;
        origin=start;delta=end-start;
        if(delta.sq()<1.e-14 || delta.sq()>.040*.040)return false;
        const V mid=(start+end)*.5;
        const double pad=Radius+.5*std::sqrt(delta.sq())+.0016;
        const double radial=std::sqrt(mid.x*mid.x+mid.y*mid.y);
        if(radial>BladeAlong+pad || radial<BladeAcross-pad)return false;
        // Both signs use the same half profile. A short angular interval
        // is sufficient, including chords beyond the pole of the blade.
        const Profile& geometry=profile();
        for(int signY:{1,-1})
        {
            if(mid.y*signY<-pad)continue;
            const auto orient=[&](V p){return V{p.x,p.y*signY,0.};};
            const auto band=[&](V p,V q,double centre,double h,HitKind kind)
            {
                if(signY<0)strip(orient(q),orient(p),centre,h,kind);
                else strip(p,q,centre,h,kind);
            };
            for(int i=0;i<69;++i)
            {
                const V c=(orient(geometry.wood[i])+orient(geometry.wood[i+1]))*.5;
                if(std::abs(mid.x-c.x)>pad+.00065 || std::abs(mid.y-c.y)>pad+.00065)continue;
                band(geometry.wood[i],geometry.wood[i+1],0.,.0029,HitKind::Handle);
                for(int face:{-1,1})
                {
                    band(geometry.sponge[i],geometry.sponge[i+1],face*.00395,.00105,HitKind::Blade);
                    band(geometry.gum[i],geometry.gum[i+1],face*.0057685,.0007685,HitKind::Blade);
                }
                if(overlapping)return false;
            }
        }
        return best.time<=1.;
    }
    bool find(const Ball& before,const Ball& after,const Pose& from,const Pose& to)
    {
        V a=GripSkin::relative(from,before.p);
        const V end=GripSkin::relative(to,after.p);
        if(std::abs(a.z)>.011 || std::abs(end.z)>.011 ||
           std::min(a.x,end.x)>.067 || std::max(a.x,end.x)<-.09851)return false;
        // In the rotating frame a straight ball trajectory curves. Subdivide
        // only for an appreciable turn or a fast transit in this band.
        const double turn=(from.normal-to.normal).sq()+(from.handle-to.handle).sq();
        const int pieces=turn>1.e-6?6:((end-a).sq()>.000144?2:1);
        for(int j=1;j<=pieces;++j)
        {
            const double t=double(j)/pieces;
            V next=end;
            if(j!=pieces)
            {
                Ball probe=before;probe.fly(t*Interval);
                next=GripSkin::relative(blend(from,to,t),probe.p);
            }
            if(scan(a,next))
            {
                // The plane's closest point can lie just beyond this
                // partition. Clamp only to the complete flight step.
                closest=std::min(1.,(j-1+std::max(best.time,(best.point-origin).dot(delta)/delta.sq()))/pieces);
                best.time=(j-1+best.time)/pieces;
                return true;
            }
            if(overlapping)return false;
            a=next;
        }
        return false;
    }
    bool apply(Ball& b,const Ball& previous,const Pose& from,const Pose& to,Trace trace)const
    {
        // The chord gives a candidate only. Require a witness strictly
        // inside the swept sphere on the same physical rim strip under
        // the actual ballistic path and interpolated rigid pose.
        const V q=best.point;
        const auto at=[&](double t){Ball z=previous;z.fly(t*Interval);return z;};
        const auto point=[&](double t){return GripSkin::point(blend(from,to,t),q);};
        const auto dist=[&](double t){return (at(t).p-point(t)).sq();};
        double lo=0.,hi=closest;
        if(dist(hi)>(Radius-.000001)*(Radius-.000001) || dist(lo)<=Radius*Radius)return false;
        for(int i=0;i<18;++i)
        {
            const double m=.5*(lo+hi);
            if(dist(m)<Radius*Radius)hi=m;else lo=m;
        }
        return resolve(b,previous,from,to,trace,q,best.kind,hi);
    }
    static bool resolve(Ball& b,const Ball& previous,const Pose& from,const Pose& to,
                        Trace trace,V q,HitKind kind,double hi)
    {
        Ball hit=previous;hit.fly(hi*Interval);
        const V contact=GripSkin::point(blend(from,to,hi),q);
        const V normal=unit(hit.p-contact);
        const V moving=(GripSkin::point(to,q)-GripSkin::point(from,q))*(1./Interval);
        const double close=(moving-hit.v).dot(normal);
        if(close<=.005)return false;
        const double after=(1.-hi)*Interval;
        const double offset=std::sqrt(q.x*q.x+q.y*q.y);
        const V spin=hit.w;
        trace.t-=after;
        hit.p=contact+normal*Radius;
        if(!hit.impact(normal,.40,.29,trace,kind,moving,.4,.86,offset))return false;
        trace.turn((spin+b.w)*(-.5),after);
        const V outgoing=hit.w;
        hit.p=hit.p+normal*.000002;
        hit.fly(after);
        trace.turn((outgoing+hit.w)*.5,after);
        b=hit;
        return true;
    }
};
// Euclidean witness at the outer edge only. A continuous ellipse can trip
// obstruction across clear air, while a fixed chord witness can miss when
// the nearest facet changes. This pass neither enlarges the sheet nor
// substitutes a collision for a playable stroke.
struct RimDetail
{
    using Profile=RimContact::Profile;
    struct Sample
    {
        V p{},q{};
        double t=0.,d2=1.;
        HitKind kind=HitKind::Blade;
        void project(V a,V b,double h,HitKind k)
        {
            const V e=b-a;
            V v=a+e*bound((p-a).dot(e)/e.sq());v.z=h;
            const double d=(p-v).sq();
            if(d<d2){d2=d;q=v;kind=k;}
        }
        Sample(V x,double time):p{x.x,std::abs(x.y),std::abs(x.z)},t(time)
        {
            const Profile& g=RimContact::profile();
            // Find the closest vertex of the 70-chord elliptical half.
            // Test its incident edges and one extra either side for the
            // slightly trimmed, offset sheet. Reflect across both planes.
            int lo=0,hi=70;
            while(lo<hi)
            {
                const int m=(lo+hi)/2;
                if((p-g.wood[m]).sq()<(p-g.wood[m+1]).sq())hi=m;else lo=m+1;
            }
            const double core=std::min(p.z,.0029);
            for(int i=std::max(0,lo-2);i<std::min(70,lo+2);++i)
            {
                project(g.wood[i],g.wood[i+1],core,HitKind::Handle);
                project(g.sponge[i],g.sponge[i+1],bound(p.z,.0029,.005),HitKind::Blade);
                project(g.gum[i],g.gum[i+1],bound(p.z,.005,.006537),HitKind::Blade);
            }
            if(p.x>.036)
                for(int i=70;i<88;++i)project(g.wood[i],g.wood[i+1],core,HitKind::Handle);
            p=x;
            if(p.y<0.)q.y=-q.y;
            if(p.z<0.)q.z=-q.z;
        }
    };
    const Ball &start,&finish;
    const Pose &from,&to;
    V acceleration{};
    double bend=0.,inside=-1.;
    int budget=48;
    bool unresolved=false;
    Sample sample(double t)const
    {
        const V p=mix(start.p,finish.p,t)-acceleration*(.5*t*(1.-t));
        return {GripSkin::relative(blend(from,to,t),p),t};
    }
    bool search(const Sample& a,const Sample& b,int depth)
    {
        // Lower bound for *any* common feature q over this interval:
        // |mix(a,b,u)-q|² >= mix(dA²,dB²,u) - u(1-u)|b-a|².
        // The interpolated frame can bow off that chord by at most
        // .5 u(1-u) k. Bound the resulting change to the squared radius.
        constexpr double safe=Radius+.00000004,proof=Radius-.00000008;
        const double k=bend*(b.t-a.t)*(b.t-a.t);
        const double c=(b.p-a.p).sq()+k*(safe+k/16.);
        const double u=c>1.e-20?bound(.5*(1.+(a.d2-b.d2)/c)):0.;
        if(a.d2+(b.d2-a.d2)*u-u*(1.-u)*c>safe*safe)return false;
        if(b.d2<proof*proof){inside=b.t;return true;}
        if(!depth || !budget){unresolved=true;return false;}
        --budget;
        const auto mid=sample(.5*(a.t+b.t));
        return search(a,mid,depth-1)||search(mid,b,depth-1);
    }
    static bool freeGrip(V a,V b,double bow)
    {
        const double reach=std::max(a.x,b.x)+bow;
        if(reach<Shoulder-Radius-.000001)return true;
        if(a.y*b.y<=0.)return false;
        const double y=std::min(std::abs(a.y),std::abs(b.y));
        // Exclude the far player's butt sensor as well as the grip.
        if(reach>.114)return y-bow>.039;
        if(y-bow>.037001)return true;
        if(y<.034)return false;
        // Upper envelope of the actual flared cheeks (FLARE_Y/H).
        // Project onto (x, y*cos + z*sin). Each elliptic rib is inside
        // its support line; every connecting triangle is inside the
        // segment joining those supports. They decrease in this band.
        // Earlier cheeks fit the first height, later ones the last
        // through x=.135, outside reach. No proxy contact is added.
        const double z=a.z*b.z>0.?std::min(std::abs(a.z),std::abs(b.z)):0.;
        const double slope=std::max(0.,z-.0029)/.0256;
        const double scale=1./std::sqrt(1.+slope*slope);
        // For a projection changing by at least 4*bow, the quadratic
        // bound 4*bow*u*(1-u) cannot dip below the lower endpoint.
        const auto lowAxis=[&](double x,double v)
        {return std::min(x,v)-(std::abs(x-v)<4.*bow?bow:0.);};
        const auto hAt=[&](V p){return (std::abs(p.y)+slope*(std::abs(p.z)-.0029))*scale;};
        const V low{bound(lowAxis(a.x,b.x),BladeAlong,.106),lowAxis(hAt(a),hAt(b)),0.};
        const auto rib=[&](double x,double w,double h)
        {
            return V{x,std::sqrt(w*w+slope*slope*h*h)*scale,0.};
        };
        const V hull[]={rib(BladeAlong,.01597,.00881),rib(.086,.0155,.00934),
                        rib(.097,.01485,.00957),rib(.106,.01431,.00960)};
        constexpr double r=Radius+.00000004;
        for(int i=0;i<3;++i)
        {
            const V v=low-hull[i],edge=hull[i+1]-hull[i];
            if((v-edge*bound(v.dot(edge)/edge.sq())).sq()<=r*r)return false;
        }
        return true;
    }
    bool clear()
    {
        const V b=GripSkin::relative(to,finish.p);
        if(std::abs(b.z)>.011)return false;
        const V a=GripSkin::relative(from,start.p),d=b-a;
        if(std::abs(a.z)>.011||d.sq()>.045*.045||d.sq()<1.e-16)return false;
        const V low=a+d*bound(-a.dot(d)/d.sq());
        if(low.sq()<.082*.082)return false;
        // No face, heel, grip or raised embossing. In this height range
        // a 20 mm sphere approaches below the rolled lip's first bevel.
        Ball end=start;end.fly(Interval);
        if((end.p-finish.p).sq()>1.e-16||(end.v-finish.v).sq()>1.e-14)return false;
        acceleration=start.accel()*(Interval*Interval);
        const V r=start.p-from.p,s=finish.p-to.p;
        const double w=std::sqrt(std::max((from.normal-to.normal).sq(),(from.handle-to.handle).sq()));
        const double g=std::sqrt(acceleration.sq());
        // guardFlight limits rotation to <.045 rad; normalized blend's
        // frame derivatives on [0,1] are bounded by 4w and 25w².
        bend=g+8.*w*(std::sqrt((s-r).sq())+.5*g)+25.*w*w*(std::sqrt(std::max(r.sq(),s.sq()))+.125*g);
        if(std::max(std::abs(a.z),std::abs(b.z))+.125*bend>.0115||bend>.012)return false;
        if(!freeGrip(a,b,.125*bend))return false;
        const Sample A(a,0.),B(b,1.);
        if(A.d2<=Radius*Radius)return false;
        return !search(A,B,12)&&!unresolved;
    }
    bool recover(Ball& b,Trace trace)const
    {
        if(inside<0.)return false;
        // Reproject at each time, so a sliding micron-deep contact
        // cannot escape just because the closest point has moved.
        double lo=0.,hi=inside;
        for(int j=0;j<21;++j)
        {
            const auto m=sample((lo+hi)*.5);
            if(m.d2<Radius*Radius)hi=m.t;else lo=m.t;
        }
        const auto touch=sample(hi);
        return RimContact::resolve(b,start,from,to,trace,touch.q,touch.kind,hi);
    }
};
inline bool guardFlight(Ball& b,const Ball& previous,const Pose& oldHome,const Pose& oldOther,
                        const Pose& home,const Pose& other,Trace now,const RobotTrack* robots=nullptr)
{
    if(std::abs(b.p.y)<1.31)return false;
    const Pose& to=b.p.y>0.?home:other;
    const Pose& from=b.p.y>0.?oldHome:oldOther;
    const double range2=(b.p-to.p).sq();
    if(range2>.145*.145 || (to.p-from.p).sq()>.025*.025 ||
       to.normal.dot(from.normal)<.999 || to.handle.dot(from.handle)<.999)
        return guard(b,home,other,now,false,false,robots);
    RimDetail detail{previous,b,from,to};
    if(range2>=.083*.083&&range2<=.123*.123&&detail.clear())return guard(b,home,other,now,false,true,robots);
    RimContact rim;
    const bool coarse=rim.find(previous,b,from,to);
    // Preserve a confirmed endpoint, including hand/arm priority.
    if(guard(b,home,other,now,coarse&&rim.wood(),false,robots))return true;
    if(coarse)
    {
        Ball freeEnd=previous;
        freeEnd.fly(Interval);
        if((freeEnd.p-b.p).sq()>1.e-16 || (freeEnd.v-b.v).sq()>1.e-14)return false;
        if(rim.apply(b,previous,from,to,now))return true;
    }
    return detail.recover(b,now);
}
