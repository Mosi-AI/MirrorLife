#pragma once
#include "QilanSpindrift.h"

// Rigid-body support and contact imprints, in metres. The sole detector,
// stride and footstep history are deliberately separate from this writer.
namespace QFreight
{
    using QSnow::Bed;
    using QSnow::Sqr;
    using QSnow::Unit;
    using QSnow::Ramp;

    struct Point
    {
        double X=0.,Y=0.,Z=0.;
        Point operator-(Point Q)const{return {X-Q.X,Y-Q.Y,Z-Q.Z};}
        double Length2()const{return X*X+Y*Y+Z*Z;}
        double Dot(Point p)const{return X*p.X+Y*p.Y+Z*p.Z;}
        Point Cross(Point p)const{return {Y*p.Z-Z*p.Y,Z*p.X-X*p.Z,X*p.Y-Y*p.X};}
    };
    struct Pose
    {
        Point At,Up,Side;
        double Kg=0.;
        // Map one real low point into its previous body pose. Sliding
        // and yaw then sweep the same base, not an axis-aligned prism.
        Point Back(Point q,const Pose& Prev)const
        {
            const Point d=q-At,b=Prev.Up.Cross(Prev.Side);
            const double x=d.Dot(Side),y=d.Dot(Up.Cross(Side)),z=d.Dot(Up);
            return {Prev.At.X+x*Prev.Side.X+y*b.X+z*Prev.Up.X,
                    Prev.At.Y+x*Prev.Side.Y+y*b.Y+z*Prev.Up.Y,
                    Prev.At.Z+x*Prev.Side.Z+y*b.Z+z*Prev.Up.Z};
        }
        double Turn2(const Pose& V)const{return (Up-V.Up).Length2()+(Side-V.Side).Length2();}
    };
    struct Top
    {
        double Z=-1.e3;
        Bed Kind=Bed::None;
    };
    struct Deck
    {
        // One winter-only, invisible Chaos contact grid. It follows the
        // existing winter mesh, not the lower growing medium in rainroof.
        static constexpr int W=182,H=229;
        static constexpr double X0=13.06,Y0=16.85,D=.080,Seat=.00227;
        static constexpr double Low=-.086;
        std::array<float,W*H> Z{};
        std::array<std::uint8_t,W*H> Open{};
        // Keep the broad grass at 80 mm. Only refine the shovelled shoulder
        // where the two authored sheets overlap and roll down to the path.
        static constexpr int N=3,S=N+1,Wide=(W-1)*N+1,Tall=(H-1)*N+1;
        static constexpr double Pitch=D/N;
        using Cell=std::array<float,S*S>;
        std::array<std::uint16_t,W*H> Sub{};
        std::vector<Cell> Detail;
        static void Shoulder(std::vector<float>& Height)
        {
            // Arc index and centreline mm on grounds.snowdrift(LAWNPTS).
            // Knots are recovered from the authored strip, not the camera.
            static constexpr int Arc[][3]={
                {0,14024,17265},{1,13944,17273},{2,13865,17292},{3,13790,17322},{4,13720,17363},{5,13656,17413},
                {6,13600,17472},{7,13553,17537},{8,13516,17610},{9,13489,17686},{10,13474,17766},{11,13469,17846},
                {64,13472,22146},{108,13470,25715},{144,13473,28635},{179,13469,31474},{199,13470,33096},{200,13474,33177},
                {201,13484,33258},{202,13504,33336},{203,13535,33411},{204,13576,33481},{205,13628,33543},{206,13686,33599},
                {207,13751,33648},{208,13822,33687},{211,14041,33794},{212,14116,33823},{216,14427,33916},{217,14505,33937},
                {222,14903,34015},{228,15385,34086},{234,15867,34149},{239,16269,34206},{245,16750,34279},{255,17551,34406},
                {260,17952,34468},{266,18434,34535},{271,18837,34583},{276,19241,34621},{281,19646,34645},{286,20051,34654},
                {291,20457,34645},{295,20780,34623},{296,20861,34617},{301,21264,34570},{306,21664,34503},{311,22060,34414},
                {312,22138,34394},{317,22528,34282},{321,22834,34174},{322,22910,34147},{327,23284,33989},{328,23358,33955},
                {333,23719,33772},{338,24068,33565},{343,24403,33336},{344,24469,33288},{349,24784,33034},{350,24845,32980},
                {355,25139,32700},{360,25410,32399},{361,25461,32336},{365,25654,32075},{366,25701,32009},{371,25906,31659},
                {372,25941,31586},{376,26070,31288},{377,26095,31211},{381,26181,30898},{382,26196,30819},{386,26231,30496},
                {387,26233,30415},{391,26218,30091},{392,26210,30010},{397,26145,29610},{402,26056,29214},{408,25942,28741},
                {413,25856,28345},{417,25806,28024},{418,25795,27944},{422,25781,27620},{423,25780,27539},{428,25815,27135},
                {433,25894,26737},{438,26007,26347},{443,26145,25966},{444,26174,25890},{449,26329,25515},{460,26690,24700},
                {465,26849,24326},{470,26993,23947},{471,27021,23871},{476,27136,23482},{477,27153,23403},{480,27196,23163},
                {481,27210,23083},{482,27217,23003},{485,27223,22759},{486,27223,22678},{487,27214,22598},{490,27172,22358},
                {491,27154,22279},{492,27128,22203},{495,27040,21975},{496,27006,21902},{500,26845,21620},{501,26802,21552},
                {506,26560,21226},{511,26296,20919},{517,25961,20565},{528,25337,19928},{534,25007,19570},{544,24471,18961},
                {549,24194,18665},{550,24137,18607},{554,23899,18387},{555,23837,18334},{559,23577,18140},{560,23509,18096},
                {564,23223,17942},{565,23150,17909},{569,22845,17797},{570,22767,17774},{574,22451,17701},{575,22371,17686},
                {580,21969,17635},{585,21564,17614},{590,21158,17617},{591,21077,17619},{596,20672,17642},{601,20268,17678},
                {607,19785,17731},{617,18979,17829},{623,18495,17879},{627,18172,17902},{632,17766,17915},{633,17685,17915},
                {638,17280,17903},{643,16876,17866},{649,16396,17787},{655,15922,17676},{667,14982,17423},{672,14587,17331},
                {673,14508,17316},{677,14186,17270},{678,14106,17263},{679,14024,17265},
            };
            struct Node {double X,Y,R,B,H;};
            const auto Fill=[&](Point a,Point b,Point c)
            {
                const auto p=b-a,q=c-a;
                const double det=p.X*q.Y-p.Y*q.X;
                if(std::abs(det)<1.e-10)return;
                const int left=std::max(0,int(std::ceil((std::min({a.X,b.X,c.X})-X0)/Pitch)));
                const int right=std::min(Wide-1,int((std::max({a.X,b.X,c.X})-X0)/Pitch));
                const int top=std::max(0,int(std::ceil((std::min({a.Y,b.Y,c.Y})-Y0)/Pitch)));
                const int bottom=std::min(Tall-1,int((std::max({a.Y,b.Y,c.Y})-Y0)/Pitch));
                for(int j=top;j<=bottom;++j)for(int i=left;i<=right;++i)
                {
                    const double x=X0+i*Pitch-a.X,y=Y0+j*Pitch-a.Y;
                    const double u=(x*q.Y-y*q.X)/det,t=(y*p.X-x*p.Y)/det;
                    if(u<-.00001 || t<-.00001 || u+t>1.00001)continue;
                    auto& h=Height[i+Wide*j];
                    h=std::max(h,float(a.Z+u*p.Z+t*q.Z-Seat));
                }
            };
            std::array<Node,679> Guide;
            int segment=1;
            for(int k=0;k<679;++k)
            {
                if(Arc[segment][0]<k)++segment;
                const auto& a=Arc[segment-1];
                const auto& b=Arc[segment];
                const double t=double(k-a[0])/(b[0]-a[0]);
                const double v=6.283185307179586*k/679.;
                Guide[k]={.001*(a[1]+t*(b[1]-a[1])),.001*(a[2]+t*(b[2]-a[2])),
                    .274*(.72+.19*std::sin(13.*v+41.)+.16*std::cos(26.*v)+.062*std::cos(71.*v+41.)),
                    .021*std::cos(27.*v)+.023*std::sin(13.*v),
                    .034+.016*std::cos(17.*v)+.007*std::sin(63.*v)+.009*std::sin(7.*v)};
            }
            std::array<Point,11> prev{},line{};
            for(int i=0;i<=679;++i)
            {
                const auto& p=Guide[i%679];
                const auto& a=Guide[(i+678)%679];
                const auto& b=Guide[(i+1)%679];
                const double dx=b.X-a.X,dy=b.Y-a.Y,length=std::sqrt(dx*dx+dy*dy);
                for(int j=0;j<=10;++j)
                {
                    const double s=j*.2-1.,d=(p.B+s*p.R)/length;
                    line[j]={p.X-dy*d,p.Y+dx*d,-.047+p.H*(1.-s*s)-.064*Sqr(s*s)};
                    if(i && j)
                    {
                        Fill(prev[j-1],prev[j],line[j]);
                        Fill(prev[j-1],line[j],line[j-1]);
                    }
                }
                prev=line;
            }
        }
        // The authored rolled edge has a jittered first row, so its
        // height can be several mm away from the analytic bank formula.
        // Pin only outliers, sampled from the two actual WinterTurf parts.
        // Values are 26.667 mm grid indices and world support heights (mm).
        static float Seam(int id,float guess)
        {
            static_assert(Wide==544 && Tall==685);
            struct Knot {int Index,MM;};
            static constexpr Knot Pin[]={
                // ARC-PIN-BEGIN
                {10945,0},{10946,-4},{11494,-6},{11495,-11},{11496,-19},{12042,-12},{12043,-18},{12044,-17},
                {12587,5},{12588,1},{12591,-16},{13140,-33},{13684,-1},{13685,-16},{13687,-29},{14231,-6},
                {14232,-13},{14781,-17},{16100,-10},{16101,-12},{16105,-13},{16106,-14},{16107,-18},{16655,-10},
                {16662,-18},{16663,-23},{17207,2},{17208,-3},{17212,-12},{17213,-15},{17214,-17},{17215,-23},
                {17759,8},{17760,-7},{18308,-1},{18856,-3},{19189,-88},{19198,-88},{19199,-90},{19405,-7},
                {19406,-18},{19710,-8},{19714,-13},{19715,-14},{19716,-13},{19733,-54},{19743,-57},{19744,-50},
                {20144,-13},{20259,7},{20260,8},{20261,4},{20341,-27},{20885,7},{20886,3},{21414,-13},
                {21415,5},{21416,6},{21417,7},{21418,6},{21419,7},{21959,9},{26672,-16},{27216,-16},
                {28142,0},{28687,5},{28848,-18},{29778,-5},{30323,9},{31413,10},{31567,-26},{31958,6},
                {31959,-6},{32111,-26},{32112,-6},{32503,8},{34139,4},{34684,2},{35229,2},{36464,-20},
                {42314,-13},{43403,-22},{43949,-22},{47218,-18},{47763,-19},{49398,-25},{51577,-13},{54301,-1},
                {54302,-22},{60295,7},{60840,6},{62475,0},{63020,-11},{66289,-6},{66834,-10},{82160,-12},
                {88632,4},{90864,-7},{92446,-5},{92991,-13},{93039,-21},{93535,4},{93583,-17},{93584,7},
                {94080,-3},{94127,-24},{94625,-10},{95714,-1},{96303,-24},{96847,-24},{96848,5},{97391,-24},
                {97392,5},{97935,-24},{97936,5},{98479,-23},{98480,5},{99023,-17},{99567,-17},{100112,-7},
                {100656,-8},{102794,-8},{107184,-4},{107694,-18},{107728,-5},{109360,-5},{109904,-4},{110991,-23},
                {111535,-23},{111536,7},{112080,-4},{113168,-6},{113712,-8},{114256,-7},{114800,-7},{115887,-22},
                {116431,-19},{116432,7},{116975,-18},{116976,9},{117519,-21},{117520,9},{118063,-23},{118064,5},
                {119695,-21},{119696,6},{120215,-64},{120239,-21},{120240,8},{120759,-60},{120760,-88},{120783,-17},
                {120784,5},{121328,-4},{121872,-8},{122416,-11},{124592,-11},{126224,-7},{128919,-58},{129463,-65},
                {129464,-88},{132182,-54},{132726,-55},{132727,-89},{138736,-14},{139280,-13},{139824,-14},{140368,-16},
                {142508,-11},{145770,-11},{155555,-14},{156642,-14},{157186,-21},{157776,-16},{158273,-14},{159360,-13},
                {159904,-23},{163165,-14},{163216,-27},{163708,-15},{163709,-23},{165883,-20},{168057,-16},{169744,-25},
                {174580,-21},{195307,-88},{195851,-87},{195852,-56},{198026,-87},{198571,-62},{205028,-44},{205572,-58},
                {205573,-88},{206116,-67},{206117,-87},{208368,-4},{211088,-8},{211550,-16},{211632,-6},{212094,-16},
                {212176,2},{213807,-9},{213808,1},{214352,1},{215984,-3},{218160,-3},{218704,-6},{219248,-6},
                {219792,-7},{220336,-5},{220880,-5},{222511,-13},{222512,2},{223056,3},{224687,-23},{224688,-6},
                {225231,-23},{225232,1},{227408,-5},{227952,-4},{228496,-6},{229040,-10},{229502,-5},{229583,-22},
                {230127,-22},{230128,8},{230672,5},{232223,-8},{232303,-22},{232304,5},{232767,-4},{232848,5},
                {233392,-7},{233936,-8},{234480,-9},{235024,-6},{235567,-23},{235568,4},{236112,-4},{236655,-22},
                {237200,5},{237744,-9},{238288,-10},{238753,2},{239920,-11},{241474,-8},{241551,-27},{241552,-12},
                {242096,-2},{243728,-10},{244195,-4},{249168,-12},{250800,-13},{251344,-15},{282285,-14},{282829,-16},
                {283373,-18},{285072,-21},{288336,-21},{289898,-24},{290512,-21},{292687,-23},{294319,-24},{296495,-23},
                {297039,-23},{298597,-17},{299684,-16},{300847,-24},{301391,-22},{303023,-21},{305743,-20},{306287,-20},
                {306831,-21},{308463,-23},{308464,-4},{309008,-4},{313359,-21},{313904,-2},{315535,-21},{316080,0},
                {317168,-13},{319887,-18},{319888,1},{321520,-9},{325218,-2},{325761,-4},{326304,-15},{327390,-7},
                {327933,-14},{329018,-1},{329560,7},{329561,-9},{329563,-21},{330105,-17},{331733,1},{332276,-7},
                {333904,0},{334445,11},{334446,4},{334447,-4},{334989,-1},{334990,-15},{334992,-30},{336075,-6},
                {336616,7},{336617,5},{336618,-11},{337160,-8},{337161,-14},{337702,-12},{338245,3},{338786,7},
                {338787,-1},{338788,-11},{338789,-25},{339329,5},{339330,2},{339331,-22},{339873,-5},{339874,-30},
                {340415,1},{340416,-16},{342043,-10},{343127,-6},{345297,-14},{349309,-1},{349310,1},{350408,1},
                {350409,6},{350714,-12},{350955,-18},{350956,-12},{350957,-6},{350958,-5},{350959,-8},{351258,-10},
                {351259,-4},{351514,-7},{351812,-59},{352352,-43},{352357,-88},{352893,-46},{352896,-87},{352897,-89},
                {353435,-57},{353438,-93},{353976,-35},{353977,-59},{353980,-92},{354519,-56},{354521,-90},{354522,-90},
                {355063,-88},{355064,-87},{355370,-5},{355373,9},{355917,-12},{356467,-4},{356468,4},{356469,4},
                {357019,0},{357020,0},{357569,-5},{357570,-7},{358117,-21},{358120,-11},{358121,-11},{358665,-30},
                {358666,-26},{358671,-14},{359215,-33},{359216,-30},{359217,-27},{359218,-24},{359222,-13},{359766,-35},
                {359767,-28},{359768,-25},{359769,-21},{359770,-17},{359771,-13},{359772,-10},{359773,-7},{360318,-21},
                {360319,-18},{360320,-16},{360321,-14},{360322,-10},{360870,-14},{360871,-7},{360872,-6},{360873,-4},
                {360874,3},{361425,1},{361426,4},{361427,4},{361428,4},{361526,-14},{362536,-24},{363130,-5},
                // ARC-PIN-END
            };
            const auto* last=Pin+sizeof(Pin)/sizeof(Pin[0]);
            const auto* p=std::lower_bound(Pin,last,id,[](Knot a,int k){return a.Index<k;});
            return p!=last && p->Index==id?float(p->MM)*.001f:guess;
        }
        template<class Vertex,class Face>
        void Fit(Vertex Add,Face Triangle)
        {
            std::vector<float> rise(Wide*Tall,float(Low));
            Shoulder(rise);
            Detail.clear();Sub.fill(0);
            std::vector<int> index(Wide*Tall,-1);
            int number=0;
            const auto Height=[&](int i,int j,double side)
            {
                const double x=X0+i*Pitch,y=Y0+j*Pitch;
                float h=rise[i+Wide*j];
                if(side>0.)
                {
                    const double top=QSnow::Spindrift::Crust(x,y,side);
                    h=std::max(h,float(-.046-Seat+(top+.046)*Unit(side/.049)));
                }
                return side<.13?Seam(i+Wide*j,h):h;
            };
            for(int j=0;j<H;++j)for(int i=0;i<W;++i)
            {
                const double x=X0+i*D,y=Y0+j*D;
                const double side=QSnow::Spindrift::Edge(x,y);
                const int k=i+W*j;
                Z[k]=Height(i*N,j*N,side);
                Open[k]=std::uint8_t(side>=.206);
                index[(i+Wide*j)*N]=number++;
                Add(x,y,double(Z[k]));
                if(!i || !j)continue;
                const int a=k-W-1;
                if(Open[a] && Open[a+1] && Open[a+W] && Open[a+W+1])continue;
                if(std::max({Z[a],Z[a+1],Z[a+W],Z[a+W+1]})<=-.076)continue;
                Detail.emplace_back();
                Sub[a]=std::uint16_t(Detail.size());
            }
            // Shared boundary vertices lie on the coarse triangle edge,
            // including at a change of grid density. No vertical skirts.
            const auto PointIndex=[&](int x,int y)
            {
                const int row=y/N,col=x/N,a=col+W*row,idx=x+Wide*y;
                int& id=index[idx];
                if(id>=0)return id;
                float h;
                if(y%N==0 && (row==0 || !Sub[a-W] || !Sub[a]))
                    h=Z[a]+(Z[a+1]-Z[a])*(x%N)/N;
                else if(x%N==0 && (col==0 || !Sub[a-1] || !Sub[a]))
                    h=Z[a]+(Z[a+W]-Z[a])*(y%N)/N;
                else h=Height(x,y,QSnow::Spindrift::Edge(X0+x*Pitch,Y0+y*Pitch));
                rise[idx]=h;id=number++;
                Add(X0+x*Pitch,Y0+y*Pitch,double(h));
                return id;
            };
            const auto Emit=[&](const auto& values,int a,int stride,int i,int j,int k,int l)
            {
                if(std::max({values[a],values[a+stride],values[a+stride+1]})>-.075f)Triangle(i,j,k);
                if(std::max({values[a],values[a+stride+1],values[a+1]})>-.075f)Triangle(i,k,l);
            };
            for(int j=0;j<H-1;++j)for(int i=0;i<W-1;++i)
            {
                const int a=i+j*W;
                if(!Sub[a]){Emit(Z,a,W,a,a+W,a+W+1,a+1);continue;}
                auto& tile=Detail[Sub[a]-1];
                int ids[S*S];
                for(int t=0;t<=N;++t)for(int s=0;s<=N;++s)
                {
                    const int x=i*N+s,y=j*N+t,k=s+t*S;
                    ids[k]=PointIndex(x,y);
                    tile[k]=(x%N || y%N)?rise[x+Wide*y]:Z[x/N+W*(y/N)];
                    if(s && t)Emit(tile,k-S-1,S,ids[k-S-1],ids[k-1],ids[k],ids[k-S]);
                }
            }
        }
        double Level(double x,double y)const
        {
            const double u=(x-X0)/D,v=(y-Y0)/D;
            if(!(u>=0. && v>=0. && u<double(W-1) && v<double(H-1)))return Low;
            const int i=int(u),j=int(v),a=i+j*W;
            double s=u-i,t=v-j;
            const float* z=&Z[a];int stride=W;
            if(Sub[a])
            {
                s*=N;t*=N;const int p=int(s),q=int(t);
                z=&Detail[Sub[a]-1][p+q*S];stride=S;
                s-=p;t-=q;
            }
            return (1.-std::max(s,t))*z[0]+std::min(s,t)*z[stride+1]+std::abs(s-t)*z[s<t?stride:1];
        }
        Top Surface(double x,double y,double sky,int type)const
        {
            const Bed kind=QSnow::Receiver(x,y,sky,sky,type);
            if(kind==Bed::None)return {};
            if(kind!=Bed::Powder)
            {
                const double bank=Level(x,y);
                if(bank>-.075 && bank>sky+.001)return {};
                return {sky,kind};
            }
            const double z=Level(x,y);
            // The rounded berm shares the apron with another visual mesh.
            if(z<-.046)return {};
            const int i=int((x-X0)/D),j=int((y-Y0)/D),a=i+j*W;
            if(!(Open[a] && Open[a+1] && Open[a+W] && Open[a+W+1]))return {};
            return {z,kind};
        }
    };



    // Convex edges can rest on a crest while every hull vertex is clear.
    // Probe the x, y and diagonal seams of the actual collision triangles,
    // without extending a chord past the body or joining different cells.
    struct Crest
    {
        static constexpr int Cap=256;
        Point Sample[Cap];
        int Count=0;
        void Push(Point q){if(Count<Cap)Sample[Count++]=q;}
        template<class Check>
        void Probe(Check Test,double pitch=Deck::D)const
        {
            const int steps=std::min(Count,26);
            for(int i=1;i<steps;++i)
            {
                const auto& a=Sample[i*(Count-1)/(steps-1)];
                for(int j=0;j<i;++j)
                {
                    const auto& b=Sample[j*(Count-1)/(steps-1)];
                    const auto d=b-a;
                    const auto seams=[&](double u,double v)
                    {
                        if(std::abs(u-v)<.00001)return;
                        for(int k=int(std::floor(std::min(u,v)))+1;k<std::max(u,v);++k)
                        {
                            const double along=(k-u)/(v-u);
                            Test(Point{a.X+along*d.X,a.Y+along*d.Y,a.Z+along*d.Z});
                        }
                    };
                    const double u=(a.X-Deck::X0)/pitch,v=(b.X-Deck::X0)/pitch;
                    const double t=(a.Y-Deck::Y0)/pitch,w=(b.Y-Deck::Y0)/pitch;
                    seams(u,v);seams(t,w);seams(u-t,v-w);
                }
            }
        }
    };

    // WinterTurf sits above the summer contact plane. On a season crossing
    // find only the local penetration of each live shape, never its COM height
    // or the garden's maximum snow thickness. The reverse transition wakes it.
    struct Layer
    {
        Point Low{1.e3,1.e3,1.e3},High{-1.e3,-1.e3,-1.e3};
        double Raise=0.;
        bool Near=false;
        void Include(const Deck& Floor,Point q)
        {
            Low={std::min(Low.X,q.X),std::min(Low.Y,q.Y),std::min(Low.Z,q.Z)};
            High={std::max(High.X,q.X),std::max(High.Y,q.Y),std::max(High.Z,q.Z)};
            const double level=Floor.Level(q.X,q.Y);
            if(level<=-.075 || q.Z<-.122 || q.Z>level+.012)return;
            Near=true;
            Raise=std::max(Raise,level-q.Z);
        }
        template<class Vertex>
        void Cell(const Deck& Floor,int n,Vertex World)
        {
            Crest underside;
            double low=1.e3;
            for(int i=0;i<n;++i)
            {
                const auto q=World(i);Include(Floor,q);
                low=std::min(low,q.Z);
            }
            if(low>Low.Z+.08 || low>.064 || low<-.142)return;
            for(int i=0;i<n;++i)
            {
                const auto q=World(i);
                if(q.Z<=low+.016)underside.Push(q);
            }
            underside.Probe([&](Point q){Include(Floor,q);},Deck::Pitch);
        }
    };
    inline void Connect(std::vector<Layer>& Items)
    {
        // Propagate only upward and respect existing vertical gaps. A loose
        // article outside the load column is unaffected, including in flight.
        for(std::size_t k=0;k<Items.size();++k)
        {
            bool change=false;
            for(const auto& a:Items)if(a.Near)
            for(auto& b:Items)
            {
                if(b.Low.Z<=a.Low.Z+.0001 || b.Low.X>=a.High.X || a.Low.X>=b.High.X ||
                   b.Low.Y>=a.High.Y || a.Low.Y>=b.High.Y)continue;
                const double gap=std::max(0.,b.Low.Z-a.High.Z-.001);
                if(gap>a.Raise+.002)continue;
                const double move=std::max(0.,a.Raise-gap);
                if(!b.Near || move>b.Raise+.00001)
                {
                    b.Raise=std::max(b.Raise,move);
                    b.Near=true;change=true;
                }
            }
            if(!change)break;
        }
    }

    struct Track
    {
        Pose Last{};
        Bed Rest=Bed::None;
        double Since=0.,Snow=0.;
        bool Known=false;
        bool Needs(const Pose& P,double Total)const
        {
            if(!Known || std::abs(Last.At.Z-P.At.Z)>.00018 ||
               (Last.At-P.At).Length2()>Sqr(.00125) || Last.Turn2(P)>Sqr(.0024))return true;
            if(Rest!=Bed::None && (std::abs(Last.Kg-P.Kg)>.024 || std::abs(Snow-Total)>.116))return true;
            return false;
        }
    };
    struct Report
    {
        int Starts=0,Writes=0,Present=0,Item=-1,Shifted=0;
        Bed Last=Bed::None;
        double X=0.,Y=0.,Depth=0.,Z=0.,Length=0.;
    };

    // A reusable 85.7 cm scratch tile. Includes the half-length of the longest
    // loose article, the swept strip, filtering and a guard row on each side.
    struct Writer
    {
        static constexpr int N=192,Cap=Crest::Cap,D=QSnow::Density;
        struct XY{double X,Y;};
        std::array<std::uint8_t,N*N> Ink{};
        Crest Ridge;
        std::array<XY,Cap*2> Corners{};
        std::array<XY,Cap*4> Hull{};
        int L=0,R=0,T=0,B=0,OX=0,OY=0,Units=0;
        double Area=0.;
        static double Turn(XY p,XY a,XY b){return (a.X-p.X)*(b.Y-p.Y)-(a.Y-p.Y)*(b.X-p.X);}
        static bool Earlier(XY p,XY q){return p.X<q.X || (p.X==q.X && p.Y<q.Y);}
        int Polygon(int n)
        {
            if(n<2){if(n)Hull[0]=Corners[0];return n;}
            std::sort(Corners.begin(),Corners.begin()+n,Earlier);
            int count=0;
            for(int i=0;i<n;++i)
            {
                while(count>=2 && Turn(Hull[count-2],Hull[count-1],Corners[i])<=1.e-9)--count;
                Hull[count++]=Corners[i];
            }
            const int bound=count+1;
            for(int i=n-2;i>=0;--i)
            {
                while(count>=bound && Turn(Hull[count-2],Hull[count-1],Corners[i])<=1.e-9)--count;
                Hull[count++]=Corners[i];
            }
            return count-1;
        }
        void Raster(int count,std::uint8_t force)
        {
            if(count<1)return;
            double top=Hull[0].Y,bottom=top;
            for(int i=1;i<count;++i)
            {
                top=std::min(top,Hull[i].Y);
                bottom=std::max(bottom,Hull[i].Y);
            }
            const int start=std::max(2,int(std::floor(top-.35)));
            const int stop=std::min(N-3,int(std::floor(bottom+.35)));
            for(int j=start;j<=stop;++j)
            {
                const double scan=std::clamp(j+.5,top,bottom);
                double x0=N,x1=0.;
                XY p=Hull[count-1];
                for(int k=0;k<count;++k)
                {
                    const XY a=Hull[k];
                    if(scan>=std::min(p.Y,a.Y) && scan<=std::max(p.Y,a.Y))
                    {
                        const double d=a.Y-p.Y;
                        if(std::abs(d)<1.e-10)
                        {
                            x0=std::min({x0,p.X,a.X});
                            x1=std::max({x1,p.X,a.X});
                        }
                        else
                        {
                            const double x=p.X+(a.X-p.X)*((scan-p.Y)/d);
                            x0=std::min(x0,x);x1=std::max(x1,x);
                        }
                    }
                    p=a;
                }
                const int l=std::max(2,int(std::floor(x0-.35))),r=std::min(N-3,int(std::floor(x1+.35)));
                if(r<l)continue;
                for(int i=l;i<=r;++i)
                {
                    auto& pixel=Ink[i+N*j];
                    if(!pixel)++Units;
                    pixel=std::max(pixel,force);
                }
                L=std::min(L,l);R=std::max(R,r);T=std::min(T,j);B=std::max(B,j);
            }
        }
        // Preserve separate feet, handles and open bases. Never fill the gap
        // between two different convex cells or the entire enclosing box.
        void Draw(int n,std::uint8_t force,int previous)
        {
            int m=Polygon(n);
            if(!m)return;
            double area=0.;
            for(int i=2;i<m;++i)area+=Turn(Hull[0],Hull[i-1],Hull[i]);
            Area+=std::max(1.,area*.5);
            if(previous)
            {
                for(int i=0;i<previous;++i)Corners[n+i]=Corners[Cap+i];
                m=Polygon(n+previous);
            }
            Raster(m,force);
        }
        template<class Lookup>
        static bool Lane(const Pose& Now,const Track& Prev,Lookup At)
        {
            const Point delta=Now.At-Prev.Last.At;
            const double xy=Sqr(delta.X)+Sqr(delta.Y);
            if(Prev.Rest==Bed::None || Prev.Since>.265 || Now.Turn2(Prev.Last)>.035 ||
               xy<Sqr(.0011) || xy>Sqr(std::min(.225,.019+4.15*Prev.Since)) || std::abs(delta.Z)>.026)return false;
            const auto here=At(Now.At.X,Now.At.Y),was=At(Prev.Last.At.X,Prev.Last.At.Y);
            if(here.Kind!=Prev.Rest || was.Kind!=here.Kind ||
               std::abs(here.Z-was.Z-delta.Z)>.006)return false;
            const int n=2+int(std::sqrt(xy)*95.);
            for(int i=1;i<n;++i)
            {
                const double t=double(i)/n;
                const auto sample=At(Now.At.X-delta.X*t,Now.At.Y-delta.Y*t);
                if(sample.Kind!=here.Kind || std::abs(sample.Z-(here.Z-t*(here.Z-was.Z)))>.003)return false;
            }
            return true;
        }
        static double Force(double kg,double pixels,Bed kind)
        {
            const double pressure=std::clamp(kg,.016,10.)*9.81*Sqr(double(D))/std::max(3.,pixels);
            const double scale=kind==Bed::Powder?1.:kind==Bed::Boards?.61:.75;
            return (.00274+.00244*pressure/(410.+pressure))*scale;
        }
        template<class Lookup>
        int Commit(QSnow::Field& Field,Top contact,double depth,Lookup At)
        {
            if(!Units)return 0;
            const int i0=OX+L-1,j0=OY+T-1,i1=OX+R+1,j1=OY+B+1;
            if(i0<0 || j0<0 || i1>=QSnow::MapSize*D || j1>=QSnow::MapSize*D)return 0;
            for(int v=j0/D;v<=j1/D;++v)for(int u=i0/D;u<=i1/D;++u)
            {
                const int slot=Field.Slot(u,v);
                if(slot)Field.Fill(Field.Pages[slot]);
            }
            // A one-texel berm and a softened shoulder make a pressure ridge.
            // Keep a deeper existing heel or groove, including during dragging.
            int changed=0;
            for(int j=T-1;j<=B+1;++j)for(int i=L-1;i<=R+1;++i)
            {
                const int k=i+N*j;
                const int middle=Ink[k];
                const int axes=Ink[k-1]+Ink[k+1]+Ink[k-N]+Ink[k+N];
                const int diagonal=Ink[k-1-N]+Ink[k+1-N]+Ink[k-1+N]+Ink[k+1+N];
                if(!(middle+axes+diagonal))continue;
                const int x=OX+i,y=OY+j;
                const double X=QSnow::U0+(x+.5)/D,Y=QSnow::V0+(y+.5)/D;
                const Top support=At(X,Y);
                if(support.Kind!=contact.Kind ||
                   std::abs(support.Z-contact.Z)>(support.Kind==Bed::Powder?.039:.0036))continue;
                const double averaged=(4.*middle+2.*axes+diagonal)/4080.;
                const double shape=middle?-(.34*middle/255.+.66*averaged):.119*Ramp(averaged/.305);
                const int h=int(std::round(shape*depth*1.e5));
                if(!h)continue;
                const int old=Field.Units(x,y);
                const int dest=h<0?std::min(h,old):old<0?old:std::max(h,old);
                if(dest==old)continue;
                auto& page=Field.Reserve(x/D,y/D);
                const auto pos=std::uint16_t((y%D)*D+x%D);
                if(!old){page.Live.push_back(pos);++Field.Live;}
                page.Z[pos]=std::int16_t(dest);
                ++changed;
            }
            if(changed)Field.Changed(i0,j0,i1+1,j1+1);
            return changed;
        }

        template<class Parts,class Lookup>
        int Mark(QSnow::Field& Field,Report& Rpt,int id,Track& Prev,const Pose& P,Parts Visit,Lookup At)
        {
            const bool continuous=Lane(P,Prev,At);
            const Point shift=continuous?P.At-Prev.Last.At:Point{};
            OX=int((P.At.X-.5*shift.X-QSnow::U0)*D)-N/2;
            OY=int((P.At.Y-.5*shift.Y-QSnow::V0)*D)-N/2;
            L=T=N;R=B=Units=0;Area=0.;
            Ink.fill(0);
            Top support;
            double best=1.e3;
            bool touching=false,embedded=false;
            Visit([&](int n,const auto& World)
            {
                if(n<1 || n>Cap)return;
                Ridge.Count=0;
                Point mean;
                int count=0,earlier=0;
                double nearest=1.e3,oldGap=1.e3;
                for(int i=0;i<n;++i)
                {
                    const Point q=World(i);
                    const Top t=At(q.X,q.Y);
                    if(t.Kind==Bed::None)continue;
                    const double g=q.Z-t.Z;
                    // A point must be at the real support. The wider band
                    // only shapes the shoulder on a curved or bevelled foot.
                    // A handle crossing the crust while the base is buried
                    // is not a second support (e.g. a season transition).
                    if(g<-.0038){embedded=true;continue;}
                    if(g>.0036)continue;
                    if(t.Kind==Bed::Powder)Ridge.Push(q);
                    if(g<best){best=g;support=t;}
                    nearest=std::min(nearest,g);
                    mean.X+=q.X;mean.Y+=q.Y;mean.Z+=q.Z;
                    Corners[count++]={(q.X-QSnow::U0)*D-OX,(q.Y-QSnow::V0)*D-OY};
                    if(continuous)
                    {
                        const auto old=P.Back(q,Prev.Last);
                        const auto then=At(old.X,old.Y);
                        const double prior=old.Z-then.Z;
                        if(then.Kind==t.Kind && prior>=-.0038 && prior<=.0036)
                        {
                            oldGap=std::min(oldGap,prior);
                            Corners[Cap+earlier++]={(old.X-QSnow::U0)*D-OX,(old.Y-QSnow::V0)*D-OY};
                        }
                    }
                }
                // A pitched or bevelled shoe can balance on an interior
                // crest even when all its boundary vertices have lifted.
                // The average of captured vertices still lies inside the
                // physical hull, unlike the centre of its bounding box.
                if(count>=2 && nearest>.00023)
                {
                    const Top t=At(mean.X/count,mean.Y/count);
                    const double g=mean.Z/count-t.Z;
                    if(t.Kind!=Bed::None && g>=-.0038 && g<nearest)
                    {
                        nearest=g;
                        if(g<best){best=g;support=t;}
                    }
                }
                if(Ridge.Count>=2 && nearest>.00068)
                    Ridge.Probe([&](Point q){
                        const auto t=At(q.X,q.Y);
                        const double gap=q.Z-t.Z;
                        if(t.Kind==Bed::Powder && gap>=-.0038 && gap<nearest)
                        {
                            nearest=gap;
                            if(gap<best){best=gap;support=t;}
                        }
                    });
                if(!count || nearest>.00173)return;
                if(nearest<=.00068)touching=true;
                const auto force=std::uint8_t(255.-102.*Ramp((nearest-.0002)/.00158));
                Draw(count,force,oldGap<=.00173?earlier:0);
            });
            const Bed prior=Prev.Rest;
            Prev.Last=P;Prev.Since=0.;Prev.Known=true;Prev.Snow=Field.Powder;
            Prev.Rest=Bed::None;
            if(embedded || !touching || !Units || support.Kind==Bed::None)return 0;
            Prev.Rest=support.Kind;
            if(prior==Bed::None)++Rpt.Starts;
            const double depth=Force(P.Kg,std::min(double(Units),Area),support.Kind);
            const int changes=Commit(Field,support,depth,At);
            if(continuous)Rpt.Length+=std::sqrt(Sqr(shift.X)+Sqr(shift.Y));
            if(changes)
            {
                ++Rpt.Writes;Rpt.Item=id;Rpt.Last=support.Kind;
                Rpt.X=P.At.X;Rpt.Y=P.At.Y;Rpt.Depth=depth*1000.;Rpt.Z=support.Z;
            }
            return changes;
        }
    };
}
