#pragma once
#include <algorithm>
#include <cmath>
#include <queue>
#include <vector>

// A local material-space island on the same particles as the room-air solve.
// SI units throughout. The numeric kernel does not reference the player, UE,
// shaders or scene IDs. It is shared with the captured-grid regression tests.
namespace QFiber
{
enum class Cut { Drape, Sheer, Poplin, Knit, Terry, Wool, Quilt, Linen };

struct Law
{
    float Field;       // propagation radius along the cloth, m
    float Contact;     // fingertip pressure sigma, m
    float Excursion;   // supported hand travel, m
    float Spring;      // finger coupling, N/m
    float Force;       // sliding grip ceiling, N
    float Warp,Weft;   // allowed strain along the two woven axes
    float Shear,Bend;  // relative XPBD compliance, higher is softer
    float Recovery;    // residual support after the authored gravity settle, 1/s^2
    float Drag;        // air / internal dissipation, 1/s
    float Friction;    // dry sliding contact
    float Stroke;      // fraction of fingertip radius per 120 Hz substep
};
inline Law Material(Cut Kind)
{
    // Tuning ranges for these meshes, not measured textile certificates.
    switch(Kind)
    {
    case Cut::Drape:  return {.716f,.053f,.224f, 84.f,6.5f,.060f,.085f,.090f,.65f,15.f,2.83f,.39f,.064f};
    case Cut::Sheer:  return {.541f,.046f,.118f, 39.f,2.2f,.065f,.095f,.145f,.99f,20.f,2.24f,.28f,.064f};
    case Cut::Poplin: return {.232f,.028f,.102f, 56.f,3.2f,.066f,.093f,.2016f,2.021f,33.f,3.48f,.38f,.104f};
    case Cut::Knit:   return {.242f,.034f,.125f, 49.f,4.1f,.144f,.192f,.2961f,1.8705f,29.f,4.36f,.54f,.104f};
    case Cut::Terry:  return {.196f,.031f,.108f, 62.f,4.3f,.114f,.142f,.18422f,.9955f,32.f,4.89f,.61f,.14f};
    case Cut::Wool:   return {.241f,.046f,.093f, 60.f,4.1f,.102f,.140f,.1769f,1.3986f,37.f,4.68f,.56f,.157f};
    case Cut::Quilt:  return {.354f,.051f,.139f,100.f,8.7f,.062f,.091f,.08906f,.4887f,53.f,5.91f,.59f,.14f};
    default:          return {.159f,.025f,.079f, 55.f,3.2f,.065f,.089f,.16128f,1.7415f,36.f,3.66f,.42f,.104f};
    }
}
inline float Sat(float X){return std::clamp(X,0.f,1.f);}
inline float Ease(float X){X=Sat(X);return X*X*(3.f-2.f*X);}
template<class V> inline V Trim(V X,float Limit)
{
    const float L2=X.SizeSquared();
    return L2>Limit*Limit ? X*(Limit/std::sqrt(L2)) : X;
}

struct Hit
{
    int A[3]={-1,-1,-1};
    float B[3]={0,0,0};
    template<class V> V At(const V* X)const
    {
        return X[A[0]]+(X[A[1]]-X[A[0]])*B[1]+(X[A[2]]-X[A[0]])*B[2];
    }
};

template<class V> struct Sheet
{
    V* P;
    V* Prev;
    const V* Rest;
    const float* Weight;
    const float* Inverse;
    int Count,Width;
    float Drift;
    V Lo,Hi;
    bool Guided;
    // Positive / negative identifies the room-facing side. A sheer never
    // borrows space on either side of its surveyed channel.
    int Axis,Out;
};

// Z-yaw contact boxes for installed joinery and a conservative world-space
// hull for movable objects. Half extents are in local space.
template<class V> struct Guard
{
    V Center,Half;
    float C=1.f,S=0.f;
    bool Moving=false;
    V Local(V X)const{return V(X.X*C+X.Y*S,X.Y*C-X.X*S,X.Z);}
    V World(V X)const{return V(X.X*C-X.Y*S,X.X*S+X.Y*C,X.Z);}
    bool Nearby(V P,float Margin)const
    {
        const V R=Local(P-Center);
        return std::abs(R.X)<Half.X+Margin && std::abs(R.Y)<Half.Y+Margin && std::abs(R.Z)<Half.Z+Margin;
    }

    // A vertex may cross a thin obstacle in one substep. Test the entire chord,
    // preserve the tangent component (Coulomb friction), kill incoming momentum.
    // Authored support proxies sometimes contain the rest surface. In those
    // cells keep the fitted support instead of ejecting the cloth out of a bed.
    bool Project(V Rest,V& Next,V& Prev,float Mu,float Skin=.0026f)const
    {
        const V A=Local(Prev-Center),B=Local(Next-Center);
        if(!Moving)
        {
            const V R=Local(Rest-Center);
            const float Gap0=std::max({std::abs(R.X)-Half.X,std::abs(R.Y)-Half.Y,std::abs(R.Z)-Half.Z});
            if(Gap0<=.00004f)return false;
            // Never inject an impulse just because a valid dressed seam
            // already rests closer than the nominal contact thickness.
            Skin=std::min(Skin,.72f*Gap0);
        }
        const V H=Half+V(Skin,Skin,Skin);
        float Entry=0.f,Exit=1.f;
        int Face=-1,Escape=0;
        float Gap=1.e9f;
        bool Inside=true;
        for(int J=0;J<3;++J)
        {
            const float D=H[J]-std::abs(A[J]);
            if(D<Gap){Gap=D;Escape=J;}
            Inside=Inside && D>0.f;
            if((A[J]>=H[J] && B[J]>=H[J])||(A[J]<=-H[J] && B[J]<=-H[J]))return false;
            const float Step=B[J]-A[J];
            if(std::abs(Step)<1.e-9f)continue;
            const float U=(-H[J]-A[J])/Step,W=(H[J]-A[J])/Step;
            const float First=std::min(U,W);
            if(First>=Entry){Entry=First;Face=J;}
            Exit=std::min(Exit,std::max(U,W));
            if(Entry>Exit)return false;
        }
        if(Inside)
        {
            Face=Escape;
            if(std::abs(B[Face])>=H[Face] && A[Face]*B[Face]>=0.f)return false;
        }
        if(Face<0)return false;
        const float Dir=A[Face]<0.f ? -1.f : 1.f;
        V Tangent=B-A;
        Tangent[Face]=0.f;
        const float Normal=std::max(0.f,H[Face]-Dir*B[Face]);
        const float Loss=std::min(1.f,Mu*Normal/std::max(.000001f,Tangent.Size()));
        const V Slide=Tangent*(1.f-Loss);
        V Out=A+Slide;
        Out[Face]=Dir*(H[Face]+.00001f);
        Next=Center+World(Out);
        Prev=Next-World(Slide);
        return true;
    }
};

template<class V> class Pinch
{
    static constexpr float H=1.f/120.f;
    struct Node
    {
        float Inv=0.f,Influence=0.f,W=0.f,Dist=1.e6f;
        V Air=V(0,0,0);
        int Hits=0,Next=-1;
        float Gap[2]={1.f,1.f};
        V Normal[2]={V(0,0,0),V(0,0,0)};
    };
    struct Thread
    {
        int A,B;
        float Rest,Alpha,Limit,Lambda;
    };
    struct Wave
    {
        int Id; float Dist;
        bool operator<(const Wave& Other)const{return Dist>Other.Dist;}
    };
    std::vector<Node> Points;
    std::vector<int> Zone,Pad,Buckets;
    static constexpr int Side=44;
    int Depth=0;
    int Cell(float V0,int A)const
    {
        return int(std::floor((V0-Origin[A])*(.5f*Side/Tune.Field)+Side*.5f));
    }
    std::vector<Thread> Links;
    std::vector<Guard<V>> Nearby;
    struct Candidate { int Vertex,Box; };
    std::vector<Candidate> Candidates;
    bool Refit=false;
    Law Tune=Material(Cut::Poplin);
    Hit Pick;
    V Origin=V(0,0,0),Wanted=V(0,0,0),Driver=V(0,0,0),Offset=V(0,0,0);
    V Approach=V(0,0,1),Last=V(0,0,0);
    float WeightInv=0.f,Most=0.f,Authority=1.f;
    bool Active=false,Held=false,Pending=false;
    float Tail=0.f;
    static constexpr float Duration=1.62f;

    V Mean(const Sheet<V>& G,bool RestOnly)const
    {
        // Subtract before accumulating to retain millimetres at house scale.
        const V Base=G.Rest[Pad.front()];
        V S(0,0,0);
        for(int I:Pad)S+=((RestOnly?G.Rest[I]:G.P[I])-Base)*Points[I].W;
        return Base+S;
    }
    void BuildPatch(const Sheet<V>& G)
    {
        // Dijkstra over material neighbours: a nearby fold across a gap must
        // NOT move as if it were in the fingers. Reuse the same material
        // indices when the carriage later redistributes the pleats.
        std::priority_queue<Wave> Heap;
        auto Visit=[&](int I,float D)
        {
            if(D>=Tune.Field || D>=Points[I].Dist)return;
            Points[I].Dist=D;
            Heap.push({I,D});
        };
        for(int K=0;K<3;++K)Visit(Pick.A[K],(G.Rest[Pick.A[K]]-Origin).Size());
        float Nearest=Tune.Field;
        while(!Heap.empty())
        {
            const Wave Pop=Heap.top();Heap.pop();
            const int I=Pop.Id;
            Node& N=Points[I];
            if(Pop.Dist>N.Dist)continue;
            const float Mobility=G.Weight[I];
            if(Mobility>.001f && G.Inverse[I]>0.f)
            {
                const float Soft=Ease((Tune.Field-N.Dist)/(.42f*Tune.Field));
                N.Influence=Soft*std::sqrt(Sat(Mobility*5.5f));
                N.Inv=G.Inverse[I]*Soft;
                if(N.Inv>.0001f)
                {
                    Zone.push_back(I);
                    Nearest=std::min(Nearest,N.Dist);
                }
                else N.Inv=0.f;
            }
            const int U=I%G.Width;
            for(int Y=-1;Y<=1;++Y)for(int X=-1;X<=1;++X)
            {
                const int J=I+X+Y*G.Width;
                if(J<0||J>=G.Count||J==I||U+X<0||U+X>=G.Width)continue;
                if(Points[J].Dist<=N.Dist)continue;
                Visit(J,N.Dist+(G.Rest[I]-G.Rest[J]).Size());
            }
        }
        if(Nearest>std::max(.072f,Tune.Contact*1.98f))return;
        float Sum=0.f;
        const float Sigma=Tune.Contact;
        for(int I:Zone)
        {
            Node& N=Points[I];
            const float D=(N.Dist-Nearest*.62f)/Sigma;
            if(D>2.38f)continue;
            // Integrate pressure over the represented patch area. Avoid
            // over-weighting tiny triangles on the return side of a pleat.
            const float Mass=std::clamp(G.Weight[I]/G.Inverse[I],.000035f,.0014f);
            N.W=std::exp(-.5f*D*D)*Mass*N.Influence;
            Sum+=N.W;Pad.push_back(I);
        }
        if(Sum<1.e-9f){Pad.clear();return;}
        for(int I:Pad)
        {
            auto& N=Points[I];N.W/=Sum;
            WeightInv+=N.W*N.W*N.Inv;
            Most=std::max(Most,N.W*N.Inv);
        }
    }

    void ThreadPatch(const Sheet<V>& G)
    {
        std::sort(Zone.begin(),Zone.end());
        Links.reserve(Zone.size()*6);
        for(int I:Zone)
        {
            auto Join=[&](int X,int Y,float Soft,float Cap)
            {
                const int U=I%G.Width+X,J=I+X+Y*G.Width;
                if(U<0 || U>=G.Width || J<0 || J>=G.Count)return;
                if(Points[J].Inv>0.f && J<I)return;
                const float Sum=Points[I].Inv+Points[J].Inv;
                const float L=(G.Rest[I]-G.Rest[J]).Size();
                if(L>.00002f)Links.push_back({I,J,L,Soft*Sum,Cap,0.f});
            };
            for(int S:{-1,1})
            {
                Join(S,0,Tune.Weft*.055f,Tune.Weft);
                Join(0,S,Tune.Warp*.033f,Tune.Warp);
                Join(S,1,Tune.Shear,0.f);
                Join(S,-1,Tune.Shear,0.f);
                Join(S*2,0,Tune.Bend,0.f);
                Join(0,S*2,Tune.Bend*.84f,0.f);
            }
        }
    }

    // Short-range shear allows the bias to drape. Second neighbours store
    // crease memory. A separate unilateral pass resists excessive yarn stretch
    // without enforcing a brittle lower bound on folding/compression.
    void Solve(Thread& E,V* P,bool Limit)
    {
        if(Limit && E.Limit<=0.f)return;
        const V Gap=P[E.A]-P[E.B];
        const float Q=Gap.SizeSquared();
        const float Length=Limit ? E.Rest*(1.f+E.Limit*.76f) : E.Rest;
        if((Limit && Q<=Length*Length)||Q<1.e-13f)return;
        const float L=std::sqrt(Q);
        float A=Points[E.A].Inv,B=Points[E.B].Inv;
        const float Alpha=Limit?0.f:E.Alpha;
        const float DL=((Length-L)-Alpha*E.Lambda)/(A+B+Alpha);
        if(!Limit)E.Lambda+=DL;
        const V D=Gap*(DL/L);
        P[E.A]+=D*A;P[E.B]-=D*B;
    }
    void Grip(const Sheet<V>& G,V& Lambda)
    {
        const V C=Mean(G,false)-Mean(G,true)-Offset-Driver;
        const float Alpha=1.f/(Tune.Spring*H*H);
        const float MaxImpulse=std::min(Tune.Force*H*H,Tune.Contact*Tune.Stroke*Authority/Most);
        const V Next=Trim(Lambda-(C+Lambda*Alpha)*(1.f/(WeightInv+Alpha)),MaxImpulse);
        const V Diff=Next-Lambda;
        Lambda=Next;
        for(int I:Pad)G.P[I]+=Diff*(Points[I].W*Points[I].Inv);
    }
    void Support(const Sheet<V>& G,float Blend,bool Collision)
    {
        for(int I:Zone)
        {
            Node& N=Points[I];
            const V R=G.Rest[I];
            V X=G.P[I]-R;
            const float Base=G.Drift*G.Weight[I];
            const float Freedom=N.Influence*Blend;
            X=Trim(X,Base+Tune.Excursion*Freedom);
            if(G.Guided)
            {
                // Keep the surveyed head track, sill and adjacent leaf limits.
                // Only the opaque main curtain may billow into the room.
                const int Cross=1-G.Axis;
                const float Room=.132f*Freedom;
                const float Tiny=.013f;
                X[Cross]=std::clamp(X[Cross],-Tiny-(G.Out<0?Room:0.f),Tiny+(G.Out>0?Room:0.f));
                X.Z=std::max(X.Z,-.009f);
                for(int J=0;J<3;++J)
                {
                    const float Lo=G.Lo[J]-((J==Cross && G.Out<0)?Room:0.f);
                    const float Hi=G.Hi[J]+((J==Cross && G.Out>0)?Room:0.f);
                    X[J]=std::clamp(R[J]+X[J],Lo,Hi)-R[J];
                }
            }
            else
            {
                // A hand can lift a face from its backing, not press it
                // through the filling, opposing sleeve or bathroom rail.
                const float Dot=X|Approach;
                const float Slack=std::max(.003f,Base*.71f);
                if(Dot < -Slack)X+=Approach*(-Slack-Dot);
                for(int K=0;K<2;++K)if(N.Gap[K]<1.f)
                {
                    const float Exceeded=(N.Normal[K]|X)-N.Gap[K];
                    if(Exceeded>0.f){X-=N.Normal[K]*Exceeded;N.Hits=1;}
                }
            }
            G.P[I]=R+X;
        }
        if(!Collision)return;
        for(const auto& C:Candidates)
        {
            const int I=C.Vertex;
            if(Nearby[C.Box].Project(G.Rest[I],G.P[I],G.Prev[I],Tune.Friction))Points[I].Hits=1;
        }
    }

    // Every allowed yarn-length ball is convex. Find a feasible interpolation
    // analytically, even when an input packet is faster than the elastic solve.
    // Reduce finger authority on the NEXT step instead of building up pressure
    // against an immovable obstacle. Clamp the velocity history as well.
    void LimitStrain(const Sheet<V>& G)
    {
        float Keep=1.f;
        for(const auto& E:Links)
        {
            if(E.Limit<=0.f)continue;
            const V B=G.P[E.A]-G.P[E.B];
            const float Bound=E.Rest*(1.f+E.Limit*.985f);
            if(B.SizeSquared()<=Bound*Bound)continue;
            const V A=(Points[E.A].Inv>0.f?G.Rest[E.A]:G.P[E.A])-
                      (Points[E.B].Inv>0.f?G.Rest[E.B]:G.P[E.B]);
            const V T=B-A;
            const float Length2=T.SizeSquared();
            const float Margin=Bound*Bound-A.SizeSquared();
            if(Margin<=0.f || Length2<1.e-16f)continue;
            const float D=A|T;
            const float Root=std::sqrt(D*D+Margin*Length2);
            const float Scale=D>0.f?Margin/(Root+D):(Root-D)/Length2;
            Keep=std::min(Keep,Scale);
        }
        if(Keep<1.f)
        {
            Keep*=.995f;
            for(int I:Zone)
            {
                G.P[I]=G.Rest[I]+(G.P[I]-G.Rest[I])*Keep;
                G.Prev[I]=G.Rest[I]+(G.Prev[I]-G.Rest[I])*Keep;
            }
            Authority=std::max(.06f,Authority*std::max(.31f,Keep*.91f));
        }
        else Authority=std::min(1.f,Authority+.018f);
    }

    void Substep(const Sheet<V>& G,bool Pull)
    {
        if(!Held)Tail=std::max(0.f,Tail-H);
        const float Blend=Held?1.f:Ease(Tail/.58f);
        // Soft, velocity-limited pointer. A network packet covering 40 cm
        // never creates 40 cm / dt of virtual launch velocity.
        const V Request=Trim(Wanted-(Pick.At(G.Rest)-Origin),Tune.Excursion);
        Driver+=Trim((Request-Driver)*(1.f-std::exp(-41.f*H)),2.1f*H);
        const float Loss=std::exp(-H*(Tune.Drag+(Held?0.f:1.43f+5.f*(1.f-Blend))));
        for(int I:Zone)
        {
            const Node& N=Points[I];
            const V R=G.Rest[I];
            // Rest already includes the full static gravity solve. Apply
            // weight only to newly unsupported (lifted or gathered) cloth.
            const float Lift=std::max(0.f,G.P[I].Z-R.Z);
            const float Sag=.114f+std::min(2.6f,Lift*26.f);
            const float Spring=Tune.Recovery+(1.f-N.Influence)*47.f;
            const V A=(R-G.P[I])*Spring+N.Air-V(0,0,Sag*std::max(N.Influence,G.Weight[I]));
            const V VDt=Trim(G.P[I]-G.Prev[I],H*2.8f)*(Loss*(.84f+.16f*N.Influence));
            G.Prev[I]=G.P[I];
            G.P[I]+=VDt+A*(H*H);
        }
        for(auto& E:Links)E.Lambda=0.f;
        V Lambda(0,0,0);
        for(int K=0;K<6;++K)
        {
            if(Pull)Grip(G,Lambda);
            if(K%2==0)for(auto& E:Links)Solve(E,G.P,false);
            else for(auto I=Links.rbegin();I!=Links.rend();++I)Solve(*I,G.P,false);
            Support(G,Blend,K==2||K==5);
        }
        // Post-project over tension-only links. The last projection is
        // always contact so two constraints cannot push a point past a wall.
        for(int K=0;K<4;++K)
        {
            if(K%2==0)for(auto& E:Links)Solve(E,G.P,true);
            else for(auto I=Links.rbegin();I!=Links.rend();++I)Solve(*I,G.P,true);
            Support(G,Blend,K==3);
        }
        LimitStrain(G);
        Force=Pull?std::min(Tune.Force,Tune.Spring*(Driver+Offset-(Mean(G,false)-Mean(G,true))).Size()):0.f;
    }

public:
    V Position=V(0,0,0);
    float Force=0.f,Travel=0.f,Peak=0.f,Rub=0.f;
    int Contacts=0;
    bool Live()const{return Active;}
    bool Holding()const{return Held;}
    bool Owns(int Id)const{return Active && Points[Id].Inv>0.f;}
    int Particles()const{return int(Zone.size());}
    int Threads()const{return int(Links.size());}
    void Air(int I,V Wind){Points[I].Air=Wind;}
    void Request(V Delta)
    {
        if(!Held)return;
        Pending=(Delta-Wanted).SizeSquared()>1.e-7f;
        Wanted=Delta;
    }
    void Release(bool Confirm=true){Held=false;Pending=Pending && Confirm;}
    void End(const Sheet<V>& G)
    {
        // Convert the remaining 120-Hz Verlet history back to 60 Hz. Never
        // inherit a stale throw when a panel is picked twice in one frame.
        if(Active)for(int I:Zone)
            G.Prev[I]=G.P[I]-Trim(G.P[I]-G.Prev[I],.012f)*2.f;
        *this=Pinch<V>();
    }
    bool Begin(const Sheet<V>& G,Cut Kind,const Hit& Triangle,V TowardEye)
    {
        End(G);
        if(G.Count<=0||G.Width<=1||G.Count%G.Width)return false;
        for(int I:Triangle.A)if(I<0 || I>=G.Count)return false;
        Tune=Material(Kind);
        Pick=Triangle;Origin=Pick.At(G.Rest);
        Approach=TowardEye.GetSafeNormal();
        Points.resize(G.Count);
        BuildPatch(G);
        if(Pad.empty()){End(G);return false;}
        // A stitched piping vertex itself is fixed. On an edge pick, track the
        // closest adjacent mobile knot for force and audio, never that seam.
        float FreeHit=0.f;
        for(int K=0;K<3;++K)FreeHit+=Pick.B[K]*Points[Pick.A[K]].Influence;
        if(FreeHit<.012f)
        {
            int Best=Pad.front();
            auto Cost=[&](int I){return Points[I].Dist+.017f*(1.f-Points[I].Influence);};
            for(int I:Pad)if(Cost(I)<Cost(Best))Best=I;
            Pick=Hit{{Best,Best,Best},{1.f,0.f,0.f}};
            Origin=G.Rest[Best];
        }
        ThreadPatch(G);
        if(!G.Guided)
        {
            for(int I=1;I<3;++I)if(std::abs(Approach[I])>std::abs(Approach[Depth]))Depth=I;
            Buckets.assign(Side*Side,-1);
            const int U=(Depth+1)%3,W=(Depth+2)%3;
            for(int I:Zone)
            {
                const int X=std::clamp(Cell(G.Rest[I][U],U),0,Side-1);
                const int Y=std::clamp(Cell(G.Rest[I][W],W),0,Side-1);
                Points[I].Next=Buckets[Y*Side+X];
                Buckets[Y*Side+X]=I;
            }
        }
        Offset=Mean(G,false)-Mean(G,true);
        Position=Last=Pick.At(G.P);
        for(int I:Zone)G.Prev[I]=G.P[I]-(G.P[I]-G.Prev[I])*.5f;
        Tail=Duration;
        Active=Held=true;
        return true;
    }
    // At capture, bucket the active material coordinates in the dominant
    // viewing plane. Nearby clothing, the other side of a towel and opposing
    // sleeve faces supply unilateral tangent planes. Keep their measured gap
    // rather than modelling a whole garment as an opaque bounding box.
    bool NearLayer(V Lo,V Hi)const
    {
        if(!Active || Buckets.empty())return false;
        const float Margin=Tune.Excursion+Tune.Field+.024f;
        for(int A=0;A<3;++A)
            if(Origin[A]<Lo[A]-Margin || Origin[A]>Hi[A]+Margin)return false;
        return true;
    }
    void Layer(const Sheet<V>& G,const V* Face,int Count,int Width,bool Same)
    {
        if(Buckets.empty() || Width<2)return;
        const int U=(Depth+1)%3,W=(Depth+2)%3;
        auto Fit=[&](int I,int J,int K)
        {
            const V A=Face[I],B=Face[J],C=Face[K];
            const int X0=std::max(0,Cell(std::min({A[U],B[U],C[U]}),U));
            const int X1=std::min(Side-1,Cell(std::max({A[U],B[U],C[U]}),U));
            if(X1<X0)return;
            const int Y0=std::max(0,Cell(std::min({A[W],B[W],C[W]}),W));
            const int Y1=std::min(Side-1,Cell(std::max({A[W],B[W],C[W]}),W));
            if(Y1<Y0)return;
            const V E=B-A,F=C-A;
            const V Normal=V::CrossProduct(E,F);
            const float Det=Normal[Depth];
            if(std::abs(Det)<1.e-10f || Det*Det<.093f*Normal.SizeSquared())return;
            const V Unit=Normal/std::sqrt(Normal.SizeSquared());
            for(int Y=Y0;Y<=Y1;++Y)for(int X=X0;X<=X1;++X)
            {
                for(int ID=Buckets[Y*Side+X];ID>=0;ID=Points[ID].Next)
                {
                    if(Same && std::abs(I/Width-ID/Width)<=3 && std::abs(I%Width-ID%Width)<=3)continue;
                    const V D=G.Rest[ID]-A;
                    const float S=(D[U]*F[W]-D[W]*F[U])/Det;
                    if(S<-.0002f || S>1.0002f)continue;
                    const float T=(E[U]*D[W]-E[W]*D[U])/Det;
                    if(T<-.0002f || T+S>1.0002f)continue;
                    const float SignedOffset=-(D|Unit);
                    const float Gap=std::abs(SignedOffset);
                    if(Gap<.0003f || Gap>Tune.Excursion+G.Drift)continue;
                    auto& N=Points[ID];
                    const int Dir=SignedOffset*Unit[Depth]>0.f?1:0;
                    const float Stop=std::max(0.f,Gap*(Same?.44f:.87f)-.0012f);
                    if(Stop>=N.Gap[Dir])continue;
                    N.Gap[Dir]=Stop;
                    N.Normal[Dir]=SignedOffset>0.f?Unit:-Unit;
                }
            }
        };
        for(int I=0;I<Count-Width;++I)if(I%Width!=Width-1)
        {
            Fit(I,I+1,I+Width+1);Fit(I,I+Width+1,I+Width);
        }
    }
    void Prepare(const Sheet<V>& G)
    {
        // Refit in the co-moving frame after a rail change. No mass, UV or
        // barycentric weight changes when glides redistribute their pitch.
        if(G.Guided)for(auto& E:Links)E.Rest=(G.Rest[E.A]-G.Rest[E.B]).Size();
        Position=Pick.At(G.P);
        Nearby.clear();
        Candidates.clear();
        Refit=true;
    }
    void Obstacle(const Guard<V>& B)
    {
        if(Active && B.Nearby(Position,Tune.Field+Tune.Excursion+.025f))Nearby.push_back(B);
    }
    void Advance(const Sheet<V>& G)
    {
        if(!Active)return;
        if(Refit)
        {
            // Cull by each knot's reachable sphere once per input snapshot,
            // not once per constraint iteration. Keep substeps allocation-free.
            for(int J=0;J<int(Nearby.size());++J)
            {
                const auto& Box=Nearby[J];
                for(int I:Zone)
                {
                    const float Radius=G.Drift*G.Weight[I]+Tune.Excursion*Points[I].Influence+.003f;
                    if(!Box.Nearby(G.Rest[I],Radius))continue;
                    if(!Box.Moving && Box.Nearby(G.Rest[I],0.f))continue;
                    Candidates.push_back({I,J});
                }
            }
            Refit=false;
        }
        for(int I:Zone)Points[I].Hits=0;
        const bool Pull=Held||Pending;
        Pending=false;
        Substep(G,Pull);Substep(G,Pull);
        Peak=0.f;Contacts=0;
        for(const auto& E:Links)if(E.Limit>0.f)
            Peak=std::max(Peak,(G.P[E.A]-G.P[E.B]).Size()/E.Rest-1.f);
        for(int I:Zone)Contacts+=Points[I].Hits;
        Position=Pick.At(G.P);
        Travel=(Position-Pick.At(G.Rest)).Size();
        const float Speed=(Position-Last).Size()*60.f;
        const float Friction=Sat(Speed*2.04f)*(.49f+.51f*Sat(Force/Tune.Force));
        Rub+=(Friction-Rub)*(Friction>Rub?.42f:.18f);
        Last=Position;
        if(Tail<=0.f)End(G);
    }
};
}
