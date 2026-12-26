#pragma once
#include "QilanShotPlanner.h"
#include <string_view>

namespace QSlate {
constexpr int EnterCode=1180;
constexpr double EyeZ=2.142,TipPlane=EyeZ-Radius;
struct V3 {
    V XY;
    double Z=0.;
    V3 operator+(V3 B)const{return {XY+B.XY,Z+B.Z};}
    V3 operator-(V3 B)const{return {XY-B.XY,Z-B.Z};}
    V3 operator*(double Scale)const{return {XY*Scale,Z*Scale};}
    double Dot(V3 B)const{return XY.Dot(B.XY)+Z*B.Z;}
};
inline double Box(V3 E,V3 D,V3 Center,V3 Extent){
    double Near=0.,Far=8.;
    auto Axis=[&](double O,double V0,double R){
        if(std::abs(V0)<1.e-10)return std::abs(O)<=R;
        double A=(-R-O)/V0,B=(R-O)/V0;
        if(A>B)std::swap(A,B);
        Near=std::max(Near,A);Far=std::min(Far,B);
        return Far>=Near;
    };
    E=E-Center;
    return Axis(E.XY.X,D.XY.X,Extent.XY.X)&&Axis(E.XY.Y,D.XY.Y,Extent.XY.Y)&&Axis(E.Z,D.Z,Extent.Z)?Near:99.;
}
inline int Touch(const Dynamics& D,V3 Eye,V3 Ray,double& Distance){
    if(Eye.Z<.06||Eye.Z>2.38||Ray.Z>-.011||std::abs(Eye.XY.X)>3.04||std::abs(Eye.XY.Y)>3.67)return -1;
    int Code=-1;
    double Best=std::min(2.18,Distance);
    auto Offer=[&](double T,int K){if(T>=.065&&T<Best){Code=K;Best=T;}};
    const double Cloth=-Eye.Z/Ray.Z;
    const V At=(Eye+Ray*Cloth).XY;
    bool CutOut=false;
    for(const auto& W:Shape().Wells)if((At-W.P).Len2()<Square(W.Mouth))CutOut=true;
    if(!CutOut&&std::abs(At.X)<HalfX&&std::abs(At.Y)<HalfY)Offer(Cloth,EnterCode);
    auto Wood=[&](V C,V Half){
        const double T=Box(Eye,Ray,{C,Shoulder*.5},{Half,Shoulder*.5});
        if(T>=Best)return;
        const V P=(Eye+Ray*T).XY;
        if(std::hypot(std::max(0.,std::abs(P.X)-HalfX-.0964),std::max(0.,std::abs(P.Y)-HalfY-.0964))>.0716)return;
        for(const auto& H:Shape().Wells)if((P-H.P).Len2()<Square(H.Mouth))return;
        Offer(T,EnterCode+1);
    };
    for(double Sign:{-1.,1.}){
        Wood({Sign*(HalfX+.084),0.},{.084,HalfY+.168});
        Wood({0.,Sign*(HalfY+.084)},{HalfX,.084});
    }
    for(int I=0;I<Count;++I)if(D.Balls[I].Live()){
        const auto& A=D.Balls[I];const V3 P=V3{A.P,A.Z}-Eye;
        const double Along=P.Dot(Ray);
        const double Disc=Square(Along)-P.Dot(P)+Square(Radius);
        if(Disc>=0.)Offer(Along-std::sqrt(Disc),EnterCode+2+I);
    }
    if(Code>=0)Distance=Best;
    return Code;
}
struct View {
    double Width=3.84,Height=2.16,Fov=84.;
    bool Low=false;
    V3 Eye{},Target{};
    void Fit(double Ratio,bool LowView,V Ball,V Aim){
        const double Aspect=Clamp(Ratio,.35,3.3);
        Width=std::max(3.26,2.16*Aspect);Height=Width/Aspect;
        Fov=2.*std::atan(.5*Width/TipPlane)/Deg;
        Low=LowView;
        Eye={{0.,0.},EyeZ};Target={{0.,0.},Radius};
        if(Low){
            Eye={Ball-Aim*1.174,.963};
            Target={Ball+Aim*.564,.028};Fov=74.;
        }
    }
    V Ray(double U,double T)const{return V{(.5-T)*Height,(U-.5)*Width};}
};
struct Console {
    Play Game;
    View Frame;
    bool Open=false,Guidance=true,LookDown=false;
    int ArmReset=-1,Block=0;
    double ArmTime=0.,Notice=0.;
    V Base;
    void Enter(){Open=true;LookDown=false;ArmReset=-1;ArmTime=0.;Block=0;Notice=0.;Base=Game.D.Balls[0].P;}
    void Exit(){Open=false;ArmReset=-1;ArmTime=0.;LookDown=false;Game.Cancel();}
    void Refuse(int Code){Block=Code;Notice=2.45;}
    void Reset(){*this=Console();}
    void Tick(double Delta,double Ratio){
        if(!std::isfinite(Delta)||Delta<0.)return;
        Delta=std::min(Game.Locked()?1.:.24,Delta);
        if((ArmTime-=Delta)<=0.){ArmTime=0.;ArmReset=-1;}
        if((Notice-=Delta)<=0.){Block=0;Notice=0.;}
        if(Open||Game.Locked())Game.Advance(Delta);
        if(!Open)return;
        if(Game.Robot())Planner::Think(Game);
        if(Game.CueVisible())Base=Game.D.Balls[0].P;
        if(Game.State==Phase::Place||Game.State==Phase::End||Game.Shaft.Tilt>.545)LookDown=false;
        Frame.Fit(Ratio,LookDown,Base,Game.Look);
    }
    bool Rack(int Mode){
        if(!Open||Mode<0||Mode>2||Game.Locked()||Game.State==Phase::Draw)return false;
        if(Game.Shots>0&&Game.State!=Phase::End&&(ArmReset!=Mode||ArmTime<=0.)){
            ArmReset=Mode;ArmTime=3.65;return true;
        }
        ArmReset=-1;ArmTime=0.;LookDown=false;Guidance=true;
        return Game.NewRack(Mode);
    }
    // Compact, bounded ASCII controls. Pressing the table itself is the only
    // way in. Even a well-formed command must match the live phase and player.
    bool Action(std::string_view Op){
        if(!Open||Op.empty()||Op.size()>26)return false;
        if(Op=="leave"){Exit();return true;}
        if(Op=="eye"){
            if(Game.State==Phase::Place||Game.State==Phase::End||Game.Shaft.Tilt>.545)return false;
            LookDown=!LookDown;return true;
        }
        if(Op=="guide"){Guidance=!Guidance;return true;}
        if(Op.size()==5&&Op.substr(0,4)=="new_"&&Op[4]>='0'&&Op[4]<='2')return Rack(Op[4]-'0');
        if(Op=="keep"){ArmReset=-1;ArmTime=0.;return true;}
        if(Game.Robot()||Game.Locked()||Game.State==Phase::End)return false;
        ArmReset=-1;ArmTime=0.;
        if(Op=="put")return Game.RequestPlace();
        if(Op=="ok")return Game.Place(Game.D.Balls[0].P,true);
        if(Op=="hint")return Planner::Hint(Game);
        if(Op=="down")return Game.Draw();
        if(Op=="stop"){Game.Cancel();return true;}
        const auto Split=Op.find('_');
        if(Split!=1||Op.size()<=2)return false;
        const char ActionKey=Op[0];
        int Params[3]={},Index=0,Digits=0;
        for(size_t I=2;I<Op.size();++I){
            const char Char=Op[I];
            if(Char=='_'){
                if(Index>=2||!Digits)return false;
                ++Index;Digits=0;
            }else{
                if(Char<'0'||Char>'9'||++Digits>6)return false;
                Params[Index]=Params[Index]*10+int(Char-'0');
            }
        }
        if(!Digits)return false;
        if(ActionKey=='a'&&Index==0&&Params[0]<360000)return Game.Aim(Heading(Params[0]*.001*Deg),Game.Offset);
        if(ActionKey=='s'&&Index==1&&Params[0]<=2000&&Params[1]<=2000)
            return Game.Aim(Game.Look,V{(Params[0]-1000)*.001,(Params[1]-1000)*.001});
        if(ActionKey=='p'&&Index==1&&Params[0]<=2000&&Params[1]<=2800)
            return Game.Place({(Params[0]-1000)*.001,(Params[1]-1400)*.001},false);
        if(ActionKey=='f'&&Index==0&&Params[0]<=1000)return Game.Stroke(Params[0]*.001);
        return false;
    }
};
} // QSlate
