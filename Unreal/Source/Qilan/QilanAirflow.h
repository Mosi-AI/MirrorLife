#pragma once
#include <algorithm>
#include <array>
#include <cmath>

// Local air exchange for this house. World metres, seconds, Celsius, Pa,
// m3/s, kg water/kg dry air. This is a reduced pressure network, not CFD.
// Neither view position nor render culling changes the mass balance.
namespace QVent
{
    constexpr double ToRad=.017453292519943295;
    constexpr int Outside=-1;
    enum Room : int
    {
        Day=0,Suite,Sage,Clay,Steam,Family,Foyer,Service,Loft,Landing,
        Guest,Study,Bath,GuestBath,Wardrobe,Powder,RoomCount
    };
    // Slab centres, clear lengths and heights in house.py / skydeck.py.
    constexpr double Volume[RoomCount]={
        361.,79.6,65.9,65.9,27.,35.,36.,36.,45.,74.,61.,47.,59.,35.,35.,7.8};
    constexpr int ExposureCount=11,RouteCount=20;
    struct Link {int A,B;};
    // Order shared with the names bound once by QilanPortal::Setup.
    constexpr Link Route[RouteCount]={
        {Day,Outside},{Day,Outside},{Day,Outside},{Suite,Outside},{Sage,Outside},{Clay,Outside},
        {Steam,Outside},{Family,Outside},{Foyer,Outside},{Service,Outside},{Loft,Outside},
        {Day,Powder},{Day,Guest},{Guest,GuestBath},{Landing,Bath},{Landing,Family},
        {Landing,Study},{Landing,Suite},{Landing,Sage},{Landing,Clay}
    };
    // RouteCount includes nine controlled interior door leaves.
    constexpr int FixedCount=6;
    constexpr Link Fixed[FixedCount]={{Day,Foyer},{Day,Service},{Day,Wardrobe},{Day,Landing},{Landing,Loft},{Day,Steam}};
    constexpr double Clear[FixedCount]={3.86,2.64,2.57,1.98,1.68,2.71};
    inline double Unit(double A){return std::clamp(A,0.,1.);}
    inline double Ease(double X){const double T=Unit(X);return T*T*(3.-2.*T);}
    inline double Gain(double Dt,double Seconds){return 1.-std::exp(-Dt/Seconds);}
    inline double Square(double X){return X*X;}
    inline double Blend(double A,double B,double U){return A+(B-A)*U;}
    inline double Fade(double D,double Limit){return 1.-Ease(D/Limit);}
    struct Pair
    {
        double X=0.,Y=0.;
        double Dot(Pair V)const{return X*V.X+Y*V.Y;}
        double Size2()const{return Dot(*this);}
        double Norm()const{return std::sqrt(Size2());}
        Pair operator+(Pair V)const{return {X+V.X,Y+V.Y};}
        Pair operator-(Pair V)const{return {X-V.X,Y-V.Y};}
        Pair operator*(double K)const{return {X*K,Y*K};}
        Pair Cap(double Bound)const
        {
            const double L2=Size2();
            return L2>Square(Bound)?(*this)*(Bound/std::sqrt(L2)):(*this);
        }
    };
    struct Point {double X=0.,Y=0.,Z=0.;Pair XY()const{return {X,Y};}};
    inline int RoomAt(Point P)
    {
        // -2 is an enclosed area outside the conditioned model. No exterior
        // breeze on B1 or B2. Roof and terrace textiles keep outdoor wind.
        if(P.Z<-.28)return -2;
        if(P.Z>7.18)return P.X>=16.92&&P.X<=21.65&&P.Y>=2.90&&P.Y<=8.75?Loft:Outside;
        const bool Upper=P.Z>3.53;
        if(P.Y<2.98||P.Y>13.015||P.X<(Upper?11.99:10.99)||P.X>(Upper?28.02:35.02))return Outside;
        if(Upper)
        {
            if(P.Y<7.)return P.X<17.?Bath:P.X<21.?Landing:P.X<24.?Family:Study;
            if(P.Y<8.5)return Landing;
            return P.X<18.?Suite:P.X<23.?Sage:Clay;
        }
        if(P.Y>=7.)return Day;
        if(P.X<14.)return P.Y>5.02&&P.X>12.62?Powder:Steam;
        if(P.X<17.)return Wardrobe;
        if(P.X<21.)return Landing;
        if(P.X<24.)return Foyer;
        if(P.X<27.)return Service;
        return P.X<32.?Guest:GuestBath;
    }

    struct Aperture
    {
        Point Center;
        Pair Rail,Inward;
        double Width=0.,Height=0.,Fraction=0.,Area=0.;
    };
    struct Schedule
    {
        std::array<Aperture,RouteCount> Gates{};
        void Insert(int I,Point Frame,Pair Axis,double Width,double Height,double Stroke,double Actual)
        {
            if(I<0||I>=RouteCount||!(Width>0.)||!(Height>0.))return;
            auto& A=Gates[I];
            A.Fraction=Unit(Actual);
            A.Center=Frame;
            A.Rail=Axis; // Closed local +X measured from the patio track or hinge.
            const double Sign=I>=6&&I<=9?1.:-1.;
            A.Inward={-Axis.Y*Sign,Axis.X*Sign};
            double Shift=0.;
            if(I==6||I==7)
            {
                // Outward top-hung sash. Bottom rectangle plus two
                // triangular side slots, with the blade edge and seal removed.
                const double Gap=std::max(0.,Height*std::sin(Stroke*ToRad*A.Fraction)-.003);
                A.Width=Width-.052;
                A.Height=Gap;
                A.Area=Gap*(A.Width+.76*Height);
                A.Center.Z-=.84*Height;
            }
            else
            {
                A.Height=Height-(I<=5?.13:.067);
                A.Center.Z+=Height*.5;
                if(I==8)
                {
                    // The entrance pivot has a short 155 mm heel.
                    const double Major=Width-.155-.034;
                    A.Width=std::max(0.,Major*std::sin(ToRad*Stroke*A.Fraction)-.003);
                    Shift=.5*Major;
                }
                else
                {
                    const double Lap=I<=5?.014:.009;
                    A.Width=std::max(0.,std::min(Width-.072,std::abs(Stroke)*A.Fraction-Lap));
                    // An opening grows from the jamb opposite the parked end.
                    Shift=(Stroke>0.?-1.:1.)*(.5*(Width-A.Width)-.041);
                }
                A.Area=A.Width*A.Height;
            }
            A.Center.X+=Axis.X*Shift;
            A.Center.Y+=Axis.Y*Shift;
        }
    };

    inline double Saturation(double T)
    {
        return 610.94*std::exp(17.625*T/(T+243.04));
    }
    inline double MixingRatio(double T,double RH)
    {
        const double P=Unit(RH*.01)*Saturation(T);
        return .62198*P/(101325.-P);
    }
    inline double Relative(double T,double Ratio)
    {
        return 100.*101325.*Ratio/((.62198+Ratio)*Saturation(T));
    }
    struct Air
    {
        double Temperature=24.8,Water=MixingRatio(24.8,43.),Dust=6.;
        double RH()const{return Relative(Temperature,Water);}
        Air operator-(const Air& V)const{return {Temperature-V.Temperature,Water-V.Water,Dust-V.Dust};}
        Air operator*(double S)const{return {Temperature*S,Water*S,Dust*S};}
        Air operator+(const Air& V)const{return {Temperature+V.Temperature,Water+V.Water,Dust+V.Dust};}
    };
    struct Climate
    {
        double Hour=15.,Rain=0.,Sun=0.,Set=23.,Vane=0.;
        int Season=1;
        Pair Wind;
        bool Conditioner=false,Recovery=false,Purifier=false,Humidifier=false,Dryer=false;
        bool Walking=false;
        Point Eye;
        int Station=-1;
        bool Front=false;
        double Overcast=0.,Fog=0.,ColdAir=0.,FrontGain=1.;
        Pair FacadeWind()const
        {
            // A sheltered courtyard and a deep eave both soften strong gusts.
            // Keep the incoming direction and the existing light-wind range.
            // Pressure() applies the storey and opening angle downstream.
            constexpr double Knee=3.2,Shoulder=5.2;
            if(!Front || FrontGain<=1. || Wind.Size2()<=Square(Knee))return Wind.Cap(Knee);
            const double Speed=Wind.Norm();
            // A resident-selected 2x breeze may already be at the old limit.
            // Remove only that clipped tail. Do not multiply Gust a second
            // time or cause a pressure jump on selecting a clear sky.
            const double Clipped=std::max(0.,Speed/FrontGain-Knee);
            const double Excess=std::max(0.,std::min(20.,Speed-Clipped)-Knee);
            return Wind*((Knee+Excess/(1.+Excess/Shoulder))/Speed);
        }
        Air Outdoor()const
        {
            // Local seasonal presets only. A late-afternoon dry-bulb peak;
            // cloud and precipitation cool the air and raise the dew point.
            constexpr double Base[]={14.5,24.6,13.2,-3.5};
            constexpr double Amplitude[]={6.6,6.1,6.8,5.1};
            constexpr double Moist[]={63.,64.,58.,71.};
            const int S=std::clamp(Season,0,3);
            const double Phase=std::cos((Hour-15.)*15.*ToRad);
            const double Wet=Unit(Rain);
            const double T=Base[S]+Amplitude[S]*Phase*(1.-.47*Wet)-1.54*Wet;
            const double RH=Blend(Moist[S]-Phase*12.5,94.,Wet);
            const double Dust=Blend(10.8+1.3*Wind.Norm(),4.2,Wet);
            if(!Front)return {T,MixingRatio(T,RH),Dust};

            // Diffuse skies narrow the daily swing. Dense fog approaches
            // saturation, but a trace of haze over a dry garden does not.
            const double Cover=Unit(Overcast),Mist=Ease((Fog-.18)/.74);
            const double Daylight=Unit(Sun);
            const double Damping=1.-(1.-.49*Cover)*(1.-.57*Mist);
            const double DryBulb=T-Amplitude[S]*Phase*(1.-.47*Wet)*Damping
                                -Daylight*(.84*Cover+.46*Mist)*(1.-.64*Wet);
            const double Humid=Blend(RH,std::max(RH,82.),.31*Cover*(1.-Wet));
            const double Ambient=Blend(Humid,99.35,Mist);

            // A hand-selected cold front cools the air before deposition.
            // ColdAir at 0.938 is the start of rime even on a summer afternoon.
            // Residual ice can then linger as the air recovers. Never warm a
            // colder winter or transport relative humidity directly indoors.
            const double Chill=Ease(ColdAir);
            const double Target=std::min(DryBulb,-.86-.47*(1.-Daylight)-.41*std::max(0.,-Phase));
            const double OutsideT=Blend(DryBulb,Target,Chill);
            const double OutsideRH=Blend(Ambient,std::max(86.,98.9+.73*Target),Chill);
            return {OutsideT,MixingRatio(OutsideT,OutsideRH),Dust};
        }
    };
    struct Zone
    {
        Air Inside;
        double Pressure=0.,Intake=0.,ReturnAir=0.,Supply=0.;
    };
    struct Flow
    {
        double Conductance=0.,Boundary=0.,Through=0.,Exchange=0.;
    };
    struct Plume
    {
        Aperture Mouth;
        Pair Push;
        double Thermal=0.;
    };
    struct Wake
    {
        Pair Drift;
        Point Origin,Prior;
        int ID=-1;
        int ZoneID=-2;
        void Update(const Climate& C,double Dt)
        {
            const int RoomID=RoomAt(C.Eye);
            const auto Step=C.Eye.XY()-Prior.XY();
            const bool Valid=C.Walking && C.Station>=0 && C.Station==ID && RoomID==ZoneID &&
                RoomID>=0 && std::abs(C.Eye.Z-Prior.Z)<.195 && Step.Size2()<Square(4.9*Dt+.024);
            // Ignore station cuts, fly mode, lift travel and cross-wall jumps.
            if(Valid)
            {
                const auto V=Step.Cap(2.3*Dt)*(.235/Dt);
                if(V.Size2()>.0004)Origin=C.Eye;
                Drift=Drift+(V-Drift)*Gain(Dt,V.Size2()>Drift.Size2()?.112:.39);
            }
            else Drift={};
            Prior=C.Eye;
            ZoneID=RoomID;
            ID=C.Walking?C.Station:-1;
        }
    };
    // Measured solid partitions and shower screens. Near-field curtains sit
    // in dedicated reveals, farther textiles can sit around a masonry return.
    struct Screen
    {
        Point Center,Half,Box;
        Pair Axis;
        bool Crosses(Point A,Point B)const
        {
            const auto C=Center;
            if(std::min(A.X,B.X)>C.X+Box.X||std::max(A.X,B.X)<C.X-Box.X||
               std::min(A.Y,B.Y)>C.Y+Box.Y||std::max(A.Y,B.Y)<C.Y-Box.Y||
               std::min(A.Z,B.Z)>C.Z+Box.Z||std::max(A.Z,B.Z)<C.Z-Box.Z)return false;
            const Pair N{-Axis.Y,Axis.X};
            const Pair At=A.XY()-Center.XY(),V=B.XY()-A.XY();
            double Enter=.001,Leave=.999;
            auto Slab=[&](double O,double D,double H)
            {
                if(std::abs(D)<1.e-9)return std::abs(O)<=H;
                const double T=-O/D,R=H/std::abs(D);
                Enter=std::max(Enter,T-R);Leave=std::min(Leave,T+R);
                return Enter<=Leave;
            };
            return Slab(At.Dot(Axis),V.Dot(Axis),Half.X) &&
                Slab(At.Dot(N),V.Dot(N),Half.Y)&&Slab(A.Z-Center.Z,B.Z-A.Z,Half.Z);
        }
    };
    struct Shelter
    {
        std::array<Screen,256> Items{};
        int Count=0;
        bool Full=false;
        void Add(Point Center,Point Half,Pair Axis)
        {
            if(Half.Z<.43||Center.X<10.65||Center.X>35.25||Center.Y<2.65||Center.Y>13.26||
                Center.Z<-.15||Center.Z>8.1||std::max(Half.X,Half.Y)<.1925||std::min(Half.X,Half.Y)>.35)return;
            if(Count>=int(Items.size())){Full=true;return;}
            const double X=std::abs(Axis.X),Y=std::abs(Axis.Y);
            const Point Box{X*Half.X+Y*Half.Y,Y*Half.X+X*Half.Y,Half.Z};
            Items[Count++]={Center,Half,Box,Axis};
        }
        bool Visible(Point A,Point B)const
        {
            if(Full)return false;
            for(int I=0;I<Count;++I)if(Items[I].Crosses(A,B))return false;
            return true;
        }
        double Exposed(Point At,const Aperture& A,double Depth,bool Vent)const
        {
            if(Depth<.285)return 1.;
            const double E=.44*A.Width;
            auto Probe=[&](double Offset)
            {
                const Pair P=A.Center.XY()+A.Rail*Offset+A.Inward*.032;
                const double Z=A.Center.Z+(Vent?0.:std::clamp(At.Z-A.Center.Z,-.34*A.Height,.34*A.Height));
                return Visible({P.X,P.Y,Z},At)?1.:0.;
            };
            return .50*Probe(0.)+.25*(Probe(E)+Probe(-E));
        }
    };
    struct Network
    {
        static constexpr int PipeCount=RouteCount+FixedCount;
        std::array<Zone,RoomCount> Rooms{};
        std::array<Flow,PipeCount> Pipes{};
        std::array<Plume,ExposureCount> Jets{};
        std::array<Aperture,ExposureCount> Openings{};
        Shelter Walls;
        Pair Weather;
        Air Outdoor;
        Wake Motion;
        double ExternalArea=0.,Inflow=0.,Exhaust=0.,Fresh=0.,Rain=0.,Balance=0.;
        double Fans=0.,Swing=0.,Pure=0.,Damp=0.,Dryer=0.;
        bool Ready=false;
        static Link Pipe(int I){return I<RouteCount?Route[I]:Fixed[I-RouteCount];}
        void Reset(){*this=Network();}
        void Pressure(const Schedule& Doors)
        {
            // One symmetric solve for all zones. A linearized orifice
            // coefficient is scaled by the shared wind/stack pressure head.
            // The tiny reference term fixes the pressure of a sealed island.
            double Matrix[RoomCount][RoomCount+1]={};
            for(int I=0;I<RoomCount;++I)
            {
                Matrix[I][I]=1.e-10;
                auto& R=Rooms[I];
                R.Intake=R.ReturnAir=0.;
            }
            const double WindSpeed=Weather.Norm();
            const double DT=Rooms[Day].Inside.Temperature-Outdoor.Temperature;
            const double Scale=.62/std::sqrt(.6*(.22+.36*Square(WindSpeed)+.033*std::abs(DT)));
            ExternalArea=Inflow=Exhaust=0.;
            for(int I=0;I<PipeCount;++I)
            {
                const auto L=Pipe(I);
                auto& Q=Pipes[I];Q={};
                const double Area=I<RouteCount?Doors.Gates[I].Area:Clear[I-RouteCount];
                if(I<ExposureCount)Openings[I]=Doors.Gates[I];
                if(Area<=0.)continue;
                Q.Conductance=Scale*Area;
                if(I<ExposureCount)
                {
                    const auto& A=Openings[I];
                    ExternalArea+=Area;
                    const double Z=A.Center.Z;
                    const double Rise=std::clamp(.75+.064*Z,.8,1.35);
                    const double Normal=Weather.Dot(A.Inward)*Rise;
                    const double Along=Weather.Dot(A.Rail)*Rise;
                    const double AirT=Rooms[L.A].Inside.Temperature;
                    const double GapT=AirT-Outdoor.Temperature;
                    // Positive means flow toward the interior. Leeward suction
                    // and the height of the warm column both affect the sign.
                    Q.Boundary=(Normal>=0.?.43:-.21)*Square(Normal)-.041*Square(Along)
                        -.0401*GapT*(Z-3.46);
                    // Single-sided ventilation still exchanges air when the
                    // room pressure balances the mean pressure at the vent.
                    const double Buoy=std::sqrt(.0336*std::abs(GapT)*A.Height);
                    Q.Exchange=Area*(.014*WindSpeed+.051*std::abs(Normal)+.094*Buoy);
                    Matrix[L.A][RoomCount]+=Q.Conductance*Q.Boundary;
                }
                else
                {
                    Q.Exchange=.012*Area;
                    Matrix[L.A][L.B]-=Q.Conductance;
                    Matrix[L.B][L.A]-=Q.Conductance;
                    Matrix[L.B][L.B]+=Q.Conductance;
                }
                Matrix[L.A][L.A]+=Q.Conductance;
            }
            for(int K=0;K<RoomCount;++K)
            {
                for(int I=K+1;I<RoomCount;++I)
                {
                    if(Matrix[I][K]==0.)continue;
                    const double R=Matrix[I][K]/Matrix[K][K];
                    for(int J=K+1;J<=RoomCount;++J)Matrix[I][J]-=R*Matrix[K][J];
                }
            }
            for(int I=RoomCount-1;I>=0;--I)
            {
                double R=Matrix[I][RoomCount];
                for(int J=I+1;J<RoomCount;++J)R-=Matrix[I][J]*Rooms[J].Pressure;
                Rooms[I].Pressure=R/Matrix[I][I];
            }
            for(int I=0;I<PipeCount;++I)
            {
                const auto L=Pipe(I);
                auto& Q=Pipes[I];
                if(Q.Conductance<=0.)continue;
                const double P2=L.B==Outside?Q.Boundary:Rooms[L.B].Pressure;
                Q.Through=Q.Conductance*(P2-Rooms[L.A].Pressure);
                const double Plus=Q.Exchange+std::max(0.,Q.Through);
                const double Minus=Q.Exchange+std::max(0.,-Q.Through);
                Rooms[L.A].Intake+=Plus;Rooms[L.A].ReturnAir+=Minus;
                if(L.B==Outside){Inflow+=Plus;Exhaust+=Minus;}
                else {Rooms[L.B].Intake+=Minus;Rooms[L.B].ReturnAir+=Plus;}
            }
            Balance=0.;
            for(const auto& R:Rooms)Balance=std::max(Balance,std::abs(R.Intake-R.ReturnAir));
        }

        void Condition(const Climate& C,double Dt)
        {
            // Donor-cell mixing. Exchange dry-air water ratio rather than
            // relative humidity, which would make a cold damp window into
            // a fictitious humidifier after its air has been heated indoors.
            Air Delta[RoomCount];
            for(auto& R:Delta)R={0.,0.,0.};
            for(int I=0;I<PipeCount;++I)
            {
                const auto& Q=Pipes[I];
                if(Q.Conductance<=0.)continue;
                const auto L=Pipe(I);
                const auto& Other=L.B==Outside?Outdoor:Rooms[L.B].Inside;
                const Air D=Other-Rooms[L.A].Inside;
                Delta[L.A]=Delta[L.A]+D*(Q.Exchange+std::max(0.,Q.Through));
                if(L.B!=Outside)Delta[L.B]=Delta[L.B]-D*(Q.Exchange+std::max(0.,-Q.Through));
            }
            // Recovery450 is marked 220 m3/h. The three slot diffusers have
            // 1.286 m + 1.127 m downstairs, and 1.065 m in the suite.
            Fresh=C.Recovery?220./3600.:0.;
            for(int I=0;I<RoomCount;++I)
            {
                auto& RoomAir=Rooms[I];
                auto& R=RoomAir.Inside;
                RoomAir.Supply=Fresh*(I==Day?2.413:I==Suite?1.065:0.)/3.478;
                if(RoomAir.Supply>0.)
                {
                    Air Intake=Outdoor;
                    Intake.Temperature=Blend(Outdoor.Temperature,R.Temperature,.78);
                    Intake.Water=Blend(Outdoor.Water,R.Water,.47);
                    Intake.Dust*=.18;
                    Delta[I]=Delta[I]+(Intake-R)*RoomAir.Supply;
                }
                // Walls and furniture store sensible heat. Retain the existing
                // thermostat response at the sensor, with a weaker return in
                // closed side rooms. Supply air and return rates are balanced.
                auto Net=Delta[I]*(Dt/Volume[I]);
                Net.Temperature*=.414;
                R=R+Net;
                const bool Fed=I==Day||I==Suite;
                const double Control=C.Conditioner?(Fed?.019:.008):.0032;
                const double Set=C.Conditioner?C.Set:24.8;
                const double Shell=Outdoor.Temperature+.76*C.Sun;
                R.Temperature=Blend(R.Temperature,Set,Gain(Dt,1./Control));
                R.Temperature=Blend(R.Temperature,Shell,Gain(Dt,4900.));
                const bool Vapor=C.Humidifier&&I==Suite;
                const double Base=MixingRatio(23.,42.);
                R.Water=Blend(R.Water,Base,Gain(Dt,372.));
                if(Vapor)
                {
                    const double Goal=MixingRatio(R.Temperature,50.);
                    R.Water+=std::max(0.,Goal-R.Water)*Gain(Dt,72.);
                }
                if(C.Conditioner && R.Temperature>C.Set+.25)
                    R.Water-=std::max(0.,R.Water-MixingRatio(C.Set,54.))*Gain(Dt,119.);
                // A saturated parcel releases condensate instead of reporting
                // impossible RH. Heating or ventilation can dry it again.
                R.Water=std::clamp(R.Water,0.,MixingRatio(R.Temperature,100.));
                const bool Filter=C.Purifier&&I==Day;
                R.Dust=Blend(R.Dust,Filter?3.6:11.2,Gain(Dt,Filter?47.62:140.85));
            }
        }
        void Direct(const Climate& C,double Dt)
        {
            for(int I=0;I<ExposureCount;++I)
            {
                const auto& A=Openings[I];
                auto& J=Jets[I];
                Pair V;
                double Thermal=0.;
                if(A.Area>1.e-7)
                {
                    const auto& Q=Pipes[I];
                    const double Rise=std::clamp(.75+.064*A.Center.Z,.8,1.35);
                    const double F=Ease(A.Fraction)*(.94+.15*Rain);
                    const double Along=Weather.Dot(A.Rail);
                    const double Face=Weather.Dot(A.Inward);
                    const double Through=Q.Through/A.Area;
                    const double Gap=Rooms[Route[I].A].Inside.Temperature-Outdoor.Temperature;
                    const double Vent=I==6||I==7?.57:1.;
                    // Across the opening the flow follows pressure. Along
                    // the reveals it follows the outdoor drift. With no net
                    // throughflow there can still be reciprocal exchange.
                    const double K=Unit(std::abs(Through)*2.6);
                    const double Normal=Through*.82+Face*Rise*(.84-.65*K);
                    V=(A.Inward*Normal+A.Rail*(Along*Rise*.47))*(F*Vent);
                    Thermal=std::tanh(Gap/5.)*std::min(.38,Q.Exchange*1.13/A.Area)*F;
                    J.Mouth=A;
                }
                // The remaining jet decays where it last passed through the
                // opening. No heat is exchanged by this transient tail.
                const double S=Gain(Dt,A.Area>0.?.245:.53);
                J.Push=J.Push+(V.Cap(1.93)-J.Push)*S;
                J.Thermal=Blend(J.Thermal,Thermal,S);
                if(A.Area<=0. && J.Push.Size2()+Square(J.Thermal)<1.e-9)J={};
            }
            Motion.Update(C,Dt);
            const double F=Gain(Dt,.49);
            Fans=Blend(Fans,C.Conditioner?.29:C.Recovery?.084:0.,F);
            Swing=Blend(Swing,C.Vane,F);
            Pure=Blend(Pure,C.Purifier?.15:0.,F);
            Damp=Blend(Damp,C.Humidifier?.066:0.,F);
            Dryer=Blend(Dryer,C.Dryer?.67:0.,F);
        }
        void Tick(double Dt,const Climate& C,const Schedule& Doors)
        {
            if(!std::isfinite(Dt)||Dt<=0.)return;
            Dt=std::min(.1,Dt);
            Rain=Unit(C.Rain);
            Weather=C.FacadeWind();
            Outdoor=C.Outdoor();
            Pressure(Doors);
            Direct(C,Dt);
            Condition(C,Dt);
            Ready=true;
        }
        Pair Draft(Point P,int RoomID)const
        {
            if(RoomID==Outside)return Weather;
            Pair V;
            if(RoomID<0||RoomID>=RoomCount)return V;
            for(int I=0;I<ExposureCount;++I)
            {
                if(Route[I].A!=RoomID)continue;
                const auto& Jet=Jets[I];
                const auto& A=Jet.Mouth;
                if(A.Area<=0.)continue;
                const auto D=P.XY()-A.Center.XY();
                const double Depth=D.Dot(A.Inward);
                if(Depth<-.014||Depth>3.47)continue;
                const bool Vent=I==6||I==7;
                const double Radius=Vent?1.28:2.28;
                const double Along=Jet.Push.Dot(A.Rail);
                const double Cross=D.Dot(A.Rail)-Depth*std::clamp(Along*.57,-.53,.53);
                if(std::abs(Cross)>Radius+.5*A.Width+.21*Depth)continue;
                if(RoomID==Day && P.Y>12.566)
                {
                    // The two solid piers at the flush glass plane separate
                    // the corresponding curtain pockets at the jamb returns.
                    if((P.X<21.01)!=(A.Center.X<21.01)||(P.X<27.50)!=(A.Center.X<27.50))continue;
                }
                const double DeltaZ=P.Z-A.Center.Z;
                const double Height=Vent?.55:A.Height;
                const double AlongJet=Fade(std::abs(Cross)-.5*A.Width,Radius+.21*Depth);
                const double Weight=AlongJet*Fade(Depth,.02+(Vent?3.45:3.38))*
                    Fade(std::abs(DeltaZ)-.5*Height,.61+.33*Depth);
                if(Weight<=0.)continue;
                const auto Stack=A.Inward*(Jet.Thermal*std::clamp(-1.8*DeltaZ/Height,-1.,1.));
                V=V+(Jet.Push+Stack)*(Weight*Walls.Exposed(P,A,Depth,Vent));
            }
            return V.Cap(2.0);
        }
        Pair Activity(Point P,int RoomID)const
        {
            Pair V;
            if(RoomID<0||RoomID>=RoomCount)return V;
            if(Motion.ZoneID==RoomID && Motion.Drift.Size2()>1.e-8)
            {
                const auto D=P.XY()-Motion.Origin.XY();
                const double K=Fade(D.Norm(),1.32)*Fade(std::abs(P.Z-Motion.Origin.Z+.47),1.18);
                V=V+Motion.Drift*K;
            }
            auto Outlet=[&](double X,double Y,double Z,double W)
            {
                const double H=Z-P.Z;
                if(H<0.||H>3.4||Fans<.0001)return;
                // Each blade already has a 14-18 degree downturned section.
                const double Angle=(16.+Swing)*ToRad;
                const double Center=Y+std::tan(Angle)*H;
                const double D=P.Y-Center;
                const double K=Fade(std::abs(D),.62+.54*H)*Fade(std::abs(P.X-X)-.5*W,.58+.41*H);
                V.Y+=Fans*std::sin(Angle)*K;
            };
            auto PlumeAt=[&](Point Center,double Radius,double Amount)
            {
                const Pair Off=P.XY()-Center.XY();
                const double D=Off.Norm();
                if(D>Radius||Amount<.00001)return;
                const double K=Fade(D,Radius)*Fade(std::abs(Center.Z-P.Z),.98);
                V=V+Off*(K*Amount/(.08+D));
            };
            if(RoomID==Day)
            {
                Outlet(16.50,9.52,3.258,1.286);
                Outlet(25.947,10.227,3.258,1.127);
                PlumeAt({12.998,11.11,.78},.97,Pure);
            }
            else if(RoomID==Suite)
            {
                Outlet(15.66,9.682,6.716,1.065);
                PlumeAt({12.516,12.002,4.57},.92,Damp);
            }
            else if(RoomID==Bath)
            {
                const double K=Fade(std::abs(P.X-14.68),.94)*Fade(std::abs(P.Y-6.817),1.21)
                    *Fade(std::abs(P.Z-4.876),.88);
                V.Y-=Dryer*K;
            }
            return V;
        }
        Pair Sample(Point P,int RoomID)const
        {
            return (Draft(P,RoomID)+Activity(P,RoomID)).Cap(2.5);
        }
    };

    inline float Priority(double Distance,double Facing,bool Hanging,int EyeRoom,int PanelRoom)
    {
        // Let the visible drape win over a duvet behind the viewer without
        // changing its physical distance, pinning or the vertex budget.
        const double Hidden=EyeRoom>=0 && PanelRoom>=0 && EyeRoom!=PanelRoom?.67:0.;
        return float(Distance*(1.-(Hanging?.46:.19)*std::max(0.,Facing))+
            std::max(0.,.17-Facing)*.91+Hidden);
    }
    struct Load
    {
        float X=0.f,Y=0.f,Z=0.f;
        static Load Between(Load A,Load B,float T)
        {
            return {A.X+(B.X-A.X)*T,A.Y+(B.Y-A.Y)*T,A.Z+(B.Z-A.Z)*T};
        }
    };
    struct Patch
    {
        // A small pressure stencil moves with the actual folds rather than
        // with the centre of a rail. Interpolate at vertices in material space.
        static constexpr int NX=5,NY=3;
        Load Nodes[NY][NX]{};
        Pair ApertureMean,LocalMean;
        int RoomID=-2;
        float MaxFlow=0.f;
        bool Calm=true;
        template<class Position>
        void Sample(const Network& N,int Rows,int Cols,Point Center,Point Normal,const Position& At)
        {
            *this=Patch();
            RoomID=RoomAt(Center);
            if(RoomID==-2)return;
            for(int Y=0;Y<NY;++Y)
            {
                const int Row=Y*(Rows-1)/(NY-1);
                for(int X=0;X<NX;++X)
                {
                    const int Col=X*(Cols-1)/(NX-1);
                    const Point P=At(Row*Cols+Col);
                    const auto Wind=N.Draft(P,RoomID);
                    const auto V=(Wind+N.Activity(P,RoomID)).Cap(2.5);
                    constexpr double Weight=1./double(NX*NY);
                    ApertureMean=ApertureMean+Wind*Weight;
                    LocalMean=LocalMean+V*Weight;
                    const double Magnitude=V.Norm();
                    MaxFlow=std::max(MaxFlow,float(Magnitude));
                    if(Magnitude<.00003)continue;
                    Calm=false;
                    const double D=V.Dot(Normal.XY());
                    const double K=.71+.35*std::abs(D)/Magnitude;
                    Nodes[Y][X]={float((.47*V.X+.61*Normal.X*D)*K),float((.47*V.Y+.61*Normal.Y*D)*K),
                                 float(.61*Normal.Z*D*K)};
                }
            }
        }
        Load At(int I,int Rows,int Cols)const
        {
            if(Calm)return {};
            const int V=I/Cols;
            const float FX=float((I-V*Cols)*(NX-1))/float(Cols-1);
            const float FY=float(V*(NY-1))/float(Rows-1);
            const int X=std::min(NX-2,int(FX)),Y=std::min(NY-2,int(FY));
            const float T=FX-float(X);
            return Load::Between(Load::Between(Nodes[Y][X],Nodes[Y][X+1],T),
                Load::Between(Nodes[Y+1][X],Nodes[Y+1][X+1],T),FY-float(Y));
        }
    };
}
